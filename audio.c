#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "audio.h"
#include "world.h"

/* ============ звук: сэмплы синтезируются при запуске, микшер с реверберацией ============ */
#define NVOICE 96
#define NVAR 4
typedef struct { float *d; int n; } Smp;
typedef struct { const Smp *s; float pos, rate, gl, gr, dl, dr, lpk, lpl, lpr, send; int active, delay; } Voice;
static Smp bank[S_NSND][NVAR];
static Voice voices[NVOICE];
int audio_ok, g_selftest;
float master = 0.8f, muffle;
V3 lis_pos; float lis_yaw;
SDL_AudioDeviceID audio_dev;
float rv_fb = 0.78f;                          /* "гулкость" карты */

/* ---------- кирпичики синтеза ---------- */
static unsigned srng = 2463534242u;
static float white(void) { srng ^= srng << 13; srng ^= srng >> 17; srng ^= srng << 5; return (float)(srng & 0xFFFF) / 32768.0f - 1.0f; }
static float urand(float a, float b) { return a + (b - a) * (white() * 0.5f + 0.5f); }
typedef struct { float b0, b1, b2, a1, a2, z1, z2; } Biq;
enum { BQ_LP, BQ_HP, BQ_BP };
static void bq_set(Biq *q, int type, float f, float Q) {
    float w = 2 * PI * clampf(f, 15, SRATE * 0.45f) / SRATE, c = cosf(w), al = sinf(w) / (2 * Q), a0 = 1 + al;
    if (type == BQ_LP) { q->b0 = (1 - c) / 2; q->b1 = 1 - c; q->b2 = q->b0; }
    else if (type == BQ_HP) { q->b0 = (1 + c) / 2; q->b1 = -(1 + c); q->b2 = q->b0; }
    else { q->b0 = al; q->b1 = 0; q->b2 = -al; }
    q->b0 /= a0; q->b1 /= a0; q->b2 /= a0; q->a1 = -2 * c / a0; q->a2 = (1 - al) / a0;
}
static float bq(Biq *q, float x) {
    float y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}
static Smp smp_new(float dur) { Smp s; s.n = (int)(dur * SRATE); s.d = calloc((size_t)s.n, sizeof(float)); return s; }
/* шум через фильтр: частота скользит f0 -> f1, огибающая атака + экспоненциальный спад */
static void add_noise(Smp *s, float t0, float len, float amp, int type, float f0, float f1, float Q, float att, float dec) {
    Biq q; memset(&q, 0, sizeof q);
    int a = (int)(t0 * SRATE), n = (int)(len * SRATE);
    for (int i = 0; i < n && a + i < s->n; i++) {
        float t = (float)i / SRATE;
        if ((i & 31) == 0) bq_set(&q, type, f1 + (f0 - f1) * expf(-t * dec), Q);
        float env = (att > 0 ? fminf(1, t / att) : 1) * expf(-t * dec) * fminf(1, (n - i) / 200.0f);
        s->d[a + i] += bq(&q, white()) * env * amp;
    }
}
/* тон со скольжением частоты f0 -> f1 */
static void add_tone(Smp *s, float t0, float len, float amp, float f0, float f1, float sweep, float att, float dec) {
    int a = (int)(t0 * SRATE), n = (int)(len * SRATE); float ph = 0;
    for (int i = 0; i < n && a + i < s->n; i++) {
        float t = (float)i / SRATE;
        ph += 2 * PI * (f1 + (f0 - f1) * expf(-t * sweep)) / SRATE;
        float env = (att > 0 ? fminf(1, t / att) : 1) * expf(-t * dec) * fminf(1, (n - i) / 200.0f);
        s->d[a + i] += sinf(ph) * env * amp;
    }
}
/* металлический щелчок: шумовой удар + негармоничные резонансы */
static void add_click(Smp *s, float t0, float amp, float f) {
    add_noise(s, t0, 0.02f, amp * 1.3f, BQ_HP, f * 1.3f, f * 1.3f, 0.7f, 0, 350);
    add_tone(s, t0, 0.06f, amp * 0.35f, f, f, 0, 0, 90);
    add_tone(s, t0, 0.05f, amp * 0.25f, f * 1.47f, f * 1.47f, 0, 0, 120);
    add_tone(s, t0, 0.07f, amp * 0.18f, f * 0.53f, f * 0.53f, 0, 0, 70);
}
static void add_echoes(Smp *s, int taps, float gain) {
    float *src = malloc((size_t)s->n * sizeof(float)); memcpy(src, s->d, (size_t)s->n * sizeof(float));
    for (int k = 0; k < taps; k++) {
        int off = (int)(urand(0.035f + 0.04f * k, 0.07f + 0.06f * k) * SRATE);
        float g = gain * powf(0.68f, (float)k), lp = 0, c = 0.28f * powf(0.75f, (float)k);
        for (int i = 0; i + off < s->n; i++) { lp += (src[i] - lp) * c; s->d[i + off] += lp * g; }
    }
    free(src);
}
/* насыщение, нормализация и плавный конец */
static void finish(Smp *s, float drive, float peak) {
    float m = 1e-6f;
    for (int i = 0; i < s->n; i++) { s->d[i] = tanhf(s->d[i] * drive); if (fabsf(s->d[i]) > m) m = fabsf(s->d[i]); }
    int fade = s->n / 8;
    for (int i = 0; i < s->n; i++) s->d[i] *= peak / m * fminf(1, (float)(s->n - i) / fade);
}
/* голос: импульсы связок + дыхание, пропущенные через три форманты (гласные) */
static void add_voice(Smp *s, float f0, float f1, const float *va, const float *vb, float rough, float breath) {
    Biq q[3]; memset(q, 0, sizeof q); float ph = 0, jit = 0, dur = (float)s->n / SRATE;
    for (int i = 0; i < s->n; i++) {
        float t = (float)i / SRATE, u = t / dur;
        jit += (white() - jit) * 0.002f;
        ph += (f0 + (f1 - f0) * u) * (1 + jit * 0.9f) / SRATE; ph -= floorf(ph);
        float src = (ph < 0.6f ? powf(sinf(PI * ph / 0.6f), 2) : 0) - 0.3f + white() * breath;
        src *= 1 - rough * (0.5f + 0.5f * sinf(2 * PI * 27 * t + jit * 8));
        if ((i & 63) == 0) for (int k = 0; k < 3; k++) bq_set(&q[k], BQ_BP, va[k] + (vb[k] - va[k]) * u, 7.0f);
        float env = fminf(1, t / 0.03f) * powf(fmaxf(0, 1 - u), 0.8f);
        s->d[i] += (bq(&q[0], src) * 1.0f + bq(&q[1], src) * 0.7f + bq(&q[2], src) * 0.35f) * env * 4;
    }
}

/* ---------- выстрелы: щелчок, тело взрыва, низкий удар, механика, эхо ---------- */
typedef struct { float dur, crack, body, f0, f1, bdec, thump, tamp, tdec, tail, taildec, mech, drive, peak; } Gun;
static const Gun GUN[NW] = {
    {0.75f, 0.9f, 1.2f, 5200, 500, 30, 150, 0.7f, 32, 0.25f, 8,  0.075f, 2.2f, 0.75f},
    {0.55f, 0.8f, 1.1f, 6000, 800, 42, 175, 0.5f, 42, 0.18f, 11, 0.048f, 2.0f, 0.62f},
    {1.00f, 1.1f, 1.4f, 5600, 380, 22, 130, 0.9f, 24, 0.38f, 6,  0.062f, 2.8f, 0.85f},
    {1.30f, 0.8f, 1.7f, 3600, 220, 12, 95,  1.1f, 14, 0.45f, 4,  0,      3.0f, 0.92f},
    {1.40f, 0.9f, 1.9f, 3000, 170, 10, 80,  1.2f, 12, 0.50f, 4,  0,      3.3f, 0.95f},
    {2.00f, 1.4f, 1.5f, 7500, 280, 14, 110, 1.1f, 15, 0.65f, 2.6f, 0,    3.1f, 0.95f},
    {0.40f, 0.8f, 1.1f, 4600, 700, 48, 140, 0.6f, 48, 0.12f, 13, 0.022f, 2.1f, 0.55f},
    {.dur = 0}, {.dur = 0},
    {1.40f, 1.2f, 1.6f, 4200, 300, 16, 110, 1.1f, 17, 0.50f, 3.8f, 0,    3.1f, 0.92f},
    {0.60f, 0.9f, 1.2f, 5400, 520, 32, 160, 0.7f, 34, 0.24f, 8,  0.070f, 2.2f, 0.72f},   /* два пистолета */
    {0.30f, 0.15f,0.7f, 1900, 300, 55, 120, 0.25f,50, 0.05f, 18, 0.040f, 1.4f, 0.26f},   /* глушитель */
    {1.50f, 1.3f, 1.7f, 4000, 240, 14, 92,  1.3f, 15, 0.55f, 3.5f, 0.09f,3.3f, 0.95f},   /* дезерт игл */
    {0.45f, 0.8f, 1.0f, 6800, 900, 46, 190, 0.45f,46, 0.15f, 12, 0.040f, 1.9f, 0.58f},   /* PDW */
    {1.10f, 1.0f, 1.6f, 4400, 300, 20, 100, 1.1f, 22, 0.40f, 5,  0.055f, 3.0f, 0.90f},   /* пулемёт */
    {0.22f, 0.7f, 0.6f, 7800, 2400,70, 320, 0.35f,70, 0.04f, 22, 0.018f, 1.6f, 0.45f},   /* гвоздемёт */
    {.dur = 0}, {.dur = 0},                                                               /* RPG, арбалет */
};
static void gen_gun(Smp *s, int w) {
    const Gun *g = &GUN[w]; float k = urand(0.93f, 1.07f);
    *s = smp_new(g->dur);
    add_noise(s, 0, 0.012f, g->crack * 2.0f, BQ_HP, 2500 * k, 2500 * k, 0.7f, 0, 420);
    add_noise(s, 0.0008f, g->dur * 0.6f, g->body * 1.6f, BQ_LP, g->f0 * k, g->f1 * k, 0.9f, 0.0006f, g->bdec);
    add_noise(s, 0, 0.12f, g->body * 0.9f, BQ_BP, 1100 * k, 600 * k, 1.4f, 0.0005f, g->bdec * 1.6f);
    add_tone(s, 0, 0.3f, g->tamp, g->thump * k, g->thump * 0.3f, 28, 0.001f, g->tdec);
    add_noise(s, 0.015f, g->dur, g->tail, BQ_LP, 1500, 260, 0.6f, 0.02f, g->taildec);
    if (g->mech > 0) add_click(s, g->mech, 0.12f, 2600 * k);
    if (w == 3) { add_click(s, 0.42f, 0.22f, 1500); add_click(s, 0.58f, 0.26f, 1900); }
    if (w == 5) { add_click(s, 0.55f, 0.16f, 2200); add_click(s, 0.78f, 0.18f, 1700); }
    add_echoes(s, 2, g->tail * 0.2f);
    finish(s, g->drive, g->peak);
}
static void gen_sound(Smp *s, int ty, int var) {
    static const float AH[3] = {750, 1200, 2600}, OH[3] = {480, 850, 2500}, UH[3] = {340, 700, 2300}, EH[3] = {600, 1700, 2600};
    float k = 1 + (var - 1.5f) * 0.05f;
    if (ty < NW && ty != 7 && ty != 8 && ty != WP_RPG && ty != WP_XBOW) { gen_gun(s, ty); return; }
    switch (ty) {
    case WP_XBOW: /* тетива */
        *s = smp_new(0.4f);
        add_tone(s, 0, 0.3f, 0.8f, 180 * k, 95, 20, 0.001f, 18); add_tone(s, 0, 0.25f, 0.35f, 540 * k, 420, 8, 0.001f, 22);
        add_noise(s, 0, 0.09f, 1.0f, BQ_BP, 2600 * k, 900, 1.5f, 0, 50); add_click(s, 0.02f, 0.3f, 900);
        finish(s, 1.4f, 0.45f); break;
    case S_BANG: /* глушилка: сухой хлёсткий хлопок и звон */
        *s = smp_new(1.6f);
        add_noise(s, 0, 0.08f, 3.0f, BQ_HP, 1800, 1800, 0.7f, 0, 60); add_noise(s, 0, 0.9f, 1.8f, BQ_LP, 5000, 500, 0.7f, 0.001f, 9);
        add_tone(s, 0.01f, 1.4f, 0.35f, 3100 * k, 3000, 1, 0.01f, 2.4f); add_echoes(s, 2, 0.2f);
        finish(s, 2.8f, 1.0f); break;
    case S_GLASS: /* треск и звон осколков */
        *s = smp_new(0.9f);
        add_noise(s, 0, 0.06f, 2.2f, BQ_HP, 2600, 2600, 0.7f, 0, 70);
        for (int i = 0; i < 28; i++) add_tone(s, urand(0.0f, 0.45f), 0.12f, urand(0.08f, 0.3f), urand(2400, 7800), 2000, 3, 0, urand(30, 90));
        add_noise(s, 0.05f, 0.6f, 0.5f, BQ_HP, 4200, 3500, 0.8f, 0.02f, 7);
        finish(s, 1.3f, 0.6f); break;
    case S_HISS: /* дым */
        *s = smp_new(2.4f);
        add_noise(s, 0, 2.3f, 1.4f, BQ_BP, 3600 * k, 1800, 0.8f, 0.15f, 1.4f); add_noise(s, 0, 0.2f, 1.0f, BQ_LP, 900, 300, 1, 0.002f, 20);
        finish(s, 1.2f, 0.5f); break;
    case S_ACID: /* кислота шипит и булькает */
        *s = smp_new(1.6f);
        add_noise(s, 0, 1.5f, 1.2f, BQ_HP, 3000 * k, 2200, 0.7f, 0.02f, 2.4f);
        for (int i = 0; i < 40; i++) add_noise(s, urand(0.0f, 1.3f), 0.02f, urand(0.2f, 0.7f), BQ_BP, urand(500, 2500), 900, 4, 0, 200);
        finish(s, 1.4f, 0.55f); break;
    case 7: case WP_RPG: /* ракета: хлопок и нарастающий рёв сопла */
        *s = smp_new(1.4f);
        add_noise(s, 0, 0.2f, 1.6f, BQ_LP, 2500, 300, 0.8f, 0.002f, 18); add_tone(s, 0, 0.4f, 0.9f, 110 * k, 40, 14, 0.002f, 9);
        add_noise(s, 0.02f, 1.3f, 1.8f, BQ_BP, 2400 * k, 500, 0.8f, 0.09f, 2.6f); add_noise(s, 0.02f, 1.3f, 0.9f, BQ_LP, 700, 200, 0.7f, 0.05f, 2.0f);
        finish(s, 1.8f, 0.85f); break;
    case 8: /* гранатомёт: глухой полый "тхунк" */
        *s = smp_new(0.6f);
        add_tone(s, 0, 0.35f, 1.0f, 210 * k, 75, 30, 0.001f, 16); add_noise(s, 0, 0.3f, 1.8f, BQ_BP, 520 * k, 420, 5, 0.001f, 20);
        add_noise(s, 0, 0.02f, 1.0f, BQ_HP, 1800, 1800, 0.7f, 0, 300); add_click(s, 0.13f, 0.18f, 1400);
        finish(s, 2.0f, 0.75f); break;
    case S_EXPLODE:
        *s = smp_new(3.0f);
        add_noise(s, 0, 0.05f, 2.5f, BQ_HP, 1200, 1200, 0.7f, 0, 90);
        add_noise(s, 0, 2.8f, 2.6f, BQ_LP, 3200 * k, 110, 0.8f, 0.003f, 2.4f);
        add_tone(s, 0, 1.6f, 1.2f, 85 * k, 27, 5, 0.004f, 2.6f);
        add_noise(s, 0.05f, 2.5f, 1.1f, BQ_LP, 240, 80, 1.2f, 0.12f, 1.4f);
        for (int i = 0; i < 45; i++) add_noise(s, urand(0.15f, 1.9f), 0.03f, urand(0.08f, 0.45f), BQ_BP, urand(700, 4500), 900, 3, 0, 160);
        add_echoes(s, 2, 0.22f); finish(s, 2.6f, 1.0f); break;
    case S_STEP: /* пятка, затем носок, хруст крошки */
        *s = smp_new(0.22f);
        add_noise(s, 0, 0.08f, 1.5f, BQ_LP, 520 * k, 180, 0.9f, 0.003f, 50); add_tone(s, 0, 0.07f, 0.45f, 95 * k, 55, 40, 0.002f, 55);
        add_noise(s, 0.055f, 0.08f, 0.5f, BQ_BP, 1500 * k, 900, 1.2f, 0.006f, 55);
        for (int i = 0; i < 14; i++) add_noise(s, urand(0.004f, 0.13f), 0.006f, urand(0.05f, 0.3f), BQ_BP, urand(1800, 6000), 2500, 2, 0, 500);
        finish(s, 1.3f, 0.6f); break;
    case S_HIT:
        *s = smp_new(0.12f);
        add_noise(s, 0, 0.1f, 1.4f, BQ_BP, 1600 * k, 700, 1.6f, 0, 60); add_tone(s, 0, 0.08f, 0.5f, 900, 300, 60, 0, 45);
        finish(s, 1.5f, 0.45f); break;
    case S_HEAD: /* звон по каске */
        *s = smp_new(0.55f);
        add_noise(s, 0, 0.015f, 1.5f, BQ_HP, 3000, 3000, 0.7f, 0, 250); add_tone(s, 0, 0.5f, 0.5f, 2090 * k, 2090 * k, 0, 0, 11);
        add_tone(s, 0, 0.4f, 0.35f, 3170 * k, 3170 * k, 0, 0, 14); add_tone(s, 0, 0.3f, 0.2f, 4730 * k, 4730 * k, 0, 0, 20);
        finish(s, 1.2f, 0.55f); break;
    case S_HURT:
        *s = smp_new(0.32f); add_voice(s, 185 * k, 125 * k, var & 1 ? AH : EH, OH, 0.25f, 0.25f);
        add_noise(s, 0, 0.08f, 0.5f, BQ_LP, 600, 200, 0.8f, 0, 45); finish(s, 1.8f, 0.7f); break;
    case S_DEATH:
        *s = smp_new(0.95f); add_voice(s, 170 * k, 72 * k, AH, UH, 0.45f, 0.35f);
        add_noise(s, 0.55f, 0.25f, 0.9f, BQ_LP, 420, 120, 0.9f, 0.004f, 20); add_tone(s, 0.55f, 0.2f, 0.4f, 80, 40, 20, 0.003f, 22);
        finish(s, 1.8f, 0.75f); break;
    case S_GROAN:
        *s = smp_new(1.5f); add_voice(s, (70 + var * 8) * 1.1f, 55 + var * 5, var & 1 ? OH : UH, var & 2 ? AH : OH, 0.8f, 0.6f);
        finish(s, 2.2f, 0.65f); break;
    case S_BITE:
        *s = smp_new(0.35f); add_voice(s, 110 * k, 80, EH, AH, 0.9f, 0.8f);
        for (int i = 0; i < 16; i++) add_noise(s, urand(0.02f, 0.25f), 0.012f, urand(0.3f, 0.9f), BQ_BP, urand(600, 2800), 700, 3, 0, 250);
        finish(s, 2.0f, 0.7f); break;
    case S_RELOAD: /* магазин вынут, вставлен, затвор */
        *s = smp_new(1.15f);
        add_click(s, 0.02f, 0.5f, 1900 * k); add_noise(s, 0.06f, 0.15f, 0.35f, BQ_BP, 2400, 1200, 2, 0.03f, 18);
        add_noise(s, 0.52f, 0.06f, 0.8f, BQ_LP, 900, 400, 1, 0, 55); add_click(s, 0.55f, 0.75f, 1300 * k);
        add_click(s, 0.88f, 0.6f, 2300 * k); add_noise(s, 0.9f, 0.09f, 0.3f, BQ_BP, 3200, 2000, 2, 0.02f, 30); add_click(s, 0.99f, 0.85f, 1700 * k);
        finish(s, 1.2f, 0.55f); break;
    case S_EMPTY: *s = smp_new(0.1f); add_click(s, 0, 0.8f, 2900 * k); finish(s, 1.1f, 0.4f); break;
    case S_SWITCH:
        *s = smp_new(0.3f); add_noise(s, 0, 0.14f, 0.6f, BQ_BP, 900, 2200, 0.9f, 0.05f, 15);
        add_click(s, 0.09f, 0.6f, 1500 * k); add_click(s, 0.17f, 0.4f, 2500 * k); finish(s, 1.2f, 0.45f); break;
    case S_THROW:
        *s = smp_new(0.4f); add_click(s, 0, 0.5f, 3300); add_noise(s, 0.06f, 0.3f, 1.2f, BQ_BP, 1400, 400, 1.3f, 0.12f, 9);
        finish(s, 1.2f, 0.5f); break;
    case S_UI:  *s = smp_new(0.1f); add_tone(s, 0, 0.1f, 1, 880, 700, 40, 0.002f, 45); add_click(s, 0, 0.2f, 2500); finish(s, 1, 0.3f); break;
    case S_UI2: *s = smp_new(0.35f); add_tone(s, 0, 0.15f, 0.8f, 520, 520, 0, 0.004f, 14); add_tone(s, 0.09f, 0.26f, 0.9f, 780, 780, 0, 0.004f, 11); finish(s, 1, 0.35f); break;
    case S_BEEP: *s = smp_new(0.07f); add_tone(s, 0, 0.06f, 1, 1900, 1900, 0, 0.002f, 8); add_tone(s, 0, 0.06f, 0.3f, 3800, 3800, 0, 0.002f, 8); finish(s, 1, 0.3f); break;
    case S_WAVE: /* сирена тревоги */
        *s = smp_new(1.8f);
        for (int h = 1; h <= 6; h++) add_tone(s, 0, 1.75f, 0.8f / h, 150.0f * h, 110.0f * h, 0.8f, 0.2f, 0.9f);
        add_echoes(s, 3, 0.4f); finish(s, 1.4f, 0.55f); break;
    case S_WHIZ: /* пролетающая пуля */
        *s = smp_new(0.22f); add_noise(s, 0, 0.2f, 2.0f, BQ_BP, 5200 * k, 900, 6, 0.045f, 17); add_noise(s, 0.035f, 0.01f, 0.8f, BQ_HP, 4000, 4000, 0.7f, 0, 500);
        finish(s, 1.2f, 0.5f); break;
    case S_RICO:
        *s = smp_new(0.45f); add_noise(s, 0, 0.03f, 1.4f, BQ_HP, 2000, 2000, 0.7f, 0, 150);
        add_tone(s, 0.008f, 0.4f, 0.35f, (3400 + var * 400), 900 + var * 150, 7, 0.005f, 9);
        for (int i = 0; i < 6; i++) add_noise(s, urand(0.03f, 0.25f), 0.01f, urand(0.1f, 0.4f), BQ_BP, urand(1500, 4000), 1500, 3, 0, 300);
        finish(s, 1.2f, 0.4f); break;
    case S_PAD:
        *s = smp_new(0.6f); add_tone(s, 0, 0.5f, 0.7f, 90, 620, 7, 0.01f, 6); add_noise(s, 0, 0.55f, 1.0f, BQ_BP, 300, 2600, 1.5f, 0.06f, 6); finish(s, 1.3f, 0.55f); break;
    case S_PICKUP:
        *s = smp_new(0.3f); add_click(s, 0, 0.5f, 1700); add_noise(s, 0, 0.1f, 0.5f, BQ_BP, 1200, 2400, 1, 0.02f, 25);
        add_tone(s, 0.05f, 0.2f, 0.45f, 990, 990, 0, 0.005f, 16); add_tone(s, 0.11f, 0.18f, 0.4f, 1480, 1480, 0, 0.005f, 16); finish(s, 1.1f, 0.4f); break;
    case S_SPLASH: /* удар о воду, шипение пены и капли */
        *s = smp_new(1.2f);
        add_noise(s, 0, 0.3f, 2.2f, BQ_LP, 3200 * k, 420, 0.8f, 0.004f, 10);
        add_tone(s, 0, 0.2f, 0.7f, 190 * k, 60, 25, 0.002f, 18);
        add_noise(s, 0.04f, 1.0f, 0.8f, BQ_BP, 900, 2600 * k, 0.8f, 0.05f, 4.2f);
        for (int i = 0; i < 26; i++) { float f = urand(450, 1500); add_tone(s, urand(0.1f, 0.85f), 0.045f, urand(0.05f, 0.22f), f, f * 2.3f, 30, 0.003f, 70); }
        add_echoes(s, 3, 0.25f); finish(s, 1.4f, 0.75f); break;
    case S_SWIM: /* гребок */
        *s = smp_new(0.65f);
        add_noise(s, 0, 0.55f, 1.3f, BQ_BP, 420 * k, 1300, 1.0f, 0.14f, 6);
        add_noise(s, 0.05f, 0.5f, 0.9f, BQ_LP, 900, 300, 0.7f, 0.1f, 7);
        for (int i = 0; i < 9; i++) { float f = urand(300, 1000); add_tone(s, urand(0.1f, 0.5f), 0.04f, urand(0.04f, 0.16f), f, f * 2, 35, 0.004f, 80); }
        finish(s, 1.3f, 0.45f); break;
    case S_WADE: /* шаг по воде */
        *s = smp_new(0.38f);
        add_noise(s, 0, 0.3f, 1.6f, BQ_LP, 1900 * k, 420, 0.9f, 0.008f, 16);
        add_noise(s, 0.06f, 0.25f, 0.6f, BQ_BP, 1600, 2800, 1.2f, 0.02f, 18);
        for (int i = 0; i < 5; i++) { float f = urand(500, 1300); add_tone(s, urand(0.05f, 0.25f), 0.035f, urand(0.05f, 0.18f), f, f * 2.1f, 40, 0.002f, 90); }
        finish(s, 1.3f, 0.55f); break;
    case S_BUBBLE: /* пузыри под водой */
        *s = smp_new(0.9f);
        for (int i = 0; i < 11; i++) { float f = urand(160, 520); add_tone(s, urand(0.0f, 0.75f), 0.08f, urand(0.15f, 0.6f), f, f * 2.6f, 16, 0.006f, 36); }
        add_noise(s, 0, 0.85f, 0.25f, BQ_LP, 320, 260, 0.8f, 0.2f, 2);
        finish(s, 1.1f, 0.4f); break;
    case S_LAP: /* плеск о берег */
        *s = smp_new(1.6f);
        add_noise(s, 0, 1.4f, 0.9f, BQ_LP, 800 * k, 260, 0.8f, 0.35f, 3.2f);
        add_noise(s, 0.35f, 1.1f, 0.35f, BQ_BP, 1700 * k, 900, 1.3f, 0.4f, 4);
        for (int i = 0; i < 7; i++) { float f = urand(350, 900); add_tone(s, urand(0.3f, 1.2f), 0.05f, urand(0.03f, 0.12f), f, f * 1.9f, 30, 0.004f, 60); }
        finish(s, 1.1f, 0.35f); break;
    default: { /* фанфары захвата */
        static const float N[5][3] = {{523, 659, 784}, {440, 330, 262}, {523, 784, 1047}, {587, 740, 880}, {392, 311, 262}};
        const float *n = N[ty - S_FLAG_TAKE];
        *s = smp_new(1.1f);
        for (int i = 0; i < 3; i++) for (int h = 1; h <= 4; h++) add_tone(s, i * 0.13f, i == 2 ? 0.75f : 0.18f, 0.6f / (h * h) + 0.08f, n[i] * h, n[i] * h, 0, 0.012f, i == 2 ? 3.5f : 9);
        add_echoes(s, 3, 0.3f); finish(s, 1.2f, 0.5f); } break;
    }
}
/* ============ музыка: три боевых мелодии, синтез при запуске, бесшовная петля ============ */
#define NTRACK 3
static Smp music[NTRACK];
float mus_vol = 0.5f;
static int mus_cur, mus_pos, mus_loops;
static float nf(int semi) { return 440.0f * powf(2.0f, (semi - 69) / 12.0f); }   /* номер MIDI -> герцы */
/* инструменты: 0 медь, 1 бас, 2 лид, 3 струнные */
static void mu_note(Smp *s, float t0, float len, int midi, int inst, float amp) {
    static const float ATT[4] = {0.035f, 0.006f, 0.008f, 0.25f}, REL[4] = {0.12f, 0.05f, 0.06f, 0.35f};
    float f = nf(midi), p1 = 0, p2 = 0.37f, p3 = 0.71f; Biq q; memset(&q, 0, sizeof q);
    int a = (int)(t0 * SRATE), n = (int)((len + REL[inst]) * SRATE);
    for (int i = 0; i < n; i++) {
        float t = (float)i / SRATE, env = fminf(1, t / ATT[inst]) * (t > len ? fmaxf(0, 1 - (t - len) / REL[inst]) : 1);
        float vib = inst == 1 ? 1.0f : 1 + 0.004f * sinf(2 * PI * 5.3f * t) * fminf(1, t * 3);
        p1 += f * vib / SRATE; p2 += f * 1.006f * vib / SRATE; p3 += f * (inst == 1 ? 0.5f : 0.994f) * vib / SRATE;
        p1 -= floorf(p1); p2 -= floorf(p2); p3 -= floorf(p3);
        float x, cut;
        if (inst == 2) { x = (p1 < 0.3f ? 0.7f : -0.3f) + (p2 < 0.5f ? 0.25f : -0.25f); cut = 1200 + 2600 * expf(-t * 9); }
        else if (inst == 1) { x = (2 * p1 - 1) * 0.7f + sinf(2 * PI * p3) * 0.7f; cut = 160 + 900 * expf(-t * 14); env *= expf(-t * 2.2f); }
        else if (inst == 0) { x = (p1 + p2 + p3) * 0.67f - 1; cut = 500 + 2300 * fminf(1, t / 0.09f) * (0.5f + 0.5f * expf(-t * 2.5f)); }
        else { x = (p1 + p2 + p3) * 0.67f - 1; cut = 900 + 500 * fminf(1, t / 1.2f); }
        if ((i & 31) == 0) bq_set(&q, BQ_LP, cut, 0.8f);
        s->d[(a + i) % s->n] += bq(&q, x) * env * amp;
    }
}
static void mu_mix(Smp *s, const Smp *h, float t0, float amp) {
    int a = (int)(t0 * SRATE);
    for (int i = 0; i < h->n; i++) s->d[(a + i) % s->n] += h->d[i] * amp;
}
static void gen_music(void) {
    Smp kick = smp_new(0.4f), snare = smp_new(0.3f), hat = smp_new(0.08f), tom = smp_new(0.7f);
    add_tone(&kick, 0, 0.38f, 1.0f, 130, 44, 28, 0.002f, 11); add_noise(&kick, 0, 0.01f, 0.5f, BQ_HP, 2000, 2000, 0.7f, 0, 400); finish(&kick, 1.6f, 1.0f);
    add_noise(&snare, 0, 0.28f, 1.6f, BQ_BP, 2100, 1700, 0.8f, 0.001f, 18); add_tone(&snare, 0, 0.12f, 0.5f, 220, 160, 30, 0.001f, 28); finish(&snare, 1.5f, 0.8f);
    add_noise(&hat, 0, 0.07f, 1.0f, BQ_HP, 7500, 7500, 0.8f, 0.001f, 70); finish(&hat, 1.0f, 0.35f);
    add_tone(&tom, 0, 0.68f, 1.0f, 135, 62, 16, 0.002f, 6); add_noise(&tom, 0, 0.25f, 0.9f, BQ_LP, 900, 200, 0.8f, 0.001f, 18); finish(&tom, 1.7f, 1.0f);

    /* 0: марш, ре минор, 112 уд/мин: малый барабан, литавры, медь */
    {
        static const int ROOT[8] = {38, 38, 34, 36, 38, 41, 43, 45};
        static const int MEL[8][4] = {{62, 62, 65, 69}, {69, 67, 65, 62}, {70, 70, 74, 70}, {72, 72, 67, 64},
                                      {62, 65, 69, 74}, {77, 76, 72, 69}, {74, 70, 67, 70}, {73, 73, 76, 81}};
        static const float LEN[4] = {0.75f, 0.25f, 1.0f, 2.0f}, AT[4] = {0, 0.75f, 1.0f, 2.0f};
        float b = 60.0f / 112; Smp *s = &music[0]; *s = smp_new(b * 4 * 16);
        for (int bar = 0; bar < 16; bar++) {
            float t = bar * 4 * b; int r = ROOT[bar % 8];
            for (int k = 0; k < 4; k++) {
                mu_mix(s, &tom, t + k * b, k == 0 ? 0.55f : 0.22f);
                mu_note(s, t + k * b, b * 0.4f, r, 1, 0.32f); mu_note(s, t + (k + 0.5f) * b, b * 0.3f, r, 1, 0.22f);
                mu_note(s, t + AT[k] * b, LEN[k] * b * 0.9f, MEL[bar % 8][k], 0, 0.17f);
                if (bar >= 8) mu_note(s, t + AT[k] * b, LEN[k] * b * 0.9f, MEL[bar % 8][k] - 12, 0, 0.12f);
            }
            static const float SN[9] = {0.5f, 1.5f, 1.75f, 2.5f, 3.0f, 3.25f, 3.5f, 3.67f, 3.83f};
            for (int k = 0; k < 9; k++) mu_mix(s, &snare, t + SN[k] * b, k == 0 || k == 3 ? 0.3f : 0.18f);
            mu_note(s, t, 4 * b, r + 12, 3, 0.07f); mu_note(s, t, 4 * b, r + 19, 3, 0.06f);
        }
    }
    /* 1: штурм, ми минор, 138 уд/мин: бочка на каждую долю, бас восьмыми, лид */
    {
        static const int ROOT[8] = {40, 40, 43, 38, 40, 40, 36, 35};
        static const int RIFF[2][16] = {{76, 0, 76, 79, 0, 76, 74, 0, 76, 0, 71, 0, 74, 76, 0, 0},
                                        {76, 0, 79, 81, 0, 83, 81, 79, 0, 76, 0, 74, 71, 0, 74, 0}};
        float b = 60.0f / 138; Smp *s = &music[1]; *s = smp_new(b * 4 * 16);
        for (int bar = 0; bar < 16; bar++) {
            float t = bar * 4 * b; int r = ROOT[bar % 8], off = ROOT[bar % 8] - 40;
            for (int k = 0; k < 4; k++) { mu_mix(s, &kick, t + k * b, 0.6f); if (k & 1) mu_mix(s, &snare, t + k * b, 0.36f); }
            for (int k = 0; k < 8; k++) { mu_mix(s, &hat, t + (k * 0.5f + 0.25f) * b, k & 1 ? 0.3f : 0.18f);
                mu_note(s, t + k * 0.5f * b, b * 0.38f, r + (k % 4 == 3 ? 12 : 0), 1, 0.36f); }
            if (bar % 8 == 7) for (int k = 0; k < 8; k++) mu_mix(s, &tom, t + (2 + k * 0.25f) * b, 0.16f + 0.03f * k);
            if (bar >= 4) for (int k = 0; k < 16; k++) { int m = RIFF[bar & 1][k]; if (m) mu_note(s, t + k * 0.25f * b, b * 0.22f, m + (off > 0 ? off : 0), 2, 0.11f); }
            mu_note(s, t, b * 0.4f, r + 24, 0, 0.13f); mu_note(s, t + 1.5f * b, b * 0.4f, r + 24, 0, 0.11f);
            mu_note(s, t, b * 0.4f, r + 31, 0, 0.10f); mu_note(s, t + 1.5f * b, b * 0.4f, r + 31, 0, 0.09f);
        }
    }
    /* 2: последний рубеж, до минор, 92 уд/мин: тайко, струнное остинато, валторны */
    {
        static const int CH[8][3] = {{48, 55, 63}, {44, 56, 63}, {51, 58, 63}, {46, 53, 62}, {48, 55, 63}, {41, 56, 60}, {44, 56, 60}, {43, 55, 59}};
        static const int THEME[8][2] = {{67, 72}, {75, 72}, {70, 75}, {74, 70}, {72, 79}, {77, 80}, {79, 75}, {74, 71}};
        float b = 60.0f / 92; Smp *s = &music[2]; *s = smp_new(b * 4 * 16);
        for (int bar = 0; bar < 16; bar++) {
            float t = bar * 4 * b; const int *c = CH[bar % 8];
            static const float HIT[6] = {0, 0.75f, 1.5f, 2.0f, 3.0f, 3.5f};
            for (int k = 0; k < 6; k++) mu_mix(s, &tom, t + HIT[k] * b, k == 0 || k == 3 ? 0.62f : 0.3f);
            if (bar >= 8) { mu_mix(s, &snare, t + b, 0.3f); mu_mix(s, &snare, t + 3 * b, 0.3f); }
            for (int k = 0; k < 16; k++) mu_note(s, t + k * 0.25f * b, b * 0.16f, c[k % 3 == 0 ? 0 : (k % 3 == 1 ? 1 : 2)], 2, k % 4 ? 0.035f : 0.06f);
            for (int k = 0; k < 3; k++) mu_note(s, t, 4 * b, c[k], 3, 0.09f);
            mu_note(s, t, b * 1.8f, c[0] - 12, 1, 0.4f); mu_note(s, t + 2 * b, b * 1.8f, c[0] - 12, 1, 0.32f);
            if (bar >= 4) { mu_note(s, t, b * 1.9f, THEME[bar % 8][0] - 12, 0, 0.2f); mu_note(s, t + 2 * b, b * 1.9f, THEME[bar % 8][1] - 12, 0, 0.2f);
                if (bar >= 12) { mu_note(s, t, b * 1.9f, THEME[bar % 8][0], 0, 0.1f); mu_note(s, t + 2 * b, b * 1.9f, THEME[bar % 8][1], 0, 0.1f); } }
        }
    }
    for (int k = 0; k < NTRACK; k++) {          /* выравниваем громкость без затухания на стыке */
        Smp *s = &music[k]; float m = 1e-6f;
        for (int i = 0; i < s->n; i++) { s->d[i] = tanhf(s->d[i] * 1.2f); if (fabsf(s->d[i]) > m) m = fabsf(s->d[i]); }
        for (int i = 0; i < s->n; i++) s->d[i] *= 0.8f / m;
    }
    free(kick.d); free(snare.d); free(hat.d); free(tom.d);
}
void audio_music_next(void) {
    int nx = (mus_cur + 1 + rand() % (NTRACK - 1)) % NTRACK;
    if (audio_ok && !g_selftest) SDL_LockAudioDevice(audio_dev);
    mus_cur = nx; mus_pos = 0; mus_loops = 0;
    if (audio_ok && !g_selftest) SDL_UnlockAudioDevice(audio_dev);
}

void audio_init_bank(void) {
    for (int t = 0; t < S_NSND; t++) for (int v = 0; v < NVAR; v++) gen_sound(&bank[t][v], t, v);
    gen_music();
    mus_cur = (int)((unsigned)time(NULL) % NTRACK);
}

/* ---------- микшер ---------- */
/* акустика помещения вокруг слушателя: цели задаёт audio_env(), микшер плавно к ним идёт */
typedef struct { float size, fb, wet, damp, er_d[4], er_g[4]; } Room;
static const Room ROOM0 = {1.0f, 0.7f, 0.1f, 0.5f, {400, 500, 600, 700}, {0, 0, 0, 0}};
static Room room = {1.0f, 0.7f, 0.1f, 0.5f, {400, 500, 600, 700}, {0, 0, 0, 0}};
static Room room_to = {1.0f, 0.7f, 0.1f, 0.5f, {400, 500, 600, 700}, {0, 0, 0, 0}};
static float deaf;                               /* 0..1: оглушение взрывом */
#define RVLEN 4096
#define ERLEN 16384
static float comb_buf[2][4][RVLEN], ap_buf[2][2][640], comb_lp[2][4], er_buf[ERLEN];
static int comb_pos[2], ap_pos[2][2], er_pos;
static float ring_read(const float *buf, int mask, int w, float delay) {
    int d = (int)delay; float f = delay - d;
    return buf[(w - d) & mask] * (1 - f) + buf[(w - d - 1) & mask] * f;
}
static float reverb(int ch, float x) {
    static const float CL[2][4] = {{1557, 1617, 1491, 1422}, {1580, 1640, 1514, 1445}};
    static const int AL[2][2] = {{556, 441}, {579, 464}};
    float out = 0; int w = comb_pos[ch];
    for (int i = 0; i < 4; i++) {
        float y = ring_read(comb_buf[ch][i], RVLEN - 1, w, CL[ch][i] * room.size);
        comb_lp[ch][i] += (y - comb_lp[ch][i]) * room.damp;
        comb_buf[ch][i][w] = x + comb_lp[ch][i] * room.fb;
        out += y * 0.25f;
    }
    comb_pos[ch] = (w + 1) & (RVLEN - 1);
    for (int i = 0; i < 2; i++) {
        int p = ap_pos[ch][i]; float b = ap_buf[ch][i][p], y = b - out * 0.5f;
        ap_buf[ch][i][p] = out + b * 0.5f; ap_pos[ch][i] = (p + 1) % AL[ch][i]; out = y;
    }
    return out;
}
static float smp_at(const Smp *s, float pos) {
    if (pos < 0) return 0;
    int i = (int)pos; if (i + 1 >= s->n) return 0;
    return s->d[i] + (s->d[i + 1] - s->d[i]) * (pos - i);
}
void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    float *out = (float *)stream; int n = len / (int)(sizeof(float) * 2);
    for (int i = 0; i < n; i++) {
        float L = 0, R = 0, sl = 0, sr = 0;
        if ((i & 63) == 0) {
            const float a = 0.012f;
            room.size += (room_to.size - room.size) * a * 0.5f; room.fb += (room_to.fb - room.fb) * a;
            room.wet += (room_to.wet - room.wet) * a; room.damp += (room_to.damp - room.damp) * a;
            for (int k = 0; k < 4; k++) { room.er_d[k] += (room_to.er_d[k] - room.er_d[k]) * a * 0.5f; room.er_g[k] += (room_to.er_g[k] - room.er_g[k]) * a; }
        }
        for (int k = 0; k < NVOICE; k++) {
            Voice *v = &voices[k]; if (!v->active) continue;
            if (v->delay > 0) { v->delay--; continue; }
            v->lpl += (smp_at(v->s, v->pos - v->dl) - v->lpl) * v->lpk;
            v->lpr += (smp_at(v->s, v->pos - v->dr) - v->lpr) * v->lpk;
            float a = v->lpl * v->gl, b = v->lpr * v->gr;
            L += a; R += b; sl += a * v->send; sr += b * v->send;
            v->pos += v->rate; if (v->pos >= v->s->n + 32) v->active = 0;
        }
        /* ранние отражения от стен слева, справа, спереди и сзади */
        er_buf[er_pos] = (L + R) * 0.5f;
        float e0 = ring_read(er_buf, ERLEN - 1, er_pos, room.er_d[0]) * room.er_g[0];
        float e1 = ring_read(er_buf, ERLEN - 1, er_pos, room.er_d[1]) * room.er_g[1];
        float em = ring_read(er_buf, ERLEN - 1, er_pos, room.er_d[2]) * room.er_g[2]
                 + ring_read(er_buf, ERLEN - 1, er_pos, room.er_d[3]) * room.er_g[3];
        er_pos = (er_pos + 1) & (ERLEN - 1);
        static float erl, err;
        erl += (e0 + em * 0.7f + e1 * 0.25f - erl) * 0.35f; err += (e1 + em * 0.7f + e0 * 0.25f - err) * 0.35f;
        L += erl + reverb(0, sl + erl * 0.4f) * room.wet * 3;
        R += err + reverb(1, sr + err * 0.4f) * room.wet * 3;
        /* музыка */
        const Smp *mu = &music[mus_cur];
        if (mu->d && mus_vol > 0) {
            float m = mu->d[mus_pos] * mus_vol * 0.32f;
            L += m; R += m;
            if (++mus_pos >= mu->n) {
                mus_pos = 0;
                if (++mus_loops >= 2) { mus_loops = 0; mus_cur = (mus_cur + 1 + (int)(srng % (NTRACK - 1))) % NTRACK; }
            }
        }
        /* под водой и после взрыва всё глухо; оглушение добавляет писк и постепенно проходит */
        static float ml, mr, ml2, mr2, ph1, ph2;
        float dk = fminf(1, deaf * 1.25f);
        float mk = (1.0f - 0.93f * muffle) * (1.0f - 0.965f * powf(dk, 0.6f));
        ml += (L - ml) * mk; mr += (R - mr) * mk;
        ml2 += (ml - ml2) * (mk + (1 - mk) * 0.25f); mr2 += (mr - mr2) * (mk + (1 - mk) * 0.25f);
        static float hush;                        /* приглушение: взрыв успевает прозвучать и тонет в писке */
        hush += (dk - hush) * (dk > hush ? 1.0f / (0.18f * SRATE) : 1.0f / (0.05f * SRATE));
        float duck = 1.0f - 0.95f * sqrtf(hush > 0 ? hush : 0), ring = 0;
        if (deaf > 0) {
            ph1 += 3920.0f / SRATE; ph1 -= floorf(ph1); ph2 += 6230.0f / SRATE; ph2 -= floorf(ph2);
            ring = (sinf(2 * PI * ph1) + 0.45f * sinf(2 * PI * ph2)) * 0.11f * powf(dk, 1.4f);
            deaf -= (0.035f + deaf * 0.28f) / SRATE;      /* звуки возвращаются постепенно, секунд 8 */ if (deaf < 0) deaf = 0;
        }
        out[2*i] = tanhf((ml2 * duck + ring) * master); out[2*i+1] = tanhf((mr2 * duck + ring) * master);
    }
}
static void audio_lock(void)   { if (audio_ok && !g_selftest) SDL_LockAudioDevice(audio_dev); }
static void audio_unlock(void) { if (audio_ok && !g_selftest) SDL_UnlockAudioDevice(audio_dev); }
void audio_blast(float k) { audio_lock(); if (k > deaf) deaf = k; audio_unlock(); }
void audio_reset(void) { audio_lock(); deaf = 0; room_to = ROOM0; audio_unlock(); }

static void snd_start(int type, int var, float rate, float gl, float gr, float dl, float dr, float lpk, float send, int delay) {
    if (!audio_ok || master <= 0.001f) return;
    audio_lock();
    int slot = 0; float best = -1;
    for (int k = 0; k < NVOICE; k++) {
        if (!voices[k].active) { slot = k; break; }
        float done = voices[k].pos / voices[k].s->n;
        if (done > best) { best = done; slot = k; }
    }
    Voice *v = &voices[slot]; memset(v, 0, sizeof *v);
    v->s = &bank[type][var]; v->active = 1; v->gl = gl; v->gr = gr; v->dl = dl; v->dr = dr;
    v->lpk = lpk; v->send = send; v->delay = delay; v->rate = rate;
    audio_unlock();
}
static float snd_rate(int type) { return (type >= S_UI && type < S_SPLASH && type != S_WHIZ && type != S_RICO) ? 1.0f : frange(0.93f, 1.07f); }

/* ---------- геометрия звука ---------- */
static int clear_line(V3 a, V3 b) {
    V3 d = vsub(b, a); float l = vlen(d);
    return l < 0.6f || ray_world(a, vmul(d, 1.0f / l), l) >= l - 0.5f;
}
static void pan_of(V3 at, float *gl, float *gr, float *itd) {
    V3 d = vsub(at, lis_pos); float dist = vlen(d);
    float p = dist > 0.05f ? (d.x * cosf(lis_yaw) + d.z * sinf(lis_yaw)) / dist : 0;
    float back = dist > 0.05f ? (d.x * sinf(lis_yaw) - d.z * cosf(lis_yaw)) / dist : 1;
    float g = back < 0 ? 1.0f + 0.22f * back : 1.0f;            /* сзади чуть тише */
    *gl = g * (1 - 0.65f * fmaxf(0, p)); *gr = g * (1 - 0.65f * fmaxf(0, -p)); *itd = 28.0f * p;
}
/* насколько замкнуто место вокруг точки: 0 - чистое поле, 1 - комната */
static float enclosure(V3 p) {
    static const V3 D[6] = {{1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1}, {0,1,0}, {0.7f,0.714f,0}};
    float s = 0;
    for (int i = 0; i < 6; i++) { float t = ray_world(p, D[i], 14.0f); if (t < 13.5f) s += i >= 4 ? 1.5f : 1.0f; }
    return s / 7.0f;
}
/* отражения громкого звука от стен рядом с источником: эхо приходит с той стороны, где стена */
static void reflections(int type, int var, float rate, V3 src, float direct, float vol) {
    float bg[2] = {0.012f, 0.012f}, bpath[2] = {0, 0}; V3 bp[2] = {src, src};
    float a0 = frand() * 0.5f;
    for (int i = 0; i < 9; i++) {
        float a = a0 + i * (2 * PI / 9);
        V3 d = vnorm(v3(cosf(a), 0.06f, sinf(a)));
        float t = ray_world(src, d, 45.0f); if (t >= 44.0f || t < 1.5f) continue;
        V3 h = vadd(src, vmul(d, t - 0.4f));
        float path = t + vlen(vsub(h, lis_pos));
        if (path - direct < 6.0f) continue;                 /* слишком близко к прямому звуку */
        float g = vol * 0.6f / (1.0f + 0.045f * path + 0.0009f * path * path);
        int k = bg[0] < bg[1] ? 0 : 1;
        if (g <= bg[k] || !clear_line(lis_pos, h)) continue;
        bg[k] = g; bpath[k] = path; bp[k] = h;
    }
    for (int k = 0; k < 2; k++) if (bpath[k] > 0) {
        float gl, gr, itd; pan_of(bp[k], &gl, &gr, &itd);
        snd_start(type, var, rate, bg[k] * gl, bg[k] * gr, fmaxf(0, itd), fmaxf(0, -itd),
                  clampf(0.45f - bpath[k] * 0.004f, 0.08f, 0.45f), 0.5f, (int)(bpath[k] / 340.0f * SRATE));
    }
}
static int loud(int type) { return (type < NW && type != WP_SILENT && type != WP_XBOW) || type == S_EXPLODE || type == S_BANG; }

/* звук "в голове": интерфейс и собственные действия игрока */
void snd2(int type, float vol) {
    int var = rand() % NVAR; float rate = snd_rate(type);
    int ui = type >= S_UI && type < S_SPLASH;
    snd_start(type, var, rate, vol, vol, 0, 0, 1.0f, ui ? 0.05f : 0.45f, 0);
    if (loud(type) && audio_ok) reflections(type, var, rate, lis_pos, 0, vol);
}
/* звук в мире: затухание, уши, задержка, преграды с огибанием, акустика места и эхо */
void snd3(int type, V3 pos, float vol) {
    if (!audio_ok || master <= 0.001f) return;
    V3 src = pos; src.y += 0.25f;
    V3 d = vsub(src, lis_pos); float dist = vlen(d);
    float g = vol / (1.0f + 0.06f * dist + 0.0022f * dist * dist);
    if (g < 0.008f) return;
    int var = rand() % NVAR; float rate = snd_rate(type);
    float lpk = clampf(1.0f / (1.0f + dist * 0.035f), 0.12f, 1.0f);       /* воздух съедает верха */
    float send = 0.12f + 0.6f * enclosure(src) + dist * 0.004f, path = dist;
    V3 from = src;
    if (dist > 2.0f && !clear_line(lis_pos, src)) {
        V3 side = vnorm(v3(-d.z, 0, d.x));
        V3 alt[6] = { vadd(src, v3(0, 2.6f, 0)), vadd(lis_pos, v3(0, 2.2f, 0)), vadd(src, vmul(side, 2.8f)),
                      vadd(src, vmul(side, -2.8f)), vadd(lis_pos, vmul(side, 2.8f)), vadd(lis_pos, vmul(side, -2.8f)) };
        int found = 0;
        for (int i = 0; i < 6 && !found; i++)
            if (clear_line(lis_pos, alt[i]) && clear_line(alt[i], src)) { found = 1; from = alt[i]; }
        if (found) {                       /* звук огибает угол: слышно из проёма, глуше */
            path = vlen(vsub(from, lis_pos)) + vlen(vsub(src, from));
            g *= 0.7f; lpk *= 0.45f;
        } else {                           /* сквозь стену: чем толще преграда, тем глуше */
            V3 u = vmul(d, 1.0f / dist);
            float t1 = ray_world(lis_pos, u, dist), t2 = ray_world(src, vmul(u, -1), dist);
            float thick = clampf(dist - t1 - t2, 0, 8);
            g *= 0.45f / (1.0f + thick * 0.18f); lpk *= 0.16f / (1.0f + thick * 0.25f);
        }
        send += 0.15f;
    }
    float gl, gr, itd; pan_of(from, &gl, &gr, &itd);
    snd_start(type, var, rate, g * gl, g * gr, fmaxf(0, itd), fmaxf(0, -itd), fmaxf(lpk, 0.015f),
              clampf(send, 0.1f, 1.0f), (int)(path / 340.0f * SRATE));
    if (loud(type)) reflections(type, var, rate, src, dist, vol);
}
void audio_env(float dt) {
    static float wait;
    wait -= dt; if (wait > 0) return;
    wait = 0.12f;
    Room r = room_to;
    float sum = 0, hits = 0, roof = 0;
    for (int i = 0; i < 17; i++) {
        V3 d; float a = i * (2 * PI / 8);
        if (i < 8) d = v3(cosf(a), 0.04f, sinf(a));
        else if (i < 16) d = v3(cosf(a + 0.4f) * 0.7f, 0.714f, sinf(a + 0.4f) * 0.7f);
        else d = v3(0, 1, 0);
        float t = ray_world(lis_pos, vnorm(d), 45.0f);
        if (t < 44.0f) { hits += 1; sum += t; if (i >= 8) roof += 1; }
    }
    float md = hits > 0 ? sum / hits : 45.0f, enc = hits / 17.0f;
    roof /= 9.0f;
    float inside = clampf((roof - 0.3f) * 1.8f, 0, 1);
    r.size = clampf(0.4f + md / 13.0f, 0.45f, 2.4f);
    r.fb = (1 - inside) * (0.45f + 0.28f * enc) + inside * clampf(0.66f + md * 0.014f, 0.66f, 0.9f);
    r.fb = clampf(r.fb + (rv_fb - 0.78f) * 0.6f, 0.3f, 0.92f);
    r.wet = (1 - inside) * (0.03f + 0.12f * enc) + inside * 0.34f;
    r.damp = (1 - inside) * 0.3f + inside * clampf(0.75f - md * 0.02f, 0.4f, 0.75f);
    for (int i = 0; i < 4; i++) {
        float a = lis_yaw + (i == 0 ? -PI / 2 : (i == 1 ? PI / 2 : (i == 2 ? 0 : PI)));
        V3 d = v3(sinf(a), 0.02f, -cosf(a));
        float t = ray_world(lis_pos, vnorm(d), 45.0f);
        r.er_d[i] = clampf(2 * t / 340.0f * SRATE, 100, ERLEN - 8);
        r.er_g[i] = t < 44.0f ? 0.34f / (1.0f + t * 0.09f) * (0.6f + 0.4f * inside) : 0;
    }
    audio_lock(); room_to = r; audio_unlock();
}
