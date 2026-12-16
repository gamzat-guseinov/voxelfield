#include "world.h"
#include "glass.h"

/* ============ воксельный мир: куб 0.25 м; столкновения, лучи и картинка берут одни и те же данные ============ */
static unsigned char vox[VH][VN][VN];       /* [y][z][x], 0 - воздух */
static unsigned char gnd[VN][VN];           /* цвет земли под y = 0 */
uint32_t pal_col[256]; unsigned char pal_mat[256], pal_dur[256]; static int pal_n;

static int vi(float v) { return (int)floorf(v * VPM) + VN / 2; }
int world_vox(int x, int y, int z) {
    if (x < 0 || z < 0 || x >= VN || z >= VN || y >= VH) return 0;
    return y < 0 ? gnd[z][x] : vox[y][z][x];
}
static int vox_top = VH - 1;                 /* самый высокий занятый слой */
int world_top(void) { return vox_top; }
static int pal(uint32_t c, int m, int dur) {
    for (int i = 1; i < pal_n; i++) if (pal_col[i] == c && pal_mat[i] == m && pal_dur[i] == dur) return i;
    if (pal_n >= 256) return 1;
    pal_col[pal_n] = c; pal_mat[pal_n] = (unsigned char)m; pal_dur[pal_n] = (unsigned char)dur; return pal_n++;
}
static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
/* тонкие детали (разметка, окна, обвязка) не добавляют кубы, а красят соседние - мерцать нечему */
static void paint(int x, int y, int z, int p) {
    if (y >= 0 && y < VH && vox[y][z][x]) vox[y][z][x] = (unsigned char)p;
    else if (y <= 0) gnd[z][x] = (unsigned char)p;
    else if (y - 1 < VH && vox[y - 1][z][x]) vox[y - 1][z][x] = (unsigned char)p;
}
static void voxelize(void) {
    memset(vox, 0, sizeof vox); pal_n = 1;
    memset(gnd, pal(g_theme.ground, g_theme.ground_mat, DUR_FIXED), sizeof gnd);
    for (int i = 0; i < g_box_count; i++) {
        const Box *b = &g_boxes[i]; int p = pal(b->color, b->mat, box_durability(b));
        const float lo[3] = {b->x0, b->y0, b->z0}, hi[3] = {b->x1, b->y1, b->z1};
        const int off[3] = {VN / 2, 0, VN / 2}, lim[3] = {VN, VH, VN};
        int a0[3], a1[3], thin[3];
        for (int k = 0; k < 3; k++) {
            thin[k] = hi[k] - lo[k] < 0.2f;
            if (thin[k]) { a0[k] = (int)floorf((lo[k] + hi[k]) * 0.5f * VPM) + off[k]; a1[k] = a0[k] + 1; }
            else {                                    /* lround симметричен: половины карты одинаковы */
                a0[k] = (int)lroundf(lo[k] * VPM) + off[k]; a1[k] = (int)lroundf(hi[k] * VPM) + off[k];
                if (a1[k] <= a0[k]) a1[k] = a0[k] + 1;
            }
            a0[k] = clampi(a0[k], 0, lim[k] - 1); a1[k] = clampi(a1[k], 0, lim[k]);
        }
        /* тонкая площадка без опоры (крыша, листья) - настоящий слой кубов, а не краска */
        if (thin[1] && !thin[0] && !thin[2] && a0[1] > 3) {
            int all = 0, held = 0;
            for (int z = a0[2]; z < a1[2]; z++) for (int x = a0[0]; x < a1[0]; x++, all++) held += vox[a0[1]][z][x] || vox[a0[1] - 1][z][x];
            if (held * 5 < all * 4) thin[1] = 0;
        }
        for (int y = a0[1]; y < a1[1]; y++) for (int z = a0[2]; z < a1[2]; z++) for (int x = a0[0]; x < a1[0]; x++) {
            if (thin[1]) paint(x, y, z, p);
            else if (thin[0] || thin[2]) {
                for (int d = 0; d < 3; d++) {         /* сам куб или соседний, где есть стена */
                    int s = d == 0 ? 0 : (d == 1 ? 1 : -1), xx = x + (thin[0] ? s : 0), zz = z + (thin[2] ? s : 0);
                    if (xx >= 0 && zz >= 0 && xx < VN && zz < VN && vox[y][zz][xx]) { vox[y][zz][xx] = (unsigned char)p; break; }
                }
            } else vox[y][z][x] = (unsigned char)p;
        }
    }
}
static int solid_i(int x, int y, int z) {
    if (y < 0) return 1;
    return x >= 0 && z >= 0 && y < VH && x < VN && z < VN && vox[y][z][x];
}
static int overlaps(float x0, float y0, float z0, float x1, float y1, float z1) {
    int ax = vi(x0 + 1e-4f), bx = vi(x1 - 1e-4f), az = vi(z0 + 1e-4f), bz = vi(z1 - 1e-4f);
    int ay = (int)floorf((y0 + 1e-4f) * VPM), by = (int)floorf((y1 - 1e-4f) * VPM);
    for (int y = ay; y <= by; y++) for (int z = az; z <= bz; z++) for (int x = ax; x <= bx; x++) if (solid_i(x, y, z)) return 1;
    return 0;
}
int collides(float x, float y, float z, float h) {
    if (y < -0.001f) return 1;
    return overlaps(x - RAD, y, z - RAD, x + RAD, y + h, z + RAD) || glass_overlap(x - RAD, y, z - RAD, x + RAD, y + h, z + RAD);
}
int pcol(V3 p) {
    if (p.y < 0.12f) return 1;
    return overlaps(p.x - 0.1f, p.y - 0.1f, p.z - 0.1f, p.x + 0.1f, p.y + 0.1f, p.z + 0.1f);
}
/* луч шагает по кубам (DDA) до первого занятого */
float ray_world(V3 o, V3 d, float maxt) {
    float best = maxt;
    if (d.y < -1e-6f) { float t = -o.y / d.y; if (t >= 0 && t < best) best = t; }
    int c[3] = {vi(o.x), (int)floorf(o.y * VPM), vi(o.z)}, st[3];
    float tn[3], td[3];
    const float oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z};
    for (int k = 0; k < 3; k++) {
        float cell = (float)(c[k] - (k == 1 ? 0 : VN / 2));
        st[k] = dd[k] > 0 ? 1 : -1;
        if (fabsf(dd[k]) < 1e-6f) { tn[k] = td[k] = 1e30f; continue; }
        td[k] = 1.0f / (VPM * fabsf(dd[k]));
        tn[k] = ((cell + (dd[k] > 0)) / VPM - oo[k]) / dd[k];
    }
    float t = 0;
    while (t < best) {
        if (c[1] >= 0 && solid_i(c[0], c[1], c[2])) return t;
        if (c[1] > vox_top && d.y >= 0) break;          /* выше всех построек лучу не во что попасть */
        int k = tn[0] < tn[1] ? (tn[0] < tn[2] ? 0 : 2) : (tn[1] < tn[2] ? 1 : 2);
        t = tn[k]; tn[k] += td[k]; c[k] += st[k];
    }
    return best;
}
void world_clear_vox(int x, int y, int z) { if (x >= 0 && z >= 0 && y >= 0 && x < VN && z < VN && y < VH) vox[y][z][x] = 0; }
void world_set_vox(int x, int y, int z, uint32_t color, int mat, int dur) {
    if (x >= 0 && z >= 0 && y >= 0 && x < VN && z < VN && y < VH) { vox[y][z][x] = (unsigned char)pal(color, mat, dur); if (y > vox_top) vox_top = y; }
}
float world_surface(float x, float z, float maxh) {
    int ix = vi(x), iz = vi(z);
    for (int k = (int)floorf((maxh + 0.2f) * VPM); k > 0; k--) if (!solid_i(ix, k, iz) && solid_i(ix, k - 1, iz)) return (float)k / VPM;
    return 0;
}

/* ============ навигация с учётом высоты: узлы (клетка 1x1, этаж), A* ============ */
#define NN (NAVN * NAVN * NL)
float nsurf[NAVN * NAVN][NL];
unsigned char nsn[NAVN * NAVN];
unsigned char nreach[NN];
int nav_reach_n;
static signed char nedge[NN][8];
static unsigned char nwall[NN];
static int bfs_q[NN];
static const int DX8[8] = {1, 1, 0, -1, -1, -1, 0, 1}, DZ8[8] = {0, 1, 1, 1, 0, -1, -1, -1};

int cell_c(float v) { int c = (int)floorf(v + NAVN / 2); return c < 0 ? 0 : (c >= NAVN ? NAVN - 1 : c); }
float cell_w(int c) { return -(NAVN / 2) + c + 0.5f; }
static int headroom(float x, float z, float top) {
    int ix = vi(x), iz = vi(z), k1 = (int)floorf((top + 1.8f) * VPM - 1e-4f);
    for (int k = (int)lroundf(top * VPM); k <= k1; k++) if (solid_i(ix, k, iz)) return 0;
    return 1;
}
static int blocked_at(float x, float z, float h, float half) {
    return overlaps(x - half, h + 0.6f, z - half, x + half, h + 1.75f, z + half);
}
static float stand_h(float x, float z, float hc) {
    int ix = vi(x), iz = vi(z);
    for (int k = (int)floorf((hc + STEPUP) * VPM + 1e-4f); k >= 0; k--)
        if (!solid_i(ix, k, iz) && solid_i(ix, k - 1, iz) && headroom(x, z, (float)k / VPM)) return (float)k / VPM;
    return -1;
}
int walk_sim(float x0, float z0, float h0, float x1, float z1, float half, float *hend) {
    float dx = x1 - x0, dz = z1 - z0, d = sqrtf(dx*dx + dz*dz); int n = (int)(d / 0.3f) + 1; float h = h0;
    for (int i = 1; i <= n; i++) {
        float t = (float)i / n, x = x0 + dx * t, z = z0 + dz * t;
        float nh = stand_h(x, z, h);
        if (nh < 0 || blocked_at(x, z, nh, half)) return 0;
        h = nh;
    }
    *hend = h; return 1;
}
int nav_node(float x, float z, float y) {
    int cx = cell_c(x), cz = cell_c(z), any = -1; float ad = 1e9f;
    for (int r = 0; r <= 6; r++) {
        int best = -1; float bd = 1e9f;
        for (int dz = -r; dz <= r; dz++) for (int dx = -r; dx <= r; dx++) {
            if (abs(dx) != r && abs(dz) != r) continue;
            int nx = cx + dx, nz = cz + dz;
            if (nx < 0 || nz < 0 || nx >= NAVN || nz >= NAVN) continue;
            int c = nz * NAVN + nx;
            for (int l = 0; l < nsn[c]; l++) {
                if (nav_reach_n > 0 && !nreach[c * NL + l]) continue;
                float d = fabsf(nsurf[c][l] - y); if (d < bd) { bd = d; best = c * NL + l; }
            }
        }
        if (best >= 0 && bd < 1.2f) return best;
        if (best >= 0 && bd < ad) { ad = bd; any = best; }
    }
    return any;
}
static void nav_build(void) {
    memset(nsn, 0, sizeof nsn); memset(nedge, -1, sizeof nedge); memset(nreach, 0, sizeof nreach); nav_reach_n = 0;
    for (int cz = 0; cz < NAVN; cz++) for (int cx = 0; cx < NAVN; cx++) {
        int c = cz * NAVN + cx; float x = cell_w(cx), z = cell_w(cz);
        if (fabsf(x) > g_half_x + 1 || fabsf(z) > g_half_y + 1) continue;
        int ix = vi(x), iz = vi(z);
        for (int k = 0; k < VH && nsn[c] < NL; k++) {
            float top = (float)k / VPM;
            if (!solid_i(ix, k, iz) && solid_i(ix, k - 1, iz) && headroom(x, z, top) && !blocked_at(x, z, top, 0.42f)) nsurf[c][nsn[c]++] = top;
        }
    }
    for (int cz = 0; cz < NAVN; cz++) for (int cx = 0; cx < NAVN; cx++) {
        int c = cz * NAVN + cx;
        for (int l = 0; l < nsn[c]; l++) for (int d = 0; d < 8; d++) {
            int nx = cx + DX8[d], nz = cz + DZ8[d];
            if (nx < 0 || nz < 0 || nx >= NAVN || nz >= NAVN) continue;
            int n = nz * NAVN + nx; float he;
            if (!nsn[n]) continue;
            if (!walk_sim(cell_w(cx), cell_w(cz), nsurf[c][l], cell_w(nx), cell_w(nz), 0.33f, &he)) continue;
            for (int j = 0; j < nsn[n]; j++) if (fabsf(nsurf[n][j] - he) < 0.35f) { nedge[c * NL + l][d] = (signed char)j; break; }
        }
    }
    for (int id = 0; id < NN; id++) { int open = 0; for (int d = 0; d < 8; d++) open += nedge[id][d] >= 0; nwall[id] = (unsigned char)(8 - open); }
    /* достижимость от точки появления игрока: цели и спауны только в связной области */
    int s = nav_node(g_spawn_x, g_spawn_y, g_spawn_z), head = 0, tail = 0;
    if (s < 0) return;
    nreach[s] = 1; bfs_q[tail++] = s;
    int count = 0;
    while (head < tail) {
        int id = bfs_q[head++], c = id / NL, cx = c % NAVN, cz = c / NAVN; count++;
        for (int d = 0; d < 8; d++) {
            int tl = nedge[id][d]; if (tl < 0) continue;
            int ni = ((cz + DZ8[d]) * NAVN + cx + DX8[d]) * NL + tl;
            if (!nreach[ni]) { nreach[ni] = 1; bfs_q[tail++] = ni; }
        }
    }
    nav_reach_n = count;
}
static void find_top(void) {
    for (vox_top = VH - 1; vox_top > 0; vox_top--)
        for (int z = 0; z < VN; z++) for (int x = 0; x < VN; x++) if (vox[vox_top][z][x]) return;
}
void world_build(void) {
    glass_clear(); voxelize(); find_top();
    glass_detect();                          /* стеклим готовые проёмы */
    if (g_glass_count < 40) glass_cut(40);   /* где окон мало - прорезаем их в стенах */
    if (g_glass_count < 10) glass_booths(10);   /* стен нет вовсе - ставим остеклённые перегородки */
    nav_build(); }

static float a_g[NN]; static int a_from[NN]; static unsigned char a_closed[NN];
static float hp_f[NN * 8]; static int hp_i[NN * 8]; static int hp_n;
static void hpush(float f, int i) {
    int k = hp_n++;
    while (k > 0) { int p = (k - 1) / 2; if (hp_f[p] <= f) break; hp_f[k] = hp_f[p]; hp_i[k] = hp_i[p]; k = p; }
    hp_f[k] = f; hp_i[k] = i;
}
static int hpop(void) {
    int r = hp_i[0]; hp_n--;
    if (hp_n > 0) {
        float f = hp_f[hp_n]; int ii = hp_i[hp_n]; int k = 0;
        for (;;) {
            int c = 2 * k + 1; if (c >= hp_n) break;
            if (c + 1 < hp_n && hp_f[c + 1] < hp_f[c]) c++;
            if (hp_f[c] >= f) break;
            hp_f[k] = hp_f[c]; hp_i[k] = hp_i[c]; k = c;
        }
        hp_f[k] = f; hp_i[k] = ii;
    }
    return r;
}
static float nav_hh(int a, int b) {
    a /= NL; b /= NL;
    float dx = (float)abs(a % NAVN - b % NAVN), dz = (float)abs(a / NAVN - b / NAVN);
    return (dx + dz) + (1.414f - 2) * (dx < dz ? dx : dz);
}
int path_find(float sx, float sz, float sy, float gx, float gz, float gy, Cell *out, int maxn) {
    int s = nav_node(sx, sz, sy), g = nav_node(gx, gz, gy);
    if (s < 0 || g < 0) return 0;
    memset(a_closed, 0, sizeof a_closed);
    for (int i = 0; i < NN; i++) a_g[i] = 1e9f;
    hp_n = 0; a_g[s] = 0; a_from[s] = -1; hpush(nav_hh(s, g), s);
    while (hp_n > 0) {
        int id = hpop();
        if (a_closed[id]) continue;
        a_closed[id] = 1;
        if (id == g) break;
        int c = id / NL, cx = c % NAVN, cz = c / NAVN;
        for (int d = 0; d < 8; d++) {
            int tl = nedge[id][d]; if (tl < 0) continue;
            int ni = ((cz + DZ8[d]) * NAVN + cx + DX8[d]) * NL + tl;
            if (a_closed[ni]) continue;
            /* узлы у стен дороже: боты не трутся об углы */
            float ng = a_g[id] + ((DX8[d] && DZ8[d]) ? 1.414f : 1.0f) + fabsf(nsurf[ni / NL][tl] - nsurf[c][id % NL]) * 0.2f + (nwall[ni] ? 0.6f : 0.0f);
            if (ng < a_g[ni]) { a_g[ni] = ng; a_from[ni] = id; hpush(ng + nav_hh(ni, g) * 1.15f, ni); }
        }
    }
    if (!a_closed[g]) return 0;
    int n = 0; for (int c = g; c >= 0; c = a_from[c]) n++;
    int keep = n < maxn ? n : maxn;
    int idx = n - 1;
    for (int id = g; id >= 0; id = a_from[id], idx--) if (idx < keep) {
        int c = id / NL; out[idx].x = (short)(c % NAVN); out[idx].z = (short)(c / NAVN); out[idx].l = (signed char)(id % NL);
    }
    return keep;
}
/* случайная достижимая точка на высоте (мост, площадка, крыша) */
int rand_high(float *x, float *z, float *y) {
    for (int t = 0; t < 2000; t++) {
        int cx = rand() % NAVN, cz = rand() % NAVN, c = cz * NAVN + cx;
        for (int l = nsn[c] - 1; l >= 0; l--) if (nsurf[c][l] > g_base + 1.5f && nreach[c * NL + l]) { *x = cell_w(cx); *z = cell_w(cz); *y = nsurf[c][l]; return 1; }
    }
    return 0;
}
/* случайная достижимая точка; side: +1 только z>0, -1 только z<0, 0 любая */
int rand_free(float *x, float *z, float *y, int side) {
    for (int t = 0; t < 800; t++) {
        int cx = rand() % NAVN, cz = rand() % NAVN, c = cz * NAVN + cx;
        if (!nsn[c]) continue;
        float wz = cell_w(cz);
        if ((side > 0 && wz < 0) || (side < 0 && wz > 0)) continue;
        int l = rand() % nsn[c];
        if (!nreach[c * NL + l]) continue;
        *x = cell_w(cx); *z = wz; *y = nsurf[c][l]; return 1;
    }
    return 0;
}
