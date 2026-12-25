// The working buildings of an enemy base: factories, menders, repair turrets and shields.
// Included by combat.inc. GPL-3.0. Values from Mindustry's blocks.
// The game feeds them with the power and items of the base; the port takes them as supplied.

#define MEND_RANGE 10.625f
#define MEND_HEAL 0.11f
#define REPAIR_RANGE 7.5f
#define REPAIR_SPEED 0.45f
#define BIGREPAIR_RANGE 18.125f
#define BIGREPAIR_SPEED 3.0f
#define SHIELD_RADIUS 12.7125f          // a hexagon
#define SHIELD_HEALTH 750.0f
#define SHIELD_COOLING 1.5f
#define SHIELD_RECOVERY 0.35f           // once broken

// Numbers of the shields still standing, listed once a tick.
static int shields[128], shieldCount;

void gameAddMaker(Game *g, const uint16_t *r) {
    if (g->makerCount >= MAX_MAKERS) return;
    Maker m = {.cell = r[1] * g->w + r[0], .unit = r[2], .ticks = r[3], .x = r[4], .y = r[5], .stages = r[6]};
    if (!inside(g, r[0], r[1]) || !inside(g, m.x, m.y) || m.unit >= UNIT_TYPES || m.stages > 3) return;
    for (int k = 0; k < m.stages; k++) {
        const uint16_t *s = r + 7 + 4 * k;
        if (!inside(g, s[0], s[1]) || s[2] >= UNIT_TYPES) return;
        m.stage[k] = s[1] * g->w + s[0];
        m.better[k] = s[2];
        m.time[k] = s[3];
    }
    g->makers[g->makerCount++] = m;
}

static Foe *workerAt(Game *g, int cell, int type) {
    int i = g->foeAt[cell];
    return i && g->foes[i - 1].type == type ? &g->foes[i - 1] : NULL;
}

static bool enabledAt(const Game *g, int cell);

// Each factory sends a unit once it, and the slowest reconstructor on the way, have had time for it.
// A reconstructor that is destroyed lets the units out as they were when they reached it.
static void tickMakers(Game *g) {
    float speed = SECTORS[g->sector].unitSpeed * g->spawnScale;
    for (int i = 0; i < g->makerCount; i++) {
        const Maker *m = &g->makers[i];
        Foe *f = workerAt(g, m->cell, FOE_FACTORY);
        if (!f || gameFoeStarved(g, f - g->foes) || !enabledAt(g, m->cell)
            || !gameInArea(g, m->cell % g->w, m->cell / g->w)) continue;
        bool waiting = false;                             // a reconstructor on the way is not started
        for (int k = 0; k < m->stages; k++) waiting |= !enabledAt(g, m->stage[k]);
        if (waiting) continue;
        int type = m->unit, ticks = m->ticks;
        for (int k = 0; k < m->stages && workerAt(g, m->stage[k], FOE_RECONSTRUCTOR); k++) {
            const Foe *r = workerAt(g, m->stage[k], FOE_RECONSTRUCTOR);
            if (gameFoeStarved(g, r - g->foes)) break;
            int feeders = 0;                              // factories sharing this reconstructor
            for (int j = 0; j < g->makerCount; j++)
                for (int s = 0; s < g->makers[j].stages; s++)
                    if (g->makers[j].stage[s] == m->stage[k] && workerAt(g, g->makers[j].cell, FOE_FACTORY)) feeders++;
            if (m->time[k] * feeders > ticks) ticks = m->time[k] * feeders;
            type = m->better[k];
        }
        int period = (int)(ticks / speed);
        if (++f->reload < period) continue;               // negative until the enemy gets going
        float x, y;
        if (g->unitCount >= MAX_UNITS || !spawnPlace(g, m->x, m->y, true, type, &x, &y)) {
            f->reload = period;
            continue;
        }
        f->reload = 0;
        g->units[g->unitCount++] = (Unit){.type = type, .hp = UNITS[type].hp * g->healthScale,
                                          .x = x, .y = y, .angle = 1.5708f};
    }
}

static void tickMend(Game *g, Foe *f) {
    if (++f->reload < MEND_RELOAD) return;
    f->reload = 0;
    float cx = f->x + f->size * 0.5f, cy = f->y + 1 - f->size * 0.5f;
    if (suppressed(g, cx, cy, true)) return;
    int r = (int)MEND_RANGE + 1;
    for (int y = (int)cy - r; y <= (int)cy + r; y++)
        for (int x = (int)cx - r; x <= (int)cx + r; x++) {
            if (!inside(g, x, y) || !g->foeAt[y * g->w + x]) continue;
            Foe *o = &g->foes[g->foeAt[y * g->w + x] - 1];
            if (o->x != x || o->y != y || o->hp >= o->max) continue;        // once, on its anchor
            if (hypotf(o->x + o->size * 0.5f - cx, o->y + 1 - o->size * 0.5f - cy) > MEND_RANGE) continue;
            o->hp = o->hp + o->max * MEND_HEAL < o->max ? o->hp + o->max * MEND_HEAL : o->max;
        }
}

static void tickRepair(Game *g, const Foe *f) {
    bool big = f->type == FOE_BIGREPAIR;
    float cx = f->x + f->size * 0.5f, cy = f->y + 1 - f->size * 0.5f, best = big ? BIGREPAIR_RANGE : REPAIR_RANGE;
    Unit *hurt = NULL;
    for (int i = 0; i < g->unitCount; i++) {
        Unit *u = &g->units[i];
        float d = hypotf(u->x - cx, u->y - cy);
        if (d < best && u->hp < unitHealth(u->type, u->effect) * g->healthScale) { best = d; hurt = u; }
    }
    if (hurt) hurt->hp += big ? BIGREPAIR_SPEED : REPAIR_SPEED;
}

// angle: how much the shield has soaked up; reload: it is broken.
static void tickShield(Game *g, int i) {
    Foe *f = &g->foes[i];
    if (f->angle > 0) f->angle -= f->reload ? SHIELD_RECOVERY : SHIELD_COOLING;
    if (f->angle <= 0) { f->angle = 0; f->reload = 0; }
    if (!f->reload && shieldCount < 128) shields[shieldCount++] = i;
}

bool gameShieldUp(const Foe *f) { return f->type == FOE_SHIELD && !f->reload; }

// One of your shots inside an enemy shield is stopped there.
static bool shielded(Game *g, float x, float y, float damage) {
    for (int i = 0; i < shieldCount; i++) {
        if (shields[i] >= g->foeCount) continue;
        Foe *f = &g->foes[shields[i]];
        if (!gameShieldUp(f)) continue;
        float dx = fabsf(x - f->x - f->size * 0.5f), dy = fabsf(y - f->y - 1 + f->size * 0.5f);
        if (dy > SHIELD_RADIUS * 0.8660254f || dx + dy * 0.5773503f > SHIELD_RADIUS) continue;
        f->angle += damage;
        if (f->angle >= SHIELD_HEALTH) { f->angle = SHIELD_HEALTH; f->reload = 1; sound(g, SND_SHIELD_BREAK, x, y); }
        return true;
    }
    return false;
}
