/* общие константы и математика */
#ifndef COMMON_H
#define COMMON_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
#define NW 18              /* число видов оружия */
enum { WP_DUAL = 10, WP_SILENT, WP_DEAGLE, WP_PDW, WP_MG, WP_NAIL, WP_RPG, WP_XBOW };
#define RAD 0.3f           /* полуширина персонажа */
#define STANDH 1.8f
#define CROUCHH 1.2f
#define STEPUP 0.55f       /* высота ступеньки, на которую заходят без прыжка */

typedef struct { float x, y, z; } V3;
static inline V3 v3(float x, float y, float z) { V3 r = {x, y, z}; return r; }
static inline V3 vadd(V3 a, V3 b) { return v3(a.x+b.x, a.y+b.y, a.z+b.z); }
static inline V3 vsub(V3 a, V3 b) { return v3(a.x-b.x, a.y-b.y, a.z-b.z); }
static inline V3 vmul(V3 a, float s) { return v3(a.x*s, a.y*s, a.z*s); }
static inline float vdot(V3 a, V3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline V3 vcross(V3 a, V3 b) { return v3(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x); }
static inline float vlen(V3 a) { return sqrtf(vdot(a, a)); }
static inline V3 vnorm(V3 a) { float l = vlen(a); return l < 1e-6f ? v3(0,0,-1) : vmul(a, 1.0f / l); }
static inline float frand(void) { return rand() / (float)RAND_MAX; }
static inline float frange(float a, float b) { return a + (b - a) * frand(); }
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float wrapang(float a) { while (a > PI) a -= 2*PI; while (a < -PI) a += 2*PI; return a; }

typedef struct { float m[16]; } M4;
static inline M4 m_id(void) { M4 r; memset(&r, 0, sizeof r); r.m[0]=r.m[5]=r.m[10]=r.m[15]=1; return r; }
static inline M4 m_mul(M4 a, M4 b) {
    M4 r;
    for (int c = 0; c < 4; c++) for (int rw = 0; rw < 4; rw++) {
        float s = 0; for (int k = 0; k < 4; k++) s += a.m[k*4+rw] * b.m[c*4+k];
        r.m[c*4+rw] = s;
    }
    return r;
}
static inline M4 m_trans(float x, float y, float z) { M4 r = m_id(); r.m[12]=x; r.m[13]=y; r.m[14]=z; return r; }
static inline M4 m_scale(float s) { M4 r = m_id(); r.m[0]=r.m[5]=r.m[10]=s; return r; }
static inline M4 m_rotx(float a) { M4 r = m_id(); float c=cosf(a), s=sinf(a); r.m[5]=c; r.m[9]=-s; r.m[6]=s; r.m[10]=c; return r; }
static inline M4 m_roty(float a) { M4 r = m_id(); float c=cosf(a), s=sinf(a); r.m[0]=c; r.m[8]=s; r.m[2]=-s; r.m[10]=c; return r; }
static inline M4 m_rotz(float a) { M4 r = m_id(); float c=cosf(a), s=sinf(a); r.m[0]=c; r.m[4]=-s; r.m[1]=s; r.m[5]=c; return r; }
static inline V3 m_pt(const M4 *m, V3 p) {
    return v3(m->m[0]*p.x + m->m[4]*p.y + m->m[8]*p.z  + m->m[12],
              m->m[1]*p.x + m->m[5]*p.y + m->m[9]*p.z  + m->m[13],
              m->m[2]*p.x + m->m[6]*p.y + m->m[10]*p.z + m->m[14]);
}
static inline M4 mat_persp(float fovy, float aspect, float n, float f) {
    M4 r; memset(&r, 0, sizeof r);
    float t = 1.0f / tanf(fovy * 0.5f);
    r.m[0] = t / aspect; r.m[5] = t;
    r.m[10] = (f + n) / (n - f); r.m[11] = -1; r.m[14] = 2*f*n / (n - f);
    return r;
}
static inline M4 mat_ortho(float w, float h) {
    M4 r = m_id(); r.m[0] = 2.0f / w; r.m[5] = -2.0f / h; r.m[10] = -1; r.m[12] = -1; r.m[13] = 1; return r;
}
static inline M4 mat_look(V3 e, V3 fw, float roll) {
    V3 s = vnorm(vcross(fw, v3(0,1,0)));
    V3 u = vcross(s, fw);
    float c = cosf(roll), sn = sinf(roll);
    V3 s2 = vadd(vmul(s, c), vmul(u, sn));
    V3 u2 = vadd(vmul(s, -sn), vmul(u, c));
    M4 m = m_id();
    m.m[0]=s2.x; m.m[4]=s2.y; m.m[8]=s2.z;   m.m[12]=-vdot(s2, e);
    m.m[1]=u2.x; m.m[5]=u2.y; m.m[9]=u2.z;   m.m[13]=-vdot(u2, e);
    m.m[2]=-fw.x; m.m[6]=-fw.y; m.m[10]=-fw.z; m.m[14]=vdot(fw, e);
    return m;
}
#endif
