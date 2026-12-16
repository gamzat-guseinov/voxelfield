/* геометрия мира: столкновения, лучи, навигация */
#ifndef WORLD_H
#define WORLD_H
#include "common.h"
#include "map.h"

#define VPM 4              /* кубов на метр */
#define VN 1024            /* кубов по ширине: 256 м */
#define VH 96              /* кубов по высоте: 24 м */
extern uint32_t pal_col[256];
extern unsigned char pal_mat[256];
extern unsigned char pal_dur[256];          /* прочность кубика (DUR_*) - задел под разрушаемость */
int world_vox(int x, int y, int z);           /* y = -1 - земля; 0 - воздух */
float world_surface(float x, float z, float maxh);
int world_top(void);                          /* верхний занятый слой */
void world_set_vox(int x, int y, int z, uint32_t color, int mat, int dur);
void world_clear_vox(int x, int y, int z);    /* убрать кубик (окна, позже - разрушения) */

#define NAVN 256           /* сетка навигации 1 м, от -128 до 128 */
#define NL 5               /* этажей в одной клетке */
typedef struct { short x, z; signed char l; } Cell;
extern float nsurf[NAVN * NAVN][NL];
extern unsigned char nsn[NAVN * NAVN];
extern unsigned char nreach[NAVN * NAVN * NL];
extern int nav_reach_n;

void world_build(void);                       /* сетка блоков + навигация; после load_map */
int collides(float x, float y, float z, float h);
float ray_world(V3 o, V3 d, float maxt);
int pcol(V3 p);
int walk_sim(float x0, float z0, float h0, float x1, float z1, float half, float *hend);
float cell_w(int c);
int cell_c(float v);
int nav_node(float x, float z, float y);
int path_find(float sx, float sz, float sy, float gx, float gz, float gy, Cell *out, int maxn);
int rand_high(float *x, float *z, float *y);
int rand_free(float *x, float *z, float *y, int side);
#endif
