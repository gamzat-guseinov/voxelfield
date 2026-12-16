#ifndef MAP_H
#define MAP_H
#include <stdint.h>

/* материалы (текстуры создаёт render.c) */
enum { M_FLAT, M_PLASTER, M_BRICK, M_CONCRETE, M_WOOD, M_METAL, M_SAND, M_STONE, M_GRASS, M_ASPHALT, M_SNOW, M_WATER, M_COUNT };

typedef struct { float x0,y0,z0,x1,y1,z1; uint32_t color; int mat; } Box;   /* мир: y вверх */
typedef struct { float x, y, z; int team; } SpawnPt;                        /* x,y - земля, z - высота */
typedef struct { float x, y, z; } MapPt;
typedef struct { float x, y, z, vx, vy, up; } JumpPad;
enum { ITEM_HEALTH, ITEM_AMMO };
typedef struct { float x, y, z; int type; } Item;
typedef struct {
    uint32_t ground, sky, horizon; int ground_mat;
    float sun_x, sun_y, sun_z;      /* направление на солнце (мир) */
    float sun[3], amb[3];           /* цвет прямого и рассеянного света */
    float fog0, fog1, clouds, reverb;
} Theme;

/* прочность построек: пол и границы вечны, декорации ломаются легко, важное для карты - с большим трудом */
enum { DUR_FIXED, DUR_DECOR, DUR_HARD };
int box_durability(const Box *b);
#define MAX_BOXES 40000
#define MAX_SPAWNS 32
#define MAX_PADS 16
#define MAX_ITEMS 64
#define NUM_SMALL 8              /* маленькие карты: номера 0..7, большие: 8..15 */
#define NUM_MAPS 16
#define MAX_WATER 16
#define MAX_LAMPS 600
typedef struct { float x0, z0, x1, z1, y; } Water;       /* мир: объём воды от дна до уровня y */
typedef struct { float x, y, z, radius, r, g, b; } Lamp; /* мир: лампа, свет запекается в кубики */
extern Water g_water[MAX_WATER];
extern Lamp g_lamps[MAX_LAMPS];
extern int g_water_count, g_lamp_count;
float water_level(float x, float z);                     /* уровень воды или -100 */
extern Box g_boxes[MAX_BOXES];
extern int g_box_count;
extern SpawnPt g_spawns[MAX_SPAWNS];
extern int g_spawn_count;
extern float g_spawn_x, g_spawn_y, g_spawn_z;
extern float g_half_x, g_half_y;    /* половина размеров игровой зоны */
extern float g_base;                /* высота суши карты */
extern Theme g_theme;
extern MapPt g_flag[2], g_point[3];
extern JumpPad g_pads[MAX_PADS];
extern Item g_items[MAX_ITEMS];
extern int g_pad_count, g_item_count;
extern const char *g_map_names[NUM_MAPS];
extern const char *g_map_desc[NUM_MAPS];

void load_map(int index);
void load_small_map(int i);      /* maps_small.c */
void load_big_map(int i);        /* maps_big.c, 1..7 (0 - большой SANDSTORM из map.c) */
#endif
