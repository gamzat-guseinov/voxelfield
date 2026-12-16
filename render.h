/* отрисовка: батчи, воксели, запечённый свет, небо */
#ifndef RENDER_H
#define RENDER_H
#include <SDL2/SDL_opengl.h>
#include "gles_compat.h"
#include "common.h"
#include "map.h"

typedef struct { float x, y, z; uint8_t r, g, b, a; } Vertex;
typedef struct { Vertex *v; int n, cap; } Batch;
extern float g_dim;                 /* затемнение для объектов в тени */
extern float g_vox;                 /* размер кубика на моделях, 0 - сплошные грани */
extern int g_shadows;
extern float g_ui_px;               /* пикселей экрана в единице интерфейса */

void bquad(Batch *b, V3 p0, V3 p1, V3 p2, V3 p3, uint32_t col, float sh, float al);
void bbox(Batch *b, const M4 *m, V3 c, V3 h, uint32_t col, float al);
void q2(Batch *b, float x, float y, float w, float h, uint32_t col, float al);
void draw_batch(const Batch *b);
void render_world_build(void);      /* воксельный меш со светом и тенями; после world_build */
void render_sky(V3 eye);
void render_world(const M4 *pv, V3 eye, float maxd);   /* рисуются только куски в кадре и не дальше maxd */
void render_fog(int wet);
void render_water(int flat, float t);
#endif
