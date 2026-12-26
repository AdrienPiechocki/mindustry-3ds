// Attack sectors: the enemy base, the units made by the player's factory. Included by combat.inc. GPL-3.0.
static int busy[MAX_FOES], busyCount;
static bool foeChanged = true;

#include "supply.inc"

void gameAddFoe(Game *g, int x, int y, int size, int type, int hp, int sprite) {
    foeChanged = true;
    int listed = supply.added++;
    if (g->foeCount >= MAX_FOES || size < 1 || !inside(g, x, y - size + 1) || !inside(g, x + size - 1, y)) return;
    fileOf[g->foeCount] = listed < MAX_FOES ? listed : MAX_FOES - 1;
    g->foes[g->foeCount] = (Foe){.x = x, .y = y, .size = size, .type = type, .sprite = sprite,
                                 .hp = hp * g->healthScale, .max = hp * g->healthScale, .angle = -1.5708f};
    Foe *added = &g->foes[g->foeCount];
    if (type == FOE_FACTORY) added->reload = -SECTORS[g->sector].factoryDelay;
    if (type == FOE_MEND) added->reload = g->foeCount % MEND_RELOAD;       // not all on the same tick
    if (type == FOE_SHIELD) added->angle = 0;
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

static void hurtFoe(Game *g, int i, float damage);
void gameHurtFoe(Game *g, int i, float damage) { if (i >= 0 && i < g->foeCount) hurtFoe(g, i, damage); }

static void foeMark(Game *g, int i, int value) {
    foeChanged = true;
    const Foe *f = &g->foes[i];
    for (int dy = 1 - f->size; dy <= 0; dy++)
        for (int dx = 0; dx < f->size; dx++) g->foeAt[(f->y + dy) * g->w + f->x + dx] = value;
}

static void hurtFoe(Game *g, int i, float damage) {
    g->foes[i].hp -= damage;
    if (g->foes[i].hp > 0) return;
    foeMark(g, i, 0);
    const Foe *f = &g->foes[i];
    sound(g, f->type == FOE_CORE ? SND_EXPLOSION_CORE : bySize(BLAST_SOUNDS, f->size), f->x, f->y);
    for (int k = 0; f->type == FOE_CORE && k < g->coreCount; k++)
        if (g->cores[k][0] == f->x + f->size * 0.5f && g->cores[k][1] == f->y + 1 - f->size * 0.5f) {
            g->cores[k][0] = g->cores[--g->coreCount][0];
            g->cores[k][1] = g->cores[g->coreCount][1];
            break;
        }
    supplyFell(i, g->foeCount - 1);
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
    if (forced) return false;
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
                if (!gameInArea(g, tx, ty) || !g->foeAt[ty * g->w + tx]) continue;
                float dx = tx + 0.5f - x, dy = ty + 0.5f - y;
                if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; cell = ty * g->w + tx; }
            }
        remembered[who] = cell;
        if (!cell) return false;
    }
    *at = (Unit){.x = cell % g->w + 0.5f, .y = cell / g->w + 0.5f, .hp = g->foes[g->foeAt[cell] - 1].hp};
    return true;
}

// Every enemy building within reach of a point, each once: found through the tiles.
static void blastFoes(Game *g, float x, float y, float radius, float damage) {
    if (!g->foeCount) return;
    int r = (int)radius + 1;
    for (int ty = (int)y - r; ty <= (int)y + r; ty++)
        for (int tx = (int)x - r; tx <= (int)x + r; tx++) {
            if (!inside(g, tx, ty) || !g->foeAt[ty * g->w + tx]) continue;
            int i = g->foeAt[ty * g->w + tx] - 1;
            const Foe *f = &g->foes[i];
            // counted on the tile of the building nearest to the blast
            int nx = (int)x < f->x ? f->x : (int)x > f->x + f->size - 1 ? f->x + f->size - 1 : (int)x;
            int ny = (int)y > f->y ? f->y : (int)y < f->y - f->size + 1 ? f->y - f->size + 1 : (int)y;
            if (tx == nx && ty == ny && foeDistance(f, x, y) <= radius) hurtFoe(g, i, damage);
        }
}

static void flameFoes(Game *g, float x, float y, float angle) {
    for (int i = g->foeCount - 1; i >= 0; i--) {
        const Foe *f = &g->foes[i];
        float fx = f->x + f->size * 0.5f, fy = f->y + 1 - f->size * 0.5f, d = hypotf(fx - x, fy - y);
        if (d <= SCORCH_RANGE && fabsf(remainderf(atan2f(fy - y, fx - x) - angle, 6.2831853f)) * d <= 0.8f)
            hurtFoe(g, i, SCORCH_DAMAGE);
    }
}

static void hitAlly(Game *g, float x, float y, float damage, int source) {
    for (int i = 0; i < g->allyCount; i++)
        if (hypotf(g->allies[i].x - x, g->allies[i].y - y) < 1.2f) {
            hurtUnit(&g->allies[i], damage);
            if (source) afflict(&g->allies[i], source - 1);
            return;
        }
}

#include "works.inc"

// Enemy turrets, fed by their belts and power lines (supply.inc).
// Each one remembers what it is turning towards, and looks again a few times a second.
typedef struct { int cell, age, target; float x, y; } TurretAim;
static TurretAim aims[MAX_FOES];

static void tickFoes(Game *g) {
    shieldCount = 0;
    supplyTick(g);
    tickMakers(g);
    static const Game *listed;
    if (foeChanged || listed != g) {
        busyCount = 0;
        for (int i = 0; i < g->foeCount; i++)
            if (g->foes[i].type >= FOE_TURRET || g->foes[i].type == FOE_MEND || g->foes[i].type == FOE_SHIELD
                || g->foes[i].type == FOE_REPAIR || g->foes[i].type == FOE_BIGREPAIR) busy[busyCount++] = i;
        foeChanged = false;
        listed = g;
    }
    for (int n = 0; n < busyCount; n++) {
        int i = busy[n];
        if (i >= g->foeCount) continue;
        Foe *f = &g->foes[i];
        if (gameFoeStarved(g, i) || !gameInArea(g, f->x, f->y)) {     // cut off or out of play: idle
            if (f->type == FOE_SHIELD) f->reload = 1;
            continue;
        }
        if (f->type == FOE_MEND) tickMend(g, f);
        else if (f->type == FOE_REPAIR || f->type == FOE_BIGREPAIR) tickRepair(g, f);
        else if (f->type == FOE_SHIELD) tickShield(g, i);
        if (f->type < FOE_TURRET) continue;
        if (f->reload > 0) f->reload--;
        const FoeTurret *t = &FOE_TURRETS[f->type - FOE_TURRET];
        float cx = f->x + f->size * 0.5f, cy = f->y + 1 - f->size * 0.5f;
        TurretAim *m = &aims[i];
        int cell = f->y * g->w + f->x + 1;
        if (m->cell != cell) *m = (TurretAim){.cell = cell, .target = -1, .age = i % 20};   // spread the searches
        if (m->age > 0) m->age--;
        else {
            m->target = pickTarget(g, cx, cy, t->range, t->air, t->ground, &m->x, &m->y);
            m->age = m->target == -1 ? 20 : 10;
        }
        if (m->target == -1) continue;
        if (!aim(&f->angle, atan2f(m->y - cy, m->x - cx), t) || f->reload) continue;
        float ax = m->x, ay = m->y;
        int target = m->target <= -3 ? -3 : m->target;
        if (t->ground) intercept(g, cx, cy, &ax, &ay, &target);
        if (t->spread > 0 && target < 0) {
            float away = hypotf(ax - cx, ay - cy), angle = atan2f(ay - cy, ax - cx) + scatterBy(g, t->spread);
            ax = cx + cosf(angle) * away; ay = cy + sinf(angle) * away;
        }
        shoot(g, cx, cy, ax, ay, t->speed, t->damage, target, true, f->type == FOE_TURRET + 2);     // 2: scorch
        f->reload = t->reload;
        sound(g, TURRET_SOUND[f->type - FOE_TURRET], cx, cy);
    }
}

static bool isAssembler(int kind) { return kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER; }

static bool standsOn(const Game *g, const Defense *d, const Unit *u);

static bool isReconstructor(int kind) {
    return kind == CELL_ADDITIVE || kind == CELL_MULTI || kind == CELL_EXPONENTIAL || kind == CELL_TETRATIVE
        || kind == CELL_TANKREFAB || kind == CELL_MECHREFAB || kind == CELL_SHIPREFAB || kind == CELL_PRIMEREFAB;
}

static bool planBelongs(int kind, int p) {
    int first = kind == CELL_ADDITIVE ? ADDITIVE_PLAN : kind == CELL_MULTI ? MULTIPLICATIVE_PLAN
              : kind == CELL_EXPONENTIAL ? EXPONENTIAL_PLAN : kind == CELL_TETRATIVE ? TETRATIVE_PLAN
              : kind == CELL_TANKREFAB ? TANKREFAB_PLAN : kind == CELL_MECHREFAB ? MECHREFAB_PLAN
              : kind == CELL_SHIPREFAB ? SHIPREFAB_PLAN : PRIMEREFAB_PLAN;
    int count = kind == CELL_ADDITIVE ? ADDITIVE_PLANS : kind == CELL_MULTI ? MULTIPLICATIVE_PLANS
              : kind == CELL_EXPONENTIAL ? EXPONENTIAL_PLANS : kind == CELL_TETRATIVE ? TETRATIVE_PLANS
              : kind == CELL_PRIMEREFAB ? PRIMEREFAB_PLANS : 1;
    return p >= first && p < first + count;
}

// Factories make units, reconstructors turn one of yours into a stronger one.
int factoryPlan(const Game *g, const Defense *d) {
    int kind = g->kind[d->y * g->w + d->x];
    if (kind == CELL_TANKASSEMBLER) return TANKASSEMBLER_PLAN + d->ammo % TANKASSEMBLER_PLANS;
    if (kind == CELL_SHIPASSEMBLER) return SHIPASSEMBLER_PLAN + d->ammo % SHIPASSEMBLER_PLANS;
    if (kind == CELL_MECHASSEMBLER) return MECHASSEMBLER_PLAN + d->ammo % MECHASSEMBLER_PLANS;
    if (factoryChoices(kind))                             // the one it was set to
        return (kind == CELL_FACTORY ? GROUND_PLAN : kind == CELL_AIR ? AIR_PLAN : kind == CELL_TANKFAB ? TANKFAB_PLAN : kind == CELL_SHIPFAB ? SHIPFAB_PLAN : kind == CELL_MECHFAB ? MECHFAB_PLAN : NAVAL_PLAN) + d->ammo % factoryChoices(kind);
    if (kind == CELL_TANKREFAB) return TANKREFAB_PLAN;
    if (kind == CELL_MECHREFAB) return MECHREFAB_PLAN;
    if (kind == CELL_SHIPREFAB) return SHIPREFAB_PLAN;
    if (kind == CELL_PRIMEREFAB) {                        // whichever of its three a unit is waiting for
        for (int p = PRIMEREFAB_PLAN; p < PRIMEREFAB_PLAN + PRIMEREFAB_PLANS; p++)
            for (int i = 0; i < g->allyCount; i++)
                if (g->allies[i].type == PLANS[p].from && standsOn(g, d, &g->allies[i])) return p;
        return PRIMEREFAB_PLAN;
    }
    int first = kind == CELL_ADDITIVE ? ADDITIVE_PLAN : kind == CELL_MULTI ? MULTIPLICATIVE_PLAN
              : kind == CELL_EXPONENTIAL ? EXPONENTIAL_PLAN : TETRATIVE_PLAN;
    int count = kind == CELL_ADDITIVE ? ADDITIVE_PLANS : kind == CELL_MULTI ? MULTIPLICATIVE_PLANS
              : kind == CELL_EXPONENTIAL ? EXPONENTIAL_PLANS : TETRATIVE_PLANS;
    for (int p = first; p < first + count; p++)           // the first upgrade a unit on it is waiting for
        for (int i = 0; i < g->allyCount; i++)
            if (g->allies[i].type == PLANS[p].from && standsOn(g, d, &g->allies[i])) return p;
    return first;
}

// Whether one of your units stands on a building, or just against it.
static bool standsOn(const Game *g, const Defense *d, const Unit *u) {
    int size = gameSize(g->kind[d->y * g->w + d->x] - 1);
    return u->x >= d->x - 0.6f && u->x <= d->x + size + 0.6f && u->y >= d->y + 1 - size - 0.6f && u->y <= d->y + 1.6f;
}

// The reconstructor built against a factory that takes what it makes, or NULL.
static const Defense *fedBy(const Game *g, const Defense *d, int type) {
    int size = gameSize(g->kind[d->y * g->w + d->x] - 1);
    for (int j = 0; j < 4 * size; j++) {
        int side = j / size, along = j % size;
        int x = side == 0 ? d->x + size : side == 2 ? d->x - 1 : d->x + along, y = side == 1 ? d->y + 1 : side == 3 ? d->y - size : d->y - along;
        if (!inside(g, x, y)) continue;
        int kind = g->kind[y * g->w + x];
        if (!kind || (!isReconstructor(kind) && !isAssembler(kind))) continue;
        const Defense *r = &g->defenses[g->index[y * g->w + x]];
        if (!gameReady(g, r->y * g->w + r->x)) continue;
        if (isAssembler(kind)) {
            int unit, units, wall, walls;
            gameAssembly(g, r, &unit, &units, &wall, &walls);
            if (unit == type && r->queue[0][0] < units) return r;
            continue;
        }
        for (int p = 0; p < PLAN_COUNT; p++)
            if (PLANS[p].from == type && planBelongs(kind, p)) return r;
    }
    return NULL;
}

static void removeAlly(Game *g, int i) {               // the last one takes the slot, with its order
    int last = --g->allyCount;
    for (int k = g->cargoCount - 1; k >= 0; k--) {       // what it carried is lost with it
        if (g->cargo[k].owner == i) g->cargo[k] = g->cargo[--g->cargoCount];
    }
    for (int k = 0; k < g->cargoCount; k++) if (g->cargo[k].owner == last) g->cargo[k].owner = i;
    g->allies[i] = g->allies[last];
    g->order[i] = g->order[last]; g->chosen[i] = g->chosen[last];
    g->orderX[i] = g->orderX[last]; g->orderY[i] = g->orderY[last];
    #define MOVED(a) do { g->a[i] = g->a[last]; g->a[last] = 0; } while (0)
    MOVED(allyId); MOVED(allyLogic); MOVED(allyFlag); MOVED(allyItem); MOVED(allyShoot); MOVED(allyAmount);
    MOVED(allyWork); MOVED(allyMine); MOVED(allyAimX); MOVED(allyAimY); MOVED(allyBuild); MOVED(allyWait);
    #undef MOVED
}

// An assembler builds from units and great walls, as in the game: the units are brought onto it (they go
// inside), the walls arrive as payloads. queue[0] counts what it holds of each.
static const struct { int unit, units, wall, walls; } ASSEMBLY[6] = {
    {UNIT_STELL, 4, TOOL_TUBIG, 10}, {UNIT_LOCUS, 6, TOOL_CABIG, 20}, {UNIT_ELUDE, 4, TOOL_BEBIG, 12},
    {UNIT_AVERT, 6, TOOL_CABIG, 20}, {UNIT_MERUI, 5, TOOL_TUBIG, 12}, {UNIT_CLEROI, 6, TOOL_CABIG, 20}};

void gameAssemblyOf(int plan, int *unit, int *units, int *wall, int *walls) {
    int a = plan - TANKASSEMBLER_PLAN;
    *unit = ASSEMBLY[a].unit; *units = ASSEMBLY[a].units; *wall = ASSEMBLY[a].wall; *walls = ASSEMBLY[a].walls;
}
void gameAssembly(const Game *g, const Defense *d, int *unit, int *units, int *wall, int *walls) {
    gameAssemblyOf(factoryPlan(g, d), unit, units, wall, walls);
}

static void tickFactories(Game *g) {
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x, kind = g->kind[cell];
        if (!isFactory(kind) || g->todo[cell] || g->off[cell]) continue;
        const UnitPlan *p = &PLANS[factoryPlan(g, d)];
        int alike = 0;
        for (int k = 0; k < g->allyCount; k++) alike += g->allies[k].type == p->to;
        if (alike >= UNIT_CAP * (g->coreLevel + 1)) continue;          // a bigger core holds more
        bool ready = d->angle > 0;
        for (int k = 0; k < 4; k++) if (!isAssembler(kind) && p->amount[k] && d->held[p->item[k]] < p->amount[k]) ready = false;
        if (isAssembler(kind)) {
            int unit, units, wall, walls;
            gameAssembly(g, d, &unit, &units, &wall, &walls);
            for (int k = g->allyCount - 1; k >= 0 && d->queue[0][0] < units; k--)
                if (g->allies[k].type == unit && standsOn(g, d, &g->allies[k])) { removeAlly(g, k); d->queue[0][0]++; }
            ready = ready && d->queue[0][0] >= units && d->queue[0][1] >= walls;
        }
        int size = gameSize(kind - 1);                  // the heaviest units take a module against it
        if (ready && (kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER) && d->ammo % 2) {
            bool module = false;
            for (int j = 0; j < 4 * size; j++) {
                int side = j / size, along = j % size;
                int x = side == 0 ? d->x + size : side == 2 ? d->x - 1 : d->x + along, y = side == 1 ? d->y + 1 : side == 3 ? d->y - size : d->y - along;
                module = module || (inside(g, x, y) && g->kind[y * g->w + x] == CELL_ASMMODULE && gameReady(g, y * g->w + x));
            }
            ready = module;
        }
        if (!ready) continue;
        int old = -1;
        if (p->from >= 0) {
            for (int k = 0; k < g->allyCount && old < 0; k++)          // it has to be brought there
                if (g->allies[k].type == p->from && standsOn(g, d, &g->allies[k])) old = k;
            if (old < 0) continue;
        } else if (g->allyCount >= MAX_ALLIES) continue;
        float use = p->liquid * d->angle;          // the big ones drink cryofluid, Erekir's hydrogen
        if (use > 0 && (g->fluid[cell] != factoryFluid(kind) || g->liquid[cell] < use)) continue;
        if (use > 0) g->liquid[cell] -= use;
        d->progress += d->angle * SECTORS[g->sector].unitSpeed;       // angle: share of the power
        if (d->progress < p->ticks) continue;
        d->progress = 0;
        if (isAssembler(kind)) d->queue[0][0] = d->queue[0][1] = 0;
        else for (int k = 0; k < 4; k++) if (p->amount[k]) d->held[p->item[k]] -= p->amount[k];
        Unit made = {.type = p->to, .hp = UNITS[p->to].hp, .angle = -1.5708f};
        made.x = d->x + gameSize(kind - 1) * 0.5f;
        made.y = d->y + 1 - gameSize(kind - 1) * 0.5f;
        if (old >= 0) {
            made.x = g->allies[old].x; made.y = g->allies[old].y; g->allies[old] = made;
            g->order[old] = ORDER_NONE;                        // done: it goes its way
        } else {
            int at = g->allyCount++;
            const Defense *next = fedBy(g, d, made.type);
            g->order[at] = g->chosen[at] = ORDER_NONE;
            if (next) {                                        // straight into it, and it waits there
                int across = gameSize(g->kind[next->y * g->w + next->x] - 1);
                made.x = next->x + across * 0.5f;
                made.y = next->y + 1 - across * 0.5f;
                g->order[at] = ORDER_MOVE;
                g->orderX[at] = made.x; g->orderY[at] = made.y;
            }
            g->allies[at] = made;
        }
        sound(g, SND_UNIT_CREATE, made.x, made.y);
        g->allyDirty = true;
    }
}

#include "allies.inc"

static void tickAllies(Game *g) {
    for (int i = 0; i < g->allyCount; i++) {
        Unit *u = &g->allies[i];
        const UnitStats *s = &UNITS[u->type];
        if (u->hp <= 0) {
            sound(g, UNIT_DEATH[u->type], u->x, u->y);
            removeAlly(g, i);
            i--;
            continue;
        }
        // what to shoot: an enemy unit first, else a building
        Unit building, *target = NULL;
        float best = s->range;
        for (int k = 0; k < g->unitCount; k++) {
            float d = hypotf(g->units[k].x - u->x, g->units[k].y - u->y);
            if (d < best) { best = d; target = &g->units[k]; }
        }
        if (!target && nearestFoe(g, MAX_DEFENSES + 1 + i, u->x, u->y, s->range, &building)) target = &building;
        if (g->allyShoot[i]) {                                // under logic: it fires only as told
            Unit aimed = {.x = g->allyAimX[i], .y = g->allyAimY[i], .hp = 1};
            target = NULL;
            best = hypotf(aimed.x - u->x, aimed.y - u->y);
            if (g->allyShoot[i] == 2 && best <= s->range) { building = aimed; target = &building; }
        }
        int order = g->order[i];
        float ox = g->orderX[i], oy = g->orderY[i], away = order ? hypotf(ox - u->x, oy - u->y) : 0;
        if (order == ORDER_ATTACK) {                          // what was pointed at comes first
            Unit there;
            bool left = false;
            if (inside(g, (int)ox, (int)oy) && g->foeAt[(int)oy * g->w + (int)ox]) {
                left = true;
                if (away <= s->range) {
                    there = (Unit){.x = ox, .y = oy, .hp = 1};
                    building = there;
                    target = &building;
                    best = away;
                }
            }
            for (int k = 0; !left && k < g->unitCount; k++) {      // follow an enemy unit as it moves
                float d = hypotf(g->units[k].x - ox, g->units[k].y - oy);
                if (d < 3) { g->orderX[i] = g->units[k].x; g->orderY[i] = g->units[k].y; left = true; }
            }
            if (!left) g->order[i] = order = ORDER_MOVE;
        }
        if (u->type == UNIT_MONO && !order && !g->allyLogic[i]) { mineAway(g, u); continue; }
        if (helps(u->type) && !order && !g->allyLogic[i] && assist(g, u, target != NULL)) continue;
        // told where to go, or marching until something is in reach and then closing in a little
        bool move = order == ORDER_MOVE ? away > (g->allyCount > 8 ? 3 : 1.5f)
                  : order == ORDER_ATTACK ? !target || away > s->range * 0.8f : !target || best > s->range * 0.7f;
        int cx = (int)u->x, cy = (int)u->y;
        float tx = u->x, ty = u->y;
        bool direct = u->aloft || unitFlies(u->type) || unitHovers(u->type) || unitLegs(u->type);   // no need for a path on the ground
        if (move && order) {
            tx = ox; ty = oy;
            // walkers follow the way to the last ground order; an older one is made straight for
            if (!direct && !unitSails(u->type) && g->fieldKnown && g->fieldCell == (int)oy * g->w + (int)ox && inside(g, cx, cy)) {
                uint16_t low = g->orderDist[cy * g->w + cx];
                int bx = cx, by = cy;
                for (int d = 0; d < 4; d++) {
                    int x = cx + DX[d], y = cy + DY[d];
                    if (inside(g, x, y) && g->orderDist[y * g->w + x] < low) { low = g->orderDist[y * g->w + x]; bx = x; by = y; }
                }
                if ((bx != cx || by != cy) && !g->foeAt[by * g->w + bx]) { tx = bx + 0.5f; ty = by + 0.5f; }
                else if (away > 2) { tx = u->x; ty = u->y; }
            }
        } else if (move && direct) {           // straight to the nearest enemy core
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
        if (unitSails(u->type) && move && inside(g, cx, cy)) {
            const uint16_t *way = shipWay(g, order, order ? ox : u->x, order ? oy : u->y);
            uint16_t low = way ? way[cy * g->w + cx] : 0xffff;
            int bx = cx, by = cy;
            for (int d = 0; way && d < 4; d++) {
                int x = cx + DX[d], y = cy + DY[d];
                if (inside(g, x, y) && way[y * g->w + x] < low) { low = way[y * g->w + x]; bx = x; by = y; }
            }
            if (bx != cx || by != cy) { tx = bx + 0.5f; ty = by + 0.5f; }          // follow the channel
            else if (!order && target) { tx = target->x; ty = target->y; }
        }
        steer(g, u, tx, ty);
        if (u->aloft) continue;                              // boosting units cannot shoot
        if (u->reload > 0) { u->reload--; continue; }
        if (!target || s->damage <= 0) continue;
        u->angle = atan2f(target->y - u->y, target->x - u->x);
        unitShot(g, u, target->x, target->y, s->damage, -1, false);
        u->reload = (int)(s->reload / unitReloadMul(u));
        sound(g, UNIT_SHOT[u->type], u->x, u->y);
    }
}
