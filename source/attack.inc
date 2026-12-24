// Attack sectors: the enemy base, the units made by the player's factory. Included by combat.inc. GPL-3.0.
#define HAIL_SPEED (HAIL_AMMO[0].speed)

void gameAddFoe(Game *g, int x, int y, int size, int type, int hp, int sprite) {
    if (g->foeCount >= MAX_FOES || size < 1 || !inside(g, x, y - size + 1) || !inside(g, x + size - 1, y)) return;
    g->foes[g->foeCount] = (Foe){.x = x, .y = y, .size = size, .type = type, .sprite = sprite,
                                 .hp = hp, .max = hp, .angle = -1.5708f};
    g->foeCount++;
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++) g->foeAt[(y + dy) * g->w + x + dx] = g->foeCount;
    if (type == FOE_CORE) g->hadCores = true;
    g->allyDirty = true;
}

static void foeMark(Game *g, int i, int value) {
    const Foe *f = &g->foes[i];
    for (int dy = 1 - f->size; dy <= 0; dy++)
        for (int dx = 0; dx < f->size; dx++) g->foeAt[(f->y + dy) * g->w + f->x + dx] = value;
}

static void hurtFoe(Game *g, int i, float damage) {
    g->foes[i].hp -= damage;
    if (g->foes[i].hp > 0) return;
    foeMark(g, i, 0);
    g->foes[i] = g->foes[--g->foeCount];                  // the last one takes the free slot
    if (i < g->foeCount) foeMark(g, i, i + 1);
    g->allyDirty = true;
}

// Distance from a point to the outside of a building.
static float foeDistance(const Foe *f, float x, float y) {
    float left = f->x, right = f->x + f->size, top = f->y + 1 - f->size, bottom = f->y + 1;
    float dx = x < left ? left - x : x > right ? x - right : 0;
    float dy = y < top ? top - y : y > bottom ? y - bottom : 0;
    return hypotf(dx, dy);
}

// The nearest enemy building within range, described as a unit standing still.
static bool nearestFoe(const Game *g, float x, float y, float range, Unit *at) {
    float best = range;
    bool found = false;
    for (int i = 0; i < g->foeCount; i++) {
        const Foe *f = &g->foes[i];
        if (fabsf(f->x - x) > range + 3 || fabsf(f->y - y) > range + 3) continue;
        float d = foeDistance(f, x, y);
        if (d >= best) continue;
        best = d;
        found = true;
        *at = (Unit){.x = f->x + f->size * 0.5f, .y = f->y + 1 - f->size * 0.5f, .hp = f->hp};
    }
    return found;
}

static void flameFoes(Game *g, float x, float y, float angle) {
    for (int i = g->foeCount - 1; i >= 0; i--) {
        const Foe *f = &g->foes[i];
        float fx = f->x + f->size * 0.5f, fy = f->y + 1 - f->size * 0.5f, d = hypotf(fx - x, fy - y);
        if (d <= SCORCH_RANGE && fabsf(remainderf(atan2f(fy - y, fx - x) - angle, 6.2831853f)) * d <= 0.8f)
            hurtFoe(g, i, SCORCH_DAMAGE);
    }
}

static void hitAlly(Game *g, float x, float y, float damage) {
    for (int i = 0; i < g->allyCount; i++)
        if (hypotf(g->allies[i].x - x, g->allies[i].y - y) < 1.2f) { hurtUnit(&g->allies[i], damage); return; }
}

// Enemy turrets. The port keeps them supplied: there are no enemy belts to cut.
static void tickFoes(Game *g) {
    for (int i = 0; i < g->foeCount; i++) {
        Foe *f = &g->foes[i];
        if (f->type < FOE_DUO || f->type > FOE_HAIL) continue;
        if (f->reload > 0) { f->reload--; continue; }
        float cx = f->x + f->size * 0.5f, cy = f->y + 1 - f->size * 0.5f;
        float range = f->type == FOE_DUO ? DUO_RANGE : f->type == FOE_SCATTER ? SCATTER_RANGE
                    : f->type == FOE_SCORCH ? SCORCH_RANGE : HAIL_RANGE;
        bool air = f->type == FOE_DUO || f->type == FOE_SCATTER, ground = f->type != FOE_SCATTER;
        float best = range, ax = 0, ay = 0;
        int target = -1;
        if (air && !g->drone.respawn) {
            float d = hypotf(g->drone.x - cx, g->drone.y - cy);
            if (d < best) { best = d; target = -2; ax = g->drone.x; ay = g->drone.y; }
        }
        for (int a = 0; ground && a < g->allyCount; a++) {
            float d = hypotf(g->allies[a].x - cx, g->allies[a].y - cy);
            if (d < best) { best = d; target = -3; ax = g->allies[a].x; ay = g->allies[a].y; }
        }
        #define CONSIDER(bx, by) do { float d = hypotf((bx) + 0.5f - cx, (by) + 0.5f - cy); \
            if (d < best) { best = d; target = (by) * g->w + (bx); ax = (bx) + 0.5f; ay = (by) + 0.5f; } } while (0)
        if (ground) {
            CONSIDER(g->coreX, g->coreY);
            for (int k = 0; k < g->defenseCount; k++) CONSIDER(g->defenses[k].x, g->defenses[k].y);
            for (int k = 0; k < g->drillCount; k++) CONSIDER(g->drills[k].x, g->drills[k].y);
            for (int k = 0; k < g->conveyorCount; k++) CONSIDER(g->conveyors[k].x, g->conveyors[k].y);
        }
        #undef CONSIDER
        if (target == -1) { f->reload = 20; continue; }
        f->angle = atan2f(ay - cy, ax - cx);
        float speed = f->type == FOE_SCATTER ? FLAK[0].speed : f->type == FOE_HAIL ? HAIL_SPEED : DUO_BULLET_SPEED;
        float damage = f->type == FOE_DUO ? DUO_DAMAGE : f->type == FOE_SCATTER ? FLAK[0].damage
                     : f->type == FOE_SCORCH ? SCORCH_DAMAGE : HAIL_AMMO[0].damage;
        shoot(g, cx, cy, ax, ay, speed, damage, target, true, f->type == FOE_SCORCH);
        f->reload = f->type == FOE_DUO ? DUO_RELOAD : f->type == FOE_SCATTER ? FLAK[0].reload
                  : f->type == FOE_SCORCH ? SCORCH_RELOAD : HAIL_AMMO[0].reload;
    }
}

// Ground factory: silicon and lead become daggers.
static void tickFactories(Game *g) {
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x;
        if (g->kind[cell] != CELL_FACTORY || g->todo[cell]) continue;
        if (d->ammo < FACTORY_SILICON || d->from < FACTORY_LEAD || g->allyCount >= MAX_ALLIES) continue;
        d->progress += d->angle * SECTORS[g->sector].unitSpeed;       // angle: share of the power
        if (d->progress < FACTORY_TIME) continue;
        d->progress = 0;
        d->ammo -= FACTORY_SILICON;
        d->from -= FACTORY_LEAD;
        g->allies[g->allyCount++] = (Unit){.type = UNIT_DAGGER, .hp = UNITS[UNIT_DAGGER].hp,
            .x = d->x + 1.5f, .y = d->y - 0.5f, .angle = -1.5708f};
        g->allyDirty = true;
    }
}

// Way to the enemy cores. Buildings in the way cost more: they have to be shot down.
static void findAllyPaths(Game *g) {
    memset(g->allyDist, 0xff, sizeof g->allyDist[0] * g->w * g->h);
    heapSize = 0;
    for (int i = 0; i < g->foeCount; i++) {
        const Foe *f = &g->foes[i];
        if (f->type != FOE_CORE) continue;
        for (int dy = 1 - f->size; dy <= 0; dy++)
            for (int dx = 0; dx < f->size; dx++) {
                int cell = (f->y + dy) * g->w + f->x + dx;
                g->allyDist[cell] = 0;
                heapPush(0, cell);
            }
    }
    while (heapSize) {
        uint64_t key = heapPop();
        uint32_t cost = key >> 32;
        int cell = (uint32_t)key;
        if (cost > g->allyDist[cell]) continue;
        for (int d = 0; d < 4; d++) {
            int x = cell % g->w + DX[d], y = cell / g->w + DY[d];
            if (!inside(g, x, y) || (g->tiles[y * g->w + x] & 0x80)) continue;
            int n = y * g->w + x, foe = g->foeAt[n];
            uint32_t next = cost + 1 + (!foe ? 0 : g->foes[foe - 1].type == FOE_WALL ? 24 : 8);
            if (next < g->allyDist[n]) { g->allyDist[n] = next; heapPush(next, n); }
        }
    }
}

static void tickAllies(Game *g) {
    g->allyAge++;
    if (g->allyCount && g->allyDirty && g->allyAge >= 30) { findAllyPaths(g); g->allyDirty = false; g->allyAge = 0; }
    const UnitStats *s = &UNITS[UNIT_DAGGER];
    for (int i = 0; i < g->allyCount; i++) {
        Unit *u = &g->allies[i];
        if (u->hp <= 0) { *u = g->allies[--g->allyCount]; i--; continue; }
        // what to shoot: an enemy unit first, else a building
        Unit building, *target = NULL;
        float best = s->range;
        for (int k = 0; k < g->unitCount; k++) {
            float d = hypotf(g->units[k].x - u->x, g->units[k].y - u->y);
            if (d < best) { best = d; target = &g->units[k]; }
        }
        if (!target && nearestFoe(g, u->x, u->y, s->range, &building)) target = &building;
        // march until something is in reach, then close in a little
        bool move = !target || best > s->range * 0.7f;
        int cx = (int)u->x, cy = (int)u->y;
        float tx = u->x, ty = u->y;
        if (move && inside(g, cx, cy)) {
            uint32_t low = g->allyDist[cy * g->w + cx];
            int bx = cx, by = cy;
            for (int d = 0; d < 4; d++) {
                int x = cx + DX[d], y = cy + DY[d];
                if (inside(g, x, y) && g->allyDist[y * g->w + x] < low) { low = g->allyDist[y * g->w + x]; bx = x; by = y; }
            }
            if ((bx != cx || by != cy) && !g->foeAt[by * g->w + bx]) { tx = bx + 0.5f; ty = by + 0.5f; }
        }
        float dx = tx - u->x, dy = ty - u->y, len = hypotf(dx, dy);
        u->vx = u->vy = 0;
        if (len > 0.01f) {
            float step = len < s->speed ? len : s->speed;
            u->vx = dx / len * step; u->vy = dy / len * step;
            u->x += u->vx; u->y += u->vy;
            u->angle = atan2f(dy, dx);
        }
        if (u->reload > 0) { u->reload--; continue; }
        if (!target) continue;
        u->angle = atan2f(target->y - u->y, target->x - u->x);
        shoot(g, u->x, u->y, target->x, target->y, DUO_BULLET_SPEED, s->damage, -1, false, false);
        u->reload = s->reload;
    }
}
