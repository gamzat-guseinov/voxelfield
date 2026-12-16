/* Восемь больших несимметричных карт.
 * Каждая карта - это две разные базы, три особых постройки (точки A, B, C),
 * а всё остальное пространство нарезано на тесные кварталы с улицами.
 * Случайность с постоянным зерном: карта всегда одна и та же. */
#include "map.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

Box g_boxes[MAX_BOXES];
int g_box_count;
SpawnPt g_spawns[MAX_SPAWNS];
int g_spawn_count;
float g_spawn_x, g_spawn_y, g_spawn_z, g_half_x, g_half_y, g_base;
Theme g_theme;
MapPt g_flag[2], g_point[3];
JumpPad g_pads[MAX_PADS];
Item g_items[MAX_ITEMS];
int g_pad_count, g_item_count;
Water g_water[MAX_WATER];
Lamp g_lamps[MAX_LAMPS];
int g_water_count, g_lamp_count;
float water_level(float x, float z) {
    for (int i = 0; i < g_water_count; i++)
        if (x >= g_water[i].x0 && x <= g_water[i].x1 && z >= g_water[i].z0 && z <= g_water[i].z1) return g_water[i].y;
    return -100;
}

const char *g_map_names[NUM_MAPS] = {
    "SANDSTORM", "SUBURBIA", "TWIN FORTS", "DOCKYARD", "ICEPOST", "JUNGLE", "CAVERN", "TEMPLE",
    "SANDSTORM", "SUBURBIA", "TWIN FORTS", "BUILD SITE", "ICEPOST", "JUNGLE", "CAVERN", "TEMPLE" };
const char *g_map_desc[NUM_MAPS] = {
    "DESERT TOWN: THREE LANES - TUNNEL - ROOF AND ARCHED MIDDLE",
    "SMALL YARDS: TWO HOUSES WITH SECOND FLOOR AND A STREET",
    "TWO FORTS OVER A RIVER WITH A COVERED BRIDGE",
    "CONTAINER YARD: TIGHT CORNERS AND A CENTRAL CATWALK",
    "SNOW VILLAGE: CABINS - PINES AND A WATCHTOWER",
    "THREE FLOORS: TREE HOUSES - ROPE BRIDGES AND A RIVER",
    "DEEP CAVE: HANGING PATHS OVER AN UNDERGROUND LAKE",
    "SUNKEN TEMPLE: PYRAMID TIERS - MOAT AND AQUEDUCTS",
    "HUGE DESERT TOWN: ALLEYS - TUNNELS - ROOFTOP BRIDGES",
    "SUBURB: HOUSES - DINER - GAS STATION AND WATER TOWER",
    "TWO CASTLES - VILLAGE - WATERMILL AND THREE BRIDGES",
    "CONSTRUCTION: TOWER CRANES - PIT - CONCRETE FRAMES",
    "BIG SNOW VILLAGE: CHURCH - TAVERN - SAWMILL - POND",
    "GIANT TREES - TREE VILLAGE - RIVER AND RUINS",
    "UNDERGROUND MINE: LAKE - PILLARS AND HANGING PATHS",
    "LOST CITY: PYRAMID - MOAT - COLONNADES AND AQUEDUCT" };

#define BLUE_T 0x4A78B5u
#define RED_T  0xB5524Au
#define FL 3.5f                     /* высота этажа */

/* ---------- случайные числа карты ---------- */
static uint32_t rs;
static float rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float)(rs & 0xFFFFFF) / 16777216.0f; }
static float rf(float a, float b) { return a + (b - a) * rnd(); }
static int ri(int a, int b) { return a + (int)(rnd() * (float)(b - a + 1)); }
static int chance(float p) { return rnd() < p; }

/* ---------- стиль карты ---------- */
enum { MOD_HOUSE, MOD_HALL, MOD_YARD, MOD_DECK, MOD_BLOCK, MOD_MAZE, MOD_GROVE, MOD_COUNT };
enum { PLANT_NONE, PLANT_PALM, PLANT_TREE, PLANT_PINE, PLANT_SPIKE };
typedef struct {
    float w, d;                     /* размеры игровой зоны */
    float h0;                       /* высота суши (для карт с водой) */
    uint32_t wall[3], trim, floor, land, deck, crate_wall;
    int wmat, fmat, lmat, dmat;
    int plant, dark;
    int weight[MOD_COUNT];
    float bridge_p;
} Style;
static Style S;
static float H0;

/* ---------- базовые кирпичики ---------- */
static int cur = M_PLASTER;
/* прямоугольник на плане (x0,y0)-(x1,y1) высотой от z0 до z1 */
static void B(float x0, float y0, float x1, float y1, float z0, float z1, uint32_t c) {
    if (g_box_count < MAX_BOXES && x1 > x0 && y1 > y0 && z1 > z0) g_boxes[g_box_count++] = (Box){ x0, z0, y0, x1, z1, y1, c, cur };
}
static void Mat(int m) { cur = m; }

enum { UP_PX, UP_NX, UP_PY, UP_NY };          /* в какую сторону поднимается лестница */
static void Stairs(float x0, float y0, float x1, float y1, float z0, float z1, int dir, uint32_t c) {
    int n = (int)ceilf((z1 - z0) / 0.5f - 0.01f);
    float len = dir <= UP_NX ? x1 - x0 : y1 - y0, run = len / n, h = (z1 - z0) / n;
    for (int i = 0; i < n; i++) {
        float top = z0 + h * (i + 1);
        if (dir == UP_PX) B(x0 + i * run, y0, x0 + (i + 1) * run, y1, z0, top, c);
        else if (dir == UP_NX) B(x1 - (i + 1) * run, y0, x1 - i * run, y1, z0, top, c);
        else if (dir == UP_PY) B(x0, y0 + i * run, x1, y0 + (i + 1) * run, z0, top, c);
        else B(x0, y1 - (i + 1) * run, x1, y1 - i * run, z0, top, c);
    }
}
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
static void AddLamp(float x, float y, float z, float radius, uint32_t col) {
    if (g_lamp_count < MAX_LAMPS)
        g_lamps[g_lamp_count++] = (Lamp){ x, z, y, radius, ((col >> 16) & 255) / 255.0f, ((col >> 8) & 255) / 255.0f, (col & 255) / 255.0f };
}
static void Crystal(float x, float y, float z) {
    static const uint32_t C[4] = {0x40E8FF, 0xC060FF, 0x60FF90, 0xFF9A40};
    int m = cur; Mat(M_FLAT); uint32_t c = C[ri(0, 3)];
    B(x - 0.25f, y - 0.25f, x + 0.25f, y + 0.25f, z, z + 1.5f, c);
    B(x + 0.25f, y - 0.25f, x + 0.75f, y + 0.25f, z, z + 0.75f, c);
    AddLamp(x, y, z + 2.0f, 14, c);
    cur = m;
}
static void Plant(float x, float y, float z) {
    int m = cur;
    switch (S.plant) {
    case PLANT_PALM:
        Mat(M_WOOD); B(x - 0.3f, y - 0.3f, x + 0.3f, y + 0.3f, z, z + 5, 0x9C7A4C);
        Mat(M_GRASS);
        B(x - 2.0f, y - 0.35f, x + 2.0f, y + 0.35f, z + 4.8f, z + 5.1f, 0x5E9440);
        B(x - 0.35f, y - 2.0f, x + 0.35f, y + 2.0f, z + 4.9f, z + 5.2f, 0x4F8236);
        B(x - 1.0f, y - 1.0f, x + 1.0f, y + 1.0f, z + 5.1f, z + 5.5f, 0x6AA548);
        break;
    case PLANT_TREE: case PLANT_PINE: {
        int snowy = S.plant == PLANT_PINE;
        Mat(M_WOOD); B(x - 0.35f, y - 0.35f, x + 0.35f, y + 0.35f, z, z + 2.4f, 0x6E4E32);
        for (int i = 0; i < 3; i++) {
            float r = 1.7f - 0.45f * i, h = z + 2.25f + i * 1.0f;
            Mat(M_GRASS); B(x - r, y - r, x + r, y + r, h, h + (snowy ? 0.75f : 1.0f), snowy ? 0x3F6B4C : 0x457A30);
            if (snowy) { Mat(M_SNOW); B(x - r * 0.7f, y - r * 0.7f, x + r * 0.7f, y + r * 0.7f, h + 0.75f, h + 1.0f, 0xEEF4FA); }
        }
        break; }
    case PLANT_SPIKE:
        Mat(M_STONE);
        for (int i = 0; i < 3; i++) { float r = 0.9f - 0.3f * i; B(x - r, y - r, x + r, y + r, z + i * 0.9f, z + (i + 1) * 0.9f, S.trim); }
        break;
    default:
        Mat(M_STONE); B(x - 0.6f, y - 0.6f, x + 0.6f, y + 0.6f, z, z + 3.0f, S.trim);
        B(x - 0.8f, y - 0.8f, x + 0.8f, y + 0.8f, z + 3.0f, z + 3.3f, S.wall[0]);
    }
    cur = m;
}
/* невысокое укрытие: ящики, бочки, обломок стены */
static void Cover(float x, float y, float z) {
    int k = ri(0, 3);
    if (k == 0) { Crate(x, y, z, rf(1.25f, 2.0f)); if (chance(0.3f)) Crate(x + 1.6f, y, z, 1.25f); }
    else if (k == 1) { Barrel(x, y, z, chance(0.5f) ? 0x2E7D4F : 0x9A3B32); if (chance(0.6f)) Barrel(x + 1.1f, y + 0.3f, z, 0x3A6EA5); }
    else {
        int m = cur; Mat(S.wmat);
        if (k == 2) B(x - 1.5f, y - 0.25f, x + 1.5f, y + 0.25f, z, z + 1.25f, S.crate_wall);
        else B(x - 0.25f, y - 1.5f, x + 0.25f, y + 1.5f, z, z + 1.25f, S.crate_wall);
        cur = m;
    }
}

/* ---------- места для предметов ---------- */
static struct { float x, y, z; } spot[900];
static int nspot;
static void Spot(float x, float y, float z) { if (nspot < 900) { spot[nspot].x = x; spot[nspot].y = y; spot[nspot].z = z; nspot++; } }

/* ---------- стены с проёмами ---------- */
typedef struct { float a, b, bot, top; } Hole;       /* вдоль стены a..b, по высоте bot..top */
static void WallSeg(int along_x, float line, float a, float b, float z0, float z1, uint32_t c) {
    if (along_x) B(a, line, b, line + 0.5f, z0, z1, c); else B(line, a, line + 0.5f, b, z0, z1, c);
}
/* стена вдоль оси от a до b толщиной 0.5 (начинается на line), проёмы не должны пересекаться */
static void Wall(int along_x, float line, float a, float b, float z0, float z1, uint32_t c, Hole *h, int n) {
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && h[j].a < h[j-1].a; j--) { Hole t = h[j]; h[j] = h[j-1]; h[j-1] = t; }
    float p = a;
    for (int i = 0; i < n; i++) {
        float ha = fmaxf(h[i].a, p), hb = fminf(h[i].b, b);
        if (hb <= ha) continue;
        WallSeg(along_x, line, p, ha, z0, z1, c);
        WallSeg(along_x, line, ha, hb, z0, h[i].bot, c);
        WallSeg(along_x, line, ha, hb, h[i].top, z1, c);
        p = hb;
    }
    WallSeg(along_x, line, p, b, z0, z1, c);
}

/* ---------- кварталы ---------- */
typedef struct { float x0, y0, x1, y1; } R;
enum { SIDE_W, SIDE_E, SIDE_S, SIDE_N };
typedef struct { R r; int mod, strip; float br_a[4], br_b[4]; int br[4]; } Lot;     /* br: есть мост с этой стороны */
#define MAX_LOTS 600
static Lot lot[MAX_LOTS];
static int nlot;
typedef struct { int along_x; float mid, a, b, w; } Street;
#define MAX_STREETS 700
static Street street[MAX_STREETS];
static int nstreet;

static float wdt(R r) { return r.x1 - r.x0; }
static float hgt(R r) { return r.y1 - r.y0; }

/* где на этой стороне квартала можно пристроить мост на втором этаже */
static int upper_range(const Lot *l, int side, float *a, float *b) {
    R r = l->r;
    if (l->mod == MOD_HOUSE) {
        if (side != SIDE_W && side != SIDE_E) return 0;
        *a = r.y0 + 4; *b = r.y1 - 4;
    } else if (l->mod == MOD_DECK || l->mod == MOD_BLOCK) {
        if (side == l->strip) return 0;
        if (l->strip == SIDE_W) r.x0 += 3;
        else if (l->strip == SIDE_E) r.x1 -= 3;
        else if (l->strip == SIDE_S) r.y0 += 3;
        else r.y1 -= 3;
        if (side <= SIDE_E) { *a = r.y0 + 1; *b = r.y1 - 1; } else { *a = r.x0 + 1; *b = r.x1 - 1; }
    } else return 0;
    return *b - *a >= 3;
}
/* перила по краю площадки с разрывами там, где мосты и лестницы */
static void Parapet(R r, float z, const Lot *l, Hole *extra, int extra_side, int nextra, uint32_t c) {
    for (int side = 0; side < 4; side++) {
        int along = side >= SIDE_S;
        float line = side == SIDE_W ? r.x0 : (side == SIDE_E ? r.x1 - 0.5f : (side == SIDE_S ? r.y0 : r.y1 - 0.5f));
        Hole h[4]; int n = 0;
        if (l && l->br[side]) h[n++] = (Hole){ l->br_a[side], l->br_b[side], z, z + 1.0f };
        if (side == extra_side) for (int i = 0; i < nextra; i++) h[n++] = (Hole){ extra[i].a, extra[i].b, z, z + 1.0f };
        Wall(along, line, along ? r.x0 : r.y0, along ? r.x1 : r.y1, z, z + 0.9f, c, h, n);
    }
}

/* дом: два этажа и крыша, внутри две лестницы */
static void mod_house(const Lot *l) {
    R r = l->r;
    float F = H0 + FL, Rf = H0 + 2 * FL;
    uint32_t c = S.wall[ri(0, 2)];
    Mat(S.wmat);
    /* первый этаж: двери минимум с двух сторон */
    int doors = ri(0, 15) | (chance(0.5f) ? 3 : 12);
    for (int side = 0; side < 4; side++) {
        int along = side >= SIDE_S;
        float line = side == SIDE_W ? r.x0 : (side == SIDE_E ? r.x1 - 0.5f : (side == SIDE_S ? r.y0 : r.y1 - 0.5f));
        float a = along ? r.x0 : r.y0, b = along ? r.x1 : r.y1;
        Hole h[6]; int n = 0;
        if (doors & (1 << side)) {
            float lo = a + 1, hi = b - 4;
            if (side == SIDE_N) lo = r.x0 + 11;            /* там лестница */
            if (side == SIDE_W || side == SIDE_E) hi = b - 7;
            if (hi >= lo) { float p = floorf(rf(lo, hi)); h[n++] = (Hole){ p, p + 3, H0, H0 + 2.75f }; }
        }
        if (side == SIDE_S && n == 0 && wdt(r) > 14) h[n++] = (Hole){ r.x1 - 3, r.x1 - 1.5f, H0 + 1.0f, H0 + 2.25f };
        Wall(along, line, a, b, H0, F, c, h, n);
        /* второй этаж: окна и двери на мосты */
        n = 0;
        if (l->br[side]) h[n++] = (Hole){ l->br_a[side], l->br_b[side], F, F + 2.75f };
        for (float p = a + 2.5f; p + 1.5f < b - 1.5f && n < 6; p += 4.5f) {
            int busy = 0;
            for (int i = 0; i < n; i++) if (p < h[i].b + 0.5f && p + 1.5f > h[i].a - 0.5f) busy = 1;
            if (!busy && chance(0.75f)) h[n++] = (Hole){ p, p + 1.5f, F + 1.0f, F + 2.25f };
        }
        Wall(along, line, a, b, F, Rf, c, h, n);
    }
    /* перекрытия с проёмами над лестницами */
    Mat(S.fmat);
    float sa = r.x0 + 3, sb = r.x0 + 10;
    B(r.x0, r.y0, r.x1, r.y1 - 3.5f, F - 0.25f, F, S.floor);
    B(r.x0, r.y1 - 3.5f, sa, r.y1, F - 0.25f, F, S.floor); B(sb, r.y1 - 3.5f, r.x1, r.y1, F - 0.25f, F, S.floor);
    Stairs(sa, r.y1 - 3.5f, sb, r.y1 - 0.5f, H0, F, UP_PX, S.trim);
    B(r.x0, r.y0 + 3.5f, r.x1, r.y1, Rf - 0.25f, Rf, S.trim);
    B(r.x0, r.y0, sa, r.y0 + 3.5f, Rf - 0.25f, Rf, S.trim); B(sb, r.y0, r.x1, r.y0 + 3.5f, Rf - 0.25f, Rf, S.trim);
    Stairs(sa, r.y0 + 0.5f, sb, r.y0 + 3.5f, F, Rf, UP_NX, S.trim);
    Mat(S.wmat);
    Parapet(r, Rf, NULL, NULL, -1, 0, S.trim);
    /* перегородка внизу с широким проходом */
    if (wdt(r) >= 16) {
        float px = floorf(r.x0 + 11.5f);
        Hole h[1]; float p = floorf(rf(r.y0 + 1, r.y1 - 8)); h[0] = (Hole){ p, p + 3, H0, H0 + 2.75f };
        Wall(0, px, r.y0 + 0.5f, r.y1 - 3.5f, H0, F - 0.25f, c, h, 1);
    }
    if (chance(0.7f)) Crate(r.x1 - 1.5f, r.y0 + 1.5f, H0, 1.5f);
    if (chance(0.6f)) Crate(r.x1 - 2, r.y1 - 2, Rf, 1.5f);
    if (chance(0.5f)) Cover(floorf((r.x0 + r.x1) / 2), floorf((r.y0 + r.y1) / 2), F);
    Spot(r.x0 + 1.5f, r.y0 + 1.5f, H0); Spot(r.x1 - 1.5f, r.y1 - 2.5f, F);
    if (S.dark) { AddLamp((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, H0 + 2.5f, 10, 0xFFB060); }
}

/* склад: высокие стены, помостки вдоль стен, штабеля */
static void mod_hall(const Lot *l) {
    R r = l->r;
    float F = H0 + FL, top = H0 + 6.5f;
    uint32_t c = S.wall[ri(0, 2)];
    Mat(S.wmat);
    int doors = ri(0, 15) | (chance(0.5f) ? 5 : 10);
    for (int side = 0; side < 4; side++) {
        int along = side >= SIDE_S;
        float line = side == SIDE_W ? r.x0 : (side == SIDE_E ? r.x1 - 0.5f : (side == SIDE_S ? r.y0 : r.y1 - 0.5f));
        float a = along ? r.x0 : r.y0, b = along ? r.x1 : r.y1;
        Hole h[1]; int n = 0;
        if ((doors & (1 << side)) && !(side == SIDE_E && hgt(r) < 17)) { float p = floorf(side <= SIDE_E ? a + 1 : rf(a + 4, b - 6));   /* восточную дверь в узком складе заняла бы лестница */ h[n++] = (Hole){ p, p + 4, H0, H0 + 3.0f }; }
        Wall(along, line, a, b, H0, top, c, h, n);
    }
    Mat(M_WOOD);
    B(r.x0, r.y1 - 4, r.x1, r.y1, F - 0.25f, F, S.deck);
    Stairs(r.x1 - 3.5f, r.y1 - 11, r.x1 - 0.5f, r.y1 - 4, H0, F, UP_PY, S.deck);
    B(r.x0, r.y1 - 4, r.x1 - 3.5f, r.y1 - 3.75f, F, F + 0.9f, S.trim);
    Mat(S.fmat);
    for (float x = r.x0 + 3; x < r.x1 - 2; x += 6) B(x, r.y0, x + 0.5f, r.y1, top, top + 0.3f, S.trim);   /* балки */
    for (float y = r.y0 + 4; y < r.y1 - 6; y += 5) for (float x = r.x0 + 4; x < r.x1 - 5; x += 5) {
        if (chance(0.5f)) { float z = floorf(rf(1, 3)); Crate(floorf(x) + 0.5f, floorf(y) + 0.5f, H0, 2.0f); if (z > 1) Crate(floorf(x) + 0.5f, floorf(y) + 0.5f, H0 + 2.0f, 1.5f); }
        else if (chance(0.3f)) Cover(x, y, H0);
    }
    Spot(r.x0 + 2, r.y1 - 2, F); Spot(r.x0 + 2, r.y0 + 2, H0);
    if (S.dark) AddLamp((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, H0 + 5, 14, 0xFFC890);
}

/* двор за забором с проломами */
static void mod_yard(const Lot *l) {
    R r = l->r;
    Mat(S.wmat);
    uint32_t c = S.wall[ri(0, 2)];
    float h = chance(0.6f) ? 3.0f : 2.25f;
    for (int side = 0; side < 4; side++) {
        int along = side >= SIDE_S;
        float line = side == SIDE_W ? r.x0 : (side == SIDE_E ? r.x1 - 0.5f : (side == SIDE_S ? r.y0 : r.y1 - 0.5f));
        float a = along ? r.x0 : r.y0, b = along ? r.x1 : r.y1;
        if (chance(0.12f)) continue;
        float p = floorf(rf(a + 1, fmaxf(a + 1, b - 5)));
        Hole ho[1] = { { p, p + rf(3, 4.5f), H0, H0 + 20 } };
        Wall(along, line, a, b, H0, H0 + h, c, ho, 1);
    }
    int big = wdt(r) >= 12 && hgt(r) >= 10;
    if (big && chance(0.6f)) {                                  /* помост со ступенями */
        float x = floorf(r.x0 + 2), y = floorf(r.y0 + 2);
        Mat(S.dmat); B(x, y, x + 4, y + 4, H0, H0 + 1.5f, S.deck);
        Stairs(x + 4, y, x + 6.5f, y + 4, H0, H0 + 1.5f, UP_NX, S.deck);
        Spot(x + 1.5f, y + 1.5f, H0 + 1.5f);
    }
    for (float y = r.y0 + 3.5f; y < r.y1 - 2.5f; y += 4.5f) for (float x = r.x0 + (big ? 8 : 3); x < r.x1 - 2.5f; x += 4.5f) {
        if (chance(0.45f)) Cover(floorf(x + rf(-0.5f, 0.5f)), floorf(y), H0);
        else if (chance(0.2f) && S.plant != PLANT_NONE) Plant(floorf(x) + 0.5f, floorf(y) + 0.5f, H0);
    }
    Spot((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, H0);
}

/* площадка на сваях с лестницей, на ней домик или второй ярус */
static void stair_strip(const Lot *l, R *deck, Hole *gap) {
    R r = l->r; *deck = r;
    float F = H0 + FL;
    Mat(S.dmat);
    if (l->strip == SIDE_W || l->strip == SIDE_E) {
        float x = l->strip == SIDE_W ? r.x0 : r.x1 - 3, y = floorf(r.y0 + (hgt(r) - 7) * rnd());
        if (l->strip == SIDE_W) deck->x0 += 3; else deck->x1 -= 3;
        Stairs(x, y, x + 3, y + 7, H0, F, UP_PY, S.deck);
        *gap = (Hole){ y + 5, y + 7, F, F + 1 };
    } else {
        float y = l->strip == SIDE_S ? r.y0 : r.y1 - 3, x = floorf(r.x0 + (wdt(r) - 7) * rnd());
        if (l->strip == SIDE_S) deck->y0 += 3; else deck->y1 -= 3;
        Stairs(x, y, x + 7, y + 3, H0, F, UP_PX, S.deck);
        *gap = (Hole){ x + 5, x + 7, F, F + 1 };
    }
}
static void mod_deck(const Lot *l) {
    R d; Hole gap; stair_strip(l, &d, &gap);
    float F = H0 + FL;
    Mat(S.dmat);
    B(d.x0, d.y0, d.x1, d.y1, F - 0.25f, F, S.deck);
    for (float y = d.y0; ; y += 5) {
        float yy = fminf(y, d.y1 - 0.5f);
        for (float x = d.x0; ; x += 5) { float xx = fminf(x, d.x1 - 0.5f); B(xx, yy, xx + 0.5f, yy + 0.5f, H0, F - 0.25f, S.trim); if (x >= d.x1 - 0.5f) break; }
        if (y >= d.y1 - 0.5f) break;
    }
    Parapet(d, F, l, &gap, l->strip, 1, S.trim);
    float cx = floorf((d.x0 + d.x1) / 2), cy = floorf((d.y0 + d.y1) / 2);
    /* под настилом - кладовка, чтобы низ не был пустым */
    Mat(S.wmat);
    { uint32_t c = S.wall[ri(0, 2)];
      if (wdt(d) >= 8 && hgt(d) >= 8) {
          Hole h1[1] = { { cy - 1, cy + 1.5f, H0, H0 + 2.5f } }, h2[1] = { { cy - 1, cy + 1.5f, H0, H0 + 2.5f } };
          Wall(0, cx - 3, cy - 3, cy + 3, H0, F - 0.25f, c, h1, 1); Wall(0, cx + 2.5f, cy - 3, cy + 3, H0, F - 0.25f, c, h2, 1);
          B(cx - 3, cy + 2.5f, cx + 3, cy + 3, H0, F - 0.25f, c);
      } else Cover(cx, cy, H0); }
    /* домик наверху: вокруг него остаётся проход */
    if (wdt(d) >= 10 && hgt(d) >= 10) {
        uint32_t c = S.wall[ri(0, 2)];
        float x0 = cx - 3, x1 = cx + 3, y0 = cy - 3, y1 = cy + 3;
        Hole h1[1] = { { cy - 1, cy + 1.5f, F, F + 2.4f } }, h2[1] = { { cy - 1, cy + 1.5f, F, F + 2.4f } };
        Hole h3[1] = { { cx - 0.75f, cx + 0.75f, F + 1, F + 2 } }, h4[1] = { { cx - 0.75f, cx + 0.75f, F + 1, F + 2 } };
        Wall(0, x0, y0, y1, F, F + 2.75f, c, h1, 1); Wall(0, x1 - 0.5f, y0, y1, F, F + 2.75f, c, h2, 1);
        Wall(1, y0, x0, x1, F, F + 2.75f, c, h3, 1); Wall(1, y1 - 0.5f, x0, x1, F, F + 2.75f, c, h4, 1);
        Mat(S.fmat); B(x0 - 0.5f, y0 - 0.5f, x1 + 0.5f, y1 + 0.5f, F + 2.75f, F + 3.0f, S.trim);
        Spot(cx, cy, F);
    } else { Cover(cx, cy, F); Spot(d.x0 + 1.5f, d.y0 + 1.5f, F); }
    Spot(d.x0 + 2, d.y1 - 2, H0);
    if (S.dark) { AddLamp(cx, cy, H0 + 2.5f, 10, 0xFFB060); if (chance(0.5f)) AddLamp(cx, cy, F + 3.5f, 11, 0x6080FF); }
}

/* монолит с туннелями крест-накрест, наверху - открытый ярус */
static void mod_block(const Lot *l) {
    R d; Hole gap; stair_strip(l, &d, &gap);
    float F = H0 + FL;
    uint32_t c = S.wall[ri(0, 2)];
    float cx = floorf(rf(d.x0 + 3, d.x1 - 6)), cy = floorf(rf(d.y0 + 3, d.y1 - 6));
    Mat(S.wmat);
    B(d.x0, d.y0, cx, cy, H0, F, c); B(cx + 3, d.y0, d.x1, cy, H0, F, c);
    B(d.x0, cy + 3, cx, d.y1, H0, F, c); B(cx + 3, cy + 3, d.x1, d.y1, H0, F, c);
    B(cx, d.y0, cx + 3, d.y1, H0 + 2.75f, F, S.trim);
    B(d.x0, cy, cx, cy + 3, H0 + 2.75f, F, S.trim); B(cx + 3, cy, d.x1, cy + 3, H0 + 2.75f, F, S.trim);
    Parapet(d, F, l, &gap, l->strip, 1, S.trim);
    for (float y = d.y0 + 3; y < d.y1 - 2; y += 4.5f) for (float x = d.x0 + 3; x < d.x1 - 2; x += 4.5f) {
        if (chance(0.3f)) Cover(floorf(x), floorf(y), F);
        else if (chance(0.12f) && S.plant != PLANT_NONE) Plant(floorf(x) + 0.5f, floorf(y) + 0.5f, F);
    }
    Spot(cx + 1.5f, cy + 1.5f, H0); Spot(d.x1 - 1.5f, d.y1 - 1.5f, F);
    if (S.dark) { AddLamp(cx + 1.5f, cy + 1.5f, H0 + 2.2f, 11, 0xFF8870); AddLamp(cx + 1.5f, d.y0 + 1, H0 + 2.0f, 8, 0xFFB060); }
}

/* лабиринт: стены делят квартал, в каждой стене проход */
static void maze_split(R r, int depth, uint32_t c) {
    float w = wdt(r), h = hgt(r);
    if (depth > 4 || (w < 8 && h < 8)) {
        if (chance(0.45f) && w > 3 && h > 3) Cover(floorf((r.x0 + r.x1) / 2), floorf((r.y0 + r.y1) / 2), H0);
        if (chance(0.15f)) Spot((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, H0);
        return;
    }
    int vert = w >= h;
    float p = floorf(vert ? r.x0 + w * rf(0.4f, 0.6f) : r.y0 + h * rf(0.4f, 0.6f));
    float a = vert ? r.y0 : r.x0, b = vert ? r.y1 : r.x1;
    float g = floorf(rf(a, fmaxf(a, b - 3.5f)));
    Hole ho[1] = { { g, g + 3, H0, H0 + 20 } };
    Wall(!vert, p, a, b, H0, H0 + (depth == 0 ? 3.25f : 2.75f), c, ho, 1);
    R r1 = r, r2 = r;
    if (vert) { r1.x1 = p; r2.x0 = p + 0.5f; } else { r1.y1 = p; r2.y0 = p + 0.5f; }
    maze_split(r1, depth + 1, c); maze_split(r2, depth + 1, c);
}
static void mod_maze(const Lot *l) {
    Mat(S.wmat);
    maze_split(l->r, 0, S.wall[ri(0, 2)]);
    if (S.dark) AddLamp((l->r.x0 + l->r.x1) / 2, (l->r.y0 + l->r.y1) / 2, H0 + 4, 12, 0x6080FF);
}

/* роща / лес колонн */
static void mod_grove(const Lot *l) {
    R r = l->r;
    for (float y = r.y0 + 2; y < r.y1 - 1; y += 4.5f) for (float x = r.x0 + 2; x < r.x1 - 1; x += 4.5f) {
        float px = floorf(x + rf(-1, 1)) + 0.5f, py = floorf(y + rf(-1, 1)) + 0.5f;
        if (chance(0.55f)) Plant(px, py, H0);
        else if (chance(0.55f)) Cover(px, py, H0);
    }
    Spot((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, H0);
    if (S.dark) Crystal(floorf((r.x0 + r.x1) / 2) + 1, floorf((r.y0 + r.y1) / 2), H0);
}

static void choose_module(Lot *l) {
    float w = wdt(l->r), h = hgt(l->r);
    int fit[MOD_COUNT], sum = 0;
    for (int m = 0; m < MOD_COUNT; m++) {
        int ok = 1;
        if (m == MOD_HOUSE) ok = w >= 13 && h >= 10;
        if (m == MOD_HALL) ok = w >= 13 && h >= 13;
        if (m == MOD_DECK) ok = w >= 10 && h >= 10;
        if (m == MOD_BLOCK) ok = w >= 12 && h >= 12;
        if (m == MOD_MAZE) ok = w >= 10 && h >= 10;
        fit[m] = ok ? S.weight[m] : 0; sum += fit[m];
    }
    l->mod = MOD_GROVE;
    if (sum > 0) { int k = ri(0, sum - 1); for (int m = 0; m < MOD_COUNT; m++) { if (k < fit[m]) { l->mod = m; break; } k -= fit[m]; } }
    else l->mod = chance(0.6f) ? MOD_YARD : MOD_GROVE;
    l->strip = ri(0, 3);
    memset(l->br, 0, sizeof l->br);
}

/* режем участок на кварталы, между ними - улицы */
static void split(R r) {
    float w = wdt(r), h = hgt(r);
    int vert = w >= h;
    float len = vert ? w : h;
    float sw = len > 60 ? 6 : (chance(0.3f) ? 5 : 4);
    if (len > 24 || (len > 24 - 2 && chance(0.5f))) {
        float p = floorf((vert ? r.x0 : r.y0) + (len - sw) * rf(0.4f, 0.6f));
        R r1 = r, r2 = r;
        if (vert) { r1.x1 = p; r2.x0 = p + sw; } else { r1.y1 = p; r2.y0 = p + sw; }
        if (nstreet < MAX_STREETS) street[nstreet++] = (Street){ !vert, p + sw / 2, vert ? r.y0 : r.x0, vert ? r.y1 : r.x1, sw };
        split(r1); split(r2);
        return;
    }
    if (w < 6 || h < 6) {                                  /* узкая щель: заставить укрытиями */
        for (float t = 2; t < (vert ? w : h) - 1; t += 5)
            Cover(floorf(vert ? r.x0 + t : (r.x0 + r.x1) / 2), floorf(vert ? (r.y0 + r.y1) / 2 : r.y0 + t), H0);
        return;
    }
    if (nlot < MAX_LOTS) { lot[nlot].r = r; choose_module(&lot[nlot]); nlot++; }
}

/* мосты между вторыми этажами соседних кварталов */
static void make_bridges(void) {
    float F = H0 + FL;
    for (int i = 0; i < nlot; i++) for (int j = 0; j < nlot; j++) if (i != j) for (int axis = 0; axis < 2; axis++) {
        Lot *a = &lot[i], *b = &lot[j];
        int sa = axis ? SIDE_N : SIDE_E, sb = axis ? SIDE_S : SIDE_W;
        float gap = axis ? b->r.y0 - a->r.y1 : b->r.x0 - a->r.x1;
        if (gap < 2 || gap > 7 || a->br[sa] || b->br[sb]) continue;
        float a0, a1, b0, b1;
        if (!upper_range(a, sa, &a0, &a1) || !upper_range(b, sb, &b0, &b1)) continue;
        float lo = ceilf(fmaxf(a0, b0)), hi = floorf(fminf(a1, b1));
        if (hi - lo < 3 || !chance(S.bridge_p)) continue;
        float p = lo + floorf((hi - lo - 3) * rnd());
        a->br[sa] = b->br[sb] = 1; a->br_a[sa] = b->br_a[sb] = p; a->br_b[sa] = b->br_b[sb] = p + 3;
        Mat(S.dmat);
        if (!axis) {
            float x0 = a->r.x1 - 0.5f, x1 = b->r.x0 + 0.5f;
            B(x0, p, x1, p + 3, F - 0.25f, F, S.deck);
            B(a->r.x1, p, b->r.x0, p + 0.25f, F, F + 0.9f, S.trim); B(a->r.x1, p + 2.75f, b->r.x0, p + 3, F, F + 0.9f, S.trim);
        } else {
            float y0 = a->r.y1 - 0.5f, y1 = b->r.y0 + 0.5f;
            B(p, y0, p + 3, y1, F - 0.25f, F, S.deck);
            B(p, a->r.y1, p + 0.25f, b->r.y0, F, F + 0.9f, S.trim); B(p + 2.75f, a->r.y1, p + 3, b->r.y0, F, F + 0.9f, S.trim);
        }
    }
}

/* на улицах: стенки до половины, ящики, арки - чтобы не было длинных прострелов */
static void clutter_streets(void) {
    for (int i = 0; i < nstreet; i++) {
        const Street *s = &street[i];
        int side = chance(0.5f);
        for (float t = s->a + rf(5, 8); t < s->b - 5; t += rf(9, 13), side = !side) {
            float p = floorf(t), lo = floorf(s->mid - s->w / 2), hi = lo + s->w;
            int k = ri(0, 9);
            Mat(S.wmat);
            if (k < 5) {                                    /* стенка с одной стороны, проход 2 м */
                float a = side ? lo : lo + 2, b = side ? hi - 2 : hi;
                if (s->along_x) B(p, a, p + 1, b, H0, H0 + 2.5f, S.crate_wall); else B(a, p, b, p + 1, H0, H0 + 2.5f, S.crate_wall);
            } else if (k < 8) {
                float q = side ? lo + 1 : hi - 1;
                if (s->along_x) Cover(p, q, H0); else Cover(q, p, H0);
            } else {                                        /* арка */
                if (s->along_x) { B(p, lo, p + 1, lo + 0.5f, H0, H0 + 2.75f, S.trim); B(p, hi - 0.5f, p + 1, hi, H0, H0 + 2.75f, S.trim); B(p, lo, p + 1, hi, H0 + 2.75f, H0 + 3.25f, S.trim); }
                else { B(lo, p, lo + 0.5f, p + 1, H0, H0 + 2.75f, S.trim); B(hi - 0.5f, p, hi, p + 1, H0, H0 + 2.75f, S.trim); B(lo, p, hi, p + 1, H0 + 2.75f, H0 + 3.25f, S.trim); }
                if (S.dark) { if (s->along_x) AddLamp(p, s->mid, H0 + 2.4f, 11, 0xFFB060); else AddLamp(s->mid, p, H0 + 2.4f, 11, 0xFFB060); }
            }
        }
    }
}

/* ---------- базы: у каждой команды своя ---------- */
static void base(int team, float cx, float cy) {
    float back = team ? -1.0f : 1.0f, F = H0 + FL;           /* back - направление в тыл */
    uint32_t tc = team ? RED_T : BLUE_T, c = S.wall[team ? 1 : 0];
    Mat(S.wmat);
    for (int side = 0; side < 4; side++) {
        int along = side >= SIDE_S;
        float line = side == SIDE_W ? cx - 16 : (side == SIDE_E ? cx + 15.5f : (side == SIDE_S ? cy - 12 : cy + 11.5f));
        float a = along ? cx - 16 : cy - 12, b = along ? cx + 16 : cy + 12;
        Hole h[2]; int n = 0;
        int front = (side == SIDE_S && team == 0) || (side == SIDE_N && team == 1);
        if (front) { h[n++] = (Hole){ cx - 5, cx - 1, H0, H0 + 20 }; h[n++] = (Hole){ cx + 6, cx + 11, H0, H0 + 20 }; }
        else if (side >= SIDE_S) h[n++] = (Hole){ cx - 2, cx + 2, H0, H0 + 20 };
        else { float y0 = cy + back * 2, y1 = cy + back * 6; h[n++] = (Hole){ fminf(y0, y1), fmaxf(y0, y1), H0, H0 + 20 }; }
        Wall(along, line, a, b, H0, H0 + 4.0f, c, h, n);
    }
    /* полоса цвета команды */
    B(cx - 16, cy + back * 12 - 0.6f, cx + 16, cy + back * 12 + 0.6f, H0 + 4.0f, H0 + 4.5f, tc);
    /* вышка у передней стены: у синих слева, у красных справа */
    float sx = team ? 1.0f : -1.0f;
    float xa = cx + sx * 15.5f, xb = cx + sx * 9, ya = cy - back * 11.5f, yb = cy - back * 6.5f;
    Mat(S.dmat);
    B(fminf(xa, xb), fminf(ya, yb), fmaxf(xa, xb), fmaxf(ya, yb), F - 0.25f, F, tc);
    B(fminf(xb, xb - sx * 0.5f), fminf(ya, yb), fmaxf(xb, xb - sx * 0.5f), fminf(ya, yb) + 0.5f, H0, F - 0.25f, S.trim);
    B(fminf(xb, xb - sx * 0.5f), fmaxf(ya, yb) - 0.5f, fmaxf(xb, xb - sx * 0.5f), fmaxf(ya, yb), H0, F - 0.25f, S.trim);
    float u0 = cy - back * 6.5f, u1 = cy + back * 0.5f;
    Stairs(fminf(xa, xa - sx * 3), fminf(u0, u1), fmaxf(xa, xa - sx * 3), fmaxf(u0, u1), H0, F, team ? UP_PY : UP_NY, S.deck);
    B(xb - 0.25f, fminf(ya, yb), xb + 0.25f, fmaxf(ya, yb), F, F + 0.9f, S.trim);
    /* укрытия вокруг флага */
    Crate(cx - 5, cy - back * 3, H0, 1.5f); Crate(cx + 4, cy - back * 1, H0, 1.75f);
    Mat(S.wmat);
    B(cx - 1.5f, cy - back * 5 - 0.25f, cx + 4, cy - back * 5 + 0.25f, H0, H0 + 1.25f, S.crate_wall);
    g_flag[team] = (MapPt){ cx, cy + back * 2, H0 + 0.5f };
    static const float SX[5] = {-12, -9, -6, 6, 9};
    for (int i = 0; i < 10 && g_spawn_count < MAX_SPAWNS; i++)
        g_spawns[g_spawn_count++] = (SpawnPt){ cx + SX[i % 5] + (team ? 0.5f : -0.5f), cy + back * (i < 5 ? 9 : 6), H0 + 0.5f, team };
    Spot(cx + 13, cy + back * 9, H0); Spot(cx - 13, cy + back * 9, H0); Spot((xa + xb) / 2, (ya + yb) / 2, F);
    if (S.dark) { AddLamp(cx, cy, H0 + 5, 18, team ? 0xFF8870 : 0x80A0FF); AddLamp(cx - 10, cy + back * 8, H0 + 3, 10, 0xFFC890); AddLamp(cx + 10, cy + back * 8, H0 + 3, 10, 0xFFC890); }
}

/* ---------- особые постройки в точках захвата ---------- */
/* A: двухъярусная вышка 22x22 */
static void landmark_tower(float cx, float cy) {
    float F = H0 + FL, F2 = H0 + 2 * FL;
    Mat(S.dmat);
    B(cx - 6, cy - 6, cx + 6, cy + 6, F - 0.25f, F, S.deck);
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) B(cx + i * 5.5f - 0.5f, cy + j * 5.5f - 0.5f, cx + i * 5.5f + 0.5f, cy + j * 5.5f + 0.5f, H0, F - 0.25f, S.trim);
    Stairs(cx - 9, cy - 4, cx - 6, cy + 3, H0, F, UP_PY, S.deck);
    Stairs(cx + 6, cy - 3, cx + 9, cy + 4, H0, F, UP_NY, S.deck);
    Stairs(cx - 4, cy + 3, cx + 3, cy + 6, F, F2, UP_PX, S.deck);
    B(cx + 3, cy - 2, cx + 6, cy + 6, F2 - 0.25f, F2, S.deck);
    B(cx - 6, cy - 6, cx + 6, cy - 5.5f, F, F + 0.9f, S.trim);
    B(cx + 5.5f, cy - 2, cx + 6, cy + 6, F2, F2 + 0.9f, S.trim);
    Mat(S.wmat);
    for (int i = -1; i <= 1; i += 2) { B(cx + i * 9 - 2, cy + 8, cx + i * 9 + 2, cy + 8.5f, H0, H0 + 2.5f, S.crate_wall);
        B(cx + i * 8 - 0.25f, cy - 10, cx + i * 8 + 0.25f, cy - 6, H0, H0 + 2.5f, S.crate_wall); }
    Crate(cx - 2, cy - 9, H0, 2); Crate(cx + 2, cy + 9, H0, 1.5f); Crate(cx + 3, cy + 1, H0, 1.5f);
    Spot(cx - 3, cy - 3, F); Spot(cx + 4.5f, cy + 1, F2); Spot(cx - 9, cy - 9, H0);
    if (S.dark) { AddLamp(cx, cy, H0 + 2.5f, 12, 0x60FF90); AddLamp(cx, cy, F2 + 2, 18, 0x40E8FF); }
}
/* B: зал 28x28 с четырьмя воротами и балконом по периметру */
static void landmark_hall(float cx, float cy) {
    float F = H0 + FL;
    Mat(S.wmat);
    for (int side = 0; side < 4; side++) {
        int along = side >= SIDE_S;
        float line = side == SIDE_W ? cx - 14 : (side == SIDE_E ? cx + 13.5f : (side == SIDE_S ? cy - 14 : cy + 13.5f));
        float c0 = along ? cx : cy;
        float off = side == SIDE_W ? -3 : (side == SIDE_E ? 4 : (side == SIDE_S ? 2 : -4));
        Hole h[3] = { { c0 + off - 3, c0 + off + 3, H0, H0 + 3.0f }, { c0 - 11, c0 - 9.5f, F + 1, F + 2.25f }, { c0 + 9.5f, c0 + 11, F + 1, F + 2.25f } };
        Wall(along, line, c0 - 14, c0 + 14, H0, H0 + 6.0f, S.wall[2], h, 3);
    }
    Mat(S.dmat);
    B(cx - 13.5f, cy + 9.5f, cx + 13.5f, cy + 13.5f, F - 0.25f, F, S.deck); B(cx - 13.5f, cy - 13.5f, cx + 13.5f, cy - 9.5f, F - 0.25f, F, S.deck);
    B(cx - 13.5f, cy - 9.5f, cx - 9.5f, cy + 9.5f, F - 0.25f, F, S.deck); B(cx + 9.5f, cy - 9.5f, cx + 13.5f, cy + 9.5f, F - 0.25f, F, S.deck);
    Stairs(cx - 9.5f, cy - 5, cx - 6.5f, cy + 2, H0, F, UP_PY, S.trim);      /* наверху - шаг вбок на балкон */
    Stairs(cx + 6.5f, cy - 2, cx + 9.5f, cy + 5, H0, F, UP_NY, S.trim);
    B(cx - 9.5f, cy + 2, cx - 6.5f, cy + 3, F - 0.25f, F, S.deck); B(cx + 6.5f, cy - 3, cx + 9.5f, cy - 2, F - 0.25f, F, S.deck);
    /* алтарь в центре и колонны */
    Mat(M_STONE); B(cx - 2, cy - 2, cx + 2, cy + 2, H0, H0 + 0.5f, S.trim);
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) B(cx + i * 4.5f - 0.5f, cy + j * 6 - 0.5f, cx + i * 4.5f + 0.5f, cy + j * 6 + 0.5f, H0, H0 + 6, S.trim);
    Crate(cx - 4, cy + 1, H0, 1.5f); Crate(cx + 4, cy - 2, H0, 1.5f); Crate(cx + 1, cy + 7, H0, 2); Crate(cx - 2, cy - 7, H0, 1.75f);
    Spot(cx - 12, cy - 12, F); Spot(cx + 12, cy + 12, F); Spot(cx, cy + 4, H0);
    if (S.dark) { AddLamp(cx, cy, H0 + 7, 24, 0xFFC890); AddLamp(cx - 12, cy, H0 + 2.5f, 11, 0xC060FF); AddLamp(cx + 12, cy, H0 + 2.5f, 11, 0x40E8FF); }
}
/* C: крепость 22x22 - четыре башни и переходы между ними */
static void landmark_fort(float cx, float cy) {
    float F = H0 + FL;
    Mat(S.wmat);
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) {
        float x = cx + i * 8.5f, y = cy + j * 8.5f;
        B(x - 2.5f, y - 2.5f, x + 2.5f, y + 2.5f, H0, F, S.wall[ri(0, 2)]);
        B(x + i * 2 - 0.5f, y - 2.5f, x + i * 2 + 0.5f, y + 2.5f, F, F + 1.0f, S.trim);
    }
    Mat(S.dmat);
    B(cx - 6, cy + 7, cx + 6, cy + 10, F - 0.25f, F, S.deck);
    B(cx - 6, cy - 10, cx + 6, cy - 7, F - 0.25f, F, S.deck);
    B(cx + 7, cy - 6, cx + 10, cy + 6, F - 0.25f, F, S.deck);
    Stairs(cx - 10, cy - 1, cx - 7, cy + 6, H0, F, UP_PY, S.trim);
    Stairs(cx + 0.5f, cy - 7, cx + 7.5f, cy - 4, H0, F, UP_NX, S.trim);
    Mat(S.wmat);
    B(cx - 3, cy + 2, cx + 3, cy + 2.5f, H0, H0 + 2.25f, S.crate_wall); B(cx - 2.5f, cy - 3, cx - 2, cy + 0.5f, H0, H0 + 2.25f, S.crate_wall);
    Crate(cx + 4, cy - 1, H0, 1.75f); Crate(cx - 5, cy + 4, H0, 1.5f);
    Spot(cx + 8.5f, cy + 8.5f, F); Spot(cx - 8.5f, cy - 8.5f, F); Spot(cx + 3, cy + 5, H0);
    if (S.dark) { AddLamp(cx, cy, H0 + 5, 16, 0xFF9A40); AddLamp(cx - 9, cy - 9, F + 2.5f, 12, 0xC060FF); }
}

/* ---------- сборка ---------- */
#define MAX_RES 64
static R res[MAX_RES];          /* занятые участки: базы, точки, вода */
static int nres;
static void Reserve(float x0, float y0, float x1, float y1) { if (nres < MAX_RES) res[nres++] = (R){ x0, y0, x1, y1 }; }

/* вода от дна до level; суша строится вокруг */
static void Pool(float x0, float y0, float x1, float y1) {
    x0 = floorf(x0); y0 = floorf(y0); x1 = floorf(x1); y1 = floorf(y1);      /* ровно по кубам суши, без щелей */
    if (g_water_count < MAX_WATER) g_water[g_water_count++] = (Water){ x0, y0, x1, y1, H0 - 0.5f };
    Reserve(x0 - 3, y0 - 3, x1 + 3, y1 + 3);
}
/* переправа по уровню берега */
static void Ford(float x0, float y0, float x1, float y1) {
    Mat(M_WOOD); B(x0, y0, x1, y1, H0 - 0.25f, H0, S.deck);
}
static int cmpf(const void *a, const void *b) { float d = *(const float *)a - *(const float *)b; return d < 0 ? -1 : d > 0; }
static void make_land(void) {
    if (H0 <= 0) return;
    float xs[MAX_WATER * 2 + 2], ys[MAX_WATER * 2 + 2]; int nx = 0, ny = 0;
    xs[nx++] = -g_half_x - 1; xs[nx++] = g_half_x + 1; ys[ny++] = -g_half_y - 1; ys[ny++] = g_half_y + 1;
    for (int i = 0; i < g_water_count; i++) { xs[nx++] = g_water[i].x0; xs[nx++] = g_water[i].x1; ys[ny++] = g_water[i].z0; ys[ny++] = g_water[i].z1; }
    qsort(xs, (size_t)nx, sizeof *xs, cmpf); qsort(ys, (size_t)ny, sizeof *ys, cmpf);
    Mat(S.lmat);
    for (int j = 0; j + 1 < ny; j++) {
        if (ys[j+1] - ys[j] < 0.01f) continue;
        float start = 1e9f, end = 0, yc = (ys[j] + ys[j+1]) / 2;
        for (int i = 0; i + 1 < nx; i++) {
            if (xs[i+1] - xs[i] < 0.01f) continue;
            int wet = water_level((xs[i] + xs[i+1]) / 2, yc) > -50;
            if (!wet) { if (start > 1e8f) start = xs[i]; end = xs[i+1]; }
            else if (start < 1e8f) { B(start, ys[j], end, ys[j+1], 0, H0, S.land); start = 1e9f; }
        }
        if (start < 1e8f) B(start, ys[j], end, ys[j+1], 0, H0, S.land);
    }
}

/* свободные участки = поле минус занятое (с улицей вокруг) */
static void fill_districts(void) {
    static R a[900], b[900]; int na = 0, nb;
    a[na++] = (R){ -g_half_x + 4, -g_half_y + 4, g_half_x - 4, g_half_y - 4 };
    for (int k = 0; k < nres; k++) {
        R q = { floorf(res[k].x0) - 3, floorf(res[k].y0) - 3, ceilf(res[k].x1) + 3, ceilf(res[k].y1) + 3 };
        nb = 0;
        for (int i = 0; i < na && nb < 890; i++) {
            R r = a[i];
            if (q.x0 >= r.x1 || q.x1 <= r.x0 || q.y0 >= r.y1 || q.y1 <= r.y0) { b[nb++] = r; continue; }
            float y0 = fmaxf(r.y0, q.y0), y1 = fminf(r.y1, q.y1);
            if (q.y0 - r.y0 > 2.5f) b[nb++] = (R){ r.x0, r.y0, r.x1, q.y0 };
            if (r.y1 - q.y1 > 2.5f) b[nb++] = (R){ r.x0, q.y1, r.x1, r.y1 };
            if (y0 > r.y0 + 0.1f) y0 += 4;          /* улица между соседними кусками */
            if (y1 < r.y1 - 0.1f) y1 -= 4;
            if (q.x0 - r.x0 > 2.5f && y1 - y0 > 2.5f) b[nb++] = (R){ r.x0, y0, q.x0, y1 };
            if (r.x1 - q.x1 > 2.5f && y1 - y0 > 2.5f) b[nb++] = (R){ q.x1, y0, r.x1, y1 };
        }
        memcpy(a, b, (size_t)nb * sizeof *a); na = nb;
    }
    for (int i = 0; i < na; i++) split(a[i]);
}

/* укрытия на берегах: набережные не должны быть пустыми */
static void bank_cover(void) {
    for (int i = 0; i < g_water_count; i++) {
        const Water *w = &g_water[i];
        int ax = w->x1 - w->x0 >= w->z1 - w->z0;
        for (int side = -1; side <= 1; side += 2)
            for (float t = (ax ? w->x0 : w->z0) + 5; t < (ax ? w->x1 : w->z1) - 4; t += rf(7, 11)) {
                float across = side < 0 ? (ax ? w->z0 : w->x0) - 4.5f : (ax ? w->z1 : w->x1) + 4.5f;
                float x = floorf(ax ? t : across), y = floorf(ax ? across : t);
                if (fabsf(x) > g_half_x - 3 || fabsf(y) > g_half_y - 3 || water_level(x, y) > -50) continue;
                int busy = 0;
                for (int k = 0; k < 5; k++) if (x > res[k].x0 - 2 && x < res[k].x1 + 2 && y > res[k].y0 - 2 && y < res[k].y1 + 2) busy = 1;
                if (!busy) Cover(x, y, H0);
            }
    }
}

static void place_items(void) {
    for (int i = nspot - 1; i > 0; i--) { int j = ri(0, i); float t;
        t = spot[i].x; spot[i].x = spot[j].x; spot[j].x = t; t = spot[i].y; spot[i].y = spot[j].y; spot[j].y = t; t = spot[i].z; spot[i].z = spot[j].z; spot[j].z = t; }
    for (float gap = 22; gap >= 10 && g_item_count < MAX_ITEMS; gap -= 6)
        for (int i = 0; i < nspot && g_item_count < MAX_ITEMS; i++) {
            int near_ = 0;
            for (int k = 0; k < g_item_count; k++) if (hypotf(g_items[k].x - spot[i].x, g_items[k].y - spot[i].y) < gap) { near_ = 1; break; }
            if (!near_ && water_level(spot[i].x, spot[i].y) < -50) {
                g_items[g_item_count] = (Item){ spot[i].x, spot[i].y, spot[i].z + 0.5f, g_item_count & 1 ? ITEM_AMMO : ITEM_HEALTH };
                g_item_count++;
            }
        }
}

static void build(int id) {
    float hx = S.w / 2, hy = S.d / 2;
    g_half_x = hx; g_half_y = hy; H0 = S.h0; g_base = H0;
    nlot = nstreet = nres = nspot = 0;

    float bx = floorf(hx * rf(0.05f, 0.35f)), rx = floorf(-hx * rf(0.15f, 0.45f));
    float by = floorf(hy - 19), ry = floorf(-hy + 19);
    float ax = floorf(-hx * 0.62f), ay = floorf(hy * 0.13f), ox = floorf(hx * rf(-0.04f, 0.08f)), cx = floorf(hx * 0.62f), cy = floorf(-hy * 0.15f);
    Reserve(bx - 16, by - 12, bx + 16, by + 12); Reserve(rx - 16, ry - 12, rx + 16, ry + 12);
    Reserve(ax - 11, ay - 11, ax + 11, ay + 11); Reserve(ox - 14, -14, ox + 14, 14); Reserve(cx - 11, cy - 11, cx + 11, cy + 11);

    /* вода: у каждой карты свой рисунок */
    switch (id) {
    case 2:                                             /* две реки разной ширины */
        Pool(-hx, -52, hx, -40); Pool(-hx, 36, hx, 44);
        for (float x = -hx + 14; x < hx - 10; x += 29) { Ford(floorf(x), -53, floorf(x) + 4, -39); Ford(floorf(x) + 13, 35, floorf(x) + 17, 45); }
        break;
    case 3:                                             /* гавань на востоке и канал */
        Pool(hx * 0.3f, hy * 0.22f, hx, hy * 0.42f); Pool(hx * 0.45f, -hy * 0.56f, hx, -hy * 0.38f);
        Pool(-hx, -hy * 0.45f, -hx * 0.3f, -hy * 0.45f + 10);
        Ford(floorf(hx * 0.55f), floorf(hy * 0.22f) - 1, floorf(hx * 0.55f) + 4, ceilf(hy * 0.42f) + 1);
        Ford(floorf(hx * 0.7f), floorf(-hy * 0.56f) - 1, floorf(hx * 0.7f) + 4, ceilf(-hy * 0.38f) + 1);
        for (float x = -hx + 10; x < -hx * 0.3f - 6; x += 24) Ford(floorf(x), floorf(-hy * 0.45f) - 1, floorf(x) + 4, ceilf(-hy * 0.45f + 10) + 1);
        break;
    case 5: {                                           /* извилистая река */
        float vx = floorf(-hx * 0.36f);
        Pool(-hx, -48, vx, -38); Pool(vx - 9, -38, vx, 40); Pool(vx - 9, 40, hx, 50);
        for (float x = -hx + 12; x < vx - 14; x += 24) Ford(floorf(x), -49, floorf(x) + 3, -37);
        for (float y = -24; y < 34; y += 22) Ford(vx - 10, y, vx + 1, y + 3);
        for (float x = vx + 8; x < hx - 8; x += 26) Ford(floorf(x), 39, floorf(x) + 3, 51);
        break; }
    case 6:                                             /* подземные озёра */
        Pool(-48, -52, -18, -34); Pool(24, 24, 52, 44); Pool(-52, 36, -30, 54); Pool(20, -58, 36, -40);
        Ford(-35, -53, -32, -33); Ford(36, 23, 39, 45); Ford(-53, 44, -29, 47); Ford(19, -50, 37, -47);
        break;
    case 7:                                             /* ров вокруг главного храма */
        Pool(ox - 24, 18, ox + 24, 26); Pool(ox - 24, -26, ox + 24, -18); Pool(ox - 24, -18, ox - 18, 18); Pool(ox + 18, -18, ox + 24, 18);
        Ford(ox - 6, 17, ox - 2, 27); Ford(ox + 1, -27, ox + 5, -17); Ford(ox - 25, -5, ox - 17, -1); Ford(ox + 17, 3, ox + 25, 7);
        break;
    default: break;
    }
    make_land();

    base(0, bx, by); base(1, rx, ry);
    landmark_tower(ax, ay); landmark_hall(ox, 0); landmark_fort(cx, cy);
    g_point[0] = (MapPt){ ax, ay, H0 + 0.5f }; g_point[1] = (MapPt){ ox, 0, H0 + 1.0f }; g_point[2] = (MapPt){ cx, cy, H0 + 0.5f };

    fill_districts();
    make_bridges();                     /* до построек: им нужно знать, где двери на мосты */
    for (int i = 0; i < nlot; i++) switch (lot[i].mod) {
    case MOD_HOUSE: mod_house(&lot[i]); break;
    case MOD_HALL:  mod_hall(&lot[i]); break;
    case MOD_YARD:  mod_yard(&lot[i]); break;
    case MOD_DECK:  mod_deck(&lot[i]); break;
    case MOD_BLOCK: mod_block(&lot[i]); break;
    case MOD_MAZE:  mod_maze(&lot[i]); break;
    default:        mod_grove(&lot[i]); break;
    }
    /* полосы вдоль внешней стены - тоже улицы, чтобы не простреливались насквозь */
    for (int k = 0; k < 4 && nstreet < MAX_STREETS; k++)
        street[nstreet++] = (Street){ k < 2, (k & 1 ? -1.0f : 1.0f) * ((k < 2 ? hy : hx) - 2), -(k < 2 ? hx : hy), k < 2 ? hx : hy, 4 };
    clutter_streets();
    bank_cover();

    /* внешняя стена; в пещере - ещё свод, сталактиты и кристаллы */
    float wh = H0 + (S.dark ? 12.0f : 8.0f);
    Mat(S.wmat);
    B(-hx - 2, hy, hx + 2, hy + 2, 0, wh, S.wall[1]); B(-hx - 2, -hy - 2, hx + 2, -hy, 0, wh, S.wall[1]);
    B(hx, -hy, hx + 2, hy, 0, wh, S.wall[1]); B(-hx - 2, -hy, -hx, hy, 0, wh, S.wall[1]);
    if (S.dark) {
        Mat(M_STONE); B(-hx - 2, -hy - 2, hx + 2, hy + 2, wh, wh + 1, S.wall[1]);
        for (int i = 0; i < 420; i++) {
            float x = floorf(rf(-hx + 3, hx - 3)) + 0.5f, y = floorf(rf(-hy + 3, hy - 3)) + 0.5f, len = rf(1.5f, 4.0f);
            for (int k = 0; k < 3; k++) { float r = 1.0f - 0.3f * k; B(x - r, y - r, x + r, y + r, wh - len * (k + 1) / 3, wh - len * k / 3, S.trim); }
        }
        for (float y = -hy + 14; y < hy - 8; y += 30) for (float x = -hx + 14; x < hx - 8; x += 30) {
            static const uint32_t C[4] = {0x40E8FF, 0xC060FF, 0x60FF90, 0xFF9A40};
            AddLamp(x + rf(-6, 6), y + rf(-6, 6), H0 + rf(7, 10), 26, C[ri(0, 3)]);
        }
    }
    place_items();
    g_spawn_x = g_spawns[8].x; g_spawn_y = g_spawns[8].y; g_spawn_z = g_spawns[8].z;
}

int box_durability(const Box *b) {
    if (b->y1 <= g_base + 0.1f) return DUR_FIXED;                                    /* пол и грунт */
    if (b->x0 <= -g_half_x + 0.6f || b->x1 >= g_half_x - 0.6f || b->z0 <= -g_half_y + 0.6f || b->z1 >= g_half_y - 0.6f) return DUR_FIXED;   /* границы */
    if (b->mat == M_STONE || b->mat == M_CONCRETE) return DUR_HARD;                   /* несущее: крепости, мосты, опоры */
    return DUR_DECOR;
}
void load_map(int i) {
    g_box_count = g_spawn_count = g_pad_count = g_item_count = g_water_count = g_lamp_count = 0;
    cur = M_PLASTER;
    if (i < NUM_SMALL) { load_small_map(i); return; }
    if (i > NUM_SMALL) { load_big_map(i - NUM_SMALL); return; }
    i = 0;                          /* большой SANDSTORM */
    /*            w    d   h0   стены                              отделка   пол       суша      настил    низкие стены  материалы: стены, пол, суша, настил */
    static const Style ST[8] = {
        {188, 232, 0,   {0xE0BC82, 0xD2A56C, 0xE8CFA0}, 0xA97C52, 0x9C7A55, 0xE3C891, 0x8E6434, 0xBFA884, M_PLASTER, M_WOOD, M_SAND, M_WOOD, PLANT_PALM, 0,
         /* HOUSE HALL YARD DECK BLOCK MAZE GROVE */ {34, 8, 16, 10, 22, 8, 3}, 0.6f},
        {166, 176, 0,   {0xE8DCC0, 0xB8C8D8, 0xC86E58}, 0x7A5A44, 0xA88058, 0x6F9A48, 0x9A7048, 0xB89468, M_PLASTER, M_WOOD, M_GRASS, M_WOOD, PLANT_TREE, 0,
         {46, 4, 28, 10, 0, 4, 8}, 0.45f},
        {188, 220, 2.5f,{0x8A8378, 0x9A9286, 0x746E66}, 0x5D574F, 0x8C6A3A, 0x7E8A62, 0x8C6440, 0x8A8378, M_STONE, M_WOOD, M_GRASS, M_WOOD, PLANT_TREE, 0,
         {18, 14, 10, 14, 26, 12, 6}, 0.6f},
        {164, 184, 2.5f,{0x6E767E, 0x8A4A3A, 0x3A6EA5}, 0x45494F, 0x5E646C, 0x6A6D72, 0x7A7F86, 0x9AA0A6, M_METAL, M_METAL, M_CONCRETE, M_METAL, PLANT_NONE, 0,
         {8, 36, 22, 18, 8, 8, 0}, 0.6f},
        {188, 204, 0,   {0x8A5E3C, 0x8B94A2, 0x9A7048}, 0xE8EEF6, 0x7C5A32, 0xEEF4FA, 0x8C6440, 0x8B94A2, M_WOOD, M_WOOD, M_SNOW, M_WOOD, PLANT_PINE, 0,
         {36, 8, 12, 18, 8, 6, 14}, 0.5f},
        {172, 196, 2.5f,{0x8C6A3A, 0x7C8A58, 0x9A7C4C}, 0x4F6A38, 0x8C6440, 0x5C7A3A, 0x8C6440, 0x7D8574, M_WOOD, M_WOOD, M_GRASS, M_WOOD, PLANT_TREE, 0,
         {10, 0, 8, 46, 10, 6, 20}, 0.85f},
        {166, 188, 2.5f,{0x5A5260, 0x4A4352, 0x665A70}, 0x716678, 0x8C6440, 0x3A3542, 0x8C6440, 0x5A5260, M_STONE, M_WOOD, M_STONE, M_WOOD, PLANT_SPIKE, 1,
         {0, 0, 8, 26, 44, 12, 10}, 0.85f},
        {180, 180, 2.5f,{0xC2AE82, 0xA8946C, 0xD6C496}, 0x8A9660, 0xA8946C, 0x8A7450, 0xA8946C, 0xC2AE82, M_STONE, M_STONE, M_SAND, M_STONE, PLANT_PALM, 0,
         {10, 8, 12, 10, 40, 16, 6}, 0.75f},
    };
    static const Theme TH[8] = {
        { 0xE3C891, 0x5B9BD8, 0xE9DCC0, M_SAND,     0.45f, 0.75f, 0.35f, {0.62f, 0.55f, 0.42f}, {0.55f, 0.55f, 0.62f}, 50, 150, 0.35f, 0.74f },
        { 0x6F9A48, 0x6FA8E0, 0xD8E8F4, M_GRASS,    -0.4f, 0.7f, 0.5f,   {0.6f, 0.56f, 0.46f},  {0.55f, 0.58f, 0.66f}, 50, 150, 0.6f,  0.6f },
        { 0x7E8A62, 0x7A93B0, 0xC4CCD4, M_GRASS,    0.3f, 0.65f, -0.55f, {0.5f, 0.48f, 0.42f},  {0.55f, 0.57f, 0.64f}, 45, 140, 0.7f,  0.8f },
        { 0x55585E, 0x4A5C7A, 0xB0A8A0, M_CONCRETE, -0.55f, 0.55f, -0.3f,{0.66f, 0.48f, 0.34f}, {0.48f, 0.52f, 0.66f}, 45, 140, 0.5f,  0.85f },
        { 0xEEF4FA, 0x8FB4DC, 0xE4ECF4, M_SNOW,     0.5f, 0.6f, 0.4f,    {0.45f, 0.45f, 0.45f}, {0.56f, 0.6f, 0.72f},  40, 130, 0.8f,  0.55f },
        { 0x5C7A3A, 0x6FB0C8, 0xB8D0A8, M_GRASS,    0.35f, 0.8f, 0.3f,   {0.6f, 0.56f, 0.42f},  {0.46f, 0.56f, 0.52f}, 35, 120, 0.55f, 0.75f },
        { 0x3A3542, 0x0B0A12, 0x171320, M_STONE,    0.2f, 0.95f, 0.1f,   {0, 0, 0},             {0.6f, 0.56f, 0.68f},  30, 110, 0,     0.9f },
        { 0xA89A74, 0x4C86C8, 0xF2D9A6, M_SAND,     -0.5f, 0.65f, 0.4f,  {0.72f, 0.56f, 0.36f}, {0.5f, 0.54f, 0.66f},  45, 145, 0.35f, 0.8f },
    };
    static const uint32_t SEED[8] = { 0x51A7D0u, 0x7B1E55u, 0xF0A7B5u, 0xD0C4E2u, 0x1CE907u, 0x9A27F3u, 0xCA7E11u, 0x7E3971u };
    S = ST[i]; g_theme = TH[i]; rs = SEED[i];
    for (int k = 0; k < 8; k++) rnd();
    build(i);
}
