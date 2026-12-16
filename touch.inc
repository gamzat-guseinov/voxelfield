/* ============ сенсорное управление: стик, кнопки, взгляд пальцем и редактор раскладки ============
 * Положение кнопок хранится долями экрана, поэтому раскладка подходит любому разрешению.
 * Редактор (страница PG_TOUCH): перетаскивание кнопок, размер выбранной, прозрачность всех, сброс. */
enum { TB_STICK, TB_FIRE, TB_AIM, TB_JUMP, TB_CROUCH, TB_RELOAD, TB_GREN, TB_RUN, TB_W1, TB_W2, TB_W3, TB_MENU, TB_SCORES, TB_N };
typedef struct { float x, y, size; } TBtn;
static const TBtn TB_DEF[TB_N] = {
    {0.14f, 0.70f, 1.0f}, {0.88f, 0.62f, 1.0f}, {0.78f, 0.80f, 1.0f}, {0.93f, 0.84f, 1.0f}, {0.67f, 0.88f, 1.0f}, {0.66f, 0.66f, 1.0f},
    {0.88f, 0.38f, 1.0f}, {0.30f, 0.86f, 1.0f}, {0.42f, 0.07f, 1.0f}, {0.50f, 0.07f, 1.0f}, {0.58f, 0.07f, 1.0f}, {0.04f, 0.08f, 1.0f}, {0.96f, 0.08f, 1.0f} };
static const float TB_R[TB_N] = {100, 54, 44, 44, 38, 36, 36, 38, 30, 30, 30, 26, 26};
static const char *TB_NAME[TB_N] = {"STICK", "FIRE", "AIM", "JUMP", "CROUCH", "RELOAD", "GREN", "RUN", "1", "2", "3", "MENU", "SCORES"};
static TBtn tb[TB_N];
static float tb_alpha = 0.6f;
static int g_touch;                                   /* 1: управление пальцами (Android или сенсорный экран) */
typedef struct { SDL_FingerID id; int use, kind; } Fing;      /* kind: -1 взгляд, иначе номер кнопки */
static Fing tf[8];
static float t_sx, t_sy, t_dyaw, t_dpitch;
static int t_fire, t_fire_click, t_aim, t_jump, t_run, t_crouch, t_gren_click, t_reload_req, t_slot_req, t_scores, t_menu_req;

static const char *cfg_path(const char *name);
static void touch_defaults(void) { memcpy(tb, TB_DEF, sizeof tb); tb_alpha = 0.6f; }
static void touch_load(void) {
    touch_defaults();
    FILE *f = fopen(cfg_path("touch.cfg"), "r"); if (!f) return;
    float a; if (fscanf(f, "%f", &a) == 1) tb_alpha = clampf(a, 0.2f, 1.0f);
    for (int i = 0; i < TB_N; i++) {
        float x, y, s; if (fscanf(f, "%f %f %f", &x, &y, &s) != 3) break;
        tb[i].x = clampf(x, 0.02f, 0.98f); tb[i].y = clampf(y, 0.03f, 0.97f); tb[i].size = clampf(s, 0.5f, 2.0f);
    }
    fclose(f);
}
static void touch_save(void) {
    FILE *f = fopen(cfg_path("touch.cfg"), "w"); if (!f) return;
    fprintf(f, "%.3f\n", tb_alpha);
    for (int i = 0; i < TB_N; i++) fprintf(f, "%.4f %.4f %.3f\n", tb[i].x, tb[i].y, tb[i].size);
    fclose(f);
}
static void touch_reset(void) {
    memset(tf, 0, sizeof tf);
    t_sx = t_sy = t_dyaw = t_dpitch = 0;
    t_fire = t_fire_click = t_aim = t_jump = t_run = t_gren_click = t_reload_req = t_slot_req = t_scores = t_menu_req = 0;
}
static int tb_hit(int k, float vw, float x, float y) {
    float h = TB_R[k] * tb[k].size;
    return fabsf(x - tb[k].x * vw) <= h && fabsf(y - tb[k].y * 720) <= h;
}
static void stick_set(float vw, float x, float y) {
    float h = TB_R[TB_STICK] * tb[TB_STICK].size, dx = (x - tb[TB_STICK].x * vw) / h, dy = (y - tb[TB_STICK].y * 720) / h, l = sqrtf(dx*dx + dy*dy);
    if (l > 1) { dx /= l; dy /= l; }
    t_sx = dx; t_sy = dy;
}
/* события пальцев; ww, wh - размер окна в пикселях */
static void touch_event(const SDL_Event *ev, int ww, int wh) {
    float vw = wh > 0 ? ww * 720.0f / wh : 1280;
    if (ev->type == SDL_FINGERDOWN) {
        float x = ev->tfinger.x * vw, y = ev->tfinger.y * 720;
        Fing *f = NULL; for (int i = 0; i < 8 && !f; i++) if (!tf[i].use) f = &tf[i];
        if (!f) return;
        int hit = -1; for (int k = TB_N - 1; k >= 0 && hit < 0; k--) if (tb_hit(k, vw, x, y)) hit = k;
        f->use = 1; f->id = ev->tfinger.fingerId; f->kind = hit;
        switch (hit) {
        case TB_STICK: stick_set(vw, x, y); break;
        case TB_FIRE: t_fire = 1; t_fire_click = 1; break;
        case TB_AIM: t_aim = 1; break;
        case TB_JUMP: t_jump = 1; break;
        case TB_RUN: t_run = 1; break;
        case TB_CROUCH: t_crouch = !t_crouch; break;
        case TB_RELOAD: t_reload_req = 1; break;
        case TB_GREN: t_gren_click = 1; break;
        case TB_W1: case TB_W2: case TB_W3: t_slot_req = hit - TB_W1 + 1; break;
        case TB_MENU: t_menu_req = 1; break;
        case TB_SCORES: t_scores = 1; break;
        default: break;
        }
    } else if (ev->type == SDL_FINGERMOTION || ev->type == SDL_FINGERUP) {
        for (int i = 0; i < 8; i++) if (tf[i].use && tf[i].id == ev->tfinger.fingerId) {
            Fing *f = &tf[i];
            if (ev->type == SDL_FINGERMOTION) {
                if (f->kind == TB_STICK) stick_set(vw, ev->tfinger.x * vw, ev->tfinger.y * 720);
                else if (f->kind < 0 || f->kind == TB_FIRE || f->kind == TB_AIM) { t_dyaw += ev->tfinger.dx * ww; t_dpitch += ev->tfinger.dy * wh; }
            } else {
                switch (f->kind) {
                case TB_STICK: t_sx = t_sy = 0; break;
                case TB_FIRE: t_fire = 0; break;
                case TB_AIM: t_aim = 0; break;
                case TB_JUMP: t_jump = 0; break;
                case TB_RUN: t_run = 0; break;
                case TB_SCORES: t_scores = 0; break;
                default: break;
                }
                f->use = 0;
            }
            break;
        }
    }
}
static PlayerCmd touch_cmd(void) {
    PlayerCmd c; memset(&c, 0, sizeof c);
    float sx = fabsf(t_sx) < 0.15f ? 0 : t_sx, sy = fabsf(t_sy) < 0.15f ? 0 : t_sy;
    c.fwd = -sy; c.side = sx; c.jump = t_jump; c.crouch = t_crouch;
    c.sprint = t_run || -sy > 0.92f;
    c.fire = t_fire; c.fire_pressed = t_fire_click; c.aim = t_aim; c.grenade = t_gren_click;
    t_fire_click = 0; t_gren_click = 0;
    return c;
}
/* кнопки поверх игры; edit - в редакторе все видны, sel подсвечена */
static void touch_draw(Batch *b, float vw, int edit, int sel) {
    for (int k = 0; k < TB_N; k++) {
        float h = TB_R[k] * tb[k].size, x = tb[k].x * vw - h, y = tb[k].y * 720 - h;
        int on = (k == TB_FIRE && t_fire) || (k == TB_AIM && t_aim) || (k == TB_JUMP && t_jump) || (k == TB_RUN && t_run) || (k == TB_CROUCH && t_crouch) || (k == TB_SCORES && t_scores);
        uint32_t col = k == sel ? 0x82E0AA : (on ? 0xF5B041 : (k == TB_FIRE ? 0xE6B0AA : 0xE5E8E8));
        q2(b, x - 3, y - 3, 2 * h + 6, 2 * h + 6, 0x000000, tb_alpha * 0.85f);
        q2(b, x, y, 2 * h, 2 * h, col, tb_alpha * (k == TB_STICK ? 0.55f : 0.9f));
        q2(b, x, y, 2 * h, 3, 0xFFFFFF, tb_alpha);
        if (k == TB_STICK) {
            float kx = edit ? 0 : t_sx * h * 0.6f, ky = edit ? 0 : t_sy * h * 0.6f, s = h * 0.4f;
            q2(b, tb[k].x * vw + kx - s - 3, tb[k].y * 720 + ky - s - 3, 2 * s + 6, 2 * s + 6, 0x000000, tb_alpha);
            q2(b, tb[k].x * vw + kx - s, tb[k].y * 720 + ky - s, 2 * s, 2 * s, 0xFAFAFA, tb_alpha);
            if (edit) text(b, tb[k].x * vw - text_w("STICK", 2) / 2, y + 6, 2, "STICK", 0, 1);
        } else {
            const char *t = TB_NAME[k]; float sc = clampf(h / 20.0f, 1.5f, 3.5f);
            while (sc > 1.5f && text_w(t, sc) > 2 * h - 4) sc -= 0.5f;
            text(b, tb[k].x * vw - text_w(t, sc) / 2, tb[k].y * 720 - 3.5f * cell_of(sc), sc, t, 0, 1);
        }
    }
}
/* редактор раскладки; down - палец на экране сейчас */
static int tb_sel = -1, tb_drag = -1, tb_prev;
static float tb_ox, tb_oy;
static int ui_touch_edit(Batch *b, float vw, float mx, float my, int down) {
    int act = A_NONE, press = down && !tb_prev;
    Rc pan = {vw / 2 - 340, 470, 680, 230};
    q2(b, 0, 0, vw, 720, 0xFFFFFF, 0.55f);
    touch_draw(b, vw, 1, tb_sel);
    if (press && !inrc(pan, mx, my)) {
        tb_sel = -1; tb_drag = -1;
        for (int k = TB_N - 1; k >= 0; k--) if (tb_hit(k, vw, mx, my)) { tb_sel = tb_drag = k; tb_ox = mx - tb[k].x * vw; tb_oy = my - tb[k].y * 720; break; }
    }
    if (down && tb_drag >= 0) { tb[tb_drag].x = clampf((mx - tb_ox) / vw, 0.03f, 0.97f); tb[tb_drag].y = clampf((my - tb_oy) / 720, 0.04f, 0.96f); }
    if (!down && tb_drag >= 0) { tb_drag = -1; touch_save(); }
    panel(b, pan.x, pan.y, pan.w, pan.h, 0xFAFAFA, 0.92f);
    const char *hint = tb_sel < 0 ? "TAP A BUTTON TO SELECT IT" : "DRAG A BUTTON TO MOVE IT";
    text(b, vw / 2 - text_w(hint, 2.5f) / 2, pan.y + 14, 2.5f, hint, 0, 1);
    char t[48];
    snprintf(t, sizeof t, "%s  %s %d%%", tb_sel < 0 ? "NO BUTTON" : TB_NAME[tb_sel], "SIZE", tb_sel < 0 ? 0 : (int)(tb[tb_sel].size * 100));
    text(b, pan.x + 24, pan.y + 62, 2.5f, t, 0, 1);
    Rc m1 = {pan.x + 440, pan.y + 52, 90, 44}, p1 = {pan.x + 546, pan.y + 52, 90, 44};
    snprintf(t, sizeof t, "OPACITY %d%%", (int)(tb_alpha * 100));
    text(b, pan.x + 24, pan.y + 122, 2.5f, t, 0, 1);
    Rc m2 = {pan.x + 440, pan.y + 112, 90, 44}, p2 = {pan.x + 546, pan.y + 112, 90, 44};
    Rc rs = {pan.x + 24, pan.y + 172, 300, 46}, dn = {pan.x + 356, pan.y + 172, 300, 46};
    Rc *bt[6] = {&m1, &p1, &m2, &p2, &rs, &dn}; const char *lb[6] = {"-", "+", "-", "+", "RESET", "DONE"};
    for (int i = 0; i < 6; i++) ui_btn(b, *bt[i], lb[i], i < 4 ? 3 : 3, inrc(*bt[i], mx, my), i == 5 ? 0x82E0AA : 0xE5E8E8);
    if (press) {
        if (tb_sel >= 0 && inrc(m1, mx, my)) tb[tb_sel].size = clampf(tb[tb_sel].size - 0.1f, 0.5f, 2.0f);
        else if (tb_sel >= 0 && inrc(p1, mx, my)) tb[tb_sel].size = clampf(tb[tb_sel].size + 0.1f, 0.5f, 2.0f);
        else if (inrc(m2, mx, my)) tb_alpha = clampf(tb_alpha - 0.1f, 0.2f, 1.0f);
        else if (inrc(p2, mx, my)) tb_alpha = clampf(tb_alpha + 0.1f, 0.2f, 1.0f);
        else if (inrc(rs, mx, my)) touch_defaults();
        else if (inrc(dn, mx, my)) { act = A_BACK; tb_sel = -1; }
        if (inrc(pan, mx, my)) touch_save();
    }
    tb_prev = down;
    return act;
}
