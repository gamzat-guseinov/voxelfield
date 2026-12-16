/* Большие карты 1..7: всё расставлено вручную, без случайной генерации.
 * План: x - восток, y - юг (мировой z). Синие на юге плана (y > 0), красные напротив. */
#include <math.h>
#include "map.h"

#define HX 90.0f
#define HY 108.0f
#define FL 3.25f                    /* высота этажа */
#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))

static int cur;
static float G;                     /* уровень суши */

/* ====================== кирпичики ====================== */
static void B(float x0, float y0, float x1, float y1, float z0, float z1, uint32_t c) {
    if (g_box_count < MAX_BOXES && x1 > x0 && y1 > y0 && z1 > z0) g_boxes[g_box_count++] = (Box){ x0, z0, y0, x1, z1, y1, c, cur };
}
static void Mat(int m) { cur = m; }
enum { UP_PX, UP_NX, UP_PY, UP_NY };
static void Stairs(float x0, float y0, float x1, float y1, float z0, float z1, int dir, uint32_t c) {
    int n = (int)ceilf((z1 - z0) / 0.5f - 0.01f);
    float len = dir <= UP_NX ? x1 - x0 : y1 - y0, run = len / n, h = (z1 - z0) / n;
    for (int i = 0; i < n; i++) {
        float top = z0 + h * (i + 1);
        if (dir == UP_PX) B(x0 + i * run, y0, x0 + (i + 1) * run, y1, z0, top, c);
        else if (dir == UP_NX) B(x1 - (i + 1) * run, y0, x1 - i * run, y1, z0, top, c);
        else if (dir == UP_PY) B(x0, y0 + i * run, x1, y0 + (i + 1) * run, z0, top, c);
        else B(x0, y1 - (i + 1) * run, x1, y1 - i * run, z0, top, c);
    }
}
static float ground_at(float x, float y, float maxh) {
    float best = 0;
    for (int i = 0; i < g_box_count; i++) {
        const Box *b = &g_boxes[i];
        if (x >= b->x0 && x <= b->x1 && y >= b->z0 && y <= b->z1 && b->y1 > best && b->y1 <= maxh) best = b->y1;
    }
    return best;
}
static void Lamp_(float x, float y, float z, float r, uint32_t c) {
    if (g_lamp_count < MAX_LAMPS) g_lamps[g_lamp_count++] = (Lamp){ x, z, y, r, ((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f };
}
static void Pool(float x0, float y0, float x1, float y1) {
    if (g_water_count < MAX_WATER) g_water[g_water_count++] = (Water){ x0, y0, x1, y1, G - 0.5f };
}
/* сухие ямы (котлованы): суша их обходит */
static float holes[8][4]; static int nholes;
static void Pit(float x0, float y0, float x1, float y1) { if (nholes < 8) { float *h = holes[nholes++]; h[0] = x0; h[1] = y0; h[2] = x1; h[3] = y1; } }
static int cut(float x, float y) {
    if (water_level(x, y) > -50) return 1;
    for (int i = 0; i < nholes; i++) if (x > holes[i][0] && x < holes[i][2] && y > holes[i][1] && y < holes[i][3]) return 1;
    return 0;
}
/* суша высотой G вокруг всей воды и ям (вызывать после Pool/Pit) */
static void Land(uint32_t soil, int soilm, uint32_t top, int topm) {
    float xs[64], ys[64]; int nx = 0, ny = 0;
    xs[nx++] = -HX - 1; xs[nx++] = HX + 1; ys[ny++] = -HY - 1; ys[ny++] = HY + 1;
    for (int i = 0; i < g_water_count; i++) { xs[nx++] = g_water[i].x0; xs[nx++] = g_water[i].x1; ys[ny++] = g_water[i].z0; ys[ny++] = g_water[i].z1; }
    for (int i = 0; i < nholes; i++) { xs[nx++] = holes[i][0]; xs[nx++] = holes[i][2]; ys[ny++] = holes[i][1]; ys[ny++] = holes[i][3]; }
    for (int i = 1; i < nx; i++) for (int j = i; j > 0 && xs[j] < xs[j-1]; j--) { float t = xs[j]; xs[j] = xs[j-1]; xs[j-1] = t; }
    for (int i = 1; i < ny; i++) for (int j = i; j > 0 && ys[j] < ys[j-1]; j--) { float t = ys[j]; ys[j] = ys[j-1]; ys[j-1] = t; }
    for (int j = 0; j + 1 < ny; j++) {
        if (ys[j+1] - ys[j] < 0.01f) continue;
        float yc = (ys[j] + ys[j+1]) / 2, start = 0, end = 0; int run = 0;
        for (int i = 0; i + 1 <= nx; i++) {
            int dry = i + 1 < nx && !cut((xs[i] + xs[i+1]) / 2, yc);
            if (dry) { if (!run) { start = xs[i]; run = 1; } end = xs[i+1]; }
            else if (run && (i + 1 >= nx || xs[i+1] - xs[i] > 0.01f)) {
                Mat(soilm); B(start, ys[j], end, ys[j+1], 0, G - 0.25f, soil);
                Mat(topm);  B(start, ys[j], end, ys[j+1], G - 0.25f, G, top);
                run = 0;
            }
        }
    }
}
/* холм: уступы по полметра, по ним можно подняться пешком; края чуть неровные */
static void Hill(float cx, float cy, float rx, float ry, float base, float h, uint32_t c, int m) {
    Mat(m);
    int n = (int)(h / 0.5f);
    for (int k = 0; k < n; k++) {
        float s = sqrtf(1.0f - (float)k / (n + 0.6f)), ax = rx * s, ay = ry * s;
        uint32_t col = (k % 3 == 2) ? c - 0x060604u : c;
        for (float y = -ay; y < ay; y += 1.0f) {
            float t = (y + 0.5f) / ay, w = 1 - t * t; if (w <= 0) continue;
            float hw = ax * sqrtf(w) + 0.6f * sinf((cy + y) * 0.55f + k * 0.4f);
            if (hw < 0.5f) continue;
            float wob = 0.7f * sinf((cy + y) * 0.23f);
            B(floorf((cx + wob - hw) * 4) / 4, cy + y, floorf((cx + wob + hw) * 4) / 4, cy + y + 1.0f, base + k * 0.5f, base + (k + 1) * 0.5f, col);
        }
    }
}

/* ---------- мелочь ---------- */
static void Crate(float x, float y, float z, float s) {
    int m = cur; Mat(M_WOOD);
    B(x - s/2, y - s/2, x + s/2, y + s/2, z, z + s - 0.25f, 0xC8934F);
    B(x - s/2, y - s/2, x + s/2, y + s/2, z + s - 0.25f, z + s, 0x8E6434);
    cur = m;
}
static void Barrel(float x, float y, float z, uint32_t c) {
    int m = cur; Mat(M_METAL);
    B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, z, z + 0.25f, c);
    B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, z + 0.25f, z + 0.5f, 0x3A3A3A);
    B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, z + 0.5f, z + 1.25f, c);
    cur = m;
}
static void Fence(float x0, float y0, float x1, float y1, uint32_t c) {      /* вдоль одной из осей */
    int m = cur; Mat(M_WOOD);
    int ax = x1 - x0 > y1 - y0;
    float a = ax ? x0 : y0, b = ax ? x1 : y1;
    for (float t = a; t < b - 0.25f; t += 2.0f) {
        float e = fminf(b, t + 2.0f);
        if (ax) { B(t, y0, t + 0.25f, y0 + 0.25f, G, G + 1.25f, c); B(t, y0, e, y0 + 0.25f, G + 0.75f, G + 1.0f, c); B(t, y0, e, y0 + 0.25f, G + 0.25f, G + 0.5f, c); }
        else    { B(x0, t, x0 + 0.25f, t + 0.25f, G, G + 1.25f, c); B(x0, t, x0 + 0.25f, e, G + 0.75f, G + 1.0f, c); B(x0, t, x0 + 0.25f, e, G + 0.25f, G + 0.5f, c); }
    }
    cur = m;
}
/* камень / скала из сдвинутых блоков */
static void Rock(float x, float y, float r, float h, uint32_t c) {
    int m = cur; Mat(M_STONE); float z = ground_at(x, y, G + 4);
    B(x - r, y - r * 0.7f, x + r, y + r * 0.7f, z, z + h * 0.55f, c);
    B(x - r * 0.7f, y - r, x + r * 0.75f, y + r * 0.9f, z, z + h * 0.75f, c - 0x0A0A0Au);
    B(x - r * 0.5f, y - r * 0.5f, x + r * 0.4f, y + r * 0.5f, z + h * 0.75f, z + h, c + 0x080808u);
    cur = m;
}

/* ---------- растения: ярусы листвы идут вплотную, без просветов ---------- */
static void Oak(float x, float y, float s, uint32_t leaf) {
    int m = cur; float z = ground_at(x, y, G + 5), t = 2.5f * s;
    Mat(M_WOOD); B(x - 0.5f, y - 0.5f, x + 0.25f, y + 0.25f, z, z + t + 1, 0x6E4E32);
    Mat(M_GRASS);
    B(x - 1.75f * s, y - 1.5f * s, x + 1.5f * s, y + 1.5f * s, z + t, z + t + 0.75f, leaf - 0x081008u);
    B(x - 2.25f * s, y - 2.25f * s, x + 2.25f * s, y + 2.0f * s, z + t + 0.75f, z + t + 2.0f, leaf);
    B(x - 1.75f * s, y - 1.75f * s, x + 2.0f * s, y + 1.75f * s, z + t + 2.0f, z + t + 2.75f, leaf + 0x081408u);
    B(x - 1.0f * s, y - 1.0f * s, x + 1.0f * s, y + 1.0f * s, z + t + 2.75f, z + t + 3.5f, leaf + 0x102008u);
    cur = m;
}
static void Pine(float x, float y, float h, int snow) {
    int m = cur; float z = ground_at(x, y, G + 6);
    Mat(M_WOOD); B(x - 0.25f, y - 0.25f, x + 0.25f, y + 0.25f, z, z + h - 1, 0x5C4030);
    float zz = z + 2.0f; int n = (int)(h - 2);
    for (int i = 0; i < n; i++, zz += 1.0f) {
        float r = 0.5f + 2.0f * (float)(n - i) / n + (i & 1 ? -0.25f : 0.25f);
        Mat(M_GRASS); B(x - r, y - r, x + r, y + r, zz, zz + (snow ? 0.75f : 1.0f), i & 1 ? 0x2F5B40 : 0x3A6B4A);
        if (snow) { Mat(M_SNOW); B(x - r, y - r, x + r, y + r, zz + 0.75f, zz + 1.0f, 0xEEF4FA); }
    }
    Mat(M_GRASS); B(x - 0.25f, y - 0.25f, x + 0.25f, y + 0.25f, zz, zz + 0.75f, 0x3A6B4A);
    cur = m;
}
/* великан джунглей: корни, толстый ствол, сучья и крона на высоте 12-18 м */
static void Giant(float x, float y, float h) {
    int m = cur; float z = ground_at(x, y, G + 4);
    Mat(M_WOOD);
    B(x - 1.0f, y - 1.0f, x + 1.0f, y + 1.0f, z, z + h - 3, 0x6B4B30);
    B(x - 2.25f, y - 0.25f, x + 2.0f, y + 0.25f, z, z + 0.75f, 0x5C3F28); B(x - 0.25f, y - 2.0f, x + 0.25f, y + 2.25f, z, z + 0.75f, 0x5C3F28);
    B(x - 1.5f, y - 0.25f, x + 1.25f, y + 0.25f, z + 0.75f, z + 2.0f, 0x5C3F28); B(x - 0.25f, y - 1.5f, x + 0.25f, y + 1.5f, z + 0.75f, z + 1.75f, 0x5C3F28);
    B(x + 1.0f, y - 0.25f, x + 3.5f, y + 0.25f, z + h - 7, z + h - 6.5f, 0x5C3F28);
    B(x - 3.5f, y - 0.25f, x - 1.0f, y + 0.25f, z + h - 5.5f, z + h - 5, 0x5C3F28);
    Mat(M_GRASS);
    B(x + 2.25f, y - 1.5f, x + 4.75f, y + 1.5f, z + h - 6.5f, z + h - 5.25f, 0x3C8038);
    B(x - 4.75f, y - 1.5f, x - 2.25f, y + 1.5f, z + h - 5, z + h - 3.75f, 0x35752F);
    B(x - 3.5f, y - 3.0f, x + 3.5f, y + 3.0f, z + h - 3.75f, z + h - 3, 0x2A5E28);
    B(x - 4.75f, y - 4.25f, x + 4.5f, y + 4.25f, z + h - 3, z + h - 1.75f, 0x2F6B2E);
    B(x - 3.75f, y - 3.5f, x + 3.75f, y + 3.25f, z + h - 1.75f, z + h - 0.75f, 0x3C8038);
    B(x - 2.0f, y - 2.0f, x + 2.0f, y + 2.0f, z + h - 0.75f, z + h, 0x4E9A42);
    B(x + 3.0f, y + 2.0f, x + 3.25f, y + 2.25f, z + h - 8, z + h - 3, 0x3E6E2A);        /* лианы */
    B(x - 3.25f, y - 2.5f, x - 3.0f, y - 2.25f, z + h - 9.5f, z + h - 3, 0x3E6E2A);
    B(x + 1.5f, y - 3.5f, x + 1.75f, y - 3.25f, z + h - 7, z + h - 3, 0x4A7C30);
    cur = m;
}
static void Palm(float x, float y) {
    int m = cur; float z = ground_at(x, y, G + 3);
    Mat(M_WOOD); B(x - 0.25f, y - 0.25f, x + 0.25f, y + 0.25f, z, z + 5.5f, 0x9C7A4C);
    Mat(M_GRASS);
    B(x - 2.25f, y - 0.25f, x + 2.25f, y + 0.25f, z + 5.25f, z + 5.5f, 0x5E9440);
    B(x - 0.25f, y - 2.25f, x + 0.25f, y + 2.25f, z + 5.25f, z + 5.5f, 0x4F8236);
    B(x - 1.0f, y - 1.0f, x + 1.0f, y + 1.0f, z + 5.5f, z + 6.0f, 0x6AA548);
    cur = m;
}
static void Bush(float x, float y, uint32_t c) {
    int m = cur; float z = ground_at(x, y, G + 4); Mat(M_GRASS);
    B(x - 1.0f, y - 0.75f, x + 1.0f, y + 0.75f, z, z + 0.75f, c);
    B(x - 0.75f, y - 0.5f, x + 0.5f, y + 0.5f, z + 0.75f, z + 1.25f, c + 0x101808u);
    cur = m;
}

/* ---------- стены с проёмами и дома ---------- */
typedef struct { float a, b, bot, top; } Hole;
static void Seg(int ax, float line, float a, float b, float z0, float z1, uint32_t c) {
    if (ax) B(a, line, b, line + 0.5f, z0, z1, c); else B(line, a, line + 0.5f, b, z0, z1, c);
}
/* проёмы перечислены по возрастанию и не пересекаются */
static void Wall(int ax, float line, float a, float b, float z0, float z1, uint32_t c, const Hole *h, int n) {
    float p = a;
    for (int i = 0; i < n; i++) {
        float ha = fmaxf(h[i].a, p), hb = fminf(h[i].b, b);
        if (hb <= ha) continue;
        Seg(ax, line, p, ha, z0, z1, c);
        Seg(ax, line, ha, hb, z0, h[i].bot, c);
        Seg(ax, line, ha, hb, h[i].top, z1, c);
        p = hb;
    }
    Seg(ax, line, p, b, z0, z1, c);
}
/* стена дома: дверь по центру (по желанию) и окна по бокам */
static void Side(int ax, float line, float a, float b, float z, uint32_t c, int door) {
    Hole h[3]; int n = 0; float mid = floorf((a + b) / 2);
    if (b - a >= 10) h[n++] = (Hole){ a + 2.0f, a + 3.5f, z + 1.0f, z + 2.25f };
    if (door) h[n++] = (Hole){ mid - 1.5f, mid + 1.5f, z, z + 2.75f };
    else h[n++] = (Hole){ mid - 1.0f, mid + 1.0f, z + 1.0f, z + 2.25f };
    if (b - a >= 10) h[n++] = (Hole){ b - 3.5f, b - 2.0f, z + 1.0f, z + 2.25f };
    Wall(ax, line, a, b, z, z + FL, c, h, n);
}
enum { R_FLAT, R_GABLE, R_SNOW };
/* дом w x d (не меньше 9 x 10): двери на две стороны улицы, окна, лестницы на этажи, крыша */
static void House(float x, float y, float w, float d, int floors, uint32_t wc, int wm, uint32_t rc, int roof) {
    float x1 = x + w, y1 = y + d, z = G;
    for (int f = 0; f < floors; f++, z += FL) {
        Mat(wm);
        Side(1, y, x, x1, z, wc, f == 0);
        Side(1, y1 - 0.5f, x, x1, z, wc, f == 0);
        Side(0, x, y + 0.5f, y1 - 0.5f, z, wc, 0);
        Side(0, x1 - 0.5f, y + 0.5f, y1 - 0.5f, z, wc, f == 0 && w >= 13);
        /* перекрытие с проёмом над лестницей (лестницы чередуются: запад - восток) */
        int need = f < floors - 1 || roof == R_FLAT;
        float sa = f & 1 ? x1 - 3.0f : x + 0.5f, sb = sa + 2.5f, ya = y + 1.5f, yb = y + 7.75f, zt = z + FL;
        Mat(M_WOOD);
        if (need) {
            Stairs(sa, ya, sb, yb, z, zt, f & 1 ? UP_NY : UP_PY, 0x8E6434);
            B(x, y, sa, y1, zt - 0.25f, zt, 0x9C7450); B(sb, y, x1, y1, zt - 0.25f, zt, 0x9C7450);
            B(sa, y, sb, ya, zt - 0.25f, zt, 0x9C7450); B(sa, yb, sb, y1, zt - 0.25f, zt, 0x9C7450);
        } else B(x, y, x1, y1, zt - 0.25f, zt, 0x9C7450);
    }
    if (roof == R_FLAT) {
        Mat(wm);
        Hole h[1] = { { x + w / 2 - 1.5f, x + w / 2 + 1.5f, z, z + 1 } };
        Wall(1, y, x, x1, z, z + 1.0f, rc, h, 1); Wall(1, y1 - 0.5f, x, x1, z, z + 1.0f, rc, h, 1);
        Wall(0, x, y, y1, z, z + 1.0f, rc, h, 0); Wall(0, x1 - 0.5f, y, y1, z, z + 1.0f, rc, h, 0);
    } else {
        int k = 0;
        for (float in = -0.75f; in < d / 2; in += 0.75f, k++) {
            Mat(M_WOOD); B(x - 0.5f, y + in, x1 + 0.5f, y1 - in, z + k * 0.5f, z + (k + 1) * 0.5f, rc);
            if (roof == R_SNOW) { Mat(M_SNOW); B(x - 0.5f, y + in, x1 + 0.5f, y + in + 0.75f, z + (k + 1) * 0.5f, z + (k + 1) * 0.5f + 0.25f, 0xF2F7FC);
                                  B(x - 0.5f, y1 - in - 0.75f, x1 + 0.5f, y1 - in, z + (k + 1) * 0.5f, z + (k + 1) * 0.5f + 0.25f, 0xF2F7FC); }
        }
        Mat(M_BRICK); B(x1 - 2.5f, y + d * 0.3f, x1 - 1.5f, y + d * 0.3f + 1, z, z + k * 0.5f + 1.25f, 0x7A4A3C);       /* труба */
    }
    /* обстановка: стол и ящик */
    Mat(M_WOOD); B(x + w / 2 + 0.5f, y + d / 2, x + w / 2 + 2.5f, y + d / 2 + 1, G, G + 1.0f, 0x9E6B45);
    Crate(x1 - 1.5f, y1 - 1.5f, G, 1.25f);
}
/* открытый навес на столбах */
static void Shed(float x, float y, float w, float d, uint32_t rc) {
    Mat(M_WOOD);
    for (int i = 0; i < 4; i++) { float px = i & 1 ? x + w - 0.5f : x, py = i & 2 ? y + d - 0.5f : y; B(px, py, px + 0.5f, py + 0.5f, G, G + 3.25f, 0x6E4A32); }
    B(x - 0.5f, y - 0.5f, x + w + 0.5f, y + d + 0.5f, G + 3.25f, G + 3.75f, rc);
}
/* помост на столбах со ступенями (dir - куда поднимается лестница), перила с двух сторон */
static void Platform(float x, float y, float w, float d, float h, int dir, uint32_t c) {
    float z = G + h, run = h * 2.0f;
    Mat(M_WOOD);
    B(x, y, x + w, y + d, z - 0.5f, z, c);
    for (int i = 0; i < 4; i++) { float px = i & 1 ? x + w - 0.5f : x, py = i & 2 ? y + d - 0.5f : y; B(px, py, px + 0.5f, py + 0.5f, G, z - 0.5f, 0x5C3F28); }
    if (dir == UP_PX) Stairs(x - run, y, x, y + 2.75f, G, z, dir, c);
    else if (dir == UP_NX) Stairs(x + w, y, x + w + run, y + 2.75f, G, z, dir, c);
    else if (dir == UP_PY) Stairs(x, y - run, x + 2.75f, y, G, z, dir, c);
    else Stairs(x, y + d, x + 2.75f, y + d + run, G, z, dir, c);
    if (dir <= UP_NX) { B(x, y + d - 0.25f, x + w, y + d, z, z + 1, 0x6E4A30); }
    else { B(x + w - 0.25f, y, x + w, y + d, z, z + 1, 0x6E4A30); }
}

/* ---------- цели, предметы, точки появления ---------- */
static void Spawns(float maxh) {
    for (int i = 0; i < 10; i++) {
        float x = (i - 4.5f) * 2.5f, off = (i & 1) * 2.0f;
        g_spawns[g_spawn_count++] = (SpawnPt){ x, 101 - off, ground_at(x, 101 - off, maxh), 0 };
        g_spawns[g_spawn_count++] = (SpawnPt){ -x, -101 + off, ground_at(-x, -101 + off, maxh), 1 };
    }
    g_spawn_x = g_spawns[8].x; g_spawn_y = g_spawns[8].y; g_spawn_z = g_spawns[8].z;
}
static void Goals(float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz) {
    g_flag[0] = (MapPt){ 0, 93, ground_at(0, 93, G + 0.5f) };
    g_flag[1] = (MapPt){ 0, -93, ground_at(0, -93, G + 0.5f) };
    g_point[0] = (MapPt){ ax, ay, ground_at(ax, ay, G + az) };
    g_point[1] = (MapPt){ bx, by, ground_at(bx, by, G + bz) };
    g_point[2] = (MapPt){ cx, cy, ground_at(cx, cy, G + cz) };
    Spawns(G + 0.5f);
}
/* предметы: x, y, предельная высота над сушей */
static void Items(const float (*it)[3], int n) {
    for (int i = 0; i < n && g_item_count < MAX_ITEMS; i++)
        g_items[g_item_count++] = (Item){ it[i][0], it[i][1], ground_at(it[i][0], it[i][1], G + it[i][2]) + 0.5f, i & 1 ? ITEM_AMMO : ITEM_HEALTH };
}
static void Border(float h, uint32_t c, uint32_t trim, int m) {
    Mat(m);
    B(-HX - 2, HY, HX + 2, HY + 2, 0, G + h, c); B(-HX - 2, -HY - 2, HX + 2, -HY, 0, G + h, c);
    B(HX, -HY, HX + 2, HY, 0, G + h, c); B(-HX - 2, -HY, -HX, HY, 0, G + h, c);
    for (float t = -HX; t < HX; t += 8) { B(t, HY - 0.5f, t + 1, HY, 0, G + h + 0.5f, trim); B(t, -HY, t + 1, -HY + 0.5f, 0, G + h + 0.5f, trim); }
    for (float t = -HY; t < HY; t += 8) { B(HX - 0.5f, t, HX, t + 1, 0, G + h + 0.5f, trim); B(-HX, t, -HX + 0.5f, t + 1, 0, G + h + 0.5f, trim); }
}
/* пара укрытий: низкая стенка и ящики (координаты задаются списком) */
static void Covers(const short (*p)[3], int n, uint32_t wc) {
    for (int i = 0; i < n; i++) {
        float x = p[i][0], y = p[i][1], z = ground_at(x, y, G + 4);
        if (p[i][2] == 0) { Mat(M_STONE); B(x - 2, y - 0.25f, x + 2, y + 0.25f, z, z + 1.25f, wc); }
        else if (p[i][2] == 1) { Mat(M_STONE); B(x - 0.25f, y - 2, x + 0.25f, y + 2, z, z + 1.25f, wc); }
        else if (p[i][2] == 2) { Crate(x, y, z, 1.75f); Crate(x + 1.75f, y, z, 1.25f); }
        else { Barrel(x, y, z, 0x8C4A32); Barrel(x + 1.25f, y + 0.5f, z, 0x4C6B50); }
    }
}

/* ====================== техника ====================== */
static void Wheels(float x, float y, float len, float w, float z) {
    Mat(M_FLAT);
    for (int i = 0; i < 2; i++) { float a = x + 0.5f + i * (len - 2.0f);
        B(a, y - 0.25f, a + 1.0f, y + 0.25f, z, z + 1.0f, 0x202226); B(a, y + w - 0.25f, a + 1.0f, y + w + 0.25f, z, z + 1.0f, 0x202226); }
}
static void Car(float x, float y, uint32_t c) {
    float z = G; Mat(M_METAL);
    B(x, y, x + 4.5f, y + 2.25f, z + 0.5f, z + 1.25f, c);
    B(x + 1.0f, y + 0.25f, x + 3.25f, y + 2.0f, z + 1.25f, z + 1.5f, 0x2B3C4E);
    B(x + 1.0f, y + 0.25f, x + 3.25f, y + 2.0f, z + 1.5f, z + 2.0f, c);
    Wheels(x, y, 4.5f, 2.25f, z);
}
static void Truck(float x, float y, uint32_t c, uint32_t load) {
    float z = G; Mat(M_METAL);
    B(x, y, x + 2.25f, y + 2.75f, z + 0.75f, z + 3.0f, c);
    Mat(M_FLAT); B(x, y + 0.25f, x + 0.25f, y + 2.5f, z + 2.0f, z + 2.75f, 0x2B3C4E);
    Mat(M_METAL);
    B(x + 2.5f, y, x + 7.0f, y + 2.75f, z + 0.75f, z + 1.25f, 0x45494F);
    B(x + 2.5f, y, x + 7.0f, y + 0.25f, z + 1.25f, z + 2.25f, c); B(x + 2.5f, y + 2.5f, x + 7.0f, y + 2.75f, z + 1.25f, z + 2.25f, c);
    B(x + 2.5f, y, x + 2.75f, y + 2.75f, z + 1.25f, z + 2.25f, c); B(x + 6.75f, y, x + 7.0f, y + 2.75f, z + 1.25f, z + 2.25f, c);
    Mat(M_SAND); B(x + 2.75f, y + 0.25f, x + 6.75f, y + 2.5f, z + 1.25f, z + 2.0f, load);
    Wheels(x, y, 7.0f, 2.75f, z);
}
static void Excavator(float x, float y) {
    float z = G; Mat(M_FLAT);
    B(x, y, x + 5, y + 1, z, z + 1, 0x26282C); B(x, y + 2.5f, x + 5, y + 3.5f, z, z + 1, 0x26282C);
    Mat(M_METAL);
    B(x + 0.5f, y + 0.25f, x + 4.0f, y + 3.25f, z + 1, z + 2.25f, 0xE8B020);
    B(x + 2.25f, y + 0.25f, x + 3.75f, y + 1.75f, z + 2.25f, z + 3.75f, 0x2B3C4E); B(x + 2.0f, y + 0.25f, x + 4.0f, y + 1.75f, z + 3.75f, z + 4.0f, 0xE8B020);
    for (int i = 0; i < 4; i++) B(x + 4.0f + i, y + 2.0f, x + 5.25f + i, y + 2.75f, z + 2.0f + i * 0.75f, z + 3.0f + i * 0.75f, 0xD79A10);   /* стрела */
    B(x + 8.0f, y + 2.0f, x + 8.75f, y + 2.75f, z + 1.25f, z + 4.25f, 0xC88A08);                                                       /* рукоять */
    B(x + 7.75f, y + 1.5f, x + 9.25f, y + 3.25f, z, z + 1.25f, 0x45494F);                                                              /* ковш */
}
static void Dozer(float x, float y) {
    float z = G; Mat(M_FLAT);
    B(x, y, x + 4, y + 0.75f, z, z + 1, 0x26282C); B(x, y + 2.25f, x + 4, y + 3, z, z + 1, 0x26282C);
    Mat(M_METAL);
    B(x + 0.5f, y + 0.25f, x + 3.75f, y + 2.75f, z + 1, z + 1.75f, 0xE8B020);
    B(x + 0.5f, y + 0.5f, x + 2.0f, y + 2.5f, z + 1.75f, z + 3.25f, 0x2B3C4E); B(x + 0.25f, y + 0.25f, x + 2.25f, y + 2.75f, z + 3.25f, z + 3.5f, 0xE8B020);
    B(x + 4.5f, y - 0.5f, x + 5.0f, y + 3.5f, z, z + 1.5f, 0x7D848C); B(x + 4.0f, y + 1.25f, x + 4.5f, y + 1.75f, z + 0.5f, z + 1.0f, 0x45494F);
}
static void MobileCrane(float x, float y) {
    Truck(x, y, 0xE8B020, 0x8A7A5A);
    Mat(M_METAL);
    B(x + 3.5f, y + 0.75f, x + 5.0f, y + 2.0f, G + 2.0f, G + 3.5f, 0xE8B020);
    for (int i = 0; i < 9; i++) B(x + 5.0f + i, y + 1.0f, x + 6.25f + i, y + 1.75f, G + 3.0f + i * 0.75f, G + 4.0f + i * 0.75f, 0xD79A10);
    B(x + 14.0f, y + 1.25f, x + 14.25f, y + 1.5f, G + 4.0f, G + 10.0f, 0x202226);
    B(x + 13.0f, y + 0.5f, x + 15.25f, y + 2.25f, G + 3.25f, G + 4.0f, 0x9A9EA6);
}
/* башенный кран: решётчатая мачта, кабина, стрела, противовес, груз на тросе. dir: стрела на восток (+1) или запад */
static void TowerCrane(float x, float y, float h, float arm, int dir) {
    float top = G + h; const uint32_t c = 0xF2B90C, dk = 0x45494F;
    Mat(M_CONCRETE); B(x - 2.5f, y - 2.5f, x + 2.5f, y + 2.5f, G, G + 0.75f, 0x9A968E);
    Mat(M_METAL);
    for (int i = 0; i < 4; i++) { float px = i & 1 ? x + 1.0f : x - 1.25f, py = i & 2 ? y + 1.0f : y - 1.25f; B(px, py, px + 0.25f, py + 0.25f, G, top, c); }
    for (float z = G + 3; z < top; z += 2.25f) {
        B(x - 1.25f, y - 1.25f, x + 1.25f, y - 1.0f, z, z + 0.25f, c); B(x - 1.25f, y + 1.0f, x + 1.25f, y + 1.25f, z, z + 0.25f, c);
        B(x - 1.25f, y - 1.25f, x - 1.0f, y + 1.25f, z, z + 0.25f, c); B(x + 1.0f, y - 1.25f, x + 1.25f, y + 1.25f, z, z + 0.25f, c);
    }
    B(x - 1.5f, y - 1.5f, x + 1.5f, y + 1.5f, top, top + 0.5f, dk);
    B(x - 1.0f, y + 1.5f, x + 1.0f, y + 3.0f, top - 1.25f, top + 0.5f, 0x2B3C4E);                        /* кабина */
    float a = dir > 0 ? x : x - arm, b = dir > 0 ? x + arm : x;
    B(a, y - 0.75f, b, y - 0.5f, top + 0.5f, top + 0.75f, c); B(a, y + 0.5f, b, y + 0.75f, top + 0.5f, top + 0.75f, c);
    B(a, y - 0.25f, b, y + 0.25f, top + 1.75f, top + 2.0f, c);
    for (float t = a; t < b - 0.25f; t += 2.0f) B(t, y - 0.25f, t + 0.25f, y + 0.25f, top + 0.75f, top + 1.75f, c);
    float cw = dir > 0 ? x - 7 : x + 3;
    B(dir > 0 ? x - 7 : x, y - 0.75f, dir > 0 ? x : x + 7, y + 0.75f, top + 0.5f, top + 0.75f, c);
    B(cw, y - 1.0f, cw + 4, y + 1.0f, top - 0.5f, top + 0.5f, 0x8A8A88);
    float hx = x + dir * (arm - 4);
    B(hx, y, hx + 0.25f, y + 0.25f, G + 7, top + 0.5f, 0x202226);
    Mat(M_BRICK); B(hx - 1.25f, y - 0.75f, hx + 1.5f, y + 1.0f, G + 5.5f, G + 7, 0xB0533C);
    Mat(M_WOOD); B(hx - 1.5f, y - 1.0f, hx + 1.75f, y + 1.25f, G + 5.25f, G + 5.5f, 0x8E6434);
}
/* стройматериалы */
static void Pipes(float x, float y) {
    Mat(M_METAL);
    for (int i = 0; i < 4; i++) B(x, y + i, x + 6, y + i + 0.75f, G, G + 0.75f, 0x8C939B);
    for (int i = 0; i < 3; i++) B(x, y + 0.5f + i, x + 6, y + 1.25f + i, G + 0.75f, G + 1.5f, 0x7D848C);
}
static void Pallets(float x, float y) {
    for (int i = 0; i < 3; i++) {
        float px = x + i * 1.75f, h = i == 1 ? 2.0f : 1.25f;
        Mat(M_WOOD); B(px, y, px + 1.5f, y + 1.5f, G, G + 0.25f, 0x8E6434);
        Mat(M_BRICK); B(px + 0.25f, y + 0.25f, px + 1.25f, y + 1.25f, G + 0.25f, G + h, 0xB0533C);
    }
}
static void Rebar(float x, float y) {
    Mat(M_METAL); B(x, y, x + 0.25f, y + 2, G, G + 0.5f, 0x5A5F66); B(x + 6, y, x + 6.25f, y + 2, G, G + 0.5f, 0x5A5F66);
    for (int i = 0; i < 4; i++) B(x - 0.5f, y + i * 0.5f, x + 6.75f, y + i * 0.5f + 0.25f, G + 0.5f, G + 0.75f, 0x8A5A40);
}
/* бытовка: вагончик с дверями; второй этаж - по наружной лестнице */
static void Trailer(float x, float y, uint32_t c, int two) {
    Mat(M_METAL);
    for (int f = 0; f <= two; f++) {
        float z = G + f * 3.0f;
        Hole door[1] = { { x + 3.5f, x + 6.0f, z, z + 2.5f } }, win[2] = { { x + 1, x + 2.5f, z + 1, z + 2 }, { x + 7, x + 8.5f, z + 1, z + 2 } };
        Wall(1, y, x, x + 10, z, z + 2.75f, c, door, 1); Wall(1, y + 3.5f, x, x + 10, z, z + 2.75f, c, win, 2);
        Wall(0, x, y, y + 4, z, z + 2.75f, c, win, 0); Wall(0, x + 9.5f, y, y + 4, z, z + 2.75f, c, win, 0);
        B(x, y, x + 10, y + 4, z + 2.75f, z + 3.0f, 0x45494F);
    }
    if (two) { B(x, y - 2.5f, x + 10, y, G + 2.75f, G + 3.0f, 0x45494F); Stairs(x + 10, y - 2.5f, x + 16, y, G, G + 3.0f, UP_NX, 0x7D848C);
               B(x, y - 2.5f, x + 10, y - 2.25f, G + 3.0f, G + 4.0f, 0x7D848C); }
}
/* недостроенный монолит: колонны, плиты, лестницы */
static void Skeleton(float x, float y, int nx, int ny, int floors) {
    float w = nx * 6.0f, d = ny * 6.0f;
    Mat(M_CONCRETE);
    for (int i = 0; i <= nx; i++) for (int j = 0; j <= ny; j++) B(x + i * 6 - 0.25f, y + j * 6 - 0.25f, x + i * 6 + 0.25f, y + j * 6 + 0.25f, G, G + floors * FL + 1.5f, 0xAEAAA2);
    for (int f = 0; f < floors; f++) {
        float z = G + f * FL, zt = z + FL, sa = f & 1 ? x + w - 4.0f : x + 1.0f, sb = sa + 3, ya = y + 1, yb = y + 7.25f;
        Stairs(sa, ya, sb, yb, z, zt, f & 1 ? UP_NY : UP_PY, 0x9A968E);
        B(x, y, sa, y + d, zt - 0.25f, zt, 0xBCB8B0); B(sb, y, x + w, y + d, zt - 0.25f, zt, 0xBCB8B0);
        B(sa, y, sb, ya, zt - 0.25f, zt, 0xBCB8B0); B(sa, yb, sb, y + d, zt - 0.25f, zt, 0xBCB8B0);
        /* где-то уже стоят стены, где-то только ограждение */
        Hole h[2] = { { x + 2, x + 5, z, z + 2.75f }, { x + w - 5, x + w - 2, z, z + 2.75f } };
        if (f == 0) { Mat(M_BRICK); Wall(1, y, x, x + w * 0.5f, z, zt - 0.25f, 0xB0533C, h, 1); Wall(1, y + d - 0.5f, x, x + w, z, zt - 0.25f, 0xB0533C, h, 2); Mat(M_CONCRETE); }
        B(x, y + d - 0.25f, x + w, y + d, zt, zt + 1.0f, 0xE8842C); B(x, y, x + w, y + 0.25f, zt, zt + 1.0f, 0xE8842C);
    }
}

/* ====================== 1. ПРИГОРОД ====================== */
static void big_suburbia(void) {
    g_theme = (Theme){ 0x6F9A48, 0x5E9EE6, 0xD8E8F4, M_GRASS, -0.4f, 0.75f, 0.45f, {0.66f, 0.6f, 0.48f}, {0.55f, 0.58f, 0.68f}, 60, 190, 0.55f, 0.62f };
    G = 0;
    Border(4, 0xB89468, 0x8A6A45, M_WOOD);
    /* улицы, тротуары, разметка */
    Mat(M_ASPHALT);
    B(-90, -46, 90, -36, 0, 0.25f, 0x55585E); B(-90, 34, 90, 44, 0, 0.25f, 0x55585E); B(-7, -85, 3, 85, 0, 0.25f, 0x55585E);
    Mat(M_FLAT);
    for (float x = -86; x < 86; x += 8) { B(x, -41.25f, x + 4, -40.75f, 0.25f, 0.3f, 0xF2D25A); B(x, 38.75f, x + 4, 39.25f, 0.25f, 0.3f, 0xF2D25A); }
    for (float y = -80; y < 80; y += 8) B(-2.25f, y, -1.75f, y + 4, 0.25f, 0.3f, 0xE8E8E8);
    /* жилые дома */
    static const struct { short x, y, w, d, f; uint32_t wc, rc; char m, roof; } H[] = {
        {-78, 50, 14, 12, 2, 0x8FB4D9, 0x6B4A44, M_WOOD, R_GABLE}, {-52, 52, 12, 11, 1, 0xE8DCC0, 0x9A3B32, M_PLASTER, R_GABLE},
        {-30, 49, 15, 12, 2, 0xC86E58, 0x45494F, M_BRICK, R_FLAT},  {14, 50, 13, 12, 2, 0xD9E2EA, 0x3E6E5E, M_WOOD, R_GABLE},
        {38, 53, 12, 10, 1, 0x9AB88A, 0x6B4A44, M_WOOD, R_GABLE},   {62, 49, 15, 13, 2, 0xE8CFA0, 0x8A4A3A, M_PLASTER, R_FLAT},
        {-70, 70, 12, 11, 2, 0xD9C27A, 0x45494F, M_WOOD, R_GABLE},  {-40, 72, 13, 11, 1, 0xB8C8D8, 0x9A3B32, M_PLASTER, R_GABLE},
        {30, 72, 14, 12, 2, 0x8FB4D9, 0x8A4A3A, M_WOOD, R_FLAT},    {60, 72, 12, 11, 1, 0xC86E58, 0x3E6E5E, M_BRICK, R_GABLE},
        {-80, -64, 13, 12, 2, 0xE8DCC0, 0x45494F, M_PLASTER, R_FLAT}, {-56, -62, 12, 11, 1, 0x9AB88A, 0x9A3B32, M_WOOD, R_GABLE},
        {-32, -65, 15, 12, 2, 0x8FB4D9, 0x6B4A44, M_WOOD, R_GABLE},   {16, -63, 12, 11, 2, 0xD9C27A, 0x8A4A3A, M_PLASTER, R_GABLE},
        {40, -66, 14, 13, 2, 0xD9E2EA, 0x45494F, M_WOOD, R_FLAT},     {66, -62, 13, 11, 1, 0xC86E58, 0x6B4A44, M_BRICK, R_GABLE},
        {-66, -86, 14, 12, 2, 0xB8C8D8, 0x9A3B32, M_WOOD, R_GABLE},   {-36, -84, 12, 10, 1, 0xE8CFA0, 0x3E6E5E, M_PLASTER, R_GABLE},
        {26, -86, 13, 12, 2, 0x9AB88A, 0x45494F, M_WOOD, R_GABLE},    {56, -84, 15, 11, 1, 0xE8DCC0, 0x8A4A3A, M_PLASTER, R_FLAT},
        {-82, -6, 14, 12, 2, 0xC86E58, 0x45494F, M_BRICK, R_FLAT},    {-82, 16, 12, 11, 1, 0xD9E2EA, 0x9A3B32, M_WOOD, R_GABLE},
        {68, 14, 14, 12, 2, 0xD9C27A, 0x6B4A44, M_WOOD, R_GABLE},     {-30, -28, 13, 11, 2, 0xE8DCC0, 0x8A4A3A, M_PLASTER, R_GABLE},
        {20, 18, 13, 11, 2, 0x8FB4D9, 0x45494F, M_WOOD, R_FLAT},      {-30, 16, 12, 11, 1, 0x9AB88A, 0x6B4A44, M_WOOD, R_GABLE},
    };
    for (int i = 0; i < N(H); i++) House(H[i].x, H[i].y, H[i].w, H[i].d, H[i].f, H[i].wc, H[i].m, H[i].rc, H[i].roof);
    /* B: школа в центре */
    House(12, -24, 24, 16, 2, 0xB0533C, M_BRICK, 0x5A5F66, R_FLAT);
    Mat(M_FLAT); B(18, -8, 30, -7.75f, 3.5f, 4.75f, 0xE8E8E8); B(20, -7.75f, 28, -7.5f, 4.0f, 4.25f, 0x3A6EA5);
    /* C: заправка с магазином */
    Mat(M_CONCRETE); B(46, -30, 72, -6, 0, 0.25f, 0xA8A49C);
    House(70, -28, 14, 13, 1, 0xE8E8E8, M_PLASTER, 0xC0392B, R_FLAT);
    Mat(M_METAL);
    B(49, -24, 49.75f, -23.25f, 0, 4.5f, 0xE8E8E8); B(62, -24, 62.75f, -23.25f, 0, 4.5f, 0xE8E8E8);
    B(49, -12, 49.75f, -11.25f, 0, 4.5f, 0xE8E8E8); B(62, -12, 62.75f, -11.25f, 0, 4.5f, 0xE8E8E8);
    B(46.5f, -26, 65.5f, -9, 4.5f, 5.25f, 0xC0392B);
    for (int i = 0; i < 3; i++) { float x = 51 + i * 4.0f; B(x, -18, x + 1, -16.5f, 0.25f, 1.75f, 0xC0392B); B(x, -18, x + 1, -16.5f, 1.75f, 2.25f, 0xE8E8E8); }
    /* A: водонапорная башня в парке */
    Mat(M_METAL);
    for (int i = 0; i < 4; i++) { float px = i & 1 ? -53.0f : -61, py = i & 2 ? 0.0f : -8; B(px, py, px + 0.75f, py + 0.75f, 0, 11, 0x7D848C); }
    B(-62, -9, -51.25f, 1.75f, 11, 11.5f, 0x5E646C); B(-61, -8, -52.25f, 0.75f, 11.5f, 15.5f, 0xB8C8D8); B(-59.5f, -6.5f, -53.75f, -0.75f, 15.5f, 16.25f, 0x9A3B32);
    Platform(-50, -12, 7, 8, 3.25f, UP_PY, 0xA8784A); Platform(-70, 3, 8, 6, 3.25f, UP_PX, 0xA8784A);
    /* детская площадка и фонтан */
    Mat(M_STONE); B(-46, 8, -38, 16, 0, 0.75f, 0xB7B2A6); B(-43, 11, -41, 13, 0.75f, 2.5f, 0x8E897F);
    Mat(M_METAL); B(-66, 16, -65.5f, 16.5f, 0, 2.5f, 0x3A6EA5); B(-60, 16, -59.5f, 16.5f, 0, 2.5f, 0x3A6EA5); B(-66, 16, -59.5f, 16.5f, 2.5f, 2.75f, 0xF2C230);
    /* транспорт */
    Car(-60, -44, 0x3A6EA5); Car(-20, -39, 0xC0392B); Car(30, -45, 0x2E7D4F); Car(56, 35, 0xE8E8E8); Car(-44, 40, 0xF2C230); Car(10, 36, 0x45494F);
    Car(52, -22, 0x9A3B32); Truck(-74, 36, 0x3A6EA5, 0x8E6434); Truck(68, -44, 0xC0392B, 0xC9B78F);
    Mat(M_METAL); B(-6, -14, -2, 2, 0.75f, 3.75f, 0xF2C230); B(-6, -14, -2, 2, 0.25f, 0.75f, 0x222222); Mat(M_FLAT); B(-6.25f, -13, -6, 1, 2.0f, 3.0f, 0x2B3C4E); B(-2, -13, -1.75f, 1, 2.0f, 3.0f, 0x2B3C4E);
    /* заборы дворов с калитками */
    Fence(-62, 64, -46, 64.25f, 0xE9E4D8); Fence(-40, 65, -18, 65.25f, 0xE9E4D8); Fence(14, 65, 32, 65.25f, 0xE9E4D8); Fence(48, 66, 58, 66.25f, 0xE9E4D8);
    Fence(-64, -50, -42, -49.75f, 0xE9E4D8); Fence(-26, -50, -12, -49.75f, 0xE9E4D8); Fence(14, -50, 36, -49.75f, 0xE9E4D8); Fence(46, -50, 62, -49.75f, 0xE9E4D8);
    Fence(-64, 20, -63.75f, 32, 0x9B5E43); Fence(40, 8, 40.25f, 30, 0x9B5E43); Fence(-16, -30, -15.75f, -8, 0x9B5E43); Fence(8, 8, 8.25f, 30, 0x9B5E43);
    static const short T[][2] = {{-86,46},{-62,46},{-10,48},{8,62},{30,47},{56,62},{84,62},{-86,86},{-52,88},{-22,66},{18,86},{52,90},{84,90},{-86,-50},{-44,-54},{-14,-52},{10,-52},{34,-52},{86,-54},{-86,-92},{-48,-94},{-18,-92},{14,-94},{44,-96},{82,-92},
        {-72,-24},{-64,-28},{-44,-26},{-70,28},{-48,28},{-56,26},{-42,-2},{40,2},{46,16},{58,6},{60,26},{84,-2},{84,30},{-16,6},{-16,28},{44,-6},{-84,30},{80,44},{-24,92},{26,94}};
    for (int i = 0; i < N(T); i++) Oak(T[i][0], T[i][1], i % 3 == 0 ? 1.25f : 1.0f, i % 2 ? 0x457A30 : 0x5A8A34);
    static const short C[][3] = {{-12,80,0},{12,78,0},{0,62,2},{-20,58,3},{20,40,2},{-50,40,1},{48,40,0},{0,26,0},{-4,-30,2},{-22,-42,3},{40,-40,2},{0,-62,0},{-12,-78,0},{12,-80,2},
        {-60,8,0},{-36,-10,1},{-20,0,2},{4,10,1},{44,-24,3},{66,-2,0},{76,4,2},{58,-34,0},{-76,-40,2},{74,40,3},{-20,30,0},{32,6,2}};
    Covers(C, N(C), 0x9A968E);
    Goals(-57, -4, 0.5f, 0, 14, 0.5f, 56, -15, 0.5f);
    static const float IT[][3] = {{-71,56,1},{-23,55,4},{20,56,1},{68,55,8},{-64,76,4},{36,78,1},{-74,-58,8},{-25,-59,1},{46,-60,8},{72,-57,1},{-59,-80,4},{32,-80,1},
        {-75,0,4},{24,-16,1},{24,-16,4},{24,-16,8},{77,-21,1},{-46,-8,4},{-66,6,4},{-42,18,1},{26,23,8},{-24,22,1},{75,20,4},{-23,-22,1},{56,-20,1},{0,48,1},{0,-48,1},{-84,40,1},{84,-40,1}};
    Items(IT, N(IT));
}

/* ====================== 2. ДВА ЗАМКА ====================== */
/* круглая (квадратная) башня с лестницей на верхнюю площадку */
static void Turret(float x, float y, float h, uint32_t c, uint32_t roof) {
    float z = G;
    Mat(M_STONE);
    Hole door[1] = { { y + 2.0f, y + 4.5f, z, z + 2.75f } };
    Wall(0, x, y, y + 7, z, z + h, c, door, 1); Wall(0, x + 6.5f, y, y + 7, z, z + h, c, door, 1);
    Wall(1, y, x, x + 7, z, z + h, c, door, 0); Wall(1, y + 6.5f, x, x + 7, z, z + h, c, door, 0);
    for (int i = 0; i < 4; i++) { float px = i & 1 ? x + 5.5f : x, py = i & 2 ? y + 5.5f : y; B(px, py, px + 1.5f, py + 1.5f, z + h, z + h + 3.0f, c); }
    B(x - 0.5f, y - 0.5f, x + 7.5f, y + 7.5f, z + h + 3.0f, z + h + 3.5f, roof);
    B(x + 1.0f, y + 1.0f, x + 6.0f, y + 6.0f, z + h + 3.5f, z + h + 4.5f, roof);
    B(x + 2.5f, y + 2.5f, x + 4.5f, y + 4.5f, z + h + 4.5f, z + h + 5.5f, roof);
}
/* замок: стены 7 м с боевым ходом, ворота с двух сторон, лестницы на стены, донжон. s: 1 - синие (юг), -1 - красные */
static void Castle(float cy, int s, uint32_t stone, uint32_t flag) {
    float x0 = -30, x1 = 30, y0 = cy - 18, y1 = cy + 18, h = 5.0f;
    Mat(M_STONE);
    Hole front[3] = { { -20, -16, G, G + 3.25f }, { -3, 3, G, G + 3.75f }, { 16, 20, G, G + 3.25f } };
    Hole side[1] = { { cy - 2, cy + 2, G, G + 3.25f } };
    Wall(1, y0, x0, x1, G, G + h, stone, front, 3); Wall(1, y1 - 0.5f, x0, x1, G, G + h, stone, front, 3);
    Wall(0, x0, y0, y1, G, G + h, stone, side, 1); Wall(0, x1 - 0.5f, y0, y1, G, G + h, stone, side, 1);
    B(x0, y0 + 0.5f, x1, y0 + 3.0f, G + h - 0.5f, G + h, 0x8E897F); B(x0, y1 - 3.0f, x1, y1 - 0.5f, G + h - 0.5f, G + h, 0x8E897F);
    for (float x = x0; x < x1 - 1; x += 3) { B(x, y0, x + 1.5f, y0 + 0.5f, G + h, G + h + 1.0f, stone); B(x, y1 - 0.5f, x + 1.5f, y1, G + h, G + h + 1.0f, stone); }
    Stairs(-14, y0 + 3.0f, -4, y0 + 5.75f, G, G + h, UP_NX, 0x9A968E); Stairs(4, y1 - 5.75f, 14, y1 - 3.0f, G, G + h, UP_PX, 0x9A968E);
    Turret(x0 - 3, y0 - 3, 7, stone, flag); Turret(x1 - 4, y0 - 3, 7, stone, flag);
    Turret(x0 - 3, y1 - 4, 7, stone, flag); Turret(x1 - 4, y1 - 4, 7, stone, flag);
    Mat(M_FLAT);
    float wy = s > 0 ? y0 - 0.25f : y1;
    B(-8, wy, -5, wy + 0.25f, G + 2.0f, G + 4.5f, flag); B(5, wy, 8, wy + 0.25f, G + 2.0f, G + 4.5f, flag);
}
static void big_forts(void) {
    g_theme = (Theme){ 0x6E8A4E, 0x6E90C8, 0xC3D2DE, M_GRASS, 0.35f, 0.68f, -0.5f, {0.62f, 0.56f, 0.46f}, {0.56f, 0.6f, 0.7f}, 60, 190, 0.6f, 0.76f };
    G = 2.5f;
    Pool(-90, -13, -44, 3); Pool(-44, -10, -10, 8); Pool(-10, -7, 22, 11); Pool(22, -10, 56, 8); Pool(56, -15, 90, 3);
    Land(0x6E5238, M_STONE, 0x6E8A4E, M_GRASS);
    Border(7, 0x8A8378, 0x6D675E, M_STONE);
    /* B: большой каменный мост с башенками; боковые - деревянные */
    Mat(M_STONE);
    B(1, -8, 11, 12, G - 0.5f, G, 0x9A9286);
    B(1, -8, 1.5f, 12, G, G + 1.25f, 0x8E897F); B(10.5f, -8, 11, 12, G, G + 1.25f, 0x8E897F);
    for (float y = -5; y < 10; y += 6) { B(2, y, 3.5f, y + 2, 0, G - 0.5f, 0x7E786E); B(8.5f, y, 10, y + 2, 0, G - 0.5f, 0x7E786E); }
    Mat(M_WOOD);
    B(-68, -14, -63, 4, G - 0.25f, G, 0x8C6440); B(-31, -11, -27, 9, G - 0.25f, G, 0x8C6440);
    B(36, -11, 40, 9, G - 0.25f, G, 0x8C6440); B(70, -16, 75, 4, G - 0.25f, G, 0x8C6440);
    Stairs(-52, -2, -48, 3, 0, G, UP_PY, 0x8E897F); Stairs(48, -10, 52, -5, 0, G, UP_NY, 0x8E897F);
    Stairs(-18, -10, -14, -5, 0, G, UP_NY, 0x8E897F); Stairs(14, 6, 18, 11, 0, G, UP_PY, 0x8E897F);
    Castle(70, 1, 0xB7B2A6, 0x4A78B5); Castle(-70, -1, 0xA8A092, 0xB5524A);
    /* A: водяная мельница на западном берегу */
    House(-70, 10, 14, 12, 2, 0xD9C9A8, M_PLASTER, 0x7C3A2E, R_GABLE);
    Mat(M_WOOD);
    B(-55.5f, 4, -54.5f, 12, G - 1.0f, G + 5.0f, 0x6E4A32); B(-55.5f, 1, -54.5f, 15, G + 1.5f, G + 2.5f, 0x6E4A32); B(-56, 7.5f, -54, 8.5f, G + 1.5f, G + 2.5f, 0x45494F);
    /* C: деревня на восточном берегу: часовня и дома */
    House(52, -34, 13, 12, 2, 0xD9C9A8, M_PLASTER, 0x6B4A44, R_GABLE);
    House(70, -36, 12, 11, 1, 0xC9B78F, M_WOOD, 0x8A4A3A, R_GABLE);
    House(34, -38, 12, 11, 1, 0xD6C496, M_PLASTER, 0x45494F, R_GABLE);
    Mat(M_STONE); B(72, -22, 77, -17, G, G + 9, 0x9A9286); B(73, -21, 76, -18, G + 9, G + 11, 0x7C3A2E); B(74, -20, 75, -19, G + 11, G + 13, 0x7C3A2E);
    static const struct { short x, y, w, d, f; uint32_t wc; char roof; } H[] = {
        {-84, 26, 12, 11, 1, 0xC9B78F, R_GABLE}, {-60, 30, 13, 11, 2, 0xD9C9A8, R_GABLE}, {-38, 18, 12, 11, 1, 0xB8A888, R_GABLE},
        {34, 24, 14, 12, 2, 0xD6C496, R_FLAT},   {60, 18, 12, 11, 1, 0xC9B78F, R_GABLE},  {70, 36, 13, 11, 2, 0xD9C9A8, R_GABLE},
        {-82, -34, 13, 11, 2, 0xD6C496, R_GABLE}, {-58, -38, 12, 11, 1, 0xC9B78F, R_GABLE}, {-30, -30, 13, 12, 2, 0xB8A888, R_FLAT},
        {44, 52, 12, 11, 1, 0xD9C9A8, R_GABLE},  {-62, 62, 13, 11, 1, 0xC9B78F, R_GABLE}, {46, -66, 12, 11, 1, 0xD6C496, R_GABLE},
        {-60, -68, 13, 11, 2, 0xD9C9A8, R_GABLE}, {66, -74, 13, 11, 1, 0xB8A888, R_GABLE}, {68, 72, 12, 11, 2, 0xD6C496, R_GABLE},
    };
    for (int i = 0; i < N(H); i++) House(H[i].x, H[i].y, H[i].w, H[i].d, H[i].f, H[i].wc, i & 1 ? M_WOOD : M_PLASTER, i % 3 ? 0x6B4A44 : 0x8A4A3A, H[i].roof);
    Hill(-12, 30, 11, 9, G, 3.5f, 0x5F8442, M_GRASS); Hill(22, -30, 12, 9, G, 4.0f, 0x5F8442, M_GRASS);
    Hill(-76, 56, 11, 13, G, 4.5f, 0x668C48, M_GRASS); Hill(78, 60, 10, 12, G, 4.0f, 0x668C48, M_GRASS);
    Hill(-78, -58, 10, 13, G, 4.0f, 0x668C48, M_GRASS); Hill(34, -86, 9, 11, G, 3.0f, 0x668C48, M_GRASS);
    static const short T[][2] = {{-86,14},{-80,42},{-70,44},{-46,34},{-44,48},{-24,46},{24,44},{46,40},{56,40},{84,14},{86,46},{-86,-20},{-70,-46},{-44,-46},{-22,-46},{14,-46},{40,-50},{62,-52},{86,-48},
        {-86,84},{-52,90},{-42,76},{40,82},{56,88},{84,90},{-84,-86},{-46,-90},{-48,-60},{42,-78},{84,-84},{-4,44},{6,-44},{-70,-24},{82,-22},{26,16},{-20,18}};
    for (int i = 0; i < N(T); i++) if (i % 3 == 2) Pine(T[i][0], T[i][1], 8, 0); else Oak(T[i][0], T[i][1], 1.25f, 0x457A30);
    Rock(-12, 30, 1.5f, 2, 0x8D8880); Rock(22, -30, 2, 2.5f, 0x8D8880); Rock(-76, 56, 2, 2.5f, 0x8D8880); Rock(16, 26, 1.75f, 2.25f, 0x8D8880);
    Rock(-40, -18, 2, 2.5f, 0x8D8880); Rock(44, 16, 1.5f, 2, 0x8D8880); Rock(-6, -22, 1.5f, 1.75f, 0x8D8880); Rock(64, -10, 2, 2.0f, 0x8D8880);
    Fence(-46, 30, -26, 30.25f, 0x8A6A45); Fence(30, 38, 52, 38.25f, 0x8A6A45); Fence(-72, -22, -50, -21.75f, 0x8A6A45); Fence(46, -20, 66, -19.75f, 0x8A6A45);
    static const short C[][3] = {{-10,46,0},{12,42,2},{0,28,0},{-26,36,3},{28,30,1},{-52,18,2},{50,30,0},{-4,18,2},{18,16,0},{-14,-20,0},{14,-20,3},{-40,-36,2},{0,-36,0},{-12,-44,1},{20,-48,2},
        {-66,-14,1},{62,-24,2},{80,-10,0},{-80,10,2},{40,-20,1},{-48,-22,3},{-14,70,2},{14,66,3},{-10,-66,2},{16,-72,3},{-40,66,0},{40,-62,0},{38,66,1},{-38,-70,1}};
    Covers(C, N(C), 0x8E897F);
    Goals(-52, 17, 0.5f, 6, 2, 0.5f, 58, -18, 0.5f);
    static const float IT[][3] = {{-63,16,0.5f},{-63,16,4},{59,-28,0.5f},{-24,-24,4},{41,30,4},{-78,31,1},{-32,23,1},{65,23,1},{76,41,4},{-76,-28,4},{-52,-32,1},{77,-31,1},
        {-18,57,5.5f},{18,83,5.5f},{18,-57,5.5f},{-18,-83,5.5f},{-10,70,1},{10,-70,1},{6,2,0.5f},{-29,0,0.5f},{38,0,0.5f},{-65,-4,0.5f},{72,-6,0.5f},{-55,68,1},{52,58,1},{52,-60,1},{-54,-62,4},{-12,30,6},{22,-30,6}};
    Items(IT, N(IT));
}

/* ====================== 3. СТРОЙКА ====================== */
static void big_build(void) {
    g_theme = (Theme){ 0x9A8A6E, 0x6E94C0, 0xD8C8A8, M_SAND, 0.6f, 0.6f, 0.35f, {0.72f, 0.58f, 0.4f}, {0.52f, 0.56f, 0.66f}, 60, 190, 0.45f, 0.72f };
    G = 2.5f;
    Pit(-78, -26, -36, 22);                              /* A: котлован */
    Land(0x7A6248, M_STONE, 0x9A8A6E, M_SAND);
    Border(3.5f, 0x3E6E9E, 0xE8842C, M_METAL);
    /* котлован: дно, фундаменты, спуски */
    Mat(M_SAND); B(-78, -26, -36, 22, 0, 0.25f, 0x7A6248);
    Stairs(-74, 14, -70, 22, 0.25f, G, UP_PY, 0x8A7458); Stairs(-44, -26, -40, -18, 0.25f, G, UP_NY, 0x8A7458);
    Stairs(-78, -20, -70, -16, 0.25f, G, UP_NX, 0x8A7458); Stairs(-44, 8, -36, 12, 0.25f, G, UP_PX, 0x8A7458);
    Mat(M_CONCRETE);
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { float x = -72 + i * 9.0f, y = -18 + j * 10.0f;
        if ((i == 1 && j == 1) || (i == 2 && j == 2)) continue;
        B(x, y, x + 2, y + 2, 0.25f, 0.75f, 0x9A968E); B(x + 0.5f, y + 0.5f, x + 1.5f, y + 1.5f, 0.75f, (i + j) % 3 ? 3.25f : 1.5f, 0xAEAAA2); }
    Mat(M_WOOD); B(-60, -26, -56, 22, G - 0.25f, G, 0x8C6440);          /* мостки через котлован */
    /* B: главный корпус в 4 этажа; рядом ещё два каркаса */
    Skeleton(-12, -18, 4, 5, 4);
    Skeleton(38, 34, 4, 3, 3);
    Skeleton(-54, -74, 3, 3, 2);
    /* C: склад материалов под навесами */
    Shed(46, -34, 14, 10, 0x5E646C); Shed(64, -20, 12, 14, 0x5E646C); Shed(44, -6, 10, 10, 0x8A4A3A);
    Pallets(48, -32); Pallets(66, -16); Pipes(64, -9); Rebar(46, -3);
    TowerCrane(-24, 26, 17, 30, 1);
    TowerCrane(30, -30, 18, 34, -1);
    TowerCrane(68, 24, 15, 26, -1);
    Excavator(-84, -40); Excavator(-52, 34); Excavator(56, 8); Dozer(20, 26); Dozer(-30, -40); Dozer(72, -44);
    MobileCrane(-44, 46); MobileCrane(18, -52);
    Truck(-20, 48, 0xC0392B, 0xC9A86A); Truck(48, 20, 0x3A6EA5, 0x8A7458); Truck(-76, -46, 0xE8E8E8, 0xC9A86A); Truck(14, 68, 0xE8842C, 0x7D848C); Truck(-12, -68, 0x2E7D4F, 0xC9A86A);
    /* песок и щебень */
    Hill(-62, 56, 9, 8, G, 3.5f, 0xD6B87A, M_SAND); Hill(-28, 62, 6, 6, G, 2.5f, 0x8A8E96, M_STONE); Hill(28, 4, 7, 9, G, 3.0f, 0xD6B87A, M_SAND);
    Hill(62, -68, 9, 8, G, 3.5f, 0x8A7458, M_SAND); Hill(-26, -20, 5, 7, G, 2.0f, 0x8A8E96, M_STONE); Hill(70, 58, 8, 9, G, 3.0f, 0xD6B87A, M_SAND);
    /* бытовки на базах и у забора */
    Trailer(-40, 90, 0x4A78B5, 1); Trailer(22, 92, 0x4A78B5, 1); Trailer(-16, 80, 0x4A78B5, 0); Trailer(8, 80, 0xE8E8E8, 0);
    Trailer(-42, -96, 0xB5524A, 1); Trailer(22, -98, 0xB5524A, 1); Trailer(-18, -84, 0xB5524A, 0); Trailer(6, -84, 0xE8E8E8, 0);
    Trailer(-78, 66, 0xE8E8E8, 1); Trailer(56, 76, 0xE8842C, 0); Trailer(-82, -72, 0xE8842C, 0); Trailer(64, -92, 0xE8E8E8, 1);
    /* леса вдоль стен корпуса */
    Platform(16, -14, 4, 20, 3.25f, UP_PY, 0xA8784A); Platform(-18, -2, 4, 16, 3.25f, UP_NY, 0xA8784A);
    Platform(62, 36, 6, 8, 3.25f, UP_NY, 0xA8784A);
    static const short P[][2] = {{-6,40},{-70,40},{34,66},{-48,74},{-8,-44},{40,-52},{-68,-88},{76,4},{24,-78},{-34,8}};
    for (int i = 0; i < N(P); i++) { if (i % 3 == 0) Pipes(P[i][0], P[i][1]); else if (i % 3 == 1) Pallets(P[i][0], P[i][1]); else Rebar(P[i][0], P[i][1]); }
    /* временные ограждения и бетонные блоки */
    Mat(M_METAL);
    B(-4, 34, 16, 34.25f, G, G + 2, 0x8C939B); B(24, 46, 24.25f, 64, G, G + 2, 0x8C939B); B(-34, -56, -14, -55.75f, G, G + 2, 0x8C939B);
    B(30, -68, 30.25f, -48, G, G + 2, 0x8C939B); B(-34, 34, -33.75f, 50, G, G + 2, 0x8C939B); B(42, 4, 54, 4.25f, G, G + 2, 0x8C939B);
    static const short C[][3] = {{-14,68,0},{6,60,2},{-6,54,3},{36,58,0},{-58,28,2},{-32,40,0},{18,40,1},{50,56,2},{80,40,0},{-84,10,2},{-30,-6,1},{24,-6,2},{-20,-34,0},{6,-32,2},{14,-42,3},
        {-60,-40,0},{-40,-58,2},{4,-58,0},{44,-64,3},{78,-22,1},{40,-22,1},{-10,-76,2},{14,-70,0},{-70,-60,3},{76,-60,2},{-80,44,3},{-20,76,2},{40,78,0}};
    Covers(C, N(C), 0xAEAAA2);
    Goals(-58, -2, 4, 0, -3, 0.5f, 56, -18, 0.5f);
    static const float IT[][3] = {{-68,6,0},{-46,-6,0},{-58,16,0.5f},{0,-3,1},{0,-3,4},{6,6,8},{6,6,11},{50,40,4},{50,40,7},{-46,-66,4},{52,-29,1},{70,-10,1},{49,-1,1},
        {-35,88,4},{27,90,4},{-37,-98,4},{27,-99,4},{-73,64,4},{69,-94,4},{65,40,4},{18,-4,4},{-16,6,4},{-62,56,6},{28,4,6},{62,-68,6},{-24,44,1},{34,-44,1},{-70,30,1}};
    Items(IT, N(IT));
}

/* ====================== 4. СНЕЖНАЯ ДЕРЕВНЯ ====================== */
static void big_ice(void) {
    g_theme = (Theme){ 0xE8F0F8, 0x7FA6D8, 0xDCE6F0, M_SNOW, -0.55f, 0.5f, -0.4f, {0.56f, 0.52f, 0.44f}, {0.58f, 0.64f, 0.78f}, 45, 165, 0.75f, 0.58f };
    G = 0;
    Border(5, 0x8B94A2, 0xE8EEF6, M_STONE);
    /* расчищенные дороги и замёрзший пруд с мостиком */
    Mat(M_STONE); B(-3, -84, 3, 84, 0, 0.25f, 0xA8AEB8); B(-78, -3, 78, 3, 0, 0.25f, 0xA8AEB8); B(-78, 45, 78, 49, 0, 0.25f, 0xA8AEB8); B(-78, -49, 78, -45, 0, 0.25f, 0xA8AEB8);
    Mat(M_WATER); B(16, 10, 44, 34, 0, 0.25f, 0xA9D8EE); B(20, 6, 40, 10, 0, 0.25f, 0xA9D8EE); B(22, 34, 36, 38, 0, 0.25f, 0xA9D8EE);
    Mat(M_WOOD); B(28, 4, 32, 40, 0.75f, 1.0f, 0x9A6E48); Stairs(28, 1.5f, 32, 4, 0, 1.0f, UP_PY, 0x9A6E48); Stairs(28, 40, 32, 42.5f, 0, 1.0f, UP_NY, 0x9A6E48);
    /* B: церковь с колокольней */
    House(-30, -24, 16, 24, 1, 0xD9E2EA, M_PLASTER, 0x3E5C8A, R_SNOW);
    Mat(M_STONE);
    Hole door[1] = { { -25, -19.0f, 0, 3.25f } };
    Wall(1, 0, -26, -18, 0, 11, 0x9AA2AE, door, 1); Wall(1, 6.5f, -26, -18, 0, 11, 0x9AA2AE, door, 1);
    Wall(0, -26, 0.5f, 6.5f, 0, 11, 0x9AA2AE, door, 0); Wall(0, -18.5f, 0.5f, 6.5f, 0, 11, 0x9AA2AE, door, 0);
    B(-26.5f, -0.5f, -17.5f, 7.5f, 11, 11.5f, 0x7A828E);
    Mat(M_WOOD); for (int i = 0; i < 4; i++) { float r = 4.0f - i; B(-22 - r, 3.5f - r, -22 + r, 3.5f + r, 11.5f + i * 1.5f, 13.0f + i * 1.5f, 0x3E5C8A); }
    Mat(M_METAL); B(-22.25f, 3.25f, -21.75f, 3.75f, 17.5f, 20, 0xE0B040); B(-23, 3.25f, -21, 3.75f, 18.75f, 19.25f, 0xE0B040);
    /* A: таверна, рядом кузница с горном */
    House(-70, 8, 18, 14, 2, 0x8E5C40, M_WOOD, 0x6E4A32, R_SNOW);
    Mat(M_FLAT); B(-52, 12, -51, 16, 3.5f, 4.75f, 0xE0B040);
    Shed(-66, -18, 12, 10, 0x45494F);
    Mat(M_STONE); B(-65, -17, -62, -14, 0, 2, 0x5A5F66); B(-64, -16, -63, -15, 2, 6, 0x45494F);
    Mat(M_FLAT); B(-64.5f, -14, -62.5f, -13.75f, 0.5f, 1.5f, 0xFF8030); Lamp_(-63.5f, -12, 2, 10, 0xFF8030);
    Mat(M_METAL); B(-59, -13, -57, -12, 0, 0.75f, 0x45494F); B(-59.5f, -13, -56.5f, -12, 0.75f, 1.0f, 0x7D848C);
    /* C: лесопилка */
    Shed(48, -30, 20, 12, 0x6E4A32); Shed(52, -12, 14, 6, 0x6E4A32);
    Mat(M_METAL); B(55, -24.25f, 58, -24, 1, 2.5f, 0x9AA0A6); Mat(M_WOOD); B(50, -25, 64, -23, 0, 1.0f, 0x8E6434);
    static const short LOG[][2] = {{44,-42},{60,-40},{72,-28},{70,-10},{46,-8},{40,-24},{-44,62},{56,66}};
    for (int i = 0; i < N(LOG); i++) { float x = LOG[i][0], y = LOG[i][1];
        Mat(M_WOOD); for (int k = 0; k < 3; k++) B(x, y + k * 0.25f, x + 7, y + 2.25f - k * 0.25f, k * 0.5f, k * 0.5f + 0.5f, k & 1 ? 0x9A6E48 : 0x7A5236); }
    /* лавка, пекарня, школа, амбар, избы */
    static const struct { short x, y, w, d, f; uint32_t wc; } H[] = {
        {10, -22, 16, 13, 2, 0xB0704A}, {10, -40, 12, 11, 1, 0xC9B78F}, {-52, 26, 20, 13, 2, 0x8FA4B8}, {-30, 14, 13, 12, 1, 0xA5714A},
        {56, 10, 16, 18, 2, 0x9A3B32}, {-76, 52, 13, 11, 1, 0xA5714A}, {-58, 54, 12, 11, 2, 0x8E5C40}, {-30, 56, 14, 12, 1, 0xB07E55},
        {-14, 30, 10, 10, 1, 0x9C6A48}, {14, 54, 13, 12, 2, 0xA5714A}, {38, 52, 12, 11, 1, 0x8E5C40}, {66, 54, 14, 12, 2, 0xB07E55},
        {-72, 72, 12, 11, 1, 0x9C6A48}, {44, 74, 13, 11, 1, 0xA5714A}, {-78, -62, 13, 12, 2, 0x8E5C40}, {-56, -64, 12, 11, 1, 0xB07E55},
        {-34, -62, 14, 12, 2, 0xA5714A}, {12, -62, 12, 11, 1, 0x9C6A48}, {36, -66, 15, 13, 2, 0x8E5C40}, {64, -64, 12, 11, 1, 0xA5714A},
        {-46, -40, 12, 11, 1, 0xB07E55}, {-72, -38, 13, 11, 1, 0x9C6A48}, {-60, -88, 13, 11, 1, 0xA5714A}, {48, -88, 12, 11, 1, 0xB07E55},
    };
    for (int i = 0; i < N(H); i++) House(H[i].x, H[i].y, H[i].w, H[i].d, H[i].f, H[i].wc, M_WOOD, i & 1 ? 0x6E4A32 : 0x5A3E2E, R_SNOW);
    /* дозорные вышки, колодец, ёлка на площади, сани */
    Platform(-14, -40, 6, 6, 4.5f, UP_NY, 0x9A6E48); Platform(6, 24, 6, 6, 4.5f, UP_PY, 0x9A6E48);
    Mat(M_STONE); B(-12, 8, -8, 12, 0, 1.0f, 0x8D96A2); Mat(M_WOOD); B(-12, 9.75f, -11.5f, 10.25f, 1, 3, 0x6E4A32); B(-8.5f, 9.75f, -8, 10.25f, 1, 3, 0x6E4A32); B(-12.5f, 8, -7.5f, 12, 3, 3.5f, 0x6E4A32);
    Pine(-9, -9, 12, 1);
    Mat(M_FLAT); B(-10.25f, -9.25f, -9.5f, -8.5f, 12, 12.75f, 0xFFD54A);
    Car(-24, 40, 0x9A3B32); Truck(34, -46, 0x3A6EA5, 0x8E6434);
    Hill(-80, 30, 9, 16, 0, 4.0f, 0xEAF1F8, M_SNOW); Hill(80, 36, 9, 12, 0, 3.5f, 0xEAF1F8, M_SNOW); Hill(80, -52, 9, 14, 0, 4.0f, 0xEAF1F8, M_SNOW);
    Hill(-24, -84, 10, 9, 0, 3.0f, 0xEAF1F8, M_SNOW); Hill(22, 84, 10, 9, 0, 3.0f, 0xEAF1F8, M_SNOW); Hill(-84, -20, 6, 12, 0, 2.5f, 0xEAF1F8, M_SNOW);
    static const short T[][2] = {{-86,44},{-84,66},{-80,86},{-64,92},{-46,88},{-34,80},{-48,72},{-20,70},{26,68},{58,84},{72,88},{84,74},{84,58},{68,40},{80,14},{86,-6},{82,-20},{76,-40},{84,-76},{70,-88},
        {-86,-48},{-84,-80},{-76,-92},{-44,-90},{-38,-78},{30,-90},{24,-78},{-86,4},{-42,-16},{-44,8},{48,40},{14,42},{-64,40},{32,-14},{68,-44},{-22,-44},{46,4},{-78,-6},{74,22},{-10,62},{10,-78},{-8,-58}};
    for (int i = 0; i < N(T); i++) Pine(T[i][0], T[i][1], 7 + (i % 3) * 2, 1);
    Rock(80, 2, 2.5f, 3, 0x8D96A2); Rock(-82, 40, 2, 2.5f, 0x8D96A2); Rock(48, 44, 1.5f, 2, 0x8D96A2); Rock(-40, -28, 2, 2.5f, 0x8D96A2);
    Fence(-76, 66, -50, 66.25f, 0x7A5236); Fence(-44, 70, -16, 70.25f, 0x7A5236); Fence(14, 69, 36, 69.25f, 0x7A5236); Fence(-78, -48.5f, -52, -48.25f, 0x7A5236);
    Fence(10, -52, 30, -51.75f, 0x7A5236); Fence(50, -52, 72, -51.75f, 0x7A5236); Fence(-44, 4, -43.75f, 22, 0x7A5236); Fence(48, 8, 48.25f, 30, 0x7A5236);
    static const short C[][3] = {{-12,76,0},{12,72,2},{-6,56,3},{10,44,0},{-20,42,2},{46,44,1},{-72,40,2},{-40,44,0},{8,4,2},{-44,-4,1},{-20,-48,3},{4,-56,0},{-10,-72,0},{14,-86,2},{30,-4,0},
        {44,-18,2},{70,4,1},{-72,-26,2},{-50,-26,0},{-14,-28,1},{6,-10,3},{40,-54,2},{-12,88,2},{12,-94,3},{56,38,0},{-58,44,1}};
    Covers(C, N(C), 0x8D96A2);
    Goals(-58, -6, 0.5f, -8, -16, 0.5f, 56, -16, 0.5f);
    static const float IT[][3] = {{-61,15,1},{-61,15,4},{18,-16,1},{18,-16,4},{-42,32,4},{64,19,4},{-24,-12,1},{-22,3,1},{58,-24,1},{-65,57,1},{-23,62,1},{20,60,4},{73,60,4},
        {-71,-56,4},{-27,-56,4},{43,-59,4},{-52,-83,1},{54,-83,1},{-11,-37,6},{9,27,6},{30,22,2},{-60,-10,1},{-80,30,6},{80,36,6},{80,-52,6},{-9,4,1},{52,70,1},{-70,-33,1}};
    Items(IT, N(IT));
}

/* ====================== 5. ДЖУНГЛИ ====================== */
/* ступенчатый храм-руина: уступы по 2 м, лестницы с четырёх сторон */
static void Ziggurat(float cx, float cy, float r, int tiers, uint32_t c, uint32_t moss) {
    for (int k = 0; k < tiers; k++) {
        float a = r - k * 4.0f, z = G + k * 2.0f;
        Mat(M_STONE);
        B(cx - a, cy - a, cx + a, cy + a, z, z + 1.75f, c);
        Mat(M_GRASS); B(cx - a, cy - a, cx + a, cy + a, z + 1.75f, z + 2.0f, moss);
        Mat(M_STONE);
        Stairs(cx - 2, cy - a - 3.5f, cx + 2, cy - a, z, z + 2.0f, UP_PY, c - 0x101010u);
        Stairs(cx - 2, cy + a, cx + 2, cy + a + 3.5f, z, z + 2.0f, UP_NY, c - 0x101010u);
        Stairs(cx - a - 3.5f, cy - 2, cx - a, cy + 2, z, z + 2.0f, UP_PX, c - 0x101010u);
        Stairs(cx + a, cy - 2, cx + a + 3.5f, cy + 2, z, z + 2.0f, UP_NX, c - 0x101010u);
    }
}
static void big_jungle(void) {
    g_theme = (Theme){ 0x4E6E34, 0x5FA6C8, 0xA9CFA0, M_GRASS, 0.35f, 0.82f, 0.3f, {0.66f, 0.62f, 0.44f}, {0.44f, 0.58f, 0.5f}, 40, 150, 0.45f, 0.72f };
    G = 2.5f;
    /* извилистая река */
    Pool(-90, -46, -52, -34); Pool(-58, -34, -40, -26); Pool(-46, -26, -24, -14); Pool(-30, -18, -4, -8); Pool(-10, -30, 24, -18);
    Pool(18, -18, 32, 8); Pool(26, 8, 56, 20); Pool(50, 20, 66, 34); Pool(60, 34, 90, 46);
    Land(0x6E5238, M_STONE, 0x4E7A34, M_GRASS);
    Border(10, 0x34542A, 0x2A4422, M_GRASS);
    /* мосты и броды */
    Mat(M_WOOD);
    B(-76, -47, -72, -33, G - 0.25f, G, 0x8C6440); B(-38, -27, -34, -13, G - 0.25f, G, 0x8C6440); B(4, -31, 9, -17, G - 0.25f, G, 0x8C6440);
    B(17, -6, 33, -2, G - 0.25f, G, 0x8C6440); B(40, 7, 44, 21, G - 0.25f, G, 0x8C6440); B(74, 33, 78, 47, G - 0.25f, G, 0x8C6440);
    Stairs(-66, -39, -62, -34, 0, G, UP_PY, 0x7D8574); Stairs(10, -23, 14, -18, 0, G, UP_PY, 0x7D8574); Stairs(34, 8, 38, 13, 0, G, UP_NY, 0x7D8574); Stairs(68, 41, 72, 46, 0, G, UP_PY, 0x7D8574);
    /* B: храм-пирамида в чаще */
    Ziggurat(-6, 18, 14, 3, 0x8A8F7A, 0x5E8A3A);
    Mat(M_STONE); for (int i = 0; i < 4; i++) { float px = i & 1 ? -3.0f : -10.0f, py = i & 2 ? 21.0f : 14.0f; B(px, py, px + 1, py + 1, G + 6, G + 9, 0x8A8F7A); }
    B(-10, 14, -2, 22, G + 9, G + 9.5f, 0x7D8270);
    /* A: деревня на деревьях на западе: помосты и подвесные мостки на 4 м */
    Platform(-72, 2, 9, 9, 4.0f, UP_PY, 0xA8784A); Platform(-52, 2, 9, 9, 4.0f, UP_NY, 0xA8784A); Platform(-72, 24, 9, 9, 4.0f, UP_PX, 0xA8784A); Platform(-52, 24, 9, 9, 4.0f, UP_NX, 0xA8784A);
    Mat(M_WOOD);
    B(-63, 5, -52, 8, G + 3.5f, G + 4, 0x8C6440); B(-63, 27, -52, 30, G + 3.5f, G + 4, 0x8C6440);
    B(-70, 11, -67, 24, G + 3.5f, G + 4, 0x8C6440); B(-48, 11, -45, 24, G + 3.5f, G + 4, 0x8C6440);
    B(-63, 5, -52, 5.25f, G + 4, G + 5, 0x8A6B45); B(-63, 29.75f, -52, 30, G + 4, G + 5, 0x8A6B45);
    B(-70, 11, -69.75f, 24, G + 4, G + 5, 0x8A6B45); B(-45.25f, 11, -45, 24, G + 4, G + 5, 0x8A6B45);
    for (int i = 0; i < 4; i++) { float x = i & 1 ? -49.0f : -70, y = i & 2 ? 30.0f : 3;        /* хижины с соломенными крышами */
        Mat(M_WOOD); B(x, y, x + 0.25f, y + 0.25f, G + 4, G + 6.5f, 0x6E4A30); B(x + 4.75f, y, x + 5, y + 0.25f, G + 4, G + 6.5f, 0x6E4A30); B(x, y + 2.75f, x + 5, y + 3, G + 4, G + 6.5f, 0xB59A52);
        B(x - 0.5f, y - 0.5f, x + 5.5f, y + 3.5f, G + 6.5f, G + 7, 0xB59A52); B(x + 0.5f, y + 0.5f, x + 4.5f, y + 2.5f, G + 7, G + 7.5f, 0xA08840); }
    /* C: водопад и пещерный грот в скалах на востоке */
    Hill(70, -6, 14, 18, G, 6.0f, 0x6E7662, M_STONE);
    Mat(M_STONE); B(54, -24, 58, -18, G, G + 7, 0x7D8574); B(54, 6, 58, 12, G, G + 7, 0x7D8574); B(54, -24, 66, -22, G, G + 6, 0x6E7662);
    B(52, -20, 56, 8, G + 6, G + 7, 0x5E8A3A);
    Mat(M_WATER); B(57.25f, -14, 57.75f, -8, G, G + 6, 0x9FD8F0);
    Ziggurat(48, -62, 9, 2, 0x8A8F7A, 0x5E8A3A);
    /* дома на сваях и лагеря у баз */
    House(-42, 58, 12, 11, 2, 0x9A7C4C, M_WOOD, 0xB59A52, R_GABLE); House(24, 62, 14, 12, 1, 0x8C6A3A, M_WOOD, 0xB59A52, R_GABLE);
    House(-40, -74, 13, 11, 1, 0x8C6A3A, M_WOOD, 0xB59A52, R_GABLE); House(20, -82, 12, 11, 2, 0x9A7C4C, M_WOOD, 0xB59A52, R_GABLE);
    House(64, 66, 12, 11, 1, 0x9A7C4C, M_WOOD, 0xA08840, R_GABLE); House(-74, -76, 13, 11, 1, 0x9A7C4C, M_WOOD, 0xA08840, R_GABLE);
    Platform(10, 44, 8, 8, 4.0f, UP_NX, 0xA8784A); Platform(-16, -52, 8, 8, 4.0f, UP_PX, 0xA8784A); Platform(34, -40, 8, 8, 3.25f, UP_NY, 0xA8784A); Platform(-74, 58, 8, 8, 4.0f, UP_PY, 0xA8784A);
    Shed(-12, 66, 8, 8, 0xB59A52); Shed(6, -70, 8, 8, 0xB59A52);
    Hill(-70, -60, 12, 11, G, 4.0f, 0x44702E, M_GRASS); Hill(34, 34, 10, 9, G, 3.5f, 0x44702E, M_GRASS); Hill(-28, 40, 8, 10, G, 3.0f, 0x44702E, M_GRASS);
    Hill(72, -74, 11, 13, G, 4.5f, 0x44702E, M_GRASS); Hill(-18, -36, 9, 8, G, 2.5f, 0x44702E, M_GRASS); Hill(80, 91, 9, 11, G, 3.5f, 0x44702E, M_GRASS);
    /* великаны */
    static const short T[][2] = {{-80,88},{-58,82},{-34,88},{-22,60},{28,90},{50,84},{44,62},{-84,50},{-58,46},{-33,33},{-34,4},{-82,16},{-80,-6},{-58,-10},{-40,4},{-28,-60},{-54,-58},{-84,-24},
        {-52,-88},{-26,-90},{40,-90},{62,-86},{84,-58},{66,-44},{34,-72},{14,-48},{-4,-60},{38,-18},{44,-34},{80,22},{84,58},{56,52},{40,44},{18,30},{16,8},{-30,72},{0,44},{-4,-44},{76,-30},{-66,70}};
    for (int i = 0; i < N(T); i++) Giant(T[i][0], T[i][1], 11 + (i % 4) * 2);
    static const short BU[][2] = {{-70,84},{-46,76},{-18,80},{14,76},{40,78},{70,80},{-76,40},{-50,52},{-18,48},{4,56},{24,48},{52,66},{72,56},{-80,28},{-26,18},{14,22},{12,-4},{40,28},{46,-6},{-60,-20},
        {-44,-40},{-20,-24},{-2,-36},{20,-36},{46,-24},{62,-30},{-78,-50},{-46,-66},{-8,-78},{14,-90},{52,-78},{74,-58},{-62,-84},{-12,-64},{28,-56},{66,16},{-34,-4},{-14,2},{4,0},{56,-48}};
    for (int i = 0; i < N(BU); i++) { Bush(BU[i][0], BU[i][1], 0x3E7D34); Bush(BU[i][0] + 2.0f, BU[i][1] + 1.25f, 0x2F6B2E); }
    Rock(-26, 52, 2, 2.5f, 0x7D8574); Rock(10, 62, 1.5f, 2, 0x7D8574); Rock(-64, -52, 2.5f, 3, 0x7D8574); Rock(24, -44, 2, 2.5f, 0x7D8574);
    Rock(-36, -48, 1.75f, 2, 0x7D8574); Rock(68, 28, 2, 2.5f, 0x7D8574); Rock(20, 16, 1.5f, 1.75f, 0x7D8574); Rock(-6, -82, 2, 2.0f, 0x7D8574);
    static const short C[][3] = {{-12,82,2},{12,86,0},{2,70,3},{-52,66,0},{56,74,2},{-12,-84,2},{10,-86,0},{0,-70,3},{-56,-72,0},{44,-74,1},{-20,30,1},{24,36,2},{-42,16,2},{8,-10,0},{-22,-2,2},{42,-52,0},{-66,-30,2},{66,-62,3}};
    Covers(C, N(C), 0x7D8574);
    Goals(-58, 17, 0.5f, -6, 18, 7, 46, -14, 0.5f);
    static const float IT[][3] = {{-68,6,5},{-48,6,5},{-68,28,5},{-48,28,5},{-58,17,0.5f},{-6,18,6.5f},{-6,36,0.5f},{66,-6,7},{46,-6,1},{-36,62,1},{31,67,1},{-34,-69,1},{26,-77,4},{70,71,1},{-68,-71,1},
        {14,48,5},{-12,-48,5},{38,-36,4},{-70,62,5},{48,-62,5},{-8,70,1},{10,-66,1},{-74,-40,0.5f},{6,-24,0.5f},{42,14,0.5f},{-36,-20,0.5f},{-70,-60,6},{72,-74,7},{34,34,6}};
    Items(IT, N(IT));
}

/* ====================== 6. ШАХТА В ПЕЩЕРЕ ====================== */
/* скальный столб неровного сечения до свода */
static void Pillar(float x, float y, float r, float top, uint32_t c) {
    Mat(M_STONE); int k = 0;
    for (float z = G; z < top; z += 1.5f, k++) {
        float a = r + ((k * 5) % 3) * 0.5f - 0.5f + (z < G + 2 ? 0.75f : 0), b = r + ((k * 7) % 3) * 0.5f - 0.5f + (z < G + 2 ? 0.75f : 0);
        B(x - a, y - b, x + b, y + a, z, fminf(top, z + 1.5f), k & 1 ? c : c - 0x080808u);
    }
}
static void Stalactite(float x, float y, float len, float top, uint32_t c) {
    Mat(M_STONE);
    for (int k = 0; k < 4; k++) { float r = 1.25f - 0.25f * k; B(x - r, y - r, x + r, y + r, top - len * (k + 1) / 4, top - len * k / 4, c); }
}
static void Crystal(float x, float y, float maxh, uint32_t c) {
    float z = ground_at(x, y, G + maxh); Mat(M_FLAT);
    B(x - 0.25f, y - 0.25f, x + 0.25f, y + 0.25f, z, z + 1.75f, c); B(x + 0.25f, y - 0.25f, x + 0.75f, y + 0.25f, z, z + 1.0f, c); B(x - 0.75f, y + 0.25f, x - 0.25f, y + 0.75f, z, z + 0.75f, c);
    Lamp_(x, y, z + 2.25f, 18, c);
}
static void Cart(float x, float y) {
    Mat(M_METAL); B(x, y, x + 2.5f, y + 1.5f, G + 0.5f, G + 1.5f, 0x6E5A4A);
    Mat(M_FLAT); B(x + 0.25f, y - 0.25f, x + 0.75f, y + 1.75f, G, G + 0.5f, 0x26282C); B(x + 1.75f, y - 0.25f, x + 2.25f, y + 1.75f, G, G + 0.5f, 0x26282C);
    Mat(M_STONE); B(x + 0.25f, y + 0.25f, x + 2.25f, y + 1.25f, G + 1.5f, G + 1.75f, 0xC8A040);
}
static void big_cavern(void) {
    g_theme = (Theme){ 0x3A3542, 0x0B0A12, 0x171320, M_STONE, 0.2f, 0.95f, 0.1f, {0, 0, 0}, {0.62f, 0.56f, 0.68f}, 35, 135, 0, 0.9f };
    G = 2.5f;
    const uint32_t rock = 0x5A5260, rock2 = 0x4A4352, ledge = 0x716678, wood = 0x8C6440, rope = 0x6B5238;
    const float roof = G + 15;
    Pool(-34, -22, 30, 22); Pool(-20, 22, 14, 32); Pool(-16, -32, 20, -22); Pool(-78, 40, -52, 60); Pool(50, -62, 76, -40);
    Land(rock2, M_STONE, rock, M_STONE);
    Border(15, rock2, rock, M_STONE);
    Mat(M_STONE); B(-92, -110, 92, 110, roof, roof + 1, rock2);
    /* B: остров в озере и четыре мостика к нему */
    Mat(M_STONE); B(-12, -16, 12, 16, 0, G, ledge);
    Mat(M_WOOD); B(-2, 9, 2, 32, G - 0.25f, G, wood); B(-2, -32, 2, -9, G - 0.25f, G, wood); B(-34, -2, -10, 2, G - 0.25f, G, wood); B(10, -2, 30, 2, G - 0.25f, G, wood);
    Mat(M_STONE); Stairs(-30, 14, -25, 22, 0, G, UP_PY, ledge); Stairs(22, -22, 27, -14, 0, G, UP_NY, ledge); Stairs(-74, 52, -70, 60, 0, G, UP_PY, ledge); Stairs(68, -62, 72, -54, 0, G, UP_NY, ledge);
    Platform(-7, -6, 6, 6, 4.0f, UP_PY, wood); Platform(2, 0, 6, 6, 4.0f, UP_NY, wood);
    /* подвесные пути на 4 м: кольцо над озером, верёвочные перила и тросы к своду */
    Mat(M_WOOD);
    B(-46, 26, 42, 29, G + 3.5f, G + 4, wood); B(-46, -29, 42, -26, G + 3.5f, G + 4, wood); B(-46, -26, -43, 26, G + 3.5f, G + 4, wood); B(39, -26, 42, 26, G + 3.5f, G + 4, wood);
    B(-43, -1.5f, -13, 1.5f, G + 3.5f, G + 4, wood);
    for (int x = -38; x <= 34; x += 12) { B(x, 26, x + 0.25f, 26.25f, G + 4, roof, rope); B(x, 28.75f, x + 0.25f, 29, G + 4, roof, rope); B(x, -29, x + 0.25f, -28.75f, G + 4, roof, rope); B(x, -26.25f, x + 0.25f, -26, G + 4, roof, rope); }
    Stairs(-58, 26, -46, 29, G, G + 4, UP_PX, ledge); Stairs(42, -29, 54, -26, G, G + 4, UP_NX, ledge);
    Stairs(-46, -41, -43, -29, G, G + 4, UP_PY, ledge); Stairs(39, 29, 42, 41, G, G + 4, UP_NY, ledge);
    /* A: западный скальный массив с карнизами на двух уровнях */
    Mat(M_STONE);
    B(-90, -34, -72, 34, G + 3.5f, G + 4, ledge); B(-90, -20, -82, 20, G + 7.5f, G + 8, ledge);
    for (int y = -30; y <= 30; y += 12) { B(-90, y, -84, y + 2, G, G + 3.5f, rock2); B(-75, y, -73, y + 2, G, G + 3.5f, rock2); }
    Stairs(-72, 22, -60, 26, G, G + 4, UP_NX, ledge); Stairs(-72, -26, -60, -22, G, G + 4, UP_NX, ledge); Stairs(-82, 20, -78, 32, G + 4, G + 8, UP_NY, ledge);
    /* C: восточные шахтёрские помосты */
    Platform(56, -12, 16, 24, 4.0f, UP_PX, wood); Platform(74, -30, 12, 14, 4.0f, UP_NY, wood); Platform(72, 22, 12, 12, 4.0f, UP_PY, wood);
    Mat(M_WOOD); B(76, -16, 79, 22, G + 3.5f, G + 4, wood);
    /* штольни: каменные массивы с проходами насквозь */
    static const short M[][4] = {{-50,40,-34,54},{-20,44,-6,56},{14,42,36,58},{50,40,72,52},{-70,-58,-46,-44},{-32,-56,-10,-42},{8,-58,34,-46},{46,-25,54,-13},{-62,-14,-52,12},{46,14,54,34}};
    for (int i = 0; i < N(M); i++) {
        float x0 = M[i][0], y0 = M[i][1], x1 = M[i][2], y1 = M[i][3];
        float mx = floorf((x0 + x1) / 2), my = floorf((y0 + y1) / 2);
        Mat(M_STONE);
        Hole hx[1] = { { mx - 2, mx + 2, G, G + 3.25f } }, hy[1] = { { my - 2, my + 2, G, G + 3.25f } };
        Wall(1, y0, x0, x1, G, G + 4.5f, rock, hx, 1); Wall(1, y1 - 0.5f, x0, x1, G, G + 4.5f, rock, hx, 1);
        Wall(0, x0, y0, y1, G, G + 4.5f, rock, hy, 1); Wall(0, x1 - 0.5f, y0, y1, G, G + 4.5f, rock, hy, 1);
        Wall(1, y0 - 0.5f, x0, x1, G, G + 3.75f, rock2, hx, 1); Wall(1, y1, x0, x1, G, G + 3.75f, rock2, hx, 1);
        B(x0, y0, x1, y1, G + 4.5f, G + 5.0f, ledge);
        Mat(M_WOOD); B(mx - 2.5f, y0 - 0.75f, mx - 2, y0 - 0.5f, G, G + 3.5f, wood); B(mx + 2, y0 - 0.75f, mx + 2.5f, y0 - 0.5f, G, G + 3.5f, wood); B(mx - 2.5f, y0 - 0.75f, mx + 2.5f, y0 - 0.5f, G + 3.25f, G + 3.75f, wood);
        Lamp_(mx, my, G + 3.5f, 11, 0xFFB060);
        Crate(x0 + 1.75f, y0 + 1.75f, G, 1.5f);
        Stairs(x1 + 0.5f, y0 + 1, x1 + 10.5f, y0 + 3.75f, G, G + 5.0f, UP_NX, ledge);
    }
    /* рельсы и вагонетки */
    Mat(M_METAL); B(-6, -86, -5.75f, -34, G, G + 0.1f, 0x7D848C); B(-4.25f, -86, -4, -34, G, G + 0.1f, 0x7D848C); B(5, 34, 5.25f, 86, G, G + 0.1f, 0x7D848C); B(6.75f, 34, 7, 86, G, G + 0.1f, 0x7D848C);
    Cart(-6.25f, -66); Cart(4.75f, 62); Cart(30, -38); Cart(-52, 18); Cart(62, -34);
    /* столбы и сталактиты */
    static const short P[][2] = {{-22,68},{20,70},{-54,70},{56,66},{-24,-70},{26,-72},{-62,-78},{66,-78},{-52,-34},{52,36},{-76,66},{78,-6},{-18,38},{22,-38},{-80,-48},{80,56},{-36,-78},{38,80},{-40,82},{60,-36}};
    for (int i = 0; i < N(P); i++) Pillar(P[i][0], P[i][1], 2.0f + (i % 3) * 0.75f, roof, rock);
    static const short S_[][2] = {{-70,88},{-36,64},{10,80},{44,66},{70,86},{-84,74},{-10,48},{32,36},{-34,14},{14,-14},{-14,-6},{24,6},{-60,-30},{-24,-48},{48,-52},{-70,-70},{-14,-80},{12,-66},{52,-86},{82,-70},{-84,-86},{62,14},{-44,-6},{2,66},{-46,60},{30,52}};
    for (int i = 0; i < N(S_); i++) Stalactite(S_[i][0], S_[i][1], 2.0f + (i % 4) * 1.25f, roof, i & 1 ? rock : ledge);
    static const short SM[][2] = {{-44,70},{36,68},{-18,-64},{40,-64},{-56,-4},{58,22},{-70,44},{70,-50},{-30,34},{34,-34},{16,34},{-12,-38},{-86,56},{84,30},{-48,-66},{18,88}};
    for (int i = 0; i < N(SM); i++) Rock(SM[i][0], SM[i][1], 1.5f, 2.25f, ledge);
    static const uint32_t CC[4] = {0x40E8FF, 0xC060FF, 0x60FF90, 0xFF9A40};
    static const short CR[][2] = {{-20,84},{22,86},{-64,28},{64,30},{-30,-40},{32,-42},{-8,7},{-66,-66},{66,-66},{-84,0},{82,-22},{-48,46},{42,54},{0,54},{0,-56},{-84,90},{84,90},{-84,-96},{84,-92},{-40,-90},{40,92},{62,-2},{-66,66},{24,-8}};
    for (int i = 0; i < N(CR); i++) Crystal(CR[i][0], CR[i][1], 1, CC[i % 4]);
    Lamp_(0, 93, G + 6, 22, 0x6090FF); Lamp_(0, -93, G + 6, 22, 0xFF7060); Lamp_(0, 74, G + 7, 20, 0xFFC890); Lamp_(0, -74, G + 7, 20, 0xFFC890);
    Lamp_(0, 0, G + 10, 28, 0x80C0FF); Lamp_(-40, 34, G + 8, 20, 0xFFB060); Lamp_(40, -34, G + 8, 20, 0xFFB060); Lamp_(-70, 0, G + 6, 20, 0xC080FF); Lamp_(70, 0, G + 9, 20, 0x80FFB0);
    static const short C[][3] = {{-14,76,0},{14,76,2},{-4,62,3},{-26,62,2},{40,64,0},{-58,66,2},{-12,-76,2},{14,-78,0},{6,-62,3},{40,-76,2},{-56,-66,0},{-66,8,1},{58,-18,2},{-36,-36,0},{36,36,0},{62,62,3},{-78,-30,2},{78,42,2}};
    Covers(C, N(C), rock2);
    Goals(-66, 2, 0.5f, 0, 6, 0.5f, 64, 4, 0.5f);
    static const float IT[][3] = {{-80,28,4.5f},{-86,0,8.5f},{-80,-28,4.5f},{-44,0,4.5f},{40,0,4.5f},{0,28,4.5f},{0,-28,4.5f},{-4,-3,4.5f},{5,3,4.5f},{64,0,4.5f},{80,-22,4.5f},{78,28,4.5f},
        {-50,47,1},{-19,50,1},{25,50,1},{61,46,1},{-58,-51,1},{-21,-49,1},{21,-52,1},{-57,-1,1},{50,21,1},{-50,47,6},{25,50,6},{-21,-49,6},{-30,72,1},{30,-76,1},{-80,80,1},{80,-84,1}};
    Items(IT, N(IT));
}

/* ====================== 7. ЗАТЕРЯННЫЙ ГОРОД ====================== */
static void Column(float x, float y, float h) {
    Mat(M_STONE); B(x - 0.75f, y - 0.75f, x + 0.75f, y + 0.75f, G, G + 0.5f, 0xA8946C); B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, G + 0.5f, G + h, 0xD6C496);
    B(x - 0.75f, y - 0.75f, x + 0.75f, y + 0.75f, G + h, G + h + 0.5f, 0xA8946C);
}
static void Obelisk(float x, float y) {
    Mat(M_STONE); B(x - 1.5f, y - 1.5f, x + 1.5f, y + 1.5f, G, G + 1, 0xA8946C); B(x - 0.75f, y - 0.75f, x + 0.75f, y + 0.75f, G + 1, G + 10, 0xC2AE82);
    B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, G + 10, G + 11.5f, 0xE0B040);
}
static void big_temple(void) {
    g_theme = (Theme){ 0xC8B488, 0x4C8AD0, 0xF2D9A6, M_SAND, -0.5f, 0.66f, 0.4f, {0.76f, 0.6f, 0.38f}, {0.52f, 0.56f, 0.68f}, 60, 190, 0.35f, 0.8f };
    G = 2.5f;
    const uint32_t stone = 0xC2AE82, stone2 = 0xA8946C, moss = 0x8A9660, gold = 0xE0B040;
    Pool(-30, 26, 30, 34); Pool(-30, -34, 30, -26); Pool(-36, -34, -30, 34); Pool(30, -34, 36, 34);      /* ров */
    Pool(46, 40, 70, 58); Pool(-72, -62, -48, -44);                                                        /* священные пруды */
    Land(0x8A7450, M_STONE, 0xC8B488, M_SAND);
    Border(8, stone2, moss, M_STONE);
    Mat(M_STONE);
    B(-6, 25, -1, 35, G - 0.5f, G, stone2); B(2, -35, 7, -25, G - 0.5f, G, stone2); B(-37, -8, -29, -3, G - 0.5f, G, stone2); B(29, 4, 37, 9, G - 0.5f, G, stone2);
    Stairs(16, 26, 20, 31, 0, G, UP_NY, stone2); Stairs(-20, -31, -16, -26, 0, G, UP_PY, stone2); Stairs(52, 40, 56, 45, 0, G, UP_NY, stone2); Stairs(-62, -49, -58, -44, 0, G, UP_PY, stone2);
    /* B: великая пирамида с залом внутри верхнего яруса */
    Ziggurat(0, 0, 18, 3, stone, moss);
    Mat(M_STONE);
    for (int i = 0; i < 4; i++) { float px = i & 1 ? 8.0f : -9.5f, py = i & 2 ? 8.0f : -9.5f; B(px, py, px + 1.5f, py + 1.5f, G + 6, G + 10, stone2); }
    B(-9.5f, -9.5f, 9.5f, -5, G + 10, G + 10.5f, stone); B(-9.5f, 5, 9.5f, 9.5f, G + 10, G + 10.5f, stone); B(-9.5f, -5, -5, 5, G + 10, G + 10.5f, stone); B(5, -5, 9.5f, 5, G + 10, G + 10.5f, stone);
    B(-6, -6, 6, -5, G + 10.5f, G + 11.5f, gold); B(-6, 5, 6, 6, G + 10.5f, G + 11.5f, gold);
    /* A: западный дворец со статуей-стражем */
    House(-76, 4, 22, 18, 2, stone, M_STONE, moss, R_FLAT);
    Mat(M_STONE);
    B(-70, -20, -56, -10, G, G + 2, stone2); B(-68, -18, -58, -12, G + 2, G + 4.5f, stone); B(-60, -17, -56, -13, G + 4.5f, G + 8, stone); B(-61, -18, -55, -12, G + 8, G + 9, gold);
    B(-74, -18, -70, -16, G, G + 1.25f, stone); B(-74, -14, -70, -12, G, G + 1.25f, stone);
    Stairs(-56, -18, -52, -12, G, G + 2, UP_NX, stone2);
    /* C: восточный акведук и башня */
    Mat(M_STONE);
    B(44, -20, 76, -16, G + 4.5f, G + 5, stone2); B(44, -20, 76, -19.5f, G + 5, G + 6, stone); B(44, -16.5f, 76, -16, G + 5, G + 6, stone);
    for (float x = 46; x < 76; x += 7) B(x, -19, x + 2, -17, G, G + 4.5f, stone);
    Stairs(34.0f + 2, -20, 44, -16, G, G + 5, UP_PX, stone);
    Platform(62, -10, 14, 16, 5.0f, UP_NY, 0xA8784A);
    Mat(M_STONE); B(70, -16, 74, -10, G + 4.5f, G + 5, stone2);
    /* колоннады, ворота, обелиски */
    for (int x = -24; x <= 24; x += 6) { if (x == 0) continue; Column(x, 46, 5); Column(x, -46, x % 12 ? 5 : 2.5f); }
    Mat(M_STONE); B(-24.75f, 45.25f, -5.25f, 46.75f, G + 5.5f, G + 6.25f, stone2); B(5.25f, 45.25f, 24.75f, 46.75f, G + 5.5f, G + 6.25f, stone2);
    for (int s = -1; s <= 1; s += 2) {                               /* пилоны перед базами */
        float y = s * 70.0f - 2;
        Mat(M_STONE);
        B(-30, y, -8, y + 4, G, G + 7, stone); B(8, y, 30, y + 4, G, G + 7, stone); B(-8, y, 8, y + 4, G + 4.5f, G + 7, stone2);
        B(-22, y, -18, y + 4, G + 7, G + 9, moss); B(18, y, 22, y + 4, G + 7, G + 9, moss);
        Mat(M_FLAT); B(-16, s > 0 ? y - 0.25f : y + 4, -13, s > 0 ? y : y + 4.25f, G + 2, G + 5.5f, s > 0 ? 0x4A78B5 : 0xB5524A);
        B(13, s > 0 ? y - 0.25f : y + 4, 16, s > 0 ? y : y + 4.25f, G + 2, G + 5.5f, s > 0 ? 0x4A78B5 : 0xB5524A);
        Mat(M_STONE); Stairs(-42, y, -30, y + 4, G, G + 7, UP_PX, stone2);
    }
    Obelisk(-18, 56); Obelisk(18, 56); Obelisk(-16, -58); Obelisk(14, -58); Obelisk(46, 8); Obelisk(-46, -6);
    /* кварталы руин и торговый лагерь */
    static const struct { short x, y, w, d, f; uint32_t wc; } H[] = {
        {-78, 40, 13, 11, 1, 0xC2AE82}, {-52, 48, 14, 12, 2, 0xD6C496}, {-78, 68, 12, 11, 2, 0xA8946C}, {-58, 82, 13, 11, 1, 0xC2AE82},
        {26, 50, 12, 11, 1, 0xD6C496}, {72, 66, 13, 12, 2, 0xC2AE82}, {48, 76, 14, 11, 1, 0xA8946C}, {-80, -40, 13, 11, 2, 0xD6C496},
        {-58, -74, 12, 11, 1, 0xC2AE82}, {-76, -86, 14, 12, 2, 0xA8946C}, {46, -48, 13, 12, 2, 0xD6C496}, {70, -52, 12, 11, 1, 0xC2AE82},
        {38, -78, 14, 12, 2, 0xA8946C}, {68, -86, 13, 11, 1, 0xD6C496}, {60, 14, 12, 11, 1, 0xA8946C}, {-52, 20, 10, 11, 1, 0xC2AE82},
    };
    for (int i = 0; i < N(H); i++) House(H[i].x, H[i].y, H[i].w, H[i].d, H[i].f, H[i].wc, M_STONE, i & 1 ? 0x8A9660 : 0xA8946C, R_FLAT);
    Shed(-34, 80, 8, 7, 0xC0392B); Shed(30, 82, 8, 7, 0x3A6EA5); Shed(-30, -86, 8, 7, 0x2E7D4F); Shed(24, -90, 8, 7, 0xE8842C);
    Hill(-30, 60, 9, 8, G, 2.5f, 0xD6BE8A, M_SAND); Hill(40, 24, 3.5f, 10, G, 2.0f, 0xD6BE8A, M_SAND); Hill(-66, 56, 8, 8, G, 3.0f, 0xD6BE8A, M_SAND);
    Hill(34, -60, 9, 8, G, 3.0f, 0xD6BE8A, M_SAND); Hill(-27, -52, 8, 9, G, 2.5f, 0xD6BE8A, M_SAND); Hill(80, 30, 8, 12, G, 3.5f, 0xD6BE8A, M_SAND); Hill(-82, -64, 7, 12, G, 3.5f, 0xD6BE8A, M_SAND);
    static const short T[][2] = {{-84,32},{-62,34},{-40,40},{-84,94},{-42,94},{40,94},{66,94},{84,80},{42,60},{74,44},{66,36},{42,42},{-84,-24},{-78,-48},{-44,-52},{-46,-62},{-76,-58},{-42,-42},{-84,-96},{-48,-94},{48,-96},{84,-72},{62,-64},{84,-24},{84,10},{46,-32},{-44,10},{-14,40},{14,40},{16,-40},{-18,-40},{-10,62},{10,-64}};
    for (int i = 0; i < N(T); i++) Palm(T[i][0], T[i][1]);
    static const short BU[][2] = {{-40,30},{40,36},{-40,-30},{40,-30},{-46,34},{72,60},{-72,-38},{20,-72},{-20,72},{24,66},{-64,-4},{56,-6},{-24,40},{22,-42}};
    for (int i = 0; i < N(BU); i++) Bush(BU[i][0], BU[i][1], 0x5E8A3A);
    static const short C[][3] = {{-12,82,0},{12,80,2},{0,60,0},{-8,42,3},{10,38,0},{-46,58,2},{38,68,0},{56,62,2},{-10,-80,0},{12,-76,3},{0,-58,0},{8,-40,2},{-10,-42,1},{-44,-20,2},{44,-6,0},{-52,-28,3},
        {52,28,1},{74,-26,2},{-64,62,0},{26,-52,2},{-20,-54,0},{20,54,1},{-44,-86,3},{44,88,2},{24,0,1},{-24,6,1}};
    Covers(C, N(C), stone2);
    Goals(-48, 0, 0.5f, 0, 0, 7, 50, -6, 0.5f);
    static const float IT[][3] = {{-65,13,1},{-65,13,4},{-65,13,8},{-63,-15,3},{0,0,7},{-12,0,5},{12,0,5},{0,12,5},{69,-2,6},{60,-18,6},{-3,30,0.5f},{4,-30,0.5f},{-33,-5,0.5f},{33,6,0.5f},
        {-71,45,1},{-45,54,4},{-72,73,4},{32,55,1},{78,72,4},{-73,-34,4},{-69,-80,4},{52,-42,4},{45,-72,4},{66,19,1},{0,70,0.5f},{0,-70,0.5f},{-34,83,1},{30,-86,1}};
    Items(IT, N(IT));
}

void load_big_map(int i) {
    static void (*const MAPS[8])(void) = { 0, big_suburbia, big_forts, big_build, big_ice, big_jungle, big_cavern, big_temple };
    cur = M_PLASTER; nholes = 0; G = 0;
    MAPS[i]();
    g_half_x = HX; g_half_y = HY; g_base = G;
}
