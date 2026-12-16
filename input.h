/* намерения игрока за один шаг симуляции. Симуляция не знает, откуда они: клавиатура и мышь сейчас,
 * сенсорный экран (Android) или пакет по сети (LAN) - потом. */
#ifndef INPUT_H
#define INPUT_H
typedef struct {
    float fwd, side;             /* -1..1, годится и для аналогового стика */
    int jump, crouch, down, sprint;
    int fire, fire_pressed, aim, grenade;
} PlayerCmd;
#endif
