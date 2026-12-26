// Waves, enemy units, turrets and bullets. Included by game.c. GPL-3.0.
// Unit, turret and wave values come from Mindustry (groundZero.msav rules).
typedef struct { float hp, speed, armor, range, damage; int reload; float shot; int flags; } UnitStats;   // flags: 1 flies, 2 sails, 4 cannot hit flyers, 8 legs, 16 hovers
static const UnitStats UNITS[UNIT_TYPES] = { UNIT_STATS_TABLE };
static const uint8_t UNIT_SHOT[UNIT_TYPES] = UNIT_SHOTS, UNIT_DEATH[UNIT_TYPES] = UNIT_DEATHS,
                     TURRET_SOUND[] = TURRET_SOUNDS;

bool unitFlies(int type) { return UNITS[type].flags & 1; }
static bool unitSails(int type) { return UNITS[type].flags & 2; }
static bool unitHovers(int type) { return UNITS[type].flags & 16; }
// Hovering units cross liquids, slag included; only walls stop them.
#define HOVERABLE(tile) (!((tile) & 0x80) || ((tile) & 0x60))
static bool unitAimsAir(int type) { return !(UNITS[type].flags & 4); }
static bool unitLegs(int type) { return UNITS[type].flags & 8; }

// What the status of a wave does to its units.
typedef struct { float health, speed, damage, reload; } Effect;
static const Effect EFFECTS[] = {
    {1, 1, 1, 1}, {1.5f, 1, 1.3f, 1}, {1, 1.6f, 1, 1}, {1, 0.4f, 1, 1}, {0.95f, 1.15f, 1.4f, 1}, {1, 1.15f, 1.15f, 1.25f}};
float unitHealth(int type, int effect) { return UNITS[type].hp * EFFECTS[effect].health; }
bool isTurret(int kind) {
    return kind == CELL_DUO || kind == CELL_SCATTER || kind == CELL_SCORCH || kind == CELL_HAIL || kind == CELL_SALVO
        || kind == CELL_ARC || kind == CELL_LANCER || kind == CELL_RIPPLE || kind == CELL_FUSE
        || (kind >= CELL_WAVE && kind <= CELL_FORESHADOW)
        || kind == CELL_BREACH || kind == CELL_DIFFUSE || erTurret(kind);
}

static float maxHealth(int kind) {
    return BLOCKS[toolOf(kind)].health;
}

void gameAddSpawn(Game *g, int x, int y) {
    if (g->spawnCount >= MAX_SPAWNS) return;
    g->spawn[g->spawnCount][0] = x;
    g->spawn[g->spawnCount++][1] = y;
}

void gameSetSpawn(Game *g, int x, int y) { g->spawnCount = 0; gameAddSpawn(g, x, y); }

void gameSetSector(Game *g, int sector) {
    g->sector = sector;
    g->waveTimer = SECTORS[sector].firstWaveTicks;
    g->lastWave = SECTORS[sector].lastWave;
    g->inventory[ITEM_COPPER] = SECTORS[sector].copper;
    if (SECTORS[sector].planet) {                        // Erekir: a bastion, and beryllium to start with
        g->inventory[ITEM_COPPER] = 0;
        g->inventory[ITEM_BERYLLIUM] = 300;
        g->inventory[ITEM_GRAPHITE] = 120;
        g->coreHealth = BASTION_HEALTH;
        g->coreTop = g->coreY - 2; g->coreSize = 4;
    }
    resetWeather(g);
}

// Where a unit of this kind appears for spawn point p: ships on water, walkers on dry land.
// A spawn in deep water sends its walkers to the nearest shore, unless the map has a dry spawn.
static bool spawnPlace(const Game *g, int sx, int sy, bool single, int type, float *x, float *y) {
    int cell = sy * g->w + sx;
    *x = sx + 0.5f;
    *y = sy + 0.5f;
    if (unitFlies(type)) return true;
    bool want = unitSails(type), good = want ? SAILABLE(g->tiles[cell]) : !(g->tiles[cell] & 0x80);
    if (good) return true;
    for (int q = 0; !single && q < g->spawnCount; q++) {  // another point suits it: leave this one out
        int other = g->spawn[q][1] * g->w + g->spawn[q][0];
        if (want ? SAILABLE(g->tiles[other]) : !(g->tiles[other] & 0x80)) return false;
    }
    for (int r = 1; r < 60; r++)
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx += (dy == -r || dy == r) ? 1 : 2 * r) {
                if (!inside(g, sx + dx, sy + dy)) continue;
                int t = g->tiles[(sy + dy) * g->w + sx + dx];
                if (want ? !SAILABLE(t) : (t & 0x80)) continue;
                *x = sx + dx + 0.5f;
                *y = sy + dy + 0.5f;
                return true;
            }
    return true;                                         // a ship on a dry map moves like anything else
}

void gameSetDifficulty(Game *g, int level) {
    static const float HEALTH[5] = {0.5f, 1, 1, 1.25f, 1.5f}, SPAWN[5] = {0.5f, 0.75f, 1, 1.5f, 2},
                       WAIT[5] = {2, 1.5f, 1, 0.8f, 0.6f};
    level = level < 0 || level > 4 ? 2 : level;
    g->healthScale = HEALTH[level];
    g->spawnScale = SPAWN[level];
    g->waveScale = WAIT[level];
}

static void hurtFoe(Game *g, int i, float damage);
static void blastFoes(Game *g, float x, float y, float radius, float damage);
#define MEND_RELOAD 250
static void spawnAt(Game *g, int sx, int sy, bool single, const SpawnGroup *s, int n, float shield) {
    float x, y;
    if (!spawnPlace(g, sx, sy, single, s->type, &x, &y)) return;
    for (int i = 0; i < n && g->unitCount < MAX_UNITS; i++) {
        float spread = (g->unitCount % 5) - 2;
        g->units[g->unitCount++] = (Unit){.type = s->type, .effect = s->effect,
            .hp = (UNITS[s->type].hp + shield) * EFFECTS[s->effect].health * g->healthScale,
            .x = x + spread * 0.6f, .y = y, .angle = 1.5708f};
    }
}

// As in the game, every spawn point receives the whole group, unless the group names one.
static void spawnGroup(Game *g, const SpawnGroup *s, int n, float shield) {
    int only = s->sx < 0 ? -1 : s->sx, onlyY = g->h - 1 - s->sy;
    bool found = false;
    for (int p = 0; p < g->spawnCount; p++) {
        if (only >= 0 && (g->spawn[p][0] != only || g->spawn[p][1] != onlyY)) continue;
        found = true;
        // a destroyed enemy core sends nothing more, unless the enemy is coming back
        if (!g->invaded && (g->coreSpawns >> p & 1) && !g->foeAt[g->spawn[p][1] * g->w + g->spawn[p][0]]) continue;
        spawnAt(g, g->spawn[p][0], g->spawn[p][1], only >= 0, s, n, shield);
    }
    // the named point may be an enemy core, which only sends this group while it stands
    for (int i = 0; only >= 0 && !found && i < g->coreCount; i++)
        if (fabsf(g->cores[i][0] - only - 0.5f) <= 1 && fabsf(g->cores[i][1] - onlyY - 0.5f) <= 1) {
            spawnAt(g, only, onlyY, true, s, n, shield);
            break;
        }
}

void gameCallWave(Game *g) {
    const Sector *sector = &SECTORS[g->sector];
    if (g->state != STATE_PLAYING || g->wave >= g->lastWave) return;
    if (!sector->timed && !g->invaded) return;           // nothing comes on a clock there
    int before = g->unitCount;
    for (int k = 0; k < sector->groups; k++) {
        const SpawnGroup *s = &sector->group[k];
        if (g->wave < s->begin || g->wave > s->end || (g->wave - s->begin) % s->spacing) continue;
        int n = s->amount + (int)(((g->wave - s->begin) / s->spacing) / s->scaling);
        if (n > s->max) n = s->max;
        if (n > 0) {                             // difficulty; Guardians are rounded down
            n = (int)(n * g->spawnScale + (s->effect == STATUS_BOSS ? 0 : 0.5f));
            if (n < 1) n = 1;
        }
        float shield = s->shields + s->shieldScaling * (g->wave - s->begin);    // extra health
        spawnGroup(g, s, n, shield < 0 ? 0 : shield);
    }
    // an invasion never sends an empty wave
    if (g->invaded && g->unitCount == before) {
        SpawnGroup extra = {.type = UNIT_DAGGER, .sx = -1};
        spawnGroup(g, &extra, 2 + g->wave / 8, g->wave);
    }
    sound(g, SND_WAVE_SPAWN, -1, -1);
    g->wave++;
    g->waveTimer = sector->waveTicks * g->waveScale;
}

void gameInvade(Game *g, int waves) {
    while (g->foeCount) hurtFoe(g, g->foeCount - 1, 1e9f);     // what was left of the enemy base
    g->state = STATE_PLAYING;
    g->invaded = true;
    g->lastWave = g->wave + waves;
    g->waveTimer = 2 * 60 * 60 * g->waveScale;                  // time to get ready
    g->unitCount = g->bulletCount = g->heardCount = 0;
    g->tutorial = 0;
    gameRefreshArea(g);
}

// ---- path to the core: Dijkstra, player buildings cost more than open ground
#define HEAP_SIZE (1 << 16)          // every step costs the same: only the front of the search waits here
static uint64_t heapKey[HEAP_SIZE];
static int heapSize;
static void heapPush(uint32_t cost, int cell) {
    uint64_t key = (uint64_t)cost << 32 | (uint32_t)cell;
    if (heapSize >= HEAP_SIZE) return;
    int i = heapSize++;
    while (i && heapKey[(i - 1) / 2] > key) { heapKey[i] = heapKey[(i - 1) / 2]; i = (i - 1) / 2; }
    heapKey[i] = key;
}
static uint64_t heapPop(void) {
    uint64_t top = heapKey[0], last = heapKey[--heapSize];
    int i = 0;
    for (;;) {
        int k = 2 * i + 1;
        if (k >= heapSize) break;
        if (k + 1 < heapSize && heapKey[k + 1] < heapKey[k]) k++;
        if (heapKey[k] >= last) break;
        heapKey[i] = heapKey[k]; i = k;
    }
    heapKey[i] = last;
    return top;
}

// Ships only move on water, towards the water closest to the core.
static void findWaterPaths(Game *g) {
    memset(g->waterDist, 0xff, sizeof g->waterDist[0] * g->w * g->h);
    heapSize = 0;
    float best = 1e9f;
    for (int y = 0; y < g->h; y++)
        for (int x = 0; x < g->w; x++) {
            if (!SAILABLE(g->tiles[y * g->w + x])) continue;
            float d = hypotf(x - g->coreX, y - g->coreY);
            if (d < best) best = d;
        }
    for (int y = 0; y < g->h; y++)
        for (int x = 0; x < g->w; x++)
            if (SAILABLE(g->tiles[y * g->w + x]) && hypotf(x - g->coreX, y - g->coreY) <= best + 8) {
                g->waterDist[y * g->w + x] = 0;
                heapPush(0, y * g->w + x);
            }
    while (heapSize) {
        uint64_t key = heapPop();
        uint32_t cost = key >> 32;
        int cell = (uint32_t)key;
        if (cost > g->waterDist[cell]) continue;
        for (int d = 0; d < 4; d++) {
            int x = cell % g->w + DX[d], y = cell / g->w + DY[d];
            if (!inside(g, x, y) || !SAILABLE(g->tiles[y * g->w + x])) continue;
            int n = y * g->w + x;
            if (cost + 1 < g->waterDist[n]) { g->waterDist[n] = cost + 1; heapPush(cost + 1, n); }
        }
    }
}

// Transport lines lie under the bullets and can be walked over.
// As in the game: a unit in reach first, else the building of highest priority, the closest of those.
// Returns a cell, -1 for nothing, -2 for the drone, -3 - n for one of your units.
static int pickTarget(const Game *g, float x, float y, float range, bool air, bool ground, float *ax, float *ay) {
    float best = range;
    int target = -1;
    if (air && !g->drone.respawn) {
        float d = hypotf(g->drone.x - x, g->drone.y - y);
        if (d < best) { best = d; target = -2; *ax = g->drone.x; *ay = g->drone.y; }
    }
    for (int i = 0; i < g->allyCount; i++) {
        if (unitFlies(g->allies[i].type) || g->allies[i].aloft ? !air : !ground) continue;
        float d = hypotf(g->allies[i].x - x, g->allies[i].y - y);
        if (d < best) { best = d; target = -3 - i; *ax = g->allies[i].x; *ay = g->allies[i].y; }
    }
    if (target != -1 || !ground) return target;
    int priority = -100;
    float core = hypotf(g->coreX + 0.5f - x, g->coreY + 0.5f - y) - 1.5f;
    if (core <= range) {                                  // nothing is above the core
        *ax = g->coreX + 0.5f; *ay = g->coreY + 0.5f;
        return g->coreY * g->w + g->coreX;
    }
    #define CONSIDER(bx, by, kind) do { float d = hypotf((bx) + 0.5f - x, (by) + 0.5f - y); \
        if (d < range && (kind) != CELL_MINE) { int p = BLOCKS[toolOf(kind)].priority; \
            if (p > priority || (p == priority && d < best)) { priority = p; best = d; \
                target = (by) * g->w + (bx); *ax = (bx) + 0.5f; *ay = (by) + 0.5f; } } } while (0)
    for (int i = 0; i < g->defenseCount; i++)
        CONSIDER(g->defenses[i].x, g->defenses[i].y, g->kind[g->defenses[i].y * g->w + g->defenses[i].x]);
    for (int i = 0; i < g->drillCount; i++) CONSIDER(g->drills[i].x, g->drills[i].y, g->drills[i].tool + 1);
    for (int i = 0; i < g->conveyorCount; i++)
        CONSIDER(g->conveyors[i].x, g->conveyors[i].y, g->kind[g->conveyors[i].y * g->w + g->conveyors[i].x]);
    #undef CONSIDER
    return target;
}

// An enemy shot stops at the first of your walls or machines on its way.
static void intercept(const Game *g, float x, float y, float *ax, float *ay, int *target) {
    float dx = *ax - x, dy = *ay - y, len = hypotf(dx, dy);
    for (float t = 0.5f; t < len; t += 0.5f) {
        int cx = (int)(x + dx / len * t), cy = (int)(y + dy / len * t);
        if (!inside(g, cx, cy)) return;
        int cell = cy * g->w + cx;
        if (!isCore(g, cx, cy) && !solidAt(g, cell)) continue;
        *target = isCore(g, cx, cy) ? g->coreY * g->w + g->coreX : anchor(g, cell);
        *ax = cx + 0.5f; *ay = cy + 0.5f;
        return;
    }
}

// Turrets turn at their own speed and fire once the target is in their cone.
static bool aim(float *angle, float want, const FoeTurret *t) {
    float off = remainderf(want - *angle, 6.2831853f);
    if (fabsf(off) <= t->rotate) *angle = want;
    else *angle += off > 0 ? t->rotate : -t->rotate;
    return fabsf(remainderf(want - *angle, 6.2831853f)) <= t->cone;
}

// A random number between -range and range.
static float scatterBy(Game *g, float range) {
    g->seed = g->seed * 1103515245u + 12345u;
    return ((int)(g->seed >> 16 & 1023) - 512) / 512.0f * range;
}

static void shoot(Game *g, float x, float y, float tx, float ty, float speed, float damage,
                  int target, bool enemy, bool flame) {
    if (g->bulletCount >= MAX_BULLETS) return;
    float dx = tx - x, dy = ty - y, len = hypotf(dx, dy);
    if (len < 0.01f) len = 0.01f;
    int ttl = enemy ? (int)(len / speed) + 1 : (int)(DUO_RANGE / speed);
    g->bullets[g->bulletCount++] = (Bullet){x, y, dx / len * speed, dy / len * speed, damage, ttl,
                                            target, enemy, flame, 0, 0, 0, 0, 0, 0, 0};
}

static void hurtBuilding(Game *g, int cell, float damage) {
    int x = cell % g->w, y = cell / g->w;
    if (isCore(g, x, y)) {
        g->coreHealth -= damage;
        if (g->coreHealth <= 0) { g->coreHealth = 0; g->state = STATE_LOST; sound(g, SND_EXPLOSION_CORE, -1, -1); }
    } else if (g->kind[cell] != CELL_EMPTY) {
        int a = anchor(g, cell);
        g->damage[a] += damage;
        if (g->damage[a] >= maxHealth(g->kind[cell])) erase(g, cell, false);
    }
}

#define BLAST_RADIUS 5.5f
static void hurtUnit(Unit *u, float damage);
static void explode(Game *g, float x, float y) {
    float damage = UNITS[UNIT_CRAWLER].damage;
    if (!g->drone.respawn && hypotf(g->drone.x - x, g->drone.y - y) < BLAST_RADIUS) {
        g->drone.hp -= damage;
        if (g->drone.hp <= 0) { g->drone.respawn = 180; g->drone.carried = 0; }
    }
    if (hypotf(g->coreX + 0.5f - x, g->coreY + 0.5f - y) < BLAST_RADIUS + 1.5f)
        hurtBuilding(g, g->coreY * g->w + g->coreX, damage);
    for (int i = 0; i < g->allyCount; i++)
        if (hypotf(g->allies[i].x - x, g->allies[i].y - y) < BLAST_RADIUS) hurtUnit(&g->allies[i], damage);
    for (int dy = -6; dy <= 6; dy++)
        for (int dx = -6; dx <= 6; dx++) {
            int cx = (int)x + dx, cy = (int)y + dy;
            if (!inside(g, cx, cy) || isCore(g, cx, cy) || hypotf(cx + 0.5f - x, cy + 0.5f - y) > BLAST_RADIUS) continue;
            int cell = cy * g->w + cx;
            // a large building is only hit once, on its anchor tile
            if (g->kind[cell] != CELL_EMPTY && anchor(g, cell) == cell) hurtBuilding(g, cell, damage);
        }
}

// Crawlers go out with a bang.
static void unitDied(Game *g, const Unit *u) {
    sound(g, u->type == UNIT_CRAWLER ? SND_EXPLOSION_CRAWLER : UNIT_DEATH[u->type], u->x, u->y);
    if (u->type == UNIT_CRAWLER) explode(g, u->x, u->y);
}

// Buildings that some flyers go for, listed once a tick.
static int generators[MAX_DEFENSES], factories[MAX_DEFENSES], generatorCount, factoryCount;
static void listFlyerGoals(const Game *g) {
    generatorCount = factoryCount = 0;
    for (int i = 0; i < g->defenseCount; i++) {
        int cell = g->defenses[i].y * g->w + g->defenses[i].x, kind = g->kind[cell];
        if (kind == CELL_GENERATOR || kind == CELL_STEAM) generators[generatorCount++] = cell;
        if (kind == CELL_PRESS || kind == CELL_KILN || kind == CELL_SMELTER) factories[factoryCount++] = cell;
    }
}

static void soak(Game *g, const Unit *u, int fluid);
static float unitSpeedMul(const Unit *u);
static float unitReloadMul(const Unit *u);
static void unitShot(Game *g, Unit *u, float tx, float ty, float damage, int target, bool enemy);
static void removeUnit(Game *g, int i);

static void tickUnit(Game *g, Unit *u) {
    const UnitStats *s = &UNITS[u->type];
    const Effect *e = &EFFECTS[u->effect];
    float tx = g->coreX + 0.5f, ty = g->coreY + 0.5f;
    bool move = true;
    int cx = (int)u->x, cy = (int)u->y;
    uint16_t *wet = &g->soak[u - g->units];
    if (!unitFlies(u->type))                                 // walking through a puddle
        for (int i = 0; i < MAX_PUDDLES; i++)
            if (g->puddles[i].ticks && g->puddles[i].cell == cy * g->w + cx) soak(g, u, g->puddles[i].fluid);
    if (*wet) {
        if (*wet >> 8 == FLUID_SLAG) u->hp -= 0.3f;          // melting
        if (!(--*wet & 0xff)) *wet = 0;
    }
    if (u->effect == STATUS_OVERDRIVE && u->hp < unitHealth(u->type, u->effect) * g->healthScale) u->hp += 0.01f;
    bool sails = unitSails(u->type) && inside(g, cx, cy) && SAILABLE(g->tiles[cy * g->w + cx]);
    if (unitFlies(u->type)) {
        // Flares hunt generators first, Horizons factories
        const int *goal = u->type == UNIT_FLARE ? generators : factories;
        int goals = u->type == UNIT_FLARE ? generatorCount : u->type == UNIT_HORIZON ? factoryCount : 0;
        float near = 1e9f;
        for (int i = 0; i < goals; i++) {
            float x = goal[i] % g->w + 0.5f, y = goal[i] / g->w + 0.5f, d = hypotf(x - u->x, y - u->y);
            if (d < near) { near = d; tx = x; ty = y; }
        }
        move = hypotf(tx - u->x, ty - u->y) > (u->type == UNIT_HORIZON || u->type == UNIT_QUAD ? 1.0f : 7.0f);
    } else {
        bool legs = unitLegs(u->type);
        const uint32_t *way = sails ? g->waterDist : legs && g->legKnown ? g->legDist : g->dist;
        if (inside(g, cx, cy)) {
            uint32_t best = way[cy * g->w + cx];
            int bx = cx, by = cy;
            for (int d = 0; d < 4; d++) {
                int x = cx + DX[d], y = cy + DY[d];
                if (inside(g, x, y) && way[y * g->w + x] < best) { best = way[y * g->w + x]; bx = x; by = y; }
            }
            if (best != NO_PATH) { tx = bx + 0.5f; ty = by + 0.5f; }
            else if (g->pathKnown && !sails) {           // no way at all on this map: it still comes
                float away = hypotf(tx - u->x, ty - u->y);
                if (away > 1) { bx = (int)(u->x + (tx - u->x) / away); by = (int)(u->y + (ty - u->y) / away); }
            }
            if (inside(g, bx, by) && (g->tiles[by * g->w + bx] & 0xe0) == 0xa0 && !unitHovers(u->type) && !legs) move = false;
            // blocked by a building (legs step over them): shoot it
            if (inside(g, bx, by) && (isCore(g, bx, by) || (!legs && solidAt(g, by * g->w + bx)))) move = false;
        }
    }
    u->vx = u->vy = 0;
    if (move) {
        float dx = tx - u->x, dy = ty - u->y, len = hypotf(dx, dy);
        if (len > 0.01f) {
            float speed = s->speed * e->speed * unitSpeedMul(u);
            int on = g->soak[u - g->units] >> 8;
            speed *= on == FLUID_WATER ? 0.94f : on == FLUID_CRYO || on == FLUID_OIL ? 0.6f : on == FLUID_SLAG ? 0.8f : 1;
            float step = len < speed ? len : speed;
            u->vx = dx / len * step; u->vy = dy / len * step;
            u->x += u->vx; u->y += u->vy;
            u->angle = atan2f(dy, dx);
        }
    }
    if (u->type == UNIT_CRAWLER) {
        if (!move) u->hp = 0;                    // reached something: detonate
        return;
    }
    if (u->reload > 0) { u->reload--; return; }
    float ax = 0, ay = 0;
    int target = s->damage > 0 ? pickTarget(g, u->x, u->y, s->range, unitAimsAir(u->type), true, &ax, &ay) : -1;
    if (target == -1) { u->reload = 10; return; }        // look again shortly
    if (target <= -3) target = -3;
    intercept(g, u->x, u->y, &ax, &ay, &target);
    if (!move) u->angle = atan2f(ay - u->y, ax - u->x);
    unitShot(g, u, ax, ay, s->damage * e->damage, target, true);
    u->reload = (int)(s->reload / (e->reload * unitReloadMul(u)));
    sound(g, UNIT_SHOT[u->type], u->x, u->y);
}

static void flash(Game *g, float x, float y, float tx, float ty);
#include "abilities.inc"

#include "attack.inc"
#include "paths.inc"
#include "missiles.inc"

static void land(Game *g, const Bullet *b) {
    int shell = -b->flak - 1;                          // hail shells first, then ripple ones
    const AmmoDef *a = shell < HAIL_AMMOS ? &HAIL_AMMO[shell] : &RIPPLE_AMMO[shell - HAIL_AMMOS];
    for (int i = 0; i < g->unitCount; i++)
        if (!unitFlies(g->units[i].type) && hypotf(g->units[i].x - b->x, g->units[i].y - b->y) <= a->radius + 0.5f)
            hurtUnit(&g->units[i], a->damage);
    blastFoes(g, b->x, b->y, a->radius, a->damage);
}

static void burst(Game *g, const Bullet *b) {
    const FlakDef *f = &FLAK[b->flak - 1];
    for (int i = 0; i < g->unitCount; i++)
        if (unitFlies(g->units[i].type) && hypotf(g->units[i].x - b->x, g->units[i].y - b->y) <= f->radius + 0.5f)
            hurtUnit(&g->units[i], f->splash);
    float x = b->x, y = b->y;                        // metaglass shells break into fragments
    for (int i = 0; i < f->frags; i++) {
        float angle = scatterBy(g, 3.14159265f);
        int before = g->bulletCount;
        shoot(g, x, y, x + cosf(angle), y + sinf(angle), f->fragSpeed, f->fragDamage, -1, false, false);
        if (g->bulletCount > before) g->bullets[before].ttl = f->fragLife;
    }
}

// The line of each turret in FOE_TURRETS, which holds how it turns and how much it scatters.
static const FoeTurret *turretOf(int kind) {
    if (erTurret(kind)) return &FOE_TURRETS[erTurret(kind)->foe];
    switch (kind) {                                       // the newer ones, in the table's order
    case CELL_BREACH: return &FOE_TURRETS[18];
    case CELL_DIFFUSE: return &FOE_TURRETS[19];
    case CELL_WAVE: return &FOE_TURRETS[5];
    case CELL_SWARMER: return &FOE_TURRETS[8];
    case CELL_CYCLONE: return &FOE_TURRETS[9];
    case CELL_SPECTRE: return &FOE_TURRETS[12];
    case CELL_MELTDOWN: return &FOE_TURRETS[13];
    case CELL_FORESHADOW: return &FOE_TURRETS[14];
    case CELL_PARALLAX: return &FOE_TURRETS[15];
    case CELL_SEGMENT: return &FOE_TURRETS[16];
    case CELL_TSUNAMI: return &FOE_TURRETS[17];
    }
    return &FOE_TURRETS[kind == CELL_DUO ? 0 : kind == CELL_SCATTER ? 1 : kind == CELL_SCORCH ? 2 : kind == CELL_HAIL ? 3
                        : kind == CELL_ARC ? 4 : kind == CELL_LANCER ? 6 : kind == CELL_SALVO ? 7
                        : kind == CELL_RIPPLE ? 10 : 11];
}

// Turrets fed by power or by the heavier ammunition. Arc, lancer and fuse hit at once.
static void tickHeavy(Game *g, Defense *t, int kind) {
    float range = kind == CELL_ARC ? ARC_RANGE : kind == CELL_LANCER ? LANCER_RANGE
                : kind == CELL_RIPPLE ? RIPPLE_RANGE : FUSE_RANGE;
    float cx = t->x + gameSize(kind - 1) * 0.5f, cy = t->y + 1 - gameSize(kind - 1) * 0.5f;
    bool powered = kind == CELL_ARC || kind == CELL_LANCER;
    int full = kind == CELL_ARC ? ARC_RELOAD : kind == CELL_LANCER ? LANCER_RELOAD : 0;
    if (t->progress > 0 && kind == CELL_FUSE) t->progress--;           // the shot stays visible
    if (powered) { if (t->progress < full) t->progress += t->item / 1000.0f; }
    else if (t->reload > 0) t->reload--;
    float best = range;
    Unit *target = NULL;
    for (int i = 0; i < g->unitCount; i++) {
        if (kind != CELL_FUSE && unitFlies(g->units[i].type)) continue;   // these only hit the ground
        float d = hypotf(g->units[i].x - cx, g->units[i].y - cy);
        if (d < best) { best = d; target = &g->units[i]; }
    }
    Unit building;
    if (forced) target = hypotf(forced->x - cx, forced->y - cy) < range ? forced : NULL;
    bool base = !target && nearestFoe(g, (int)(t - g->defenses), cx, cy, range, &building);
    if (base) target = &building;
    if (!target) return;
    const FoeTurret *turn = turretOf(kind);
    if (!aim(&t->angle, atan2f(target->y - cy, target->x - cx), turn)) return;
    const AmmoDef *a = kind == CELL_RIPPLE ? RIPPLE_AMMO : FUSE_AMMO;
    if (!powered) {
        while (t->item && a->item != t->item) a++;
        if (t->reload || t->ammo <= 0) return;
        t->ammo--;
        t->reload = a->reload;
    } else {
        if (t->progress < full) return;
        t->progress = 0;
    }
    if (kind == CELL_RIPPLE) {                             // four shells, a little apart
        sound(g, TURRET_SOUND[turn - FOE_TURRETS], cx, cy);
        float away = hypotf(target->x - cx, target->y - cy);
        for (int n = 0; n < 4; n++) {
            float angle = t->angle + scatterBy(g, turn->spread);
            float ax = cx + cosf(angle) * away, ay = cy + sinf(angle) * away;
            int before = g->bulletCount;
            shoot(g, cx, cy, ax, ay, a->speed, 0, -1, false, false);
            if (g->bulletCount == before) return;
            g->bullets[before].flak = -1 - HAIL_AMMOS - (int)(a - RIPPLE_AMMO);
            g->bullets[before].ttl = (int)(away / a->speed) + 1;
        }
        return;
    }
    float damage = kind == CELL_ARC ? ARC_DAMAGE : kind == CELL_LANCER ? LANCER_DAMAGE : a->damage;
    if (kind == CELL_FUSE) { damage *= 3; t->progress = 6; }          // three blades
    sound(g, TURRET_SOUND[turn - FOE_TURRETS], cx, cy);
    if (base) {
        int foe = g->foeAt[(int)building.y * g->w + (int)building.x];
        if (foe) hurtFoe(g, foe - 1, damage);
    } else hurtUnit(target, damage);
    if (kind != CELL_FUSE) {                                          // a flash along the way
        int before = g->bulletCount;
        shoot(g, cx, cy, target->x, target->y, 3.0f, 0, -1, true, false);
        if (g->bulletCount > before) g->bullets[before].target = -1;  // only for show
    }
}

static const AmmoDef *ammoList(int kind, int *count, int *max) {
    const ErTurret *er = erTurret(kind);
    if (er) { *count = er->ammos; *max = er->max_ammo; return er->ammo; }
    if (kind == CELL_DUO) { *count = 3; *max = DUO_MAX_AMMO; return DUO_AMMO; }
    if (kind == CELL_DIFFUSE) { *count = DIFFUSE_AMMOS; *max = DIFFUSE_MAX_AMMO; return DIFFUSE_AMMO; }
    if (kind == CELL_BREACH) { *count = BREACH_AMMOS; *max = BREACH_MAX_AMMO; return BREACH_AMMO; }
    if (kind == CELL_HAIL) { *count = HAIL_AMMOS; *max = HAIL_MAX_AMMO; return HAIL_AMMO; }
    *count = SALVO_AMMOS; *max = SALVO_MAX_AMMO;
    return SALVO_AMMO;
}

#include "turrets.inc"
#include "erturret.inc"

static void tickTurret(Game *g, Defense *t, int kind) {
    if (erTurret(kind)) { tickErekirTurret(g, t, kind); return; }
    if (kind >= CELL_WAVE && kind <= CELL_FORESHADOW) {
        tickBig(g, t, kind);
        return;
    }
    if (kind == CELL_ARC || kind == CELL_LANCER || kind == CELL_RIPPLE || kind == CELL_FUSE) {
        tickHeavy(g, t, kind);
        return;
    }
    if (t->reload > 0) t->reload--;
    int at = t->y * g->w + t->x;                         // water makes turrets reload faster
    float use = kind == CELL_DUO || kind == CELL_BREACH || kind == CELL_DIFFUSE ? DUO_COOLANT : kind == CELL_SCATTER ? SCATTER_COOLANT
              : kind == CELL_HAIL ? HAIL_COOLANT : kind == CELL_SALVO ? SALVO_COOLANT : SCORCH_COOLANT;
    if (t->reload > 0 && g->liquid[at] >= use && coolantOf(g->fluid[at]) > 0) {
        g->liquid[at] -= use;
        t->from += (int)(1000 * coolantOf(g->fluid[at]) * (kind == CELL_DUO ? DUO_COOLING : kind == CELL_SCATTER ? SCATTER_COOLING
                        : kind == CELL_HAIL ? HAIL_COOLING : kind == CELL_SALVO ? SALVO_COOLING : SCORCH_COOLING));
        for (; t->from >= 1000; t->from -= 1000) if (t->reload > 0) t->reload--;
    }
    if (kind == CELL_SCORCH && t->progress > 0) t->progress--;     // flame still visible
    // scatter only shoots what flies, scorch and hail only what walks
    float cx = t->x + gameSize(kind - 1) * 0.5f, cy = t->y + 1 - gameSize(kind - 1) * 0.5f;
    const AmmoDef *a = NULL;                             // the loaded ammunition
    if (kind == CELL_DUO || kind == CELL_HAIL || kind == CELL_SALVO || kind == CELL_BREACH || kind == CELL_DIFFUSE) {
        int count, max;
        a = ammoList(kind, &count, &max);
        while (t->item && a->item != t->item) a++;
    }
    float best = kind == CELL_DIFFUSE ? DIFFUSE_RANGE : kind == CELL_BREACH ? BREACH_RANGE : kind == CELL_DUO ? DUO_RANGE : kind == CELL_SCATTER ? SCATTER_RANGE
               : kind == CELL_HAIL ? HAIL_RANGE : kind == CELL_SALVO ? SALVO_RANGE : SCORCH_RANGE;
    if (a && t->ammo) best += a->range;                  // some ammunition flies further
    float range = best;
    const Unit *target = NULL;
    for (int i = 0; i < g->unitCount; i++) {
        bool flies = unitFlies(g->units[i].type);
        if ((kind == CELL_SCATTER && !flies) || ((kind == CELL_SCORCH || kind == CELL_HAIL) && flies)) continue;
        float d = hypotf(g->units[i].x - cx, g->units[i].y - cy);
        if (d < best) { best = d; target = &g->units[i]; }
    }
    Unit building;                                       // no unit in reach: shoot the enemy base
    if (!target && kind != CELL_SCATTER && nearestFoe(g, (int)(t - g->defenses), cx, cy, best, &building)) target = &building;
    if (forced) target = hypotf(forced->x - cx, forced->y - cy) < range ? forced : NULL;
    if (!target) {
        if (kind == CELL_SALVO) t->progress = 0;
        return;
    }
    const FoeTurret *turn = turretOf(kind);
    int shell = 0;
    for (int i = 0; kind == CELL_SCATTER && i < 3; i++) if (FLAK[i].item == t->item) shell = i;
    const FlakDef *flak = &FLAK[shell];
    // aim where a moving target will be; a stopped one is aimed at directly
    float speed = a ? a->speed : kind == CELL_SCATTER ? flak->speed : 0;
    float lead = speed > 0 ? best / speed : 0;
    float ax = target->x + target->vx * lead, ay = target->y + target->vy * lead;
    bool aimed = aim(&t->angle, atan2f(ay - cy, ax - cx), turn);
    if (!aimed || t->reload || t->ammo <= 0) return;
    t->ammo--;
    sound(g, TURRET_SOUND[turn - FOE_TURRETS], cx, cy);
    float angle = t->angle + scatterBy(g, turn->spread), away = hypotf(ax - cx, ay - cy);
    ax = cx + cosf(angle) * away;
    ay = cy + sinf(angle) * away;
    if (kind == CELL_DIFFUSE) {                              // a fan of pellets
        for (int i = 0; i < DIFFUSE_SHOTS; i++) {
            float side = angle + (i - DIFFUSE_SHOTS / 2) * DIFFUSE_SPREAD;
            int before = g->bulletCount;
            shoot(g, cx, cy, cx + cosf(side) * away, cy + sinf(side) * away, a->speed, a->damage, -1, false, false);
            if (g->bulletCount > before) g->bullets[before].ttl = (int)(range / a->speed);
        }
        t->reload = a->reload;
    } else if (a) {
        int before = g->bulletCount;
        shoot(g, cx, cy, ax, ay, a->speed, kind == CELL_HAIL ? 0 : a->damage, -1, false, false);
        if (g->bulletCount > before) {
            Bullet *b = &g->bullets[before];
            if (kind == CELL_HAIL) {                         // a shell lands where it was aimed
                b->flak = -1 - (int)(a - HAIL_AMMO);
                b->ttl = (int)(away / a->speed) + 1;
            } else b->ttl = (int)(range / a->speed);
            b->homing = a->homing;
        }
        if (kind == CELL_SALVO) {                            // a burst: progress counts the shots left
            if (t->progress <= 0) t->progress = SALVO_SHOTS;
            t->progress -= 1;
            t->reload = t->progress > 0 ? SALVO_DELAY : a->reload;
        } else t->reload = a->reload;
    } else if (kind == CELL_SCATTER) {
        int before = g->bulletCount;
        shoot(g, cx, cy, ax, ay, flak->speed, flak->damage, -1, false, false);
        if (g->bulletCount > before) {
            g->bullets[before].flak = 1 + shell;
            g->bullets[before].ttl = (int)(SCATTER_RANGE / flak->speed);
        }
        t->reload = flak->reload;
    } else {                                             // the flame goes through every unit in its way
        for (int i = 0; i < g->unitCount; i++) {
            Unit *u = &g->units[i];
            float d = hypotf(u->x - cx, u->y - cy);
            if (unitFlies(u->type) || d > SCORCH_RANGE) continue;
            float off = remainderf(atan2f(u->y - cy, u->x - cx) - t->angle, 6.2831853f);
            if (fabsf(off) * d <= 0.8f) hurtUnit(u, SCORCH_DAMAGE);   // the dead are removed next tick
        }
        flameFoes(g, cx, cy, t->angle);
        t->progress = 6;
        t->reload = SCORCH_RELOAD;
    }
}

#define MINE_RANGE 8.75f
static bool droneCanMine(const Game *g, int cell) {
    int item = g->tiles[cell] & TILE_ITEM;                 // tier 1: no coal
    return item && item != TILE_VENT && item != ITEM_COAL && item != ITEM_TITANIUM && item != ITEM_TUNGSTEN && !(g->tiles[cell] & 0x80) && g->kind[cell] == CELL_EMPTY
        && !g->foeAt[cell];
}

static void tickDrone(Game *g) {
    Drone *d = &g->drone;
    if (d->respawn) {
        d->mineCell = -1;
        if (--d->respawn == 0) {
            d->x = g->coreX + 0.5f; d->y = g->coreY + 0.5f; d->hp = DRONE_HEALTH; d->vx = d->vy = 0;
        }
        return;
    }
    d->vx += (g->inputX * DRONE_SPEED - d->vx) * 0.1f;
    d->vy += (g->inputY * DRONE_SPEED - d->vy) * 0.1f;
    d->x += d->vx; d->y += d->vy;
    d->x = d->x < g->areaX0 + 1 ? g->areaX0 + 1 : d->x > g->areaX1 - 1 ? g->areaX1 - 1 : d->x;
    d->y = d->y < g->areaY0 + 1 ? g->areaY0 + 1 : d->y > g->areaY1 - 1 ? g->areaY1 - 1 : d->y;
    bool moving = hypotf(d->vx, d->vy) > 0.02f;
    if (moving) d->angle = atan2f(d->vy, d->vx);

    const Unit *enemy = NULL;
    float best = DRONE_RANGE;
    for (int i = 0; i < g->unitCount; i++) {
        float dist = hypotf(g->units[i].x - d->x, g->units[i].y - d->y);
        if (dist < best) { best = dist; enemy = &g->units[i]; }
    }
    Unit building;
    if (!enemy && nearestFoe(g, MAX_DEFENSES, d->x, d->y, DRONE_RANGE, &building)) enemy = &building;
    if (d->reload) d->reload--;
    if (enemy) {
        d->angle = atan2f(enemy->y - d->y, enemy->x - d->x);
        if (!d->reload) {
            shoot(g, d->x, d->y, enemy->x, enemy->y, DUO_BULLET_SPEED, DRONE_DAMAGE, -1, false, false);
            d->reload = DRONE_RELOAD;
            sound(g, SND_SHOOT_ALPHA, d->x, d->y);
        }
    }

    // hand over what is carried as soon as the core is close enough
    bool near = hypotf(g->coreX + 0.5f - d->x, g->coreY + 0.5f - d->y) <= DRONE_TRANSFER;
    if (near) while (d->carried) { coreAdd(g, d->carriedItem); d->carried--; }

    // As in the game, mining goes on while moving and fighting, as long as the ore stays in range.
    // The ore right under the drone wins, else the closest one next to it.
    int target = -1;
    if (!g->mineOff) {
        int under = inside(g, (int)d->x, (int)d->y) ? (int)d->y * g->w + (int)d->x : -1;
        int last = d->mineCell;
        if (under >= 0 && droneCanMine(g, under)) target = under;
        else if (last >= 0 && droneCanMine(g, last)
                 && hypotf(last % g->w + 0.5f - d->x, last / g->w + 0.5f - d->y) <= MINE_RANGE) target = last;
        else {
            float closest = 2.0f;
            for (int y = (int)d->y - 2; y <= (int)d->y + 2; y++)
                for (int x = (int)d->x - 2; x <= (int)d->x + 2; x++) {
                    if (!inside(g, x, y) || !droneCanMine(g, y * g->w + x)) continue;
                    float dist = hypotf(x + 0.5f - d->x, y + 0.5f - d->y);
                    if (dist < closest) { closest = dist; target = y * g->w + x; }
                }
        }
    }
    d->mineCell = target;
    if (target < 0) { d->mineTimer = 0; return; }
    int item = g->tiles[target] & TILE_ITEM;
    if (d->carried && d->carriedItem != item) d->carried = 0;
    if (!near && d->carried >= DRONE_CAPACITY) { d->mineCell = -1; d->mineTimer = 0; return; }
    d->mineTimer += DRONE_MINE_SPEED * 2;             // in halves, to keep it an integer
    if (d->mineTimer >= 2 * (50 + 15 * HARDNESS[item])) {
        d->mineTimer = 0;
        note(g, GOAL_MINE, item);
        if (near) coreAdd(g, item);
        else { d->carried++; d->carriedItem = item; }
    }
}

static void tickCombat(Game *g) {
    tickMissiles(g);
    for (int i = 0; i < MAX_PUDDLES; i++) if (g->puddles[i].ticks) g->puddles[i].ticks--;
    tickDrone(g);
    bool timed = SECTORS[g->sector].timed || g->invaded;
    if (timed && !gameTutorialCalm(g) && g->wave < g->lastWave && --g->waveTimer <= 0) gameCallWave(g);
    tickTutorial(g);
    tickPaths(g);
    listFlyerGoals(g);
    for (int i = 0; i < g->unitCount; i++) tickUnit(g, &g->units[i]);
    for (int i = 0; i < g->unitCount; i++) {     // remove the dead, crawlers explode
        if (g->units[i].hp > 0) continue;
        Unit dead = g->units[i];
        removeUnit(g, i--);
        unitDied(g, &dead);
    }
    for (int i = 0; i < g->defenseCount; i++) {
        int cell = g->defenses[i].y * g->w + g->defenses[i].x, kind = g->kind[cell];
        if (g->todo[cell] || g->off[cell]) continue;
        if (kind == CELL_MINE && tickMine(g, &g->defenses[i])) { i--; continue; }
        if (isTurret(kind)) {                             // overdrive: reloads go by faster
            Defense *t = &g->defenses[i];
            if (t->reload > 0 && g->boost[cell] && scatterBy(g, 0.5f) + 0.5f < g->boost[cell] / 100.0f) t->reload--;
            for (int k = 0; k < MAX_AIMS; k++) {
                const LogicAim *aim = &g->logic.aims[k];
                if (aim->cell != cell + 1) continue;
                forcedAim = (Unit){.x = aim->shoot ? aim->x : -1e6f, .y = aim->shoot ? aim->y : -1e6f, .hp = 1};
                forced = &forcedAim;
                break;
            }
            tickTurret(g, t, kind);
            forced = NULL;
        }
    }

    tickFactories(g);
    tickAllies(g);
    tickFoes(g);
    tickAbilities(g);
    for (int i = 0; i < g->bulletCount; i++) {
        Bullet *b = &g->bullets[i];
        b->x += b->vx; b->y += b->vy;
        bool done = --b->ttl <= 0;
        if (b->enemy) {
            if (b->damage > 0 && (absorbed(g, b) || warded(g, b, b->damage))) {     // stopped by a shield
                g->bullets[i--] = g->bullets[--g->bulletCount];
                continue;
            }
            if (done && b->target >= 0 && !wallTakes(g, b)) continue;
            if (done && b->target >= 0) hurtBuilding(g, b->target, b->damage);
            if (done && b->target == -2 && !g->drone.respawn && hypotf(g->drone.x - b->x, g->drone.y - b->y) < 1.5f) {
                g->drone.hp -= b->damage;
                if (g->drone.hp <= 0) { g->drone.respawn = 180; g->drone.carried = 0; }
            }
            if (done && b->target == -3) hitAlly(g, b->x, b->y, b->damage, b->source);
        } else {
            float harm = b->flak > 0 ? FLAK[b->flak - 1].damage + FLAK[b->flak - 1].splash : b->damage + b->splash;
            if (b->flak < 0) harm = -b->flak - 1 < HAIL_AMMOS ? HAIL_AMMO[-b->flak - 1].damage
                                                             : RIPPLE_AMMO[-b->flak - 1 - HAIL_AMMOS].damage;
            if (shielded(g, b->x, b->y, harm) || (harm > 0 && warded(g, b, harm))) {       // stopped: no burst, no blast
                g->bullets[i--] = g->bullets[--g->bulletCount];
                continue;
            }
            if (b->homing > 0) {                             // silicon rounds curve towards a unit
                const Unit *near = NULL;
                float best = 6.25f;
                for (int k = 0; k < g->unitCount; k++) {
                    float d = hypotf(g->units[k].x - b->x, g->units[k].y - b->y);
                    if (d < best) { best = d; near = &g->units[k]; }
                }
                if (near) {
                    float now = atan2f(b->vy, b->vx), speed = hypotf(b->vx, b->vy), most = b->homing * 0.87266f;
                    float off = remainderf(atan2f(near->y - b->y, near->x - b->x) - now, 6.2831853f);
                    now += off > most ? most : off < -most ? -most : off;
                    b->vx = cosf(now) * speed; b->vy = sinf(now) * speed;
                }
            }
            if (b->flak > 0 && b->ttl > FLAK_DELAY)             // close to an aircraft: fuse the shell
                for (int k = 0; k < g->unitCount; k++)
                    if (unitFlies(g->units[k].type)
                        && hypotf(g->units[k].x - b->x, g->units[k].y - b->y) <= FLAK_TRIGGER) { b->ttl = FLAK_DELAY; break; }
            for (int k = 0; k < g->unitCount && b->flak >= 0; k++) {   // shells fly over
                Unit *u = &g->units[k];
                if (hypotf(u->x - b->x, u->y - b->y) > 0.7f) continue;
                if (b->flak && !unitFlies(u->type)) continue;
                hurtUnit(u, b->damage);
                if (b->source) afflict(u, b->source - 1);
                if (u->hp <= 0) {
                    Unit dead = *u;
                    removeUnit(g, u - g->units);
                    unitDied(g, &dead);
                }
                done = true;
                if (b->pierce > 0 && b->ttl > 3) {         // goes on past this one
                    b->pierce--;
                    done = false;
                    b->x += b->vx * 3; b->y += b->vy * 3; b->ttl -= 3;
                }
                break;
            }
            // enemy buildings stop shots too
            if (!done && !b->flak && inside(g, (int)b->x, (int)b->y)) {
                int foe = g->foeAt[(int)b->y * g->w + (int)b->x];
                if (foe) { hurtFoe(g, foe - 1, b->damage); done = true; }
            }
        }
        if (done) {
            Bullet gone = *b;                                // fragments are added to the list
            g->bullets[i--] = g->bullets[--g->bulletCount];
            if (!gone.enemy && !gone.flak && (gone.radius > 0 || gone.frags)) shellBurst(g, &gone);
            if (gone.enemy && gone.source && gone.radius > 0) splashYours(g, &gone);
            if (gone.source && gone.radius > 0) bombHeals(g, &gone);
            if (gone.flak > 0) burst(g, &gone);
            if (gone.flak < 0) land(g, &gone);               // dead units are removed next tick
        }
    }
    if (g->state == STATE_PLAYING && SECTORS[g->sector].attack && !g->invaded) {
        if (g->hadCores && !g->coreCount) g->state = STATE_WON;
    } else if (g->state == STATE_PLAYING && g->wave >= g->lastWave && g->unitCount == 0) g->state = STATE_WON;
}
