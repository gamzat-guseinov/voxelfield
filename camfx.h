/* "нагрудная камера": качка, инерция, отдача, тряска камеры и оружия (только картинка) */
#ifndef CAMFX_H
#define CAMFX_H

typedef struct { float dt, yaw, pitch, walk, speed, strafe, vy, sprint, zoom, wall_dist, strength; int ground, alive; } CamIn;
typedef struct {
    float yaw, pitch, roll;        /* добавка к взгляду */
    float dx, dy;                  /* смещение камеры вбок и вверх */
    float fov;                     /* добавка к углу обзора, градусы */
    float gx, gy, gz;              /* смещение оружия */
    float lag_yaw, lag_pitch;      /* оружие плавно догоняет взгляд */
    float grx, gry, grz;           /* поворот оружия */
    float blur_x, blur_y;          /* смаз при резком повороте, в долях экрана */
    float wall;                    /* 0..1: оружие упирается в стену */
} CamOut;

void camfx_reset(void);
void camfx_fire(float kick);
void camfx_land(float fall_speed);
void camfx_hurt(float side);
void camfx_shake(float amount);
CamOut camfx_update(const CamIn *in);
#endif
