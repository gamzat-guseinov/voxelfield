/* ============ игра по локальной сети (UDP) ============
 * Хозяин считает всё: ботов, пули, взрывы, урон. Клиент сам двигает своего бойца (на локальной сети
 * этому можно верить) и шлёт хозяину свои координаты и выстрелы, а получает от него: состояние всех бойцов,
 * снаряды, счёт, цели режима и события (взрывы, трассеры, звуки, стёкла, надписи) - события доставляются
 * надёжно через номера и подтверждения. Боец клиента - это один из ботов хозяина.
 * Поиск игр: хозяин раз в секунду рассылает "маяк" широковещательным пакетом. */
#undef snd3

typedef struct { uint8_t d[1400]; int n, r; } Pk;
static void w8(Pk *p, int v) { if (p->n < 1400) p->d[p->n++] = (uint8_t)v; }
static void w16(Pk *p, int v) { w8(p, v & 255); w8(p, (v >> 8) & 255); }
static void w32(Pk *p, uint32_t v) { w16(p, (int)(v & 0xFFFF)); w16(p, (int)(v >> 16)); }
static void wf(Pk *p, float f) { uint32_t u; memcpy(&u, &f, 4); w32(p, u); }
static int r8(Pk *p) { return p->r < p->n ? p->d[p->r++] : 0; }
static int r16(Pk *p) { int a = r8(p); int b = r8(p); return a | (b << 8); }
static int rs16(Pk *p) { return (int16_t)r16(p); }
static uint32_t r32(Pk *p) { uint32_t a = (uint32_t)r16(p); uint32_t b = (uint32_t)r16(p); return a | (b << 16); }
static float rf(Pk *p) { uint32_t u = r32(p); float f; memcpy(&f, &u, 4); return f; }

#define NET_PORT 27015
#define NET_BEACON 27016
#define NET_VER 4
typedef struct { struct sockaddr_in a; double seen; uint32_t ack; int shots, throws, resp, used, have, cheat; uint16_t seq; } Peer;
static Peer peer[MAXE];
static int sock_g = -1, sock_f = -1, net_peers_n, net_my_id, net_joining, net_actor = -1, net_want_host, net_tr_seen;
static struct sockaddr_in net_host_addr;
static double net_t_snap, net_t_beacon, net_t_c, net_t_rx, net_t_join, net_grace;
static int net_tries;
static char net_msg[48];
static int net_shots, net_throws, net_resp, net_saved[2];
static float net_shot_yaw, net_shot_pitch;
static uint32_t net_ack;
static uint16_t net_seq;
static float net_tp[MAXE][3];
static int acc_nent, acc_team, acc_limit;
static double now_s(void) { return SDL_GetTicks() / 1000.0; }

static void sock_close(int *s) {
    if (*s < 0) return;
#ifdef _WIN32
    closesocket((SOCKET)*s);
#else
    close(*s);
#endif
    *s = -1;
}
static int sock_open(int port, int bcast) {
#ifdef _WIN32
    static int wsa; if (!wsa) { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); wsa = 1; }
#endif
    int s = (int)socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return -1;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
#if defined(SO_REUSEPORT) && !defined(_WIN32)
    setsockopt(s, SOL_SOCKET, SO_REUSEPORT, (const char *)&one, sizeof one);
#endif
    if (bcast) setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof one);
#ifdef _WIN32
    u_long nb = 1; ioctlsocket((SOCKET)s, FIONBIO, &nb);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons((uint16_t)port);
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) { sock_close(&s); return -1; }
    return s;
}
static void pk_start(Pk *p, int type) { p->n = p->r = 0; w8(p, 'F'); w8(p, 'P'); w8(p, type); }
static void pk_send(const struct sockaddr_in *a, const Pk *p) { if (sock_g >= 0) sendto(sock_g, (const char *)p->d, (int)p->n, 0, (const struct sockaddr *)a, sizeof *a); }
static int pk_recv(int s, Pk *p, struct sockaddr_in *from) {
    if (s < 0) return 0;
    socklen_t fl = sizeof *from;
    int n = (int)recvfrom(s, (char *)p->d, sizeof p->d, 0, (struct sockaddr *)from, &fl);
    if (n < 3 || p->d[0] != 'F' || p->d[1] != 'P') return 0;
    p->n = n; p->r = 2; return r8(p);
}
static int same_addr(const struct sockaddr_in *a, const struct sockaddr_in *b) { return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port; }

/* ---------- события хозяина ---------- */
typedef struct { uint32_t id; uint8_t type; int8_t skip; union { struct { int16_t i0, i1; float f[6]; }; char txt[28]; }; } Ev;
enum { EV_EXPLODE = 1, EV_STUN, EV_CLOUD, EV_GLASS, EV_SOUND, EV_TRACE, EV_KILL, EV_HURT, EV_TEXT, EV_REFILL };
#define NEV 1024
static Ev evq[NEV]; static uint32_t ev_n;
static Ev *ev_new(int type, int skip) {
    if (net_role != 1 || !net_peers_n) return NULL;
    Ev *e = &evq[(ev_n + 1) % NEV]; memset(e, 0, sizeof *e);
    ev_n++; e->id = ev_n; e->type = (uint8_t)type; e->skip = (int8_t)skip; return e;
}
static void net_ev_explode(V3 p, float rad, int owner) {
    Ev *e = ev_new(EV_EXPLODE, -1); if (!e) return;
    e->i0 = (int16_t)owner; e->f[0] = p.x; e->f[1] = p.y; e->f[2] = p.z; e->f[3] = rad;
}
static void net_ev_stun(V3 p, int owner) {
    Ev *e = ev_new(EV_STUN, -1); if (!e) return;
    e->i0 = (int16_t)owner; e->f[0] = p.x; e->f[1] = p.y; e->f[2] = p.z;
}
static void net_ev_cloud(int kind, V3 p, float r, float life, int owner) {
    Ev *e = ev_new(EV_CLOUD, -1); if (!e) return;
    e->i0 = (int16_t)kind; e->i1 = (int16_t)owner; e->f[0] = p.x; e->f[1] = p.y; e->f[2] = p.z; e->f[3] = r; e->f[4] = life;
}
static void net_ev_glass(int i) { Ev *e = ev_new(EV_GLASS, -1); if (e) e->i0 = (int16_t)i; }
static void net_ev_sound(int id, V3 p, float vol, int skip) {
    Ev *e = ev_new(EV_SOUND, skip); if (!e) return;
    e->i0 = (int16_t)id; e->f[0] = p.x; e->f[1] = p.y; e->f[2] = p.z; e->f[3] = vol;
}
static void net_ev_text(const char *s) { Ev *e = ev_new(EV_TEXT, -1); if (e) snprintf(e->txt, sizeof e->txt, "%s", s); }
static void net_ev_kill(int ai, int vi, int head) { Ev *e = ev_new(EV_KILL, -1); if (e) { e->i0 = (int16_t)ai; e->i1 = (int16_t)vi; e->f[0] = (float)head; } }
static void net_ev_hurt(int vi, int ai) { Ev *e = ev_new(EV_HURT, -1); if (e) { e->i0 = (int16_t)vi; e->i1 = (int16_t)ai; } }
static void net_ev_refill(int i) { Ev *e = ev_new(EV_REFILL, -1); if (e) e->i0 = (int16_t)i; }
static void net_ev_trace(V3 a, V3 b, int from, float life) {
    Ev *e = ev_new(EV_TRACE, -1); if (!e) return;
    e->i0 = (int16_t)from; e->i1 = (int16_t)(life * 1000); e->f[0] = a.x; e->f[1] = a.y; e->f[2] = a.z; e->f[3] = b.x; e->f[4] = b.y; e->f[5] = b.z;
}
/* звуки в мире: хозяин пересылает их клиентам, кроме тех, что клиент воспроизводит сам по событию */
static void net_snd3(int id, V3 p, float vol) {
    snd3(id, p, vol);
    if (net_role == 1 && id != S_EXPLODE && id != S_BANG && id != S_HISS && id != S_ACID && id != S_GLASS) net_ev_sound(id, p, vol, net_actor);
}
#define snd3(id, p, v) net_snd3((id), (p), (v))
static void net_note_shot(float yaw, float pitch) { if (net_role == 2) { net_shots++; net_shot_yaw = yaw; net_shot_pitch = pitch; } }
static void net_note_throw(void) { if (net_role == 2) net_throws++; }
static int nmap(int h) { return net_role != 2 ? h : (h == 0 ? net_my_id : (h == net_my_id ? 0 : h)); }

/* ---------- состояние бойца ---------- */
static void ent_pack(Pk *p, const Ent *e) {
    int fl = (e->alive != 0) | ((e->active != 0) << 1) | ((e->on_ground != 0) << 2) | ((e->swim != 0) << 3) | ((e->wet != 0) << 4) | ((e->reloading != 0) << 5) | ((e->fly != 0) << 6);
    w8(p, fl); w8(p, e->team); w8(p, e->kind); w8(p, e->ztype); w8(p, e->weapon); w8(p, e->gtype);
    w8(p, e->kills > 255 ? 255 : e->kills); w8(p, e->deaths > 255 ? 255 : e->deaths); w16(p, e->hp);
    wf(p, e->p.x); wf(p, e->p.y); wf(p, e->p.z); wf(p, e->yaw); wf(p, e->pitch); wf(p, e->h); wf(p, e->scale); wf(p, e->walk);
    wf(p, e->speed_now); wf(p, e->vy); wf(p, e->flash); wf(p, e->prot); wf(p, e->reload_t); wf(p, e->reload_total); wf(p, e->atk_cd);
}
static void ent_unpack(Pk *p, Ent *e) {
    int fl = r8(p);
    e->alive = fl & 1; e->active = fl >> 1 & 1; e->on_ground = fl >> 2 & 1; e->swim = fl >> 3 & 1; e->wet = fl >> 4 & 1; e->reloading = fl >> 5 & 1; e->fly = fl >> 6 & 1;
    e->team = r8(p); e->kind = r8(p); e->ztype = r8(p); e->weapon = r8(p); e->gtype = r8(p); e->kills = r8(p); e->deaths = r8(p); e->hp = rs16(p);
    if (e->weapon >= NW) e->weapon = 0;
    if (e->gtype > 2) e->gtype = 0;
    e->p.x = rf(p); e->p.y = rf(p); e->p.z = rf(p); e->yaw = rf(p); e->pitch = rf(p); e->h = rf(p); e->scale = rf(p); e->walk = rf(p);
    e->speed_now = rf(p); e->vy = rf(p); e->flash = rf(p); e->prot = rf(p); e->reload_t = rf(p); e->reload_total = rf(p); e->atk_cd = rf(p);
}

/* ---------- хозяин ---------- */
static int peer_find(const struct sockaddr_in *a) { for (int i = 1; i < MAXE; i++) if (peer[i].used && same_addr(&peer[i].a, a)) return i; return -1; }
static void peer_drop(int i) {
    if (!peer[i].used) return;
    peer[i].used = 0; E[i].remote = 0; net_peers_n--;
    char t[32]; snprintf(t, sizeof t, "PLAYER %d LEFT", i); feed_add(t);
    respawn(i);
}
static int host_add_peer(const struct sockaddr_in *a) {
    int f = peer_find(a); if (f >= 0) return f;
    if (state != 1 && state != 2) return -1;
    int hum[2] = {0, 0};
    hum[E[0].team & 1]++;
    for (int i = 1; i < nent; i++) if (E[i].remote) hum[E[i].team & 1]++;
    int pick = -1;
    for (int pass = 0; pass < 2 && pick < 0; pass++) {
        int t = (hum[0] <= hum[1]) ^ pass ? 0 : 1;
        if (mode == MODE_ZOMBIE) t = 0;
        for (int i = 1; i < nent && pick < 0; i++) if (E[i].active && !E[i].kind && !E[i].remote && E[i].team == t) pick = i;
        if (mode == MODE_ZOMBIE) break;
    }
    if (pick < 0) return -1;
    Peer *p = &peer[pick]; memset(p, 0, sizeof *p);
    p->a = *a; p->used = 1; p->seen = now_s(); p->ack = ev_n; p->have = 0; p->cheat = net_cheats_allowed;
    E[pick].remote = 1; E[pick].alive = 0; E[pick].hp = 0; E[pick].dead_t = 2; E[pick].respawn = 0;
    net_peers_n++;
    char t[32]; snprintf(t, sizeof t, "PLAYER %d JOINED", pick); feed_add(t);
    return pick;
}
/* админ хоста: выдать или забрать читы (игрок об этом ничего не узнаёт), выгнать игрока */
static void host_toggle_cheat(int i) {
    if (i == 0) { net_cheat_perm = !net_cheat_perm; if (!net_cheat_perm) E[0].fly = 0; }
    else if (i > 0 && i < MAXE && peer[i].used) peer[i].cheat = !peer[i].cheat;
}
static int host_cheat_of(int i) { return i == 0 ? net_cheat_perm : (peer[i].used ? peer[i].cheat : 0); }
static void host_kick(int i) {
    if (i <= 0 || i >= MAXE || !peer[i].used) return;
    Pk p; pk_start(&p, 'K');
    for (int k = 0; k < 3; k++) pk_send(&peer[i].a, &p);
    peer_drop(i);
}
static void host_send_accept(int i) {
    Pk p; pk_start(&p, 'A');
    w8(&p, i); w8(&p, nent); w8(&p, map_sel); w8(&p, mode); w8(&p, diff); w8(&p, E[i].team);
    w8(&p, opt[O_GRAV]); w8(&p, opt[O_SELF]); w16(&p, score_limit); w32(&p, ev_n);
    pk_send(&peer[i].a, &p);
}
static void net_host_open(void) {
    sock_close(&sock_g);
    sock_g = sock_open(NET_PORT, 1);
    memset(peer, 0, sizeof peer); net_peers_n = 0; ev_n = 0; net_tr_seen = tr_i;
    net_role = sock_g >= 0 ? 1 : 0; net_cheat_perm = net_cheats_allowed;
    snprintf(net_msg, sizeof net_msg, "%s", sock_g >= 0 ? "" : "CANNOT OPEN THE NETWORK PORT");
}
static void net_stop(void) {
    if (net_role == 1) {
        Pk p; pk_start(&p, 'L');
        for (int i = 1; i < MAXE; i++) if (peer[i].used) { pk_send(&peer[i].a, &p); pk_send(&peer[i].a, &p); E[i].remote = 0; peer[i].used = 0; }
    } else if (net_role == 2) {
        Pk p; pk_start(&p, 'L'); pk_send(&net_host_addr, &p); pk_send(&net_host_addr, &p);
        opt[O_GRAV] = net_saved[0]; opt[O_SELF] = net_saved[1];
    }
    sock_close(&sock_g); net_role = 0; net_peers_n = 0; net_joining = 0; net_want_host = 0; net_cheat_perm = 1;
    for (int i = 0; i < MAXE; i++) E[i].remote = 0;
}
static void host_snapshot(void) {
    for (int pi = 1; pi < MAXE; pi++) {
        if (!peer[pi].used) continue;
        const struct sockaddr_in *to = &peer[pi].a; Pk p;
        for (int base = 0; base < nent; base += 14) {          /* бойцы */
            pk_start(&p, 'S'); int cnt = 0, at = p.n; w8(&p, 0);
            for (int i = base; i < nent && i < base + 14; i++) if (E[i].active) { w8(&p, i); ent_pack(&p, &E[i]); cnt++; }
            p.d[at] = (uint8_t)cnt; pk_send(to, &p);
        }
        pk_start(&p, 'G');                                      /* счёт и цели режима */
        w16(&p, score[0]); w16(&p, score[1]); w8(&p, winner + 1); wf(&p, end_t); w8(&p, wave); w16(&p, zleft); w8(&p, zbreak); wf(&p, zbreak_t);
        for (int t = 0; t < 2; t++) { w8(&p, flags[t].state); w8(&p, flags[t].carrier + 1); wf(&p, flags[t].p.x); wf(&p, flags[t].p.y); wf(&p, flags[t].p.z); wf(&p, flags[t].drop_t); }
        for (int k = 0; k < 3; k++) { w8(&p, cps[k].owner + 1); wf(&p, cps[k].c); }
        w8(&p, g_item_count);
        for (int k = 0; k < g_item_count; k++) w8(&p, item_cd[k] <= 0 ? 0 : (int)clampf(item_cd[k] * 16, 1, 255));
        w8(&p, peer[pi].cheat);                                 /* личное разрешение на читы, другим не видно */
        pk_send(to, &p);
        pk_start(&p, 'P'); int cnt = 0, at = p.n; w8(&p, 0);     /* снаряды */
        for (int k = 0; k < 64 && cnt < 40; k++) if (pr[k].active) {
            const Proj *q = &pr[k];
            w8(&p, q->type); w8(&p, q->owner); w8(&p, q->team); w8(&p, q->wp); wf(&p, q->p.x); wf(&p, q->p.y); wf(&p, q->p.z);
            wf(&p, q->v.x); wf(&p, q->v.y); wf(&p, q->v.z); wf(&p, q->life); wf(&p, q->radius); cnt++;
        }
        p.d[at] = (uint8_t)cnt; pk_send(to, &p);
        if (ev_n - peer[pi].ack > NEV - 8) peer[pi].ack = ev_n - (NEV - 8);
        if (peer[pi].ack < ev_n) {                              /* события */
            pk_start(&p, 'E'); int ec = 0, ea = p.n; w8(&p, 0);
            for (uint32_t id = peer[pi].ack + 1; id <= ev_n && ec < 24; id++) {
                const Ev *e = &evq[id % NEV];
                w32(&p, e->id); w8(&p, e->type); w8(&p, e->skip);
                for (int k = 0; k < 28; k++) w8(&p, ((const uint8_t *)&e->i0)[k]);
                ec++;
            }
            p.d[ea] = (uint8_t)ec; pk_send(to, &p);
        }
    }
}
static void host_poll(void) {
    Pk p; struct sockaddr_in from; int t;
    while ((t = pk_recv(sock_g, &p, &from)) != 0) {
        if (t == 'J') {
            if (r8(&p) != NET_VER) continue;
            int i = host_add_peer(&from);
            if (i < 0) { Pk x; pk_start(&x, 'X'); pk_send(&from, &x); } else host_send_accept(i);
        } else if (t == 'C') {
            int i = peer_find(&from); if (i < 0) continue;
            Peer *pr_ = &peer[i]; pr_->seen = now_s();
            uint16_t seq = (uint16_t)r16(&p); uint32_t ack = r32(&p); int resp = r8(&p), shots = r16(&p), thr = r16(&p);
            float syaw = rf(&p), spitch = rf(&p);
            if (pr_->have && (uint16_t)(seq - pr_->seq) > 32768) continue;      /* пришло старое */
            pr_->seq = seq; pr_->have = 1;
            if (ack > pr_->ack && ack <= ev_n) pr_->ack = ack;
            Ent *e = &E[i], t_; memset(&t_, 0, sizeof t_); ent_unpack(&p, &t_);
            e->p = t_.p; e->yaw = t_.yaw; e->pitch = t_.pitch; e->h = t_.h; e->weapon = t_.weapon; e->gtype = t_.gtype; e->walk = t_.walk;
            e->speed_now = t_.speed_now; e->vy = t_.vy; e->on_ground = t_.on_ground; e->swim = t_.swim; e->wet = t_.wet; e->fly = t_.fly;
            e->reloading = t_.reloading; e->reload_t = t_.reload_t; e->reload_total = t_.reload_total;
            if (t_.flash > e->flash) e->flash = t_.flash;
            if (resp != pr_->resp) { pr_->resp = resp; e->alive = 1; e->hp = e->maxhp = 100; e->prot = 1.5f; e->dead_t = 0; e->gren = 3; e->scale = 1; }
            int ds = (uint16_t)(shots - pr_->shots); pr_->shots = shots; if (ds > 6) ds = 6;
            if (e->alive) for (int k = 0; k < ds; k++) { net_actor = i; fire_weapon(e, i, eye_pos(e), syaw, spitch, 1.0f, 1.0f); net_actor = -1; e->flash = 0.06f; }
            ds = (uint16_t)(thr - pr_->throws); pr_->throws = thr; if (ds > 3) ds = 3;
            for (int k = 0; k < ds && e->alive; k++) { e->gren = 2; e->gren_cd = 0; net_actor = i; throw_grenade(i, e->pitch); net_actor = -1; }
        } else if (t == 'L') { int i = peer_find(&from); if (i >= 0) peer_drop(i); }
    }
    double now = now_s();
    for (int i = 1; i < MAXE; i++) if (peer[i].used && now - peer[i].seen > 6.0) peer_drop(i);
    for (; net_tr_seen != tr_i; net_tr_seen = (net_tr_seen + 1) % 96) {     /* новые трассеры - клиентам */
        const Tr *t_ = &trs[net_tr_seen]; net_ev_trace(t_->a, t_->b, t_->from, t_->life);
    }
    if (now - net_t_snap > 0.05) { net_t_snap = now; host_snapshot(); }
    if (now - net_t_beacon > 1.0 && sock_g >= 0) {
        net_t_beacon = now;
        struct sockaddr_in b; memset(&b, 0, sizeof b); b.sin_family = AF_INET; b.sin_port = htons(NET_BEACON); b.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        Pk x; pk_start(&x, 'B'); w8(&x, NET_VER); w8(&x, map_sel); w8(&x, mode); w8(&x, 1 + net_peers_n); pk_send(&b, &x);
    }
}
/* боец клиента на стороне хозяина: время идёт, остального не делаем */
static void net_remote_tick(int i, float dt) {
    Ent *e = &E[i];
    if (e->prot > 0) e->prot -= dt;
    if (e->flash > 0) e->flash -= dt;
    if (!e->alive) e->dead_t += dt;
}

/* ---------- клиент ---------- */
static void ev_apply(const Ev *e) {
    V3 p = v3(e->f[0], e->f[1], e->f[2]);
    switch (e->type) {
    case EV_EXPLODE: { int ow = nmap(e->i0); if (ow < 0 || ow >= nent) ow = 0; explode(p, e->f[3], 0, ow); } break;
    case EV_STUN: { int ow = nmap(e->i0); if (ow < 0 || ow >= nent) ow = 0; stun_burst(p, ow); } break;
    case EV_CLOUD: { int ow = nmap(e->i1); if (ow < 0 || ow >= nent) ow = 0; add_cloud(e->i0, p, e->f[3], e->f[4], ow); snd3(e->i0 == CL_SMOKE ? S_HISS : S_ACID, p, 1.0f); } break;
    case EV_GLASS: if (e->i0 >= 0 && e->i0 < g_glass_count && g_glass[e->i0].alive) glass_shatter(e->i0); break;
    case EV_SOUND: if (e->skip < 0 || nmap(e->skip) != 0) snd3(e->i0, p, e->f[3]); break;
    case EV_TRACE: if (nmap(e->i0) != 0) { Tr *t = &trs[tr_i]; tr_i = (tr_i + 1) % 96; t->a = p; t->b = v3(e->f[3], e->f[4], e->f[5]); t->life = e->i1 / 1000.0f; t->mine = 0; t->from = -1; } break;
    case EV_KILL: {
        int a = nmap(e->i0), v = nmap(e->i1); if (a < 0 || a >= nent || v < 0 || v >= nent) break;
        if (!E[v].kind) { char x[24], y[24], t[64]; nm(a, x, sizeof x); nm(v, y, sizeof y); snprintf(t, sizeof t, "%s > %s%s", x, y, e->f[0] > 0.5f ? " HS" : ""); feed_add(t); }
        if (a == 0 && v != 0) killmark = 0.5f;
    } break;
    case EV_HURT: if (nmap(e->i0) == 0 && E[0].alive) {
        int a = nmap(e->i1); Ent *v = &E[0];
        if (a > 0 && a < nent) { hurt_ang = atan2f(E[a].p.x - v->p.x, -(E[a].p.z - v->p.z)); hurt_t = 1.2f; }
        camfx_hurt(a > 0 ? sinf(hurt_ang - v->yaw) : 0); dmg_flash = 0.7f; snd2(S_HURT, 0.8f);
    } break;
    case EV_TEXT: { char t[32]; snprintf(t, sizeof t, "%s", e->txt); feed_add(t); } break;
    case EV_REFILL: if (nmap(e->i0) == 0) { for (int w = 0; w < NW; w++) E[0].ammo[w] = W[w].mag; E[0].gren = 3; E[0].reloading = 0; snd2(S_PICKUP, 0.8f); } break;
    }
}
static void client_receive(void) {
    Pk p; struct sockaddr_in from; int t;
    while ((t = pk_recv(sock_g, &p, &from)) != 0) {
        if (!same_addr(&from, &net_host_addr)) continue;
        net_t_rx = now_s();
        if (t == 'S') {
            int cnt = r8(&p);
            for (int k = 0; k < cnt; k++) {
                int h = r8(&p), m = nmap(h); Ent tmp; memset(&tmp, 0, sizeof tmp); ent_unpack(&p, &tmp);
                if (m < 0 || m >= nent) continue;
                Ent *e = &E[m];
                if (m == 0) {
                    e->team = tmp.team; e->kills = tmp.kills; e->deaths = tmp.deaths; e->maxhp = 100;
                    if (now_s() < net_grace) continue;
                    if (!tmp.alive && e->alive) { e->alive = 0; e->hp = 0; e->dead_t = 0; e->respawn = 3; e->trig = 0; snd2(S_DEATH, 0.8f); }
                    else if (tmp.alive) e->hp = tmp.hp;
                    continue;
                }
                int was = e->active && e->alive; float dx = tmp.p.x - e->p.x, dz = tmp.p.z - e->p.z;
                e->team = tmp.team; e->kind = tmp.kind; e->ztype = tmp.ztype; e->weapon = tmp.weapon; e->gtype = tmp.gtype; e->kills = tmp.kills; e->deaths = tmp.deaths;
                e->hp = tmp.hp; if (e->hp > e->maxhp) e->maxhp = e->hp; if (e->maxhp < 100) e->maxhp = 100;
                e->alive = tmp.alive; e->active = tmp.active; e->on_ground = tmp.on_ground; e->swim = tmp.swim; e->wet = tmp.wet; e->reloading = tmp.reloading; e->fly = tmp.fly;
                e->yaw = tmp.yaw; e->pitch = tmp.pitch; e->h = tmp.h; e->scale = tmp.scale > 0 ? tmp.scale : 1; e->walk = tmp.walk; e->speed_now = tmp.speed_now;
                e->vy = tmp.vy; if (tmp.flash > e->flash) e->flash = tmp.flash; e->prot = tmp.prot; e->reload_t = tmp.reload_t; e->reload_total = tmp.reload_total; e->atk_cd = tmp.atk_cd;
                net_tp[m][0] = tmp.p.x; net_tp[m][1] = tmp.p.y; net_tp[m][2] = tmp.p.z;
                if (!was || dx * dx + dz * dz > 25.0f) e->p = tmp.p;
            }
        } else if (t == 'G') {
            score[0] = rs16(&p); score[1] = rs16(&p); int w = r8(&p) - 1; float et = rf(&p);
            if (w >= 0 && winner < 0) { winner = w; end_t = et > 0 ? et : 7; }
            wave = r8(&p); zleft = rs16(&p); zbreak = r8(&p); zbreak_t = rf(&p);
            for (int k = 0; k < 2; k++) {
                flags[k].state = r8(&p); int c = r8(&p) - 1; flags[k].carrier = c < 0 ? -1 : nmap(c);
                flags[k].p.x = rf(&p); flags[k].p.y = rf(&p); flags[k].p.z = rf(&p); flags[k].drop_t = rf(&p);
            }
            for (int k = 0; k < 3; k++) { cps[k].owner = r8(&p) - 1; cps[k].c = rf(&p); }
            int ni = r8(&p);
            for (int k = 0; k < ni; k++) { int v = r8(&p); if (k < g_item_count) item_cd[k] = v / 16.0f; }
            { int c = r8(&p); if (!c && net_cheat_perm) E[0].fly = 0; net_cheat_perm = c; }
        } else if (t == 'P') {
            int cnt = r8(&p);
            for (int k = 0; k < 64; k++) pr[k].active = 0;
            for (int k = 0; k < cnt && k < 64; k++) {
                Proj *q = &pr[k]; q->active = 1; q->type = r8(&p); q->owner = nmap(r8(&p)); q->team = r8(&p); q->wp = r8(&p);
                q->p.x = rf(&p); q->p.y = rf(&p); q->p.z = rf(&p); q->v.x = rf(&p); q->v.y = rf(&p); q->v.z = rf(&p); q->life = rf(&p); q->radius = rf(&p); q->beep = 99;
                if (q->owner < 0 || q->owner >= nent) q->owner = 0;
            }
        } else if (t == 'E') {
            int cnt = r8(&p);
            for (int k = 0; k < cnt; k++) {
                Ev e; memset(&e, 0, sizeof e); e.id = r32(&p); e.type = (uint8_t)r8(&p); e.skip = (int8_t)r8(&p);
                for (int j = 0; j < 28; j++) ((uint8_t *)&e.i0)[j] = (uint8_t)r8(&p);
                if (e.id <= net_ack) continue;
                if (e.id != net_ack + 1) break;
                net_ack = e.id; ev_apply(&e);
            }
        } else if (t == 'K') { net_msg[0] = 0; snprintf(net_msg, sizeof net_msg, "KICKED BY HOST"); state = 0; page = PG_LAN; net_stop(); SDL_SetRelativeMouseMode(SDL_FALSE); return;
        } else if (t == 'L') { net_msg[0] = 0; snprintf(net_msg, sizeof net_msg, "HOST LEFT"); state = 0; page = PG_LAN; net_stop(); SDL_SetRelativeMouseMode(SDL_FALSE); return; }
    }
}
/* на шаг симуляции: плавное движение чужих бойцов, снаряды по инерции, пакеты хозяину */
static void net_client_tick(float dt) {
    double now = now_s();
    for (int m = 1; m < nent; m++) {
        Ent *e = &E[m]; if (!e->active) continue;
        if (e->alive) {
            float k = fminf(1.0f, 18.0f * dt);
            e->p.x += (net_tp[m][0] - e->p.x) * k; e->p.y += (net_tp[m][1] - e->p.y) * k; e->p.z += (net_tp[m][2] - e->p.z) * k; e->dead_t = 0;
        } else e->dead_t += dt;
        if (e->flash > 0) e->flash -= dt;
    }
    for (int k = 0; k < 64; k++) if (pr[k].active) {
        Proj *q = &pr[k];
        q->v.y -= (q->type == PR_ROCKET ? 0.0f : (q->type == PR_ARROW ? 7.0f : (q->type == PR_GL ? 12.0f : 20.0f))) * dt;
        q->p = vadd(q->p, vmul(q->v, dt)); q->life -= dt;
        if (q->p.y < 0.05f) { q->p.y = 0.05f; q->v = vmul(q->v, 0.0f); }
    }
    if (now - net_t_rx > 6.0) { snprintf(net_msg, sizeof net_msg, "CONNECTION LOST"); state = 0; page = PG_LAN; net_stop(); SDL_SetRelativeMouseMode(SDL_FALSE); return; }
    if (now - net_t_c >= 1.0 / 30) {
        net_t_c = now; Pk p; pk_start(&p, 'C');
        w16(&p, ++net_seq); w32(&p, net_ack); w8(&p, net_resp); w16(&p, net_shots); w16(&p, net_throws); wf(&p, net_shot_yaw); wf(&p, net_shot_pitch);
        ent_pack(&p, &E[0]); pk_send(&net_host_addr, &p);
    }
}
static void net_on_deploy(void) { if (net_role == 2) { net_resp++; net_grace = now_s() + 1.0; } }

/* подключение: ждём ответ хозяина, потом запускаем матч у себя */
static void net_join(const struct sockaddr_in *to) {
    net_stop();
    sock_g = sock_open(0, 0);
    if (sock_g < 0) { snprintf(net_msg, sizeof net_msg, "CANNOT OPEN THE NETWORK PORT"); return; }
    net_host_addr = *to; net_joining = 1; net_tries = 0; net_t_join = 0;
    snprintf(net_msg, sizeof net_msg, "CONNECTING...");
}
static void net_join_poll(void) {
    if (!net_joining) return;
    double now = now_s();
    if (now - net_t_join > 0.5) {
        if (++net_tries > 8) { net_joining = 0; sock_close(&sock_g); snprintf(net_msg, sizeof net_msg, "NO ANSWER"); return; }
        net_t_join = now; Pk p; pk_start(&p, 'J'); w8(&p, NET_VER); pk_send(&net_host_addr, &p);
    }
    Pk p; struct sockaddr_in from; int t;
    while ((t = pk_recv(sock_g, &p, &from)) != 0) {
        if (!same_addr(&from, &net_host_addr)) continue;
        if (t == 'X') { net_joining = 0; sock_close(&sock_g); snprintf(net_msg, sizeof net_msg, "HOST IS FULL"); return; }
        if (t != 'A') continue;
        net_my_id = r8(&p); acc_nent = r8(&p); int mp = r8(&p), md = r8(&p), df = r8(&p); acc_team = r8(&p);
        net_saved[0] = opt[O_GRAV]; net_saved[1] = opt[O_SELF];
        opt[O_GRAV] = r8(&p) & 1; opt[O_SELF] = r8(&p) & 1; acc_limit = rs16(&p); net_ack = r32(&p);
        if (mp >= NUM_MAPS || md > 6 || acc_nent > MAXE || net_my_id <= 0 || net_my_id >= acc_nent) { net_joining = 0; sock_close(&sock_g); return; }
        net_joining = 0; net_role = 2; map_sel = mp; mode = md; diff = df > 4 ? 2 : df;
        net_shots = net_throws = net_resp = 0; net_seq = 0; net_t_rx = now; net_grace = 0; net_msg[0] = 0;
        start_match();
        nent = acc_nent; score_limit = acc_limit;
        for (int i = 1; i < nent; i++) { E[i].active = 0; E[i].alive = 0; }
        E[0].team = acc_team;
        return;
    }
}

/* ---------- поиск игр в сети ---------- */
typedef struct { uint32_t ip; int map, mode, players; double seen; } Found;
static Found found[8]; static int nfound;
static void find_open(void) { if (sock_f < 0) sock_f = sock_open(NET_BEACON, 1); }
static void find_close(void) { sock_close(&sock_f); nfound = 0; }
static void find_poll(void) {
    if (sock_f < 0) return;
    Pk p; struct sockaddr_in from; int t; double now = now_s();
    while ((t = pk_recv(sock_f, &p, &from)) != 0) {
        if (t != 'B' || r8(&p) != NET_VER) continue;
        int map = r8(&p), md = r8(&p), pl = r8(&p), at = -1;
        for (int i = 0; i < nfound; i++) if (found[i].ip == from.sin_addr.s_addr) at = i;
        if (at < 0 && nfound < 8) at = nfound++;
        if (at >= 0) { found[at].ip = from.sin_addr.s_addr; found[at].map = map; found[at].mode = md; found[at].players = pl; found[at].seen = now; }
    }
    for (int i = 0; i < nfound; i++) if (now - found[i].seen > 3.5) found[i] = found[--nfound];
}
static void net_update(void) {
    if (net_role == 1) host_poll();
    else if (net_role == 2 || net_joining) { if (net_joining) net_join_poll(); else client_receive(); }
}
