/* Маленькие карты (прежние восемь): первые пять зеркальные, остальные несимметричны. */
#include <math.h>
#include "map.h"

#define BLUE_T 0x4A78B5u
#define RED_T  0xB5524Au

/* ---------- базовые кирпичики ---------- */
static int sym = 1;                 /* 1: каждый блок повторяется повёрнутым для красных */
static int cur = M_PLASTER;         /* текущий материал */

static void push(float x0, float y0, float x1, float y1, float z0, float z1, uint32_t c) {
    if (g_box_count < MAX_BOXES) g_boxes[g_box_count++] = (Box){ x0, z0, y0, x1, z1, y1, c, cur };
}
/* прямоугольник на плане (x0,y0)-(x1,y1) высотой от z0 до z1 */
static void B(float x0, float y0, float x1, float y1, float z0, float z1, uint32_t c) {
    push(x0, y0, x1, y1, z0, z1, c);
    if (sym) push(-x1, -y1, -x0, -y0, z0, z1, c == BLUE_T ? RED_T : (c == RED_T ? BLUE_T : c));
}
static void Mat(int m) { cur = m; }

enum { UP_PX, UP_NX, UP_PY, UP_NY };          /* в какую сторону поднимается лестница */
static void Stairs(float x0, float y0, float x1, float y1, float z0, float z1, int dir, uint32_t c) {
    int n = (int)ceilf((z1 - z0) / 0.5f);
    float len = dir <= UP_NX ? x1 - x0 : y1 - y0, run = len / n, h = (z1 - z0) / n;
    for (int i = 0; i < n; i++) {
        float top = z0 + h * (i + 1);
        if (dir == UP_PX) B(x0 + i * run, y0, x0 + (i + 1) * run, y1, z0, top, c);
        else if (dir == UP_NX) B(x1 - (i + 1) * run, y0, x1 - i * run, y1, z0, top, c);
        else if (dir == UP_PY) B(x0, y0 + i * run, x1, y0 + (i + 1) * run, z0, top, c);
        else B(x0, y1 - (i + 1) * run, x1, y1 - i * run, z0, top, c);
    }
}
/* деревянный ящик с обвязкой */
static void Crate(float x, float y, float z, float s) {
    int m = cur; Mat(M_WOOD);
    B(x - s/2, y - s/2, x + s/2, y + s/2, z, z + s - 0.14f, 0xC8934F);
    B(x - s/2 - 0.04f, y - s/2 - 0.04f, x + s/2 + 0.04f, y + s/2 + 0.04f, z + s - 0.14f, z + s, 0x8E6434);
    cur = m;
}
static void Barrel(float x, float y, float z, uint32_t c) {
    int m = cur; Mat(M_METAL);
    B(x - 0.45f, y - 0.45f, x + 0.45f, y + 0.45f, z, z + 1.2f, c);
    B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, z + 0.35f, z + 0.45f, 0x3A3A3A);
    B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, z + 0.85f, z + 0.95f, 0x3A3A3A);
    cur = m;
}
static void Palm(float x, float y) {
    int m = cur; Mat(M_WOOD);
    B(x - 0.3f, y - 0.3f, x + 0.3f, y + 0.3f, 0, 6, 0x9C7A4C);
    Mat(M_GRASS);
    B(x - 2.4f, y - 0.35f, x + 2.4f, y + 0.35f, 5.8f, 6.1f, 0x5E9440);
    B(x - 0.35f, y - 2.4f, x + 0.35f, y + 2.4f, 5.9f, 6.2f, 0x4F8236);
    B(x - 1.1f, y - 1.1f, x + 1.1f, y + 1.1f, 6.1f, 6.5f, 0x6AA548);
    cur = m;
}
static void Tree(float x, float y, int snowy) {
    int m = cur; Mat(M_WOOD);
    B(x - 0.35f, y - 0.35f, x + 0.35f, y + 0.35f, 0, 2.4f, 0x6E4E32);
    Mat(M_GRASS);
    for (int i = 0; i < 4; i++) {
        float r = 1.9f - 0.45f * i, z = 2.25f + i * 1.0f;
        B(x - r, y - r, x + r, y + r, z, z + (snowy ? 0.75f : 1.0f), snowy ? 0x3F6B4C : 0x558B3A);
        if (snowy) { Mat(M_SNOW); B(x - r * 0.75f, y - r * 0.75f, x + r * 0.75f, y + r * 0.75f, z + 0.75f, z + 1.0f, 0xEEF4FA); Mat(M_GRASS); }
    }
    cur = m;
}
/* вода: прямоугольник плана с уровнем поверхности */
static void Pool(float x0, float y0, float x1, float y1, float level) {
    if (g_water_count < MAX_WATER) g_water[g_water_count++] = (Water){ x0, y0, x1, y1, level };
    if (sym && g_water_count < MAX_WATER) g_water[g_water_count++] = (Water){ -x1, -y1, -x0, -y0, level };
}
static void AddLamp(float x, float y, float z, float radius, uint32_t col) {
    for (int k = 0; k < (sym ? 2 : 1); k++) {
        if (g_lamp_count < MAX_LAMPS)
            g_lamps[g_lamp_count++] = (Lamp){ x, z, y, radius, ((col >> 16) & 255) / 255.0f, ((col >> 8) & 255) / 255.0f, (col & 255) / 255.0f };
        x = -x; y = -y;
    }
}
/* цели и предметы: высота берётся по верху блоков под точкой */
static float ground_at(float x, float y, float maxh) {
    float best = 0;
    for (int i = 0; i < g_box_count; i++) {
        const Box *b = &g_boxes[i];
        if (x >= b->x0 && x <= b->x1 && y >= b->z0 && y <= b->z1 && b->y1 > best && b->y1 <= maxh) best = b->y1;
    }
    return best;
}
static void AddItem(float x, float y, float maxh, int type) {
    for (int k = 0; k < 2; k++) {
        if (g_item_count < MAX_ITEMS) g_items[g_item_count++] = (Item){ x, y, ground_at(x, y, maxh), type };
        x = -x; y = -y;
    }
}
static void Pad(float x, float y, float maxh, float vx, float vy, float up) {
    for (int k = 0; k < 2; k++) {
        if (g_pad_count < MAX_PADS) g_pads[g_pad_count++] = (JumpPad){ x, y, ground_at(x, y, maxh), vx, vy, up };
        x = -x; y = -y; vx = -vx; vy = -vy;
    }
}
/* флаг, точки A (слева) и центр B (C - зеркало A), спауны двух команд */
static void Goals(float flag_y, float fz, float ax, float ay, float az, float by, float bz, float spawn_y, float spread) {
    g_flag[0] = (MapPt){ 0, flag_y, ground_at(0, flag_y, fz) };
    g_flag[1] = (MapPt){ 0, -flag_y, g_flag[0].z };
    g_point[0] = (MapPt){ ax, ay, ground_at(ax, ay, az) };
    g_point[1] = (MapPt){ 0, by, ground_at(0, by, bz) };
    g_point[2] = (MapPt){ -ax, -ay, g_point[0].z };
    for (int i = 0; i < 10; i++) {
        float x = (i - 4.5f) * spread, y = spawn_y - (i & 1) * 2.0f, z = ground_at(x, y, fz);
        g_spawns[g_spawn_count++] = (SpawnPt){ x, y, z, 0 };
        g_spawns[g_spawn_count++] = (SpawnPt){ -x, -y, z, 1 };
    }
    g_spawn_x = g_spawns[8].x; g_spawn_y = g_spawns[8].y; g_spawn_z = g_spawns[8].z;
}
static void Perimeter(float hx, float hy, float h, uint32_t c, uint32_t trim) {
    int s = sym; sym = 1;
    B(-hx - 2, hy, hx + 2, hy + 2, 0, h, c); B(-hx - 2, hy - 0.001f, hx + 2, hy + 2.2f, h, h + 0.4f, trim);
    B(hx, -hy, hx + 2, hy, 0, h, c); B(hx - 0.001f, -hy, hx + 2.2f, hy, h, h + 0.4f, trim);
    g_half_x = hx; g_half_y = hy; sym = s;
}

/* ====================== 1. ПЕСЧАНЫЙ ГОРОД ====================== */
static void map_sandstorm(void) {
    g_theme = (Theme){ 0xE3C891, 0x5B9BD8, 0xE9DCC0, M_SAND, 0.45f, 0.75f, 0.35f, {0.62f, 0.55f, 0.42f}, {0.55f, 0.55f, 0.62f}, 60, 210, 0.35f, 0.74f };
    const uint32_t wall = 0xE0BC82, wall2 = 0xD2A56C, trim = 0xA97C52, stone = 0xBFA884;
    Mat(M_PLASTER); Perimeter(36, 50, 8, 0xCFA873, trim);

    /* левый дом (для красных - правый) с туннелем насквозь */
    B(-24, 8, -8, 19, 0, 6, wall);  B(-24, 25, -8, 36, 0, 6, wall);
    B(-24, 19, -8, 25, 3.2f, 6, wall);
    Mat(M_BRICK); B(-24.3f, 7.7f, -7.7f, 19, 6, 6.6f, trim); B(-24.3f, 25, -7.7f, 36.3f, 6, 6.6f, trim);
    B(-24.2f, 18.6f, -7.8f, 25.4f, 3.0f, 3.3f, trim);
    Mat(M_PLASTER);
    /* правый дом пониже: крыша-позиция с лестницей и парапетом */
    B(8, 8, 24, 30, 0, 3, wall2);
    Mat(M_STONE); Stairs(12, 30, 16, 37, 0, 3, UP_NY, stone);
    Mat(M_BRICK);
    B(8, 8, 14, 8.6f, 3, 4.0f, trim); B(18, 8, 24, 8.6f, 3, 4.0f, trim);
    B(8, 8.6f, 8.6f, 18, 3, 4.0f, trim); B(8, 22, 8.6f, 30, 3, 4.0f, trim);
    B(23.4f, 8.6f, 24, 16, 3, 4.0f, trim); B(23.4f, 20, 24, 30, 3, 4.0f, trim);
    B(16, 29.4f, 23.4f, 30, 3, 4.0f, trim);
    /* арка на средней линии */
    Mat(M_STONE);
    B(-8, 17, -4, 18.6f, 0, 5, stone); B(4, 17, 8, 18.6f, 0, 5, stone); B(-4, 17, 4, 18.6f, 3.6f, 5, stone);
    /* базы: стенки с двумя проходами */
    Mat(M_PLASTER);
    B(-30, 40, -13, 41.4f, 0, 3.4f, wall2); B(13, 40, 30, 41.4f, 0, 3.4f, wall2);
    B(-6, 37.6f, 6, 38.8f, 0, 1.6f, wall);
    /* боковые проулки */
    B(-36, 22, -30, 24, 0, 4, wall2); B(30, 14, 36, 16, 0, 4, wall2);
    Crate(-27, 14, 0, 2.0f); Crate(-33, 33, 0, 2.4f); Crate(31, 27, 0, 2.2f); Crate(29, 6, 0, 1.6f); Crate(-32, 7, 0, 1.4f);
    Crate(-3, 27, 0, 2.2f); Crate(3, 10, 0, 1.4f); Crate(19, 33, 0, 1.8f); Crate(-19, 40 - 2.8f, 0, 1.8f);
    Crate(20, 13, 3, 1.3f); Crate(-6.5f, 33, 0, 1.6f);
    Barrel(-10, 38.5f, 0, 0x8C4A32); Barrel(10, 38.5f, 0, 0x4C6B50); Barrel(-23, 6.6f, 0, 0x8C4A32);
    /* колодец в центре и низкие стены площади */
    sym = 0; Mat(M_STONE);
    B(-2.2f, -2.2f, 2.2f, 2.2f, 0, 1.1f, stone); B(-0.4f, -0.4f, 0.4f, 0.4f, 1.1f, 3.4f, trim);
    sym = 1;
    B(-17, 2, -11, 3.2f, 0, 1.3f, stone); B(14, -0.6f, 15.2f, 5, 0, 1.3f, stone);
    Palm(-33, 45); Palm(33, 45); Palm(-33, 2);
    AddItem(-16, 22, 1, ITEM_HEALTH); AddItem(20, 20, 3.5f, ITEM_AMMO); AddItem(33, 36, 1, ITEM_HEALTH); AddItem(-33, 18, 1, ITEM_AMMO);
    Goals(45, 1, -30, 1, 1, 7, 1, 47.5f, 2.6f);
}

/* ====================== 2. ПРИГОРОД ====================== */
static void House(void) {
    const uint32_t w = 0x8FB4D9, w2 = 0xD9E2EA, floor = 0xB98A5A, roof = 0x6B4A44;
    uint32_t wall = sym ? w : w2;
    /* первый этаж: дверь спереди, чёрный ход и боковая дверь */
    Mat(M_WOOD);
    B(-12, 18, -9, 18.6f, 0, 3, wall); B(-5, 18, -1.8f, 18.6f, 0, 3, wall); B(1.8f, 18, 5, 18.6f, 0, 3, wall); B(9, 18, 12, 18.6f, 0, 3, wall);
    B(-9, 18, -5, 18.6f, 0, 1.1f, wall); B(-9, 18, -5, 18.6f, 2.3f, 3, wall);
    B(5, 18, 9, 18.6f, 0, 1.1f, wall);   B(5, 18, 9, 18.6f, 2.3f, 3, wall);
    B(-1.8f, 18, 1.8f, 18.6f, 2.6f, 3, wall);
    B(-12, 27.4f, -6, 28, 0, 3, wall); B(-2.6f, 27.4f, 12, 28, 0, 3, wall); B(-6, 27.4f, -2.6f, 28, 2.6f, 3, wall);
    B(-12, 18.6f, -11.4f, 20.6f, 0, 3, wall); B(-12, 24, -11.4f, 27.4f, 0, 3, wall); B(-12, 20.6f, -11.4f, 24, 2.6f, 3, wall);
    B(11.4f, 18.6f, 12, 27.4f, 0, 3, wall);
    B(-3, 22.5f, 1, 23.5f, 0, 1.0f, 0x9E6B45);                               /* стол-укрытие */
    /* пол второго этажа с проёмом над лестницей */
    B(-12, 18, 7.4f, 28, 3, 3.3f, floor); B(7.4f, 18, 12, 20.2f, 3, 3.3f, floor);
    Stairs(8.2f, 20.2f, 11.4f, 27.4f, 0, 3.3f, UP_NY, floor);
    /* второй этаж с большими окнами на улицу и двор */
    B(-12, 18, -8, 18.6f, 3.3f, 6, wall); B(8, 18, 12, 18.6f, 3.3f, 6, wall);
    B(-8, 18, 8, 18.6f, 3.3f, 4.3f, wall); B(-8, 18, 8, 18.6f, 5.5f, 6, wall); B(-0.4f, 18, 0.4f, 18.6f, 4.3f, 5.5f, wall);
    B(-12, 27.4f, -8, 28, 3.3f, 6, wall); B(-2, 27.4f, 12, 28, 3.3f, 6, wall); B(-8, 27.4f, -2, 28, 3.3f, 4.3f, wall); B(-8, 27.4f, -2, 28, 5.5f, 6, wall);
    B(-12, 18.6f, -11.4f, 27.4f, 3.3f, 6, wall); B(11.4f, 18.6f, 12, 27.4f, 3.3f, 6, wall);
    Mat(M_BRICK); B(-12.6f, 17.4f, 12.6f, 28.6f, 6, 6.4f, roof); B(-10, 20, 10, 26, 6.4f, 7, roof);
}
static void map_suburbia(void) {
    g_theme = (Theme){ 0x86A95C, 0x4F94E0, 0xD6E6F5, M_GRASS, -0.4f, 0.8f, 0.45f, {0.58f, 0.55f, 0.46f}, {0.56f, 0.58f, 0.66f}, 60, 200, 0.55f, 0.68f };
    Mat(M_WOOD); Perimeter(30, 40, 4, 0xB89468, 0x8A6A45);
    Mat(M_ASPHALT); B(-30, 0, 30, 7, 0, 0.04f, 0x6E7076);
    Mat(M_FLAT); B(-20, -0.1f, -12, 0.1f, 0.04f, 0.05f, 0xF2D25A); B(-4, -0.1f, 4, 0.1f, 0.04f, 0.05f, 0xF2D25A);
    sym = 1; House();
    Mat(M_CONCRETE); B(-1.8f, 7, 1.8f, 18, 0, 0.06f, 0xC9C4B8);
    /* жёлтый автобус и фургон посреди улицы */
    Mat(M_METAL);
    B(-11, 1.2f, -2.4f, 4.2f, 0.45f, 2.9f, 0xF2C230); B(-10.4f, 1.4f, -9, 4.0f, 0, 0.45f, 0x222222); B(-4.4f, 1.4f, -3, 4.0f, 0, 0.45f, 0x222222);
    Mat(M_FLAT); B(-10.6f, 4.2f, -2.8f, 4.24f, 1.6f, 2.4f, 0x2B3C4E); B(-10.6f, 1.16f, -2.8f, 1.2f, 1.6f, 2.4f, 0x2B3C4E);
    Mat(M_METAL);
    B(13, 2.6f, 17, 5.4f, 0, 2.6f, 0xE8E8E8); B(17, 2.8f, 19, 5.2f, 0, 1.9f, 0xC0392B);
    /* дворы: заборчики, сараи, машина */
    Mat(M_WOOD);
    B(-22, 12, -13, 12.3f, 0, 1.2f, 0xE9E4D8); B(13, 12, 22, 12.3f, 0, 1.2f, 0xE9E4D8);
    B(-24, 24, -18, 24.6f, 0, 3, 0x9B5E43); B(-24, 24.6f, -23.4f, 31, 0, 3, 0x9B5E43); B(-24, 31, -18, 31.6f, 0, 3, 0x9B5E43);
    Mat(M_BRICK); B(-24.4f, 23.6f, -17.6f, 32, 3, 3.3f, 0x6B4A44);
    Mat(M_METAL); B(18, 20, 22, 27, 0.35f, 1.3f, 0x3E8E7E); B(18.3f, 22, 21.7f, 25.5f, 1.3f, 2.1f, 0x2F6E62);
    B(18.2f, 20.4f, 21.8f, 22, 0, 0.35f, 0x222222); B(18.2f, 25, 21.8f, 26.6f, 0, 0.35f, 0x222222);
    Crate(-7, 13, 0, 1.6f); Crate(8, 11, 0, 1.4f); Crate(-17, 17, 0, 1.8f); Crate(24, 14, 0, 2.0f); Crate(16, 33, 0, 1.8f); Crate(-8, 33, 0, 1.5f);
    Barrel(14, 17, 0, 0x3D6FA8); Barrel(-14.5f, 29, 0, 0x3D6FA8);
    Tree(-26, 8, 0); Tree(26, 34, 0); Tree(-26, 37, 0); Tree(25, 9, 0);
    AddItem(-21, 27.5f, 1, ITEM_AMMO); AddItem(0, 25, 1, ITEM_HEALTH); AddItem(-9, 21, 3.5f, ITEM_AMMO); AddItem(27, 24, 1, ITEM_HEALTH);
    Goals(33, 1, -22, 2, 1, 0, 1, 37, 2.6f);
}

/* ====================== 3. ДВА ФОРТА ====================== */
static void map_forts(void) {
    g_theme = (Theme){ 0x8D8070, 0x6E90B8, 0xC3CEDA, M_STONE, 0.3f, 0.7f, -0.55f, {0.52f, 0.52f, 0.5f}, {0.58f, 0.62f, 0.7f}, 55, 200, 0.6f, 0.79f };
    const uint32_t bank = 0x7FA05A, stone = 0xB7B2A6, dark = 0x8E897F, wood = 0xA9794C;
    Perimeter(32, 52, 9, 0x8A8378, 0x6D675E);
    Mat(M_GRASS); B(-32, 10, 32, 52, 0, 3, bank);                            /* высокий берег */
    Mat(M_STONE); B(-32, 9.4f, -28, 10, 0, 3, dark);
    sym = 0; Mat(M_SAND); B(-32, -10, 32, 10, 0, 0.05f, 0xB9A77C); Pool(-32, -10, 32, 10, 2.2f); sym = 1;
    /* выходы из реки */
    Mat(M_STONE); Stairs(-24, 3, -19, 10, 0, 3, UP_PY, stone); Stairs(19, 3, 24, 10, 0, 3, UP_PY, stone);
    /* мост с перилами и навесом (половина; вторая - поворотом) */
    Mat(M_WOOD);
    B(-4, 0, 4, 10, 2.65f, 3, wood); B(-4.4f, 0, -4, 10, 3, 4.1f, 0x7C5534); B(4, 0, 4.4f, 10, 3, 4.1f, 0x7C5534);
    B(-4.4f, 7, -4, 7.6f, 4.1f, 6.2f, 0x7C5534); B(4, 7, 4.4f, 7.6f, 4.1f, 6.2f, 0x7C5534);
    Mat(M_BRICK); B(-5, 0, 5, 8.4f, 6.2f, 6.6f, 0x8C4B3E);
    Mat(M_STONE); B(-3.6f, 3, -2.6f, 4, 0, 2.65f, dark); B(2.6f, 3, 3.6f, 4, 0, 2.65f, dark);
    /* форт: передняя стена с воротами, боковые с дверями, тыл */
    uint32_t team = BLUE_T;
    Mat(M_BRICK);
    B(-16, 26, -4, 27.4f, 3, 8.2f, stone); B(4, 26, 16, 27.4f, 3, 8.2f, stone); B(-4, 26, 4, 27.4f, 5.9f, 8.2f, stone);
    for (int i = -15; i <= 14; i += 4) B((float)i, 26, i + 2.0f, 27.4f, 8.2f, 9.0f, dark);        /* зубцы */
    B(-16, 27.4f, -14.6f, 34, 3, 8.2f, stone); B(-16, 37, -14.6f, 48, 3, 8.2f, stone); B(-16, 34, -14.6f, 37, 5.8f, 8.2f, stone);
    B(14.6f, 27.4f, 16, 34, 3, 8.2f, stone); B(14.6f, 37, 16, 48, 3, 8.2f, stone); B(14.6f, 34, 16, 37, 5.8f, 8.2f, stone);
    B(-16, 48, -5, 49.4f, 3, 7, stone); B(5, 48, 16, 49.4f, 3, 7, stone);
    Mat(M_FLAT); B(-7, 25.9f, -5, 26, 5, 7.6f, team); B(5, 25.9f, 7, 26, 5, 7.6f, team);          /* знамёна */
    /* боевой ход над воротами и лестница на него */
    Mat(M_WOOD); B(-14.6f, 27.4f, 14.6f, 30.6f, 6.0f, 6.4f, wood);
    Stairs(-14.6f, 30.6f, -11.6f, 38, 3, 6.4f, UP_NY, wood);
    B(-8, 29.8f, -7.4f, 30.4f, 3, 6, 0x7C5534); B(7.4f, 29.8f, 8, 30.4f, 3, 6, 0x7C5534);
    Crate(-4.5f, 36, 3, 1.6f); Crate(9, 41, 3, 2.0f); Crate(-9, 45, 3, 1.4f);
    /* поле перед фортом */
    Mat(M_STONE); B(-10, 18, -5, 19.2f, 3, 4.3f, dark); B(6, 14, 11, 15.2f, 3, 4.3f, dark);
    Crate(17, 20, 3, 2.0f); Crate(-20, 24, 3, 2.2f); Crate(1, 20, 3, 1.4f); Crate(25, 34, 3, 2.2f); Crate(-25, 40, 3, 2.2f);
    Barrel(13, 24, 3, 0x8C4A32); Barrel(-23, 14, 3, 0x4C6B50);
    Tree(-27, 30, 0); Tree(28, 17, 0);
    /* деревья растут от земли: поднимаем их на берег холмиками */
    Mat(M_GRASS); B(-29, 28, -25, 32, 3, 3.6f, bank);
    Crate(9, -3, 0, 1.6f); Crate(-13, 4, 0, 1.4f); Crate(29, 2, 0, 2.0f);
    AddItem(-22, 45, 3.5f, ITEM_HEALTH); AddItem(22, 45, 3.5f, ITEM_AMMO); AddItem(0, 3, 0.5f, ITEM_HEALTH); AddItem(28, 12, 3.5f, ITEM_HEALTH);
    AddItem(8, 29, 6.5f, ITEM_AMMO);
    Goals(41, 3.5f, -22, 14, 3.5f, 0, 3.2f, 46, 2.8f);
}

/* ====================== 4. КОНТЕЙНЕРНЫЙ ДОК ====================== */
static void Cont(float x, float y, int along_y, float z, uint32_t c) {
    float w = along_y ? 3.0f : 8.0f, d = along_y ? 8.0f : 3.0f;
    int m = cur; Mat(M_METAL);
    B(x, y, x + w, y + d, z, z + 2.6f, c);
    Mat(M_FLAT);
    B(x - 0.05f, y - 0.05f, x + w + 0.05f, y + d + 0.05f, z + 2.45f, z + 2.6f, 0x3B3F45);
    B(x - 0.05f, y - 0.05f, x + w + 0.05f, y + d + 0.05f, z, z + 0.12f, 0x3B3F45);
    cur = m;
}
static void map_dockyard(void) {
    g_theme = (Theme){ 0x9A958C, 0x3E5C8A, 0xF0B27A, M_CONCRETE, 0.75f, 0.5f, 0.3f, {0.72f, 0.5f, 0.34f}, {0.5f, 0.52f, 0.66f}, 55, 190, 0.45f, 0.84f };
    const uint32_t red = 0xB5473A, blue = 0x3A6EA5, green = 0x4E8C5A, yellow = 0xD09A2C, rust = 0x9C5B35, grey = 0x7D848C;
    Mat(M_METAL); Perimeter(30, 42, 7, 0x6E767E, 0x45494F);
    Cont(-24, 8, 0, 0, red);    Cont(-11, 13, 0, 0, blue);   Cont(6, 9, 1, 0, green);
    Cont(15, 17, 0, 0, yellow); Cont(-20, 22, 1, 0, rust);   Cont(-7, 26, 0, 0, grey);
    Cont(8, 28, 0, 0, blue);    Cont(8, 28, 0, 2.6f, red);   Cont(21, 4, 1, 0, rust);
    Cont(22, 26, 1, 0, grey);   Cont(-30, 30, 0, 0, green);
    /* лестницы на крыши контейнеров */
    Mat(M_METAL);
    Stairs(-16, 8, -11.5f, 11, 0, 2.6f, UP_NX, grey);
    Stairs(3, 13, 6, 17, 0, 2.6f, UP_PX, grey);
    Crate(-12, 27.5f, 0, 1.3f); Crate(24.5f, 18.5f, 0, 1.3f);
    Crate(-3, 20, 0, 2.0f); Crate(2, 33, 0, 1.6f); Crate(-15, 33, 0, 2.2f); Crate(16, 36, 0, 1.6f); Crate(-27, 17, 0, 1.8f); Crate(27, 36, 0, 2.0f);
    Barrel(-5, 9, 0, 0x2F6F4F); Barrel(12, 23, 0, 0xB0342B); Barrel(-25, 24, 0, 0x2D5C9E); Barrel(26, 14, 0, 0xB0342B);
    /* центральный мостик на двух контейнерах */
    sym = 0; Cont(-4, -1.5f, 0, 0, yellow); sym = 1;
    Mat(M_METAL); Stairs(4, -1.5f, 9, 1.5f, 0, 2.6f, UP_NX, grey);
    B(-4, 1.3f, 4, 1.5f, 2.6f, 3.5f, 0x3B3F45);
    /* портальный кран */
    B(-18, -0.6f, -16.8f, 0.6f, 0, 11, yellow);
    sym = 0; B(-18, -0.8f, 18, 0.8f, 11, 12, yellow); B(-1.5f, -1.2f, 1.5f, 1.2f, 9.6f, 11, 0x3B3F45); sym = 1;
    AddItem(-18, 14, 1, ITEM_HEALTH); AddItem(10, 33.5f, 1, ITEM_AMMO); AddItem(25, 2, 1, ITEM_HEALTH); AddItem(-13, 2, 1, ITEM_AMMO);
    Goals(37, 1, -25, 1, 1, 4, 1, 39.5f, 2.5f);
}

/* ====================== 5. СНЕЖНАЯ ДЕРЕВНЯ ====================== */
/* изба с двумя дверями (спереди и сзади) и окном */
static void Cabin(float x, float y, float w, float d, uint32_t c) {
    float dx = x + w / 2;
    Mat(M_WOOD);
    for (int k = 0; k < 2; k++) {
        float wy = k ? y + d - 0.5f : y;
        B(x, wy, dx - 1.4f, wy + 0.5f, 0, 3, c); B(dx + 1.4f, wy, x + w, wy + 0.5f, 0, 3, c); B(dx - 1.4f, wy, dx + 1.4f, wy + 0.5f, 2.5f, 3, c);
    }
    B(x, y + 0.5f, x + 0.5f, y + d - 0.5f, 0, 3, c);
    B(x + w - 0.5f, y + 0.5f, x + w, y + 2, 0, 3, c); B(x + w - 0.5f, y + d - 2, x + w, y + d - 0.5f, 0, 3, c);
    B(x + w - 0.5f, y + 2, x + w, y + d - 2, 0, 1.1f, c); B(x + w - 0.5f, y + 2, x + w, y + d - 2, 2.3f, 3, c);
    B(x - 0.5f, y - 0.5f, x + w + 0.5f, y + d + 0.5f, 3, 3.35f, 0x6E4A32);
    Mat(M_SNOW);
    B(x - 0.3f, y - 0.3f, x + w + 0.3f, y + d + 0.3f, 3.35f, 3.7f, 0xF2F7FC);
    B(x + 1, y + 1, x + w - 1, y + d - 1, 3.7f, 4.3f, 0xF2F7FC);
}
static void Rock(float x, float y, float r, float h) {
    int m = cur; Mat(M_STONE);
    B(x - r, y - r * 0.7f, x + r, y + r * 0.7f, 0, h * 0.7f, 0x7F8894);
    B(x - r * 0.6f, y - r, x + r * 0.7f, y + r, 0, h, 0x8D96A2);
    Mat(M_SNOW); B(x - r * 0.5f, y - r * 0.6f, x + r * 0.5f, y + r * 0.6f, h, h + 0.15f, 0xF2F7FC);
    cur = m;
}
static void map_icepost(void) {
    g_theme = (Theme){ 0xEAF1F8, 0x7FA6D0, 0xDCE6F0, M_SNOW, -0.6f, 0.55f, -0.35f, {0.42f, 0.4f, 0.34f}, {0.6f, 0.65f, 0.76f}, 40, 160, 0.7f, 0.62f };
    Mat(M_STONE); Perimeter(36, 44, 6, 0x8B94A2, 0xE8EEF6);
    Cabin(-28, 12, 11, 9, 0xA5714A); Cabin(12, 10, 10, 10, 0x8E5C40); Cabin(-10, 24, 9, 8, 0xB07E55); Cabin(20, 27, 11, 8, 0x9C6A48);
    /* замёрзший пруд */
    sym = 0; Mat(M_WATER); B(-12, -8, 12, 8, 0, 0.03f, 0xA9D8EE); sym = 1;
    /* сторожевая вышка в центре */
    Mat(M_WOOD);
    sym = 0; B(-4, -4, 4, 4, 2.9f, 3.2f, 0x9A6E48);
    B(-4, -4, -3.4f, -3.4f, 0, 2.9f, 0x6E4A32); B(3.4f, -4, 4, -3.4f, 0, 2.9f, 0x6E4A32); B(-4, 3.4f, -3.4f, 4, 0, 2.9f, 0x6E4A32); B(3.4f, 3.4f, 4, 4, 0, 2.9f, 0x6E4A32);
    B(-4, -4, -3.6f, 4, 3.2f, 4.2f, 0x6E4A32); B(3.6f, -4, 4, 4, 3.2f, 4.2f, 0x6E4A32);
    B(-0.3f, -0.3f, 0.3f, 0.3f, 3.2f, 6.4f, 0x6E4A32);
    Mat(M_SNOW); B(-4.6f, -4.6f, 4.6f, 4.6f, 6.4f, 6.9f, 0xF2F7FC); B(-2.5f, -2.5f, 2.5f, 2.5f, 6.9f, 7.6f, 0xF2F7FC);
    sym = 1; Mat(M_WOOD); Stairs(-1.8f, 4, 1.8f, 10, 0, 3.2f, UP_NY, 0x9A6E48);
    /* каменные изгороди, поленницы, скалы, ели */
    Mat(M_STONE); B(-8, 17, -2, 18.2f, 0, 1.3f, 0x8D96A2); B(4, 22, 9, 23.2f, 0, 1.3f, 0x8D96A2); B(-24, 30, -18, 31.2f, 0, 1.3f, 0x8D96A2);
    B(22, 2, 23.2f, 8, 0, 1.3f, 0x8D96A2); B(-20, 2, -15, 3.2f, 0, 1.3f, 0x8D96A2);
    Mat(M_WOOD); B(-33, 24, -29, 26, 0, 1.4f, 0x7A5236); B(5, 34, 9, 36, 0, 1.4f, 0x7A5236);
    Rock(30, 18, 2.6f, 3.4f); Rock(-33, 6, 2.2f, 2.8f); Rock(-16, 37, 2.4f, 2.6f); Rock(8, 3.5f, 1.4f, 1.8f);
    Tree(-32, 36, 1); Tree(-22, 6, 1); Tree(33, 40, 1); Tree(32, 6, 1); Tree(-7, 12, 1); Tree(16, 24, 1); Tree(-32, 18, 1); Tree(17, 40, 1);
    Crate(-13, 16, 0, 1.6f); Crate(25, 22, 0, 1.8f); Crate(2, 29, 0, 1.4f); Barrel(-27, 9, 0, 0x8C4A32);
    AddItem(-22.5f, 16.5f, 1, ITEM_HEALTH); AddItem(17, 15, 1, ITEM_AMMO); AddItem(-5.5f, 28, 1, ITEM_AMMO); AddItem(31, 25, 1, ITEM_HEALTH);
    Goals(39, 1, -28, 0, 0.5f, 0, 0.5f, 41.5f, 2.6f);
}

/* ====================== общее для многоэтажных карт ====================== */
#define G 2.5f                      /* уровень земли: ниже - ямы с водой */
/* настил: верх на высоте top, толщина полметра */
static void Deck(float x0, float y0, float x1, float y1, float top, uint32_t c) { B(x0, y0, x1, y1, top - 0.5f, top, c); }
/* перила высотой метр */
static void Rail(float x0, float y0, float x1, float y1, float z, uint32_t c) { B(x0, y0, x1, y1, z, z + 1.0f, c); }
static void Post(float x, float y, float z0, float z1, uint32_t c) { B(x - 0.25f, y - 0.25f, x + 0.25f, y + 0.25f, z0, z1, c); }
/* слой земли с травой сверху */
static void Land(float x0, float y0, float x1, float y1, uint32_t soil, uint32_t top, int topmat) {
    int m = cur;
    Mat(M_STONE); B(x0, y0, x1, y1, 0, G - 0.25f, soil);
    Mat(topmat); B(x0, y0, x1, y1, G - 0.25f, G, top);
    cur = m;
}

/* несимметричные карты: всё задаётся по отдельности для каждой стороны */
static void AddOne(float x, float y, float maxh, int type) {
    if (g_item_count < MAX_ITEMS) g_items[g_item_count++] = (Item){ x, y, ground_at(x, y, maxh), type };
}
static MapPt At(float x, float y, float maxh) { return (MapPt){ x, y, ground_at(x, y, maxh) }; }
/* по 10 точек появления: синие вокруг (bx,by), красные вокруг (rx,ry) */
static void Spawns(float bx, float by, float rx, float ry, float spread, float maxh) {
    for (int i = 0; i < 10; i++) {
        float off = (i - 4.5f) * spread, b = (i & 1) * 2.0f;
        g_spawns[g_spawn_count++] = (SpawnPt){ bx + off, by - b, ground_at(bx + off, by - b, maxh), 0 };
        g_spawns[g_spawn_count++] = (SpawnPt){ rx - off, ry + b, ground_at(rx - off, ry + b, maxh), 1 };
    }
    g_spawn_x = g_spawns[8].x; g_spawn_y = g_spawns[8].y; g_spawn_z = g_spawns[8].z;
}

/* ====================== 6. ДЖУНГЛИ ====================== */
static void JTree(float x, float y) {
    int m = cur; Mat(M_WOOD);
    B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, G, G + 9, 0x6B4B30);
    B(x - 0.9f, y - 0.25f, x + 0.9f, y + 0.25f, G, G + 0.75f, 0x5C3F28);
    Mat(M_GRASS);
    B(x - 2.6f, y - 2.0f, x + 2.6f, y + 2.0f, G + 8.0f, G + 9.0f, 0x2F6B2E);
    B(x - 2.0f, y - 2.6f, x + 2.0f, y + 2.6f, G + 8.5f, G + 9.5f, 0x3C8038);
    B(x - 1.4f, y - 1.4f, x + 1.4f, y + 1.4f, G + 9.5f, G + 10.5f, 0x4E9A42);
    cur = m;
}
static void Bush(float x, float y) {
    int m = cur; Mat(M_GRASS);
    B(x - 0.9f, y - 0.7f, x + 0.9f, y + 0.7f, G, G + 0.75f, 0x3E7D34);
    B(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f, G + 0.75f, G + 1.25f, 0x57A044);
    cur = m;
}
static void map_jungle(void) {
    g_theme = (Theme){ 0x8C7A52, 0x5FA6C8, 0xB9D9B4, M_SAND, 0.35f, 0.8f, 0.3f, {0.6f, 0.56f, 0.4f}, {0.46f, 0.58f, 0.5f}, 35, 150, 0.4f, 0.74f };
    const uint32_t soil = 0x6E5238, grass = 0x4C8C3A, wood = 0xA8784A, dark = 0x6E4A30, leaf = 0xB59A52, rope = 0x8A6B45, stone = 0x8A8F7A;
    Mat(M_WOOD); Perimeter(32, 44, G + 6, 0x3F5E32, 0x2F4A26);
    sym = 0;
    Land(-32, 7, 32, 44, soil, grass, M_GRASS);
    Land(-32, -44, 32, -7, soil, grass, M_GRASS);
    Pool(-32, -7, 32, 7, 2.0f);
    /* река: выходы и переправы в разных местах */
    Mat(M_STONE); Stairs(-27, 2, -23, 7, 0, G, UP_PY, stone); Stairs(23, 2, 27, 7, 0, G, UP_PY, stone);
    Stairs(-12, -7, -8, -2, 0, G, UP_NY, stone); Stairs(27, -7, 31, -2, 0, G, UP_NY, stone);
    Mat(M_WOOD);
    Deck(14, -7, 17, 7, G, dark); Deck(-21, -7, -19, 7, G, dark); Deck(-2, -7, 2, 7, G, wood);
    Post(-1.5f, 3, 0, G - 0.5f, dark); Post(1.5f, -3, 0, G - 0.5f, dark); Post(15.5f, 3, 0, G - 0.5f, dark); Post(-20, -3, 0, G - 0.5f, dark);

    /* === сторона синих: два дома на сваях === */
    Deck(-26, 12, -14, 22, 6, wood);
    Post(-25.75f, 12.25f, G, 5.5f, dark); Post(-14.25f, 12.25f, G, 5.5f, dark); Post(-20, 12.25f, G, 5.5f, dark); Post(-14.25f, 21.75f, G, 5.5f, dark);
    Stairs(-26, 22, -22, 29, G, 6, UP_NY, wood);
    Rail(-22, 21.75f, -14, 22, 6, rope); Rail(-26, 12, -14, 12.25f, 6, rope); Rail(-26, 12.25f, -25.75f, 22, 6, rope);
    Rail(-14.25f, 12.25f, -14, 18.5f, 6, rope);
    Stairs(-20, 12.25f, -14.25f, 15, 6, 9.5f, UP_NX, wood);
    Deck(-26, 12, -20, 18, 9.5f, wood);
    Rail(-26, 12, -20, 12.25f, 9.5f, rope); Rail(-26, 12.25f, -25.75f, 18, 9.5f, rope); Rail(-26, 17.75f, -20, 18, 9.5f, rope);
    Post(-25.75f, 17.75f, 6, 9, dark); Post(-20.25f, 12.5f, 6, 9, dark);
    Deck(14, 18, 26, 28, 6, wood);
    Post(14.25f, 18.25f, G, 5.5f, dark); Post(25.75f, 18.25f, G, 5.5f, dark); Post(14.25f, 27.75f, G, 5.5f, dark); Post(25.75f, 27.75f, G, 5.5f, dark);
    Stairs(19, 28, 23, 35, G, 6, UP_NY, wood);
    Rail(14, 27.75f, 19, 28, 6, rope); Rail(23, 27.75f, 26, 28, 6, rope); Rail(14, 18, 26, 18.25f, 6, rope); Rail(25.75f, 18.25f, 26, 27.75f, 6, rope);
    Rail(14, 21.5f, 14.25f, 23, 6, rope); Rail(14, 26, 14.25f, 27.75f, 6, rope);
    B(18, 20, 18.5f, 20.5f, 6, 9, leaf); B(18, 22.5f, 18.5f, 25.5f, 6, 9, leaf); B(18, 20.5f, 18.5f, 22.5f, 8.25f, 9, leaf);
    B(18.5f, 20, 21, 20.5f, 6, 9, leaf); B(23, 20, 25, 20.5f, 6, 9, leaf); B(21, 20, 23, 20.5f, 8.25f, 9, leaf);
    B(24.5f, 20.5f, 25, 25, 6, 7.25f, leaf); B(24.5f, 20.5f, 25, 25, 8.25f, 9, leaf);
    B(18.5f, 25, 25, 25.5f, 6, 7.25f, leaf); B(18.5f, 25, 25, 25.5f, 8.25f, 9, leaf); B(24.5f, 25, 25, 25.5f, 7.25f, 8.25f, leaf);
    Deck(18, 20, 25, 25.5f, 9.5f, 0x8C6A3A);
    Stairs(14, 23, 18, 26, 6, 9.5f, UP_PX, wood);
    Deck(-14, 18.5f, 14, 21.5f, 6, wood);
    Rail(-14, 18.5f, -1.5f, 18.75f, 6, rope); Rail(1.5f, 18.5f, 14, 18.75f, 6, rope); Rail(-14, 21.25f, 14, 21.5f, 6, rope);
    Post(-7, 18.75f, G, 5.5f, dark); Post(7, 21.25f, G, 5.5f, dark);

    /* === сторона красных: каменная вышка и длинный дом с крышей === */
    Mat(M_STONE);
    Deck(-26, -26, -14, -16, 6, stone);
    B(-26, -26, -24.5f, -24.5f, G, 5.5f, stone); B(-15.5f, -26, -14, -24.5f, G, 5.5f, stone);
    B(-26, -17.5f, -24.5f, -16, G, 5.5f, stone); B(-15.5f, -17.5f, -14, -16, G, 5.5f, stone);
    Stairs(-24, -16, -20, -9, G, 6, UP_NY, stone);
    Stairs(-20, -26, -14, -23, 6, 9.5f, UP_NX, stone);
    Deck(-26, -26, -20, -20, 9.5f, stone);
    Rail(-26, -26, -20, -25.75f, 9.5f, 0x6E7662); Rail(-26, -25.75f, -25.75f, -20, 9.5f, 0x6E7662); Rail(-26, -20.25f, -20, -20, 9.5f, 0x6E7662);
    Post(-25.75f, -25.75f, 6, 9, stone);
    Mat(M_WOOD);
    Deck(4, -30, 24, -20, 6, wood);
    Post(4.25f, -29.75f, G, 5.5f, dark); Post(23.75f, -29.75f, G, 5.5f, dark); Post(4.25f, -20.25f, G, 5.5f, dark); Post(23.75f, -20.25f, G, 5.5f, dark); Post(14, -25, G, 5.5f, dark);
    Stairs(24, -28, 31, -24, G, 6, UP_NX, wood);
    B(4, -30, 4.5f, -24, 6, 9, leaf); B(4, -21, 4.5f, -20, 6, 9, leaf); B(4, -24, 4.5f, -21, 8.25f, 9, leaf);
    B(13.5f, -30, 14, -26, 6, 9, leaf); B(13.5f, -23, 14, -20, 6, 9, leaf); B(13.5f, -26, 14, -23, 8.25f, 9, leaf);
    B(4.5f, -30, 7, -29.5f, 6, 9, leaf); B(9, -30, 13.5f, -29.5f, 6, 9, leaf); B(7, -30, 9, -29.5f, 6, 7.25f, leaf); B(7, -30, 9, -29.5f, 8.25f, 9, leaf);
    B(4.5f, -20.5f, 9, -20, 6, 9, leaf); B(11, -20.5f, 13.5f, -20, 6, 9, leaf); B(9, -20.5f, 11, -20, 8.25f, 9, leaf);
    Deck(4, -30, 14, -20, 9.5f, 0x7C5A32);
    Stairs(14, -30, 20, -27, 6, 9.5f, UP_NX, wood);
    Deck(-14, -24, 4, -21, 6, wood);
    Rail(-14, -24, 4, -23.75f, 6, rope); Rail(-14, -21.25f, -1.5f, -21, 6, rope); Rail(1.5f, -21.25f, 4, -21, 6, rope);
    Post(-6, -23.75f, G, 5.5f, dark);

    /* мост над рекой связывает вторые этажи обеих сторон */
    Deck(-1.5f, -21, 1.5f, 18.5f, 6, wood); Rail(-1.5f, -21, -1.25f, 18.5f, 6, rope); Rail(1.25f, -21, 1.5f, 18.5f, 6, rope);
    Post(-1.25f, -8, 0, 5.5f, dark); Post(1.25f, 8, 0, 5.5f, dark);

    JTree(-30, 31); JTree(30, 12); JTree(-30, 9); JTree(29, 39); JTree(-19, 37); JTree(10, 11); JTree(-8, 29); JTree(9, 33);
    JTree(-29, -35); JTree(29, -13); JTree(-8, -13); JTree(19, -37); JTree(-16, -36); JTree(10, -13); JTree(29, -34);
    Bush(-10, 14); Bush(6, 25); Bush(-15, 33); Bush(17, 10); Bush(28, 25); Bush(-28, 18); Bush(-4, 34); Bush(14, 39);
    Bush(-11, -30); Bush(21, -15); Bush(-28, -13); Bush(3, -34); Bush(-20, -31); Bush(26, -20);
    Mat(M_STONE); B(-6, 11, -2, 13, G, G + 1.25f, 0x7D8574); B(3, 16, 6, 18, G, G + 1.5f, 0x717A68); B(20, 14, 23, 16, G, G + 1.25f, 0x7D8574);
    B(12, -18, 15, -15, G, G + 1.75f, 0x717A68); B(-5, -17, -3, -11, G, G + 1.25f, 0x7D8574); B(-3, -34, 1, -32, G, G + 1.5f, 0x717A68);
    Mat(M_WOOD); B(-13, 25, -8, 26, G, G + 0.75f, dark); B(4, 29, 5, 34, G, G + 0.75f, dark);
    B(16, -34, 22, -33, G, G + 0.75f, dark); B(-12, -20, -11, -15, G, G + 0.75f, dark);
    Crate(12, 24, G, 1.5f); Crate(-22, 32, G, 1.75f); Crate(-18, 16, G, 1.5f); Crate(21, 22, G, 1.5f); Crate(0, 26, G, 1.5f);
    Crate(18, -23, G, 1.75f); Crate(-9, -27, G, 1.5f); Crate(26, -37, G, 2.0f); Crate(-22, -12, G, 1.5f);
    AddOne(-23, 15, 9.75f, ITEM_AMMO); AddOne(22, 23, 7, ITEM_HEALTH); AddOne(-20, 20, 3, ITEM_HEALTH); AddOne(25, 4, 0.5f, ITEM_AMMO);
    AddOne(-23, -23, 9.75f, ITEM_HEALTH); AddOne(9, -25, 7, ITEM_AMMO); AddOne(18, -18, 3, ITEM_HEALTH); AddOne(-25, -4, 0.5f, ITEM_AMMO);
    g_flag[0] = At(0, 38, G + 0.5f); g_flag[1] = At(8, -39, G + 0.5f);
    g_point[0] = At(-20, 14, G + 0.5f); g_point[1] = At(0, 0, G + 0.5f); g_point[2] = At(19, -12, G + 0.5f);
    Spawns(0, 42, 2, -40, 2.6f, G + 0.5f);
}

/* ====================== 7. ПЕЩЕРА ====================== */
static void Spike(float x, float y, float z0, float h, int down, uint32_t c) {
    for (int i = 0; i < 3; i++) {
        float r = 0.9f - 0.3f * i, a = h * i / 3.0f, b = h * (i + 1) / 3.0f;
        if (down) B(x - r, y - r, x + r, y + r, z0 - b, z0 - a, c);
        else B(x - r, y - r, x + r, y + r, z0 + a, z0 + b, c);
    }
}
static void Crystal(float x, float y, float z, uint32_t c) {
    int m = cur; Mat(M_FLAT);
    B(x - 0.25f, y - 0.25f, x + 0.25f, y + 0.25f, z, z + 1.5f, c);
    B(x + 0.25f, y - 0.25f, x + 0.75f, y + 0.25f, z, z + 0.75f, c);
    B(x - 0.5f, y + 0.25f, x, y + 0.75f, z, z + 1.0f, c);
    AddLamp(x, y, z + 2.0f, 13, c);
    cur = m;
}
static void map_cavern(void) {
    g_theme = (Theme){ 0x3A3542, 0x0B0A12, 0x171320, M_STONE, 0.2f, 0.95f, 0.1f, {0, 0, 0}, {0.6f, 0.56f, 0.68f}, 30, 130, 0, 0.9f };
    const uint32_t rock = 0x5A5260, rock2 = 0x4A4352, ledge = 0x716678, wood = 0x8C6440, rope = 0x6B5238;
    Mat(M_STONE); Perimeter(30, 42, 14, rock2, rock);
    sym = 0; B(-32, -44, 32, 44, 14, 15, rock2); Pool(-14, -10, 14, 10, 2.0f); B(-4, -3, 4, 3, 0, G, ledge);
    Land(-30, 10, 30, 42, rock2, rock, M_STONE); Land(-30, -42, 30, -10, rock2, rock, M_STONE);
    Land(14, -10, 30, 10, rock2, rock, M_STONE); Land(-30, -10, -14, 10, rock2, rock, M_STONE);
    Mat(M_STONE); Stairs(-12, 5, -7, 10, 0, G, UP_PY, ledge); Stairs(5, -10, 10, -5, 0, G, UP_NY, ledge);
    Deck(-1.5f, 3, 1.5f, 10, G, wood); Deck(-1.5f, -10, 1.5f, -3, G, wood);
    /* карнизы второго этажа: левый узкий и длинный, правый широкий и смещён к красным */
    Deck(-30, -32, -24, 32, 6, ledge); Deck(22, -36, 30, 24, 6, ledge);
    for (int y = -28; y <= 28; y += 8) B(-30, (float)y, -28, y + 1.0f, 3.5f, 5.5f, rock2);
    for (int y = -32; y <= 20; y += 13) B(27, (float)y, 30, y + 1.5f, 3.5f, 5.5f, rock2);
    Stairs(-24, 20, -18, 23, G, 6, UP_NX, ledge); Stairs(-30, 32, -26, 39, G, 6, UP_NY, ledge);
    Stairs(16, 4, 22, 7, G, 6, UP_PX, ledge); Stairs(24, 24, 28, 31, G, 6, UP_NY, ledge); Stairs(16, -34, 22, -31, G, 6, UP_PX, ledge);
    /* два подвесных моста на тросах */
    Mat(M_WOOD);
    Deck(-24, 14, 22, 17, 6, wood); Rail(-24, 14, 22, 14.25f, 6, rope); Rail(-24, 16.75f, 22, 17, 6, rope);
    Deck(-24, -26, 22, -23, 6, wood); Rail(-24, -26, 22, -25.75f, 6, rope); Rail(-24, -23.25f, 22, -23, 6, rope);
    for (int x = -18; x <= 18; x += 9) {
        B((float)x, 14, x + 0.25f, 14.25f, 7, 14, rope); B((float)x, 16.75f, x + 0.25f, 17, 7, 14, rope);
        B((float)x, -26, x + 0.25f, -25.75f, 7, 14, rope); B((float)x, -23.25f, x + 0.25f, -23, 7, 14, rope);
    }
    /* третий этаж: полки и верхний мост над озером; лестницы на него с разных концов */
    Mat(M_STONE); Deck(-30, -8, -27, 8, 9.5f, ledge); Stairs(-30, 8, -27, 15, 6, 9.5f, UP_NY, ledge);
    Deck(27, -8, 30, 8, 9.5f, ledge); Stairs(27, -15, 30, -8, 6, 9.5f, UP_PY, ledge);
    Mat(M_WOOD);
    Deck(-27, -1.5f, 27, 1.5f, 9.5f, wood); Rail(-27, -1.5f, 27, -1.25f, 9.5f, rope); Rail(-27, 1.25f, 27, 1.5f, 9.5f, rope);
    for (int x = -18; x <= 18; x += 9) { B((float)x, -1.5f, x + 0.25f, -1.25f, 10.5f, 14, rope); B((float)x, 1.25f, x + 0.25f, 1.5f, 10.5f, 14, rope); }
    /* колонны, сталагмиты, сталактиты: у каждой стороны свои */
    Mat(M_STONE);
    B(-13.5f, 22.5f, -10.5f, 25.5f, G, 14, rock); B(10.5f, 25, 13.5f, 28, G, 14, rock);
    B(-14, 22, -10, 26, G, G + 1.0f, rock2); B(10, 24.5f, 14, 28.5f, G, G + 1.0f, rock2);
    B(-18, -33, -13, -29, G, 14, rock); B(7, -20, 10, -17, G, 14, rock);
    B(-19, -34, -12, -28, G, G + 0.75f, rock2); B(6, -21, 11, -16, G, G + 1.0f, rock2);
    Spike(-5, 20, G, 2.6f, 0, ledge); Spike(7, 13, G, 1.8f, 0, ledge); Spike(18, 33, G, 3.0f, 0, ledge); Spike(-19, 34, G, 2.2f, 0, ledge);
    Spike(20, 12, G, 2.4f, 0, ledge); Spike(-20, 8, G, 2.0f, 0, ledge); Spike(2, 31, G, 1.6f, 0, ledge);
    Spike(-6, -15, G, 2.2f, 0, ledge); Spike(17, -28, G, 2.8f, 0, ledge); Spike(3, -30, G, 1.8f, 0, ledge); Spike(-20, -14, G, 3.0f, 0, ledge); Spike(13, -38, G, 2.0f, 0, ledge);
    Spike(-8, 5, 14, 3.5f, 1, rock); Spike(9, 9, 14, 2.5f, 1, rock); Spike(16, 20, 14, 4.0f, 1, rock); Spike(-17, 28, 14, 3.0f, 1, rock);
    Spike(4, 24, 14, 2.0f, 1, rock); Spike(-3, 36, 14, 3.0f, 1, rock); Spike(22, 36, 14, 4.0f, 1, rock);
    Spike(12, -7, 14, 3.0f, 1, rock); Spike(-11, -19, 14, 4.0f, 1, rock); Spike(1, -34, 14, 2.5f, 1, rock); Spike(18, -15, 14, 3.5f, 1, rock); Spike(-22, -37, 14, 3.0f, 1, rock);
    Mat(M_STONE); B(-5, 29, 1, 30.5f, G, G + 1.25f, rock2); B(14, 14, 16, 18, G, G + 1.5f, rock2);
    B(-12, -14, -8, -12.5f, G, G + 1.5f, rock2); B(-1, -22, 1, -17, G, G + 1.25f, rock2); B(12, -31, 15, -29.5f, G, G + 1.25f, rock2);
    Crate(-16, 19, G, 1.5f); Crate(6, 34, G, 1.75f); Crate(21, 27, G, 1.5f);
    Crate(-22, -20, G, 1.75f); Crate(4, -13, G, 1.5f); Crate(24, -28, G, 2.0f);
    /* светящиеся кристаллы */
    Crystal(-21, 14, G, 0x40E8FF); Crystal(22, 35, G, 0xC060FF); Crystal(-9, 33, G, 0x60FF90); Crystal(17, 10, G, 0xFF9A40);
    Crystal(-27, -2, 6, 0xC060FF); Crystal(-2.5f, 1.5f, G, 0x40E8FF);
    Crystal(20, -20, G, 0x60FF90); Crystal(-25, -36, G, 0xFF9A40); Crystal(26, -12, 6, 0x40E8FF); Crystal(-6, -28, G, 0xC060FF);
    AddLamp(0, 16, 9, 12, 0xFFB060); AddLamp(0, 34, 7, 16, 0xFFC890); AddLamp(-22, 27, 9, 13, 0x6080FF);
    AddLamp(-4, -36, 7, 16, 0xFF8870); AddLamp(0, -24, 9, 12, 0xFFB060); AddLamp(24, 16, 10, 13, 0x6080FF);
    AddOne(-27, 0, 7, ITEM_HEALTH); AddOne(-27, 26, 7, ITEM_AMMO); AddOne(8, 20, 3, ITEM_HEALTH); AddOne(12, 2, 0.5f, ITEM_AMMO);
    AddOne(26, -18, 7, ITEM_AMMO); AddOne(25, -2, 7, ITEM_HEALTH); AddOne(-9, -23, 3, ITEM_HEALTH); AddOne(-10, -3, 0.5f, ITEM_AMMO);
    g_flag[0] = At(0, 37, G + 0.5f); g_flag[1] = At(-6, -37, G + 0.5f);
    g_point[0] = At(-18, 12, G + 0.5f); g_point[1] = At(0, 0, G + 0.5f); g_point[2] = At(19, -12, G + 0.5f);
    Spawns(0, 39.5f, -5, -39.5f, 2.2f, G + 0.5f);
}

/* ====================== 8. ЗАТОПЛЕННЫЙ ХРАМ ====================== */
static void map_temple(void) {
    g_theme = (Theme){ 0xA89A74, 0x4C86C8, 0xF2D9A6, M_SAND, -0.5f, 0.65f, 0.4f, {0.72f, 0.56f, 0.36f}, {0.5f, 0.54f, 0.66f}, 50, 180, 0.35f, 0.8f };
    const uint32_t stone = 0xC2AE82, stone2 = 0xA8946C, moss = 0x8A9660, gold = 0xE0B040, soil = 0x8A7450, sand = 0xC8B488;
    Mat(M_STONE); Perimeter(34, 40, G + 7, stone2, moss);
    sym = 0;
    Land(-34, 16, 34, 40, soil, sand, M_SAND);
    Land(16, -16, 34, 16, soil, sand, M_SAND); Land(-34, -16, -16, 16, soil, sand, M_SAND);
    /* у красных - ещё и затопленный бассейн */
    Land(-34, -22, 34, -16, soil, sand, M_SAND); Land(-34, -30, 6, -22, soil, sand, M_SAND);
    Land(18, -30, 34, -22, soil, sand, M_SAND); Land(-34, -40, 34, -30, soil, sand, M_SAND);
    Pool(6, -30, 18, -22, 2.0f); Pool(-16, 10, 16, 16, 2.0f); Pool(-16, -16, 16, -10, 2.0f);
    Pool(10, -10, 16, 10, 2.0f); Pool(-16, -10, -10, 10, 2.0f);
    Mat(M_STONE);
    B(-10, -10, 10, 10, 0, G, stone);
    Deck(-2, 10, 2, 16, G, stone2); Deck(-7, -16, -4, -10, G, stone2);
    Stairs(-14, 11, -10, 16, 0, G, UP_PY, stone2); Stairs(10, -16, 14, -11, 0, G, UP_NY, stone2); Stairs(6, -28, 11, -24, 0, G, UP_NX, stone2);
    /* зал внутри пирамиды: входы на разных местах */
    B(-7, 6, -1.5f, 7, G, 5.5f, stone); B(1.5f, 6, 7, 7, G, 5.5f, stone); B(-1.5f, 6, 1.5f, 7, 5, 5.5f, stone2);
    B(-7, -7, -5, -6, G, 5.5f, stone); B(-2, -7, 7, -6, G, 5.5f, stone); B(-5, -7, -2, -6, 5, 5.5f, stone2);
    B(6, -6, 7, -1.5f, G, 5.5f, stone); B(6, 1.5f, 7, 6, G, 5.5f, stone); B(6, -1.5f, 7, 1.5f, 5, 5.5f, stone2);
    B(-7, -6, -6, 1, G, 5.5f, stone); B(-7, 4, -6, 6, G, 5.5f, stone); B(-7, 1, -6, 4, 5, 5.5f, stone2);
    Deck(-8, -7, 8, 7, 6, stone2);
    Stairs(2, 7, 8, 9, G, 6, UP_PX, stone); Stairs(1, -9, 7, -7, G, 6, UP_PX, stone);
    /* второй и третий ярусы */
    Deck(-4, -4, 4, 4, 9.5f, stone);
    B(3, 3, 4, 4, 6, 9, moss); B(-4, 3, -3, 4, 6, 9, moss); B(3, -4, 4, -3, 6, 9, moss); B(-4, -4, -3, -3, 6, 9, moss);
    Stairs(4, -3, 6, 4, 6, 9.5f, UP_PY, stone2); Stairs(-3, -6, 4, -4, 6, 9.5f, UP_PX, stone2);
    B(-4, 3.5f, -1, 4, 9.5f, 10.5f, moss); B(1, 3.5f, 4, 4, 9.5f, 10.5f, moss); B(-4, -4, -3.5f, 1, 9.5f, 10.5f, moss);
    B(2.5f, 2.5f, 3.25f, 3.25f, 9.5f, 12, stone2); B(-3.25f, 2.5f, -2.5f, 3.25f, 9.5f, 12, stone2);
    B(2.5f, -3.25f, 3.25f, -2.5f, 9.5f, 12, stone2); B(-3.25f, -3.25f, -2.5f, -2.5f, 9.5f, 12, stone2);
    B(-4, -4, 4, 4, 12, 12.5f, gold); B(-2, -2, 2, 2, 12.5f, 13.25f, gold);

    /* === восток: акведук к квадратной башне === */
    Deck(8, -1.5f, 22, 1.5f, 6, stone2);
    B(12.5f, -1.5f, 13.5f, -0.5f, 0, 5.5f, stone); B(18, -1.5f, 19, -0.5f, G, 5.5f, stone);
    Deck(22, -5, 30, 5, 6, stone);
    B(22, -5, 23, -4, G, 5.5f, stone2); B(29, -5, 30, -4, G, 5.5f, stone2); B(22, 4, 23, 5, G, 5.5f, stone2); B(29, 4, 30, 5, G, 5.5f, stone2);
    Rail(29.75f, -5, 30, 5, 6, moss); Rail(22, -5, 30, -4.75f, 6, moss);
    Stairs(24, 5, 28, 12, G, 6, UP_NY, stone);
    Post(22.5f, -4.5f, 6, 9, stone2); Post(29.5f, -4.5f, 6, 9, stone2); Post(22.5f, 4.5f, 6, 9, stone2); Post(29.5f, 4.5f, 6, 9, stone2);
    B(22, -5, 30, 5, 9, 9.5f, moss);
    /* === запад: другая башня и терраса красных, соединённые переходом === */
    Deck(-18, -8, -8, -5, 6, stone2); B(-13, -8, -12, -7, 0, 5.5f, stone);
    Deck(-28, -12, -18, -2, 6, stone);
    B(-28, -12, -27, -11, G, 5.5f, stone2); B(-19, -12, -18, -11, G, 5.5f, stone2); B(-28, -3, -27, -2, G, 5.5f, stone2); B(-19, -3, -18, -2, G, 5.5f, stone2);
    Stairs(-26, -2, -22, 5, G, 6, UP_NY, stone);
    Rail(-28, -12, -27.75f, -2, 6, moss);
    Deck(-23, -24, -20, -12, 6, stone2); B(-22, -18, -21, -17, G, 5.5f, stone);
    Deck(-24, -30, -12, -24, 6, stone);
    B(-24, -30, -23, -29, G, 5.5f, stone2); B(-13, -30, -12, -29, G, 5.5f, stone2); B(-24, -25, -23, -24, G, 5.5f, stone2); B(-13, -25, -12, -24, G, 5.5f, stone2);
    Stairs(-31, -28, -24, -25, G, 6, UP_PX, stone);
    Rail(-24, -30, -12, -29.75f, 6, moss);
    /* === ворота перед базой синих с боевым ходом === */
    B(-16, 26, -3, 28, G, 5.5f, stone); B(3, 26, 16, 28, G, 5.5f, stone);
    Deck(-16, 25, 16, 29, 6, stone2);
    Stairs(-23, 25, -16, 29, G, 6, UP_PX, stone);
    for (int x = -15; x <= 13; x += 4) B((float)x, 25, x + 1.5f, 25.5f, 6, 7.25f, moss);
    /* колоннада у красных */
    for (int x = -6; x <= 2; x += 4) B((float)x, -27, x + 1.0f, -26, G, G + 4, stone2);
    B(21, -26, 28, -24.5f, G, G + 2.5f, stone);
    Palm(-31, 37); Palm(31, 37); Palm(-30, 19); Palm(31, -36); Palm(30, -19);
    Crate(-9, 20, G, 1.75f); Crate(11, 22, G, 1.5f); Crate(20, 32, G, 2.0f); Crate(-22, 34, G, 1.5f); Crate(-27, 8, G, 1.75f);
    Crate(2, -20, G, 1.75f); Crate(-9, -23, G, 1.5f); Crate(27, -14, G, 2.0f); Crate(14, -34, G, 1.5f);
    B(-6, 33, -2, 34, G, G + 1.25f, stone2); B(4, 19, 8, 20, G, G + 1.25f, stone2); B(-16, -33, -11, -32, G, G + 1.25f, stone2);
    Crate(0, 0, G, 1.25f);
    AddLamp(-5, 4, 5, 8, 0xFF9030); AddLamp(4, -4, 5, 8, 0xFF9030);
    AddOne(-3, 3, 3, ITEM_HEALTH); AddOne(26, 0, 7, ITEM_AMMO); AddOne(0, 2.5f, 10, ITEM_AMMO); AddOne(-28, 27, 3, ITEM_HEALTH);
    AddOne(3, -3, 3, ITEM_AMMO); AddOne(-23, -7, 7, ITEM_HEALTH); AddOne(-18, -27, 7, ITEM_AMMO); AddOne(12, -26, 0.5f, ITEM_HEALTH);
    g_flag[0] = At(0, 34, G + 0.5f); g_flag[1] = At(-2, -35, G + 0.5f);
    g_point[0] = At(-24, 18, G + 0.5f); g_point[1] = At(0, 0, G + 0.5f); g_point[2] = At(24, -18, G + 0.5f);
    Spawns(0, 37.5f, -4, -37.5f, 2.5f, G + 0.5f);
}
#undef G

void load_small_map(int i) {
    static void (*const MAPS[NUM_SMALL])(void) = { map_sandstorm, map_suburbia, map_forts, map_dockyard, map_icepost, map_jungle, map_cavern, map_temple };
    static const float BASE[NUM_SMALL] = {0, 0, 3, 0, 0, 2.5f, 2.5f, 2.5f};
    sym = 1; cur = M_PLASTER; g_base = BASE[i];
    (void)Pad;
    MAPS[i]();
}
