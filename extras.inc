/* ============ облака (дым, кислота), осколки и глушилка; подключается из main.c ============ */
enum { CL_SMOKE, CL_ACID };
typedef struct { V3 p; float t, life, r, tick; int kind, owner, team; } Cloud;
#define NCLOUD 16
static Cloud clouds[NCLOUD];
static int cloud_i;

static void add_cloud(int kind, V3 p, float r, float life, int owner) {
    net_ev_cloud(kind, p, r, life, owner);
    Cloud *c = &clouds[cloud_i]; cloud_i = (cloud_i + 1) % NCLOUD;
    c->p = p; c->t = 0; c->life = life; c->r = r; c->tick = 0; c->kind = kind; c->owner = owner; c->team = E[owner].team;
}
/* текущий радиус: дым раздувается и тает */
static float cloud_radius(const Cloud *c) {
    float grow = fminf(1, c->t / (c->kind == CL_SMOKE ? 1.6f : 0.35f)), fade = fminf(1, (c->life - c->t) / 2.0f);
    return c->r * sqrtf(fmaxf(0, grow)) * (0.55f + 0.45f * fmaxf(0, fade));
}
static V3 cloud_center(const Cloud *c) { return v3(c->p.x, c->p.y + (c->kind == CL_SMOKE ? cloud_radius(c) * 0.35f : 0.4f), c->p.z); }
/* закрывает ли дым линию взгляда a-b */
static int smoke_blocks(V3 a, V3 b) {
    V3 d = vsub(b, a); float l2 = vdot(d, d);
    for (int i = 0; i < NCLOUD; i++) {
        const Cloud *c = &clouds[i];
        if (c->life <= 0 || c->kind != CL_SMOKE || c->t < 0.5f) continue;
        V3 m = cloud_center(c);
        float u = l2 > 1e-6f ? clampf(vdot(vsub(m, a), d) / l2, 0, 1) : 0;
        if (vlen(vsub(vadd(a, vmul(d, u)), m)) < cloud_radius(c) * 0.8f) return 1;
    }
    return 0;
}
static void clouds_update(float dt) {
    for (int i = 0; i < NCLOUD; i++) {
        Cloud *c = &clouds[i]; if (c->life <= 0) continue;
        c->t += dt;
        if (c->t >= c->life) { c->life = 0; continue; }
        if (c->kind != CL_ACID) continue;
        c->tick -= dt; if (c->tick > 0) continue;
        c->tick = 0.4f;
        float R = cloud_radius(c);
        for (int j = 0; j < nent; j++) {
            Ent *t = &E[j]; if (!t->active || !t->alive) continue;
            if (j != c->owner && t->team == c->team) continue;
            if (j == c->owner && opt[O_SELF]) continue;
            if (hypotf(t->p.x - c->p.x, t->p.z - c->p.z) > R || t->p.y > c->p.y + 2.2f || t->p.y + t->h < c->p.y - 0.5f) continue;
            damage(j, c->owner, j == c->owner ? 3 : 9, 0);
        }
    }
}
static void draw_clouds(Batch *b) {
    for (int i = 0; i < NCLOUD; i++) {
        const Cloud *c = &clouds[i]; if (c->life <= 0) continue;
        float R = cloud_radius(c), fade = fminf(1, (c->life - c->t) / 2.0f);
        V3 m = cloud_center(c);
        int n = c->kind == CL_SMOKE ? 190 : 70;
        for (int k = 0; k < n; k++) {
            unsigned h = (unsigned)(k + 1) * 2654435761u + (unsigned)i * 40503u;
            float a = (h & 1023) / 1023.0f * 2 * PI, u = ((h >> 10) & 1023) / 1023.0f, q = ((h >> 20) & 1023) / 1023.0f;
            if (c->kind == CL_SMOKE) {
                float y = u * 2 - 1, rr = sqrtf(1 - y * y), d = R * (0.25f + 0.75f * sqrtf(q));
                float wob = sinf(c->t * 0.9f + k) * 0.18f;
                V3 p = v3(m.x + cosf(a + c->t * 0.08f) * rr * d + wob, m.y + y * d * 0.65f, m.z + sinf(a + c->t * 0.08f) * rr * d - wob);
                float s = (0.34f + 0.26f * q) * fminf(1, 0.3f + c->t);
                static const uint32_t G[3] = {0xB8BCC0, 0xA2A7AD, 0xCBCED1};
                bbox(b, &IDM, p, v3(s, s, s), G[k % 3], 0.97f * fmaxf(0, fade));
            } else {
                float d = R * sqrtf(u), rise = fmodf(c->t * (0.5f + q) + q * 3, 1.0f);
                V3 p = v3(c->p.x + cosf(a) * d, c->p.y + rise * 1.3f, c->p.z + sinf(a) * d);
                float s = 0.05f + 0.1f * q * (1 - rise);
                bbox(b, &IDM, p, v3(s, s, s), k & 1 ? 0x7CFF3A : 0x3FBF2A, 0.75f * fmaxf(0, fade) * (1 - rise));
                if (k % 3 == 0) bbox(b, &IDM, v3(p.x, c->p.y + 0.03f, p.z), v3(0.3f, 0.02f, 0.3f), 0x55D92E, 0.55f * fmaxf(0, fade));
            }
        }
    }
}
/* насколько камера внутри дыма: 0..1 */
static float smoke_depth(V3 eye) {
    float best = 0;
    for (int i = 0; i < NCLOUD; i++) {
        const Cloud *c = &clouds[i]; if (c->life <= 0 || c->kind != CL_SMOKE) continue;
        float R = cloud_radius(c), d = vlen(vsub(eye, cloud_center(c)));
        if (R > 0.1f && d < R) best = fmaxf(best, clampf((R - d) / (R * 0.3f), 0, 1));
    }
    return best;
}

/* осколочная: взрыв и веер осколков, которые достают дальше самой взрывной волны */
static void frag_burst(V3 p, int owner) {
    explode(p, 5.0f, 90, owner);
    V3 o = v3(p.x, p.y + 0.3f, p.z);
    for (int j = 0; j < nent; j++) {
        Ent *t = &E[j]; if (!t->active || !t->alive) continue;
        if (j != owner && t->team == E[owner].team) continue;
        if (j == owner && opt[O_SELF]) continue;
        V3 dv = vsub(v3(t->p.x, t->p.y + t->h * 0.6f, t->p.z), o); float d = vlen(dv);
        if (d > 13 || (d > 0.5f && ray_world(o, vmul(dv, 1 / d), d) < d - 0.4f)) continue;
        damage(j, owner, 50 * (1 - d / 14) * (t->h < 1.5f ? 0.6f : 1.0f), 0);
    }
    for (int k = 0; k < 40; k++) {
        V3 d = vnorm(v3(frange(-1, 1), frange(-0.15f, 0.7f), frange(-1, 1)));
        float l = ray_world(o, d, 13);
        Tr *t = &trs[tr_i]; tr_i = (tr_i + 1) % 96;
        t->a = vadd(o, vmul(d, l * 0.45f)); t->b = vadd(o, vmul(d, l)); t->life = 0.09f; t->mine = 0; t->from = -1;
        add_part(o, vmul(d, frange(10, 18)), frange(0.25f, 0.6f), 0.03f, 0x3A3A3A);
    }
}
/* глушилка: ослепляет и глушит, почти не ранит */
static void stun_burst(V3 p, int owner) {
    net_ev_stun(p, owner);
    snd3(S_BANG, p, 1.4f);
    V3 o = v3(p.x, p.y + 0.3f, p.z);
    for (int j = 0; j < nent; j++) {
        Ent *t = &E[j]; if (!t->active || !t->alive) continue;
        if (j != owner && t->team == E[owner].team) continue;       /* своих не слепит */
        V3 dv = vsub(o, eye_pos(t)); float d = vlen(dv);
        if (d > 14 || (d > 0.6f && ray_world(eye_pos(t), vmul(dv, 1 / d), d) < d - 0.5f)) continue;
        float k = clampf((1 - d / 14) * 1.7f, 0, 1);
        float facing = d > 0.5f ? vdot(vmul(dv, 1 / d), aim_dir(t->yaw, t->pitch)) : 1;
        float f = k * (facing > 0.2f ? 1.0f : 0.5f);                /* отвернулся - слепит слабее */
        if (j == 0) { blind = fmaxf(blind, f); blind_hold = fmaxf(blind_hold, 1.8f * f); audio_blast(k); }
        else t->stun = fmaxf(t->stun, 0.5f + 4.0f * f);
        damage(j, owner, 4, 0);
    }
    add_boom(p, 1.6f);
    for (int k = 0; k < 30; k++) add_part(o, v3(frange(-8, 8), frange(-2, 8), frange(-8, 8)), frange(0.2f, 0.5f), 0.04f, 0xFFFFFF);
}
