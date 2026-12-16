/* пикселизация 3D и шейдеры; без OpenGL 2.0 остаётся только пикселизация */
#ifndef POST_H
#define POST_H
#include "common.h"

#define MAX_LIGHTS 8
typedef struct { V3 p; float radius; float r, g, b; } Light;
typedef struct {
    int shaders, bloom, rays, lens, grain, blur, retro;
    float time, sun_u, sun_v, sun_vis, blur_x, blur_y, hurt, low_hp, flash, aspect, wet;
} PostFx;

void post_init(void);                                   /* после создания GL-контекста */
void post_begin(int w, int h, int pixel, int shaders);  /* дальше 3D рисуется в маленьком окне */
void post_world_shader(int water, float time, const Light *l, int n);
void post_world_end(void);
void post_reflect_store(void);                          /* то, что нарисовано сейчас, - картинка для отражения */
int post_water_shader(float time, V3 eye, V3 sun, float sun_power, uint32_t sky, int reflect);  /* 0 - шейдеров нет */
void post_end(const PostFx *fx);                        /* растянуть на весь экран с эффектами */
#endif
