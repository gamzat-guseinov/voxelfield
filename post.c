#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#include "gles_compat.h"
#include <stdio.h>
#include "post.h"

typedef GLuint (APIENTRY *FnCreateShader)(GLenum);
typedef void   (APIENTRY *FnShaderSource)(GLuint, GLsizei, const char *const *, const GLint *);
typedef void   (APIENTRY *FnOne)(GLuint);
typedef void   (APIENTRY *FnGetiv)(GLuint, GLenum, GLint *);
typedef void   (APIENTRY *FnLog)(GLuint, GLsizei, GLsizei *, char *);
typedef GLuint (APIENTRY *FnCreateProgram)(void);
typedef void   (APIENTRY *FnAttach)(GLuint, GLuint);
typedef GLint  (APIENTRY *FnUniformLoc)(GLuint, const char *);
typedef void   (APIENTRY *FnU1i)(GLint, GLint);
typedef void   (APIENTRY *FnU1f)(GLint, float);
typedef void   (APIENTRY *FnU2f)(GLint, float, float);
typedef void   (APIENTRY *FnUfv)(GLint, GLsizei, const float *);

static FnCreateShader pCreateShader; static FnShaderSource pShaderSource; static FnOne pCompileShader, pLinkProgram, pUseProgram;
static FnGetiv pGetShaderiv, pGetProgramiv; static FnLog pGetShaderInfoLog; static FnCreateProgram pCreateProgram;
static FnAttach pAttachShader; static FnUniformLoc pGetUniformLocation; static FnU1i pUniform1i; static FnU1f pUniform1f;
static FnU2f pUniform2f; static FnUfv pUniform3fv, pUniform4fv;

static GLuint world_prog, post_prog, water_prog, ray_prog, tex, rtex, raytex;
static FnOne pActiveTexture;
static int ray_w, ray_h;
static int rw, rh;
static int tw, th, win_w, win_h, low_w, low_h, pix = 1, active, use_post;

/* свет от выстрелов и взрывов считается по кубикам, вода переливается, туман попиксельный */
static const char *WORLD_VS =
"#version 110\n"
"varying vec3 vP;\n"
"void main() {\n"
"  vP = gl_Vertex.xyz;\n"
"  gl_FrontColor = gl_Color;\n"
"  gl_FogFragCoord = -(gl_ModelViewMatrix * gl_Vertex).z;\n"
"  gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;\n"
"}\n";
static const char *WORLD_FS =
"#version 110\n"
"varying vec3 vP;\n"
"uniform vec4 uL[8];\n"
"uniform vec3 uC[8];\n"
"uniform float uTime;\n"
"uniform float uWater;\n"
"void main() {\n"
"  vec3 c = gl_Color.rgb;\n"
"  vec3 p = (floor(vP * 8.0 + 0.01) + 0.5) / 8.0;\n"
"  vec3 add = vec3(0.0);\n"
"  for (int i = 0; i < 8; i++) {\n"
"    float r = uL[i].w;\n"
"    if (r > 0.0) { float a = max(0.0, 1.0 - length(uL[i].xyz - p) / r); add += uC[i] * a * a; }\n"
"  }\n"
"  c = c * (1.0 + add * 1.6) + add * 0.16;\n"
"  float alpha = gl_Color.a;\n"
"  if (uWater > 0.5) {\n"
"    if (alpha < 0.999) {\n"
"      float s = sin(p.x * 2.1 + uTime * 1.7) + sin(p.z * 2.7 - uTime * 1.3) + sin((p.x + p.z) * 1.3 + uTime);\n"
"      c *= 0.94 + 0.07 * s;\n"
"      c += vec3(0.22) * step(2.1, s);\n"
"    }\n"
"    alpha = 1.0;\n"
"  }\n"
"  float f = clamp((gl_Fog.end - gl_FogFragCoord) * gl_Fog.scale, 0.0, 1.0);\n"
"  gl_FragColor = vec4(mix(gl_Fog.color.rgb, c, f), alpha);\n"
"}\n";

/* вода: рябь по кубикам, отражение мира, блик солнца, френель */
static const char *WATER_VS =
"#version 110\n"
"varying vec3 vP;\n"
"void main() {\n"
"  vP = gl_Vertex.xyz;\n"
"  gl_FogFragCoord = -(gl_ModelViewMatrix * gl_Vertex).z;\n"
"  gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;\n"
"}\n";
static const char *WATER_FS =
"#version 110\n"
"varying vec3 vP;\n"
"uniform sampler2D uR;\n"
"uniform vec2 uRes;\n"
"uniform vec3 uEye, uSun, uSky;\n"
"uniform float uTime, uRefl, uSunPow;\n"
"void main() {\n"
"  vec2 p = (floor(vP.xz * 6.0) + 0.5) / 6.0;\n"
"  float t = uTime;\n"
"  float nx = cos(p.x * 1.7 + t * 1.6) * 0.6 + cos((p.x + p.y) * 3.1 + t * 2.3) * 0.4;\n"
"  float nz = cos(p.y * 2.3 - t * 1.2) * 0.6 + cos((p.x - p.y) * 2.7 - t * 1.9) * 0.4;\n"
"  vec3 n = normalize(vec3(nx * 0.11, 1.0, nz * 0.11));\n"
"  vec3 v = normalize(uEye - vP);\n"
"  float fres = 0.14 + 0.86 * pow(1.0 - abs(dot(v, n)), 3.0);\n"
"  vec2 uv = gl_FragCoord.xy / uRes + n.xz * vec2(0.16, 0.22);\n"
"  vec3 refl = uRefl > 0.5 ? texture2D(uR, clamp(uv, 0.002, 0.998)).rgb : uSky;\n"
"  vec3 col = mix(vec3(0.03, 0.22, 0.29), refl * vec3(0.85, 0.95, 1.0), fres);\n"
"  float spec = pow(max(dot(reflect(-v, n), uSun), 0.0), 80.0) * uSunPow;\n"
"  col += vec3(1.0, 0.92, 0.7) * spec;\n"
"  float alpha = mix(0.58, 0.94, fres);\n"
"  if (uEye.y < vP.y) { col = vec3(0.3, 0.62, 0.72) * (0.85 + 0.3 * n.x * 4.0); alpha = 0.45; }\n"
"  float f = clamp((gl_Fog.end - gl_FogFragCoord) * gl_Fog.scale, 0.0, 1.0);\n"
"  gl_FragColor = vec4(mix(gl_Fog.color.rgb, col, f), alpha);\n"
"}\n";

static const char *POST_VS =
"#version 110\n"
"void main() { gl_TexCoord[0] = gl_MultiTexCoord0; gl_Position = gl_Vertex; }\n";
static const char *POST_FS =
"#version 110\n"
"uniform sampler2D uT, uRayT;\n"
"uniform vec2 uRes, uBlur;\n"
"uniform float uTime, uBloom, uRays, uLens, uGrain, uRetro, uHurt, uLow, uFlash, uAspect, uWet;\n"
"float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
"float b2(vec2 p) { return mod(2.0 * p.x + 3.0 * p.y, 4.0); }\n"
"void main() {\n"
"  vec2 v = gl_TexCoord[0].xy;\n"
"  vec2 d = v - 0.5;\n"
"  vec2 a = vec2(d.x * uAspect, d.y);\n"
"  float k = 0.11 * uLens;\n"
"  vec2 uv = 0.5 + d * (1.0 + k * dot(a, a)) / (1.0 + k * (uAspect * uAspect * 0.25 + 0.25));\n"
"  uv += vec2(sin(uv.y * 28.0 + uTime * 2.3), cos(uv.x * 23.0 + uTime * 1.9)) * 0.005 * uWet;\n"
"  d = uv - 0.5;\n"
"  vec2 ca = d * dot(d, d) * 0.020 * uLens;\n"
"  vec3 col = vec3(texture2D(uT, uv + ca).r, texture2D(uT, uv).g, texture2D(uT, uv - ca).b);\n"
"  if (dot(uBlur, uBlur) > 0.000004) {\n"
"    for (int i = 0; i < 4; i++) col += texture2D(uT, uv + uBlur * (float(i) / 3.0 - 0.5)).rgb;\n"
"    col /= 5.0;\n"
"  }\n"
"  if (uBloom > 0.5) {\n"
"    vec3 sum = vec3(0.0);\n"
"    for (int i = 0; i < 12; i++) {\n"
"      float an = float(i) * 0.5236;\n"
"      float r = mod(float(i), 2.0) < 0.5 ? 2.0 : 4.5;\n"
"      vec3 s = texture2D(uT, uv + vec2(cos(an), sin(an)) * r / uRes).rgb;\n"
"      sum += max(s - 0.76, 0.0);\n"
"    }\n"
"    col += sum * 0.24;\n"
"  }\n"
"  if (uRays > 0.001) {\n"
"    col += vec3(1.0, 0.82, 0.52) * texture2D(uRayT, (floor(uv * uRes) + 0.5) / uRes).r * uRays * 1.2;\n"
"  }\n"
"  float l = luma(col);\n"
"  col = clamp(mix(vec3(l), col, 1.14), 0.0, 1.0);\n"
"  col = mix(col, col * col * (3.0 - 2.0 * col), 0.35);\n"
"  col = mix(col, vec3(luma(col)), uLow * 0.75);\n"
"  col = mix(col, vec3(0.55, 0.0, 0.0), clamp(uHurt * dot(d, d) * 2.2, 0.0, 0.85));\n"
"  col *= 1.0 + uFlash * 0.14;\n"
"  col = mix(col, col * vec3(0.5, 0.8, 1.0) + vec3(0.0, 0.03, 0.07), uWet);\n"
"  col *= 1.0 - dot(d, d) * (0.28 + 0.5 * uLens);\n"
"  vec2 cell = floor(v * uRes);\n"
"  if (uGrain > 0.5) {\n"
"    float n = fract(sin(dot(cell + fract(uTime) * 71.0, vec2(12.9898, 78.233))) * 43758.5453);\n"
"    col += (n - 0.5) * 0.085;\n"
"  }\n"
"  if (uRetro > 0.5) {\n"
"    vec2 q = mod(cell, 4.0);\n"
"    float b = 4.0 * b2(mod(q, 2.0)) + b2(floor(q / 2.0));\n"
"    col = floor(col * 9.0 + (b + 0.5) / 16.0) / 9.0;\n"
"  }\n"
"  gl_FragColor = vec4(col, 1.0);\n"
"}\n";

/* лучи солнца считаются в уменьшенном буфере (дёшево), а накладываются по пикселям картинки */
static const char *RAY_FS =
"#version 110\n"
"uniform sampler2D uT;\n"
"uniform vec2 uSun;\n"
"uniform float uAspect;\n"
"void main() {\n"
"  vec2 uv = gl_TexCoord[0].xy;\n"
"  vec2 stp = (uSun - uv) / 20.0;\n"
"  vec2 p = uv + stp * fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));\n"
"  float acc = 0.0;\n"
"  for (int i = 0; i < 20; i++) {\n"
"    p += stp;\n"
"    float d = length((p - uSun) * vec2(uAspect, 1.0));\n"
"    if (d < 0.32) acc += smoothstep(0.68, 0.97, dot(texture2D(uT, p).rgb, vec3(0.299, 0.587, 0.114))) * (1.0 - smoothstep(0.0, 0.32, d));\n"
"  }\n"
"  gl_FragColor = vec4(vec3(acc / 20.0), 1.0);\n"
"}\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = pCreateShader(type); GLint ok = 0;
    pShaderSource(s, 1, &src, NULL); pCompileShader(s); pGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[1024] = ""; pGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "shader: %s\n", log); return 0; }
    return s;
}
static GLuint program(const char *vs, const char *fs) {
    GLuint a = compile(GL_VERTEX_SHADER, vs), b = compile(GL_FRAGMENT_SHADER, fs);
    if (!a || !b) return 0;
    GLuint p = pCreateProgram(); GLint ok = 0;
    pAttachShader(p, a); pAttachShader(p, b); pLinkProgram(p); pGetProgramiv(p, GL_LINK_STATUS, &ok);
    return ok ? p : 0;
}
#define LOAD(var, type, name) do { var = (type)SDL_GL_GetProcAddress(name); if (!var) ok = 0; } while (0)
void post_init(void) {
    int ok = 1;
#ifdef __ANDROID__
    ok = 0;                 /* шейдеры постобработки написаны для настольного GLSL; на Android картинка рисуется без них */
#endif
    LOAD(pCreateShader, FnCreateShader, "glCreateShader");     LOAD(pShaderSource, FnShaderSource, "glShaderSource");
    LOAD(pCompileShader, FnOne, "glCompileShader");            LOAD(pGetShaderiv, FnGetiv, "glGetShaderiv");
    LOAD(pGetShaderInfoLog, FnLog, "glGetShaderInfoLog");      LOAD(pCreateProgram, FnCreateProgram, "glCreateProgram");
    LOAD(pAttachShader, FnAttach, "glAttachShader");           LOAD(pLinkProgram, FnOne, "glLinkProgram");
    LOAD(pGetProgramiv, FnGetiv, "glGetProgramiv");            LOAD(pUseProgram, FnOne, "glUseProgram");
    LOAD(pGetUniformLocation, FnUniformLoc, "glGetUniformLocation");
    LOAD(pUniform1i, FnU1i, "glUniform1i");                    LOAD(pUniform1f, FnU1f, "glUniform1f");
    LOAD(pUniform2f, FnU2f, "glUniform2f");                    LOAD(pUniform3fv, FnUfv, "glUniform3fv");
    LOAD(pUniform4fv, FnUfv, "glUniform4fv");            LOAD(pActiveTexture, FnOne, "glActiveTexture");
#undef LOAD
    glGenTextures(1, &tex);
    if (!ok) { fprintf(stderr, "shaders disabled: no OpenGL 2.0\n"); return; }
    world_prog = program(WORLD_VS, WORLD_FS);
    post_prog = program(POST_VS, POST_FS);
    ray_prog = program(POST_VS, RAY_FS);
    glGenTextures(1, &raytex);
    water_prog = program(WATER_VS, WATER_FS);
    glGenTextures(1, &rtex);
}
void post_begin(int w, int h, int pixel, int shaders) {
    win_w = w; win_h = h; pix = pixel < 1 ? 1 : pixel;
    low_w = (w + pix - 1) / pix; low_h = (h + pix - 1) / pix;
    use_post = shaders && post_prog;
    active = use_post || pix > 1;
    if (!active) { low_w = w; low_h = h; }
    glViewport(0, 0, low_w, low_h);
}
static void u1(GLuint p, const char *n, float v) { pUniform1f(pGetUniformLocation(p, n), v); }
void post_world_shader(int water, float time, const Light *l, int n) {
    if (!world_prog) return;
    float pos[MAX_LIGHTS * 4] = {0}, col[MAX_LIGHTS * 3] = {0};
    for (int i = 0; i < n && i < MAX_LIGHTS; i++) {
        pos[i*4] = l[i].p.x; pos[i*4+1] = l[i].p.y; pos[i*4+2] = l[i].p.z; pos[i*4+3] = l[i].radius;
        col[i*3] = l[i].r; col[i*3+1] = l[i].g; col[i*3+2] = l[i].b;
    }
    pUseProgram(world_prog);
    pUniform4fv(pGetUniformLocation(world_prog, "uL"), MAX_LIGHTS, pos);
    pUniform3fv(pGetUniformLocation(world_prog, "uC"), MAX_LIGHTS, col);
    u1(world_prog, "uTime", time);
    u1(world_prog, "uWater", water ? 1.0f : 0.0f);
}
void post_world_end(void) { if (world_prog) pUseProgram(0); }

static void nearest_tex(int w, int h) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
void post_reflect_store(void) {
    glBindTexture(GL_TEXTURE_2D, rtex);
    if (rw != low_w || rh != low_h) { rw = low_w; rh = low_h; nearest_tex(rw, rh); }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, low_w, low_h);
}
int post_water_shader(float time, V3 eye, V3 sun, float sun_power, uint32_t sky, int reflect) {
    if (!water_prog) return 0;
    glBindTexture(GL_TEXTURE_2D, rtex);
    pUseProgram(water_prog);
    pUniform1i(pGetUniformLocation(water_prog, "uR"), 0);
    pUniform2f(pGetUniformLocation(water_prog, "uRes"), (float)low_w, (float)low_h);
    float e[3] = {eye.x, eye.y, eye.z}, s[3] = {sun.x, sun.y, sun.z};
    float k[3] = {((sky >> 16) & 255) / 255.0f, ((sky >> 8) & 255) / 255.0f, (sky & 255) / 255.0f};
    pUniform3fv(pGetUniformLocation(water_prog, "uEye"), 1, e);
    pUniform3fv(pGetUniformLocation(water_prog, "uSun"), 1, s);
    pUniform3fv(pGetUniformLocation(water_prog, "uSky"), 1, k);
    u1(water_prog, "uTime", time); u1(water_prog, "uRefl", reflect ? 1.0f : 0.0f); u1(water_prog, "uSunPow", sun_power);
    return 1;
}

static void full_quad(void) {
    glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(-1, -1);
    glTexCoord2f(1, 0); glVertex2f(1, -1);
    glTexCoord2f(1, 1); glVertex2f(1, 1);
    glTexCoord2f(0, 1); glVertex2f(-1, 1);
    glEnd();
    glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_COLOR_ARRAY);
}
void post_end(const PostFx *fx) {
    if (!active) return;
    glBindTexture(GL_TEXTURE_2D, tex);
    if (tw != low_w || th != low_h) {              /* без сглаживания: только ближайший пиксель */
        tw = low_w; th = low_h; nearest_tex(tw, th);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, low_w, low_h);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);  glLoadIdentity();
    float rays = use_post && fx->rays && ray_prog ? fx->sun_vis : 0;
    if (rays > 0.001f) {
        int w = low_w / 4 < 240 ? (low_w < 240 ? low_w : 240) : low_w / 4, h = low_h * w / low_w;
        if (h < 1) h = 1;
        glViewport(0, 0, w, h);
        pUseProgram(ray_prog);
        pUniform1i(pGetUniformLocation(ray_prog, "uT"), 0);
        pUniform2f(pGetUniformLocation(ray_prog, "uSun"), fx->sun_u, fx->sun_v);
        u1(ray_prog, "uAspect", fx->aspect);
        full_quad();
        pActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, raytex);
        if (w != ray_w || h != ray_h) {
            ray_w = w; ray_h = h; nearest_tex(w, h);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        pActiveTexture(GL_TEXTURE0);
    }
    glViewport(0, 0, low_w * pix, low_h * pix);
    if (use_post) {
        pUseProgram(post_prog);
        pUniform1i(pGetUniformLocation(post_prog, "uT"), 0);
        pUniform2f(pGetUniformLocation(post_prog, "uRes"), (float)low_w, (float)low_h);
        pUniform1i(pGetUniformLocation(post_prog, "uRayT"), 1);
        pUniform2f(pGetUniformLocation(post_prog, "uBlur"), fx->blur ? fx->blur_x : 0, fx->blur ? fx->blur_y : 0);
        u1(post_prog, "uTime", fx->time);       u1(post_prog, "uBloom", (float)fx->bloom);
        u1(post_prog, "uRays", rays);
        u1(post_prog, "uLens", (float)fx->lens); u1(post_prog, "uGrain", (float)fx->grain);
        u1(post_prog, "uRetro", (float)fx->retro);
        u1(post_prog, "uHurt", fx->hurt);       u1(post_prog, "uLow", fx->low_hp);
        u1(post_prog, "uFlash", fx->flash);     u1(post_prog, "uAspect", fx->aspect);
        u1(post_prog, "uWet", fx->wet);
    } else glEnable(GL_TEXTURE_2D);
    glColor4f(1, 1, 1, 1);
    full_quad();
    if (use_post) pUseProgram(0); else glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST); glEnable(GL_BLEND);
    glViewport(0, 0, win_w, win_h);
}
