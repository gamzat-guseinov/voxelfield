/* Слой совместимости OpenGL 1.x -> OpenGL ES 2.0 (только Android).
   Реализует ровно те функции, что использует игра: матрицы, туман, плоскость отсечения,
   массивы вершин, glBegin/glEnd, списки отображения. Рисует одним шейдером. */
#ifdef __ANDROID__
#include <GLES2/gl2.h>
#include <SDL2/SDL.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* значения старых констант OpenGL */
#define V_FOG 0x0B60
#define V_CLIP0 0x3000
#define V_MULTISAMPLE 0x809D
#define V_PROJECTION 0x1701
#define V_MODELVIEW 0x1700
#define V_VERTEX_ARRAY 0x8074
#define V_COLOR_ARRAY 0x8076
#define V_QUADS 7
#define V_FOG_COLOR 0x0B66
#define V_FOG_START 0x0B63
#define V_FOG_END 0x0B64

static float m_proj[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}, m_mv[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
static int mode_proj;                     /* текущая матрица: 1 - проекция */
static int en_fog, en_clip, en_tex, arr_v, arr_c;
static float fog_col[4] = {0, 0, 0, 1}, fog_start = 0, fog_end = 1, clip_eye[4];
static float cur_col[4] = {1, 1, 1, 1};
static const void *vp_ptr, *cp_ptr; static int vp_stride, cp_stride;

/* ---------- шейдер ---------- */
static GLuint prog, u_mvp, u_mv, u_tex, u_usetex, u_fog, u_fogcol, u_fogrange, u_clip, u_useclip;
static const char *VS =
    "uniform mat4 uMVP; uniform mat4 uMV; uniform vec4 uClip; uniform vec2 uFogRange;\n"
    "attribute vec3 aPos; attribute vec4 aCol; attribute vec2 aUV;\n"
    "varying vec4 vCol; varying vec2 vUV; varying float vFog; varying float vClip;\n"
    "void main() { vec4 p = vec4(aPos, 1.0); gl_Position = uMVP * p; vCol = aCol; vUV = aUV;\n"
    "  vec4 e = uMV * p; vFog = (uFogRange.y - abs(e.z)) / max(uFogRange.y - uFogRange.x, 0.0001); vClip = dot(uClip, e); }\n";
static const char *FS =
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
    "uniform sampler2D uTex; uniform float uUseTex; uniform float uUseFog; uniform float uUseClip; uniform vec4 uFogCol;\n"
    "varying vec4 vCol; varying vec2 vUV; varying float vFog; varying float vClip;\n"
    "void main() { if (uUseClip > 0.5 && vClip < 0.0) discard;\n"
    "  vec4 c = vCol; if (uUseTex > 0.5) c *= texture2D(uTex, vUV);\n"
    "  if (uUseFog > 0.5) c.rgb = mix(uFogCol.rgb, c.rgb, clamp(vFog, 0.0, 1.0));\n"
    "  gl_FragColor = c; }\n";
static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, NULL); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512]; glGetShaderInfoLog(s, sizeof log, NULL, log); SDL_Log("gles_compat: shader: %s", log); }
    return s;
}
static void init_prog(void) {
    if (prog) return;
    prog = glCreateProgram();
    glAttachShader(prog, compile(GL_VERTEX_SHADER, VS)); glAttachShader(prog, compile(GL_FRAGMENT_SHADER, FS));
    glBindAttribLocation(prog, 0, "aPos"); glBindAttribLocation(prog, 1, "aCol"); glBindAttribLocation(prog, 2, "aUV");
    glLinkProgram(prog);
    GLint ok = 0; glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { char log[512]; glGetProgramInfoLog(prog, sizeof log, NULL, log); SDL_Log("gles_compat: link: %s", log); }
    u_mvp = glGetUniformLocation(prog, "uMVP"); u_mv = glGetUniformLocation(prog, "uMV"); u_tex = glGetUniformLocation(prog, "uTex");
    u_usetex = glGetUniformLocation(prog, "uUseTex"); u_fog = glGetUniformLocation(prog, "uUseFog"); u_fogcol = glGetUniformLocation(prog, "uFogCol");
    u_fogrange = glGetUniformLocation(prog, "uFogRange"); u_clip = glGetUniformLocation(prog, "uClip"); u_useclip = glGetUniformLocation(prog, "uUseClip");
}

/* ---------- матрицы (столбцами, как в OpenGL) ---------- */
static void mul4(float *r, const float *a, const float *b) {
    float t[16];
    for (int c = 0; c < 4; c++) for (int rr = 0; rr < 4; rr++) {
        float s = 0; for (int k = 0; k < 4; k++) s += a[k * 4 + rr] * b[c * 4 + k];
        t[c * 4 + rr] = s;
    }
    memcpy(r, t, sizeof t);
}
static int inv4(const float *m, float *o) {
    float inv[16], det;
    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (fabsf(det) < 1e-12f) return 0;
    det = 1.0f / det;
    for (int i = 0; i < 16; i++) o[i] = inv[i] * det;
    return 1;
}
void vf_glMatrixMode(GLenum m) { mode_proj = m == V_PROJECTION; }
void vf_glLoadIdentity(void) { static const float I[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}; memcpy(mode_proj ? m_proj : m_mv, I, sizeof I); }
void vf_glLoadMatrixf(const GLfloat *m) { memcpy(mode_proj ? m_proj : m_mv, m, 16 * sizeof(float)); }

/* ---------- состояние ---------- */
void vf_glEnable(GLenum c) {
    if (c == V_FOG) en_fog = 1; else if (c == V_CLIP0) en_clip = 1; else if (c == GL_TEXTURE_2D) en_tex = 1;
    else if (c == V_MULTISAMPLE) { } else glEnable(c);
}
void vf_glDisable(GLenum c) {
    if (c == V_FOG) en_fog = 0; else if (c == V_CLIP0) en_clip = 0; else if (c == GL_TEXTURE_2D) en_tex = 0;
    else if (c == V_MULTISAMPLE) { } else glDisable(c);
}
void vf_glFogi(GLenum p, GLint v) { (void)p; (void)v; }                 /* всегда линейный */
void vf_glFogf(GLenum p, GLfloat v) { if (p == V_FOG_START) fog_start = v; else if (p == V_FOG_END) fog_end = v; }
void vf_glFogfv(GLenum p, const GLfloat *v) { if (p == V_FOG_COLOR) memcpy(fog_col, v, sizeof fog_col); }
void vf_glClipPlane(GLenum p, const double *e) {                         /* уравнение переводим в систему камеры, как делал OpenGL */
    (void)p; float inv[16]; float q[4] = {(float)e[0], (float)e[1], (float)e[2], (float)e[3]};
    if (!inv4(m_mv, inv)) return;
    for (int c = 0; c < 4; c++) clip_eye[c] = q[0] * inv[c * 4 + 0] + q[1] * inv[c * 4 + 1] + q[2] * inv[c * 4 + 2] + q[3] * inv[c * 4 + 3];
}
void vf_glEnableClientState(GLenum a) { if (a == V_VERTEX_ARRAY) arr_v = 1; else if (a == V_COLOR_ARRAY) arr_c = 1; }
void vf_glDisableClientState(GLenum a) { if (a == V_VERTEX_ARRAY) arr_v = 0; else if (a == V_COLOR_ARRAY) arr_c = 0; }
void vf_glVertexPointer(GLint size, GLenum type, GLsizei stride, const void *p) { (void)size; (void)type; vp_ptr = p; vp_stride = stride; }
void vf_glColorPointer(GLint size, GLenum type, GLsizei stride, const void *p) { (void)size; (void)type; cp_ptr = p; cp_stride = stride; }
void vf_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { cur_col[0] = r; cur_col[1] = g; cur_col[2] = b; cur_col[3] = a; }

/* ---------- рисование ---------- */
typedef struct { float x, y, z, u, v; unsigned char c[4]; } Vtx;      /* 24 байта */
static void bind_state(void) {
    init_prog(); glUseProgram(prog);
    float mvp[16]; mul4(mvp, m_proj, m_mv);
    glUniformMatrix4fv(u_mvp, 1, GL_FALSE, mvp); glUniformMatrix4fv(u_mv, 1, GL_FALSE, m_mv);
    glUniform1i(u_tex, 0); glUniform1f(u_usetex, en_tex ? 1.0f : 0.0f);
    glUniform1f(u_fog, en_fog ? 1.0f : 0.0f); glUniform4fv(u_fogcol, 1, fog_col); glUniform2f(u_fogrange, fog_start, fog_end);
    glUniform1f(u_useclip, en_clip ? 1.0f : 0.0f); glUniform4fv(u_clip, 1, clip_eye);
}
static void draw_vtx(GLenum mode, const Vtx *v, int n) {
    bind_state(); glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), &v[0].x);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), v[0].c);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), &v[0].u);
    glDrawArrays(mode, 0, n);
}
static void fill(Vtx *o, int i, int first) {
    const float *p = (const float *)((const char *)vp_ptr + (size_t)(first + i) * (vp_stride ? vp_stride : 12));
    o->x = p[0]; o->y = p[1]; o->z = p[2]; o->u = o->v = 0;
    if (arr_c && cp_ptr) memcpy(o->c, (const char *)cp_ptr + (size_t)(first + i) * (cp_stride ? cp_stride : 4), 4);
    else for (int k = 0; k < 4; k++) o->c[k] = (unsigned char)(fminf(fmaxf(cur_col[k], 0), 1) * 255.0f + 0.5f);
}

/* списки отображения: храним вершины в буфере GPU */
typedef struct { GLuint vbo; int n; } List;
static List *lists; static int nlists, cap_lists;
static int rec_list;                      /* номер записываемого списка (0 - нет) */
static Vtx *rec_buf; static int rec_n, rec_cap;
GLuint vf_glGenLists(GLsizei r) {
    if (nlists + r > cap_lists) { cap_lists = (nlists + r) * 2 + 64; lists = (List *)realloc(lists, cap_lists * sizeof(List)); }
    GLuint first = (GLuint)nlists + 1; memset(&lists[nlists], 0, r * sizeof(List)); nlists += r; return first;
}
void vf_glNewList(GLuint l, GLenum m) { (void)m; rec_list = (int)l; rec_n = 0; }
void vf_glEndList(void) {
    if (rec_list <= 0 || rec_list > nlists) { rec_list = 0; return; }
    List *L = &lists[rec_list - 1];
    if (!L->vbo) glGenBuffers(1, &L->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, L->vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)rec_n * sizeof(Vtx), rec_buf, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0); L->n = rec_n; rec_list = 0;
}
void vf_glDeleteLists(GLuint l, GLsizei r) {
    for (GLsizei i = 0; i < r; i++) { int k = (int)l - 1 + i; if (k >= 0 && k < nlists && lists[k].vbo) { glDeleteBuffers(1, &lists[k].vbo); lists[k].vbo = 0; lists[k].n = 0; } }
}
void vf_glCallList(GLuint l) {
    if (l < 1 || (int)l > nlists || !lists[l - 1].n) return;
    const List *L = &lists[l - 1];
    bind_state(); glBindBuffer(GL_ARRAY_BUFFER, L->vbo);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (const void *)0);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), (const void *)(5 * sizeof(float)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (const void *)(3 * sizeof(float)));
    glDrawArrays(GL_TRIANGLES, 0, L->n);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
void vf_glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    if (!arr_v || !vp_ptr || count <= 0) return;
    if (mode != GL_TRIANGLES) return;                      /* игра рисует массивами только треугольники */
    if (rec_list) {
        if (rec_n + count > rec_cap) { rec_cap = (rec_n + count) * 2; rec_buf = (Vtx *)realloc(rec_buf, rec_cap * sizeof(Vtx)); }
        for (int i = 0; i < count; i++) fill(&rec_buf[rec_n + i], i, first);
        rec_n += count; return;
    }
    static Vtx *tmp; static int tcap;
    if (count > tcap) { tcap = count * 2; tmp = (Vtx *)realloc(tmp, tcap * sizeof(Vtx)); }
    for (int i = 0; i < count; i++) fill(&tmp[i], i, first);
    draw_vtx(GL_TRIANGLES, tmp, count);
}

/* glBegin/glEnd: только четырёхугольники (полноэкранный квад) */
static Vtx im[64]; static int im_n, im_mode; static float im_u, im_v;
void vf_glBegin(GLenum m) { im_mode = (int)m; im_n = 0; }
void vf_glTexCoord2f(GLfloat u, GLfloat v) { im_u = u; im_v = v; }
void vf_glVertex2f(GLfloat x, GLfloat y) {
    if (im_n >= 64) return;
    Vtx *o = &im[im_n++]; o->x = x; o->y = y; o->z = 0; o->u = im_u; o->v = im_v;
    for (int k = 0; k < 4; k++) o->c[k] = (unsigned char)(fminf(fmaxf(cur_col[k], 0), 1) * 255.0f + 0.5f);
}
void vf_glEnd(void) {
    if (im_mode != V_QUADS) { im_n = 0; return; }
    Vtx tri[96]; int t = 0;
    for (int q = 0; q + 3 < im_n && t + 6 <= 96; q += 4) {
        tri[t++] = im[q]; tri[t++] = im[q + 1]; tri[t++] = im[q + 2];
        tri[t++] = im[q]; tri[t++] = im[q + 2]; tri[t++] = im[q + 3];
    }
    if (t) draw_vtx(GL_TRIANGLES, tri, t);
    im_n = 0;
}
#endif
