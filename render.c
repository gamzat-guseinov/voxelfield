#include "render.h"
#include "world.h"

float g_dim = 1.0f, g_vox = 0.0f;
int g_shadows = 1;
float g_ui_px = 1.0f;
static Batch sky_b, mesh_b;

/* ============ батчи ============ */
static Vertex *bnext(Batch *b) {
    if (b->n == b->cap) { b->cap = b->cap ? b->cap * 2 : 4096; b->v = realloc(b->v, (size_t)b->cap * sizeof(Vertex)); }
    return &b->v[b->n++];
}
static uint8_t c8(float v) { return (uint8_t)clampf(v, 0, 255); }
static void put(Batch *b, V3 p, float r, float g, float bl, float al) {
    Vertex *v = bnext(b);
    v->x = p.x; v->y = p.y; v->z = p.z; v->r = c8(r); v->g = c8(g); v->b = c8(bl); v->a = c8(al * 255);
}
void bquad(Batch *b, V3 p0, V3 p1, V3 p2, V3 p3, uint32_t col, float sh, float al) {
    float r = ((col >> 16) & 255) * sh, g = ((col >> 8) & 255) * sh, bl = (col & 255) * sh;
    const V3 q[6] = {p0, p1, p2, p0, p2, p3};
    for (int i = 0; i < 6; i++) put(b, q[i], r, g, bl, al);
}
static float hash3(int x, int y, int z) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)z * 1442695041u; h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 1023) / 1023.0f;
}
/* коробка модели; при g_vox > 0 грани делятся на кубики с разным оттенком */
void bbox(Batch *b, const M4 *m, V3 c, V3 h, uint32_t col, float al) {
    /* детали разного цвета чуть разного размера: общие плоскости не мерцают */
    float e = g_vox * 0.012f * (float)((col * 2654435761u) >> 29);
    h.x += e; h.y += e; h.z += e;
    float x0=c.x-h.x, y0=c.y-h.y, z0=c.z-h.z, x1=c.x+h.x, y1=c.y+h.y, z1=c.z+h.z;
    V3 f[6][4] = {
        {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1},{x1,y1,z0}},
        {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}},
        {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}},
        {{x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}},
        {{x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}},
        {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}
    };
    static const float sh[6] = {1.0f, 0.5f, 0.82f, 0.82f, 0.66f, 0.66f};
    for (int i = 0; i < 6; i++) {
        V3 p0 = f[i][0], eu = vsub(f[i][1], p0), ev = vsub(f[i][3], p0);
        int nu = 1, nv = 1;
        if (g_vox > 0) {
            nu = (int)(vlen(eu) / g_vox + 0.5f); nv = (int)(vlen(ev) / g_vox + 0.5f);
            nu = nu < 1 ? 1 : (nu > 6 ? 6 : nu); nv = nv < 1 ? 1 : (nv > 6 ? 6 : nv);
        }
        for (int u = 0; u < nu; u++) for (int v = 0; v < nv; v++) {
            V3 q = vadd(p0, vadd(vmul(eu, (float)u / nu), vmul(ev, (float)v / nv))), du = vmul(eu, 1.0f / nu), dv = vmul(ev, 1.0f / nv);
            float j = g_vox > 0 ? 0.9f + 0.18f * hash3(u + i * 7, v, (int)(col & 1023)) : 1.0f;
            bquad(b, m_pt(m, q), m_pt(m, vadd(q, du)), m_pt(m, vadd(q, vadd(du, dv))), m_pt(m, vadd(q, dv)), col, sh[i] * g_dim * j, al);
        }
    }
}
void q2(Batch *b, float x, float y, float w, float h, uint32_t col, float al) {
    float s = g_ui_px;                              /* края - строго по пикселям экрана */
    float ex = floorf((x + w) * s + 0.5f), ey = floorf((y + h) * s + 0.5f), sx = floorf(x * s + 0.5f), sy = floorf(y * s + 0.5f);
    if (w > 0 && ex <= sx) ex = sx + 1;
    if (h > 0 && ey <= sy) ey = sy + 1;
    x = sx / s; y = sy / s; w = (ex - sx) / s; h = (ey - sy) / s;
    bquad(b, v3(x,y,0), v3(x+w,y,0), v3(x+w,y+h,0), v3(x,y+h,0), col, 1, al);
}
static void pointers(const Batch *b) {
    glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &b->v[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &b->v[0].r);
}
void draw_batch(const Batch *b) {
    if (b->n == 0) return;
    pointers(b);
    glDrawArrays(GL_TRIANGLES, 0, b->n);
}

/* ============ воксельный меш: по одной грани на куб, свет и тени запекаются ============ */
/* узор материала задаётся оттенком каждого куба */
static float pattern(int m, int x, int y, int z) {
    float n = hash3(x, y, z); int u = x + z;
    switch (m) {
    case M_BRICK:    return 0.84f + 0.26f * hash3((u + (y & 1)) >> 1, y, (x - z) >> 3);
    case M_WOOD:     return 0.82f + 0.2f * hash3(y * 3 + ((x - z) >> 6), (u >> 5), y) + 0.06f * n;
    case M_CONCRETE: return (y % 6 == 0 && (u & 7) == 0) ? 0.82f : 0.93f + 0.1f * hash3(x >> 3, y >> 2, z >> 3) + 0.05f * n;
    case M_METAL:    return ((u & 1) ? 0.9f : 1.05f) - (hash3(x >> 2, y >> 2, z >> 2) > 0.88f ? 0.12f : 0);
    case M_STONE:    return 0.8f + 0.3f * hash3((x + ((y >> 1) & 1)) >> 1, y >> 1, z >> 1) + 0.05f * n;
    case M_SAND:     return 0.93f + 0.1f * hash3(x >> 2, y, z >> 2) + 0.05f * n;
    case M_GRASS:    return 0.84f + 0.18f * hash3(x >> 2, y, z >> 2) + 0.14f * n;
    case M_ASPHALT:  return 0.88f + 0.2f * n;
    case M_SNOW:     return 0.95f + 0.07f * n;
    case M_WATER:    return 0.86f + 0.2f * hash3(x >> 3, 0, z >> 1) + 0.04f * n;
    case M_PLASTER:  return 0.94f + 0.08f * hash3(x >> 2, y >> 2, z >> 2) + 0.03f * n;
    default:         return 1.0f;
    }
}
static int mhx, mhz;                                 /* границы карты в кубах */
static void mesh_cube_face(const int c[3], int axis, int dir, V3 sun, uint32_t col[4], V3 pos[4]) {
    int ua = (axis + 1) % 3, va = (axis + 2) % 3;
    int p = world_vox(c[0], c[1], c[2]);
    uint32_t base = c[1] < 0 ? pal_col[p] : pal_col[p];
    int q = c[1] < 0 ? ~3 : ~1;                      /* шум: земля - пятнами по 1 м, стены - по 0.5 м */
    float pat = pattern(pal_mat[p], c[0] & q, pal_mat[p] == M_BRICK || pal_mat[p] == M_WOOD ? c[1] : c[1] & q, c[2] & q);
    pat = floorf(pat * 25.0f + 0.5f) / 25.0f;        /* мало оттенков - грани лучше объединяются */
    float n[3] = {0, 0, 0}; n[axis] = (float)dir;
    float cen[3];
    for (int k = 0; k < 3; k++) cen[k] = ((float)(c[k] - (k == 1 ? 0 : VN / 2)) + 0.5f) / VPM + n[k] * 0.5f / VPM;
    float nl = n[0] * sun.x + n[1] * sun.y + n[2] * sun.z, shade = 0;
    if (nl > 0 && g_theme.sun[0] > 0) {          /* в пещере солнца нет - лучи не нужны */
        V3 o = v3(cen[0] + n[0] * 0.02f, cen[1] + n[1] * 0.02f, cen[2] + n[2] * 0.02f);
        shade = (!g_shadows || ray_world(o, sun, 45) >= 44.9f) ? nl : 0;
    }
    float side = axis == 1 ? (dir > 0 ? 1.0f : 0.6f) : (axis == 0 ? 0.9f : 0.82f);
    float lamp[3] = {0, 0, 0};                          /* лампы и кристаллы карты */
    for (int i = 0; i < g_lamp_count; i++) {
        const Lamp *l = &g_lamps[i];
        float dx = l->x - cen[0], dy = l->y - cen[1], dz = l->z - cen[2], d2 = dx*dx + dy*dy + dz*dz;
        if (d2 >= l->radius * l->radius) continue;
        float d = sqrtf(d2) + 1e-4f, facing = (n[0]*dx + n[1]*dy + n[2]*dz) / d;
        if (facing <= 0) continue;
        float f = 1 - d / l->radius; f = f * f * (0.5f + 0.5f * facing) * 1.6f;
        lamp[0] += l->r * f; lamp[1] += l->g * f; lamp[2] += l->b * f;
    }
    static const int DU[4] = {0, 1, 1, 0}, DV[4] = {0, 0, 1, 1};
    for (int q = 0; q < 4; q++) {
        int su = DU[q] ? 1 : -1, sv = DV[q] ? 1 : -1;
        int a[3] = {c[0], c[1], c[2]}; a[axis] += dir;
        int b1[3] = {a[0], a[1], a[2]}, b2[3] = {a[0], a[1], a[2]}, b3[3] = {a[0], a[1], a[2]};
        b1[ua] += su; b2[va] += sv; b3[ua] += su; b3[va] += sv;
        int s1 = world_vox(b1[0], b1[1], b1[2]) != 0, s2 = world_vox(b2[0], b2[1], b2[2]) != 0;
        int occ = s1 && s2 ? 3 : s1 + s2 + (world_vox(b3[0], b3[1], b3[2]) != 0);
        float ao = 1.0f - 0.14f * occ;
        uint32_t out = 0;
        for (int k = 0; k < 3; k++) {
            float light = (g_theme.amb[k] * side + g_theme.sun[k] * shade + lamp[k]) * ao * pat;
            out |= (uint32_t)clampf(((base >> (16 - 8 * k)) & 255) * light, 0, 255) << (16 - 8 * k);
        }
        col[q] = out | (pal_mat[p] == M_WATER ? 0x01000000u : 0);   /* пометка воды для шейдера */
        float v[3];
        for (int k = 0; k < 3; k++) v[k] = (float)(c[k] - (k == 1 ? 0 : VN / 2)) / VPM;
        v[axis] += dir > 0 ? 1.0f / VPM : 0; v[ua] += (float)DU[q] / VPM; v[va] += (float)DV[q] / VPM;
        pos[q] = v3(v[0], v[1], v[2]);
    }
}
static void emit(const V3 p[4], const uint32_t c[4]) {
    static const int A[6] = {0,1,2,0,2,3}, B_[6] = {1,2,3,1,3,0};
    int lum[4]; for (int i = 0; i < 4; i++) lum[i] = (int)((c[i] >> 16 & 255) + (c[i] >> 8 & 255) + (c[i] & 255));
    const int *ix = lum[0] + lum[2] < lum[1] + lum[3] ? B_ : A;
    for (int i = 0; i < 6; i++) put(&mesh_b, p[ix[i]], c[ix[i]] >> 16 & 255, c[ix[i]] >> 8 & 255, c[ix[i]] & 255, c[ix[i]] >> 24 ? 0.996f : 1.0f);
}
static int visible(const int c[3], int axis, int dir) {
    if (!world_vox(c[0], c[1], c[2])) return 0;
    int n[3] = {c[0], c[1], c[2]}; n[axis] += dir;
    if (n[0] < VN/2 - mhx || n[0] >= VN/2 + mhx || n[2] < VN/2 - mhz || n[2] >= VN/2 + mhz) return 0;
    if (n[1] < 0) return 0;
    return !world_vox(n[0], n[1], n[2]);
}
#define CHUNK 128                     /* 32 м */
#define NCH (VN / CHUNK)
#define KEEP 0x02000000u              /* в маске: здесь есть однотонная грань */
typedef struct { GLuint list; float x0, z0, x1, z1, y1; } Chunk;
static Chunk chunk[NCH * NCH];
static int nchunk;

/* один кусок мира: соседние одинаковые грани склеиваются в большие прямоугольники */
static void mesh_region(const int lo[3], const int hi[3], V3 sun) {
    static uint32_t mask[CHUNK * CHUNK];
    for (int axis = 0; axis < 3; axis++) for (int dir = -1; dir <= 1; dir += 2) {
        int ua = (axis + 1) % 3, va = (axis + 2) % 3;
        int nu = hi[ua] - lo[ua], nv = hi[va] - lo[va];
        for (int s = lo[axis]; s < hi[axis]; s++) {
            int any = 0;
            for (int v = 0; v < nv; v++) for (int u = 0; u < nu; u++) {
                int c[3]; c[axis] = s; c[ua] = lo[ua] + u; c[va] = lo[va] + v;
                mask[v * nu + u] = 0;
                if (!visible(c, axis, dir)) continue;
                V3 p[4]; uint32_t col[4];
                mesh_cube_face(c, axis, dir, sun, col, p);
                if (col[0] == col[1] && col[1] == col[2] && col[2] == col[3]) { mask[v * nu + u] = col[0] | KEEP; any = 1; }
                else emit(p, col);
            }
            if (!any) continue;
            for (int v = 0; v < nv; v++) for (int u = 0; u < nu; u++) {
                uint32_t m = mask[v * nu + u];
                if (!m) continue;
                int w = 1, h = 1;
                while (u + w < nu && mask[v * nu + u + w] == m) w++;
                for (; v + h < nv; h++) {
                    int k = 0; while (k < w && mask[(v + h) * nu + u + k] == m) k++;
                    if (k < w) break;
                }
                for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) mask[(v + y) * nu + u + x] = 0;
                int c[3]; c[axis] = s; c[ua] = lo[ua] + u; c[va] = lo[va] + v;
                float o[3], du[3] = {0, 0, 0}, dv[3] = {0, 0, 0};
                for (int k = 0; k < 3; k++) o[k] = (float)(c[k] - (k == 1 ? 0 : VN / 2)) / VPM;
                o[axis] += dir > 0 ? 1.0f / VPM : 0; du[ua] = (float)w / VPM; dv[va] = (float)h / VPM;
                V3 q[4] = { v3(o[0], o[1], o[2]), v3(o[0] + du[0], o[1] + du[1], o[2] + du[2]),
                            v3(o[0] + du[0] + dv[0], o[1] + du[1] + dv[1], o[2] + du[2] + dv[2]), v3(o[0] + dv[0], o[1] + dv[1], o[2] + dv[2]) };
                uint32_t k = m & ~KEEP, cc[4] = {k, k, k, k};
                emit(q, cc);
            }
        }
    }
}
void render_world_build(void) {
    V3 sun = vnorm(v3(g_theme.sun_x, g_theme.sun_y, g_theme.sun_z));
    mhx = (int)(g_half_x * VPM) + 1; mhz = (int)(g_half_y * VPM) + 1;
    for (int i = 0; i < nchunk; i++) glDeleteLists(chunk[i].list, 1);
    nchunk = 0;
    static Lamp all[MAX_LAMPS];
    int nall = g_lamp_count, top = world_top() + 1;
    memcpy(all, g_lamps, sizeof(Lamp) * (size_t)nall);
    const int x0 = VN/2 - mhx - 1, x1 = VN/2 + mhx + 1, z0 = VN/2 - mhz - 1, z1 = VN/2 + mhz + 1;
    for (int cz = z0; cz < z1; cz += CHUNK) for (int cx = x0; cx < x1; cx += CHUNK) {
        const int lo[3] = {cx, -1, cz}, hi[3] = {cx + CHUNK < x1 ? cx + CHUNK : x1, top, cz + CHUNK < z1 ? cz + CHUNK : z1};
        Chunk ch = { 0, (float)(lo[0] - VN/2) / VPM, (float)(lo[2] - VN/2) / VPM, (float)(hi[0] - VN/2) / VPM, (float)(hi[2] - VN/2) / VPM, (float)top / VPM };
        g_lamp_count = 0;                             /* при запекании - только лампы, достающие до куска */
        for (int i = 0; i < nall; i++)
            if (all[i].x + all[i].radius > ch.x0 && all[i].x - all[i].radius < ch.x1 && all[i].z + all[i].radius > ch.z0 && all[i].z - all[i].radius < ch.z1)
                g_lamps[g_lamp_count++] = all[i];
        mesh_b.n = 0;
        mesh_region(lo, hi, sun);
        if (!mesh_b.n || nchunk >= NCH * NCH) continue;
        ch.list = glGenLists(1);
        glNewList(ch.list, GL_COMPILE);
        draw_batch(&mesh_b);
        glEndList();
        chunk[nchunk++] = ch;
    }
    memcpy(g_lamps, all, sizeof(Lamp) * (size_t)nall); g_lamp_count = nall;
    free(mesh_b.v); memset(&mesh_b, 0, sizeof mesh_b);
}
/* кусок целиком за одной из плоскостей кадра - не рисуем */
static int in_view(const M4 *m, const Chunk *c) {
    for (int axis = 0; axis < 3; axis++) for (int sg = -1; sg <= 1; sg += 2) {
        float a = m->m[3] + sg * m->m[axis], b = m->m[7] + sg * m->m[4 + axis], cc = m->m[11] + sg * m->m[8 + axis], d = m->m[15] + sg * m->m[12 + axis];
        float x = a > 0 ? c->x1 : c->x0, y = b > 0 ? c->y1 : -0.5f, z = cc > 0 ? c->z1 : c->z0;
        if (a * x + b * y + cc * z + d < 0) return 0;
    }
    return 1;
}
void render_world(const M4 *pv, V3 eye, float maxd) {
    for (int i = 0; i < nchunk; i++) {
        const Chunk *c = &chunk[i];
        float dx = fmaxf(0, fmaxf(c->x0 - eye.x, eye.x - c->x1)), dz = fmaxf(0, fmaxf(c->z0 - eye.z, eye.z - c->z1));
        if (dx*dx + dz*dz > maxd*maxd || !in_view(pv, c)) continue;
        glCallList(c->list);
    }
}

/* поверхность воды; flat = 1 - без шейдера: цветные квадраты с бегущей рябью */
static Batch water_b;
void render_water(int flat, float t) {
    water_b.n = 0;
    float step = flat ? 1.0f : 4.0f;
    for (int i = 0; i < g_water_count; i++) {
        const Water *w = &g_water[i];
        for (float z = w->z0; z < w->z1 - 0.01f; z += step) for (float x = w->x0; x < w->x1 - 0.01f; x += step) {
            float x1 = fminf(w->x1, x + step), z1 = fminf(w->z1, z + step), s = 1;
            if (flat) s = 0.9f + 0.12f * sinf(x * 1.3f + t * 1.8f) * sinf(z * 1.1f - t * 1.4f) + (hash3((int)x, (int)z, (int)(t * 2)) > 0.93f ? 0.25f : 0);
            float y = w->y + 0.025f;          /* чуть выше настилов того же уровня: вода всегда выигрывает */
            bquad(&water_b, v3(x, y, z), v3(x1, y, z), v3(x1, y, z1), v3(x, y, z1), 0x2F86A8, s, 0.62f);
        }
    }
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2.0f, -8.0f);
    draw_batch(&water_b);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
}

/* ============ небо: градиент, квадратное солнце, воксельные облака ============ */
static void sky_vert(V3 p, uint32_t c, float al) { put(&sky_b, p, (c >> 16) & 255, (c >> 8) & 255, c & 255, al); }
static uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t r = 0;
    for (int s = 0; s <= 16; s += 8) r |= (uint32_t)(((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t) << s;
    return r;
}
void render_sky(V3 eye) {
    sky_b.n = 0;
    static const float EL[7] = {-0.35f, 0.0f, 0.09f, 0.22f, 0.45f, 0.85f, 1.5707f};
    static const float MIX[7] = {0, 0, 0.3f, 0.6f, 0.82f, 0.95f, 1};
    for (int e = 0; e < 6; e++) for (int a = 0; a < 24; a++) {
        const int DA[6] = {0,1,1,0,1,0}, DE[6] = {0,0,1,0,1,1};
        for (int k = 0; k < 6; k++) {
            int ei = e + DE[k]; float az = (a + DA[k]) * PI / 12;
            V3 p = v3(eye.x + cosf(az) * cosf(EL[ei]) * 300, eye.y + sinf(EL[ei]) * 300, eye.z + sinf(az) * cosf(EL[ei]) * 300);
            sky_vert(p, mix(g_theme.horizon, g_theme.sky, MIX[ei]), 1);
        }
    }
    V3 s = vnorm(v3(g_theme.sun_x, g_theme.sun_y, g_theme.sun_z)), r = vnorm(vcross(s, v3(0,1,0))), u = vcross(r, s);
    V3 c = vadd(eye, vmul(s, 280));
    for (int k = 0; k < 2; k++) {
        float rad = k ? 11.0f : 22.0f, al = k ? 1.0f : 0.25f;
        V3 q[4] = { vadd(c, vadd(vmul(r, -rad), vmul(u, -rad))), vadd(c, vadd(vmul(r, rad), vmul(u, -rad))),
                    vadd(c, vadd(vmul(r, rad), vmul(u, rad))), vadd(c, vadd(vmul(r, -rad), vmul(u, rad))) };
        bquad(&sky_b, q[0], q[1], q[2], q[3], 0xFFF3C4, 1, al);
    }
    for (int i = 0; i < 70; i++) {
        float cx = floorf((hash3(i, 1, 0) - 0.5f) * 40) * 12 + eye.x * 0.9f, cz = floorf((hash3(i, 2, 0) - 0.5f) * 40) * 12 + eye.z * 0.9f;
        float wx = 12 * (1 + (int)(hash3(i, 3, 0) * 3)), wz = 12 * (1 + (int)(hash3(i, 4, 0) * 2));
        bquad(&sky_b, v3(cx, 110, cz), v3(cx + wx, 110, cz), v3(cx + wx, 110, cz + wz), v3(cx, 110, cz + wz), 0xFFFFFF, 1, g_theme.clouds);
    }
    glDisable(GL_DEPTH_TEST);
    draw_batch(&sky_b);
    glEnable(GL_DEPTH_TEST);
}
void render_fog(int wet) {
    uint32_t c = wet ? 0x1B5468 : g_theme.horizon;
    GLfloat col[4] = { ((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f, 1 };
    glFogi(GL_FOG_MODE, GL_LINEAR); glFogfv(GL_FOG_COLOR, col);
    glFogf(GL_FOG_START, wet ? 0.5f : g_theme.fog0); glFogf(GL_FOG_END, wet ? 26.0f : g_theme.fog1);
}
