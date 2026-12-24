// Waves, enemy units, turrets and bullets. Included by game.c. GPL-3.0.
// Unit, turret and wave values come from Mindustry (groundZero.msav rules).
typedef struct { float hp, speed, armor, range, damage; int reload; float shot; int flags; } UnitStats;   // flags: 1 flies, 2 sails
static const UnitStats UNITS[UNIT_TYPES] = { UNIT_STATS_TABLE };

bool unitFlies(int type) { return UNITS[type].flags & 1; }
static bool unitSails(int type) { return UNITS[type].flags & 2; }
bool isTurret(int kind) {
    return kind == CELL_DUO || kind == CELL_SCATTER || kind == CELL_SCORCH || kind == CELL_HAIL || kind == CELL_SALVO
        || kind == CELL_ARC || kind == CELL_LANCER || kind == CELL_RIPPLE || kind == CELL_FUSE;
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
}

// Where a unit of this kind appears for spawn point p: ships on water, walkers on dry land.
// A spawn in deep water sends its walkers to the nearest shore, unless the map has a dry spawn.
static bool spawnPlace(const Game *g, int p, int type, float *x, float *y) {
    int sx = g->spawn[p][0], sy = g->spawn[p][1], cell = sy * g->w + sx;
    *x = sx + 0.5f;
    *y = sy + 0.5f;
    if (unitFlies(type)) return true;
    bool want = unitSails(type), good = want ? g->tiles[cell] & 0x40 : !(g->tiles[cell] & 0x80);
    if (good) return true;
    for (int q = 0; q < g->spawnCount; q++) {            // another point suits it: leave this one out
        int other = g->spawn[q][1] * g->w + g->spawn[q][0];
        if (want ? g->tiles[other] & 0x40 : !(g->tiles[other] & 0x80)) return false;
    }
    for (int r = 1; r < 60; r++)
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx += (dy == -r || dy == r) ? 1 : 2 * r) {
                if (!inside(g, sx + dx, sy + dy)) continue;
                int t = g->tiles[(sy + dy) * g->w + sx + dx];
                if (want ? !(t & 0x40) : (t & 0x80)) continue;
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
static void spawnGroup(Game *g, int type, int n, float shield) {
    // as in the game, every spawn point receives the whole group
    for (int p = 0; p < g->spawnCount; p++) {
        // a destroyed enemy core sends nothing more, unless the enemy is coming back
        if (!g->invaded && (g->coreSpawns >> p & 1) && !g->foeAt[g->spawn[p][1] * g->w + g->spawn[p][0]]) continue;
        float x, y;
        if (!spawnPlace(g, p, type, &x, &y)) continue;
        for (int i = 0; i < n && g->unitCount < MAX_UNITS; i++) {
            float spread = (g->unitCount % 5) - 2;
            g->units[g->unitCount++] = (Unit){.type = type, .hp = (UNITS[type].hp + shield) * g->healthScale,
                .x = x + spread * 0.6f, .y = y, .angle = 1.5708f};
        }
    }
}

void gameCallWave(Game *g) {
    const Sector *sector = &SECTORS[g->sector];
    if (g->state != STATE_PLAYING || g->wave >= g->lastWave) return;
    int before = g->unitCount;
    for (int k = 0; k < sector->groups; k++) {
        const SpawnGroup *s = &sector->group[k];
        if (g->wave < s->begin || g->wave > s->end || (g->wave - s->begin) % s->spacing) continue;
        int n = s->amount + (int)(((g->wave - s->begin) / s->spacing) / s->scaling);
        if (n > s->max) n = s->max;
        if (n > 0) n = (int)(n * g->spawnScale + 0.5f) > 1 ? (int)(n * g->spawnScale + 0.5f) : 1;
        float shield = s->shields + s->shieldScaling * (g->wave - s->begin);    // extra health
        spawnGroup(g, s->type, n, shield < 0 ? 0 : shield);
    }
    // an invasion never sends an empty wave
    if (g->invaded && g->unitCount == before) spawnGroup(g, UNIT_DAGGER, 2 + g->wave / 8, g->wave);
    g->wave++;
    g->waveTimer = sector->waveTicks * g->waveScale;
}

void gameInvade(Game *g, int waves) {
    while (g->foeCount) hurtFoe(g, g->foeCount - 1, 1e9f);     // what was left of the enemy base
    g->state = STATE_PLAYING;
    g->invaded = true;
    g->lastWave = g->wave + waves;
    g->waveTimer = 2 * 60 * 60 * g->waveScale;                  // time to get ready
    g->unitCount = g->bulletCount = 0;
    g->tutorial = 0;
}

// ---- path to the core: Dijkstra, player buildings cost more than open ground
#define HEAP_SIZE (MAX_SIDE * MAX_SIDE * 2)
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
            if (!(g->tiles[y * g->w + x] & 0x40)) continue;
            float d = hypotf(x - g->coreX, y - g->coreY);
            if (d < best) best = d;
        }
    for (int y = 0; y < g->h; y++)
        for (int x = 0; x < g->w; x++)
            if ((g->tiles[y * g->w + x] & 0x40) && hypotf(x - g->coreX, y - g->coreY) <= best + 8) {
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
            if (!inside(g, x, y) || !(g->tiles[y * g->w + x] & 0x40)) continue;
            int n = y * g->w + x;
            if (cost + 1 < g->waterDist[n]) { g->waterDist[n] = cost + 1; heapPush(cost + 1, n); }
        }
    }
}

// Nearest player building within range, or the core. Returns a cell, or -1.
static int findTarget(const Game *g, const Unit *u) {
    float best = UNITS[u->type].range;
    int target = -1;
    float core = hypotf(g->coreX + 0.5f - u->x, g->coreY + 0.5f - u->y) - 1.5f;
    if (core <= best) { best = core; target = g->coreY * g->w + g->coreX; }
    if (!g->drone.respawn) {
        float d = hypotf(g->drone.x - u->x, g->drone.y - u->y);
        if (d < best) { best = d; target = -2; }
    }
    for (int i = 0; i < g->allyCount; i++) {
        float d = hypotf(g->allies[i].x - u->x, g->allies[i].y - u->y);
        if (d < best) { best = d; target = -3 - i; }
    }
    #define CONSIDER(bx, by) do { float d = hypotf((bx) + 0.5f - u->x, (by) + 0.5f - u->y); \
        if (d < best) { best = d; target = (by) * g->w + (bx); } } while (0)
    for (int i = 0; i < g->defenseCount; i++) CONSIDER(g->defenses[i].x, g->defenses[i].y);
    for (int i = 0; i < g->drillCount; i++) CONSIDER(g->drills[i].x, g->drills[i].y);
    for (int i = 0; i < g->conveyorCount; i++) CONSIDER(g->conveyors[i].x, g->conveyors[i].y);
    #undef CONSIDER
    return target;
}

static void shoot(Game *g, float x, float y, float tx, float ty, float speed, float damage,
                  int target, bool enemy, bool flame) {
    if (g->bulletCount >= MAX_BULLETS) return;
    float dx = tx - x, dy = ty - y, len = hypotf(dx, dy);
    if (len < 0.01f) len = 0.01f;
    int ttl = enemy ? (int)(len / speed) + 1 : (int)(DUO_RANGE / speed);
    g->bullets[g->bulletCount++] = (Bullet){x, y, dx / len * speed, dy / len * speed, damage, ttl,
                                            target, enemy, flame, 0};
}

static void hurtBuilding(Game *g, int cell, float damage) {
    int x = cell % g->w, y = cell / g->w;
    if (isCore(g, x, y)) {
        g->coreHealth -= damage;
        if (g->coreHealth <= 0) { g->coreHealth = 0; g->state = STATE_LOST; }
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

static void tickUnit(Game *g, Unit *u) {
    const UnitStats *s = &UNITS[u->type];
    float tx = g->coreX + 0.5f, ty = g->coreY + 0.5f;
    bool move = true;
    int cx = (int)u->x, cy = (int)u->y;
    bool sails = unitSails(u->type) && inside(g, cx, cy) && (g->tiles[cy * g->w + cx] & 0x40);
    if (unitFlies(u->type)) {
        move = hypotf(tx - u->x, ty - u->y) > (u->type == UNIT_HORIZON ? 1.0f : 7.0f);
    } else {
        const uint32_t *way = sails ? g->waterDist : g->dist;
        if (inside(g, cx, cy)) {
            uint32_t best = way[cy * g->w + cx];
            int bx = cx, by = cy;
            for (int d = 0; d < 4; d++) {
                int x = cx + DX[d], y = cy + DY[d];
                if (inside(g, x, y) && way[y * g->w + x] < best) { best = way[y * g->w + x]; bx = x; by = y; }
            }
            if (best != NO_PATH) { tx = bx + 0.5f; ty = by + 0.5f; }
            else if (g->pathKnown && !sails) {           // cut off: it crosses, stopping at your buildings
                float away = hypotf(tx - u->x, ty - u->y);
                if (away > 1) { bx = (int)(u->x + (tx - u->x) / away); by = (int)(u->y + (ty - u->y) / away); }
            }
            if (inside(g, bx, by) && (g->kind[by * g->w + bx] != CELL_EMPTY || isCore(g, bx, by))) move = false;   // blocked: shoot it
        }
    }
    u->vx = u->vy = 0;
    if (move) {
        float dx = tx - u->x, dy = ty - u->y, len = hypotf(dx, dy);
        if (len > 0.01f) {
            float step = len < s->speed ? len : s->speed;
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
    int target = findTarget(g, u);
    if (target == -1 || s->damage <= 0) { u->reload = 10; return; }   // look again shortly
    float ax = target == -2 ? g->drone.x : target <= -3 ? g->allies[-3 - target].x : target % g->w + 0.5f;
    float ay = target == -2 ? g->drone.y : target <= -3 ? g->allies[-3 - target].y : target / g->w + 0.5f;
    if (target <= -3) target = -3;
    if (!move) u->angle = atan2f(ay - u->y, ax - u->x);
    float speed = s->shot;
    shoot(g, u->x, u->y, ax, ay, speed, s->damage, target, true, u->type == UNIT_MACE);
    u->reload = s->reload;
}

// Blast of a flak shell: every flying unit around takes the splash damage.
static void hurtUnit(Unit *u, float damage) {
    float dealt = damage - UNITS[u->type].armor;
    u->hp -= dealt > damage * 0.1f ? dealt : damage * 0.1f;
}

#include "attack.inc"
#include "paths.inc"

static void land(Game *g, const Bullet *b) {
    int shell = -b->flak - 1;                          // hail shells first, then ripple ones
    const AmmoDef *a = shell < HAIL_AMMOS ? &HAIL_AMMO[shell] : &RIPPLE_AMMO[shell - HAIL_AMMOS];
    for (int i = 0; i < g->unitCount; i++)
        if (!unitFlies(g->units[i].type) && hypotf(g->units[i].x - b->x, g->units[i].y - b->y) <= a->radius + 0.5f)
            hurtUnit(&g->units[i], a->damage);
    for (int i = g->foeCount - 1; i >= 0; i--)
        if (foeDistance(&g->foes[i], b->x, b->y) <= a->radius) hurtFoe(g, i, a->damage);
}

static void burst(Game *g, const Bullet *b) {
    const FlakDef *f = &FLAK[b->flak - 1];
    for (int i = 0; i < g->unitCount; i++)
        if (unitFlies(g->units[i].type) && hypotf(g->units[i].x - b->x, g->units[i].y - b->y) <= f->radius + 0.5f)
            hurtUnit(&g->units[i], f->splash);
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
    bool base = !target && nearestFoe(g, (int)(t - g->defenses), cx, cy, range, &building);
    if (base) target = &building;
    if (!target) return;
    t->angle = atan2f(target->y - cy, target->x - cx);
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
        for (int n = 0; n < 4; n++) {
            float ax = target->x + (n % 2 ? 0.8f : -0.8f), ay = target->y + (n / 2 ? 0.8f : -0.8f);
            int before = g->bulletCount;
            shoot(g, cx, cy, ax, ay, a->speed, 0, -1, false, false);
            if (g->bulletCount == before) return;
            g->bullets[before].flak = -1 - HAIL_AMMOS - (int)(a - RIPPLE_AMMO);
            g->bullets[before].ttl = (int)(hypotf(ax - cx, ay - cy) / a->speed) + 1;
        }
        return;
    }
    float damage = kind == CELL_ARC ? ARC_DAMAGE : kind == CELL_LANCER ? LANCER_DAMAGE : a->damage;
    if (kind == CELL_FUSE) { damage *= 3; t->progress = 6; }          // three blades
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

static void tickTurret(Game *g, Defense *t, int kind) {
    if (kind == CELL_ARC || kind == CELL_LANCER || kind == CELL_RIPPLE || kind == CELL_FUSE) {
        tickHeavy(g, t, kind);
        return;
    }
    if (t->reload > 0) t->reload--;
    int at = t->y * g->w + t->x;                         // water makes turrets reload faster
    float use = kind == CELL_DUO ? DUO_COOLANT : kind == CELL_SCATTER ? SCATTER_COOLANT
              : kind == CELL_HAIL ? HAIL_COOLANT : kind == CELL_SALVO ? SALVO_COOLANT : SCORCH_COOLANT;
    if (t->reload > 0 && g->liquid[at] >= use) {
        g->liquid[at] -= use;
        t->from += (int)(1000 * (kind == CELL_DUO ? DUO_COOLING : kind == CELL_SCATTER ? SCATTER_COOLING
                        : kind == CELL_HAIL ? HAIL_COOLING : kind == CELL_SALVO ? SALVO_COOLING : SCORCH_COOLING));
        for (; t->from >= 1000; t->from -= 1000) if (t->reload > 0) t->reload--;
    }
    if (kind == CELL_SCORCH && t->progress > 0) t->progress--;     // flame still visible
    // scatter only shoots what flies, scorch only what walks
    float cx = t->x + gameSize(kind - 1) * 0.5f, cy = t->y + 1 - gameSize(kind - 1) * 0.5f;
    float best = kind == CELL_DUO ? DUO_RANGE : kind == CELL_SCATTER ? SCATTER_RANGE
               : kind == CELL_HAIL ? HAIL_RANGE : kind == CELL_SALVO ? SALVO_RANGE : SCORCH_RANGE;
    const Unit *target = NULL;
    for (int i = 0; i < g->unitCount; i++) {
        bool flies = unitFlies(g->units[i].type);
        if ((kind == CELL_SCATTER && !flies) || ((kind == CELL_SCORCH || kind == CELL_HAIL) && flies)) continue;
        float d = hypotf(g->units[i].x - cx, g->units[i].y - cy);
        if (d < best) { best = d; target = &g->units[i]; }
    }
    Unit building;                                       // no unit in reach: shoot the enemy base
    if (!target && kind != CELL_SCATTER && nearestFoe(g, (int)(t - g->defenses), cx, cy, best, &building)) target = &building;
    if (kind == CELL_HAIL || kind == CELL_SALVO) {
        const AmmoDef *a = kind == CELL_HAIL ? HAIL_AMMO : SALVO_AMMO;
        while (t->item && a->item != t->item) a++;          // the loaded shell
        if (!target) { t->progress = 0; return; }
        float lead = best / a->speed, ax = target->x + target->vx * lead, ay = target->y + target->vy * lead;
        t->angle = atan2f(ay - cy, ax - cx);
        if (t->reload || t->ammo <= 0) return;
        t->ammo--;
        int before = g->bulletCount;
        shoot(g, cx, cy, ax, ay, a->speed, kind == CELL_HAIL ? 0 : a->damage, -1, false, false);
        if (g->bulletCount > before) {
            Bullet *b = &g->bullets[before];
            if (kind == CELL_HAIL) {                         // a shell lands where it was aimed
                b->flak = -1 - (int)(a - HAIL_AMMO);
                b->ttl = (int)(hypotf(ax - cx, ay - cy) / a->speed) + 1;
            } else b->ttl = (int)(SALVO_RANGE / a->speed);
        }
        if (kind == CELL_SALVO) {                            // a burst: progress counts the shots left
            if (t->progress <= 0) t->progress = SALVO_SHOTS;
            t->progress -= 1;
            t->reload = t->progress > 0 ? SALVO_DELAY : a->reload;
        } else t->reload = a->reload;
        return;
    }
    if (!target) return;
    const FlakDef *flak = &FLAK[t->item == FLAK[1].item];
    float speed = kind == CELL_SCATTER ? flak->speed : DUO_BULLET_SPEED;
    // aim where a moving target will be; a stopped one is aimed at directly
    float lead = kind == CELL_SCORCH ? 0 : best / speed;
    float ax = target->x + target->vx * lead, ay = target->y + target->vy * lead;
    t->angle = atan2f(ay - cy, ax - cx);
    if (t->reload || t->ammo <= 0) return;
    t->ammo--;
    if (kind == CELL_DUO) {
        shoot(g, cx, cy, ax, ay, DUO_BULLET_SPEED, DUO_DAMAGE, -1, false, false);
        t->reload = DUO_RELOAD;
    } else if (kind == CELL_SCATTER) {
        g->seed = g->seed * 1103515245u + 12345u;
        float a = t->angle + ((int)(g->seed >> 16 & 1023) - 512) / 512.0f * SCATTER_SPREAD;
        int before = g->bulletCount;
        shoot(g, cx, cy, cx + cosf(a), cy + sinf(a), flak->speed, flak->damage, -1, false, false);
        if (g->bulletCount > before) {
            g->bullets[before].flak = 1 + (int)(flak - FLAK);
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
    int item = g->tiles[cell] & 0x3f;                 // tier 1: no coal
    return item && item != ITEM_COAL && item != ITEM_TITANIUM && !(g->tiles[cell] & 0x80) && g->kind[cell] == CELL_EMPTY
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
    d->x = d->x < 1 ? 1 : d->x > g->w - 1 ? g->w - 1 : d->x;
    d->y = d->y < 1 ? 1 : d->y > g->h - 1 ? g->h - 1 : d->y;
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
    int item = g->tiles[target] & 0x3f;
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
    tickDrone(g);
    if (!gameTutorialCalm(g) && g->wave < g->lastWave && --g->waveTimer <= 0) gameCallWave(g);
    tickTutorial(g);
    tickPaths(g);
    for (int i = 0; i < g->unitCount; i++) tickUnit(g, &g->units[i]);
    for (int i = 0; i < g->unitCount; i++) {     // remove the dead, crawlers explode
        if (g->units[i].hp > 0) continue;
        Unit dead = g->units[i];
        g->units[i--] = g->units[--g->unitCount];
        if (dead.type == UNIT_CRAWLER) explode(g, dead.x, dead.y);
    }
    for (int i = 0; i < g->defenseCount; i++) {
        int cell = g->defenses[i].y * g->w + g->defenses[i].x, kind = g->kind[cell];
        if (isTurret(kind) && !g->todo[cell])
            tickTurret(g, &g->defenses[i], kind);
    }

    tickFactories(g);
    tickAllies(g);
    tickFoes(g);
    for (int i = 0; i < g->bulletCount; i++) {
        Bullet *b = &g->bullets[i];
        b->x += b->vx; b->y += b->vy;
        bool done = --b->ttl <= 0;
        if (b->enemy) {
            if (done && b->target >= 0) hurtBuilding(g, b->target, b->damage);
            if (done && b->target == -2 && !g->drone.respawn && hypotf(g->drone.x - b->x, g->drone.y - b->y) < 1.5f) {
                g->drone.hp -= b->damage;
                if (g->drone.hp <= 0) { g->drone.respawn = 180; g->drone.carried = 0; }
            }
            if (done && b->target == -3) hitAlly(g, b->x, b->y, b->damage);
        } else {
            if (b->flak > 0 && b->ttl > FLAK_DELAY)             // close to an aircraft: fuse the shell
                for (int k = 0; k < g->unitCount; k++)
                    if (unitFlies(g->units[k].type)
                        && hypotf(g->units[k].x - b->x, g->units[k].y - b->y) <= FLAK_TRIGGER) { b->ttl = FLAK_DELAY; break; }
            for (int k = 0; k < g->unitCount && b->flak >= 0; k++) {   // shells fly over
                Unit *u = &g->units[k];
                if (hypotf(u->x - b->x, u->y - b->y) > 0.7f) continue;
                if (b->flak && !unitFlies(u->type)) continue;
                hurtUnit(u, b->damage);
                if (u->hp <= 0) {
                    Unit dead = *u;
                    *u = g->units[--g->unitCount];
                    if (dead.type == UNIT_CRAWLER) explode(g, dead.x, dead.y);
                }
                done = true;
                break;
            }
            // enemy buildings stop shots too
            if (!done && !b->flak && inside(g, (int)b->x, (int)b->y)) {
                int foe = g->foeAt[(int)b->y * g->w + (int)b->x];
                if (foe) { hurtFoe(g, foe - 1, b->damage); done = true; }
            }
        }
        if (done && b->flak > 0) burst(g, b);
        if (done && b->flak < 0) land(g, b);                 // dead units are removed next tick
        if (done) g->bullets[i--] = g->bullets[--g->bulletCount];
    }
    if (g->state == STATE_PLAYING && SECTORS[g->sector].attack && !g->invaded) {
        if (g->hadCores && !g->coreCount) g->state = STATE_WON;
    } else if (g->state == STATE_PLAYING && g->wave >= g->lastWave && g->unitCount == 0) g->state = STATE_WON;
}
