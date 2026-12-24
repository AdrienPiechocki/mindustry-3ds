// Attack sectors: the enemy base, the units made by the player's factory. Included by combat.inc. GPL-3.0.
void gameAddFoe(Game *g, int x, int y, int size, int type, int hp, int sprite) {
    if (g->foeCount >= MAX_FOES || size < 1 || !inside(g, x, y - size + 1) || !inside(g, x + size - 1, y)) return;
    g->foes[g->foeCount] = (Foe){.x = x, .y = y, .size = size, .type = type, .sprite = sprite,
                                 .hp = hp, .max = hp, .angle = -1.5708f};
    g->foeCount++;
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++) g->foeAt[(y + dy) * g->w + x + dx] = g->foeCount;
    if (type == FOE_CORE && g->coreCount < MAX_CORES) {
        g->cores[g->coreCount][0] = x + size * 0.5f;
        g->cores[g->coreCount++][1] = y + 1 - size * 0.5f;
        g->hadCores = true;
        for (int p = 0; p < g->spawnCount; p++)
            if (g->foeAt[g->spawn[p][1] * g->w + g->spawn[p][0]] == g->foeCount) g->coreSpawns |= 1u << p;
    }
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
    const Foe *f = &g->foes[i];
    for (int k = 0; f->type == FOE_CORE && k < g->coreCount; k++)
        if (g->cores[k][0] == f->x + f->size * 0.5f && g->cores[k][1] == f->y + 1 - f->size * 0.5f) {
            g->cores[k][0] = g->cores[--g->coreCount][0];
            g->cores[k][1] = g->cores[g->coreCount][1];
            break;
        }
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

// The nearest enemy building within range, described as a unit standing still on that tile.
// Looking through the tiles around costs time, so each shooter remembers its last one.
#define SHOOTERS (MAX_DEFENSES + 1 + MAX_ALLIES)
static int remembered[SHOOTERS];
static uint8_t lookIn[SHOOTERS];

static bool nearestFoe(const Game *g, int who, float x, float y, float range, Unit *at) {
    if (!g->foeCount) return false;
    int cell = remembered[who];
    bool known = cell > 0 && cell < g->w * g->h && g->foeAt[cell]
              && hypotf(cell % g->w + 0.5f - x, cell / g->w + 0.5f - y) < range;
    if (!known) {
        if (lookIn[who]) { lookIn[who]--; return false; }
        lookIn[who] = 15;
        float best = range * range;
        cell = 0;
        int r = (int)range + 1;
        for (int ty = (int)y - r; ty <= (int)y + r; ty++)
            for (int tx = (int)x - r; tx <= (int)x + r; tx++) {
                if (!inside(g, tx, ty) || !g->foeAt[ty * g->w + tx]) continue;
                float dx = tx + 0.5f - x, dy = ty + 0.5f - y;
                if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; cell = ty * g->w + tx; }
            }
        remembered[who] = cell;
        if (!cell) return false;
    }
    *at = (Unit){.x = cell % g->w + 0.5f, .y = cell / g->w + 0.5f, .hp = g->foes[g->foeAt[cell] - 1].hp};
    return true;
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
        if (f->type < FOE_TURRET) continue;
        if (f->reload > 0) { f->reload--; continue; }
        const FoeTurret *t = &FOE_TURRETS[f->type - FOE_TURRET];
        float cx = f->x + f->size * 0.5f, cy = f->y + 1 - f->size * 0.5f;
        float range = t->range;
        bool air = t->air, ground = t->ground;
        float best = range, ax = 0, ay = 0;
        int target = -1;
        if (air && !g->drone.respawn) {
            float d = hypotf(g->drone.x - cx, g->drone.y - cy);
            if (d < best) { best = d; target = -2; ax = g->drone.x; ay = g->drone.y; }
        }
        for (int a = 0; a < g->allyCount; a++) {
            if (unitFlies(g->allies[a].type) ? !air : !ground) continue;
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
        shoot(g, cx, cy, ax, ay, t->speed, t->damage, target, true, f->type == FOE_TURRET + 2);     // 2: scorch
        f->reload = t->reload;
    }
}

// Factories make units, reconstructors turn one of yours into a stronger one.
int factoryPlan(const Game *g, const Defense *d) {
    int kind = g->kind[d->y * g->w + d->x];
    if (kind == CELL_FACTORY) return 0;
    if (kind == CELL_AIR) return 1;
    int first = kind == CELL_ADDITIVE ? 2 : 4;           // ground line, else the air one if only that is waiting
    for (int i = 0; i < g->allyCount; i++)
        if (g->allies[i].type == PLANS[first].from) return first;
    for (int i = 0; i < g->allyCount; i++)
        if (g->allies[i].type == PLANS[first + 1].from) return first + 1;
    return first;
}

static void tickFactories(Game *g) {
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x, kind = g->kind[cell];
        if (!isFactory(kind) || g->todo[cell]) continue;
        const UnitPlan *p = &PLANS[factoryPlan(g, d)];
        if (d->ammo < p->amount[0] || d->from < p->amount[1] || d->next < p->amount[2]) continue;
        int old = -1;
        if (p->from >= 0) {
            for (int k = 0; k < g->allyCount && old < 0; k++)
                if (g->allies[k].type == p->from) old = k;
            if (old < 0) continue;
        } else if (g->allyCount >= MAX_ALLIES) continue;
        d->progress += d->angle * SECTORS[g->sector].unitSpeed;       // angle: share of the power
        if (d->progress < p->ticks) continue;
        d->progress = 0;
        d->ammo -= p->amount[0];
        d->from -= p->amount[1];
        d->next -= p->amount[2];
        Unit made = {.type = p->to, .hp = UNITS[p->to].hp, .angle = -1.5708f};
        made.x = d->x + gameSize(kind - 1) * 0.5f;
        made.y = d->y + 1 - gameSize(kind - 1) * 0.5f;
        if (old >= 0) { made.x = g->allies[old].x; made.y = g->allies[old].y; g->allies[old] = made; }
        else g->allies[g->allyCount++] = made;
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
    for (int i = 0; i < g->allyCount; i++) {
        Unit *u = &g->allies[i];
        const UnitStats *s = &UNITS[u->type];
        if (u->hp <= 0) { *u = g->allies[--g->allyCount]; i--; continue; }
        // what to shoot: an enemy unit first, else a building
        Unit building, *target = NULL;
        float best = s->range;
        for (int k = 0; k < g->unitCount; k++) {
            float d = hypotf(g->units[k].x - u->x, g->units[k].y - u->y);
            if (d < best) { best = d; target = &g->units[k]; }
        }
        if (!target && nearestFoe(g, MAX_DEFENSES + 1 + i, u->x, u->y, s->range, &building)) target = &building;
        // march until something is in reach, then close in a little
        bool move = !target || best > s->range * 0.7f;
        int cx = (int)u->x, cy = (int)u->y;
        float tx = u->x, ty = u->y;
        if (move && unitFlies(u->type)) {                // straight to the nearest enemy core
            float nearest = 1e9f;
            for (int c = 0; c < g->coreCount; c++) {
                float d = hypotf(g->cores[c][0] - u->x, g->cores[c][1] - u->y);
                if (d < nearest) { nearest = d; tx = g->cores[c][0]; ty = g->cores[c][1]; }
            }
        } else if (move && inside(g, cx, cy)) {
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
        shoot(g, u->x, u->y, target->x, target->y, s->shot, s->damage, -1, false, false);
        u->reload = s->reload;
    }
}
