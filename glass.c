#include "glass.h"
#include "world.h"

Pane g_glass[MAX_GLASS];
int g_glass_count;

/* сетка 4x4 м, чтобы столкновения не перебирали все стёкла */
#define GB 64
#define GBN 48
static short bucket[GB][GB][GBN];
static unsigned char bn[GB][GB];

static int bk(float v) { int c = (int)floorf((v + 128.0f) / 4.0f); return c < 0 ? 0 : (c >= GB ? GB - 1 : c); }
void glass_clear(void) { g_glass_count = 0; memset(bn, 0, sizeof bn); }
void glass_restore(void) { for (int i = 0; i < g_glass_count; i++) g_glass[i].alive = 1; }
void glass_add(float x0, float y0, float z0, float x1, float y1, float z1) {
    if (g_glass_count >= MAX_GLASS) return;
    int id = g_glass_count++;
    g_glass[id] = (Pane){ x0, y0, z0, x1, y1, z1, 1 };
    for (int j = bk(z0); j <= bk(z1); j++) for (int i = bk(x0); i <= bk(x1); i++) if (bn[j][i] < GBN) bucket[j][i][bn[j][i]++] = (short)id;
}
int glass_overlap(float x0, float y0, float z0, float x1, float y1, float z1) {
    for (int j = bk(z0); j <= bk(z1); j++) for (int i = bk(x0); i <= bk(x1); i++) for (int k = 0; k < bn[j][i]; k++) {
        const Pane *p = &g_glass[bucket[j][i][k]];
        if (p->alive && x1 > p->x0 && x0 < p->x1 && y1 > p->y0 && y0 < p->y1 && z1 > p->z0 && z0 < p->z1) return 1;
    }
    return 0;
}
int glass_ray(V3 o, V3 d, float maxt, float *t) {
    int best = -1; float bt = maxt;
    float ix = 1.0f / (fabsf(d.x) < 1e-6f ? 1e-6f : d.x), iy = 1.0f / (fabsf(d.y) < 1e-6f ? 1e-6f : d.y), iz = 1.0f / (fabsf(d.z) < 1e-6f ? 1e-6f : d.z);
    for (int i = 0; i < g_glass_count; i++) {
        const Pane *p = &g_glass[i]; if (!p->alive) continue;
        float a = (p->x0 - o.x) * ix, b = (p->x1 - o.x) * ix, lo = fminf(a, b), hi = fmaxf(a, b);
        a = (p->y0 - o.y) * iy; b = (p->y1 - o.y) * iy; lo = fmaxf(lo, fminf(a, b)); hi = fminf(hi, fmaxf(a, b));
        a = (p->z0 - o.z) * iz; b = (p->z1 - o.z) * iz; lo = fmaxf(lo, fminf(a, b)); hi = fminf(hi, fmaxf(a, b));
        if (hi >= fmaxf(lo, 0) && fmaxf(lo, 0) < bt) { bt = fmaxf(lo, 0); best = i; }
    }
    if (t) *t = bt;
    return best;
}

/* ---------- поиск окон: проём в тонкой стене с подоконником, косяками и перемычкой ---------- */
static int axis;                    /* 0: стена вдоль x (смотрит по z), 1: вдоль z */
static int at(int u, int y, int w) {            /* u - вдоль стены, w - поперёк */
    return axis ? world_vox(w, y, u) != 0 : world_vox(u, y, w) != 0;
}
static int solid(int u, int y, int w) { return y < 0 ? 1 : at(u, y, w); }
static int thin_sill(int u, int y, int w) {     /* под окном стена, а не пол: с обеих сторон пусто */
    int a = 0, b = 0;
    for (int d = 1; d <= 4; d++) { if (!solid(u, y, w - d)) a = 1; if (!solid(u, y, w + d)) b = 1; }
    return a && b;
}
void glass_detect(void) {
    int top = world_top() + 2; if (top > VH - 1) top = VH - 1;
    for (axis = 0; axis < 2; axis++) {
        float hu = axis ? g_half_y : g_half_x, hw = axis ? g_half_x : g_half_y;
        int u0 = VN / 2 - (int)(hu * VPM) + 2, u1 = VN / 2 + (int)(hu * VPM) - 2;
        int w0 = VN / 2 - (int)(hw * VPM) + 3, w1 = VN / 2 + (int)(hw * VPM) - 3;
        for (int w = w0; w < w1; w++) for (int y = 3; y < top; y++) for (int u = u0; u < u1; u++) {
            if (at(u, y, w) || !solid(u - 1, y, w) || !solid(u, y - 1, w)) continue;
            int wd = 0;
            while (wd <= 34 && u + wd < u1 && !at(u + wd, y, w) && solid(u + wd, y - 1, w)) wd++;
            if (wd < 3 || wd > 34 || !at(u + wd, y, w)) continue;
            int ht = 0, lintel = 0;
            for (; ht <= 10; ht++) {
                int air = 0; for (int k = 0; k < wd; k++) air += !at(u + k, y + ht, w);
                if (air == wd && at(u - 1, y + ht, w) && at(u + wd, y + ht, w)) continue;
                lintel = air == 0; break;
            }
            if (!lintel || ht < 3 || ht > 10) continue;
            int mid = u + wd / 2;
            if (!solid(mid, y - 3, w) || !thin_sill(mid, y - 1, w)) continue;
            if (at(u - 1, y, w - 1) && at(u + wd, y, w - 1) && at(mid, y - 1, w - 1)) continue;   /* не первый слой стены */
            int th = 1; while (th < 5 && at(u - 1, y, w + th) && at(mid, y - 1, w + th) && !at(mid, y, w + th)) th++;
            if (th > 4) continue;
            float a = (u - VN / 2) / (float)VPM, b = (u + wd - VN / 2) / (float)VPM;
            float c = (w + th * 0.5f - VN / 2) / VPM;
            float lo = (float)y / VPM, hi = (float)(y + ht) / VPM;
            if (axis) glass_add(c - 0.04f, lo, a, c + 0.04f, hi, b);
            else glass_add(a, lo, c - 0.04f, b, hi, c + 0.04f);
        }
    }
}

/* окно 1.5 x 1 м в сплошной тонкой стене: под ним подоконник в метр, с обеих сторон свободно */
void glass_cut(int want) {
    int top = world_top() + 1; if (top > VH - 1) top = VH - 1;
    for (axis = 0; axis < 2 && g_glass_count < want; axis++) {
        float hu = axis ? g_half_y : g_half_x, hw = axis ? g_half_x : g_half_y;
        int u0 = VN / 2 - (int)(hu * VPM) + 8, u1 = VN / 2 + (int)(hu * VPM) - 8;
        int w0 = VN / 2 - (int)(hw * VPM) + 8, w1 = VN / 2 + (int)(hw * VPM) - 8;
        for (int w = w0; w < w1 && g_glass_count < want; w++)
        for (int y = 4; y + 5 < top && g_glass_count < want; y++)
        for (int u = u0; u + 9 < u1 && g_glass_count < want; u++) {
            if (!at(u, y, w) || at(u, y, w - 1)) continue;                 /* передняя грань стены */
            int th = 1; while (th < 8 && at(u, y, w + th)) th++;
            if (th > 6) continue;                                          /* не толще полутора метров */
            int ok = 1;
            for (int k = -2; k < 8 && ok; k++) for (int h = -4; h < 5 && ok; h++) {
                for (int t = 0; t < th; t++) if (!at(u + k, y + h, w + t)) ok = 0;   /* сплошная, с запасом по краям */
                if (at(u + k, y + h, w - 1) || at(u + k, y + h, w + th)) ok = 0;     /* ничего не прислонено */
            }
            if (!ok) continue;
            if (!solid(u + 3, y - 5, w - 2) && !solid(u + 3, y - 5, w + th + 1)) continue;   /* есть где стоять у окна */
            for (int k = 0; k < 6; k++) for (int h = 0; h < 4; h++) for (int t = 0; t < th; t++) {
                if (axis) world_clear_vox(w + t, y + h, u + k); else world_clear_vox(u + k, y + h, w + t);
            }
            float a = (u - VN / 2) / (float)VPM, b = a + 1.5f, c = (w + th * 0.5f - VN / 2) / VPM;
            float lo = (float)y / VPM, hi = lo + 1.0f;
            if (axis) glass_add(c - 0.04f, lo, a, c + 0.04f, hi, b);
            else glass_add(a, lo, c - 0.04f, b, hi, c + 0.04f);
            u += 24;                                                       /* окна не чаще чем через 6 м */
        }
    }
}

/* перегородка 3 м: подоконник, два столба, перемычка и стекло - на ровном свободном месте вдали от целей */
static int spot_free(float x, float z, float *h) {
    float s = world_surface(x, z, g_base + 0.6f);
    if (fabsf(s - g_base) > 0.3f) return 0;
    for (float dx = -2.5f; dx <= 2.5f; dx += 0.5f) for (float dz = -1.5f; dz <= 1.5f; dz += 0.5f) {
        if (fabsf(world_surface(x + dx, z + dz, g_base + 0.6f) - s) > 0.05f || water_level(x + dx, z + dz) > s - 0.1f) return 0;
        for (int y = (int)lroundf(s * VPM); y < (int)lroundf((s + 3) * VPM); y++)
            if (world_vox((int)floorf((x + dx) * VPM) + VN / 2, y, (int)floorf((z + dz) * VPM) + VN / 2)) return 0;
    }
    for (int i = 0; i < 2; i++) if (hypotf(x - g_flag[i].x, z - g_flag[i].y) < 6) return 0;
    for (int i = 0; i < 3; i++) if (hypotf(x - g_point[i].x, z - g_point[i].y) < 6) return 0;
    for (int i = 0; i < g_spawn_count; i++) if (hypotf(x - g_spawns[i].x, z - g_spawns[i].y) < 4) return 0;
    for (int i = 0; i < g_item_count; i++) if (hypotf(x - g_items[i].x, z - g_items[i].y) < 3) return 0;
    for (int i = 0; i < g_pad_count; i++) if (hypotf(x - g_pads[i].x, z - g_pads[i].y) < 4) return 0;
    *h = s; return 1;
}
void glass_booths(int want) {
    float bx[16], bz[16]; int n = 0;
    for (float z = 6; z < g_half_y - 4 && n < 16 && g_glass_count < want; z += 3.5f)
    for (float x = -g_half_x + 5; x < g_half_x - 5 && n < 16 && g_glass_count < want; x += 4.0f)
    for (int side = 1; side >= -1; side -= 2) {
        float px = x * side, pz = z * side, h; int near_ = 0;
        for (int i = 0; i < n; i++) if (hypotf(px - bx[i], pz - bz[i]) < 12) near_ = 1;
        if (near_ || n >= 16 || !spot_free(px, pz, &h)) continue;
        int ix = (int)floorf(px * VPM) + VN / 2, iz = (int)floorf(pz * VPM) + VN / 2, iy = (int)lroundf(h * VPM);
        for (int u = -6; u < 6; u++) for (int y = 0; y < 10; y++)
            if (y < 4 || y == 9 || u == -6 || u == 5) world_set_vox(ix + u, iy + y, iz, y == 9 ? 0x3E474F : 0x6B7680, M_METAL, DUR_DECOR);
        glass_add((ix - 5 - VN / 2) / (float)VPM, (iy + 4) / (float)VPM, (iz + 0.5f - VN / 2) / VPM - 0.04f,
                  (ix + 5 - VN / 2) / (float)VPM, (iy + 9) / (float)VPM, (iz + 0.5f - VN / 2) / VPM + 0.04f);
        bx[n] = px; bz[n] = pz; n++;
    }
}
