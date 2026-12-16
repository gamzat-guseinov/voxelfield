/* ============ ИИ ============
 * Подключается из main.c. У каждого бота есть "мозг": что видит, что слышал,
 * откуда по нему стреляли, где последний раз был враг, где укрытие.
 * Боты не знают того, чего не видели и не слышали. */

typedef struct {
    int cand; float spot;               /* кого замечает и сколько уже смотрит */
    int kid; V3 kpos, kvel; float kage; /* последнее известное положение врага */
    V3 snd; float snd_t;                /* услышанный звук: где и сколько ещё помним */
    V3 hit; float hit_t; int hit_by;    /* откуда прилетело */
    float yv, pv;                       /* скорость поворота прицела */
    float ex, ey, tex, tey, err_t, flinch;   /* ошибка прицеливания */
    V3 cover; int has_cover, cover_low; float cover_t, hide_t;
    V3 wander; int has_wander; float wander_t, hold_t, scan_yaw, scan_t;
    float aggr, crouch_t, jump_cd, nade_t, vis_h, goal_y;
    int lane, scan_walk;
} Brain;
static Brain B[MAXE];
static Diff bdf;                 /* сложность с учётом чит-настройки "ум ботов" */
static float iq_q = 1.0f;

static void bot_iq_update(void) {
    float q = opt[O_CHEATS] ? (opt[O_BOTIQ] + 1) * 0.05f : 1.0f;
    iq_q = q; bdf = DF[diff];
    if (q != 1.0f) {
        bdf.react /= q; bdf.spread /= q; bdf.turn *= clampf(sqrtf(q), 0.25f, 1.5f);
        bdf.lead = fminf(1.0f, bdf.lead * q); bdf.gren *= q; bdf.hs = fminf(0.95f, bdf.hs * q);
        bdf.vision *= clampf(q, 0.35f, 1.6f); if (q < 0.5f) bdf.dodge = 0;
    }
    for (int i = 1; i < nent; i++) if (E[i].active && !E[i].kind) E[i].skill = clampf(E[i].skill0 * q, 0.02f, 1.0f);
}

static void ai_reset(int i) {
    Brain *b = &B[i]; memset(b, 0, sizeof *b);
    b->cand = b->kid = b->hit_by = -1; b->kage = 99; b->vis_h = 0.65f;
    b->aggr = frand(); b->lane = rand() % 3 - 1; b->nade_t = frange(2, 6);
    E[i].plen = E[i].pidx = 0; E[i].repath_t = 0; E[i].goal_t = 0; E[i].target = -1; E[i].tvis = 0;
}

static int is_bot(int i) { return (i > 0 || bot_drives()) && E[i].active && E[i].alive && !E[i].kind; }

/* выстрелы и бег слышно: боты другой команды запоминают примерное место */
static void ai_noise(const Ent *src, float loud) {
    if (src->kind) return;
    float hear = diff < 2 ? 0.6f : 1.0f;
    for (int i = 1; i < nent; i++) {
        if (!is_bot(i) || E[i].team == src->team) continue;
        float d = hypotf(E[i].p.x - src->p.x, E[i].p.z - src->p.z);
        if (d > loud * hear) continue;
        Brain *b = &B[i];
        if (b->snd_t > 3.0f && d > hypotf(E[i].p.x - b->snd.x, E[i].p.z - b->snd.z)) continue;   /* свежий и близкий звук важнее */
        float err = d * 0.12f * (1.2f - E[i].skill);
        b->snd = v3(src->p.x + frange(-err, err), src->p.y, src->p.z + frange(-err, err)); b->snd_t = 4.5f;
    }
}

static void ai_hurt(int vi, int ai) {
    if (ai == vi || E[ai].team == E[vi].team) return;
    const Ent *a = &E[ai];
    if (is_bot(vi)) {
        Brain *b = &B[vi];
        float err = 2.5f * (1.1f - E[vi].skill);
        b->hit = v3(a->p.x + frange(-err, err), a->p.y, a->p.z + frange(-err, err)); b->hit_t = 3.0f; b->hit_by = ai;
        b->flinch = fminf(0.09f, b->flinch + 0.035f * (1.1f - E[vi].skill));
        if (!E[vi].tvis) { b->kid = ai; b->kpos = b->hit; b->kvel = v3(0,0,0); b->kage = 0.5f; }
    }
    /* крик о помощи: соседи по команде тоже разворачиваются */
    for (int i = 1; i < nent; i++) if (i != vi && is_bot(i) && E[i].team == E[vi].team && !E[i].tvis && !a->kind) {
        if (hypotf(E[i].p.x - E[vi].p.x, E[i].p.z - E[vi].p.z) > 18) continue;
        B[i].snd = a->p; B[i].snd_t = 3.0f;
    }
}

/* ---------- выбор оружия ---------- */
static float wscore(int w, float d) {
    switch (w) {
        case 0: return d < 20 ? 3.0f : 1.5f;
        case 1: return d < 15 ? 7.0f : (d < 30 ? 5.0f : 2.0f);
        case 2: return d < 12 ? 6.0f : (d < 45 ? 8.0f : 6.0f);
        case 3: return d < 8 ? 9.0f : (d < 14 ? 5.0f : 0.5f);
        case 4: return d < 7 ? 10.0f : (d < 12 ? 4.0f : 0.2f);
        case 5: return d > 35 ? 9.5f : (d > 20 ? 5.0f : 0.8f);
        case 6: return d < 25 ? 8.0f : 4.0f;
        case 7: return d > 11 ? (d < 50 ? 8.0f : 4.0f) : 0.0f;
        case 8: return d > 10 ? (d < 30 ? 6.5f : 1.5f) : 0.0f;
        case WP_DUAL:   return d < 18 ? 4.0f : 1.5f;
        case WP_SILENT: return d < 25 ? 3.2f : 2.0f;
        case WP_DEAGLE: return d < 25 ? 4.5f : 2.5f;
        case WP_PDW:    return d < 18 ? 7.5f : (d < 30 ? 4.5f : 2.0f);
        case WP_MG:     return d < 10 ? 5.0f : (d < 50 ? 8.5f : 6.0f);
        case WP_NAIL:   return d < 18 ? 8.5f : (d < 35 ? 5.0f : 1.5f);
        case WP_RPG:    return d > 13 ? (d < 50 ? 7.5f : 4.0f) : 0.0f;
        case WP_XBOW:   return d > 6 && d < 35 ? 6.0f : 1.0f;
        default: return d > 10 ? 6.5f : 4.5f;
    }
}
static const float IDEAL[NW] = {14, 12, 24, 6, 4, 45, 18, 22, 18, 20,  12, 16, 18, 10, 26, 10, 24, 16};

static int best_weapon(const Ent *e, float d) {
    int bw = e->weapon; float bs = -1;
    for (int w = 0; w < NW; w++) if (e->loadout & (1 << w)) {
        float s = wscore(w, d) + frand() * 0.5f;
        if (e->ammo[w] <= 0) s *= 0.25f;
        else if (e->ammo[w] * 4 < W[w].mag) s *= 0.7f;
        if (w == e->weapon) s += 1.2f;          /* не дёргаем оружие из-за мелочей */
        if (s > bs) { bs = s; bw = w; }
    }
    return bw;
}
static void bot_switch(Ent *e, int w) {
    if (w == e->weapon) return;
    e->weapon = w; e->reloading = 0; e->fire_cd = 0.45f; e->spin = 0;
}

/* ---------- ходьба ---------- */
static void path_set(Ent *e, float gx, float gz, float gy) {
    e->plen = path_find(e->p.x, e->p.z, e->p.y, gx, gz, gy, e->path, 256); e->pidx = 0; e->repath_t = frange(1.5f, 3.0f) + e->plen * 0.015f;
}
static int follow_path(Ent *e, float *dx, float *dz) {
    while (e->pidx + 1 < e->plen) {
        const Cell *c = &e->path[e->pidx + 1];
        float tx = cell_w(c->x), tz = cell_w(c->z), th = nsurf[c->z * NAVN + c->x][c->l], he;
        if (hypotf(tx - e->p.x, tz - e->p.z) < 6 && walk_sim(e->p.x, e->p.z, e->p.y, tx, tz, 0.33f, &he) && fabsf(he - th) < 0.4f) e->pidx++; else break;
    }
    while (e->pidx < e->plen) {
        const Cell *c = &e->path[e->pidx];
        float tx = cell_w(c->x) - e->p.x, tz = cell_w(c->z) - e->p.z;
        float d = sqrtf(tx*tx + tz*tz);
        if (d < 0.45f) { e->pidx++; continue; }
        *dx = tx / d; *dz = tz / d; return 1;
    }
    return 0;
}
static void ent_move(Ent *e, float mvx, float mvz, float spd, float dt) {
    float l = sqrtf(mvx*mvx + mvz*mvz); if (l > 1) { mvx /= l; mvz /= l; }
    float ox = e->p.x, oz = e->p.z;
    if (e->unst_t > 0) { e->unst_t -= dt; mvx = e->unst_x; mvz = e->unst_z; }
    apply_pads(e);
    water_state(e, dt);
    if (e->swim) spd = fminf(spd, 3.6f);
    steer_vel(e, mvx * spd, mvz * spd, e->swim ? 14.0f : (e->on_ground ? 45.0f : 8.0f), dt);
    move_ent(e, (e->vx + e->kvx) * dt, (e->vz + e->kvz) * dt, 0);
    float kd = expf(-(e->on_ground ? 4.0f : 0.8f) * dt); e->kvx *= kd; e->kvz *= kd;
    if (e->swim) {
        float d = sqrtf(mvx*mvx + mvz*mvz);
        int blocked = d > 0.1f && collides(e->p.x + mvx / d * 0.5f, e->p.y, e->p.z + mvz / d * 0.5f, e->h);
        water_phys(e, blocked, d > 0.1f ? mvx / d : 0, d > 0.1f ? mvz / d : 0, dt);
    } else phys_y(e, dt);
    e->pvx = (e->p.x - ox) / dt; e->pvz = (e->p.z - oz) / dt;
    float mv = sqrtf(e->pvx*e->pvx + e->pvz*e->pvz);
    e->speed_now += (mv - e->speed_now) * fminf(1, 10*dt);
    if (e->on_ground) { e->walk += mv * dt * 2.2f; step_sound(e, e->kind ? 0.9f : 0.7f); }
}
static void stuck_check(Ent *e, float dt, int moving, int repath) {
    e->stuck_t += dt;
    if (e->stuck_t > 0.6f) {
        float d = hypotf(e->p.x - e->lastx, e->p.z - e->lastz);
        if (d < 0.8f && moving) {
            if (e->on_ground) e->vy = 8.5f;
            e->strafe_dir = -e->strafe_dir;
            float a = frand() * 2 * PI; e->unst_t = 0.45f; e->unst_x = cosf(a); e->unst_z = sinf(a);   /* отходим от угла */
            if (repath) e->goal_t = 0;
            e->repath_t = 0;
        }
        e->lastx = e->p.x; e->lastz = e->p.z; e->stuck_t = 0;
    }
}
/* путь, а на последних метрах - прямо к цели (иначе бот не дойдёт до флага между узлами) */
static int steer_to(Ent *e, V3 g, float *dx, float *dz) {
    if (follow_path(e, dx, dz)) return 1;
    float x = g.x - e->p.x, z = g.z - e->p.z, d = sqrtf(x*x + z*z), he;
    if (d > 0.6f && d < 5 && walk_sim(e->p.x, e->p.z, e->p.y, g.x, g.z, 0.3f, &he)) { *dx = x / d; *dz = z / d; return 1; }
    return 0;
}
/* идти к точке: путь пересчитывается, только если цель заметно сместилась или устарел */
static int go_to(int i, V3 g, float *dx, float *dz) {
    Ent *e = &E[i]; Brain *b = &B[i];
    int moved = hypotf(g.x - e->goalx, g.z - e->goalz) > 3.0f || fabsf(g.y - b->goal_y) > 1.5f;
    if (e->repath_t <= 0 || (moved && (e->repath_t < 1.2f || (e->plen > 0 && e->pidx >= e->plen)))) {
        path_set(e, g.x, g.z, g.y); e->goalx = g.x; e->goalz = g.z; b->goal_y = g.y;
    }
    return steer_to(e, g, dx, dz);
}
/* можно ли шагнуть в эту сторону: не в стену, не с обрыва и не в глубокую воду */
static int safe_step(const Ent *e, float dx, float dz) {
    float l = sqrtf(dx*dx + dz*dz); if (l < 0.05f || !e->on_ground || e->swim) return 1;
    float x = e->p.x + dx / l * 0.8f, z = e->p.z + dz / l * 0.8f;
    if (collides(x, e->p.y + STEPUP, z, e->h)) return 0;
    float s = world_surface(x, z, e->p.y + STEPUP), wl = water_level(x, z);
    if (e->p.y - s > 1.3f) return 0;
    if (wl - s > 1.1f && e->p.y > wl - 0.3f) return 0;
    return 1;
}

/* ---------- зрение, укрытия, предметы ---------- */
static int sight(V3 a, V3 p) {
    V3 d = vsub(p, a); float l = vlen(d);
    return l < 0.1f || ray_world(a, vmul(d, 1.0f / l), l) >= l - 0.05f;
}
/* видна ли хоть часть тела: грудь, голова, ноги */
static int can_see(V3 eo, const Ent *t, float *part) {
    static const float H[3] = {0.65f, 0.9f, 0.25f};
    for (int k = 0; k < 3; k++) {
        V3 p = v3(t->p.x, t->p.y + t->h * H[k], t->p.z);
        if (sight(eo, p) && !smoke_blocks(eo, p)) { *part = H[k]; return 1; }
    }
    return 0;
}
static void perceive(int i, float tick) {
    Ent *e = &E[i]; Brain *b = &B[i]; const Diff *df = &bdf;
    V3 eo = eye_pos(e), fdir = aim_dir(e->yaw, 0);
    int best = -1; float bs = 1e9f, bd = 0, bdot = 1, bpart = 0.65f, curpart = 0.65f; int curvis = 0;
    for (int j = 0; j < nent; j++) {
        Ent *t = &E[j];
        if (!t->active || !t->alive || t->team == e->team) continue;
        float dx = t->p.x - eo.x, dz = t->p.z - eo.z, d = sqrtf(dx*dx + dz*dz);
        if (d > df->vision) continue;
        float dot = d > 0.1f ? (dx * fdir.x + dz * fdir.z) / d : 1;
        int cur = e->target == j && e->tvis;
        if (d > 5 && dot < 0.3f && !cur) continue;          /* за спиной не видно */
        float part;
        if (!can_see(eo, t, &part)) continue;
        if (cur) { curvis = 1; curpart = part; }
        float s = d;
        if (cur) s *= 0.7f;
        if (j == b->hit_by && b->hit_t > 0) s *= 0.55f;     /* сначала тот, кто стреляет по мне */
        if (mode == MODE_CTF && carries_flag(j)) s *= 0.45f;
        if (t->hp < 40 && !t->kind && e->skill > 0.5f) s *= 0.8f;
        if (s < bs) { bs = s; best = j; bd = d; bdot = dot; bpart = part; }
    }
    if (best < 0) { b->cand = -1; b->spot = 0; e->tvis = 0; return; }
    if (!(best == e->target && e->tvis)) {
        /* заметить нужно время: дальше и сбоку - дольше */
        if (b->cand != best) { b->cand = best; b->spot = 0; }
        b->spot += tick;
        float need = (0.10f + bd / 400.0f + (1 - bdot) * 0.18f) * df->react * (1.35f - e->skill);
        if ((best == b->kid && b->kage < 2.5f) || (best == b->hit_by && b->hit_t > 0)) need *= 0.35f;
        if (E[best].h < 1.5f) need *= 1.5f;
        if (b->spot < need) {
            if (curvis) { b->vis_h = curpart; return; }
            e->tvis = 0; return;
        }
        e->target = best; e->react = 0; e->aimoff = frand() < df->hs ? 0.9f : 0.62f;
        float m = (1.15f - e->skill) * 0.16f * fminf(2.0f, df->spread);
        b->ex = frange(-m, m); b->ey = frange(-m, m) * 0.6f;       /* первый рывок прицела - мимо */
        e->wsel_t = fminf(e->wsel_t, 0.15f);
    }
    e->tvis = 1; b->vis_h = bpart; b->cand = best; b->spot = 0;
    Ent *t = &E[best];
    b->kid = best; b->kpos = t->p; b->kvel = v3(t->pvx, 0, t->pvz); b->kage = 0;
    e->memx = t->p.x; e->memy = t->p.y; e->memz = t->p.z; e->memt = 0;
    team_seen_x[e->team] = t->p.x; team_seen_z[e->team] = t->p.z; team_seen_y[e->team] = t->p.y; team_seen_t[e->team] = 0;
}
/* место поблизости, куда враг не достанет: стоя или хотя бы сидя */
static int find_cover(int i, V3 threat) {
    Ent *e = &E[i]; Brain *b = &B[i];
    V3 te = v3(threat.x, threat.y + 1.6f, threat.z);
    float away = atan2f(e->p.z - threat.z, e->p.x - threat.x), best = 1e9f;
    int found = 0;
    for (int k = 0; k < 28; k++) {
        float r = 1.5f + (k % 4) * 2.0f, a = away + frange(-2.0f, 2.0f);
        float x = e->p.x + cosf(a) * r, z = e->p.z + sinf(a) * r, he;
        if (fabsf(x) > g_half_x || fabsf(z) > g_half_y) continue;
        if (!walk_sim(e->p.x, e->p.z, e->p.y, x, z, 0.32f, &he)) continue;
        if (fabsf(he - e->p.y) > 2.0f || water_level(x, z) - he > 1.1f) continue;
        if (sight(te, v3(x, he + 0.95f, z))) continue;                 /* видно даже сидящего */
        int low = sight(te, v3(x, he + 1.55f, z));
        float cost = r + (low ? 1.5f : 0.0f) + (hypotf(x - threat.x, z - threat.z) < 8 ? 6.0f : 0.0f);
        if (cost < best) { best = cost; b->cover = v3(x, he, z); b->cover_low = low; found = 1; }
    }
    b->has_cover = found;
    return found;
}
static int find_item(const Ent *e, int type, float maxd, V3 *out) {
    float best = maxd; int found = 0;
    for (int k = 0; k < g_item_count; k++) {
        if (g_items[k].type != type || item_cd[k] > 0) continue;
        float d = hypotf(g_items[k].x - e->p.x, g_items[k].y - e->p.z) + fabsf(g_items[k].z - e->p.y) * 4;
        if (d < best) { best = d; *out = v3(g_items[k].x, g_items[k].z, g_items[k].y); found = 1; }
    }
    return found;
}

/* ---------- прицел и гранаты ---------- */
/* поворот как у руки с мышью: разгон, торможение, лёгкий перелёт */
static void aim_to(int i, float ty, float tp, float dt) {
    Ent *e = &E[i]; Brain *b = &B[i]; const Diff *df = &bdf;
    float k = (40.0f + 170.0f * e->skill) * df->turn, c = 1.65f * sqrtf(k), mv = (4.0f + 9.0f * e->skill) * df->turn;
    b->yv = clampf(b->yv + (wrapang(ty - e->yaw) * k - b->yv * c) * dt, -mv, mv);
    b->pv = clampf(b->pv + ((tp - e->pitch) * k - b->pv * c) * dt, -mv, mv);
    e->yaw = wrapang(e->yaw + b->yv * dt);
    e->pitch = clampf(e->pitch + b->pv * dt, -1.45f, 1.45f);
}
static void look_at(int i, V3 p, float dt) {
    Ent *e = &E[i];
    V3 dv = vsub(p, eye_pos(e)); float l = vlen(dv); if (l < 0.5f) return;
    aim_to(i, atan2f(dv.x, -dv.z), asinf(clampf(dv.y / l, -1, 1)) * 0.8f, dt);
}
/* где окажется ручная граната, брошенная под этим углом (та же физика, что у настоящей) */
static V3 nade_land(const Ent *e, float yaw, float pitch) {
    V3 d = aim_dir(yaw, pitch + 0.15f), p = vadd(eye_pos(e), vmul(d, 0.6f)), v = vadd(vmul(d, 17.0f), v3(0, 4, 0));
    const float h = 1.0f / 40.0f;
    for (int k = 0; k < 80; k++) {
        v.y -= 20.0f * h;
        V3 n = p; n.x += v.x * h; if (pcol(n)) v.x *= -0.5f; else p.x = n.x;
        n = p; n.z += v.z * h; if (pcol(n)) v.z *= -0.5f; else p.z = n.z;
        n = p; n.y += v.y * h;
        if (pcol(n)) { v.y *= -0.45f; v.x *= 0.85f; v.z *= 0.85f; if (fabsf(v.y) < 1.0f) v.y = 0; } else p.y = n.y;
    }
    return p;
}
static int try_grenade(int i, V3 target) {
    Ent *e = &E[i];
    if (e->gren <= 0 || e->gren_cd > 0) return 0;
    float dx = target.x - e->p.x, dz = target.z - e->p.z, d = sqrtf(dx*dx + dz*dz);
    if (d < 9 || d > 32) return 0;
    float yaw = atan2f(dx, -dz), bp = 0, bm = 3.5f;
    for (float p = -0.15f; p <= 0.95f; p += 0.11f) {
        V3 l = nade_land(e, yaw, p);
        float m = vlen(vsub(l, target));
        if (m < bm && hypotf(l.x - e->p.x, l.z - e->p.z) > 7) { bm = m; bp = p; }
    }
    if (bm >= 3.5f) return 0;
    for (int j = 0; j < nent; j++) if (j != i && E[j].active && E[j].alive && E[j].team == e->team && vlen(vsub(E[j].p, target)) < 4) return 0;
    float keep = e->yaw; e->yaw = yaw; throw_grenade(i, bp); e->yaw = keep;
    return 1;
}

/* ---------- бой ---------- */
static void bot_fight(int i, int t_i, float dt, float *mx, float *mz, float *spd, V3 og, float orad, int objm, int carrier) {
    Ent *e = &E[i], *t = &E[t_i]; Brain *b = &B[i]; const Diff *df = &bdf;
    V3 eo = eye_pos(e);
    float frac = b->vis_h > 0.8f ? 0.9f : (b->vis_h < 0.4f ? 0.25f : e->aimoff);
    V3 tc = v3(t->p.x, t->p.y + t->h * frac, t->p.z);
    float bd = vlen(vsub(tc, eo));

    if (e->wsel_t <= 0) { e->wsel_t = frange(1.0f, 1.8f); bot_switch(e, best_weapon(e, bd)); }
    if (e->ammo[e->weapon] <= 0 && !e->reloading) {          /* пусто в упор - другое оружие быстрее перезарядки */
        int bw = best_weapon(e, bd);
        if (bd < 16 && bw != e->weapon && e->ammo[bw] > 0) bot_switch(e, bw); else start_reload(e);
    }
    const Wpn *w = &W[e->weapon];

    /* упреждение и куда целить */
    float tt = (w->kind != K_HIT) ? bd / w->pspeed : bd / 600.0f;
    float lead = w->kind != K_HIT ? e->skill * df->lead : 0.25f * df->lead;
    V3 ap = tc; ap.x += t->pvx * tt * lead; ap.z += t->pvz * tt * lead;
    if (w->kind == K_ROCKET && e->skill > 0.6f && t->on_ground && e->p.y >= t->p.y - 0.5f) {   /* ракетой под ноги */
        V3 feet = v3(ap.x, t->p.y + 0.15f, ap.z);
        if (sight(eo, feet)) ap = feet;
    }
    if (w->kind == K_GREN) ap.y += 6.0f * tt * tt;
    if (w->kind == K_ARROW) ap.y += 3.5f * tt * tt;
    V3 dv = vsub(ap, eo); float dl = vlen(dv); if (dl < 0.01f) dl = 0.01f;

    /* рука дрожит и не сразу доводит */
    b->err_t -= dt;
    if (b->err_t <= 0) {
        b->err_t = frange(0.2f, 0.55f);
        float m = (0.008f + (1 - e->skill) * 0.045f) * fminf(1.8f, df->spread);
        if (iq_q < 1) m *= 1 + (1 - iq_q) * 3;
        m += fminf(0.05f, hypotf(t->pvx, t->pvz) / fmaxf(4.0f, bd) * (1.05f - e->skill) * 0.06f);
        b->tex = frange(-m, m); b->tey = frange(-m, m) * 0.6f;
    }
    float follow = fminf(1, (1.6f + 4.5f * e->skill) * dt);
    b->ex += (b->tex - b->ex) * follow; b->ey += (b->tey - b->ey) * follow;
    float ty = atan2f(dv.x, -dv.z) + b->ex + frange(-1, 1) * b->flinch;
    float tp = asinf(clampf(dv.y / dl, -1, 1)) + b->ey;
    aim_to(i, ty, tp, dt);
    e->react += dt;

    float tol = atanf(0.45f / fmaxf(1.0f, bd)) + 0.012f + (w->pellets > 1 ? 0.05f : 0.0f);
    int aimed = e->react > (0.22f - 0.14f * e->skill) * df->react && fabsf(wrapang(ty - e->yaw)) < tol && fabsf(tp - e->pitch) < tol * 1.6f;
    if (e->weapon == 6 && !e->reloading && e->react > 0.1f) e->trig = 1;

    int okdist = 1;
    if (e->weapon == 3 || e->weapon == 4) okdist = bd < 30;
    if (w->kind != K_HIT) {                                  /* не стрелять взрывчаткой себе под нос */
        float clear = ray_world(eo, aim_dir(e->yaw, e->pitch), w->radius);
        okdist = bd > w->radius * 0.85f && clear > fminf(w->radius * 0.75f, bd - 1.0f);
        if (!okdist && bd <= w->radius * 0.85f) e->wsel_t = fminf(e->wsel_t, 0.1f);
    }
    if (aimed && okdist && !e->reloading && e->burst_pause <= 0 && e->fire_cd <= 0 && e->ammo[e->weapon] > 0 && !(e->weapon == 6 && e->spin < 0.75f)) {
        float sm = (1.1f + (1 - e->skill) * 1.6f + fminf(1.0f, e->speed_now / 6.0f) * 0.8f + (e->on_ground ? 0.0f : 1.2f)
                    - (e->h < 1.5f ? 0.35f : 0.0f)) * df->spread;
        fire_weapon(e, i, eo, e->yaw, e->pitch, fmaxf(0.3f, sm), df->dmg);
        e->ammo[e->weapon]--; e->fire_cd = w->rate * frange(1.0f, 1.35f); e->flash = 0.05f;
        if (--e->burst <= 0) {
            float pause = bd > 30 ? frange(0.25f, 0.6f) : frange(0.08f, 0.3f);
            e->burst_pause = w->autofire ? pause / fmaxf(0.4f, e->skill) : pause * 0.4f;
            e->burst = bd < 12 ? 8 + rand() % 8 : 2 + rand() % 4;
        }
    }

    /* граната по тому, кто сидит за укрытием или стоит кучей */
    if (df->gren > 0 && b->nade_t <= 0 && e->react > 0.5f) {
        b->nade_t = frange(1.5f, 3.0f);
        if (frand() < 0.25f * df->gren && (b->vis_h > 0.8f || hypotf(t->pvx, t->pvz) < 1.5f) && try_grenade(i, t->p)) b->nade_t = frange(6, 12);
    }

    /* ---- движение ---- */
    float tx = t->p.x - e->p.x, tz = t->p.z - e->p.z, hl = sqrtf(tx*tx + tz*tz) + 1e-4f; tx /= hl; tz /= hl;
    float sx = -tz, sz = tx;
    if (e->strafe_t <= 0) {
        e->strafe_t = frange(0.25f, 1.1f);
        e->strafe_dir = frand() < 0.12f + 0.2f * (1 - e->skill) ? 0 : (frand() < 0.5f ? -1 : 1);
    }
    if (e->strafe_dir && !safe_step(e, sx * e->strafe_dir, sz * e->strafe_dir)) e->strafe_dir = safe_step(e, -sx * e->strafe_dir, -sz * e->strafe_dir) ? -e->strafe_dir : 0;

    int melee = t->kind != 0;                                /* от зомби пятимся, за стеной не прячемся */
    float ideal = melee ? 11.0f : IDEAL[e->weapon];
    float fm = hl > ideal + 5 ? 1.0f : (hl < ideal - 4 ? -0.8f : 0.0f);
    if (e->reloading || e->hp < 35) fm = -0.8f;
    *spd = e->weapon == 6 ? 3.8f : (e->weapon == WP_MG ? 4.6f : 5.6f);

    /* укрытие: ранен, перезаряжается или медленное оружие остывает */
    int want_cover = !melee && !carrier && e->skill > 0.35f
        && (e->hp < 45 || (e->reloading && hl > 5) || (b->hit_t > 2.3f && e->hp < 75 && hl > 14) || (w->rate > 0.8f && e->fire_cd > 0.4f && hl > 12));
    if (want_cover && b->cover_t <= 0) { b->cover_t = frange(0.8f, 1.4f); find_cover(i, t->p); }
    V3 it;
    if (e->hp < 45 && !carrier && find_item(e, ITEM_HEALTH, 18, &it) && hypotf(it.x - t->p.x, it.z - t->p.z) > 6) {
        float dx, dz;
        if (go_to(i, it, &dx, &dz)) { *mx = dx; *mz = dz; *spd = 6.2f; return; }
    }
    if (want_cover && b->has_cover) {
        float cx = b->cover.x - e->p.x, cz = b->cover.z - e->p.z, cd = sqrtf(cx*cx + cz*cz);
        if (cd > 0.4f) { *mx = cx / cd; *mz = cz / cd; *spd = 6.2f; }
        else { b->crouch_t = 0.25f; b->hide_t = 0.6f; }
        return;
    }

    if (carrier || (objm && bd > 6 && !near_pt(e, og, orad))) {   /* несём флаг или идём к цели, стреляя на ходу */
        float dx, dz;
        if (go_to(i, og, &dx, &dz)) {
            *mx = dx + sx * e->strafe_dir * 0.3f; *mz = dz + sz * e->strafe_dir * 0.3f;
            *spd = e->weapon == 6 ? 4.2f : 6.0f;
            if (!safe_step(e, *mx, *mz)) { *mx = dx; *mz = dz; }
            return;
        }
    }

    if (fm > 0 && !sight(v3(e->p.x, e->p.y + 0.7f, e->p.z), v3(t->p.x, t->p.y + 0.7f, t->p.z))) {
        float dx, dz;                                        /* напрямик не подойти - по пути */
        if (go_to(i, t->p, &dx, &dz)) { *mx = dx; *mz = dz; return; }
    }
    *mx = tx * fm + sx * e->strafe_dir; *mz = tz * fm + sz * e->strafe_dir;
    if (!safe_step(e, *mx, *mz)) { *mx = sx * e->strafe_dir; *mz = sz * e->strafe_dir; }

    /* присесть для точности издалека; подпрыгнуть в ближнем бою */
    int still = e->weapon == 5 || e->weapon == 2 || e->weapon == 9 || e->weapon == 0 || e->weapon == WP_SILENT || e->weapon == WP_DEAGLE || e->weapon == WP_MG;
    if (!melee && still && hl > 16 && b->crouch_t <= -1.2f && frand() < dt * 1.6f * e->skill) b->crouch_t = frange(0.5f, 1.4f);
    if (e->weapon == 5 && hl > 18 && aimed) { *mx *= 0.15f; *mz *= 0.15f; }
    else if (b->crouch_t > 0) { *mx *= 0.35f; *mz *= 0.35f; }
    if (!melee && hl < 10 && e->skill > 0.6f && b->jump_cd <= 0 && e->on_ground && frand() < dt * 0.6f && safe_step(e, *mx, *mz)) {
        e->vy = 7.5f; e->on_ground = 0; b->jump_cd = frange(2, 4);
    }
}

/* ---------- когда врага не видно ---------- */
static void pick_wander(int i) {
    Ent *e = &E[i]; Brain *b = &B[i];
    float gx = 0, gz = 0, gy = 0; int ok = 0;
    float r = frand();
    if (team_seen_t[e->team] > 14 && r < 0.6f) {             /* давно тихо: "по радио" - примерный район врага */
        int j = rand() % nent;
        for (int k = 0; k < nent && !ok; k++, j = (j + 1) % nent)
            if (E[j].active && E[j].alive && E[j].team != e->team) { gx = clampf(E[j].p.x + frange(-14, 14), -g_half_x, g_half_x); gz = clampf(E[j].p.z + frange(-14, 14), -g_half_y, g_half_y); gy = E[j].p.y; ok = 1; }
    }
    if (ok) { }
    else if (team_seen_t[e->team] < 10 && r < 0.65f) {            /* туда, где свои видели врага, но с разных сторон */
        gx = clampf(team_seen_x[e->team] + b->lane * 10.0f, -g_half_x, g_half_x); gz = team_seen_z[e->team]; gy = team_seen_y[e->team]; ok = 1;
    } else if ((e->weapon == 5 || r < 0.18f) && rand_high(&gx, &gz, &gy)) ok = 1;
    else if (r > 0.8f) {                                     /* прикрыть товарища */
        int j = 1 + rand() % (nent > 1 ? nent - 1 : 1);
        if (j != i && is_bot(j) && E[j].team == e->team) { gx = E[j].p.x + frange(-3, 3); gz = E[j].p.z + frange(-3, 3); gy = E[j].p.y; ok = 1; }
    }
    if (!ok) {
        for (int k = 0; k < 6; k++) {                        /* своя полоса на чужой половине */
            if (!rand_free(&gx, &gz, &gy, frand() < 0.25f ? 0 : (e->team ? 1 : -1))) break;
            ok = 1;
            if (b->lane == 0 ? fabsf(gx) < 18 : gx * b->lane > 6) break;
        }
        if (!ok) ok = rand_free(&gx, &gz, &gy, 0);
    }
    if (ok) { b->wander = v3(gx, gy, gz); b->has_wander = 1; b->wander_t = frange(25, 45); }
}
static void bot_roam(int i, float dt, float *mx, float *mz, float *spd, V3 og, float orad, int objm, int carrier) {
    Ent *e = &E[i]; Brain *b = &B[i]; const Diff *df = &bdf;
    float dx = 0, dz = 0; int walking = 0, looked = 0;
    *spd = 6.2f;

    if (e->ammo[e->weapon] < W[e->weapon].mag * 0.6f) start_reload(e);
    else if (e->wsel_t <= 0 && !e->reloading) { e->wsel_t = frange(3, 5); bot_switch(e, best_weapon(e, 24)); }

    V3 it; int item = 0;
    if (!carrier) {
        if (e->hp < 70) item = find_item(e, ITEM_HEALTH, e->hp < 45 ? 45 : 22, &it);
        if (!item && (e->gren == 0 || e->ammo[e->weapon] < W[e->weapon].mag * 0.4f)) item = find_item(e, ITEM_AMMO, 16, &it);
    }

    int fresh = b->kage < 7 && b->kid >= 0 && E[b->kid].alive;
    int chase = fresh && !carrier && e->hp > 30 && (!objm || hypotf(b->kpos.x - e->p.x, b->kpos.z - e->p.z) < 22 || mode == MODE_ZOMBIE);
    V3 kp = v3(b->kpos.x + b->kvel.x * fminf(1.2f, b->kage), b->kpos.y, b->kpos.z + b->kvel.z * fminf(1.2f, b->kage));

    if (b->hide_t > 0 && !carrier) {                         /* отсиживаемся за укрытием */
        b->crouch_t = 0.25f;
        look_at(i, v3(b->kpos.x, b->kpos.y + 1.3f, b->kpos.z), dt); looked = 1;
    } else if (item) {
        walking = go_to(i, it, &dx, &dz);
    } else if (chase) {
        /* враг только что скрылся: осторожный держит угол, смелый заходит; иногда - граната */
        look_at(i, v3(b->kpos.x, b->kpos.y + 1.3f, b->kpos.z), dt); looked = 1;
        if (df->gren > 0 && b->nade_t <= 0 && b->kage > 0.4f && b->kage < 3.0f) {
            b->nade_t = frange(2, 4);
            if (frand() < 0.4f * df->gren && try_grenade(i, b->kpos)) b->nade_t = frange(7, 14);
        }
        int hold = b->aggr < 0.35f ? b->kage < 4.0f : b->kage < 0.6f * (1 - b->aggr);
        if (hold) { if (b->aggr < 0.2f) b->crouch_t = 0.25f; }
        else {
            walking = go_to(i, kp, &dx, &dz);
            if (!walking || hypotf(kp.x - e->p.x, kp.z - e->p.z) < 1.8f) {   /* пусто: осмотреться и забыть */
                b->kage = 99; b->hold_t = frange(0.8f, 1.8f); walking = 0;
                b->wander = v3(kp.x + frange(-7, 7), kp.y, kp.z + frange(-7, 7)); b->has_wander = 1; b->wander_t = 6;
            }
        }
    } else if (b->snd_t > 0 && !carrier && !objm) {
        walking = go_to(i, b->snd, &dx, &dz);
        if (hypotf(b->snd.x - e->p.x, b->snd.z - e->p.z) < 3) b->snd_t = 0;
    } else if (objm) {
        if (near_pt(e, og, orad) && !carrier) {              /* на точке или на посту: ходим и смотрим по сторонам */
            if (b->wander_t <= 0) {
                b->wander_t = frange(2.0f, 4.5f);
                float r = fmaxf(0.6f, orad * 0.8f);
                b->wander = v3(og.x + frange(-r, r), og.y, og.z + frange(-r, r)); b->has_wander = 1;
                if (e->skill > 0.4f && frand() < 0.3f) b->crouch_t = frange(1.0f, 2.5f);
            }
            if (b->crouch_t <= 0 && b->has_wander && hypotf(b->wander.x - e->p.x, b->wander.z - e->p.z) > 1.0f) {
                walking = go_to(i, b->wander, &dx, &dz); *spd = 4.0f;
            }
        } else walking = go_to(i, og, &dx, &dz);
    } else {
        if (b->hold_t <= 0) {
            float d = b->has_wander ? hypotf(b->wander.x - e->p.x, b->wander.z - e->p.z) : 0;
            if (!b->has_wander || b->wander_t <= 0) pick_wander(i);
            else if (d < 1.5f) { b->has_wander = 0; b->hold_t = e->weapon == 5 ? frange(4, 8) : frange(0.3f, 1.4f); }
            if (b->has_wander) { walking = go_to(i, b->wander, &dx, &dz); if (!walking && e->pidx >= e->plen) b->has_wander = 0; }
        }
        if (e->weapon == 5 && b->hold_t > 0) b->crouch_t = 0.25f;
    }

    /* куда смотреть: на выстрелы в спину, на звук, иначе вперёд с оглядкой */
    if (!looked) {
        if (b->hit_t > 0) look_at(i, v3(b->hit.x, b->hit.y + 1.3f, b->hit.z), dt);
        else if (b->snd_t > 1.0f) look_at(i, v3(b->snd.x, b->snd.y + 1.3f, b->snd.z), dt);
        else {
            if (b->scan_t <= 0 || b->scan_walk != walking) {
                b->scan_walk = walking; b->scan_t = frange(0.5f, 1.6f);
                if (walking) b->scan_yaw = frand() < 0.6f ? 0 : frange(-0.8f, 0.8f);
                else b->scan_yaw = atan2f(-e->p.x, e->p.z) + frange(-2.2f, 2.2f);      /* стоя - в сторону центра карты */
            }
            float base = walking ? atan2f(dx, -dz) + b->scan_yaw : b->scan_yaw;
            aim_to(i, base, 0, dt);
        }
    }
    if (walking) { *mx = dx; *mz = dz; }
}

static void bot_think(int i, float dt) {
    Ent *e = &E[i]; Brain *b = &B[i];
    const Diff *df = &bdf;
    weapon_tick(e, dt);
    if (!e->alive) { e->dead_t += dt; e->respawn -= dt; if (e->respawn <= 0) respawn(i); return; }
    if (e->stun > 0) {                                        /* ослеплён: пятится вслепую и ничего не видит */
        e->stun -= dt; e->tvis = 0; e->trig = 0; b->cand = -1; b->spot = 0;
        e->yaw = wrapang(e->yaw + sinf(e->stun * 5 + i) * 2.2f * dt);
        e->pitch += (-0.35f - e->pitch) * fminf(1, 4 * dt);
        float mx = -sinf(e->yaw), mz = cosf(e->yaw);
        if (!safe_step(e, mx, mz)) mx = mz = 0;
        ent_move(e, mx, mz, 1.6f, dt);
        return;
    }
    e->strafe_t -= dt; e->burst_pause -= dt; e->goal_t -= dt; e->repath_t -= dt; e->wsel_t -= dt; e->memt += dt; e->see_t -= dt;
    b->kage += dt; b->snd_t -= dt; b->hit_t -= dt; b->cover_t -= dt; b->hide_t -= dt; b->wander_t -= dt; b->hold_t -= dt;
    b->scan_t -= dt; b->crouch_t -= dt; b->jump_cd -= dt; b->nade_t -= dt; b->flinch *= expf(-5.0f * dt);

    if (e->see_t <= 0) {
        float tick = frange(0.07f, 0.11f);
        e->see_t = tick;
        perceive(i, tick);
    }
    if (e->tvis && (e->target < 0 || !E[e->target].active || !E[e->target].alive)) e->tvis = 0;
    if (b->kid >= 0 && !E[b->kid].alive) { b->kid = -1; b->kage = 99; b->has_cover = 0; }

    int objm = mode >= MODE_CTF, carrier = objm && carries_flag(i);
    float orad = 0; V3 og = objm ? obj_goal(i, &orad) : e->p;

    float mx = 0, mz = 0, spd = 6.0f;
    e->trig = 0;
    if (e->tvis) { b->hide_t = fminf(b->hide_t, 0.6f); bot_fight(i, e->target, dt, &mx, &mz, &spd, og, orad, objm, carrier); }
    else bot_roam(i, dt, &mx, &mz, &spd, og, orad, objm, carrier);

    /* отскочить от гранат (и своих тоже) и летящих ракет */
    if (df->dodge) {
        float gx = 0, gz = 0;
        for (int k = 0; k < 64; k++) if (pr[k].active) {
            if (pr[k].team != e->team && pr[k].type == 0) {
                float dx = e->p.x - pr[k].p.x, dz = e->p.z - pr[k].p.z, d = sqrtf(dx*dx + dz*dz) + 0.1f;
                float sp = hypotf(pr[k].v.x, pr[k].v.z) + 0.1f, vx = pr[k].v.x / sp, vz = pr[k].v.z / sp;
                if (d < 20 && (dx * vx + dz * vz) / d > 0.85f) {          /* летит в меня - шаг вбок */
                    float side = dx * -vz + dz * vx >= 0 ? 1.0f : -1.0f;
                    gx += -vz * side; gz += vx * side;
                }
            } else if (pr[k].type != 0 && (pr[k].team != e->team || pr[k].owner == i)) {
                float dx = e->p.x - pr[k].p.x, dz = e->p.z - pr[k].p.z, d = sqrtf(dx*dx + dz*dz) + 0.1f;
                if (d < 6.5f && fabsf(pr[k].p.y - e->p.y) < 4) { gx += dx / d; gz += dz / d; }
            }
        }
        if (gx != 0 || gz != 0) {
            if (!safe_step(e, gx, gz)) { gx = -gx; gz = -gz; }
            mx = gx; mz = gz; spd = 7.0f; b->crouch_t = 0;
        }
    }

    /* выйти из кислоты */
    for (int k = 0; k < NCLOUD; k++) {
        const Cloud *c = &clouds[k];
        if (c->life <= 0 || c->kind != CL_ACID || (c->team == e->team && c->owner != i)) continue;
        float dx = e->p.x - c->p.x, dz = e->p.z - c->p.z, d = sqrtf(dx*dx + dz*dz) + 0.1f;
        if (d < c->r + 0.6f && fabsf(c->p.y - e->p.y) < 2.5f) { mx = dx / d; mz = dz / d; spd = 7.0f; b->crouch_t = 0; }
    }

    /* присед плавный; встать можно, только если есть место */
    float nh = b->crouch_t > 0 && !e->swim && e->on_ground ? CROUCHH : STANDH;
    if (nh < e->h) e->h = fmaxf(nh, e->h - 6 * dt);
    else if (nh > e->h) { float h = fminf(nh, e->h + 6 * dt); if (!collides(e->p.x, e->p.y, e->p.z, h)) e->h = h; }
    if (e->h < 1.5f) spd = fminf(spd, 3.0f);

    ent_move(e, mx, mz, spd, dt);
    stuck_check(e, dt, mx*mx + mz*mz > 0.25f, 1);
    if (e->p.y > bot_maxy) bot_maxy = e->p.y;
    if (e->p.y > 1.5f) bot_high++;
}

/* ---------- зомби: окружают, прыгают на уступы, бегуны делают бросок ---------- */
static void zombie_think(int i, float dt) {
    Ent *e = &E[i];
    if (!e->alive) { e->dead_t += dt; if (e->dead_t > 3) e->active = 0; return; }
    if (e->stun > 0) { e->stun -= dt; ent_move(e, 0, 0, 0, dt); return; }
    if (e->atk_cd > 0) e->atk_cd -= dt;
    e->repath_t -= dt;
    e->react -= dt;
    B[i].jump_cd -= dt;
    if (e->react <= 0) { snd3(S_GROAN, e->p, 0.7f); e->react = frange(3, 8); }
    int best = -1; float bd = 1e9f, bs = 1e9f;
    for (int j = 0; j < 4 && j < nent; j++) if (E[j].active && E[j].alive) {
        float dx = E[j].p.x - e->p.x, dz = E[j].p.z - e->p.z, d = sqrtf(dx*dx + dz*dz);
        float s = d + fabsf(E[j].p.y - e->p.y) * 3 - (j == e->target ? 4 : 0);
        if (s < bs) { bs = s; bd = d; best = j; }
    }
    e->target = best;
    float mvx = 0, mvz = 0;
    float spd = (e->ztype == 1 ? 6.0f : (e->ztype == 2 ? 2.4f : 3.4f)) * DF[diff].zsp;
    if (best >= 0) {
        Ent *t = &E[best];
        V3 eo = eye_pos(e), tc = v3(t->p.x, t->p.y + t->h * 0.6f, t->p.z);
        V3 dv = vsub(tc, eo); float dl = vlen(dv);
        int los = dl > 0.1f && ray_world(eo, vmul(dv, 1.0f / dl), dl) >= dl - 0.1f;
        float dx = 0, dz = 0;
        if (los && bd < 40 && fabsf(t->p.y - e->p.y) < 1.2f) {
            float a = i * 2.4f, r = fminf(3.0f, fmaxf(0, bd - 2.5f) * 0.4f);   /* каждый заходит со своей стороны */
            dx = t->p.x + cosf(a) * r - e->p.x; dz = t->p.z + sinf(a) * r - e->p.z;
            float l = sqrtf(dx*dx + dz*dz) + 1e-4f; dx /= l; dz /= l; e->plen = 0;
            if (e->ztype == 1 && bd > 2.5f && bd < 6 && e->on_ground && B[i].jump_cd <= 0 && safe_step(e, dx, dz)) {
                e->vy = 7.0f; e->on_ground = 0; e->kvx += dx * 6; e->kvz += dz * 6; B[i].jump_cd = frange(2.5f, 4.5f);
                snd3(S_GROAN, e->p, 1.0f);
            }
        } else {
            if (e->repath_t <= 0 || e->plen == 0) path_set(e, t->p.x, t->p.z, t->p.y);
            if (!follow_path(e, &dx, &dz)) { dx = t->p.x - e->p.x; dz = t->p.z - e->p.z; float l = sqrtf(dx*dx + dz*dz) + 1e-4f; dx /= l; dz /= l; }
            if (bd < 3 && t->p.y - e->p.y > 0.8f && e->on_ground && B[i].jump_cd <= 0) { e->vy = 8.5f; e->on_ground = 0; B[i].jump_cd = 1.5f; }
        }
        if (bd > 1.2f) { mvx = dx; mvz = dz; }
        float ty = atan2f(dx, -dz); e->yaw += clampf(wrapang(ty - e->yaw), -6 * dt, 6 * dt);
        if (bd < 1.6f && fabsf(t->p.y - e->p.y) < 2) {
            if (e->atk_cd <= 0) {
                snd3(S_BITE, e->p, 0.9f);
                damage(best, i, e->ztype == 2 ? 28 : (e->ztype == 1 ? 8 : 12), 0); e->atk_cd = 0.9f;
            }
        }
    }
    ent_move(e, mvx, mvz, spd, dt);
    stuck_check(e, dt, mvx != 0 || mvz != 0, 0);
}
