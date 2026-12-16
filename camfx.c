#include "camfx.h"
#include "common.h"

/* всё движение - на пружинах: толчок задаёт скорость, пружина возвращает на место */
typedef struct { float x, v; } Spring;
static struct {
    Spring pitch, yaw, roll, drop, back, gpitch, groll;
    float ly, lp, sly, slp;      /* отставание оружия от камеры: сырое и сглаженное */
    float t, trauma, shake, lean, turn, wall, speed, sprint, air, lyaw, lpitch;
    int has_last;
} c;

static void spr(Spring *s, float k, float damp, float dt) { s->v += (-k * s->x - damp * s->v) * dt; s->x += s->v * dt; }
static float noise(float t, float seed) { return sinf(t + seed) * 0.6f + sinf(t * 2.31f + seed * 3.7f) * 0.3f + sinf(t * 4.87f + seed * 1.9f) * 0.1f; }
static float ease(float from, float to, float rate, float dt) { return from + (to - from) * fminf(1, rate * dt); }

void camfx_reset(void) { memset(&c, 0, sizeof c); }
void camfx_fire(float kick) {
    c.pitch.v += 0.35f + kick * 11.0f; c.yaw.v += frange(-1, 1) * (0.15f + kick * 4.0f);
    c.roll.v += (rand() & 1 ? 1.0f : -1.0f) * (0.25f + kick * 9.0f);
    c.shake = fminf(1, c.shake + 0.22f + kick * 6.0f);     /* дрожь от выстрела; в очереди накапливается */
    c.back.v += 0.7f + kick * 8.0f;    c.gpitch.v += 1.0f + kick * 26.0f;
    c.groll.v += frange(-1, 1) * (0.5f + kick * 8.0f);
    c.trauma = fminf(1, c.trauma + kick * 0.9f);
}
void camfx_land(float v) {
    v = clampf(v, 0, 20);
    c.drop.v -= v * 0.11f; c.pitch.v -= v * 0.045f; c.gpitch.v -= v * 0.12f;
    c.trauma = fminf(1, c.trauma + v * 0.02f);
}
void camfx_hurt(float side) {
    c.roll.v += side * 1.1f; c.yaw.v += side * 0.35f; c.pitch.v += 0.45f;
    c.trauma = fminf(1, c.trauma + 0.3f);
}
void camfx_shake(float a) { c.trauma = fminf(1, c.trauma + a); }

CamOut camfx_update(const CamIn *in) {
    CamOut o; memset(&o, 0, sizeof o);
    float dt = in->dt, dyaw = 0, dpitch = 0;
    if (c.has_last) { dyaw = wrapang(in->yaw - c.lyaw); dpitch = in->pitch - c.lpitch; }
    c.lyaw = in->yaw; c.lpitch = in->pitch; c.has_last = 1;
    c.t += dt;
    for (float left = dt; left > 1e-6f; left -= 1.0f / 120.0f) {
        float h = fminf(left, 1.0f / 120.0f);
        spr(&c.pitch, 120, 15, h); spr(&c.yaw, 110, 14, h); spr(&c.roll, 90, 11, h);
        spr(&c.drop, 110, 14, h);  spr(&c.back, 190, 20, h);
        spr(&c.gpitch, 150, 17, h); spr(&c.groll, 120, 13, h);
    }
    c.speed = ease(c.speed, in->ground && in->alive ? fminf(1.5f, in->speed / 6.0f) : 0, 5, dt);
    c.sprint = ease(c.sprint, in->sprint, 6, dt);
    c.lean = ease(c.lean, -in->strafe * 0.016f, 6, dt);
    c.turn = ease(c.turn, dt > 0 ? clampf(-dyaw / dt * 0.010f, -0.055f, 0.055f) : 0, 8, dt);
    c.air = ease(c.air, in->ground ? 0 : clampf(in->vy * 0.0045f, -0.06f, 0.04f), 9, dt);
    c.wall = ease(c.wall, clampf((1.05f - in->wall_dist) / 0.65f, 0, 1), 10, dt);
    c.trauma = fmaxf(0, c.trauma - dt * 1.7f);
    c.shake *= expf(-8.0f * dt);
    {   float back = expf(-9.0f * dt), sm = 1 - expf(-18.0f * dt);
        c.ly = clampf((c.ly + dyaw) * back, -0.4f, 0.4f);
        c.lp = clampf((c.lp + dpitch) * back, -0.3f, 0.3f);
        c.sly += (c.ly - c.sly) * sm; c.slp += (c.lp - c.slp) * sm; }
    float swx = -0.06f * tanhf(c.sly / 0.16f), swy = -0.05f * tanhf(c.slp / 0.12f);
    o.lag_yaw = 0.17f * tanhf(c.sly / 0.17f) * (1 - 0.8f * in->zoom);
    o.lag_pitch = 0.12f * tanhf(c.slp / 0.12f) * (1 - 0.8f * in->zoom);

    float aim = 1.0f - 0.85f * in->zoom;                 /* в прицеле почти не качает */
    float s = in->strength * aim, ph = in->walk, a = c.speed;
    /* фаза: PI на шаг; вверх-вниз - раз в шаг, из стороны в сторону - раз в два */
    float step = -cosf(ph * 2), side = sinf(ph), sh = c.trauma * c.trauma, t = c.t;
    float k = c.shake * in->strength * (1.0f - 0.65f * in->zoom);    /* тряска стрельбы: в прицеле слабее, но есть */

    o.yaw   = (noise(t * 1.1f, 1) * 0.0030f + side * a * 0.0016f + c.yaw.x + noise(t * 31, 4) * sh * 0.035f) * s
            + noise(t * 47, 8) * k * 0.010f;
    o.pitch = (noise(t * 0.9f, 2) * 0.0025f + sinf(t * 1.7f) * 0.0022f + step * a * 0.0022f + c.pitch.x + c.air
               + noise(t * 37, 5) * sh * 0.035f) * s + noise(t * 53, 9) * k * 0.012f;
    o.roll  = (noise(t * 0.7f, 3) * 0.0050f + side * a * 0.0035f + c.lean + c.turn + c.roll.x + noise(t * 29, 6) * sh * 0.07f) * s
            + noise(t * 41, 10) * k * 0.022f;
    o.dx = side * a * 0.014f * s + noise(t * 44, 11) * k * 0.012f;
    o.dy = (step * a * 0.018f + c.drop.x) * s + noise(t * 49, 12) * k * 0.012f;
    o.fov = c.sprint * 7.0f * in->strength + c.back.x * 8.0f * s + k * 0.9f;

    float g = (0.45f + 0.55f * fminf(1.4f, in->strength)) * (1.0f - 0.8f * in->zoom);
    o.gx = (side * a * 0.009f + swx * 0.5f + noise(t * 1.4f, 7) * 0.0025f) * g;
    o.gy = (step * a * 0.007f - swy * 0.5f + sinf(t * 1.7f) * 0.004f + c.drop.x * 0.35f - c.air * 0.3f) * g;
    o.gz = c.back.x * (1.0f - 0.55f * in->zoom);
    o.grx = c.gpitch.x * 0.55f * (1.0f - 0.6f * in->zoom) + 0.0f;
    o.gry = side * a * 0.015f * g;
    o.grz = c.groll.x * 0.4f + swx * 1.6f * g - c.lean * 2.0f * g + side * a * 0.016f * g;
    o.blur_x = clampf(dt > 0 ? dyaw * 0.35f : 0, -0.035f, 0.035f);
    o.blur_y = clampf(dt > 0 ? -dpitch * 0.45f : 0, -0.035f, 0.035f);
    o.wall = c.wall;
    return o;
}
