/* звук: синтез сэмплов и микшер */
#ifndef AUDIO_H
#define AUDIO_H
#include <SDL2/SDL.h>
#include "common.h"

#define SRATE 44100
enum { S_EXPLODE = NW, S_STEP, S_HIT, S_HEAD, S_HURT, S_RELOAD, S_EMPTY, S_SWITCH, S_THROW,
       S_GROAN, S_BITE, S_DEATH, S_UI, S_UI2, S_BEEP, S_WAVE,
       S_WHIZ, S_RICO, S_PAD, S_PICKUP, S_FLAG_TAKE, S_FLAG_DROP, S_FLAG_CAP, S_POINT, S_POINT_LOST,
       S_SPLASH, S_SWIM, S_WADE, S_BUBBLE, S_LAP, S_BANG, S_HISS, S_ACID, S_GLASS, S_NSND };

extern int audio_ok, g_selftest;
extern float master, rv_fb, muffle;            /* muffle 0..1: уши под водой */
extern V3 lis_pos;
extern float lis_yaw;
extern SDL_AudioDeviceID audio_dev;

void audio_init_bank(void);
void audio_cb(void *ud, Uint8 *stream, int len);
void snd2(int type, float vol);              /* звук интерфейса и самого игрока */
void snd3(int type, V3 pos, float vol);      /* звук в точке мира */
void audio_env(float dt);                    /* прослушивание геометрии вокруг слушателя */
void audio_blast(float k);                   /* оглушение взрывом 0..1 */
void audio_reset(void);                      /* снять оглушение и эхо помещения */
void audio_music_next(void);                 /* случайная другая мелодия */
extern float mus_vol;
#endif
