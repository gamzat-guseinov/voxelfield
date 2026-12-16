/* ============ экран высадки: снаряжение и точка появления; подключается из main.c ============ */
#define DPN 128                     /* разрешение карты высадки */
static uint32_t dp_map[DPN * DPN];
static int dp_sel = -1;             /* -1 - авто, 0..31 - точка спауна, 100+k - захваченная точка */
static int dp_first;                /* первое появление в матче */
static int dp_mouse_hold;           /* кнопка "в бой" ещё зажата - не стрелять */

/* вид сверху строится один раз по сетке проходимости: где можно стоять и на какой высоте */
static void dp_build(void) {
    for (int pz = 0; pz < DPN; pz++) for (int px = 0; px < DPN; px++) {
        float x = -g_half_x + (px + 0.5f) * 2 * g_half_x / DPN, z = -g_half_y + (pz + 0.5f) * 2 * g_half_y / DPN;
        int c = cell_c(z) * NAVN + cell_c(x);
        float s = -1000;
        for (int l = 0; l < nsn[c]; l++) if (nreach[c * NL + l]) s = fmaxf(s, nsurf[c][l]);
        float wl = water_level(x, z);
        uint32_t col;
        if (wl > -50 && (s < -999 || wl > s + 0.3f)) col = 0x3E8FC0;
        else if (s < -999) col = 0x3A4048;                               /* стены и здания */
        else {
            float t = floorf(clampf((s - g_base + 2) / 10.0f, 0, 1) * 8 + 0.5f) / 8;     /* чем выше, тем светлее */
            int r = (int)(0x7E + t * (0xF0 - 0x7E)), g = (int)(0x8C + t * (0xEA - 0x8C)), bl = (int)(0x6C + t * (0xD6 - 0x6C));
            col = (uint32_t)(r << 16 | g << 8 | bl);
        }
        dp_map[pz * DPN + px] = col;
    }
}
typedef struct { float x, y, z; int id; char label[4]; } DpMark;
/* где можно появиться: свои зоны спауна и захваченные точки */
static int dp_marks(DpMark *m, int maxn) {
    int n = 0;
    for (int k = 0; k < g_spawn_count && n < maxn - 3; k++) {
        if (g_spawns[k].team != E[0].team) continue;
        int near_ = 0;
        for (int j = 0; j < n; j++) if (hypotf(m[j].x - g_spawns[k].x, m[j].z - g_spawns[k].y) < 14) near_ = 1;
        if (near_) continue;
        m[n].x = g_spawns[k].x; m[n].z = g_spawns[k].y; m[n].y = g_spawns[k].z; m[n].id = k; m[n].label[0] = 0; n++;
    }
    if (mode == MODE_DOM) for (int k = 0; k < 3; k++) if (cps[k].owner == E[0].team) {
        m[n].x = cps[k].p.x; m[n].z = cps[k].p.z; m[n].y = cps[k].p.y; m[n].id = 100 + k;
        m[n].label[0] = (char)('A' + k); m[n].label[1] = 0; n++;
    }
    return n;
}
/* точка, на которую смотрит камера экрана высадки */
static V3 dp_focus(void) {
    DpMark m[40]; int n = dp_marks(m, 40);
    for (int i = 0; i < n; i++) if (m[i].id == dp_sel) return v3(m[i].x, m[i].y, m[i].z);
    if (n) return v3(m[0].x, m[0].y, m[0].z);
    return v3(g_spawn_x, g_spawn_z, g_spawn_y);
}
static void dp_deploy(void) {
    DpMark m[40]; int n = dp_marks(m, 40), at = -1;
    for (int i = 0; i < n; i++) if (m[i].id == dp_sel) at = i;
    if (at < 0) dp_sel = -1;
    respawn(0);
    Ent *e = &E[0];
    if (at >= 0) {
        e->p = v3(m[at].x, m[at].y, m[at].z);
        for (int k = 0; k < 24; k++) {                      /* не вставать в стену и в чужую спину */
            float a = frand() * 2 * PI, r = frange(0.5f, 3.0f), x = m[at].x + cosf(a) * r, z = m[at].z + sinf(a) * r, he;
            if (!walk_sim(m[at].x, m[at].z, m[at].y, x, z, 0.32f, &he)) continue;
            if (collides(x, he + 0.02f, z, STANDH)) continue;
            e->p = v3(x, he + 0.02f, z); break;
        }
    } else if (dp_first) e->p = v3(g_spawn_x, g_spawn_z, g_spawn_y);
    e->yaw = atan2f(-e->p.x, e->p.z);                        /* лицом к центру карты */
    e->lastx = e->p.x; e->lastz = e->p.z; e->prot = 1.5f;
    cam_y = e->p.y + e->h - 0.2f;
    dp_first = 0; dp_mouse_hold = 1; fire_buf = 0; zoom_f = 0; net_on_deploy();
    snd2(S_UI2, 0.8f);
}

static int dp_item(Batch *b, Rc r, const char *label, int sel, float mx, float my, int click) {
    int hov = inrc(r, mx, my);
    ui_btn(b, r, label, 2, hov, sel ? 0x82E0AA : 0xE5E8E8);
    if (hov && click) { snd2(S_UI, 0.8f); return 1; }
    return 0;
}
static void ui_deploy(Batch *b, float w, float mx, float my, int click) {
    static const char *HEAD[4] = {"PRIMARY", "PISTOL", "EXPLOSIVE", "GRENADE"};
    static const char *GINFO[3] = {"BLAST AND SHRAPNEL", "BLOCKS THE VIEW", "BLINDS AND DEAFENS"};
    static const float CX[4] = {20, 276, 20, 276}, CY[4] = {92, 92, 452, 330};
    static const int OPT_[4] = {O_LP, O_LS, O_LX, O_LG};
    q2(b, 0, 0, w, 720, 0x000000, 0.4f);
    panel(b, 10, 12, 522, 696, 0xFAFAFA, 0.9f);
    text(b, 271 - text_w("LOADOUT", 5) / 2, 30, 5, "LOADOUT", 0, 1);
    int hover_w = -1, hover_g = -1;
    for (int c = 0; c < 4; c++) {
        text(b, CX[c] + 4, CY[c], 2.5f, HEAD[c], 0, 1);
        int n = c < 3 ? SL_N[c] : 3;
        for (int i = 0; i < n; i++) {
            Rc r = {CX[c], CY[c] + 24 + i * 34, 246, 32};
            const char *name = c < 3 ? W[SL[c][i]].name : GREN_NAME[i];
            if (inrc(r, mx, my)) { if (c < 3) hover_w = SL[c][i]; else hover_g = i; }
            if (dp_item(b, r, name, opt[OPT_[c]] == i, mx, my, click)) { opt[OPT_[c]] = i; cfg_save(); }
        }
    }
    char t[64];
    if (hover_w >= 0) {
        const Wpn *wp = &W[hover_w];
        snprintf(t, sizeof t, "DAMAGE %d", (int)(wp->dmg * wp->pellets)); text(b, 280, 500, 2, t, 0, 1);
        snprintf(t, sizeof t, "MAGAZINE %d", wp->mag); text(b, 280, 524, 2, t, 0, 1);
        snprintf(t, sizeof t, "RATE %d/MIN", (int)(60 / wp->rate)); text(b, 280, 548, 2, t, 0, 1);
        const char *note = hover_w == WP_NAIL ? "PIERCES THROUGH" : (hover_w == WP_XBOW ? "ACID CLOUD" : (hover_w == WP_SILENT ? "QUIET" : ""));
        text(b, 280, 572, 2, note, 0, 1);
    } else {
        int g = hover_g >= 0 ? hover_g : opt[O_LG];
        text(b, 280, 500, 2, GINFO[g], 0, 1);
    }

    /* карта с точками высадки */
    float S = fminf(540, w - 570); if (S < 320) S = 320;
    float x0 = w - S - 18, y0 = 74;
    panel(b, x0, y0, S, S, 0x3A4048, 1);
    text(b, x0 + S / 2 - text_w("DEPLOY", 5) / 2, 28, 5, "DEPLOY", 0, 1);
    float big = fmaxf(g_half_x, g_half_y), k = S / (2 * big);
    float ox = x0 + (S - 2 * g_half_x * k) / 2, oz = y0 + (S - 2 * g_half_y * k) / 2;
    float cw = 2 * g_half_x * k / DPN, ch = 2 * g_half_y * k / DPN;
    for (int pz = 0; pz < DPN; pz++) {
        int run = 0;
        for (int px = 1; px <= DPN; px++) if (px == DPN || dp_map[pz * DPN + px] != dp_map[pz * DPN + run]) {
            q2(b, ox + run * cw, oz + pz * ch, (px - run) * cw + 0.3f, ch + 0.3f, dp_map[pz * DPN + run], 1);
            run = px;
        }
    }
#define DX(wx) (ox + ((wx) + g_half_x) * k)
#define DZ(wz) (oz + ((wz) + g_half_y) * k)
    if (mode == MODE_CTF) for (int t_ = 0; t_ < 2; t_++) {
        float x = DX(flags[t_].p.x), y = DZ(flags[t_].p.z);
        q2(b, x - 6, y - 6, 12, 12, 0x000000, 1); q2(b, x - 4, y - 4, 8, 8, owner_col(t_), 1);
    }
    if (mode == MODE_DOM) for (int c = 0; c < 3; c++) {
        float x = DX(cps[c].p.x), y = DZ(cps[c].p.z); char s[2] = { (char)('A' + c), 0 };
        q2(b, x - 9, y - 10, 18, 20, owner_col(cps[c].owner), 0.95f); text(b, x - 5, y - 7, 2, s, 0, 1);
    }
    for (int j = 1; j < nent; j++) if (E[j].active && E[j].alive && E[j].team == E[0].team && !E[j].kind) {
        float x = DX(E[j].p.x), y = DZ(E[j].p.z);
        q2(b, x - 2, y - 2, 4, 4, owner_col(E[j].team), 1);
    }
    DpMark m[40]; int n = dp_marks(m, 40), found = dp_sel < 0;
    for (int i = 0; i < n; i++) {
        float x = DX(m[i].x), y = DZ(m[i].z);
        Rc r = {x - 12, y - 12, 24, 24};
        int sel = m[i].id == dp_sel, hov = inrc(r, mx, my);
        if (sel) found = 1;
        q2(b, x - 11, y - 11, 22, 22, 0x000000, 1);
        q2(b, x - 8, y - 8, 16, 16, sel ? 0x2ECC71 : (hov ? 0xF5B041 : 0xFFFFFF), 1);
        if (m[i].label[0]) text(b, x - 5, y - 7, 2, m[i].label, 0, 1);
        if (hov && click) { dp_sel = m[i].id; snd2(S_UI, 0.8f); }
    }
    if (!found) dp_sel = -1;                                  /* точку отбили */
#undef DX
#undef DZ
    Rc ra = {x0, y0 + S + 12, S * 0.42f, 50}, rd = {x0 + S * 0.45f, y0 + S + 12, S * 0.55f, 50};
    if (dp_item(b, ra, "AUTO SPAWN", dp_sel < 0, mx, my, click)) dp_sel = -1;
    int wait = E[0].respawn > 0 ? (int)ceilf(E[0].respawn) : 0;
    if (wait) snprintf(t, sizeof t, "DEPLOY IN %d", wait); else snprintf(t, sizeof t, "DEPLOY");
    int hd = inrc(rd, mx, my);
    ui_btn(b, rd, t, 3, hd && !wait, wait ? 0xAAB0B4 : 0x58D68D);
    if (hd && click && !wait) dp_deploy();
}
