#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#include "gles_compat.h"
#include <stdio.h>
#include <ctype.h>
#include <time.h>
#include "common.h"
#include "map.h"
#include "world.h"
#include "render.h"
#include "audio.h"
#include "post.h"
#include "camfx.h"
#include "glass.h"
#include "input.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#endif

#define MAXE 40
#define STEP (1.0f / 120.0f)

/* ============ настройки (сохраняются в settings.cfg) ============ */
enum { O_MODE, O_MAP, O_DIFF, O_TEAM, O_LEN, O_GRAV, O_SELF, O_SENS, O_INV, O_VOL, O_FOV, O_SHADOW, O_FLY, O_FPS,
       O_PIXEL, O_SHADERS, O_BLOOM, O_LIGHT, O_RAYS, O_LENS, O_GRAIN, O_BLUR, O_RETRO, O_CAM, O_REC, O_REFL, O_MUSIC, O_CHEATS, O_CFLY, O_CAMMO, O_BOTIQ, O_LP, O_LS, O_LX, O_LG, O_LANG, O_COUNT };
static int opt[O_COUNT] = {0, 0, 2, 0, 1, 0, 0, 7, 0, 8, 3, 1, 1, 0,  2, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1,  1, 5, 0, 0, 0, 19,  0, 0, 0, 0, 1};
enum { PG_MAIN, PG_PLAY, PG_SETTINGS, PG_PAUSE, PG_GFX, PG_MAPS, PG_CHEAT, PG_LAN, PG_TOUCH, PG_ADMIN };
static int page;
static const int PIXEL[5] = {1, 2, 3, 4, 6};

#include "lang.inc"
static float number(Batch *b, float x, float y, float u, int v, uint32_t col, float al) {
    char s[16]; snprintf(s, sizeof s, "%d", v < 0 ? 0 : v);
    return text(b, x, y, u * 1.4f, s, col, al);
}

/* ============ оружие ============ */
enum { K_HIT, K_ROCKET, K_GREN, K_ARROW };
enum { PR_ROCKET, PR_GL, PR_FRAG, PR_ARROW, PR_SMOKE, PR_STUN };
typedef struct { const char *name; float dmg, rate, spread, kick, range, reload; int mag, pellets, autofire, kind; float pspeed, radius; } Wpn;
static const Wpn W[NW] = {
    {"PISTOL",           22, 0.22f,  0.012f,  0.02f,  200, 1.4f, 12,  1, 0, K_HIT, 0, 0},
    {"SMG",              17, 0.065f, 0.022f,  0.007f, 150, 1.9f, 35,  1, 1, K_HIT, 0, 0},
    {"RIFLE",            30, 0.10f,  0.008f,  0.016f, 300, 2.2f, 30,  1, 1, K_HIT, 0, 0},
    {"SHOTGUN",          11, 0.85f,  0.055f,  0.07f,  60,  2.6f, 8,   9, 0, K_HIT, 0, 0},
    {"DOUBLE BARREL",    12, 0.35f,  0.075f,  0.12f,  50,  2.4f, 2,  12, 0, K_HIT, 0, 0},
    {"SNIPER",          110, 1.2f,   0.0015f, 0.09f,  500, 3.0f, 5,   1, 0, K_HIT, 0, 0},
    {"MINIGUN",          11, 0.045f, 0.035f,  0.004f, 200, 4.5f, 150, 1, 1, K_HIT, 0, 0},
    {"ROCKET LAUNCHER", 110, 1.1f,   0.004f,  0.08f,  300, 2.8f, 4,   1, 0, K_ROCKET, 38, 7},
    {"GRENADE LAUNCHER", 90, 0.8f,   0.003f,  0.06f,  300, 2.5f, 6,   1, 0, K_GREN, 26, 6},
    {"MAGNUM",           65, 0.6f,   0.004f,  0.06f,  300, 2.2f, 6,   1, 0, K_HIT, 0, 0},
    {"DUAL PISTOLS",     20, 0.10f,  0.022f,  0.015f, 150, 2.0f, 24,  1, 0, K_HIT, 0, 0},
    {"SILENCED PISTOL",  27, 0.20f,  0.006f,  0.012f, 200, 1.5f, 12,  1, 0, K_HIT, 0, 0},
    {"DESERT EAGLE",     58, 0.38f,  0.007f,  0.085f, 250, 1.9f, 7,   1, 0, K_HIT, 0, 0},
    {"PDW",              14, 0.055f, 0.020f,  0.006f, 140, 2.1f, 50,  1, 1, K_HIT, 0, 0},
    {"MACHINE GUN",      25, 0.088f, 0.018f,  0.012f, 300, 4.2f, 100, 1, 1, K_HIT, 0, 0},
    {"NAILGUN",           8, 0.034f, 0.016f,  0.003f, 120, 2.6f, 120, 1, 1, K_HIT, 0, 0},
    {"RPG",             170, 0.6f,   0.003f,  0.14f,  300, 3.2f, 1,   1, 0, K_ROCKET, 58, 8},
    {"CROSSBOW",         55, 0.4f,   0.001f,  0.03f,  300, 1.5f, 1,   1, 0, K_ARROW, 55, 3.4f},
};
/* слоты: основное, пистолет, взрывное; плюс один тип гранат */
static const int SL_PRIM[] = {2, 1, WP_PDW, 3, 4, 5, WP_MG, 6, WP_NAIL};
static const int SL_PIST[] = {0, 9, WP_DEAGLE, WP_SILENT, WP_DUAL};
static const int SL_EXPL[] = {7, WP_RPG, 8, WP_XBOW};
static const int *const SL[3] = {SL_PRIM, SL_PIST, SL_EXPL};
static const int SL_N[3] = {9, 5, 4};
static const char *GREN_NAME[3] = {"FRAG", "SMOKE", "STUN"};
static const float GLEN[NW] = {0.12f,0.25f,0.32f,0.32f,0.34f,0.42f,0.34f,0.36f,0.3f,0.16f,  0.12f,0.2f,0.17f,0.22f,0.42f,0.26f,0.45f,0.3f};
static const float GTHK[NW] = {0.03f,0.04f,0.04f,0.045f,0.05f,0.035f,0.07f,0.08f,0.06f,0.035f,  0.03f,0.03f,0.04f,0.05f,0.06f,0.055f,0.065f,0.035f};
static const float MUZ[NW][2] = {{0.022f,-0.22f},{0.008f,-0.44f},{0.012f,-0.725f},{0.022f,-0.75f},{0.015f,-0.69f},
    {0.008f,-0.935f},{0.0f,-0.76f},{0.02f,-0.74f},{0.02f,-0.755f},{0.032f,-0.36f},
    {0.022f,-0.22f},{0.022f,-0.40f},{0.028f,-0.30f},{0.004f,-0.40f},{0.012f,-0.80f},{0.01f,-0.50f},{0.02f,-0.78f},{0.035f,-0.55f}};   /* дуло: высота и вылет */
static const uint32_t GCOL[NW] = {0x2D3436,0x1E272E,0x1E272E,0x5D4037,0x5D4037,0x2F3640,0x353B48,0x4B5320,0x3C4A3E,0x7F8C8D,
    0x2D3436,0x17191C,0xAEB6BF,0x2F3A3F,0x2B2F33,0xD68910,0x4E5B31,0x6E4420};

/* ============ 5 уровней сложности ботов ============ */
typedef struct { const char *name; float lo, hi, react, spread, dmg, turn, lead, gren, hs, vision, dodge, zhp, zsp; } Diff;
static const Diff DF[5] = {
    {"ROOKIE",    0.15f, 0.30f, 2.2f, 2.2f,  0.35f, 0.5f, 0.0f, 0.0f, 0.00f,  60, 0, 0.60f, 0.85f},
    {"EASY",      0.30f, 0.50f, 1.6f, 1.6f,  0.55f, 0.7f, 0.3f, 0.3f, 0.10f,  80, 0, 0.80f, 0.92f},
    {"NORMAL",    0.45f, 0.75f, 1.0f, 1.0f,  0.75f, 1.0f, 0.7f, 0.8f, 0.30f, 110, 1, 1.00f, 1.00f},
    {"HARD",      0.70f, 0.90f, 0.6f, 0.65f, 0.90f, 1.3f, 1.0f, 1.2f, 0.50f, 130, 1, 1.25f, 1.08f},
    {"NIGHTMARE", 0.95f, 1.00f, 0.3f, 0.35f, 1.00f, 1.8f, 1.0f, 2.0f, 0.80f, 160, 1, 1.60f, 1.15f}
};
static int diff = 2;

typedef struct {
    V3 p; float vy, kvx, kvz, yaw, pitch, punchp, punchy, h, scale;
    int team, hp, maxhp, alive, active, on_ground, weapon, fly, reloading, kind, ztype, gren, target, tvis;
    int strafe_dir, burst, plen, pidx, loadout, trig, kills, deaths, last_step;
    float skill0, dead_t, respawn, prot, fire_cd, reload_t, reload_total, flash, walk, speed_now, spin, spin_ang, gren_cd, atk_cd;
    float skill, see_t, memx, memz, memy, memt, strafe_t, burst_pause, react, stuck_t, lastx, lastz, repath_t;
    float goalx, goalz, goal_t, wsel_t, pvx, pvz, aimoff, unst_t, unst_x, unst_z, vx, vz;
    float vault, stroke_t;              /* выбирается из воды; таймер гребка */
    int swim, wet;                      /* плывёт; ноги в воде */
    int ammo[NW];
    int gtype;                          /* тип гранат */
    float stun;                         /* ослеплён глушилкой */
    int remote;                         /* боец сетевого игрока (на стороне хозяина) */
    Cell path[256];
} Ent;

typedef struct { V3 p, v; int type, owner, team, active, beep; float life, radius, dmg; int wp; } Proj;
typedef struct { V3 p, v; float life, size; uint32_t col; int kind; } Part;   /* 0 - осколок, 1 - дым, 2 - гильза */
typedef struct { V3 a, b; float life; int mine, from; } Tr;
typedef struct { V3 p; float t, r; } Boom;

static Ent E[MAXE];
/* мозги ботов (bots.inc): сброс, звуки, "по мне стреляют" */
static void ai_reset(int i);
static void ai_noise(const Ent *src, float loud);
static void ai_hurt(int vi, int ai);
static int nent, mode, map_sel, state;
static int score[2];
static float team_seen_x[2], team_seen_z[2], team_seen_y[2], team_seen_t[2] = {99, 99};
static int wave, zleft, zbreak; static float zspawn_t, zbreak_t;
static float cam_y, cam_roll, dmg_flash, hitmark, killmark, zoom_f;
static float vm_switch, sprint_f, gfx_time, gun_heat;
static CamOut cam;
static float spread_now, bloom, turn_rate;   /* разброс сейчас (он же круг прицела), отдача, скорость поворота камеры */
static float fire_buf, fire_hold;              /* клик ждёт, пока оружие встанет; пауза перед бегом */
static struct { V3 eye, r, u, f; float k; } view;   /* камера последнего кадра */
static float bot_maxy; static int bot_high;
static float hurt_ang, hurt_t, sens_mul = 1.0f;
static float blind;                             /* засвет от близкого взрыва 0..1 */
static float blind_hold;                        /* глушилка: засвет держится */
static int dual_left;                           /* из какого из двух пистолетов сейчас стреляем */
static int deploy_on;                           /* открыт экран высадки */
static int autopilot;                           /* чит: бот играет за игрока */
static int bot_drives(void);
static int cheating_now;                        /* открыто меню читов, игра при этом идёт */
static int hit_head, strafe_in;
static char feedl[5][64]; static float feedt[5];
static Proj pr[64];
static Part parts[800]; static int part_i;
static Tr trs[96]; static int tr_i;
static Boom booms[16]; static int boom_i;
static M4 IDM;
/* сеть (net.inc): 0 одиночная игра, 1 хозяин, 2 клиент; хуки вызываются из логики игры */
static int net_role, net_nosend, net_quiet;
static int net_cheat_perm = 1, net_cheats_allowed = 1;       /* разрешение на читы в сетевой игре; хост выдаёт его сам */
#define CHEATS_ON (opt[O_CHEATS] && net_cheat_perm)
static void net_snd3(int id, V3 p, float vol);
#define snd3(id, p, v) net_snd3((id), (p), (v))
static void net_ev_explode(V3 p, float rad, int owner);
static void net_ev_stun(V3 p, int owner);
static void net_ev_cloud(int kind, V3 p, float r, float life, int owner);
static void net_ev_glass(int i);
static void net_ev_sound(int id, V3 p, float vol, int skip);
static void net_ev_text(const char *s);
static void net_ev_kill(int ai, int vi, int head);
static void net_ev_hurt(int vi, int ai);
static void net_ev_refill(int i);
static void net_note_shot(float yaw, float pitch);
static void net_note_throw(void);
static void net_on_deploy(void);
static void start_match(void);

static void feed_add(const char *s) {
    if (net_role == 1 && !net_quiet) net_ev_text(s);
    for (int i = 4; i > 0; i--) { memcpy(feedl[i], feedl[i-1], 64); feedt[i] = feedt[i-1]; }
    snprintf(feedl[0], 64, "%s", s); feedt[0] = 5;
}
static void add_part(V3 p, V3 v, float life, float size, uint32_t col) {
    Part *q = &parts[part_i]; part_i = (part_i + 1) % 800;
    q->p = p; q->v = v; q->life = life; q->size = size; q->col = col; q->kind = 0;
}
static void add_fx(int kind, V3 p, V3 v, float life, float size, uint32_t col) {
    add_part(p, v, life, size, col); parts[(part_i + 799) % 800].kind = kind;
}
static V3 eye_pos(const Ent *e) { return v3(e->p.x, e->p.y + e->h - 0.2f, e->p.z); }
static V3 aim_dir(float yaw, float pitch) {
    return v3(sinf(yaw) * cosf(pitch), sinf(pitch), -cosf(yaw) * cosf(pitch));
}
static void step_sound(Ent *e, float vol) {
    int ph = (int)floorf(e->walk / PI);
    if (ph != e->last_step) { e->last_step = ph; if (e->on_ground && e->speed_now > 4.0f && e->h > 1.5f) ai_noise(e, 13); if (e->on_ground && e->speed_now > 1.5f) snd3(e->wet ? S_WADE : S_STEP, e->p, e->wet ? vol * 1.6f : vol); }
}

/* ============ движение и физика ============ */
/* опускает персонажа до опоры, которая не дальше dist под ним; 0 - опоры нет */
static int settle(Ent *e, float to) {
    if (!collides(e->p.x, to, e->p.z, e->h)) return 0;
    float lo = to, hi = e->p.y;
    for (int k = 0; k < 12; k++) { float mid = (lo + hi) * 0.5f; if (collides(e->p.x, mid, e->p.z, e->h)) lo = mid; else hi = mid; }
    e->p.y = hi; return 1;
}
static void move_axis(Ent *e, float *coord, float d, float *vel, int fly) {
    if (d == 0) return;
    float old = *coord; *coord += d;
    if (!collides(e->p.x, e->p.y, e->p.z, e->h)) return;
    if (!fly && (e->on_ground || e->swim) && !collides(e->p.x, e->p.y + STEPUP, e->p.z, e->h)) {   /* ступенька */
        float y = e->p.y; e->p.y += STEPUP;
        if (!settle(e, y)) e->p.y = y + STEPUP;
        return;
    }
    *coord = old; *vel = 0;
}
static void move_ent(Ent *e, float mx, float mz, int fly) {
    move_axis(e, &e->p.x, mx, &e->vx, fly);
    move_axis(e, &e->p.z, mz, &e->vz, fly);
    e->p.x = clampf(e->p.x, -g_half_x, g_half_x);     /* рокет-джампом не улететь за карту */
    e->p.z = clampf(e->p.z, -g_half_y, g_half_y);
}
static void phys_y(Ent *e, float dt) {
    if (e->on_ground && e->vy <= 0) {                 /* не подпрыгиваем на лестницах при спуске */
        if (settle(e, e->p.y - STEPUP)) { e->vy = 0; return; }
        e->on_ground = 0;
    }
    e->vy -= (opt[O_GRAV] ? 13.0f : 25.0f) * dt;
    float ny = e->p.y + e->vy * dt;
    if (!collides(e->p.x, ny, e->p.z, e->h)) { e->p.y = ny; e->on_ground = 0; return; }
    settle(e, ny);
    if (e->vy < 0) e->on_ground = 1;
    e->vy = 0;
}
static void splash(V3 p, float power) {
    int n = (int)clampf(6 + power * 5, 6, 40);
    for (int k = 0; k < n; k++)
        add_part(v3(p.x + frange(-0.3f,0.3f), p.y + 0.05f, p.z + frange(-0.3f,0.3f)),
                 v3(frange(-1.8f,1.8f), frange(1.0f, 2.5f + power * 0.6f), frange(-1.8f,1.8f)), frange(0.35f, 0.8f), frange(0.025f, 0.07f), k & 1 ? 0xDDF6FF : 0x8FD0E8);
    snd3(power > 1.5f ? S_SPLASH : S_WADE, p, clampf(0.4f + power * 0.2f, 0.4f, 1.3f));
}
/* вода: где персонаж относительно поверхности; плеск при входе */
static void water_state(Ent *e, float dt) {
    float depth = water_level(e->p.x, e->p.z) - e->p.y;
    int wet = depth > 0.05f;
    if (wet && !e->wet && e->vy < -2.5f) splash(v3(e->p.x, e->p.y + depth, e->p.z), -e->vy * 0.4f);
    e->wet = wet;
    if (e->vault > 0) e->vault -= dt;
    e->swim = !e->fly && e->vault <= 0 && depth > (e->swim ? 0.9f : 1.15f);
    if (e->swim) {
        e->stroke_t -= dt;
        if (e->stroke_t <= 0 && hypotf(e->vx, e->vz) > 1.0f) { e->stroke_t = 0.75f; snd3(S_SWIM, e->p, e == &E[0] ? 0.8f : 0.6f); }
    }
}
/* плавание: выталкивает на поверхность; up: 1 - всплывать, -1 - нырять */
static void water_phys(Ent *e, int up, float dirx, float dirz, float dt) {
    float L = water_level(e->p.x, e->p.z), rest = L - 1.35f;
    float want = up < 0 ? -3.0f : (up > 0 && e->p.y < rest - 0.1f ? 3.0f : clampf((rest - e->p.y) * 2.5f, -1.2f, 1.6f));
    e->vy += (want - e->vy) * fminf(1, (e->vy < -5 ? 8.0f : 4.5f) * dt);
    float ny = e->p.y + e->vy * dt;
    if (!collides(e->p.x, ny, e->p.z, e->h)) { e->p.y = ny; e->on_ground = 0; }
    else { settle(e, ny); e->on_ground = e->vy < 0; e->vy = 0; }
    /* у берега или настила: подтянуться и выбраться */
    if (up > 0 && e->p.y > L - 1.9f && (dirx || dirz)) {
        float px = e->p.x + dirx * 0.5f, pz = e->p.z + dirz * 0.5f;
        if (!collides(px, e->p.y, pz, e->h)) return;
        for (float dy = 0.25f; dy <= 3.0f && e->p.y + dy <= L + 1.3f; dy += 0.25f)
            if (!collides(px, e->p.y + dy, pz, e->h)) {
                e->vy = sqrtf(2 * (opt[O_GRAV] ? 13.0f : 25.0f) * (dy + 0.35f)); e->vault = 0.6f; e->swim = 0; e->on_ground = 0;
                splash(v3(e->p.x, L, e->p.z), 1.0f); return;
            }
    }
}
/* скорость меняется не мгновенно: есть разгон и инерция */
static void steer_vel(Ent *e, float wx, float wz, float accel, float dt) {
    float dx = wx - e->vx, dz = wz - e->vz, d = sqrtf(dx*dx + dz*dz), step = accel * dt;
    if (d <= step) { e->vx = wx; e->vz = wz; } else { e->vx += dx / d * step; e->vz += dz / d * step; }
}
static float ray_aabb(V3 o, V3 d, V3 mn, V3 mx) {
    float t0 = 0, t1 = 1e30f;
    float oo[3] = {o.x,o.y,o.z}, dd[3] = {d.x,d.y,d.z}, a[3] = {mn.x,mn.y,mn.z}, b[3] = {mx.x,mx.y,mx.z};
    for (int i = 0; i < 3; i++) {
        if (fabsf(dd[i]) < 1e-8f) { if (oo[i] < a[i] || oo[i] > b[i]) return -1; }
        else {
            float u = (a[i]-oo[i]) / dd[i], v = (b[i]-oo[i]) / dd[i];
            if (u > v) { float t = u; u = v; v = t; }
            if (u > t0) t0 = u;
            if (v < t1) t1 = v;
            if (t0 > t1) return -1;
        }
    }
    return t0;
}
/* ============ цели: флаги, точки, аптечки, батуты ============ */
#define MODE_ZOMBIE 3
#define MODE_CTF 4
#define MODE_DOM 5
static int score_limit;                /* 0 - без конца */
#define POINT_R 6.0f
enum { F_HOME, F_CARRIED, F_DROPPED };
typedef struct { V3 home, p; int state, carrier; float drop_t; } Flag;
typedef struct { V3 p; int owner; float c; } CPoint;   /* c: +1 синие, -1 красные */
static Flag flags[2];
static CPoint cps[3];
static float item_cd[MAX_ITEMS], dom_acc;
static int winner = -1; static float end_t, obj_t;
static int st_takes, st_caps, st_points;

static V3 w3(MapPt m) { return v3(m.x, m.z, m.y); }
static void obj_reset(void) {
    for (int t = 0; t < 2; t++) { flags[t].home = flags[t].p = w3(g_flag[t]); flags[t].state = F_HOME; flags[t].carrier = -1; }
    for (int k = 0; k < 3; k++) { cps[k].p = w3(g_point[k]); cps[k].owner = -1; cps[k].c = 0; }
    memset(item_cd, 0, sizeof item_cd);
    winner = -1; end_t = 0; dom_acc = 0; obj_t = 0; st_takes = st_caps = st_points = 0;
}
static int carries_flag(int i) {
    return mode == MODE_CTF && flags[1 - E[i].team].state == F_CARRIED && flags[1 - E[i].team].carrier == i;
}
static int near_pt(const Ent *e, V3 p, float r) {
    float dx = e->p.x - p.x, dz = e->p.z - p.z;
    return dx*dx + dz*dz < r*r && fabsf(e->p.y - p.y) < 3.0f;
}
static void apply_pads(Ent *e) {
    if (!e->on_ground || e->fly) return;
    for (int k = 0; k < g_pad_count; k++) {
        const JumpPad *j = &g_pads[k];
        float dx = e->p.x - j->x, dz = e->p.z - j->y;
        if (dx*dx + dz*dz < 1.7f && fabsf(e->p.y - j->z) < 0.6f) {
            e->vy = j->up; e->kvx = j->vx; e->kvz = j->vy; e->on_ground = 0;
            if (e == &E[0]) snd2(S_PAD, 0.7f); else snd3(S_PAD, e->p, 0.8f);
            return;
        }
    }
}
static void items_update(float dt) {
    for (int k = 0; k < g_item_count; k++) {
        if (item_cd[k] > 0) { item_cd[k] -= dt; continue; }
        V3 p = v3(g_items[k].x, g_items[k].z, g_items[k].y);
        for (int i = 0; i < nent; i++) {
            Ent *e = &E[i];
            if (!e->active || !e->alive || e->kind || !near_pt(e, p, 1.5f)) continue;
            if (g_items[k].type == ITEM_HEALTH) {
                if (e->hp >= 100) continue;
                e->hp = e->hp + 50 > 100 ? 100 : e->hp + 50;
            } else {
                int need = e->gren < 3;
                for (int w = 0; w < NW; w++) if (e->ammo[w] < W[w].mag) need = 1;
                if (!need) continue;
                for (int w = 0; w < NW; w++) e->ammo[w] = W[w].mag;
                e->gren = 3; e->reloading = 0;
                if (e->remote) net_ev_refill(i);
            }
            item_cd[k] = 15;
            if (i == 0) snd2(S_PICKUP, 0.8f); else snd3(S_PICKUP, p, 0.6f);
            break;
        }
    }
}
static void end_match(int t) {
    winner = t; end_t = 7;
    feed_add(t ? "RED TEAM WINS!" : "BLUE TEAM WINS!");
    snd2(t == E[0].team ? S_FLAG_CAP : S_POINT_LOST, 0.9f);
}
static void flag_msg(const char *what, int flag_team) {
    char t[64]; snprintf(t, sizeof t, "%s FLAG %s", flag_team ? "RED" : "BLUE", what); feed_add(t);
}
static void ctf_update(float dt) {
    for (int t = 0; t < 2; t++) {
        Flag *f = &flags[t];
        if (f->state == F_CARRIED) {
            Ent *c = &E[f->carrier];
            f->p = c->p;
            if (!c->alive) { f->state = F_DROPPED; f->drop_t = 20; f->carrier = -1; flag_msg("DROPPED", t); snd2(S_FLAG_DROP, 0.6f); continue; }
            if (f->carrier == 0) c->fly = 0;
            /* захват засчитывается, только если свой флаг на месте */
            if (flags[1 - t].state == F_HOME && near_pt(c, flags[1 - t].home, 2.5f)) {
                score[c->team]++; st_caps++; flag_msg("CAPTURED", t); snd2(c->team == E[0].team ? S_FLAG_CAP : S_POINT_LOST, 0.9f);
                f->state = F_HOME; f->p = f->home; f->carrier = -1;
                if (score_limit && score[c->team] >= score_limit) end_match(c->team);
            }
            continue;
        }
        if (f->state == F_DROPPED) {
            f->drop_t -= dt;
            if (f->drop_t <= 0) { f->state = F_HOME; f->p = f->home; flag_msg("RETURNED", t); continue; }
        }
        for (int i = 0; i < nent; i++) {
            Ent *e = &E[i];
            if (!e->active || !e->alive || !near_pt(e, f->p, 2.0f)) continue;
            if (e->team != t) {
                f->state = F_CARRIED; f->carrier = i; st_takes++; e->hp = e->maxhp; flag_msg("TAKEN", t); snd2(S_FLAG_TAKE, 0.8f); break;
            } else if (f->state == F_DROPPED) {
                f->state = F_HOME; f->p = f->home; flag_msg("RETURNED", t); snd2(S_UI2, 0.8f); break;
            }
        }
    }
}
static void dom_update(float dt) {
    for (int k = 0; k < 3; k++) {
        CPoint *cp = &cps[k];
        int n[2] = {0, 0};
        for (int i = 0; i < nent; i++) if (E[i].active && E[i].alive && near_pt(&E[i], cp->p, POINT_R)) n[E[i].team]++;
        float before = cp->c;
        if (n[0] && !n[1]) cp->c = fminf(1, cp->c + 0.17f * (n[0] > 3 ? 3 : n[0]) * dt);
        else if (n[1] && !n[0]) cp->c = fmaxf(-1, cp->c - 0.17f * (n[1] > 3 ? 3 : n[1]) * dt);
        else if (!n[0] && !n[1]) { float rest = cp->owner < 0 ? 0 : (cp->owner ? -1.0f : 1.0f); cp->c += clampf(rest - cp->c, -0.1f * dt, 0.1f * dt); }
        int old = cp->owner;
        if (cp->c >= 1) cp->owner = 0;
        else if (cp->c <= -1) cp->owner = 1;
        else if ((cp->owner == 0 && before > 0 && cp->c <= 0) || (cp->owner == 1 && before < 0 && cp->c >= 0)) cp->owner = -1;
        if (cp->owner != old) {
            char t[64];
            if (cp->owner >= 0) { st_points++; snprintf(t, sizeof t, "%s TOOK POINT %c", cp->owner ? "RED" : "BLUE", 'A' + k); snd2(cp->owner == E[0].team ? S_POINT : S_POINT_LOST, 0.7f); }
            else snprintf(t, sizeof t, "POINT %c NEUTRAL", 'A' + k);
            feed_add(t);
        }
    }
    dom_acc += dt;
    while (dom_acc >= 1) {
        dom_acc -= 1;
        for (int k = 0; k < 3; k++) if (cps[k].owner >= 0) score[cps[k].owner]++;
        if (score_limit && (score[0] >= score_limit || score[1] >= score_limit)) { end_match(score[1] > score[0]); break; }
    }
}
static void obj_update(float dt) {
    obj_t += dt;
    items_update(dt);
    if (winner >= 0) return;
    if (mode == MODE_CTF) ctf_update(dt);
    else if (mode == MODE_DOM) dom_update(dt);
}
/* куда идти боту: цель режима и радиус, внутри которого он держит позицию */
static int dom_pick[MAXE];
static V3 obj_goal(int i, float *rad) {
    const Ent *e = &E[i]; int t = e->team, r = i % (nent / 2);
    *rad = 3;
    if (mode == MODE_CTF) {
        const Flag *mine = &flags[t], *their = &flags[1 - t];
        int defender = r == 1;   /* один защитник, остальные атакуют */
        if (carries_flag(i)) { *rad = 1; return mine->home; }
        if (mine->state == F_DROPPED && (defender || near_pt(e, mine->p, 30))) { *rad = 1; return mine->p; }
        if (mine->state == F_CARRIED && (defender || r % 2 == 0)) return E[mine->carrier].p;
        if (defender) { *rad = 8; return mine->home; }
        if (their->state == F_CARRIED) { *rad = 6; return E[their->carrier].p; }
        *rad = 1;
        /* атакующие расходятся по трём направлениям: A, центр, C */
        int lane = r % 3; float side = t ? -1.0f : 1.0f;
        if (lane != 1 && e->p.z * side > -2) return v3(cps[lane].p.x, cps[lane].p.y, -4 * side);
        return their->p;
    }
    int best = 1; float bs = 1e9f;
    for (int k = 0; k < 3; k++) {
        const CPoint *cp = &cps[k];
        int held = cp->owner == t && (t ? cp->c <= -1 : cp->c >= 1);
        int allies = 0, attacked = 0;
        for (int j = 1; j < nent; j++) if (j != i && E[j].active && E[j].alive && E[j].team == t && dom_pick[j] == k) allies++;
        for (int j = 0; j < nent; j++) if (E[j].active && E[j].alive && E[j].team != t && near_pt(&E[j], cp->p, POINT_R)) attacked = 1;
        float sc = hypotf(cp->p.x - e->p.x, cp->p.z - e->p.z) + (held && !attacked ? 150.0f : 0.0f) - (attacked && cp->owner == t ? 70.0f : 0.0f)
                 + allies * 28.0f + ((r + k) % 3) * 18.0f - (dom_pick[i] == k ? 45.0f : 0.0f);
        if (sc < bs) { bs = sc; best = k; }
    }
    dom_pick[i] = best;
    *rad = POINT_R - 1;
    return cps[best].p;
}

/* ============ бой ============ */
static void nm(int i, char *buf, size_t n) {
    if (i == 0) snprintf(buf, n, "You");
    else if (E[i].kind) snprintf(buf, n, "Zombie");
    else snprintf(buf, n, "%s%d", E[i].team ? "RED-" : "BLU-", i);
}
static void damage(int vi, int ai, float dm, int head) {
    if (net_role == 2) return;                      /* урон считает хозяин */
    Ent *v = &E[vi];
    if (!v->alive || v->prot > 0) return;
    if (carries_flag(vi)) dm *= 0.55f;   /* несущий флаг получает меньше урона */
    ai_hurt(vi, ai);
    v->hp -= (int)ceilf(dm);
    if (v->remote) net_ev_hurt(vi, ai);
    if (vi == 0 && ai != 0) { hurt_ang = atan2f(E[ai].p.x - v->p.x, -(E[ai].p.z - v->p.z)); hurt_t = 1.2f; }
    if (vi == 0) { camfx_hurt(ai != vi ? sinf(hurt_ang - v->yaw) : 0);
        dmg_flash = 0.7f; snd2(S_HURT, 0.8f); }
    if (v->hp <= 0) {
        v->hp = 0; v->alive = 0; v->dead_t = 0; v->deaths++;
        v->respawn = (vi == 0) ? (mode >= MODE_ZOMBIE ? 5.0f : 3.0f) : (mode == MODE_ZOMBIE ? 8.0f : (mode >= MODE_CTF ? 6.0f : 4.0f));
        if (vi == 0) snd2(S_DEATH, 0.8f); else snd3(v->kind ? S_GROAN : S_DEATH, v->p, 0.8f);
        if (ai != vi) { E[ai].kills++; if (mode < MODE_CTF) score[E[ai].team]++;
            if (mode < MODE_ZOMBIE && score_limit && score[E[ai].team] >= score_limit && winner < 0) end_match(E[ai].team);
            if (ai == 0) killmark = 0.5f;
        }
        char a[24], b[24], t[64]; nm(ai, a, sizeof a); nm(vi, b, sizeof b);
        if (!(E[vi].kind)) { snprintf(t, sizeof t, "%s > %s%s", a, b, head ? " HS" : ""); net_ev_kill(ai, vi, head); net_quiet++; feed_add(t); net_quiet--; }
    }
}
/* ---------- стёкла ---------- */
static void glass_shatter(int i) {
    Pane *g = &g_glass[i]; g->alive = 0; net_ev_glass(i);
    V3 c = v3((g->x0 + g->x1) / 2, (g->y0 + g->y1) / 2, (g->z0 + g->z1) / 2);
    for (int k = 0; k < 16; k++)
        add_part(v3(frange(g->x0, g->x1), frange(g->y0, g->y1), frange(g->z0, g->z1)), v3(frange(-1.5f,1.5f), frange(-0.5f,2), frange(-1.5f,1.5f)),
                 frange(0.5f, 1.2f), frange(0.02f, 0.06f), k & 1 ? 0xBFE6F5 : 0xEAF8FF);
    snd3(S_GLASS, c, 0.9f);
}
static void glass_shoot(V3 o, V3 d, float len) {
    for (int i; (i = glass_ray(o, d, len, NULL)) >= 0; ) glass_shatter(i);   /* пуля идёт дальше */
}
static void glass_blast(V3 p, float rad) {
    for (int i = 0; i < g_glass_count; i++) {
        const Pane *g = &g_glass[i]; if (!g->alive) continue;
        V3 n = v3(clampf(p.x, g->x0, g->x1), clampf(p.y, g->y0, g->y1), clampf(p.z, g->z0, g->z1)), dv = vsub(n, p);
        float d = vlen(dv); if (d > rad) continue;
        if (d > 0.6f && ray_world(p, vmul(dv, 1.0f / d), d) < d - 0.5f) continue;
        glass_shatter(i);
    }
}
static void draw_glass(Batch *b, V3 eye) {
    for (int i = 0; i < g_glass_count; i++) {
        const Pane *g = &g_glass[i]; if (!g->alive) continue;
        V3 c = v3((g->x0 + g->x1) / 2, (g->y0 + g->y1) / 2, (g->z0 + g->z1) / 2), h = v3((g->x1 - g->x0) / 2, (g->y1 - g->y0) / 2, (g->z1 - g->z0) / 2);
        float d = vlen(vsub(c, eye)); if (d > 110) continue;
        bbox(b, &IDM, c, h, 0x9FD8EE, 0.28f);
        if (d < 30) {                                                     /* блики, чтобы стекло читалось */
            int along_x = h.x > h.z;
            for (int k = 0; k < 2; k++) {
                float u = k ? 0.25f : -0.3f;
                bbox(b, &IDM, v3(c.x + (along_x ? u * h.x : 0), c.y + (k ? -0.2f : 0.25f) * h.y, c.z + (along_x ? 0 : u * h.z)),
                     v3(along_x ? 0.03f : h.x * 1.2f, h.y * 0.45f, along_x ? h.z * 1.2f : 0.03f), 0xFFFFFF, 0.3f);
            }
        }
    }
}
static void add_boom(V3 p, float r) { Boom *b = &booms[boom_i]; boom_i = (boom_i + 1) % 16; b->p = p; b->t = 0; b->r = r; }
static void explode(V3 p, float rad, float dmg, int owner) {
    if (!net_nosend) net_ev_explode(p, rad, owner);
    snd3(S_EXPLODE, p, 1.2f);
    glass_blast(p, rad * 0.9f);
    {   /* оглушение: чем ближе и открытее взрыв, тем сильнее */
        V3 ear = eye_pos(&E[0]), dv = vsub(p, ear); float d = vlen(dv), R = 13.0f;
        if (E[0].alive && d < R) {
            float k = clampf((1 - d / R) * 1.5f, 0, 1);
            if (d > 0.8f && ray_world(ear, vmul(dv, 1.0f / d), d) < d - 0.6f) k *= 0.35f;
            audio_blast(owner == 0 ? k * 0.45f : k);
            blind = fmaxf(blind, owner == 0 ? k * 0.5f : fminf(1, k * 1.15f));
        }
    }
    for (int j = 0; j < nent; j++) {
        Ent *t = &E[j];
        if (!t->active || !t->alive) continue;
        if (j != owner && t->team == E[owner].team) continue;
        V3 c = v3(t->p.x, t->p.y + t->h * 0.5f, t->p.z), dv = vsub(c, p);
        float d = vlen(dv); if (d > rad) continue;
        if (d > 0.6f && ray_world(p, vmul(dv, 1.0f / d), d) < d - 0.5f) continue;
        float f = 1 - d / rad;
        damage(j, owner, dmg * f * (j == owner ? (opt[O_SELF] ? 0.0f : 0.3f) : 1.0f), 0);
        V3 n = d > 0.01f ? vmul(dv, 1.0f / d) : v3(0,1,0);
        if (t->vy < 0 && n.y > -0.2f) t->vy = 0;          /* в полёте взрыв гасит падение и подбрасывает */
        float kick = j == owner ? sqrtf(f) : f;
        t->kvx += n.x * kick * 16; t->kvz += n.z * kick * 16; t->vy += n.y * kick * 12 + kick * 4; t->on_ground = 0;
    }
    add_boom(p, rad);
    for (int k = 0; k < 40; k++)
        add_part(p, v3(frange(-7,7), frange(0,8), frange(-7,7)), frange(0.4f, 1.0f), frange(0.06f, 0.16f),
                 k % 3 == 0 ? 0xFFB300 : (k % 3 == 1 ? 0xFF6D00 : 0x555555));
    float dd = vlen(vsub(p, eye_pos(&E[0])));
    camfx_shake(fmaxf(0, 1 - dd / 20.0f) * 0.9f);
    for (int k = 0; k < 14; k++) add_fx(1, p, v3(frange(-2.5f,2.5f), frange(0,2.5f), frange(-2.5f,2.5f)), frange(0.8f, 1.8f), frange(0.1f, 0.2f), k & 1 ? 0x6B625B : 0x8D857C);
}
static int slot_weapon(const Ent *e, int s) {
    for (int k = 0; k < SL_N[s]; k++) if (e->loadout & (1 << SL[s][k])) return SL[s][k];
    return -1;
}
#include "extras.inc"
static void spawn_proj(int type, V3 p, V3 v, int owner, float life, float rad, float dmg) {
    if (net_role == 2) return;                      /* снаряды ведёт хозяин */
    for (int i = 0; i < 64; i++) if (!pr[i].active) {
        pr[i].active = 1; pr[i].type = type; pr[i].p = p; pr[i].v = v; pr[i].owner = owner; pr[i].beep = 99;
        pr[i].team = E[owner].team; pr[i].life = life; pr[i].radius = rad; pr[i].dmg = dmg; pr[i].wp = E[owner].weapon; return;
    }
}
static void proj_update(float dt) {
    for (int k = 0; k < 64; k++) {
        Proj *q = &pr[k]; if (!q->active) continue;
        q->life -= dt;
        {   float L = water_level(q->p.x, q->p.z);
            if (q->p.y > L && q->p.y + q->v.y * dt <= L) splash(v3(q->p.x, L, q->p.z), 2.5f);
        }
        if (q->type == PR_ARROW) {
            q->v.y -= 7.0f * dt;
            float sp = vlen(q->v), dist = sp * dt; V3 dn = vmul(q->v, 1.0f / sp);
            float tw = ray_world(q->p, dn, dist), te = dist; int hi = -1;
            glass_shoot(q->p, dn, fminf(dist, tw));
            for (int j = 0; j < nent; j++) {
                Ent *t = &E[j]; if (!t->active || !t->alive || t->team == q->team) continue;
                float tt = ray_aabb(q->p, dn, v3(t->p.x-RAD, t->p.y, t->p.z-RAD), v3(t->p.x+RAD, t->p.y+t->h, t->p.z+RAD));
                if (tt >= 0 && tt < te) { te = tt; hi = j; }
            }
            if (tw < dist || hi >= 0 || q->life <= 0) {
                V3 at = vadd(q->p, vmul(dn, fmaxf(0, fminf(tw, te) - 0.1f)));
                if (hi >= 0 && te <= tw) {
                    int head = at.y > E[hi].p.y + E[hi].h - 0.3f * E[hi].scale;
                    damage(hi, q->owner, q->dmg * (head ? 2.0f : 1.0f), head);
                    if (q->owner == 0) { hitmark = 0.25f; hit_head = head; snd2(head ? S_HEAD : S_HIT, 0.7f); }
                    at.y = E[hi].p.y + 0.1f;
                } else at.y = fmaxf(world_surface(at.x, at.z, at.y + 0.2f), at.y - 1.5f);
                add_cloud(CL_ACID, at, q->radius, 5.0f, q->owner);
                snd3(S_ACID, at, 1.0f); q->active = 0; continue;
            }
            q->p = vadd(q->p, vmul(q->v, dt));
        } else if (q->type == PR_ROCKET) {
            float sp = vlen(q->v), dist = sp * dt; V3 dn = vmul(q->v, 1.0f / sp);
            float tw = ray_world(q->p, dn, dist), te = dist; int hi = -1;
            glass_shoot(q->p, dn, fminf(dist, tw));
            for (int j = 0; j < nent; j++) {
                Ent *t = &E[j]; if (!t->active || !t->alive || t->team == q->team) continue;
                float tt = ray_aabb(q->p, dn, v3(t->p.x-RAD, t->p.y, t->p.z-RAD), v3(t->p.x+RAD, t->p.y+t->h, t->p.z+RAD));
                if (tt >= 0 && tt < te) { te = tt; hi = j; }
            }
            if (tw < dist || hi >= 0 || q->life <= 0) {
                explode(vadd(q->p, vmul(dn, fmaxf(0, fminf(tw, te) - 0.15f))), q->radius, q->dmg, q->owner);   /* чуть перед стеной: взрыв не "внутри" неё */ q->active = 0; continue;
            }
            q->p = vadd(q->p, vmul(q->v, dt));
            add_part(q->p, v3(frange(-0.5f,0.5f), frange(0,1), frange(-0.5f,0.5f)), 0.5f, 0.06f, 0xBBBBBB);
        } else {
            q->v.y -= (q->type == 1 ? 12.0f : 20.0f) * dt;
            {   float sp = vlen(q->v); if (sp > 1.0f) glass_shoot(q->p, vmul(q->v, 1.0f / sp), sp * dt); }
            V3 np = q->p; np.x += q->v.x * dt; if (pcol(np)) q->v.x *= -0.5f; else q->p.x = np.x;
            np = q->p; np.z += q->v.z * dt; if (pcol(np)) q->v.z *= -0.5f; else q->p.z = np.z;
            np = q->p; np.y += q->v.y * dt;
            if (pcol(np)) { q->v.y *= -0.45f; q->v.x *= 0.85f; q->v.z *= 0.85f; if (fabsf(q->v.y) < 1.0f) q->v.y = 0; }
            else q->p.y = np.y;
            int bp_ = (int)(q->life * 8);
            if (bp_ != q->beep) { q->beep = bp_; if (q->life < 0.8f) snd3(S_BEEP, q->p, 0.6f); }
            int boom = q->life <= 0;
            if (q->type == 1) for (int j = 0; j < nent && !boom; j++) {
                Ent *t = &E[j]; if (!t->active || !t->alive || t->team == q->team) continue;
                if (fabsf(q->p.x - t->p.x) < RAD + 0.2f && fabsf(q->p.z - t->p.z) < RAD + 0.2f && q->p.y > t->p.y && q->p.y < t->p.y + t->h) boom = 1;
            }
            if (boom) {
                if (q->type == PR_SMOKE) { add_cloud(CL_SMOKE, q->p, 4.6f, 15.0f, q->owner); snd3(S_HISS, q->p, 1.0f); }
                else if (q->type == PR_STUN) stun_burst(q->p, q->owner);
                else if (q->type == PR_FRAG) frag_burst(q->p, q->owner);
                else explode(q->p, q->radius, q->dmg, q->owner);
                q->active = 0;
            }
        }
    }
}
static V3 player_muzzle(void);
static V3 ent_muzzle(const Ent *e);
static float ent_drop(const Ent *e);
static V3 view_to_world(V3 q);
static M4 gun_matrix(void);
static void fire_weapon(Ent *s, int si, V3 o, float yaw, float pitch, float spreadMul, float dmgMul) {
    const Wpn *w = &W[s->weapon];
    V3 f = aim_dir(yaw, pitch);
    V3 right = vnorm(vcross(f, v3(0,1,0)));
    V3 up = vcross(right, f);
    V3 muzzle = si == 0 ? player_muzzle() : (s->kind ? o : ent_muzzle(s));
    {   /* дуло не должно торчать сквозь стену */
        V3 md = vsub(muzzle, o); float ml = vlen(md);
        float mt = ray_world(o, vmul(md, 1 / ml), ml);
        if (mt < ml) muzzle = vadd(o, vmul(md, fmaxf(0, mt - 0.15f) / ml));
    }
    if (si == 0) { snd2(s->weapon, 0.75f); net_ev_sound(s->weapon, muzzle, 1.0f, 0); } else snd3(s->weapon, muzzle, 1.0f);
    ai_noise(s, s->weapon == WP_SILENT || s->weapon == WP_XBOW ? 9.0f : (s->weapon == 5 || s->weapon == 7 || s->weapon == WP_RPG ? 60.0f : 42.0f));
    /* ракета в пустоту под собой тоже толкает: рокет-джамп в воздухе */
    if (w->kind == K_ROCKET && si == 0 && !s->on_ground && !s->fly && f.y < -0.35f && ray_world(o, f, w->radius) >= w->radius - 0.01f) {
        if (s->vy < 0) s->vy = 0;
        s->vy += -f.y * 11.0f; s->kvx -= f.x * 10.0f; s->kvz -= f.z * 10.0f;
    }
    if (w->kind != K_HIT) {
        float a = frand() * 2 * PI, r = sqrtf(frand()) * w->spread * spreadMul;
        V3 d = vnorm(vadd(f, vadd(vmul(right, cosf(a) * r), vmul(up, sinf(a) * r))));
        float aim = ray_world(o, d, 80);
        for (int j = 0; j < nent; j++) {
            Ent *t = &E[j];
            if (j == si || !t->active || !t->alive || t->team == s->team) continue;
            float tt = ray_aabb(o, d, v3(t->p.x-RAD, t->p.y, t->p.z-RAD), v3(t->p.x+RAD, t->p.y+t->h, t->p.z+RAD));
            if (tt >= 0 && tt < aim) aim = tt;
        }
        if (w->kind == K_GREN) aim = fmaxf(aim, 6);
        if (aim > 1.6f) d = vnorm(vsub(vadd(o, vmul(d, aim)), muzzle));
        spawn_proj(w->kind == K_ROCKET ? PR_ROCKET : (w->kind == K_GREN ? PR_GL : PR_ARROW), muzzle, vmul(d, w->pspeed), si,
                   w->kind == K_ROCKET ? 5.0f : (w->kind == K_GREN ? 2.4f : 4.0f), w->radius, w->dmg * (w->kind == K_ARROW ? dmgMul : 1.0f));
        return;
    }
    int hit_snd = 0;
    if (s->weapon == WP_NAIL) {          /* гвоздь прошивает всех на пути, но не стены */
        float a = frand() * 2 * PI, r = sqrtf(frand()) * w->spread * spreadMul;
        V3 d = vnorm(vadd(f, vadd(vmul(right, cosf(a) * r), vmul(up, sinf(a) * r))));
        float end = ray_world(o, d, w->range);
        glass_shoot(o, d, end);
        if (end < w->range) for (int k = 0; k < 4; k++) add_part(vadd(o, vmul(d, end)), v3(frange(-2,2), frange(0,2), frange(-2,2)), 0.3f, 0.025f, 0xB0BEC5);
        for (int j = 0; j < nent; j++) {
            Ent *t = &E[j];
            if (j == si || !t->active || !t->alive || t->team == s->team) continue;
            float tt = ray_aabb(o, d, v3(t->p.x-RAD, t->p.y, t->p.z-RAD), v3(t->p.x+RAD, t->p.y+t->h, t->p.z+RAD));
            if (tt < 0 || tt >= end) continue;
            V3 hp = vadd(o, vmul(d, tt));
            int head = hp.y > t->p.y + t->h - 0.3f * t->scale;
            damage(j, si, w->dmg * (head ? 2.0f : 1.0f) * dmgMul, head);
            for (int k = 0; k < 3; k++) add_part(hp, v3(frange(-2,2), frange(0,3), frange(-2,2)), 0.4f, 0.035f, t->kind ? 0x3E7D1F : 0xB71C1C);
            if (si == 0) { hitmark = 0.25f; hit_head = head; hit_snd = head ? 2 : 1; }
        }
        Tr *t = &trs[tr_i]; tr_i = (tr_i + 1) % 96;
        t->a = muzzle; t->b = vadd(o, vmul(d, end)); t->life = 0.07f; t->mine = si == 0; t->from = si;
        if (hit_snd) snd2(hit_snd == 2 ? S_HEAD : S_HIT, 0.7f);
        return;
    }
    for (int p = 0; p < w->pellets; p++) {
        float a = frand() * 2 * PI, r = sqrtf(frand()) * w->spread * spreadMul;
        V3 d = vnorm(vadd(f, vadd(vmul(right, cosf(a) * r), vmul(up, sinf(a) * r))));
        float bt = ray_world(o, d, w->range);
        int hi = -1;
        for (int j = 0; j < nent; j++) {
            Ent *t = &E[j];
            if (j == si || !t->active || !t->alive || t->team == s->team) continue;
            float tt = ray_aabb(o, d, v3(t->p.x-RAD, t->p.y, t->p.z-RAD), v3(t->p.x+RAD, t->p.y+t->h, t->p.z+RAD));
            if (tt >= 0 && tt < bt) { bt = tt; hi = j; }
        }
        glass_shoot(o, d, bt);
        V3 hp = vadd(o, vmul(d, bt));
        {   float L = water_level(hp.x, hp.z);                 /* всплеск там, где пуля вошла в воду */
            if (o.y > L && hp.y < L && p < 3) {
                V3 in = vadd(o, vmul(d, bt * (o.y - L) / (o.y - hp.y)));
                splash(in, 0.3f);
            }
        }
        if (hi >= 0) {
            Ent *t = &E[hi];
            int head = hp.y > t->p.y + t->h - 0.3f * t->scale;
            float dm = w->dmg * (head ? 2.5f : 1.0f) * dmgMul * (1.0f - 0.6f * bt / w->range);
            damage(hi, si, dm, head);
            for (int k = 0; k < 5; k++) add_part(hp, v3(frange(-2,2), frange(0,3), frange(-2,2)), 0.5f, 0.04f, t->kind ? 0x3E7D1F : 0xB71C1C);
            if (si == 0) { hitmark = 0.25f; hit_head = head; hit_snd = head ? 2 : (hit_snd ? hit_snd : 1); }
        } else if (bt < w->range) {
            for (int k = 0; k < 4; k++) add_part(hp, v3(frange(-2,2), frange(0,3), frange(-2,2)), 0.4f, 0.03f, k & 1 ? 0xFFE082 : 0x555555);
        }
        if (hi < 0 && bt < w->range && frand() < 0.22f) snd3(S_RICO, hp, 0.55f);
        if (s->team != E[0].team && hi != 0 && E[0].alive && p == 0) {   /* свист пули мимо игрока */
            float along = clampf(vdot(vsub(lis_pos, o), d), 0, bt);
            V3 cp = vadd(o, vmul(d, along));
            if (along > 4 && vlen(vsub(cp, lis_pos)) < 2.5f) snd3(S_WHIZ, cp, 0.8f);
        }
        if (s->weapon != WP_SILENT) {
            Tr *t = &trs[tr_i]; tr_i = (tr_i + 1) % 96;
            t->a = muzzle; t->b = hp; t->life = 0.07f; t->mine = si == 0; t->from = si;
        }
    }
    if (hit_snd) snd2(hit_snd == 2 ? S_HEAD : S_HIT, 0.7f);
}
static void throw_grenade(int i, float pitch) {
    Ent *e = &E[i];
    if (e->gren <= 0 || e->gren_cd > 0 || !e->alive) return;
    V3 d = aim_dir(e->yaw, pitch + 0.15f);
    static const int PT[3] = {PR_FRAG, PR_SMOKE, PR_STUN};
    static const float FUSE[3] = {2.0f, 1.6f, 1.5f};
    spawn_proj(PT[e->gtype], vadd(eye_pos(e), vmul(d, 0.6f)), vadd(vmul(d, 17.0f), v3(0, 4, 0)), i, FUSE[e->gtype], 6.0f, 100);
    e->gren--; e->gren_cd = 1.0f;
    if (i == 0) net_note_throw();
    snd3(S_THROW, e->p, 0.9f);
    if (i == 0) vm_switch = 0.6f;
}
static void start_reload(Ent *e) {
    if (e->reloading || e->ammo[e->weapon] >= W[e->weapon].mag) return;
    e->reloading = 1; e->reload_total = e->reload_t = W[e->weapon].reload;
    if (e == &E[0]) snd2(S_RELOAD, 0.8f); else snd3(S_RELOAD, eye_pos(e), 0.8f);
}
static void weapon_tick(Ent *e, float dt) {
    if (e->fire_cd > 0) e->fire_cd -= dt;
    if (e->flash > 0) e->flash -= dt;
    if (e->prot > 0) e->prot -= dt;
    if (e->gren_cd > 0) e->gren_cd -= dt;
    if (e->atk_cd > 0) e->atk_cd -= dt;
    if (e->weapon == 6 && e->trig) e->spin = fminf(1, e->spin + 1.7f * dt); else e->spin = fmaxf(0, e->spin - 2.5f * dt);
    e->spin_ang += e->spin * dt * 35;
    if (e->reloading) {
        e->reload_t -= dt;
        if (e->reload_t <= 0) { e->reloading = 0; e->ammo[e->weapon] = W[e->weapon].mag; }
    }
}

/* ============ спаун, зомби, волны ============ */
static void respawn(int i) {
    Ent *e = &E[i]; int pick = -1;
    ai_reset(i);
    float best = -1e9f;
    for (int k = 0; k < g_spawn_count; k++) {
        if (g_spawns[k].team != e->team) continue;
        float nearest = 45, busy = 0;
        for (int j = 0; j < nent; j++) if (j != i && E[j].active && E[j].alive) {
            float d = hypotf(E[j].p.x - g_spawns[k].x, E[j].p.z - g_spawns[k].y);
            if (d < 1.2f) busy = 100;
            if (E[j].team != e->team && d < nearest) nearest = d;
        }
        float s = nearest + frand() * 14 - busy;
        if (s > best) { best = s; pick = k; }
    }
    e->p = v3(g_spawns[pick].x, g_spawns[pick].z, g_spawns[pick].y);
    e->hp = e->maxhp = 100; e->alive = 1; e->vy = 0; e->vx = e->vz = 0; e->unst_t = 0; e->kvx = e->kvz = 0; e->h = STANDH; e->scale = 1;
    e->yaw = e->team ? PI : 0; e->pitch = 0; e->punchp = e->punchy = 0;
    for (int k = 0; k < NW; k++) e->ammo[k] = W[k].mag;
    e->gren = 3; e->reloading = 0; e->prot = 1.5f; e->fire_cd = 0.4f; e->target = -1; e->tvis = 0;
    e->plen = e->pidx = 0; e->goal_t = 0; e->dead_t = 0; e->spin = 0; e->memt = 99;
    e->lastx = e->p.x; e->lastz = e->p.z;
    e->stun = 0; e->walk = frand() * 2 * PI;               /* шагают не в ногу */
    if (i == 0) {
        e->loadout = (1 << SL_PRIM[opt[O_LP]]) | (1 << SL_PIST[opt[O_LS]]) | (1 << SL_EXPL[opt[O_LX]]);
        e->gtype = opt[O_LG]; e->weapon = SL_PRIM[opt[O_LP]];
        cam_y = e->p.y + e->h - 0.2f; camfx_reset(); vm_switch = 1; gun_heat = 0; blind = 0; blind_hold = 0;
    } else {
        int prim = SL_PRIM[rand() % 9];
        e->loadout = (1 << prim) | (1 << SL_PIST[rand() % 5]) | (1 << SL_EXPL[rand() % 4]);
        e->weapon = prim;
        int g = rand() % 10; e->gtype = g < 6 ? 0 : (g < 8 ? 1 : 2);
    }
}
static void spawn_zombie(int i) {
    Ent *e = &E[i]; memset(e, 0, sizeof *e);
    int r = rand() % 100;
    e->ztype = (wave >= 3 && r < 8 + wave) ? 2 : ((wave >= 2 && r < 35) ? 1 : 0);
    e->kind = 1; e->team = 1; e->active = 1; e->alive = 1; e->target = -1;
    e->scale = e->ztype == 2 ? 1.35f : (e->ztype == 1 ? 0.92f : 1.0f);
    e->h = STANDH * e->scale;
    int base = e->ztype == 2 ? 300 + 30 * wave : (e->ztype == 1 ? 40 + 5 * wave : 60 + 8 * wave);
    e->hp = e->maxhp = (int)(base * DF[diff].zhp);
    float x = 0, z = 0, y = 0;
    for (int t = 0; t < 260; t++) {
        if (!rand_free(&x, &z, &y, 0)) break;
        float near_ = 1e9f; for (int j = 0; j < nent; j++) if (E[j].active && E[j].alive && E[j].team == 0) near_ = fminf(near_, hypotf(E[j].p.x - x, E[j].p.z - z));
        if (near_ > 28 && (near_ < 60 || t > 200)) break;
    }
    e->p = v3(x, y + 0.05f, z); e->skill = 0.5f; e->memt = 99; e->react = frange(0, 4);
}
static void start_wave(void) {
    wave++; zleft = 6 + wave * 3; if (zleft > 60) zleft = 60; zbreak = 0;
    char t[64]; snprintf(t, sizeof t, "WAVE %d", wave); feed_add(t);
    snd2(S_WAVE, 0.8f);
}
static void zombie_manager(float dt) {
    int alive = 0;
    for (int i = 4; i < MAXE; i++) if (E[i].active && E[i].alive) alive++;
    if (zbreak) { zbreak_t -= dt; if (zbreak_t <= 0) start_wave(); return; }
    if (zleft == 0 && alive == 0) { zbreak = 1; zbreak_t = 5; return; }
    zspawn_t -= dt;
    if (zleft > 0 && zspawn_t <= 0 && alive < 24) {
        for (int i = 4; i < MAXE; i++) if (!E[i].active) { spawn_zombie(i); zleft--; zspawn_t = 0.6f; break; }
    }
}

/* ============ игрок ============ */
/* гильза из затвора и дымок из ствола */
static void muzzle_fx(const Ent *e) {
    V3 f = aim_dir(e->yaw, e->pitch), r = vnorm(vcross(f, v3(0,1,0))), u = vcross(r, f);
    if (W[e->weapon].kind == K_HIT && e->weapon != 4 && e->weapon != WP_NAIL) {
        M4 gm = gun_matrix();
        V3 p = view_to_world(m_pt(&gm, v3(e->weapon == WP_DUAL && dual_left ? -0.345f : 0.035f, MUZ[e->weapon][0], -0.08f)));
        V3 v = vadd(v3(e->pvx, 0, e->pvz), vadd(vmul(r, frange(1.4f, 2.6f)), vadd(vmul(u, frange(1.0f, 2.2f)), vmul(f, frange(-0.4f, 0.4f)))));
        add_fx(2, p, v, 2.5f, e->weapon == 3 ? 0.022f : 0.015f, e->weapon == 3 ? 0xC0392B : 0xD4A537);
    }
    gun_heat = fminf(2, gun_heat + 0.12f + W[e->weapon].kick * 3);
    V3 p = player_muzzle();
    if (e->weapon != WP_XBOW) for (int k = 0; k < (gun_heat > 0.9f ? 2 : 1); k++)
        add_fx(1, p, vadd(vmul(f, frange(0.5f, 1.4f)), v3(frange(-0.2f,0.2f), frange(0,0.4f), frange(-0.2f,0.2f))), 0.6f, 0.018f, 0xCFCFCF);
}
static void switch_weapon(int k) {
    Ent *e = &E[0];
    if (!e->alive || k == e->weapon || k < 0 || k >= NW) return;
    e->weapon = k; e->reloading = 0; e->fire_cd = 0.35f; vm_switch = 1; fire_buf = 0;
    snd2(S_SWITCH, 0.8f);
}
/* разброс пуль игрока в радианах: ровно это значение идёт и в стрельбу, и в круг прицела */
static float spread_target(const Ent *e) {
    float s = W[e->weapon].spread;
    s += 0.013f * fminf(1.6f, e->speed_now / 6.0f);                 /* скорость передвижения */
    if (!e->on_ground && !e->swim && !e->fly) s += 0.032f;          /* в воздухе */
    if (e->swim) s += 0.010f;
    if (e->fly) s += 0.012f;
    s += fminf(0.028f, turn_rate * 0.0055f);                        /* резкий поворот камеры */
    s += bloom;                                                     /* разогрев от стрельбы */
    if (e->h < 1.5f) s *= 0.65f;                                    /* присед */
    if (e->weapon == 5) s = zoom_f > 0.6f ? s * 0.25f : s + 0.020f; /* снайперка точна только в прицеле */
    else s *= 1.0f - 0.6f * zoom_f;                                 /* прицеливание */
    return s;
}
static void autopilot_step(float dt);
/* клавиатура и мышь -> намерения; сенсорному управлению или сети хватит заменить только это */
static PlayerCmd cmd_from_keys(const Uint8 *k, int mdown, int mclick, int rmb, int gclick) {
    PlayerCmd c;
    c.fwd = (float)(k[SDL_SCANCODE_W] != 0) - (float)(k[SDL_SCANCODE_S] != 0);
    c.side = (float)(k[SDL_SCANCODE_D] != 0) - (float)(k[SDL_SCANCODE_A] != 0);
    c.jump = k[SDL_SCANCODE_SPACE] != 0; c.crouch = k[SDL_SCANCODE_C] != 0; c.down = k[SDL_SCANCODE_LCTRL] != 0;
    c.sprint = k[SDL_SCANCODE_LSHIFT] != 0;
    c.fire = mdown; c.fire_pressed = mclick; c.aim = rmb; c.grenade = gclick;
    return c;
}
static void player_update(float dt, const PlayerCmd *cmd) {
    Ent *e = &E[0];
    int mdown = cmd->fire, mclick = cmd->fire_pressed, rmb = cmd->aim;
    e->punchp *= expf(-7*dt); e->punchy *= expf(-7*dt);
    vm_switch = fmaxf(0, vm_switch - 4*dt);
    gun_heat = fmaxf(0, gun_heat - dt * 0.8f);
    dmg_flash = fmaxf(0, dmg_flash - dt*1.2f);
    hitmark -= dt; killmark -= dt;
    zoom_f += ((rmb && e->alive && sprint_f < 0.35f ? 1.0f : 0.0f) - zoom_f) * fminf(1, 12*dt);
    fire_buf = mclick ? 0.45f : fire_buf - dt; fire_hold -= dt;
    if (e->alive && bot_drives()) { autopilot_step(dt); return; }
    e->trig = mdown && e->weapon == 6;
    weapon_tick(e, dt);
    if (!e->alive) { bloom = 0; e->dead_t += dt; e->respawn -= dt; fire_buf = 0; sprint_f = 0; if (g_selftest && e->respawn <= 0) respawn(0); return; }   /* в игре - через экран высадки */

    if (CHEATS_ON) {
        if (opt[O_CFLY]) e->fly = 1;
        if (opt[O_CAMMO]) { for (int q = 0; q < NW; q++) e->ammo[q] = W[q].mag; e->reloading = 0; e->gren = 3; }
    }
    water_state(e, dt);
    float nh = !e->swim && (cmd->crouch || (cmd->down && !e->fly)) ? CROUCHH : STANDH;
    if (nh < e->h) e->h = fmaxf(nh, e->h - 8*dt);
    else if (nh > e->h) { float t = fminf(nh, e->h + 8*dt); if (!collides(e->p.x, e->p.y, e->p.z, t)) e->h = t; }

    /* бежать можно только вперёд и без прицела/стрельбы: оружие само встаёт, когда нажат огонь */
    int shooting = mdown || fire_buf > 0 || fire_hold > 0 || rmb;
    int sprint = cmd->sprint && e->h > 1.5f && !shooting && (e->fly || cmd->fwd > 0.5f);
    float speed = e->h < 1.5f ? 3.2f : (sprint ? 9.5f : 6.0f);
    if (e->fly) speed *= 1.6f;
    if (e->weapon == 6) speed *= 0.65f;
    if (e->weapon == WP_MG) speed *= 0.8f;
    if (zoom_f > 0.5f) speed *= 0.6f;
    if (e->swim) speed = sprint ? 4.8f : 3.4f;
    else if (e->wet) speed *= 0.7f;
    float fx = sinf(e->yaw), fz = -cosf(e->yaw), rx = cosf(e->yaw), rz = sinf(e->yaw);
    float mx = 0, mz = 0; strafe_in = 0;
    mx = fx * cmd->fwd + rx * cmd->side; mz = fz * cmd->fwd + rz * cmd->side; strafe_in = cmd->side > 0.3f ? 1 : (cmd->side < -0.3f ? -1 : 0);
    float l = sqrtf(mx*mx + mz*mz);
    if (l > 0) { float m = fminf(1.0f, l) * speed / l; mx *= m; mz *= m; }
    if (e->fly) { e->vx = mx; e->vz = mz; }
    else steer_vel(e, mx, mz, e->swim ? 14.0f : (e->on_ground ? 65.0f : (l > 0 ? 16.0f : 2.0f)), dt);
    float ox = e->p.x, oz = e->p.z;
    move_ent(e, (e->vx + e->kvx) * dt, (e->vz + e->kvz) * dt, e->fly);
    float kd = expf(-(e->on_ground || e->swim ? 4.0f : 0.8f) * dt); e->kvx *= kd; e->kvz *= kd;

    if (e->fly) {
        e->vy = 0;
        float v = (float)cmd->jump - (float)cmd->down;
        float ny = e->p.y + v * speed * dt;
        if (!collides(e->p.x, ny, e->p.z, e->h)) e->p.y = ny;
        e->on_ground = 0;
    } else if (e->swim) {
        int up = cmd->jump ? 1 : (cmd->crouch || cmd->down ? -1 : 0);
        float dl = l > 0 ? 1.0f / speed : 0;
        water_phys(e, up, mx * dl, mz * dl, dt);
    } else {
        int was_air = !e->on_ground; float vy0 = e->vy;
        if (cmd->jump && e->on_ground) { e->vy = 8.5f; e->on_ground = 0; snd2(S_STEP, 0.35f); camfx_land(2.0f); }
        apply_pads(e);
        phys_y(e, dt);
        if (was_air && e->on_ground && vy0 < -5) snd2(S_STEP, 0.8f);
        if (was_air && e->on_ground && vy0 < -2) camfx_land(-vy0);
    }
    float moved = sqrtf((e->p.x-ox)*(e->p.x-ox) + (e->p.z-oz)*(e->p.z-oz)) / dt;
    e->pvx = (e->p.x - ox) / dt; e->pvz = (e->p.z - oz) / dt;
    e->speed_now += (moved - e->speed_now) * fminf(1, 10*dt);
    if (e->swim) e->walk += moved * dt * 1.1f;
    else if (e->on_ground && !e->fly) { if (moved > 0.3f) e->walk += PI * (1.5f + 0.17f * fminf(moved, 9.0f)) * dt; step_sound(e, e->h < 1.5f ? 0.15f : 0.4f); }
    if (sprint && moved > 3 && e->on_ground) sprint_f = fminf(1, sprint_f + dt / 0.22f);
    else sprint_f = fmaxf(0, sprint_f - dt / 0.2f);
    cam_y += ((e->p.y + e->h - 0.2f) - cam_y) * fminf(1, 20*dt);

    if (cmd->grenade) throw_grenade(0, e->pitch + e->punchp);
    bloom *= expf(-5.0f * dt);
    {   float t = spread_target(e);                                  /* растёт быстро, сужается плавно */
        spread_now += (t - spread_now) * fminf(1, (t > spread_now ? 28.0f : 11.0f) * dt); }
    const Wpn *w = &W[e->weapon];
    int want = w->autofire ? mdown : fire_buf > 0;
    int ready = sprint_f < 0.05f && vm_switch < 0.05f && cam.wall < 0.35f;     /* оружие стоит на месте */
    if (e->weapon == 6 && e->spin < 0.75f) want = 0;
    if (want && ready && !e->reloading && e->fire_cd <= 0) {
        fire_buf = 0; fire_hold = 0.3f;
        if (e->ammo[e->weapon] > 0) {
            /* выстрел идёт туда, куда смотрит камера: точка в центре не врёт */
            if (e->weapon == WP_DUAL) dual_left = !dual_left;
            fire_weapon(e, 0, eye_pos(e), e->yaw + e->punchy + cam.yaw, e->pitch + e->punchp + cam.pitch, spread_now / w->spread, 1.0f);
            net_note_shot(e->yaw + e->punchy + cam.yaw, e->pitch + e->punchp + cam.pitch);
            bloom = fminf(0.035f, bloom + w->kick * 0.35f);
            e->ammo[e->weapon]--; e->fire_cd = w->rate; e->flash = 0.06f;
            camfx_fire(w->kick);
            muzzle_fx(e);
            e->punchp += w->kick * frange(0.8f, 1.2f);
            e->punchy += frange(-0.5f, 0.5f) * w->kick;
            e->pitch = fminf(1.5f, e->pitch + w->kick * 0.3f);
            if (w->mag == 1 && !e->ammo[e->weapon]) start_reload(e);   /* RPG и арбалет заряжаются сами */
        } else { snd2(S_EMPTY, 0.8f); e->fire_cd = 0.25f; start_reload(e); }
    }
}

#include "bots.inc"
#include "net.inc"

/* ---------- чит: бот играет за меня ---------- */
static int bot_drives(void) { return autopilot && CHEATS_ON; }
static void autopilot_step(float dt) {
    Ent *e = &E[0];
    e->skill0 = DF[diff].hi; e->skill = clampf(DF[diff].hi * iq_q, 0.02f, 1.0f);
    e->fly = 0;
    int w0 = e->weapon; float flash0 = e->flash - dt, walk0 = e->walk;
    bot_think(0, dt);
    if (e->weapon != w0) vm_switch = 1;
    if (e->flash > flash0 + 0.001f && e->flash > 0.03f) {         /* бот выстрелил: отдача и эффекты как у игрока */
        if (e->weapon == WP_DUAL) dual_left = !dual_left;
        camfx_fire(W[e->weapon].kick); muzzle_fx(e);
    }
    if (e->on_ground && e->speed_now > 0.3f) e->walk = walk0 + PI * (1.5f + 0.17f * fminf(e->speed_now, 9.0f)) * dt;
    zoom_f += ((e->weapon == 5 && e->tvis ? 1.0f : 0.0f) - zoom_f) * fminf(1, 8 * dt);
    sprint_f = fmaxf(0, sprint_f - dt / 0.2f); strafe_in = 0; bloom *= expf(-5.0f * dt);
    spread_now += (spread_target(e) - spread_now) * fminf(1, 11 * dt);
    cam_y += ((e->p.y + e->h - 0.2f) - cam_y) * fminf(1, 20*dt);
}

/* персонажи не проходят друг сквозь друга */
static void separate(void) {
    for (int i = 0; i < nent; i++) if (E[i].active && E[i].alive && !E[i].fly) for (int j = i + 1; j < nent; j++) {
        Ent *a = &E[i], *b = &E[j];
        if (!b->active || !b->alive || b->fly) continue;
        float dx = b->p.x - a->p.x, dz = b->p.z - a->p.z, d = dx*dx + dz*dz;
        if (d > 0.36f || fabsf(a->p.y - b->p.y) > 1.5f) continue;
        d = sqrtf(d); if (d < 0.01f) { dx = 1; dz = 0; d = 1; }
        float push = (0.6f - d) * 0.3f, px = dx / d * push, pz = dz / d * push;
        move_ent(a, -px, -pz, 0); move_ent(b, px, pz, 0);
    }
}

/* ============ отрисовка ============ */
static Batch dyn_b, vm_b, hud_b;

/* если цель или предмет оказались в камне или на недоступной высоте - переносим на ближайшее доступное место */
static void snap_reach(float *x, float *y, float *z) {
    float best = 1e9f, bx = *x, by = *y, bz = *z;
    int n = nav_node(*x, *y, *z);
    if (n >= 0 && nreach[n] && fabsf(nsurf[n / NL][n % NL] - *z) < 1.0f && n / NL == cell_c(*y) * NAVN + cell_c(*x)) return;
    for (int cz = 0; cz < NAVN; cz++) for (int cx = 0; cx < NAVN; cx++) for (int l = 0; l < nsn[cz * NAVN + cx]; l++) {
        int c = cz * NAVN + cx; if (!nreach[c * NL + l]) continue;
        float dx = cell_w(cx) - *x, dy = cell_w(cz) - *y, dz = nsurf[c][l] - *z, d = dx*dx + dy*dy + dz*dz * 2;
        if (d < best) { best = d; bx = cell_w(cx); by = cell_w(cz); bz = nsurf[c][l]; }
    }
    *x = bx; *y = by; *z = bz;
}
static void place_objects(void) {          /* высоты целей и точек берутся из кубиков */
    for (int i = 0; i < 2; i++) g_flag[i].z = world_surface(g_flag[i].x, g_flag[i].y, g_flag[i].z);
    for (int i = 0; i < 3; i++) g_point[i].z = world_surface(g_point[i].x, g_point[i].y, g_point[i].z);
    for (int i = 0; i < g_item_count; i++) g_items[i].z = world_surface(g_items[i].x, g_items[i].y, g_items[i].z);
    for (int i = 0; i < g_pad_count; i++) g_pads[i].z = world_surface(g_pads[i].x, g_pads[i].y, g_pads[i].z);
    for (int i = 0; i < g_spawn_count; i++) g_spawns[i].z = world_surface(g_spawns[i].x, g_spawns[i].y, g_spawns[i].z);
    g_spawn_z = world_surface(g_spawn_x, g_spawn_y, g_spawn_z);
    for (int i = 0; i < 2; i++) snap_reach(&g_flag[i].x, &g_flag[i].y, &g_flag[i].z);
    for (int i = 0; i < 3; i++) snap_reach(&g_point[i].x, &g_point[i].y, &g_point[i].z);
    for (int i = 0; i < g_item_count; i++) snap_reach(&g_items[i].x, &g_items[i].y, &g_items[i].z);
    for (int i = 0; i < g_pad_count; i++) snap_reach(&g_pads[i].x, &g_pads[i].y, &g_pads[i].z);
}

#define LEG1 0.43f   /* бедро */
#define LEG2 0.42f   /* голень со ступнёй */
#define ARM1 0.33f   /* плечо */
#define ARM2 0.33f   /* предплечье */

/* высота таза зависит только от стойки (бег, присед), но не от фазы шага: корпус не трясётся */
static float ent_drop(const Ent *e) {
    if (!e->alive) return 0;
    float run = clampf((e->speed_now - 3.0f) / 4.0f, 0, 1), crouch = clampf((STANDH - e->h) / (STANDH - CROUCHH), 0, 1);
    return -0.05f - 0.03f * run - 0.36f * crouch;
}
/* углы бедра и колена: плюс - нога вперёд (-z). На земле считаются от положения ступни */
static void leg_pose(const Ent *e, int s, float *hip, float *knee) {
    float ph = e->walk + (s > 0 ? PI : 0);
    if (!e->alive) { float t = fminf(1, e->dead_t * 2); *hip = (s > 0 ? 0.5f : 0.1f) * t; *knee = (s > 0 ? -0.9f : -0.25f) * t; return; }
    if (e->swim) { *hip = 0.45f * sinf(ph * 1.4f); *knee = -0.35f - 0.35f * fmaxf(0, cosf(ph * 1.4f)); return; }
    if (!e->on_ground) {                                     /* в прыжке ноги поджаты по-разному */
        float up = clampf(0.6f + e->vy * 0.08f, 0, 1);
        *hip = s > 0 ? 0.35f + 0.55f * up : -0.1f + 0.2f * up;
        *knee = s > 0 ? -0.5f - 0.9f * up : -0.45f - 0.4f * up;
        return;
    }
    float sf = fminf(1, e->speed_now / 3.0f), run = clampf((e->speed_now - 3.0f) / 4.0f, 0, 1);
    float back = e->pvx * sinf(e->yaw) - e->pvz * cosf(e->yaw) < -0.6f ? -1.0f : 1.0f;
    float sw = fmaxf(0, cosf(ph));
    float fwd = back * sinf(ph) * (0.19f + 0.11f * run) * sf + s * 0.03f * (1 - sf);   /* опорная едет назад */
    float lift = sw * sw * (0.09f + 0.13f * run) * sf;                                 /* переносимая поднята */
    float down = 0.85f + ent_drop(e) - 0.07f - lift;
    const float l1 = LEG1, l2 = LEG2 - 0.07f;
    float d = clampf(sqrtf(down * down + fwd * fwd), 0.12f, l1 + l2 - 0.001f);
    *hip = atan2f(fwd, down) + acosf(clampf((l1*l1 + d*d - l2*l2) / (2 * l1 * d), -1, 1));
    *knee = -(PI - acosf(clampf((l1*l1 + l2*l2 - d*d) / (2 * l1 * l2), -1, 1)));
}
/* форма команд: синие - пустынный камуфляж, красные - лесной; кожа остаётся цвета команды */
typedef struct { uint32_t base, spot, spot2, gear, boot; } Camo;
static const Camo CAMO[2] = {
    {0xC2A878, 0x967750, 0xDCCB9E, 0x8A7048, 0x6E5638},
    {0x4F6338, 0x2C3A20, 0x6E5A38, 0x37422A, 0x241E16},
};
static uint32_t SKIN_T[2] = {0x2E86DE, 0xD63031};
static uint32_t limb_spot;       /* цвет пятна на следующих конечностях, 0 - без пятен */
/* брусок от сустава a к суставу c */
static void limb(Batch *b, const M4 *base, V3 a, V3 c, float th, uint32_t col) {
    V3 d = vsub(c, a); float len = vlen(d); if (len < 1e-4f) return;
    V3 y = vmul(d, -1.0f / len);
    V3 x = vcross(y, fabsf(y.z) < 0.9f ? v3(0,0,1) : v3(1,0,0)); x = vnorm(x);
    V3 z = vcross(x, y);
    M4 m = m_id();
    m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z;
    m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z;
    m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z;
    m.m[12] = a.x; m.m[13] = a.y; m.m[14] = a.z;
    M4 w = m_mul(*base, m);
    bbox(b, &w, v3(0, -len * 0.5f, 0), v3(th, len * 0.5f + th * 0.35f, th), col, 1);
    if (limb_spot) bbox(b, &w, v3(th * 0.25f, -len * 0.4f, 0), v3(th * 0.85f, len * 0.16f, th + 0.014f), limb_spot, 1);
}
/* двухзвенная рука: локоть выгибается в сторону pole */
static void arm_ik(Batch *b, const M4 *base, V3 sh, V3 tgt, V3 pole, uint32_t cu, uint32_t cf, uint32_t hand) {
    V3 d = vsub(tgt, sh); float len = vlen(d);
    V3 u = vnorm(d);
    len = clampf(len, 0.12f, ARM1 + ARM2 - 0.005f);
    float ca = clampf((ARM1*ARM1 + len*len - ARM2*ARM2) / (2 * ARM1 * len), -1, 1), sa = sqrtf(1 - ca * ca);
    V3 side = vnorm(vsub(pole, vmul(u, vdot(pole, u))));
    V3 el = vadd(sh, vadd(vmul(u, ARM1 * ca), vmul(side, ARM1 * sa)));
    V3 wr = vadd(sh, vmul(u, len));
    limb(b, base, sh, el, 0.062f, cu);
    limb(b, base, el, wr, 0.05f, cf);
    uint32_t keep = limb_spot; limb_spot = 0;
    limb(b, base, wr, vadd(wr, vmul(vnorm(vsub(wr, el)), 0.08f)), 0.045f, hand);
    limb_spot = keep;
}
static void draw_ent(Batch *b, const Ent *e) {
    const Camo *cm = &CAMO[e->team ? 1 : 0];
    uint32_t tc = cm->base, skin = SKIN_T[e->team ? 1 : 0], pants = cm->base, boot = cm->boot;
    limb_spot = e->kind ? 0 : cm->spot;
    if (e->kind) {
        skin = e->ztype == 2 ? 0x6E8B3D : (e->ztype == 1 ? 0x9AB04F : 0x7CA05A);
        tc = e->ztype == 2 ? 0x6D3A3A : (e->ztype == 1 ? 0x5A5F3A : 0x56624A); pants = 0x3B3B2E; boot = 0x2A2A20;
    }
    M4 base = m_mul(m_mul(m_trans(e->p.x, e->p.y, e->p.z), m_roty(-e->yaw)), m_scale(e->scale > 0 ? e->scale : 1));
    if (!e->alive) base = m_mul(base, m_rotx(fminf(1, e->dead_t * 3) * 1.5708f));
    float sf = e->alive ? fminf(1, e->speed_now / 3) : 0, run = clampf((e->speed_now - 3) / 4, 0, 1);
    float drop = ent_drop(e);
    for (int s = -1; s <= 1; s += 2) {
        float h, k; leg_pose(e, s, &h, &k);
        V3 hip = v3(s * 0.12f, 0.85f + drop, 0);
        V3 kn = vadd(hip, v3(0, -LEG1 * cosf(h), -LEG1 * sinf(h)));
        V3 an = vadd(kn, v3(0, -(LEG2 - 0.07f) * cosf(h + k), -(LEG2 - 0.07f) * sinf(h + k)));
        limb(b, &base, hip, kn, 0.09f, pants);
        if (!e->kind) { M4 kp = m_mul(base, m_trans(kn.x, kn.y, kn.z)); bbox(b, &kp, v3(0, 0, -0.085f), v3(0.07f,0.065f,0.03f), cm->gear, 1); }
        limb(b, &base, kn, an, 0.072f, pants);
        M4 ft = m_mul(m_mul(base, m_trans(an.x, an.y, an.z)), m_rotx(clampf((h + k) * 0.5f, -0.6f, 0.6f)));
        bbox(b, &ft, v3(0,-0.02f,-0.05f), v3(0.085f,0.055f,0.13f), boot, 1);
    }
    /* корпус: наклон при беге и приседе, скрутка плеч в такт шагам */
    float lean = e->alive ? 0.2f * run * sf + (e->h < 1.5f ? 0.3f : 0) + (e->kind ? 0.22f : 0) : 0;
    float twist = 0.13f * sinf(e->walk) * sf;
    M4 up = m_mul(m_mul(m_mul(base, m_trans(0, 0.85f + drop, 0)), m_rotx(-lean)), m_trans(0, -0.85f, 0));
    M4 chest = m_mul(up, m_roty(e->kind ? twist : twist * 0.35f));
    bbox(b, &up, v3(0,0.89f,0), v3(0.19f,0.07f,0.12f), pants, 1);
    bbox(b, &chest, v3(0,1.19f,0), v3(0.23f,0.29f,0.13f), tc, 1);
    if (!e->kind) {
        bbox(b, &chest, v3(0,1.20f,0), v3(0.21f,0.19f,0.155f), cm->gear, 1);             /* бронежилет */
        bbox(b, &chest, v3(0,0.93f,0), v3(0.205f,0.035f,0.14f), cm->boot, 1);            /* ремень */
        for (int q = -1; q <= 1; q++) bbox(b, &chest, v3(q * 0.11f,1.07f,-0.17f), v3(0.042f,0.065f,0.028f), cm->spot, 1);   /* подсумки */
        bbox(b, &chest, v3(0,1.20f,0.20f), v3(0.15f,0.18f,0.065f), cm->gear, 1);         /* рюкзак */
        bbox(b, &chest, v3(0.06f,1.24f,0.272f), v3(0.06f,0.08f,0.012f), cm->spot2, 1);
        bbox(b, &chest, v3(-0.13f,1.42f,-0.135f), v3(0.075f,0.045f,0.014f), cm->spot2, 1);
        bbox(b, &chest, v3(0.12f,1.33f,-0.162f), v3(0.055f,0.035f,0.012f), cm->spot, 1);
        for (int s = -1; s <= 1; s += 2) bbox(b, &chest, v3(s * 0.26f,1.45f,0), v3(0.085f,0.045f,0.11f), cm->gear, 1);      /* наплечники */
    }
    M4 hd = m_mul(m_mul(up, m_trans(0, 1.5f, 0)), m_rotx((e->alive ? e->pitch * 0.6f : 0) + lean * 0.8f));
    bbox(b, &hd, v3(0,0.14f,0), v3(0.12f,0.13f,0.12f), skin, 1);
    if (!e->kind) {
        for (int s = -1; s <= 1; s += 2) bbox(b, &hd, v3(s * 0.05f,0.15f,-0.125f), v3(0.025f,0.018f,0.01f), 0x101418, 1);   /* глаза */
        bbox(b, &hd, v3(0,0.262f,0.005f), v3(0.145f,0.055f,0.145f), cm->base, 1);        /* каска */
        bbox(b, &hd, v3(0,0.215f,0.015f), v3(0.158f,0.02f,0.152f), cm->gear, 1);
        bbox(b, &hd, v3(0.05f,0.325f,0.03f), v3(0.065f,0.012f,0.07f), cm->spot, 1);
        bbox(b, &hd, v3(-0.07f,0.268f,-0.147f), v3(0.04f,0.025f,0.012f), cm->spot2, 1);
        bbox(b, &hd, v3(0,0.14f,0.128f), v3(0.115f,0.07f,0.014f), cm->gear, 1);
    }
    V3 rs = v3(0.27f, 1.40f, 0), ls = v3(-0.25f, 1.40f, -0.03f);
    if (e->kind) {
        float atk = clampf((e->atk_cd - 0.45f) / 0.45f, 0, 1);      /* замах и удар */
        for (int s = -1; s <= 1; s += 2) {
            float w = sinf(e->walk * 0.9f + (s > 0 ? 2.0f : 0));
            V3 sh = v3(s * 0.27f, 1.40f, 0);
            V3 t = vadd(sh, v3(s * 0.02f, -0.06f + 0.09f * w + 0.28f * sinf(atk * PI), -0.5f - 0.08f * w + 0.22f * sinf(atk * 2 * PI)));
            if (!e->alive) t = vadd(sh, v3(s * 0.3f, -0.5f, -0.1f));
            arm_ik(b, &up, sh, t, v3(s * 0.6f, -1, 0), tc, skin, skin);
        }
    } else if (!e->alive) {
        arm_ik(b, &up, rs, v3(0.55f, 0.95f, -0.15f), v3(1, -0.3f, 0), tc, tc, skin);
        arm_ik(b, &up, ls, v3(-0.5f, 0.85f, 0.05f), v3(-1, -0.3f, 0), tc, tc, skin);
    } else {
        /* оружие живёт в той же системе, что и ent_muzzle, руки тянутся к нему */
        float gl = GLEN[e->weapon], th = GTHK[e->weapon];
        M4 lf = m_mul(m_mul(m_trans(0.3f, 1.42f + drop, 0), m_roty(0.2f)), m_rotx(1.5708f + e->pitch));   /* в координатах тела */
        M4 gf = m_mul(base, lf);
        bbox(b, &gf, v3(0,-0.45f - gl,0), v3(th,gl,th * 1.2f), GCOL[e->weapon], 1);
        if (e->flash > 0 && e->weapon != WP_SILENT && e->weapon != WP_XBOW) bbox(b, &gf, v3(0,-0.45f - 2*gl - 0.08f,0), v3(0.09f,0.08f,0.09f), 0xFFD54A, 0.95f);
        if (e->weapon == WP_RPG && e->ammo[WP_RPG] > 0) bbox(b, &gf, v3(0,-0.47f - 2*gl,0), v3(0.09f,0.1f,0.09f), 0x6B7B3A, 1);
        if (e->weapon == WP_XBOW) bbox(b, &gf, v3(0,-0.4f - 1.7f*gl,0), v3(0.26f,0.025f,0.035f), 0x33291F, 1);
        V3 grip = m_pt(&lf, v3(0.01f, -0.47f, 0.05f)), fore = m_pt(&lf, v3(-0.03f, -0.45f - gl * 1.2f, 0.07f));
        V3 rsb = vadd(rs, v3(0, drop, -sinf(lean) * 0.5f)), lsb = vadd(ls, v3(0, drop, -sinf(lean) * 0.5f));
        if (e->weapon == WP_DUAL) {                           /* второй пистолет в левой руке */
            M4 l2 = m_mul(m_mul(m_trans(-0.3f, 1.42f + drop, 0), m_roty(-0.2f)), m_rotx(1.5708f + e->pitch));
            M4 g2 = m_mul(base, l2);
            bbox(b, &g2, v3(0,-0.45f - gl,0), v3(th,gl,th * 1.2f), GCOL[e->weapon], 1);
            fore = m_pt(&l2, v3(-0.01f, -0.47f, 0.05f));
        } else if (e->weapon == 0)                                   /* нож - одной рукой, вторая машет при беге */
            fore = v3(-0.34f, 0.85f + drop + 0.1f * run, -0.12f + 0.3f * sinf(e->walk) * sf);
        else if (e->reloading && e->reload_total > 0) {       /* левая рука меняет магазин */
            float r = clampf(1 - e->reload_t / e->reload_total, 0, 1), dip = sinf(r * PI);
            V3 mag = m_pt(&lf, v3(0, -0.45f - gl * 0.6f, 0.1f)), belt = v3(-0.2f, 0.9f + drop, -0.1f);
            float t = dip * dip;
            fore = vadd(mag, vmul(vsub(belt, mag), t));
        }
        arm_ik(b, &base, rsb, grip, v3(0.8f, -1, 0.2f), tc, tc, skin);
        arm_ik(b, &base, lsb, fore, v3(-0.7f, -1, 0.1f), tc, tc, skin);
    }
    if (e->alive) {          /* тень лежит на земле под бойцом, а не летит вместе с ним */
        float gy = 0;
        for (int q = 0; q < 5; q++) {
            float ox = q == 1 ? 0.25f : (q == 2 ? -0.25f : 0), oz = q == 3 ? 0.25f : (q == 4 ? -0.25f : 0);
            gy = fmaxf(gy, world_surface(e->p.x + ox, e->p.z + oz, e->p.y));
        }
        float high = fmaxf(0, e->p.y - gy);
        if (water_level(e->p.x, e->p.z) <= gy + 0.05f && high < 12) {
            float r = 0.45f * e->scale * (1 - fminf(0.55f, high / 14));
            bbox(b, &IDM, v3(e->p.x, gy + 0.012f, e->p.z), v3(r, 0.004f, r), 0x000000, 0.28f * (1 - high / 14));
        }
    }
}
static void draw_tracer(Batch *b, V3 a, V3 c, float al) {
    V3 d = vsub(c, a); float len = vlen(d); if (len < 0.01f) return;
    d = vmul(d, 1 / len);
    M4 m = m_mul(m_mul(m_trans(a.x + d.x * len / 2, a.y + d.y * len / 2, a.z + d.z * len / 2), m_roty(-atan2f(d.x, -d.z))), m_rotx(asinf(clampf(d.y, -1, 1))));
    bbox(b, &m, v3(0,0,0), v3(0.012f, 0.012f, len / 2), 0xFFE9A0, al);
}
static void draw_proj(Batch *b, const Proj *q) {
    if (q->type == PR_ROCKET || q->type == PR_ARROW) {
        float sp = vlen(q->v); V3 d = vmul(q->v, 1.0f / sp);
        float yaw = atan2f(d.x, -d.z), pitch = asinf(clampf(d.y, -1, 1));
        M4 m = m_mul(m_mul(m_trans(q->p.x, q->p.y, q->p.z), m_roty(-yaw)), m_rotx(pitch));
        if (q->type == PR_ARROW) {
            bbox(b, &m, v3(0,0,0), v3(0.015f,0.015f,0.34f), 0x8B5A2B, 1);
            bbox(b, &m, v3(0,0,-0.37f), v3(0.035f,0.035f,0.055f), 0x6BE02E, 1);
            bbox(b, &m, v3(0,0,0.3f), v3(0.06f,0.006f,0.06f), 0xE8E8E8, 1); bbox(b, &m, v3(0,0,0.3f), v3(0.006f,0.06f,0.06f), 0xE8E8E8, 1);
            return;
        }
        if (q->wp == WP_RPG) bbox(b, &m, v3(0,0,-0.18f), v3(0.12f,0.12f,0.14f), 0x6B7B3A, 1);
        bbox(b, &m, v3(0,0,0), v3(0.07f,0.07f,0.3f), 0x95A5A6, 1);
        bbox(b, &m, v3(0,0,-0.34f), v3(0.05f,0.05f,0.06f), 0xC0392B, 1);
        bbox(b, &m, v3(0,0,0.38f), v3(0.05f,0.05f,0.1f), 0xFFA000, 0.9f);
    } else {
        float s = q->type == PR_GL ? 0.1f : 0.12f;
        uint32_t body = q->type == PR_GL ? 0x3C4A3E : (q->type == PR_SMOKE ? 0x8D949B : (q->type == PR_STUN ? 0x1C1F24 : 0x2E5A2E));
        uint32_t c = (q->life < 0.7f && ((int)(q->life * 12) & 1)) ? 0xFF3030 : body;
        if (q->type == PR_SMOKE || q->type == PR_STUN) {
            bbox(b, &IDM, q->p, v3(0.08f,0.14f,0.08f), c, 1);
            bbox(b, &IDM, q->p, v3(0.09f,0.03f,0.09f), q->type == PR_STUN ? 0xF4F6F7 : 0xF1C40F, 1);
        } else bbox(b, &IDM, q->p, v3(s,s,s), c, 1);
    }
}
static uint32_t owner_col(int o) { return o < 0 ? 0xF2F2F2 : (o ? 0xE53935 : 0x1E88E5); }
static void draw_objects(Batch *b) {
    for (int k = 0; k < g_pad_count; k++) {
        const JumpPad *j = &g_pads[k]; V3 p = v3(j->x, j->z, j->y);
        bbox(b, &IDM, v3(p.x, p.y + 0.06f, p.z), v3(1.2f, 0.06f, 1.2f), 0x37474F, 1);
        bbox(b, &IDM, v3(p.x, p.y + 0.14f, p.z), v3(0.85f, 0.03f, 0.85f), 0x00E5FF, 1);
        for (int q = 0; q < 3; q++) {
            float h = fmodf(obj_t * 1.6f + q * 0.33f, 1.0f);
            bbox(b, &IDM, v3(p.x, p.y + 0.2f + h * 1.6f, p.z), v3(0.5f * (1 - h), 0.03f, 0.5f * (1 - h)), 0x00E5FF, 0.7f * (1 - h));
        }
    }
    for (int k = 0; k < g_item_count; k++) {
        if (item_cd[k] > 0) continue;
        M4 m = m_mul(m_trans(g_items[k].x, g_items[k].z + 0.7f + 0.12f * sinf(obj_t * 3 + k), g_items[k].y), m_roty(obj_t * 1.5f));
        if (g_items[k].type == ITEM_HEALTH) {
            bbox(b, &m, v3(0,0,0), v3(0.32f,0.24f,0.2f), 0xFAFAFA, 1);
            bbox(b, &m, v3(0,0,0), v3(0.07f,0.18f,0.22f), 0xD32F2F, 1);
            bbox(b, &m, v3(0,0,0), v3(0.2f,0.06f,0.22f), 0xD32F2F, 1);
        } else {
            bbox(b, &m, v3(0,0,0), v3(0.34f,0.22f,0.22f), 0x556B2F, 1);
            bbox(b, &m, v3(0,0.02f,0), v3(0.36f,0.06f,0.24f), 0xFFC107, 1);
        }
    }
    if (mode == MODE_CTF) for (int t = 0; t < 2; t++) {
        const Flag *f = &flags[t]; uint32_t c = owner_col(t);
        V3 p = f->p; float lift = 0;
        bbox(b, &IDM, v3(f->home.x, f->home.y + 0.05f, f->home.z), v3(1.4f, 0.05f, 1.4f), c, 0.8f);
        if (f->state == F_CARRIED) { if (f->carrier == 0) continue; lift = 0.9f; }
        M4 m = m_trans(p.x, p.y + lift, p.z);
        bbox(b, &m, v3(0,1.5f,0), v3(0.05f,1.5f,0.05f), 0x455A64, 1);
        for (int q = 0; q < 5; q++)
            bbox(b, &m, v3(0.15f + q * 0.24f, 2.55f, sinf(obj_t * 5 + q) * 0.05f * q), v3(0.12f, 0.4f, 0.03f), c, 1);
        if (f->state != F_CARRIED) bbox(b, &IDM, v3(p.x, p.y + 9, p.z), v3(0.12f, 6, 0.12f), c, 0.25f);
    }
    if (mode == MODE_DOM) for (int k = 0; k < 3; k++) {
        const CPoint *cp = &cps[k]; uint32_t c = owner_col(cp->owner);
        uint32_t pc = cp->c > 0.02f ? owner_col(0) : (cp->c < -0.02f ? owner_col(1) : owner_col(-1));
        for (int q = 0; q < 32; q++) {
            float a = q * PI / 16;
            bbox(b, &IDM, v3(cp->p.x + cosf(a) * POINT_R, cp->p.y + 0.12f, cp->p.z + sinf(a) * POINT_R), v3(0.28f, 0.12f, 0.28f),
                 q < (int)(fabsf(cp->c) * 32 + 0.5f) ? pc : 0x90A4AE, 1);
        }
        bbox(b, &IDM, v3(cp->p.x, cp->p.y + 11, cp->p.z), v3(0.2f, 6, 0.2f), c, 0.35f);
    }
}
/* проекция точки мира на экран; за спиной метка прижимается к краю */
static M4 g_pv;
static void marker(Batch *b, int w, int h, V3 p, uint32_t col, const char *label) {
    const float *m = g_pv.m;
    float x = m[0]*p.x + m[4]*p.y + m[8]*p.z + m[12], y = m[1]*p.x + m[5]*p.y + m[9]*p.z + m[13], q = m[3]*p.x + m[7]*p.y + m[11]*p.z + m[15];
    float nx = x / (fabsf(q) + 1e-4f), ny = y / (fabsf(q) + 1e-4f);
    if (q < 0) { nx = nx < 0 ? -1 : 1; }
    float sx = (clampf(nx, -0.92f, 0.92f) * 0.5f + 0.5f) * w, sy = (0.5f - clampf(ny, -0.8f, 0.7f) * 0.5f) * h;
    q2(b, sx - 13, sy - 13, 26, 26, 0x000000, 0.8f);
    q2(b, sx - 11, sy - 11, 22, 22, col, 0.95f);
    text(b, sx - text_w(label, 2) / 2 + 1, sy - 7, 2, label, 0, 1);
    char d[16]; snprintf(d, sizeof d, "%dM", (int)vlen(vsub(p, E[0].p)));
    text(b, sx - text_w(d, 1.5f) / 2, sy + 16, 1.5f, d, 0, 0.9f);
}
static void build_obj_hud(Batch *b, int w, int h) {
    float cx = w / 2.0f;
    if (mode == MODE_CTF) {
        static const char *ST[3] = {"HOME", "TAKEN", "DROPPED"};
        for (int t = 0; t < 2; t++) {
            const Flag *f = &flags[t];
            if (!(f->state == F_CARRIED && f->carrier == 0))
                marker(b, w, h, vadd(f->p, v3(0, 3.6f, 0)), owner_col(t), "F");
            char s[48]; snprintf(s, sizeof s, "%s: %s", t ? "RED" : "BLUE", ST[f->state]);
            text(b, t ? cx + 30 : cx - 30 - text_w(s, 2), 82, 2, s, 0, 1);
        }
        if (E[0].alive && carries_flag(0)) {
            const char *s = flags[0].state == F_HOME ? "YOU HAVE THE FLAG - RUN HOME!" : "RETURN YOUR FLAG FIRST!";
            text(b, cx - text_w(s, 3) / 2, h * 0.68f, 3, s, 0, 1);
        }
    } else if (mode == MODE_DOM) {
        for (int k = 0; k < 3; k++) {
            const CPoint *cp = &cps[k]; char s[2] = { (char)('A' + k), 0 };
            float x = cx - 66 + k * 48;
            q2(b, x, 82, 36, 30, owner_col(cp->owner), 0.95f);
            q2(b, x, 114, 36 * fabsf(cp->c), 5, owner_col(cp->c < 0), 1);
            text(b, x + 12, 90, 2.5f, s, 0, 1);
            marker(b, w, h, vadd(cp->p, v3(0, 4.0f, 0)), owner_col(cp->owner), s);
            if (E[0].alive && near_pt(&E[0], cp->p, POINT_R)) {
                char t[40]; snprintf(t, sizeof t, "CAPTURING %s %d", s, (int)(fabsf(cp->c) * 100));
                if (cp->owner != E[0].team || fabsf(cp->c) < 1) text(b, cx - text_w(t, 3) / 2, h * 0.68f, 3, t, 0, 1);
            }
        }
    }
    if (winner >= 0) {
        const char *s = winner ? "RED TEAM WINS" : "BLUE TEAM WINS";
        q2(b, cx - 300, h * 0.3f - 20, 600, 100, owner_col(winner), 0.85f);
        text(b, cx - text_w(s, 6) / 2, h * 0.3f + 8, 6, s, 0, 1);
    }
}

/* ============ оружие в руках ============ */
#define VB(M, cx, cy, cz, hx, hy, hz, col) bbox(b, &(M), v3(cx, cy, cz), v3(hx, hy, hz), col, 1)
/* перчатка: ладонь, пальцы вокруг рукояти, большой палец */
static void hand(Batch *b, const M4 *m, V3 p, int left) {
    uint32_t glove = 0x2A2A2E, pad = 0x3A3A40, skin = SKIN_T[E[0].team ? 1 : 0];
    float s = left ? -1.0f : 1.0f;
    VB(*m, p.x + s * 0.012f, p.y - 0.006f, p.z, 0.022f, 0.028f, 0.034f, glove);
    for (int i = 0; i < 4; i++) {
        float z = p.z - 0.027f + i * 0.018f;
        if (left) { VB(*m, p.x + 0.005f, p.y - 0.035f, z, 0.026f, 0.010f, 0.008f, pad); VB(*m, p.x + 0.036f, p.y - 0.016f, z, 0.009f, 0.019f, 0.008f, skin); }
        else      { VB(*m, p.x - 0.008f, p.y - 0.028f + i * 0.015f, p.z - 0.040f, 0.026f, 0.0068f, 0.011f, pad); }
    }
    VB(*m, p.x - s * 0.028f, p.y + 0.018f, p.z - (left ? 0.012f : 0.0f), 0.009f, 0.011f, 0.028f, glove);
    VB(*m, p.x - s * 0.028f, p.y + 0.018f, p.z - 0.047f, 0.008f, 0.009f, 0.009f, skin);
}
static float ramp(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static M4 gun_matrix(void) {
    const Ent *e = &E[0];
    float r = e->reloading ? clampf(1 - e->reload_t / e->reload_total, 0, 1) : 0;
    float tilt = ramp(0, 0.16f, r) - ramp(0.84f, 1, r);
    float sw = vm_switch, sp = sprint_f * (1 - zoom_f), wl = cam.wall;
    float zx = e->weapon == WP_DUAL ? 0 : zoom_f;                /* два пистолета не сводятся к центру */
    M4 m = m_trans(0.19f - 0.19f * zx + cam.gx - sp * 0.06f - cam.lag_yaw * 0.12f, -0.2f + 0.075f * zoom_f + cam.gy - sw * 0.3f - tilt * 0.01f - sp * 0.02f - cam.lag_pitch * 0.1f,
                   -0.3f + cam.gz * 0.06f + wl * 0.09f);
    m = m_mul(m, m_roty(cam.gry + cam.lag_yaw + sp * 0.6f + tilt * 0.15f));
    m = m_mul(m, m_rotx(cam.grx * 0.14f - cam.lag_pitch - tilt * 0.22f + sw * 0.6f + wl * 0.85f - sp * 0.25f));
    return m_mul(m, m_rotz(cam.grz + tilt * 0.55f - sp * 0.25f));
}
/* точка из пространства оружия -> в мир (у оружия свой угол обзора, поэтому x и y пересчитываются) */
static V3 view_to_world(V3 q) {
    return vadd(view.eye, vadd(vmul(view.r, q.x * view.k), vadd(vmul(view.u, q.y * view.k), vmul(view.f, -q.z))));
}
static V3 player_muzzle(void) {
    const Ent *e = &E[0];
    if (e->weapon == 5 && zoom_f > 0.5f) return vadd(view.eye, vadd(vmul(view.f, 0.8f), vmul(view.u, -0.12f)));
    M4 m = gun_matrix();
    return view_to_world(m_pt(&m, v3(e->weapon == WP_DUAL && dual_left ? -0.38f : 0.0f, MUZ[e->weapon][0], MUZ[e->weapon][1])));
}
/* дуло бота - те же повороты руки, что и в draw_ent */
static V3 ent_muzzle(const Ent *e) {
    M4 m = m_mul(m_mul(m_trans(e->p.x, e->p.y, e->p.z), m_roty(-e->yaw)), m_trans(0.3f, 1.42f + ent_drop(e), 0));
    m = m_mul(m_mul(m, m_roty(0.2f)), m_rotx(1.5708f + e->pitch));
    return m_pt(&m, v3(0, -0.45f - 2 * GLEN[e->weapon], 0));
}
static void build_viewmodel(Batch *b) {
    Ent *e = &E[0];
    if (!e->alive) return;
    if (e->weapon == 5 && zoom_f > 0.5f) return;
    const Wpn *w = &W[e->weapon];
    float r = e->reloading ? clampf(1 - e->reload_t / e->reload_total, 0, 1) : 0;
    float tilt = ramp(0, 0.16f, r) - ramp(0.84f, 1, r);
    float out = ramp(0.18f, 0.38f, r) - ramp(0.5f, 0.72f, r);
    float rack = sinf(clampf((r - 0.76f) / 0.16f, 0, 1) * PI);
    float kick = clampf(e->flash / 0.06f, 0, 1);                 /* затвор отскакивает в момент выстрела */
    float cyc = e->fire_cd > 0 ? sinf(clampf(1 - e->fire_cd / w->rate, 0, 1) * PI) : 0;
    int mag_on = !(e->reloading && r > 0.4f && r < 0.48f);
    M4 m = gun_matrix();

    uint32_t metal = 0x3B3F45, dark = 0x22262B, black = 0x131518, wood = 0x8B5A2B, wood2 = 0x6E4420, steel = 0x8A8F94,
             green = 0x4B5320, sleeve = CAMO[e->team ? 1 : 0].base, cuff = CAMO[e->team ? 1 : 0].gear, spot = CAMO[e->team ? 1 : 0].spot;
    float muz = MUZ[e->weapon][1], muy = MUZ[e->weapon][0], lz = -0.42f, ly = -0.035f;
    V3 mag = v3(0, -0.1f, -0.18f);                               /* куда тянется левая рука при перезарядке */
#define PB(cx,cy,cz,hx,hy,hz,col) VB(m, cx, cy, cz, hx, hy, hz, col)
#define MG(cx,cy,cz,hx,hy,hz,col) do { if (mag_on) VB(m, cx, (cy) - out * 0.26f, cz, hx, hy, hz, col); } while (0)
    switch (e->weapon) {
    case 0: {
        float sl = kick * 0.04f + rack * 0.04f;
        PB(0,0.022f,-0.09f + sl,0.021f,0.022f,0.12f,metal); PB(0,0.048f,-0.19f + sl,0.005f,0.006f,0.008f,black); PB(0,0.048f,0.01f + sl,0.012f,0.007f,0.008f,black);
        PB(0,-0.012f,-0.09f,0.02f,0.014f,0.11f,dark); PB(0,-0.065f,0,0.019f,0.05f,0.027f,dark); PB(0,-0.045f,-0.055f,0.006f,0.006f,0.028f,black);
        MG(0,-0.08f,0.002f,0.014f,0.045f,0.02f,black);
        lz = -0.015f; ly = -0.085f; mag = v3(0,-0.14f,0); break; }
    case 1:
        PB(0,0,-0.15f,0.03f,0.04f,0.17f,metal); PB(0,0.046f,-0.15f,0.012f,0.007f,0.15f,black); PB(0,0.062f,-0.27f,0.005f,0.012f,0.008f,black);
        PB(0,0.062f,-0.04f,0.014f,0.012f,0.008f,black); PB(0,0.008f,-0.37f,0.013f,0.013f,0.06f,dark); PB(0.033f,0.012f,-0.1f + rack * 0.06f,0.006f,0.008f,0.018f,steel);
        MG(0,-0.11f,-0.2f,0.016f,0.082f,0.022f,black);
        PB(0,0,0.08f,0.009f,0.028f,0.08f,dark); PB(0,-0.075f,-0.02f,0.02f,0.05f,0.022f,dark);
        lz = -0.29f; mag = v3(0,-0.16f,-0.2f); break;
    case 2:
        PB(0,0,-0.2f,0.028f,0.038f,0.22f,metal); PB(0,0.043f,-0.22f,0.013f,0.006f,0.24f,black);
        for (int q = 0; q < 6; q++) PB(0,0.051f,-0.4f + q * 0.07f,0.014f,0.003f,0.012f,dark);
        PB(0,0.07f,-0.43f,0.004f,0.018f,0.006f,black); PB(0.017f,0.065f,-0.02f,0.005f,0.014f,0.008f,black); PB(-0.017f,0.065f,-0.02f,0.005f,0.014f,0.008f,black);
        PB(0,-0.004f,-0.47f,0.031f,0.031f,0.085f,dark); PB(0,0.012f,-0.6f,0.011f,0.011f,0.1f,black); PB(0,0.012f,-0.7f,0.015f,0.015f,0.022f,dark);
        PB(0.031f,0.014f,-0.14f + rack * 0.07f + kick * 0.03f,0.005f,0.009f,0.02f,steel);
        { M4 mg = m_mul(m, m_mul(m_trans(0, -0.09f - out * 0.28f, -0.18f), m_rotx(0.18f + out * 0.5f)));
          if (mag_on) { VB(mg, 0,0,0, 0.019f,0.055f,0.027f, black); VB(mg, 0,-0.06f,-0.008f, 0.02f,0.012f,0.03f, dark); } }
        PB(0,-0.008f,0.1f,0.022f,0.04f,0.09f,wood); PB(0,-0.015f,0.2f,0.024f,0.052f,0.018f,black); PB(0,-0.078f,-0.035f,0.019f,0.048f,0.022f,wood2);
        lz = -0.43f; mag = v3(0,-0.16f,-0.18f); break;
    case 3: {
        float pump = cyc * 0.11f;
        PB(0,0,-0.1f,0.03f,0.042f,0.15f,metal); PB(0,0.022f,-0.46f,0.015f,0.015f,0.28f,dark); PB(0,-0.018f,-0.45f,0.012f,0.012f,0.25f,metal);
        PB(0,0.042f,-0.72f,0.004f,0.006f,0.004f,0xD4A537);
        for (int q = 0; q < 4; q++) PB(0,-0.03f,-0.45f + pump + q * 0.035f,0.031f,0.026f,0.013f,q & 1 ? wood2 : wood);
        PB(0,-0.015f,0.12f,0.022f,0.048f,0.11f,wood); PB(0,-0.02f,0.24f,0.025f,0.058f,0.014f,black); PB(0,-0.07f,-0.02f,0.018f,0.04f,0.02f,wood2);
        lz = -0.4f + pump; break; }
    case 4: {
        M4 br = m_mul(m, m_mul(m_mul(m_trans(0, -0.01f, -0.22f), m_rotx(-tilt * 0.65f)), m_trans(0, 0.01f, 0.22f)));
        VB(br, 0.017f,0.015f,-0.44f, 0.014f,0.014f,0.24f, dark); VB(br, -0.017f,0.015f,-0.44f, 0.014f,0.014f,0.24f, dark);
        VB(br, 0,0.032f,-0.44f, 0.005f,0.004f,0.24f, steel); VB(br, 0,-0.022f,-0.32f, 0.033f,0.022f,0.09f, wood);
        PB(0,0,-0.1f,0.034f,0.04f,0.12f,metal); PB(0.016f,0.048f,0.0f,0.006f,0.014f,0.008f,black); PB(-0.016f,0.048f,0.0f,0.006f,0.014f,0.008f,black);
        PB(0,-0.018f,0.11f,0.022f,0.048f,0.1f,wood); PB(0,-0.03f,0.22f,0.025f,0.056f,0.018f,wood2);
        if (r > 0.3f && r < 0.68f) { float in = ramp(0.3f, 0.65f, r);
            for (int q = -1; q <= 1; q += 2) VB(br, q * 0.017f, 0.05f - in * 0.035f, -0.14f - (1 - in) * 0.02f, 0.012f,0.012f,0.03f, 0xC0392B); }
        lz = -0.34f; mag = v3(0,0.0f,-0.14f); break; }
    case 5: {
        float bolt = e->fire_cd > 0.25f ? cyc : rack;
        PB(0,0,-0.2f,0.025f,0.035f,0.3f,dark); PB(0,0.008f,-0.7f,0.01f,0.01f,0.2f,metal); PB(0,0.008f,-0.9f,0.016f,0.016f,0.03f,black);
        PB(0,0.07f,-0.2f,0.018f,0.018f,0.11f,black); PB(0,0.07f,-0.33f,0.024f,0.024f,0.022f,dark); PB(0,0.07f,-0.356f,0.017f,0.017f,0.003f,0x6EC6FF);
        PB(0,0.07f,-0.07f,0.022f,0.022f,0.02f,dark); PB(0,0.045f,-0.24f,0.007f,0.01f,0.012f,black); PB(0,0.045f,-0.14f,0.007f,0.01f,0.012f,black);
        PB(0.045f,0.015f - bolt * 0.012f,-0.07f + bolt * 0.09f,0.022f,0.007f,0.007f,steel); PB(0.07f,0.012f - bolt * 0.012f,-0.07f + bolt * 0.09f,0.01f,0.012f,0.012f,black);
        PB(0,-0.01f,0.14f,0.022f,0.045f,0.12f,wood); PB(0,-0.015f,0.27f,0.025f,0.058f,0.015f,black); PB(0,-0.07f,-0.01f,0.018f,0.042f,0.022f,wood2);
        MG(0,-0.062f,-0.16f,0.016f,0.032f,0.032f,black);
        lz = -0.48f; mag = v3(0,-0.11f,-0.16f); break; }
    case 6:
        PB(0,0,-0.08f,0.05f,0.052f,0.13f,dark); PB(0,0.075f,-0.12f,0.009f,0.009f,0.09f,black); PB(0,0.06f,-0.2f,0.008f,0.016f,0.008f,black);
        for (int q = 0; q < 6; q++) {
            float a = e->spin_ang + q * PI / 3;
            PB(cosf(a) * 0.028f, sinf(a) * 0.028f, -0.48f, 0.01f, 0.01f, 0.27f, gun_heat > 1.3f && (q & 1) ? 0xB0705A : steel);
        }
        PB(0,0,-0.24f,0.044f,0.044f,0.014f,black); PB(0,0,-0.68f,0.044f,0.044f,0.012f,black);
        MG(-0.085f,-0.07f,-0.02f,0.038f,0.052f,0.06f,green); PB(-0.048f,-0.02f,-0.03f,0.02f,0.006f,0.02f,0xD4A537);
        PB(0,-0.085f,-0.08f,0.02f,0.04f,0.02f,dark);
        lz = -0.14f; ly = -0.09f; mag = v3(-0.085f,-0.14f,-0.02f); break;
    case 7: {
        PB(0,0.02f,-0.25f,0.052f,0.052f,0.4f,green); PB(0,0.02f,0.19f,0.064f,0.064f,0.05f,dark); PB(0,0.02f,-0.66f,0.062f,0.062f,0.022f,dark);
        PB(0,0.02f,-0.4f,0.056f,0.056f,0.012f,dark); PB(0,0.02f,0.02f,0.056f,0.056f,0.012f,dark); PB(-0.062f,0.05f,-0.22f,0.014f,0.02f,0.05f,black);
        PB(0,-0.058f,-0.05f,0.019f,0.048f,0.022f,black); PB(0,-0.05f,-0.3f,0.016f,0.03f,0.02f,black);
        float in = e->reloading ? ramp(0.3f, 0.75f, r) : (e->ammo[7] > 0 ? 1 : 0);
        if (in > 0) { float off = (1 - in) * 0.3f;
            PB(0,0.02f - off * 0.3f,-0.7f - off,0.036f,0.036f,0.035f,0xC0392B); PB(0,0.02f - off * 0.3f,-0.745f - off,0.018f,0.018f,0.014f,0x7B241C); }
        lz = -0.3f; ly = -0.06f; mag = v3(0,-0.04f,-0.76f); break; }
    case 8:
        PB(0,0,-0.08f,0.038f,0.048f,0.12f,dark); PB(0,0.02f,-0.52f,0.032f,0.032f,0.2f,steel); PB(0,0.02f,-0.73f,0.037f,0.037f,0.016f,black);
        for (int q = 0; q < 6; q++) {
            float a = q * PI / 3 + r * PI * 4 + cyc * PI / 3;
            PB(cosf(a) * 0.045f, sinf(a) * 0.045f - 0.008f, -0.24f, 0.023f, 0.023f, 0.065f, metal);
            PB(cosf(a) * 0.045f, sinf(a) * 0.045f - 0.008f, -0.308f, 0.012f, 0.012f, 0.004f, 0xD4A537);
        }
        PB(0,0.075f,-0.12f,0.006f,0.02f,0.006f,black); PB(0,-0.01f,0.1f,0.022f,0.048f,0.1f,wood); PB(0,-0.08f,-0.03f,0.02f,0.048f,0.022f,dark);
        lz = -0.42f; mag = v3(0,-0.09f,-0.24f); break;
    default: {
        float out2 = e->reloading ? ramp(0.15f, 0.3f, r) - ramp(0.7f, 0.85f, r) : 0;
        PB(0,0.032f,-0.19f,0.018f,0.018f,0.16f,steel); PB(0,0.012f,-0.17f,0.01f,0.01f,0.13f,metal); PB(0,0.056f,-0.34f,0.004f,0.008f,0.008f,0xC0392B);
        PB(0,0.015f,-0.02f,0.021f,0.04f,0.05f,metal);
        PB(-out2 * 0.05f,0.015f - out2 * 0.02f,-0.07f,0.028f,0.03f,0.032f,steel);
        PB(0,0.056f,0.035f + kick * 0.014f,0.006f,0.012f,0.01f,black);
        PB(0,-0.058f,0.028f,0.02f,0.05f,0.025f,wood); PB(0,-0.04f,-0.04f,0.005f,0.005f,0.026f,black);
        lz = -0.01f; ly = -0.085f; mag = v3(-0.06f,0,-0.07f); break; }
    case WP_DUAL:
        for (int q = 0; q < 2; q++) {
            M4 gm2 = q ? m_mul(m, m_trans(-0.38f, 0, 0)) : m;
            float sl = (dual_left == q ? kick * 0.04f : 0) + rack * 0.04f;
            VB(gm2, 0,0.022f,-0.09f + sl, 0.021f,0.022f,0.12f, metal); VB(gm2, 0,0.048f,-0.19f + sl, 0.005f,0.006f,0.008f, 0xD4A537);
            VB(gm2, 0,-0.012f,-0.09f, 0.02f,0.014f,0.11f, dark); VB(gm2, 0,-0.065f,0, 0.019f,0.05f,0.027f, wood); VB(gm2, 0,-0.045f,-0.055f, 0.006f,0.006f,0.028f, black);
            if (mag_on) VB(gm2, 0,-0.08f - out * 0.26f,0.002f, 0.014f,0.045f,0.02f, black);
        }
        break;
    case WP_SILENT: {
        float sl = kick * 0.035f + rack * 0.04f;
        PB(0,0.022f,-0.09f + sl,0.02f,0.022f,0.12f,black); PB(0,0.05f,0.01f + sl,0.012f,0.007f,0.008f,dark);
        PB(0,0.022f,-0.3f,0.024f,0.024f,0.095f,dark); PB(0,0.022f,-0.23f,0.026f,0.026f,0.008f,black); PB(0,0.022f,-0.37f,0.026f,0.026f,0.008f,black);
        PB(0,-0.012f,-0.09f,0.02f,0.014f,0.11f,dark); PB(0,-0.065f,0,0.019f,0.05f,0.027f,black); PB(0,-0.045f,-0.055f,0.006f,0.006f,0.028f,black);
        MG(0,-0.08f,0.002f,0.014f,0.045f,0.02f,dark);
        lz = -0.015f; ly = -0.085f; mag = v3(0,-0.14f,0); break; }
    case WP_DEAGLE: {
        float sl = kick * 0.06f + rack * 0.05f;
        PB(0,0.028f,-0.12f + sl,0.027f,0.03f,0.155f,0xAEB6BF); PB(0,0.064f,-0.12f + sl,0.01f,0.006f,0.15f,0x8A8F94);
        PB(0,0.076f,-0.26f + sl,0.005f,0.008f,0.008f,black); PB(0,0.072f,0.02f + sl,0.014f,0.01f,0.01f,black);
        PB(0,-0.012f,-0.11f,0.025f,0.016f,0.14f,0x8A8F94); PB(0,-0.07f,0.004f,0.023f,0.055f,0.033f,black); PB(0,-0.045f,-0.058f,0.006f,0.008f,0.03f,dark);
        MG(0,-0.09f,0.006f,0.016f,0.048f,0.024f,steel);
        lz = -0.015f; ly = -0.09f; mag = v3(0,-0.15f,0); break; }
    case WP_PDW:
        PB(0,0,-0.12f,0.033f,0.05f,0.18f,0x2F3A3F); PB(0,0.004f,-0.34f,0.02f,0.022f,0.05f,dark); PB(0,0.004f,-0.39f,0.009f,0.009f,0.02f,black);
        MG(0,0.062f,-0.13f,0.024f,0.012f,0.15f,0x9FB7A0); PB(0,0.088f,-0.04f,0.012f,0.012f,0.03f,black); PB(0,0.09f,-0.072f,0.008f,0.008f,0.004f,0xE74C3C);
        PB(0,-0.07f,-0.22f,0.016f,0.03f,0.02f,black); PB(0,-0.075f,-0.02f,0.02f,0.05f,0.024f,black); PB(0,-0.01f,0.11f,0.03f,0.045f,0.05f,dark);
        lz = -0.23f; mag = v3(0,0.11f,-0.12f); break;
    case WP_MG:
        PB(0,0,-0.14f,0.042f,0.05f,0.2f,dark); PB(0,0.056f,-0.12f,0.03f,0.01f,0.13f,metal); PB(0,0.012f,-0.56f,0.015f,0.015f,0.23f,black);
        PB(0,0.012f,-0.47f,0.026f,0.026f,0.11f,metal); for (int q = 0; q < 4; q++) PB(0,0.012f,-0.4f - q * 0.05f,0.029f,0.029f,0.006f,black);
        PB(0,0.012f,-0.8f,0.022f,0.022f,0.02f,gun_heat > 1.3f ? 0xB0705A : dark); PB(0,0.06f,-0.66f,0.004f,0.03f,0.006f,black);
        PB(-0.035f,-0.045f,-0.62f,0.008f,0.008f,0.13f,steel); PB(0.035f,-0.045f,-0.62f,0.008f,0.008f,0.13f,steel);
        MG(-0.07f,-0.085f,-0.12f,0.045f,0.055f,0.07f,green); MG(-0.04f,-0.02f,-0.12f,0.02f,0.008f,0.025f,0xD4A537);
        PB(0,-0.085f,-0.02f,0.021f,0.048f,0.024f,black); PB(0,-0.006f,0.13f,0.025f,0.045f,0.09f,dark); PB(0,-0.012f,0.23f,0.028f,0.058f,0.018f,black);
        lz = -0.3f; ly = -0.06f; mag = v3(-0.08f,-0.15f,-0.12f); break;
    case WP_NAIL: {
        float shk = e->fire_cd > 0 ? frange(-0.004f, 0.004f) : 0;
        PB(shk,0,-0.13f,0.044f,0.055f,0.17f,0xD68910); PB(shk,0.064f,-0.12f,0.02f,0.012f,0.13f,black); PB(shk,0,-0.34f,0.032f,0.036f,0.05f,dark);
        PB(shk - 0.012f,0.01f,-0.45f,0.007f,0.007f,0.07f,steel); PB(shk + 0.012f,0.01f,-0.45f,0.007f,0.007f,0.07f,steel); PB(shk,-0.014f,-0.45f,0.007f,0.007f,0.07f,steel);
        PB(shk,0.01f,-0.515f,0.028f,0.028f,0.008f,black);
        MG(shk,-0.11f,-0.17f,0.052f,0.052f,0.052f,dark); MG(shk,-0.11f,-0.225f,0.036f,0.036f,0.006f,steel);
        for (int q = 0; q < 6; q++) PB(shk + 0.047f,0.02f,-0.24f + q * 0.04f,0.004f,0.02f,0.008f,0x2B2F33);
        PB(shk,-0.085f,-0.01f,0.022f,0.048f,0.026f,black); PB(shk,0,0.07f,0.032f,0.04f,0.035f,dark);
        lz = -0.3f; ly = -0.065f; mag = v3(0,-0.17f,-0.17f); break; }
    case WP_RPG: {
        PB(0,0.02f,-0.22f,0.034f,0.034f,0.4f,0x4E5B31); PB(0,0.02f,0.22f,0.05f,0.05f,0.05f,dark); PB(0,0.02f,0.29f,0.064f,0.064f,0.02f,black);
        PB(0,0.02f,-0.14f,0.042f,0.042f,0.1f,wood); PB(0,0.02f,-0.62f,0.042f,0.042f,0.016f,dark); PB(-0.05f,0.06f,-0.24f,0.01f,0.026f,0.03f,black);
        PB(0,-0.058f,-0.02f,0.019f,0.048f,0.022f,black); PB(0,-0.058f,-0.3f,0.018f,0.042f,0.022f,wood2);
        float in = e->reloading ? ramp(0.3f, 0.75f, r) : (e->ammo[WP_RPG] > 0 ? 1 : 0);
        if (in > 0) { float off = (1 - in) * 0.3f, yy = 0.02f - off * 0.3f;
            PB(0,yy,-0.68f - off,0.028f,0.028f,0.05f,0x6B7B3A); PB(0,yy,-0.76f - off,0.058f,0.058f,0.045f,0x6B7B3A);
            PB(0,yy,-0.825f - off,0.036f,0.036f,0.022f,0x4E5B31); PB(0,yy,-0.86f - off,0.016f,0.016f,0.015f,0xC0392B); }
        lz = -0.3f; ly = -0.075f; mag = v3(0,-0.04f,-0.76f); break; }
    case WP_XBOW: {
        float loaded = e->reloading ? ramp(0.45f, 0.8f, r) : (e->ammo[WP_XBOW] > 0 ? 1 : 0);
        PB(0,0,-0.16f,0.024f,0.028f,0.24f,wood); PB(0,0.031f,-0.22f,0.008f,0.004f,0.22f,black); PB(0,-0.02f,0.12f,0.025f,0.05f,0.07f,wood2);
        PB(0,-0.075f,-0.01f,0.018f,0.045f,0.022f,black); PB(0,0.062f,-0.05f,0.014f,0.016f,0.05f,black); PB(0,0.066f,-0.104f,0.008f,0.008f,0.003f,0x6BE02E);
        for (int q = -1; q <= 1; q += 2) {
            PB(q * 0.075f,0.012f,-0.39f,0.07f,0.012f,0.018f,dark); PB(q * 0.175f,0.012f,-0.365f,0.04f,0.01f,0.014f,black);
            float sz = loaded > 0.5f ? -0.2f : -0.36f;              /* тетива натянута, пока лежит стрела */
            for (int u = 1; u < 6; u++) { float t = u / 6.0f; PB(q * 0.21f * (1 - t),0.032f,-0.36f + (sz + 0.36f) * t,0.018f,0.0025f,0.006f,0xDDDDDD); }
        }
        if (loaded > 0) { float off = (1 - loaded) * 0.1f;
            PB(0,0.04f + off,-0.36f,0.006f,0.006f,0.19f,0xB08050); PB(0,0.04f + off,-0.56f,0.014f,0.014f,0.022f,0x6BE02E);
            PB(0,0.05f + off,-0.2f,0.002f,0.012f,0.03f,0xE8E8E8); }
        lz = -0.27f; mag = v3(0,0.06f,-0.24f); break; }
    }
#undef PB
#undef MG
    V3 rh = v3(0.002f, -0.072f, -0.005f), lh = v3(0, ly, lz);
    int dual = e->weapon == WP_DUAL;
    M4 ml = dual ? m_mul(m, m_trans(-0.38f, 0, 0)) : m;          /* вторая рука держит свой пистолет */
    if (dual) lh = rh;
    else if (e->reloading) {
        if (e->weapon == 3) {                                  /* дробовик: патроны по одному */
            float c = fabsf(sinf(r * PI * 6));
            V3 port = v3(0.0f, -0.07f - c * 0.11f, -0.08f);
            lh = vadd(lh, vmul(vsub(port, lh), tilt));
            if (tilt > 0.5f) VB(m, lh.x, lh.y + 0.035f, lh.z, 0.011f, 0.011f, 0.028f, 0xC0392B);
        } else {
            float g = ramp(0.08f, 0.18f, r) - ramp(0.72f, 0.82f, r);
            V3 to = vadd(mag, v3(0, e->weapon == 4 || e->weapon == 7 || e->weapon == WP_RPG || e->weapon == WP_XBOW ? -(1 - ramp(0.3f, 0.6f, r)) * 0.14f : -out * 0.24f, 0));
            lh = vadd(lh, vmul(vsub(to, lh), g));
            float h = ramp(0.74f, 0.8f, r) - ramp(0.92f, 1, r);
            lh = vadd(lh, vmul(vsub(v3(0.02f, 0.05f, -0.08f + rack * 0.06f), lh), h));
        }
    }
    hand(b, &m, rh, 0);
    hand(b, &ml, lh, !dual);
    M4 ra = m_mul(m, m_mul(m_mul(m_trans(rh.x + 0.02f, rh.y - 0.02f, rh.z + 0.03f), m_roty(0.18f)), m_rotx(0.45f)));
    VB(ra, 0,0,0.03f, 0.028f,0.028f,0.02f, cuff);
    for (int q = 0; q < 6; q++) VB(ra, 0,0,0.14f + q * 0.2f, 0.038f,0.038f,0.1f, sleeve);
    for (int q = 0; q < 5; q++) VB(ra, q & 1 ? 0.012f : -0.012f,0.012f,0.17f + q * 0.21f, 0.028f,0.028f,0.045f, spot);
    M4 la = m_mul(ml, m_mul(m_mul(m_trans(lh.x - 0.02f, lh.y - 0.02f, lh.z + 0.025f), m_roty(-0.42f)), m_rotx(0.5f)));
    VB(la, 0,0,0.03f, 0.028f,0.028f,0.025f, cuff); VB(la, 0,0,0.08f, 0.033f,0.033f,0.014f, black);
    VB(la, -0.002f,0.035f,0.08f, 0.018f,0.004f,0.012f, 0x7CFC9A); 
    for (int q = 0; q < 6; q++) VB(la, 0,0,0.2f + q * 0.2f, 0.038f,0.038f,0.1f, sleeve);
    for (int q = 0; q < 5; q++) VB(la, q & 1 ? -0.012f : 0.012f,0.012f,0.23f + q * 0.21f, 0.028f,0.028f,0.045f, spot);
    if (e->flash > 0 && e->weapon != WP_SILENT && e->weapon != WP_XBOW && e->weapon != WP_NAIL) {   /* вспышка из кубиков */
        float z = muz - 0.02f;
        if (dual && dual_left) m = ml;
        VB(m, 0,muy,z, 0.035f,0.035f,0.035f, 0xFFF4C2);
        for (int q = 0; q < 6; q++) {
            float a = q * PI / 3 + frange(-0.3f, 0.3f), d = frange(0.045f, 0.1f), s = frange(0.01f, 0.024f);
            VB(m, cosf(a) * d, muy + sinf(a) * d, z - frange(0, 0.05f), s, s, s, q & 1 ? 0xFFB020 : 0xFFD54A);
        }
        VB(m, 0,muy,z - 0.08f, 0.018f,0.018f,0.05f, 0xFFB020);
    }
}
/* взрыв - разлетающийся шар из кубиков */
static void draw_boom(Batch *b, const Boom *o) {
    float f = o->t / 0.7f;
    float grow = 1 - (1 - f) * (1 - f) * (1 - f);
    for (int i = 0; i < 48; i++) {
        float y = 1 - 2 * (i + 0.5f) / 48, rr = sqrtf(1 - y * y), a = i * 2.39996f, k = fmodf(i * 0.618f, 1.0f);
        float d = o->r * 0.55f * grow * (0.3f + 0.7f * k), s = (0.08f + o->r * 0.028f) * (1.15f - f * 0.8f);
        float t = f + k * 0.2f;
        uint32_t col = t < 0.2f ? 0xFFF4C2 : (t < 0.4f ? 0xFFC23C : (t < 0.65f ? 0xF0641E : 0x55504C));
        V3 p = v3(o->p.x + cosf(a) * rr * d, o->p.y + y * d + f * f * 0.6f, o->p.z + sinf(a) * rr * d);
        p = v3(floorf(p.x * 8 + 0.5f) / 8, floorf(p.y * 8 + 0.5f) / 8, floorf(p.z * 8 + 0.5f) / 8);
        bbox(b, &IDM, p, v3(s, s, s), col, f < 0.5f ? 1.0f : (1 - f) * 2);
    }
}
/* ближайшие к камере источники света: взрывы, ракеты, вспышки выстрелов */
static void add_light(Light *l, int *n, V3 eye, V3 p, float radius, float r, float g, float bl) {
    Light v = { p, radius, r, g, bl };
    if (*n < MAX_LIGHTS) { l[(*n)++] = v; return; }
    int far_i = 0;
    for (int i = 1; i < MAX_LIGHTS; i++) if (vlen(vsub(l[i].p, eye)) > vlen(vsub(l[far_i].p, eye))) far_i = i;
    if (vlen(vsub(p, eye)) < vlen(vsub(l[far_i].p, eye))) l[far_i] = v;
}
static int collect_lights(Light *l, V3 eye) {
    int n = 0;
    for (int i = 0; i < 16; i++) if (booms[i].r > 0) {
        float k = 1 - booms[i].t / 0.7f;
        add_light(l, &n, eye, v3(booms[i].p.x, booms[i].p.y + 0.5f, booms[i].p.z), 4 + booms[i].r * 1.3f, 2.0f * k, 1.0f * k, 0.35f * k);
    }
    for (int i = 0; i < 64; i++) if (pr[i].active && pr[i].type == PR_ROCKET) add_light(l, &n, eye, pr[i].p, 5, 1.1f, 0.6f, 0.25f);
    for (int i = 0; i < nent; i++) if (E[i].active && E[i].alive && E[i].flash > 0 && E[i].weapon != WP_SILENT && E[i].weapon != WP_XBOW && E[i].weapon != WP_NAIL) {
        V3 p = i == 0 ? player_muzzle() : vadd(eye_pos(&E[i]), vmul(aim_dir(E[i].yaw, E[i].pitch), 0.8f));
        add_light(l, &n, eye, p, 7, 0.9f, 0.62f, 0.3f);
    }
    return n;
}
/* глухота под водой, пузыри и плеск у берега */
static void water_ambient(V3 eye, int under, float dt) {
    static float next_lap, next_bubble;
    muffle = under && (state == 1 || cheating_now) ? 1.0f : 0.0f;
    if (dt <= 0 || !g_water_count) return;
    next_lap -= dt; next_bubble -= dt;
    if (under && next_bubble <= 0) { next_bubble = frange(0.8f, 1.8f); snd2(S_BUBBLE, 0.7f); }
    if (next_lap <= 0) {
        next_lap = frange(0.9f, 2.2f);
        int i = rand() % g_water_count; const Water *w = &g_water[i];
        V3 at = v3(clampf(eye.x + frange(-6, 6), w->x0, w->x1), w->y, clampf(eye.z + frange(-6, 6), w->z0, w->z1));
        snd3(S_LAP, at, 0.7f);
    }
}

/* круг из квадратиков: без сглаживания */
static void ring(Batch *b, float cx, float cy, float r) {
    int n = (int)clampf(r * 2 * PI / 3.0f, 16, 240);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n; i++) {
            float a = i * 2 * PI / n;
            float x = cx + floorf(cosf(a) * r / 2 + 0.5f) * 2, y = cy + floorf(sinf(a) * r / 2 + 0.5f) * 2;
            if (pass) q2(b, x - 1, y - 1, 2, 2, 0xF0F0F0, 0.95f);
            else q2(b, x - 2, y - 2, 4, 4, 0x000000, 0.55f);
        }
}
static void build_hud(Batch *b, int w, int h) {
    Ent *p = &E[0]; const Wpn *wp = &W[p->weapon];
    float sc = 2.4f;
    {   float sd = smoke_depth(view.eye);                          /* внутри дыма не видно ничего */
        if (sd > 0.01f) q2(b, 0, 0, w, h, 0xA9AEB3, 0.96f * sd); }
    if (blind > 0.01f) q2(b, 0, 0, w, h, 0xFFF8E8, fminf(1, blind * 1.35f));   /* под интерфейсом */
    if (deploy_on) return;
    if (hurt_t > 0 && p->alive) {                      /* откуда по нам стреляют */
        float a = hurt_ang - p->yaw, mx = w / 2.0f + sinf(a) * 120, my = h / 2.0f - cosf(a) * 120;
        for (int k = -2; k <= 2; k++) q2(b, mx + cosf(a) * k * 12 - 5, my + sinf(a) * k * 12 - 5, 10, 10, 0xD50000, fminf(1, hurt_t) * (1 - 0.2f * abs(k)));
    }
    float a = dmg_flash; if (!p->alive) a = fmaxf(a, 0.45f);
    if (a > 0.01f) {
        float t = 70;
        q2(b, 0, 0, w, t, 0xB00000, a); q2(b, 0, h-t, w, t, 0xB00000, a);
        q2(b, 0, t, t, h-2*t, 0xB00000, a); q2(b, w-t, t, t, h-2*t, 0xB00000, a);
    }
    float cx = w / 2.0f, cy = h / 2.0f;
    int scope = p->alive && p->weapon == 5 && zoom_f > 0.7f;
    if (scope) {
        float x0 = (w - h) / 2.0f;
        q2(b, 0, 0, x0, h, 0x000000, 1); q2(b, x0 + h, 0, x0 + 2, h, 0x000000, 1);
        q2(b, cx - 1, 0, 2, h, 0x000000, 0.8f); q2(b, 0, cy - 1, w, 2, 0x000000, 0.8f);
    } else if (p->alive && sprint_f < 0.5f) {
        /* радиус круга = куда реально могут попасть пули при текущем угле обзора */
        float half = view.k > 0 ? view.k * tanf(30.0f * PI / 180.0f) : 0.75f;
        float r = spread_now / half * (h / 2.0f);
        if (opt[O_SHADERS] && opt[O_LENS]) { float asp = (float)w / h; r *= 1.0f + 0.11f * (asp * asp * 0.25f + 0.25f); }  /* линза увеличивает центр */
        ring(b, cx, cy, fmaxf(5.0f, r));
        q2(b, cx - 3, cy - 3, 6, 6, 0x000000, 0.9f);
        q2(b, cx - 2, cy - 2, 4, 4, 0x50FF70, 1);
    }
    if (p->alive && hitmark > 0) {
        uint32_t hc = (killmark > 0 || hit_head) ? 0xFF0000 : 0x202020;
        for (int i = 0; i < 3; i++) {
            float o = 8 + i * 4;
            q2(b, cx-o-2, cy-o-2, 3, 3, hc, 0.95f); q2(b, cx+o-1, cy-o-2, 3, 3, hc, 0.95f);
            q2(b, cx-o-2, cy+o-1, 3, 3, hc, 0.95f); q2(b, cx+o-1, cy+o-1, 3, 3, hc, 0.95f);
        }
    }
    if (!p->alive) {
        q2(b, cx-100, cy+60, 200, 8, 0xFFFFFF, 0.5f);
        q2(b, cx-100, cy+60, 200 * clampf(1 - p->respawn / (mode >= MODE_ZOMBIE ? 5.0f : 3.0f), 0, 1), 8, 0x000000, 0.9f);
        text(b, cx - text_w("YOU DIED", 4) / 2, cy - 20, 4, "YOU DIED", 0, 1);
    }
    q2(b, 16, h-38, 208, 22, 0x000000, 0.85f);
    q2(b, 20, h-34, 200, 14, 0xFFFFFF, 0.6f);
    q2(b, 20, h-34, 200.0f * clampf(p->hp / 100.0f, 0, 1), 14, p->hp > 30 ? 0x2ECC71 : 0xE74C3C, 0.9f);
    number(b, 20, h-92, 4.5f, p->hp, 0, 1);
    float ax = number(b, w-210, h-92, 4.5f, p->ammo[p->weapon], 0, 1);
    number(b, ax + 8, h-62, 2.5f, wp->mag, 0, 1);
    text(b, w - 20 - text_w(wp->name, sc), h - 118, sc, wp->name, 0, 1);

    if (master < 0.001f) text(b, 20, h - 140, 2, "MUTED", 0, 1);
    if (p->reloading) {
        q2(b, w-220, h-34, 200, 10, 0xFFFFFF, 0.6f);
        q2(b, w-220, h-34, 200 * clampf(1 - p->reload_t / p->reload_total, 0, 1), 10, 0xF1C40F, 0.95f);
    }
    for (int k = 0; k < 4; k++) {                      /* три слота оружия и гранаты */
        float x = cx - 290 + k * 146;
        int wk = k < 3 ? slot_weapon(p, k) : -1, on = wk == p->weapon;
        q2(b, x - 2, h-58, 142, 42, 0x000000, 0.85f);
        q2(b, x, h-56, 138, 38, on ? 0xF1C40F : 0xFFFFFF, on ? 0.85f : 0.6f);
        char d[24];
        if (k < 3) { snprintf(d, sizeof d, "%d", k + 1); text(b, x + 4, h - 52, 2, d, 0, 1);
            if (wk >= 0) text(b, x + 4, h - 33, 1.2f, W[wk].name, 0, 1); }
        else { snprintf(d, sizeof d, "G  X%d", p->gren); text(b, x + 4, h - 52, 2, d, 0, 1);
            text(b, x + 4, h - 33, 1.2f, GREN_NAME[p->gtype], 0, 1); }
    }
    if (mode == 3) {
        char t[64]; snprintf(t, sizeof t, "WAVE %d", wave);
        text(b, cx - text_w(t, 4) / 2, 12, 4, t, 0, 1);
        int alive = 0; for (int i = 4; i < MAXE; i++) if (E[i].active && E[i].alive) alive++;
        snprintf(t, sizeof t, "ZOMBIES %d   KILLS %d", alive + zleft, p->kills);
        text(b, cx - text_w(t, 2) / 2, 48, 2, t, 0, 1);
        if (zbreak) { snprintf(t, sizeof t, "NEXT WAVE IN %d", (int)ceilf(zbreak_t)); text(b, cx - text_w(t, 3) / 2, 80, 3, t, 0, 1); }
    } else {
        number(b, mode == MODE_DOM ? cx - 130 : cx - 100, 14, 4, score[0], 0, 1);
        number(b, cx + 40, 14, 4, score[1], 0, 1);
        q2(b, cx - 8, 30, 16, 4, 0x000000, 0.8f);
        text(b, cx - text_w(DF[diff].name, 2) / 2, 62, 2, DF[diff].name, 0, 1);
        build_obj_hud(b, w, h);
    }
    for (int i = 0; i < 5; i++) if (feedt[i] > 0)
        text(b, w - 20 - text_w(feedl[i], 2), 20 + i * 18, 2, feedl[i], 0, clampf(feedt[i], 0, 1));

    float S = 170, R0x = 14, R0y = 14, WS = 80;          /* радар: 40 м вокруг игрока */
    q2(b, R0x, R0y, S, S, 0xFFFFFF, 0.55f);
#define MMX(wx) (R0x + S / 2 + ((wx) - p->p.x) / WS * S)
#define MMY(wz) (R0y + S / 2 + ((wz) - p->p.z) / WS * S)
/* прямоугольник мира, обрезанный по рамке радара */
#define MMR(x0, z0, x1, z1, col, al) do { float a_ = fmaxf(R0x, MMX(x0)), b_ = fmaxf(R0y, MMY(z0)), c_ = fminf(R0x + S, MMX(x1)), d_ = fminf(R0y + S, MMY(z1)); \
        if (c_ > a_ && d_ > b_) q2(b, a_, b_, c_ - a_, d_ - b_, col, al); } while (0)
#define MMC(v) clampf(v, 7, S - 7)                       /* дальние цели прижимаются к краю */
    for (int i = 0; i < g_water_count; i++)
        MMR(g_water[i].x0, g_water[i].z0, g_water[i].x1, g_water[i].z1, 0x3E8FC0, 0.7f);
    for (int i = 0; i < g_box_count; i++) {
        const Box *bx = &g_boxes[i];
        if (bx->y1 < g_base + 1.0f || bx->y0 > g_base + 3.0f) continue;
        if (bx->x0 > p->p.x + WS / 2 || bx->x1 < p->p.x - WS / 2 || bx->z0 > p->p.z + WS / 2 || bx->z1 < p->p.z - WS / 2) continue;
        MMR(bx->x0, bx->z0, fmaxf(bx->x1, bx->x0 + 0.5f), fmaxf(bx->z1, bx->z0 + 0.5f), bx->y1 > g_base + 3.0f ? 0x505050 : 0x8A8A8A, 0.75f);
    }
    if (mode == MODE_CTF) for (int t = 0; t < 2; t++) {
        float fx_ = R0x + MMC(MMX(flags[t].p.x) - R0x), fy_ = R0y + MMC(MMY(flags[t].p.z) - R0y);
        q2(b, fx_ - 4, fy_ - 4, 8, 8, 0x000000, 1);
        q2(b, fx_ - 3, fy_ - 3, 6, 6, owner_col(t), 1);
    }
    if (mode == MODE_DOM) for (int k = 0; k < 3; k++) {
        char s[2] = { (char)('A' + k), 0 };
        float px_ = R0x + MMC(MMX(cps[k].p.x) - R0x), py_ = R0y + MMC(MMY(cps[k].p.z) - R0y);
        q2(b, px_ - 7, py_ - 8, 14, 16, owner_col(cps[k].owner), 0.95f);
        text(b, px_ - 5, py_ - 7, 2, s, 0, 1);
    }
    V3 pe = eye_pos(p);
    for (int j = 0; j < nent; j++) {
        Ent *t = &E[j]; if (!t->active || !t->alive) continue;
        if (t->team != p->team) {
            V3 tc = v3(t->p.x, t->p.y + t->h * 0.65f, t->p.z), dv = vsub(tc, pe);
            float dl = vlen(dv); if (dl < 0.1f || ray_world(pe, vmul(dv, 1 / dl), dl) < dl - 0.05f || smoke_blocks(pe, tc)) continue;
        }
        float rx = MMX(t->p.x), ry = MMY(t->p.z);
        if (rx < R0x + 2 || rx > R0x + S - 2 || ry < R0y + 2 || ry > R0y + S - 2) continue;
        q2(b, rx - 2, ry - 2, 4, 4, j == 0 ? 0x000000 : (t->team ? 0xFF2020 : 0x2060FF), 1);
        if (j == 0) q2(b, rx + sinf(t->yaw) * 6 - 1, ry - cosf(t->yaw) * 6 - 1, 2, 2, 0xE0A000, 1);
    }
}

/* ============ меню: все экраны - это список строк (светлое, чёрный текст) ============ */
typedef struct { float x, y, w, h; } Rc;
#define NUM_MODES 6
static const char *MODE_NAMES[NUM_MODES] = {"1 VS 1", "2 VS 2", "10 VS 10", "ZOMBIES", "CAPTURE FLAG", "CAPTURE POINTS"};
static const char *MODE_DESC[NUM_MODES] = {"DUEL ONE ON ONE", "TWO ON TWO TEAM MATCH", "TEN ON TEN TEAM MATCH", "SURVIVE ZOMBIE WAVES WITH 3 ALLIES",
    "TAKE THE ENEMY FLAG AND BRING IT HOME", "HOLD POINTS A B C TO SCORE"};
enum { A_NONE, A_PLAY, A_SETTINGS, A_QUIT, A_BACK, A_START, A_RESUME, A_MAIN, A_GFX, A_MAPS, A_CHEAT, A_LAN, A_HOST, A_TOUCH, A_ADMIN };
typedef struct { const char *label; int o, act; } Row;   /* o >= 0: настройка, иначе кнопка */
static const Row ROWS_MAIN[] = {{"PLAY", -1, A_PLAY}, {"LAN GAME", -1, A_LAN}, {"SETTINGS", -1, A_SETTINGS}, {"QUIT", -1, A_QUIT}};
static const Row ROWS_PLAY[] = {{"MODE", O_MODE, 0}, {"MAP", -1, A_MAPS}, {"BOTS", O_DIFF, 0}, {"TEAM SIZE", O_TEAM, 0}, {"MATCH LENGTH", O_LEN, 0},
    {"GRAVITY", O_GRAV, 0}, {"SELF DAMAGE", O_SELF, 0}, {"START", -1, A_START}, {"BACK", -1, A_BACK}};
static const Row ROWS_SET[] = {{"MOUSE SPEED", O_SENS, 0}, {"INVERT MOUSE", O_INV, 0}, {"VOLUME", O_VOL, 0}, {"MUSIC", O_MUSIC, 0}, {"FIELD OF VIEW", O_FOV, 0},
    {"FLY KEY F", O_FLY, 0}, {"SHOW FPS", O_FPS, 0}, {"CHEAT MENU", O_CHEATS, 0}, {"LANGUAGE", O_LANG, 0}, {"TOUCH CONTROLS", -1, A_TOUCH}, {"GRAPHICS", -1, A_GFX}, {"BACK", -1, A_BACK}};
static const Row ROWS_GFX[] = {{"PIXEL SIZE", O_PIXEL, 0}, {"SHADERS", O_SHADERS, 0}, {"BLOOM", O_BLOOM, 0}, {"DYNAMIC LIGHT", O_LIGHT, 0},
    {"SUN RAYS", O_RAYS, 0}, {"BODYCAM LENS", O_LENS, 0}, {"FILM GRAIN", O_GRAIN, 0}, {"MOTION BLUR", O_BLUR, 0}, {"RETRO COLORS", O_RETRO, 0},
    {"CAMERA MOTION", O_CAM, 0}, {"SHADOWS", O_SHADOW, 0}, {"REFLECTIONS", O_REFL, 0}, {"BACK", -1, A_BACK}};
static const Row ROWS_PAUSE[] = {{"RESUME", -1, A_RESUME}, {"SETTINGS", -1, A_SETTINGS}, {"MAIN MENU", -1, A_MAIN}, {"CHEATS (F1)", -1, A_CHEAT}, {"ADMIN", -1, A_ADMIN}};
static const int OPT_N[O_COUNT] = {NUM_MODES, NUM_MAPS, 5, 8, 4, 2, 2, 28, 2, 13, 11, 2, 2, 2,
    5, 2, 2, 2, 2, 2, 2, 2, 2, 3, 2, 2, 11, 2, 2, 2, 40, 9, 5, 4, 3, 2};
static int page, fps_now, built_map = -1;
#define ROWS_N(a) ((int)(sizeof(a) / sizeof((a)[0])))
static SDL_Window *g_win;

static void opt_text(int o, char *s, size_t n) {
    static const char *TEAM[8] = {"AUTO", "1", "2", "4", "6", "8", "10", "12"}, *LEN[4] = {"SHORT", "NORMAL", "LONG", "ENDLESS"};
    int v = opt[o];
    switch (o) {
    case O_MODE: snprintf(s, n, "%s", MODE_NAMES[v]); break;
    case O_MAP: snprintf(s, n, "%s", g_map_names[v]); break;
    case O_DIFF: snprintf(s, n, "%s", DF[v].name); break;
    case O_TEAM: snprintf(s, n, "%s", TEAM[v]); break;
    case O_LEN: snprintf(s, n, "%s", LEN[v]); break;
    case O_PIXEL: if (v) snprintf(s, n, "X%d", PIXEL[v]); else snprintf(s, n, "OFF"); break;
    case O_CAM: snprintf(s, n, "%s", v == 0 ? "OFF" : (v == 1 ? "NORMAL" : "STRONG")); break;
    case O_GRAV: snprintf(s, n, "%s", v ? "LOW" : "NORMAL"); break;
    case O_SELF: snprintf(s, n, "%s", v ? "OFF" : "ON"); break;
    case O_SENS: snprintf(s, n, "%d", (v + 3) * 10); break;
    case O_VOL: snprintf(s, n, "%d", v * 10); break;
    case O_CHEATS: case O_CFLY: case O_CAMMO: snprintf(s, n, "%s", v ? "ON" : "OFF"); break;
    case O_BOTIQ: snprintf(s, n, "%d%%", (v + 1) * 5); break;
    case O_MUSIC: if (v) snprintf(s, n, "%d", v * 10); else snprintf(s, n, "OFF"); break;
    case O_FOV: snprintf(s, n, "%d", 60 + v * 5); break;
    case O_LANG: snprintf(s, n, "%s", v ? "РУССКИЙ" : "ENGLISH"); break;
    default: snprintf(s, n, "%s", v ? "ON" : "OFF"); break;
    }
}
/* перенести настройки в игру */
static void opt_apply(void) {
    if (net_role != 2) { mode = opt[O_MODE]; map_sel = opt[O_MAP]; diff = opt[O_DIFF]; }
    g_lang_ru = opt[O_LANG];
    sens_mul = (opt[O_SENS] + 3) * 0.1f; master = opt[O_VOL] * 0.1f; mus_vol = opt[O_MUSIC] * 0.1f; g_shadows = opt[O_SHADOW];
}
static const char *cfg_path(const char *name) {
    static char buf[512];
#ifdef __ANDROID__
    char *pp = SDL_GetPrefPath("voxelfield", "game");
    if (pp) { snprintf(buf, sizeof buf, "%s%s", pp, name); SDL_free(pp); return buf; }
#endif
    snprintf(buf, sizeof buf, "%s", name); return buf;
}
static char lan_ip[24] = "192.168.";
static void cfg_load(void) {
    { FILE *l = fopen(cfg_path("lan.cfg"), "r"); if (l) { if (fscanf(l, "%15s", lan_ip) != 1) strcpy(lan_ip, "192.168."); fclose(l); } }
    FILE *f = fopen(cfg_path("settings.cfg"), "r"); if (!f) return;
    for (int i = 0; i < O_COUNT; i++) { int v; if (fscanf(f, "%d", &v) != 1) break; if (v >= 0 && v < OPT_N[i]) opt[i] = v; }
    fclose(f);
}
static void cfg_save(void) {
    FILE *f = fopen(cfg_path("settings.cfg"), "w"); if (!f) return;
    for (int i = 0; i < O_COUNT; i++) fprintf(f, "%d\n", opt[i]);
    fclose(f);
}
static int inrc(Rc r, float x, float y) { return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h; }
/* квадратная объёмная плашка: чёрная рамка, светлый верх, тёмный низ */
static void panel(Batch *b, float x, float y, float w, float h, uint32_t col, float al) {
    q2(b, x - 4, y - 4, w + 8, h + 8, 0x000000, 0.95f);
    q2(b, x, y, w, h, col, al);
    q2(b, x, y, w, 4, 0xFFFFFF, 0.9f); q2(b, x, y + 4, 4, h - 4, 0xFFFFFF, 0.9f);
    q2(b, x + 4, y + h - 4, w - 4, 4, 0x000000, 0.28f); q2(b, x + w - 4, y + 4, 4, h - 8, 0x000000, 0.28f);
}
static void ui_btn(Batch *b, Rc r, const char *label, float sc, int hov, uint32_t col) {
    panel(b, r.x + 2, r.y + 2, r.w - 4, r.h - 4, hov ? 0xF5B041 : col, 1);
    text(b, r.x + (r.w - text_w(label, sc)) / 2, r.y + (r.h - 7 * cell_of(sc)) / 2, sc, label, 0, 1);
}
#include "touch.inc"
/* логотип: изометрический воксельный куб и буквы из кубиков */
static void logo_cube(Batch *b, float x0, float y0, float s) {
    static const uint32_t C[3] = {0x7BD44F, 0x3F9A52, 0x2C6E43};
    const float k = 0.866f;
    V3 top[4] = {v3(x0, y0 - s, 0), v3(x0 + k * s, y0 - s * 0.5f, 0), v3(x0, y0, 0), v3(x0 - k * s, y0 - s * 0.5f, 0)};
    V3 lf[4] = {v3(x0 - k * s, y0 - s * 0.5f, 0), v3(x0, y0, 0), v3(x0, y0 + s, 0), v3(x0 - k * s, y0 + s * 0.5f, 0)};
    V3 rt[4] = {v3(x0, y0, 0), v3(x0 + k * s, y0 - s * 0.5f, 0), v3(x0 + k * s, y0 + s * 0.5f, 0), v3(x0, y0 + s, 0)};
    const V3 *F[3] = {top, lf, rt};
    for (int f = 0; f < 3; f++) for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
        V3 p[4]; float u[4] = {i / 3.0f, (i + 1) / 3.0f, (i + 1) / 3.0f, i / 3.0f}, v[4] = {j / 3.0f, j / 3.0f, (j + 1) / 3.0f, (j + 1) / 3.0f};
        for (int q = 0; q < 4; q++) {
            V3 a = vadd(vmul(F[f][0], (1 - u[q]) * (1 - v[q])), vmul(F[f][1], u[q] * (1 - v[q])));
            V3 c = vadd(vmul(F[f][3], (1 - u[q]) * v[q]), vmul(F[f][2], u[q] * v[q]));
            p[q] = vadd(a, c);
        }
        float sh = 0.9f + 0.1f * (float)((i * 3 + j * 5 + f) % 3) / 2.0f;
        bquad(b, p[0], p[1], p[2], p[3], C[f], sh, 1);
    }
}
static float logo_text(Batch *b, float x, float y, float sc, const char *s) {
    for (; *s; s++) {
        const char *p = strchr(FCH, *s);
        if (p && *s != ' ') for (int r = 0; r < 7; r++) for (int c = 0; c < 5; c++) if (FG[p - FCH][r] & (1 << (4 - c))) {
            float px = x + c * sc, py = y + r * sc;
            q2(b, px + sc * 0.25f, py + sc * 0.25f, sc, sc, 0x000000, 0.9f);
            uint32_t col = r < 3 ? 0x7BD44F : (r < 5 ? 0x4CB05A : 0x2F8A4E);
            q2(b, px, py, sc, sc, col, 1);
            q2(b, px, py, sc, sc * 0.22f, 0xFFFFFF, 0.45f);
            q2(b, px + sc * 0.78f, py, sc * 0.22f, sc, 0x000000, 0.22f);
        }
        x += 6 * sc;
    }
    return x;
}
static void draw_logo(Batch *b, float cx, float y) {
    float sc = 8.0f, tw = 10 * 6 * sc - sc;
    logo_cube(b, cx - tw / 2 - 20, y + 54, 46);
    logo_text(b, cx - tw / 2 + 56 - 20, y + 36, sc * 0.82f, "VOXELFIELD");
}
/* ---------- сетевая игра ---------- */
static void lan_key(SDL_Keycode s) {
    size_t n = strlen(lan_ip);
    if (s == SDLK_BACKSPACE) { if (n) lan_ip[n - 1] = 0; }
    else if (n < 15) { lan_ip[n] = s == SDLK_PERIOD ? '.' : (char)s; lan_ip[n + 1] = 0; }
}
static void lan_join_ip(uint32_t ip) {
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(NET_PORT); a.sin_addr.s_addr = ip;
    FILE *l = fopen(cfg_path("lan.cfg"), "w"); if (l) { fprintf(l, "%s\n", lan_ip); fclose(l); }
    net_join(&a);
}
static int ui_lan(Batch *b, float w, float mx, float my, int click) {
    float cx = w / 2; int act = A_NONE;
    panel(b, cx - 340, 24, 680, 672, 0xFAFAFA, 0.92f);
    text(b, cx - text_w("LAN GAME", 5) / 2, 38, 5, "LAN GAME", 0, 1);
    Rc host = {cx - 180, 94, 360, 50}; int hh = inrc(host, mx, my);
    ui_btn(b, host, "HOST GAME", 3, hh, 0x82E0AA);
    if (hh && click) act = A_HOST;
    Rc chb = {cx + 200, 94, 130, 50}; int hch = inrc(chb, mx, my);
    ui_btn(b, chb, net_cheats_allowed ? "CHEATS: ON" : "CHEATS: OFF", 2, hch, net_cheats_allowed ? 0x82E0AA : 0xF1948A);
    if (hch && click) { net_cheats_allowed = !net_cheats_allowed; snd2(S_UI, 0.8f); }
    char t[96]; snprintf(t, sizeof t, "%s  %s", MODE_NAMES[mode], g_map_names[map_sel]);
    text(b, cx - text_w(t, 2) / 2, 152, 2, t, 0, 1);
    text(b, cx - text_w("GAMES ON THE NETWORK", 2.5f) / 2, 184, 2.5f, "GAMES ON THE NETWORK", 0, 1);
    if (!nfound) text(b, cx - text_w("SEARCHING...", 2) / 2, 226, 2, "SEARCHING...", 0, 1);
    for (int i = 0; i < nfound && i < 5; i++) {
        Rc r = {cx - 310, 210.0f + i * 44, 620, 38}; struct in_addr ia; ia.s_addr = found[i].ip;
        snprintf(t, sizeof t, "%s  %s  %s  PLAYERS %d", inet_ntoa(ia), g_map_names[found[i].map % NUM_MAPS], MODE_NAMES[found[i].mode % NUM_MODES], found[i].players);
        int h = inrc(r, mx, my); ui_btn(b, r, t, 2, h, 0xE5E8E8);
        if (h && click) { snprintf(lan_ip, sizeof lan_ip, "%s", inet_ntoa(ia)); lan_join_ip(found[i].ip); }
    }
    text(b, cx - 310, 428, 2.5f, "JOIN BY IP", 0, 1);
    Rc fld = {cx - 310, 452, 330, 44}, jn = {cx + 40, 452, 270, 44};
    panel(b, fld.x, fld.y, fld.w, fld.h, 0xFFFFFF, 1); text(b, fld.x + 12, fld.y + 12, 3, lan_ip, 0, 1);
    int hj = inrc(jn, mx, my); ui_btn(b, jn, "JOIN", 3, hj, 0x82E0AA);
    if (hj && click) { struct in_addr ia; if (inet_pton(AF_INET, lan_ip, &ia) == 1) lan_join_ip(ia.s_addr); else snprintf(net_msg, sizeof net_msg, "NO ANSWER"); }
    static const char *K[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", ".", "DEL"};
    for (int i = 0; i < 12; i++) {
        Rc r = {cx - 310 + (i % 6) * 104.0f, 506.0f + (i / 6) * 50, 96, 42}; int h = inrc(r, mx, my);
        ui_btn(b, r, K[i], 2.5f, h, 0xE5E8E8);
        if (h && click) lan_key(i == 11 ? SDLK_BACKSPACE : (i == 10 ? SDLK_PERIOD : (SDL_Keycode)K[i][0]));
    }
    if (net_msg[0]) text(b, cx - text_w(net_msg, 2.5f) / 2, 612, 2.5f, net_msg, 0, 1);
    Rc back = {cx - 180, 638, 360, 46}; int hb = inrc(back, mx, my);
    ui_btn(b, back, "BACK", 3, hb, 0xE5E8E8);
    if (hb && click) act = A_BACK;
    return act;
}
/* меню админа хоста: игроки, выдача читов, кик (видит только хост) */
static int ui_admin(Batch *b, float w, float mx, float my, int click) {
    float cx = w / 2; int act = A_NONE;
    panel(b, cx - 340, 24, 680, 672, 0xFAFAFA, 0.92f);
    text(b, cx - text_w("ADMIN", 5) / 2, 38, 5, "ADMIN", 0, 1);
    int row = 0;
    for (int i = 0; i < MAXE && row < 11; i++) {
        if (i != 0 && !(i < nent && peer[i].used)) continue;
        float y = 104.0f + row * 46; char t[40];
        if (i == 0) snprintf(t, sizeof t, "PLAYER 0 (YOU)"); else snprintf(t, sizeof t, "PLAYER %d", i);
        text(b, cx - 320, y + 14, 2.5f, t, 0, 1);
        Rc c = {cx - 20, y, 210, 40}, k = {cx + 200, y, 120, 40};
        int hc = inrc(c, mx, my), on = host_cheat_of(i);
        ui_btn(b, c, on ? "CHEATS: ON" : "CHEATS: OFF", 2.5f, hc, on ? 0x82E0AA : 0xE5E8E8);
        if (hc && click) { host_toggle_cheat(i); snd2(S_UI, 0.8f); }
        if (i) { int hk = inrc(k, mx, my); ui_btn(b, k, "KICK", 2.5f, hk, 0xF1948A); if (hk && click) { host_kick(i); snd2(S_UI2, 0.8f); } }
        row++;
    }
    Rc back = {cx - 180, 638, 360, 46}; int hb = inrc(back, mx, my);
    ui_btn(b, back, "BACK", 3, hb, 0xE5E8E8);
    if (hb && click) act = A_BACK;
    return act;
}
/* выбор карты: маленькие сверху, большие снизу */
static int ui_maps(Batch *b, float w, float mx, float my, int click) {
    float cx = w / 2;
    panel(b, cx - 340, 40, 680, 640, 0xFAFAFA, 0.9f);
    text(b, cx - text_w("SELECT MAP", 5) / 2, 62, 5, "SELECT MAP", 0, 1);
    int over = map_sel, act = A_NONE;
    for (int i = 0; i < NUM_MAPS; i++) {
        int big = i >= NUM_SMALL, k = i % NUM_SMALL;
        Rc r = {cx - 325 + (k % 4) * 164, (big ? 342.0f : 154.0f) + (k / 4) * 58, 158, 50};
        int hov = inrc(r, mx, my); if (hov) over = i;
        ui_btn(b, r, g_map_names[i], 2, hov, i == map_sel ? 0x82E0AA : 0xE5E8E8);
        if (hov && click) { opt[O_MAP] = i; opt_apply(); cfg_save(); page = PG_PLAY; snd2(S_UI, 0.8f); }
    }
    text(b, cx - text_w("SMALL MAPS", 3) / 2, 120, 3, "SMALL MAPS", 0, 1);
    text(b, cx - text_w("LARGE MAPS", 3) / 2, 308, 3, "LARGE MAPS", 0, 1);
    text(b, cx - text_w(g_map_desc[over], 2) / 2, 500, 2, g_map_desc[over], 0, 1);
    Rc back = {cx - 180, 590, 360, 46};
    int hov = inrc(back, mx, my);
    ui_btn(b, back, "BACK", 3, hov, 0xE5E8E8);
    if (hov && click && page == PG_MAPS) { act = A_BACK; snd2(S_UI2, 0.8f); }
    return act;
}
/* меню читов: узкая панель слева, игра видна и не останавливается */
static int ui_cheat(Batch *b, float mx, float my, int click) {
    int act = A_NONE;
    panel(b, 14, 210, 330, 360, 0xFAFAFA, 0.82f);
    text(b, 179 - text_w("CHEATS", 4) / 2, 224, 4, "CHEATS", 0, 1);
    static const char *NAME[2] = {"FLIGHT", "INFINITE AMMO"};
    for (int i = 0; i < 2; i++) {
        int o = i ? O_CAMMO : O_CFLY;
        Rc r = {28, 270.0f + i * 50, 302, 42};
        int hov = inrc(r, mx, my); char t[40]; snprintf(t, sizeof t, "%s: %s", NAME[i], opt[o] ? "ON" : "OFF");
        ui_btn(b, r, t, 2, hov, opt[o] ? 0x82E0AA : 0xE5E8E8);
        if (hov && click) { opt[o] = !opt[o]; if (o == O_CFLY) { E[0].fly = opt[o]; E[0].vy = 0; } cfg_save(); snd2(S_UI, 0.8f); }
    }
    char t[40]; snprintf(t, sizeof t, "BOT BRAINS %d%%", (opt[O_BOTIQ] + 1) * 5);
    text(b, 179 - text_w(t, 2) / 2, 376, 2, t, 0, 1);
    static const int STEP_[4] = {-5, -1, 1, 5};
    static const char *LAB[4] = {"--", "-", "+", "++"};
    for (int i = 0; i < 4; i++) {
        Rc r = {28.0f + i * 77, 398, 71, 40};
        int hov = inrc(r, mx, my);
        ui_btn(b, r, LAB[i], 3, hov, 0xE5E8E8);
        if (hov && click) { int v = opt[O_BOTIQ] + STEP_[i]; opt[O_BOTIQ] = v < 0 ? 0 : (v > 39 ? 39 : v); cfg_save(); snd2(S_UI, 0.8f); }
    }
    Rc n = {28, 450, 302, 42}, c = {28, 510, 302, 42};
    int hn = inrc(n, mx, my), hc = inrc(c, mx, my);
    ui_btn(b, n, autopilot ? "BOT PLAYS FOR ME: ON" : "BOT PLAYS FOR ME: OFF", 2, hn, autopilot ? 0x82E0AA : 0xE5E8E8);
    ui_btn(b, c, "CLOSE (F1)", 2, hc, 0xE5E8E8);
    if (hn && click) {
        autopilot = !autopilot; snd2(S_UI, 0.8f);
        E[0].trig = 0; E[0].fly = !autopilot && opt[O_CFLY]; E[0].vy = 0;
        if (autopilot) ai_reset(0);
    }
    if (hc && click) act = A_RESUME;
    return act;
}
/* рисует страницу и обрабатывает клик; возвращает действие */
static int pause_n = 3;
static int ui_page(Batch *b, float w, float mx, float my, int click, int ingame) {
    if (page == PG_MAPS) return ui_maps(b, w, mx, my, click);
    if (page == PG_CHEAT) return ui_cheat(b, mx, my, click);
    if (page == PG_ADMIN) return ui_admin(b, w, mx, my, click);
    if (page == PG_LAN) return ui_lan(b, w, mx, my, click);
    if (page == PG_TOUCH) return ui_touch_edit(b, w, mx, my, (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) != 0);
    static Row prow[5];
    if (page == PG_PAUSE) {
        int k = 0; prow[k++] = ROWS_PAUSE[0]; prow[k++] = ROWS_PAUSE[1];
        if (net_role == 1) prow[k++] = ROWS_PAUSE[4];
        prow[k++] = ROWS_PAUSE[2];
        if (CHEATS_ON) prow[k++] = ROWS_PAUSE[3];
        pause_n = k;
    }
    const Row *rows = page == PG_PLAY ? ROWS_PLAY : (page == PG_SETTINGS ? ROWS_SET : (page == PG_GFX ? ROWS_GFX : (page == PG_PAUSE ? prow : ROWS_MAIN)));
    int n = page == PG_PLAY ? ROWS_N(ROWS_PLAY) : (page == PG_SETTINGS ? ROWS_N(ROWS_SET) : (page == PG_GFX ? ROWS_N(ROWS_GFX) : (page == PG_PAUSE ? pause_n : ROWS_N(ROWS_MAIN))));
    const char *title = page == PG_PLAY ? "NEW MATCH" : (page == PG_SETTINGS ? "SETTINGS" : (page == PG_GFX ? "GRAPHICS" : (page == PG_PAUSE ? "PAUSE" : "")));
    float cx = w / 2, step = n > 10 ? 40.0f : (n > 5 ? 52.0f : (n == 4 ? 64.0f : 74.0f)), top = n > 10 ? 116.0f : (n > 5 ? 130.0f : 250.0f), ph = top + n * step + 60;
    if (ingame) q2(b, 0, 0, w, 720, 0x000000, 0.45f);
    panel(b, cx - 340, 40, 680, ph > 660 ? 664 : ph - 20, 0xFAFAFA, 0.9f);
    if (page == PG_MAIN) draw_logo(b, cx, 52); else text(b, cx - text_w(title, 6) / 2, 66, 6, title, 0, 1);
    int act = A_NONE;
    for (int i = 0; i < n; i++) {
        float y = top + i * step;
        if (rows[i].o < 0) {
            Rc r = {cx - 180, y + 2, 360, step - 10};
            int hov = inrc(r, mx, my);
            char lb[48]; snprintf(lb, sizeof lb, "%s", rows[i].label);
            if (rows[i].act == A_MAPS) snprintf(lb, sizeof lb, "MAP: %s %s", g_map_names[map_sel], map_sel < NUM_SMALL ? "(S)" : "(L)");
            ui_btn(b, r, lb, rows[i].act == A_MAPS ? 2.5f : 3, hov, rows[i].act == A_START || rows[i].act == A_PLAY ? 0x82E0AA : 0xE5E8E8);
            if (hov && click) act = rows[i].act;
        } else {
            int o = rows[i].o; char s[32]; opt_text(o, s, sizeof s);
            float bh = step > 45 ? 42 : step - 5;
            text(b, cx - 310, y + bh / 2 - 7, 2.5f, rows[i].label, 0, 1);
            Rc l = {cx - 30, y + 2, 46, bh}, r = {cx + 264, y + 2, 46, bh};
            ui_btn(b, l, "-", 3, inrc(l, mx, my), 0xE5E8E8); ui_btn(b, r, "+", 3, inrc(r, mx, my), 0xE5E8E8);
            text(b, cx + 140 - text_w(s, 2.5f) / 2, y + bh / 2 - 7, 2.5f, s, 0, 1);
            int d = click ? (inrc(l, mx, my) ? -1 : (inrc(r, mx, my) ? 1 : 0)) : 0;
            if (d) {
                opt[o] = (opt[o] + d + OPT_N[o]) % OPT_N[o];
                opt_apply();
                if (o == O_SHADOW) { if (state == 2) render_world_build(); else built_map = -1; }   /* карта грузится только при START */
                if (o == O_CFLY || o == O_CHEATS) { E[0].fly = opt[O_CHEATS] && opt[O_CFLY]; E[0].vy = 0; }
                cfg_save(); snd2(S_UI, 0.8f);
            }
        }
    }
    if (page == PG_PLAY) {
        text(b, cx - text_w(MODE_DESC[mode], 2) / 2, 606, 2, MODE_DESC[mode], 0, 1);
        text(b, cx - text_w(g_map_desc[map_sel], 2) / 2, 630, 2, g_map_desc[map_sel], 0, 1);
    } else if (page == PG_MAIN && !g_touch) {
        static const char *HELP[3] = {"WASD MOVE  SHIFT RUN  SPACE JUMP  C CROUCH  F FLY", "LMB FIRE  RMB ZOOM  R RELOAD  G GRENADE  1-3 WEAPONS", "TAB SCORES  ESC PAUSE  M MUTE"};
        panel(b, cx - 340, 600, 680, 90, 0xFAFAFA, 0.85f);
        for (int i = 0; i < 3; i++) text(b, cx - text_w(HELP[i], 2) / 2, 610 + i * 26, 2, HELP[i], 0, 1);
    }
    if (act != A_NONE) snd2(S_UI2, 0.8f);
    return act;
}

/* самопроверка: все цели карты достижимы пешком */
static void obj_check_one(const char *what, int k, MapPt p) {
    int n = nav_node(p.x, p.y, p.z);
    int ok = n >= 0 && nreach[n] && fabsf(nsurf[n / NL][n % NL] - p.z) < 1.0f;
    if (!ok) printf("  UNREACHABLE %s %d at %.0f %.0f %.1f\n", what, k, p.x, p.y, p.z);
}
static void obj_check(void) {
    for (int i = 0; i < 2; i++) obj_check_one("flag", i, g_flag[i]);
    for (int i = 0; i < 3; i++) obj_check_one("point", i, g_point[i]);
    for (int i = 0; i < g_item_count; i++) obj_check_one("item", i, (MapPt){ g_items[i].x, g_items[i].y, g_items[i].z });
    for (int i = 0; i < g_pad_count; i++) obj_check_one("pad", i, (MapPt){ g_pads[i].x, g_pads[i].y, g_pads[i].z });
}

/* ============ таблица счёта (виртуальный экран высотой 720) ============ */
static void build_scores(Batch *b, float w) {
    q2(b, w / 2 - 360, 130, 720, 470, 0xFAFAFA, 0.93f);
    for (int t = 0; t < 2; t++) {
        float x = w / 2 - 340 + t * 360, y = 185;
        q2(b, x, 145, 320, 28, t ? 0xE57373 : 0x64B5F6, 1);
        text(b, x + 8, 152, 2, t ? "RED      KILLS DEATHS" : "BLUE     KILLS DEATHS", 0, 1);
        for (int i = 0; i < nent && y < 590; i++) if (E[i].active && E[i].team == t && !E[i].kind) {
            char n[24], l[48]; nm(i, n, sizeof n); snprintf(l, sizeof l, "%-9s%5d %6d", n, E[i].kills, E[i].deaths);
            if (i == 0) q2(b, x, y - 4, 320, 22, 0xFFE082, 1);
            text(b, x + 8, y, 2, l, 0, 1); y += 24;
        }
    }
}

#include "deploy.inc"

/* ============ матч ============ */
static void loading_screen(void) {
    int w, h; SDL_GL_GetDrawableSize(g_win, &w, &h);
    g_ui_px = h / 720.0f;
    float vw = w * 720.0f / h;
    Batch b = {0};
    q2(&b, 0, 0, vw, 720, 0x1B2430, 1);
    q2(&b, vw / 2 - 154, 326, 308, 68, 0x000000, 1); q2(&b, vw / 2 - 150, 330, 300, 60, 0xF4F4F4, 1);
    text(&b, vw / 2 - text_w("LOADING", 4) / 2, 346, 4, "LOADING", 0, 1);
    glViewport(0, 0, w, h);
    M4 O = mat_ortho(vw, 720), I = m_id();
    glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glLoadMatrixf(O.m);
    glMatrixMode(GL_MODELVIEW);  glLoadMatrixf(I.m);
    draw_batch(&b);
    glEnable(GL_DEPTH_TEST);
    SDL_GL_SwapWindow(g_win);
    free(b.v);
}
static void start_match(void) {
    load_map(map_sel);
    if (built_map != map_sel) {                     /* повторный матч на той же карте - сразу */
        loading_screen();
        world_build(); render_world_build();
        built_map = map_sel;
    }
    place_objects();
    blind = 0; glass_restore(); autopilot = 0; rv_fb = g_theme.reverb; audio_reset(); audio_music_next(); obj_reset(); hurt_t = 0;
    memset(E, 0, sizeof E); memset(pr, 0, sizeof pr); memset(parts, 0, sizeof parts); memset(trs, 0, sizeof trs);
    memset(booms, 0, sizeof booms); memset(feedt, 0, sizeof feedt); memset(clouds, 0, sizeof clouds);
    dp_sel = -1; dp_first = 1; dp_mouse_hold = 0; blind_hold = 0; dual_left = 0;
    score[0] = score[1] = 0; team_seen_t[0] = team_seen_t[1] = 99; wave = 0; zleft = 0; zbreak = 0; zspawn_t = 0;
    static const int TEAM[8] = {0, 1, 2, 4, 6, 8, 10, 12};
    int ts = mode == 0 ? 1 : (mode == 1 ? 2 : (mode == MODE_CTF ? 8 : (mode == MODE_DOM ? 10 : 12)));
    if (map_sel < NUM_SMALL && ts > 6) ts = mode == MODE_CTF ? 5 : 6;      /* на маленьких картах тесно */
    if (opt[O_TEAM]) ts = TEAM[opt[O_TEAM]];
    int base = mode == MODE_CTF ? 3 : (mode == MODE_DOM ? 200 : (ts * 5 < 10 ? 10 : ts * 5));
    score_limit = mode == MODE_ZOMBIE || opt[O_LEN] == 3 ? 0 : (opt[O_LEN] == 0 ? (base + 1) / 2 : (opt[O_LEN] == 2 ? base * 2 : base));
    nent = mode == 3 ? MAXE : ts * 2;
    for (int i = 0; i < nent; i++) {
        Ent *e = &E[i];
        e->team = mode == 3 ? (i < 4 ? 0 : 1) : (i < ts ? 0 : 1);
        e->active = mode == 3 ? (i < 4) : 1;
        e->h = STANDH; e->scale = 1; e->target = -1; e->burst = 3;
        e->skill = e->skill0 = DF[diff].lo + (DF[diff].hi - DF[diff].lo) * frand();
        e->weapon = 0; e->loadout = 0;
    }
    if (nent > 0) { respawn(0); E[0].p = v3(g_spawn_x, g_spawn_z, g_spawn_y); cam_y = E[0].p.y + E[0].h - 0.2f; E[0].prot = 1.5f; }
    for (int i = 1; i < nent; i++) if (E[i].active) respawn(i);
    if (mode == 3) start_wave();
    dp_build();
    if (!g_selftest) { E[0].alive = 0; E[0].hp = 0; E[0].respawn = 0; E[0].dead_t = 5; }   /* сначала экран высадки */
    if (net_want_host) { net_want_host = 0; net_host_open(); }
    touch_reset();
    state = 1; SDL_SetRelativeMouseMode(SDL_TRUE);
}

/* дешёвый фон меню: кубические башни, строить карту не нужно */
static void build_backdrop(Batch *b) {
    static const uint32_t C[5] = {0x8E6E53, 0x6B7B8C, 0xB0533C, 0x5E8C61, 0xC9B78F};
    bbox(b, &IDM, v3(0, -0.5f, 0), v3(60, 0.5f, 60), g_theme.ground, 1);
    for (int x = -9; x <= 9; x++) for (int z = -9; z <= 9; z++) {
        unsigned n = ((unsigned)(x + 31) * 73856093u) ^ ((unsigned)(z + 57) * 19349663u);
        n = (n ^ (n >> 13)) * 1274126177u; n ^= n >> 16;
        if (n % 4 || (abs(x) < 2 && abs(z) < 2)) continue;
        float h = 1 + (float)((n >> 4) % 6);
        for (int y = 0; y < (int)h; y++)
            bbox(b, &IDM, v3(x * 4.0f, y + 0.5f, z * 4.0f), v3(1.5f, 0.49f, 1.5f), C[(n >> 8) % 5], 1);
    }
}

int main(int argc, char **argv) {
    int selftest = 0, st_mode = 0, st_map = 0, st_frames = 3600;
    if (argc > 1 && !strcmp(argv[1], "--selftest")) {
        selftest = 1; g_selftest = 1;
        if (argc > 2) st_mode = atoi(argv[2]);
        if (argc > 3) st_map = atoi(argv[3]);
        if (argc > 4) diff = atoi(argv[4]);
        if (argc > 5) st_frames = atoi(argv[5]);
    }
    srand(selftest ? 12345u : (unsigned)SDL_GetPerformanceCounter());
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");               /* меню работают от касаний как от мыши */
#ifdef __ANDROID__
    g_touch = 1;
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);      /* старые функции OpenGL выполняет gles_compat.c */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    opt[O_SHADERS] = 0; opt[O_LIGHT] = 0; opt[O_REFL] = 0; opt[O_BLOOM] = 0; opt[O_RAYS] = 0; opt[O_LENS] = 0; opt[O_GRAIN] = 0; opt[O_BLUR] = 0;   /* лёгкая графика по умолчанию */
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);       /* никакого сглаживания */
    SDL_Window *win = SDL_CreateWindow("Voxelfield", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 720, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
#ifdef __ANDROID__
        | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS
#endif
        );
    if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
#ifdef __ANDROID__
#endif
    SDL_GL_SetSwapInterval(1);
    if (selftest) audio_ok = 1;
    else {
        SDL_AudioSpec want, have; memset(&want, 0, sizeof want);
        want.freq = SRATE; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 1024; want.callback = audio_cb;
        audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio_dev) audio_ok = 1;
        else fprintf(stderr, "audio disabled: %s\n", SDL_GetError());
    }
    IDM = m_id();
    audio_init_bank();
    if (audio_dev) SDL_PauseAudioDevice(audio_dev, 0);   /* играть только готовый банк */
        if (!selftest) { cfg_load(); opt_apply(); touch_load(); }
    load_map(map_sel); state = 0;               /* только цвета неба для меню */
    g_win = win;
    SDL_SetRelativeMouseMode(SDL_FALSE);
    if (selftest) { mode = st_mode; map_sel = st_map; start_match(); }

    glEnable(GL_DEPTH_TEST); glDisable(GL_MULTISAMPLE); glEnable(GL_BLEND);
    post_init();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_COLOR_ARRAY);

    int running = 1, mclick = 0, gclick = 0, ui_click = 0, frames = 0, nan_cnt = 0;
    float title_t = 0, mt = 0, peak = 0, acc = 0;
    Uint64 last = SDL_GetPerformanceCounter();
    while (running) {
        SDL_Event ev;
        while (!selftest && SDL_PollEvent(&ev)) {
            if (ev.type == SDL_FINGERDOWN || ev.type == SDL_FINGERMOTION || ev.type == SDL_FINGERUP) {
                g_touch = 1;
                if (state == 1 && !deploy_on) { int ww, wh; SDL_GetWindowSize(win, &ww, &wh); touch_event(&ev, ww, wh); }
                continue;
            }
            if (ev.type == SDL_QUIT) running = 0;
            else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keycode s = ev.key.keysym.sym;
#ifndef __ANDROID__
                g_touch = 0;
#endif
                if (state == 0 && page == PG_LAN && ((s >= SDLK_0 && s <= SDLK_9) || s == SDLK_PERIOD || s == SDLK_BACKSPACE)) lan_key(s);
                else if (s == SDLK_ESCAPE || s == SDLK_AC_BACK) {
                    if (page == PG_LAN && state == 0) page = PG_MAIN;
                    else if (page == PG_TOUCH) page = PG_SETTINGS;
                    else if (page == PG_ADMIN) page = PG_PAUSE;
                    else
                    if (state == 1) { state = 2; page = PG_PAUSE; SDL_SetRelativeMouseMode(SDL_FALSE); }
                    else if (page == PG_GFX) page = PG_SETTINGS;
                    else if (page == PG_MAPS) page = PG_PLAY;
                    else if (page == PG_CHEAT) { state = 1; SDL_SetRelativeMouseMode(SDL_TRUE); }
                    else if (page == PG_SETTINGS) page = state ? PG_PAUSE : PG_MAIN;
                    else if (state == 2) { state = 1; SDL_SetRelativeMouseMode(SDL_TRUE); }
                    else page = PG_MAIN;
                }
                else if (s == SDLK_F1 && CHEATS_ON && state) {
                    if (state == 1) { state = 2; page = PG_CHEAT; SDL_SetRelativeMouseMode(SDL_FALSE); }
                    else if (page == PG_CHEAT) { state = 1; SDL_SetRelativeMouseMode(SDL_TRUE); }
                    else if (page == PG_PAUSE) page = PG_CHEAT;
                }
                else if (s == SDLK_m) master = master > 0.001f ? 0.0f : fmaxf(0.1f, opt[O_VOL] * 0.1f);
                else if (state == 1) {
                    if (s == SDLK_f && opt[O_FLY]) { E[0].fly = !E[0].fly; E[0].vy = 0; }
                    else if (s == SDLK_r && E[0].alive) start_reload(&E[0]);
                    else if (s == SDLK_g) gclick = 1;
                    else if (bot_drives()) { }                 /* за игрока действует бот */
                    else if (s >= SDLK_1 && s <= SDLK_3) switch_weapon(slot_weapon(&E[0], (int)(s - SDLK_1)));
                }
            } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && state == 1) {
                state = 2; page = PG_PAUSE; SDL_SetRelativeMouseMode(SDL_FALSE);
            } else if (ev.type == SDL_MOUSEWHEEL && state == 1 && !bot_drives()) {
                int cur = 0;
                for (int k = 0; k < 3; k++) if (slot_weapon(&E[0], k) == E[0].weapon) cur = k;
                switch_weapon(slot_weapon(&E[0], (cur + (ev.wheel.y > 0 ? 1 : 2)) % 3));
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                if (state == 1 && !deploy_on) { if (!g_touch) mclick = 1; } else ui_click = 1;
            } else if (ev.type == SDL_MOUSEMOTION && state == 1 && E[0].alive && !bot_drives() && !g_touch) {
                float sens = 0.0022f * sens_mul * (1.0f - 0.7f * zoom_f);
                E[0].yaw += ev.motion.xrel * sens;
                E[0].pitch = clampf(E[0].pitch - ev.motion.yrel * sens * (opt[O_INV] ? -1.0f : 1.0f), -1.5f, 1.5f);
            }
        }
        if (g_touch && state == 1 && !deploy_on) {          /* кнопки и взгляд пальцем */
            if (t_menu_req) { state = 2; page = PG_PAUSE; touch_reset(); }
            if (t_reload_req && E[0].alive && !bot_drives()) start_reload(&E[0]);
            if (t_slot_req && E[0].alive && !bot_drives()) switch_weapon(slot_weapon(&E[0], t_slot_req - 1));
            if (E[0].alive && !bot_drives()) {
                float sens = 0.0030f * sens_mul * (1.0f - 0.7f * zoom_f);
                E[0].yaw += t_dyaw * sens;
                E[0].pitch = clampf(E[0].pitch - t_dpitch * sens * (opt[O_INV] ? -1.0f : 1.0f), -1.5f, 1.5f);
            }
            t_dyaw = t_dpitch = 0; t_reload_req = t_slot_req = t_menu_req = 0;
        } else if (g_touch) touch_reset();
        float dt;
        if (selftest) dt = 1.0f / 60.0f;
        else {
            Uint64 now = SDL_GetPerformanceCounter();
            dt = (float)(now - last) / (float)SDL_GetPerformanceFrequency(); last = now;
            dt = clampf(dt, 1e-4f, 0.05f);
        }
        net_update();
        if (state == 0 && page == PG_LAN) { find_open(); find_poll(); }
        else if (sock_f >= 0) find_close();
        int w, h; SDL_GL_GetDrawableSize(win, &w, &h);
        g_ui_px = h / 720.0f;
        int shaders = opt[O_SHADERS];
        PostFx fx; memset(&fx, 0, sizeof fx);
        post_begin(w, h, PIXEL[opt[O_PIXEL]], shaders);
        fx.bloom = opt[O_BLOOM]; fx.rays = opt[O_RAYS]; fx.lens = opt[O_LENS]; fx.grain = opt[O_GRAIN];
        fx.blur = opt[O_BLUR]; fx.retro = opt[O_RETRO]; fx.aspect = (float)w / h;
        glClearColor(1, 1, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        hud_b.n = 0;

        if (state == 0) {
            mt += dt; muffle = 0; audio_reset();
            float a = mt * 0.08f;
            V3 eye = v3(cosf(a) * 34, 19, sinf(a) * 34);
            M4 P = mat_persp(55.0f * PI / 180.0f, (float)w / h, 0.5f, 600.0f);
            M4 V = mat_look(eye, vnorm(vsub(v3(0, 2, 0), eye)), 0);
            glMatrixMode(GL_PROJECTION); glLoadMatrixf(P.m);
            glMatrixMode(GL_MODELVIEW);  glLoadMatrixf(V.m);
            render_sky(eye); render_fog(0); glEnable(GL_FOG);
            gfx_time += dt; fx.time = gfx_time;
            dyn_b.n = 0; build_backdrop(&dyn_b);
            if (shaders) post_world_shader(0, gfx_time, NULL, 0);
            draw_batch(&dyn_b); post_world_end(); glDisable(GL_FOG);
            post_end(&fx);
            float vw = w * 720.0f / h;
            int ix, iy, ww, wh; SDL_GetMouseState(&ix, &iy); SDL_GetWindowSize(win, &ww, &wh);
            float mx = ww > 0 ? ix * vw / ww : 0, my = wh > 0 ? iy * 720.0f / wh : 0;
            int act = ui_page(&hud_b, vw, mx, my, ui_click, 0); ui_click = 0;
            if (act == A_PLAY) page = PG_PLAY;
            else if (act == A_SETTINGS) page = PG_SETTINGS;
            else if (act == A_GFX) page = PG_GFX;
            else if (act == A_MAPS) page = PG_MAPS;
            else if (act == A_BACK) page = page == PG_GFX || page == PG_TOUCH ? PG_SETTINGS : (page == PG_MAPS ? PG_PLAY : PG_MAIN);
            else if (act == A_START) { net_stop(); start_match(); }
            else if (act == A_LAN) { page = PG_LAN; net_msg[0] = 0; }
            else if (act == A_HOST) { net_stop(); net_want_host = 1; start_match(); }
            else if (act == A_TOUCH) page = PG_TOUCH;
            else if (act == A_QUIT) running = 0;
        } else {
            int mdown = !g_touch && (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) != 0;
            int rmb = !g_touch && (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_RMASK) != 0;
            lis_pos = eye_pos(&E[0]); lis_yaw = E[0].yaw;
            int cheating = state == 2 && page == PG_CHEAT;       /* меню читов: игра идёт дальше */
            int playing = state == 1 || cheating || net_role != 0;      /* в сетевой игре пауза не останавливает остальных */
            cheating_now = cheating;
            if (cheating) { mdown = 0; rmb = 0; mclick = 0; gclick = 0; }   /* мышь занята меню */
            if (state == 1 && bot_drives() && !E[0].alive && E[0].respawn <= 0 && E[0].dead_t > 1.3f && winner < 0) dp_deploy();
            {   int was = deploy_on;                                /* экран высадки: игра идёт, мышь свободна */
                deploy_on = state == 1 && !bot_drives() && !E[0].alive && E[0].dead_t > 1.3f && winner < 0 && !selftest;
                if (deploy_on) SDL_SetRelativeMouseMode(SDL_FALSE);
                else if (was && state == 1) SDL_SetRelativeMouseMode(SDL_TRUE); }
            if (!mdown) dp_mouse_hold = 0;
            if (deploy_on || dp_mouse_hold) { mdown = 0; rmb = 0; mclick = 0; gclick = 0; }
            const Uint8 *keys = SDL_GetKeyboardState(NULL);
            if (playing) acc += dt;
            while (acc >= STEP - 1e-5f) {                 /* физика и ИИ не зависят от FPS */
                acc -= STEP;
                if (winner < 0) {
                    {   PlayerCmd cmd; memset(&cmd, 0, sizeof cmd);
                        if (state == 1 || cheating) cmd = g_touch ? touch_cmd() : cmd_from_keys(keys, mdown, mclick, rmb, gclick);
                        player_update(STEP, &cmd); }
                    mclick = 0; gclick = 0;
                    team_seen_t[0] += STEP; team_seen_t[1] += STEP;
                    if (net_role == 2) { net_client_tick(STEP); clouds_update(STEP); }
                    else {
                        bot_iq_update();
                        for (int i = 1; i < nent; i++) if (E[i].active) {
                            if (E[i].remote) net_remote_tick(i, STEP);
                            else if (E[i].kind) zombie_think(i, STEP); else bot_think(i, STEP);
                        }
                        separate();
                        if (mode == MODE_ZOMBIE) zombie_manager(STEP);
                        proj_update(STEP);
                        clouds_update(STEP);
                    }
                } else if ((end_t -= STEP) <= 0) { net_stop(); state = 0; page = PG_MAIN; SDL_SetRelativeMouseMode(SDL_FALSE); }
                if (net_role != 2) obj_update(STEP);
                if (hurt_t > 0) hurt_t -= STEP;
            }
            if (!playing) dt = 0;                          /* на паузе эффекты замирают */
            if (blind_hold > 0) blind_hold -= dt;
            else { blind *= expf(-4.5f * dt); blind = fmaxf(0, blind - 0.12f * dt); }
            for (int i = 0; i < 800; i++) if (parts[i].life > 0) {
                Part *q = &parts[i];
                if (q->kind == 1) { q->v = vmul(q->v, expf(-2.5f * dt)); q->v.y += 1.6f * dt; q->size += 0.09f * dt; }
                else q->v.y -= 14 * dt;
                V3 n = vadd(q->p, vmul(q->v, dt));
                if (q->kind == 2 && collides(n.x, n.y, n.z, 0.01f) && q->v.y < 0) {     /* гильза отскакивает */
                    q->v = v3(q->v.x * 0.5f, -q->v.y * 0.35f, q->v.z * 0.5f); n = q->p;
                }
                q->p = n;
                if (q->p.y < 0.02f) { q->p.y = 0.02f; q->v = v3(0,0,0); }
                q->life -= dt;
            }
            for (int i = 0; i < 96; i++) if (trs[i].life > 0) trs[i].life -= dt;
            for (int i = 0; i < 16; i++) if (booms[i].r > 0) { booms[i].t += dt; if (booms[i].t > 0.7f) booms[i].r = 0; }
            for (int i = 0; i < 5; i++) if (feedt[i] > 0) feedt[i] -= dt;

            Ent *p = &E[0];
            gfx_time += dt;
            if (dt > 0) {
                static float ly, lp;
                float rate = (fabsf(wrapang(p->yaw - ly)) + fabsf(p->pitch - lp)) / dt;
                ly = p->yaw; lp = p->pitch;
                turn_rate += (fminf(rate, 8.0f) - turn_rate) * fminf(1, (rate > turn_rate ? 20.0f : 8.0f) * dt);
            }
            float cyaw = p->yaw + p->punchy, cp = clampf(p->pitch + p->punchp, -1.5f, 1.5f), roll_t = 0;
            V3 eye = v3(p->p.x, cam_y, p->p.z);
            CamIn ci; memset(&ci, 0, sizeof ci);
            ci.dt = dt; ci.yaw = cyaw; ci.pitch = cp; ci.walk = p->walk; ci.speed = p->speed_now; ci.strafe = (float)strafe_in; ci.vy = p->vy;
            ci.sprint = sprint_f; ci.zoom = zoom_f; ci.ground = p->on_ground; ci.alive = p->alive;
            ci.strength = opt[O_CAM] == 0 ? 0 : (opt[O_CAM] == 1 ? 1.0f : 1.8f);
            ci.wall_dist = p->alive && cp > -0.7f ? ray_world(eye, aim_dir(cyaw, cp), 1.5f) : 1.5f;   /* взгляд в пол не мешает рокет-джампу */
            cam = camfx_update(&ci);
            if (p->alive) {
                V3 side = v3(cosf(cyaw), 0, sinf(cyaw));
                V3 want = vadd(eye, v3(side.x * cam.dx, cam.dy, side.z * cam.dx));
                if (!pcol(want)) eye = want;
                cyaw += cam.yaw; cp = clampf(cp + cam.pitch, -1.55f, 1.55f);
            } else if (deploy_on) {                       /* вид сверху на выбранную точку */
                V3 at = dp_focus();
                eye = v3(at.x, at.y + 26.0f, at.z + 17.0f); cyaw = 0; cp = -1.0f;
            } else { eye.y = p->p.y + 0.35f; cp = -0.4f; roll_t = fminf(1, p->dead_t * 2) * 1.3f; }
            lis_pos = eye; lis_yaw = cyaw; audio_env(dt);
            cam_roll += (roll_t - cam_roll) * fminf(1, 10 * dt);
            float base_fov = 60.0f + opt[O_FOV] * 5.0f;
            float fov = base_fov + ((p->weapon == 5 ? 20.0f : 55.0f) - base_fov) * zoom_f + cam.fov;
            M4 P = mat_persp(fov * PI / 180.0f, (float)w / h, 0.08f, 500.0f);
            M4 V = mat_look(eye, aim_dir(cyaw, cp), cam_roll + cam.roll);
            view.eye = eye; view.r = v3(V.m[0], V.m[4], V.m[8]); view.u = v3(V.m[1], V.m[5], V.m[9]); view.f = aim_dir(cyaw, cp);
            view.k = tanf(fov * PI / 360.0f) / tanf(30.0f * PI / 180.0f);

            dyn_b.n = 0;
            V3 sun = vnorm(v3(g_theme.sun_x, g_theme.sun_y, g_theme.sun_z));
            for (int i = 1; i < nent; i++) if (E[i].active) {
                g_dim = g_theme.sun[0] <= 0 || ray_world(eye_pos(&E[i]), sun, 50) >= 49.9f ? 1.0f : 0.65f;
                g_vox = vlen(vsub(E[i].p, eye)) < 28 ? 0.12f : 0.0f;
                draw_ent(&dyn_b, &E[i]);
            }
            g_dim = 1; g_vox = 0.1f;
            for (int i = 0; i < 64; i++) if (pr[i].active) draw_proj(&dyn_b, &pr[i]);
            draw_objects(&dyn_b);
            g_vox = 0;
            draw_clouds(&dyn_b);
            for (int i = 0; i < 800; i++) if (parts[i].life > 0) {
                const Part *q = &parts[i];
                float al = q->kind == 1 ? fminf(0.34f, q->life * 0.5f) : fminf(1, q->life * 3);
                bbox(&dyn_b, &IDM, q->p, v3(q->size, q->size, q->size), q->col, al);
            }
            for (int i = 0; i < 96; i++) if (trs[i].life > 0) draw_tracer(&dyn_b, trs[i].mine ? player_muzzle() : trs[i].a, trs[i].b, trs[i].life / 0.07f);
            for (int i = 0; i < 16; i++) if (booms[i].r > 0) draw_boom(&dyn_b, &booms[i]);
            draw_glass(&dyn_b, eye);                        /* прозрачное - последним */
            g_pv = m_mul(P, V);
            glMatrixMode(GL_PROJECTION); glLoadMatrixf(P.m);
            glMatrixMode(GL_MODELVIEW);  glLoadMatrixf(V.m);
            float wl = water_level(eye.x, eye.z);
            int under = p->alive && eye.y < wl;
            int reflect = 0;
            if (shaders && opt[O_REFL] && g_water_count && eye.y > g_water[0].y) {
                /* отражение: тот же мир вверх ногами относительно поверхности, без того, что под водой */
                float L = g_water[0].y;
                M4 flip = m_id(); flip.m[5] = -1; flip.m[13] = 2 * L;
                M4 mir = m_mul(V, flip);
                glLoadMatrixf(mir.m);
                render_sky(v3(eye.x, 2 * L - eye.y, eye.z));
                glLoadMatrixf(V.m);
                GLdouble plane[4] = {0, -1, 0, L};
                glClipPlane(GL_CLIP_PLANE0, plane); glEnable(GL_CLIP_PLANE0);
                glLoadMatrixf(mir.m);
                M4 pvm = m_mul(P, mir);
                render_fog(0); glEnable(GL_FOG); render_world(&pvm, v3(eye.x, 2 * L - eye.y, eye.z), g_theme.fog1 * 0.7f); draw_batch(&dyn_b); glDisable(GL_FOG);
                glDisable(GL_CLIP_PLANE0);
                post_reflect_store(); reflect = 1;
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                glLoadMatrixf(V.m);
            }
            render_sky(eye); render_fog(under);
            glEnable(GL_FOG);
            Light lights[MAX_LIGHTS]; int nl = opt[O_LIGHT] ? collect_lights(lights, eye) : 0;
            if (shaders) post_world_shader(1, gfx_time, lights, nl);
            render_world(&g_pv, eye, under ? 30.0f : g_theme.fog1 + 4);
            if (shaders) post_world_shader(0, gfx_time, lights, nl);
            draw_batch(&dyn_b);
            post_world_end();
            if (g_water_count) {
                V3 sn = vnorm(v3(g_theme.sun_x, g_theme.sun_y, g_theme.sun_z));
                int sh = shaders && post_water_shader(gfx_time, eye, sn, g_theme.sun[0] > 0 ? 1.0f : 0.0f, g_theme.horizon, reflect);
                render_water(!sh, gfx_time);
                post_world_end();
            }
            glDisable(GL_FOG);
            water_ambient(eye, under, dt);

            vm_b.n = 0; g_vox = 0.022f;
            g_dim = g_theme.sun[0] <= 0 ? 0.95f : (ray_world(eye, vnorm(v3(g_theme.sun_x, g_theme.sun_y, g_theme.sun_z)), 50) >= 49.9f ? 1.12f : 0.78f);
            if (p->flash > 0) g_dim += 0.3f;
            build_viewmodel(&vm_b); g_vox = 0; g_dim = 1;
            glClear(GL_DEPTH_BUFFER_BIT);
            M4 P2 = mat_persp(60.0f * PI / 180.0f, (float)w / h, 0.01f, 10.0f);
            glMatrixMode(GL_PROJECTION); glLoadMatrixf(P2.m);
            glMatrixMode(GL_MODELVIEW);  glLoadMatrixf(IDM.m);
            draw_batch(&vm_b);
            /* эффекты экрана: солнце, смаз, боль */
            V3 sp = vadd(eye, vmul(vnorm(v3(g_theme.sun_x, g_theme.sun_y, g_theme.sun_z)), 200));
            const float *pv = g_pv.m;
            float sx = pv[0]*sp.x + pv[4]*sp.y + pv[8]*sp.z + pv[12], sy = pv[1]*sp.x + pv[5]*sp.y + pv[9]*sp.z + pv[13],
                  sq = pv[3]*sp.x + pv[7]*sp.y + pv[11]*sp.z + pv[15];
            if (sq > 0) {
                fx.sun_u = sx / sq * 0.5f + 0.5f; fx.sun_v = sy / sq * 0.5f + 0.5f;
                fx.sun_vis = clampf(1.5f - 2.0f * fmaxf(fabsf(fx.sun_u - 0.5f), fabsf(fx.sun_v - 0.5f)), 0, 1);
            }
            fx.time = gfx_time; fx.blur_x = cam.blur_x; fx.blur_y = cam.blur_y;
            fx.hurt = p->alive ? dmg_flash : 1.0f;
            fx.low_hp = p->alive ? clampf((35 - p->hp) / 35.0f, 0, 1) : 0.8f;
            fx.flash = p->flash > 0 ? 1.0f : 0.0f;
            fx.wet = under ? 1.0f : 0.0f;
            if (g_theme.sun[0] <= 0 || under) fx.sun_vis = 0;
            post_end(&fx);
            float vs = h / 720.0f, vw = w / vs;
            build_hud(&hud_b, (int)vw, 720);
            if (g_touch && state == 1 && !deploy_on) touch_draw(&hud_b, vw, 0, -1);
            if (deploy_on) {
                int ix, iy, ww, wh; SDL_GetMouseState(&ix, &iy); SDL_GetWindowSize(win, &ww, &wh);
                float mx = ww > 0 ? ix * vw / ww : 0, my = wh > 0 ? iy * 720.0f / wh : 0;
                ui_deploy(&hud_b, vw, mx, my, ui_click); ui_click = 0;
            }
            if ((keys[SDL_SCANCODE_TAB] || (g_touch && t_scores)) && state == 1) build_scores(&hud_b, vw);
            if (state == 2) {
                int ix, iy, ww, wh; SDL_GetMouseState(&ix, &iy); SDL_GetWindowSize(win, &ww, &wh);
                float mx = ww > 0 ? ix * vw / ww : 0, my = wh > 0 ? iy * 720.0f / wh : 0;
                int act = ui_page(&hud_b, vw, mx, my, ui_click, 1); ui_click = 0;
                if (act == A_RESUME) { state = 1; SDL_SetRelativeMouseMode(SDL_TRUE); }
                else if (act == A_SETTINGS) page = PG_SETTINGS;
                else if (act == A_GFX) page = PG_GFX;
                else if (act == A_BACK) page = page == PG_GFX || page == PG_TOUCH ? PG_SETTINGS : PG_PAUSE;
                else if (act == A_TOUCH) page = PG_TOUCH;
                else if (act == A_ADMIN) page = PG_ADMIN;
                else if (act == A_MAIN) { net_stop(); state = 0; page = PG_MAIN; }
                else if (act == A_CHEAT) page = PG_CHEAT;
            }
            if (opt[O_FPS]) {
                if (dt > 0) fps_now = (int)(fps_now * 0.9f + 0.1f / dt);
                char s[24]; snprintf(s, sizeof s, "FPS %d", fps_now); text(&hud_b, 16, 196, 2, s, 0, 1);
            }
            title_t -= dt;
            if (title_t <= 0) {
                title_t = 0.5f; char t[160];
                snprintf(t, sizeof t, "Voxelfield - %s - %s - %s", MODE_NAMES[mode], g_map_names[map_sel], DF[diff].name);
                SDL_SetWindowTitle(win, t);
            }
        }
        M4 O = mat_ortho(w * 720.0f / h, 720);
        glDisable(GL_DEPTH_TEST);
        glMatrixMode(GL_PROJECTION); glLoadMatrixf(O.m);
        glMatrixMode(GL_MODELVIEW);  glLoadMatrixf(IDM.m);
        draw_batch(&hud_b);
        glEnable(GL_DEPTH_TEST);
        SDL_GL_SwapWindow(win);
        if (selftest) {
            static float buf[735 * 2];
            audio_cb(NULL, (Uint8 *)buf, (int)sizeof buf);
            for (int i = 0; i < 735 * 2; i++) { if (buf[i] != buf[i]) nan_cnt++; else if (fabsf(buf[i]) > peak) peak = fabsf(buf[i]); }
        }
        if (selftest && ++frames >= st_frames) {
            int za = 0; for (int i = 4; i < MAXE; i++) if (E[i].active && E[i].alive) za++;
            printf("mode %d map %d diff %d: score %d:%d wave %d zalive %d boxes %d reach %d bot_maxy %.1f high %d kills(player) %d deaths %d audio %.2f nan %d\n",
                   mode, map_sel, diff, score[0], score[1], wave, za, g_box_count, nav_reach_n, bot_maxy, bot_high, E[0].kills, E[0].deaths, peak, nan_cnt);
            printf("  takes %d caps %d points %d winner %d\n", st_takes, st_caps, st_points, winner);
            obj_check();
            running = 0;
        }
    }
    net_stop();
    if (audio_dev) SDL_CloseAudioDevice(audio_dev);
    free(dyn_b.v); free(vm_b.v); free(hud_b.v);
    SDL_GL_DeleteContext(ctx); SDL_DestroyWindow(win); SDL_Quit();
    return 0;
}
