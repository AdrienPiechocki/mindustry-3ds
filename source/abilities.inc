// What units do besides shooting: the abilities and special weapons of the game, the same for both
// sides (yours and the enemy's). Values from Mindustry 160.9; ranges are in tiles. GPL-3.0.

// The two teams of units.
static Unit *teamUnits(Game *g, bool enemy, int *count) {
    *count = enemy ? g->unitCount : g->allyCount;
    return enemy ? g->units : g->allies;
}
static float fullHealth(const Game *g, const Unit *u, bool enemy) {
    return unitHealth(u->type, u->effect) * (enemy ? g->healthScale : 1);
}
static void mendUnit(const Game *g, Unit *u, bool enemy, float amount) {
    float full = fullHealth(g, u, enemy);
    if (u->hp > 0 && u->hp < full) u->hp = fminf(u->hp + amount, full);
}

// ---- shields -------------------------------------------------------------------------------------
// One pool per unit, filled by its own force field or by a regen field nearby.
static const struct { int type; float radius, max, regen; int cooldown; } BUBBLES[] = {
    {UNIT_QUASAR, 7.5f, 500, 0.4f, 360}, {UNIT_OCT, 17.5f, 7000, 4, 480}};
#define ARC_RADIUS 5.625f
#define ARC_HALF 0.7156f            // half of 82 degrees
#define ARC_MAX 2500.0f
#define ARC_REGEN 0.75f
#define ARC_COOLDOWN 480

static int bubbleOf(int type) { return type == UNIT_QUASAR ? 0 : type == UNIT_OCT ? 1 : -1; }

static void drainShield(Unit *u, float *shield, float amount, float regen, int cooldown) {
    (void)u;
    *shield -= amount;
    if (*shield <= 0) *shield = -cooldown * regen;          // broken until it has climbed back
}

// Damage to a unit: armour, then whatever shield it carries. Melting and sapped units take more.
static void hurtUnit(Unit *u, float damage) {
    float dealt = damage - UNITS[u->type].armor;
    if (dealt < damage * 0.1f) dealt = damage * 0.1f;
    if (u->melt || u->sap) dealt /= 0.8f;
    if (u->shield > 0) {
        float took = fminf(u->shield, dealt);
        dealt -= took;
        int b = bubbleOf(u->type);
        if (b >= 0) drainShield(u, &u->shield, took, BUBBLES[b].regen, BUBBLES[b].cooldown);
        else u->shield -= took;
    }
    u->hp -= dealt;
}

// Whether a force field or a shield arc of the other side stops this shot on its way in.
static bool warded(Game *g, const Bullet *b, float harm) {
    int count;
    Unit *list = teamUnits(g, !b->enemy, &count);
    for (int i = 0; i < count; i++) {
        Unit *u = &list[i];
        float radius;
        int bubble = bubbleOf(u->type);
        if (bubble >= 0 && u->shield > 0) radius = BUBBLES[bubble].radius;
        else if (u->type == UNIT_TECTA && u->arc > 0) radius = ARC_RADIUS;
        else continue;
        float now = hypotf(b->x - u->x, b->y - u->y);
        if (now > radius || hypotf(b->x - b->vx - u->x, b->y - b->vy - u->y) <= radius) continue;   // only incoming
        if (bubble >= 0) drainShield(u, &u->shield, harm, BUBBLES[bubble].regen, BUBBLES[bubble].cooldown);
        else {
            if (fabsf(remainderf(atan2f(b->y - u->y, b->x - u->x) - u->angle, 6.2831853f)) > ARC_HALF) continue;
            drainShield(u, &u->arc, harm, ARC_REGEN, ARC_COOLDOWN);
        }
        return true;
    }
    return false;
}

// ---- status effects ------------------------------------------------------------------------------
static float unitSpeedMul(const Unit *u) { return (u->melt ? 0.8f : 1) * (u->sap ? 0.7f : 1) * (u->zap ? 0.7f : 1) * (u->hype ? 1.15f : 1) * (u->slowed ? u->slowed / 100.0f : 1); }
static float unitReloadMul(const Unit *u) { return (u->zap ? 0.6f : 1) * (u->hype ? 1.25f : 1); }
static float unitDamageMul(const Unit *u) { return u->hype ? 1.15f : 1; }

static void tickStatus(Unit *u) {                       // burning and melting go past the shields
    if (u->burn) { u->burn--; u->hp -= 0.167f; }
    if (u->melt) { u->melt--; u->hp -= 0.3f; }
    if (u->sap) u->sap--;
    if (u->zap) u->zap--;
    if (u->hype) u->hype--;
}

// What a unit's weapon leaves on what it hits.
static void afflict(Unit *u, int source) {
    if (source == UNIT_MACE) u->burn = 300;
    else if (source == UNIT_OXYNOE) u->burn = 240;
    else if (source == UNIT_ATRAX) u->melt = 120;
    else if (source == UNIT_SPIROCT || source == UNIT_ARKYID || source == UNIT_TOXOPID) u->sap = 180;
    else if (source == UNIT_NAVANAX) u->zap = 480;
}

// ---- suppression ---------------------------------------------------------------------------------
// Whether a navanax, quell or disrupt of the other side keeps the buildings here from healing.
static bool suppressed(Game *g, float x, float y, bool enemyBuilding) {
    int count;
    const Unit *list = teamUnits(g, !enemyBuilding, &count);
    for (int i = 0; i < count; i++) {
        float range = list[i].type == UNIT_NAVANAX || list[i].type == UNIT_QUELL ? 25 : list[i].type == UNIT_DISRUPT ? 40 : 0;
        if (range && hypotf(list[i].x - x, list[i].y - y) <= range) return true;
    }
    return false;
}

// ---- the abilities -------------------------------------------------------------------------------
// The damaged friendly building nearest to a point, within range: yours by cell, theirs by number.
static int hurtBuildingNear(Game *g, bool enemy, float x, float y, float range) {
    int best = -1;
    float near = range;
    if (enemy) {
        for (int i = 0; i < g->foeCount; i++) {
            const Foe *f = &g->foes[i];
            float d = hypotf(f->x + f->size * 0.5f - x, f->y + 1 - f->size * 0.5f - y);
            if (f->hp < f->max && d <= near) { near = d; best = i; }
        }
        return best;
    }
    int r = (int)range + 1;
    for (int cy = (int)y - r; cy <= (int)y + r; cy++)
        for (int cx = (int)x - r; cx <= (int)x + r; cx++) {
            if (!inside(g, cx, cy)) continue;
            int cell = cy * g->w + cx;
            if (g->damage[cell] <= 0 || g->kind[cell] == CELL_EMPTY) continue;
            float d = hypotf(cx + 0.5f - x, cy + 0.5f - y);
            if (d <= near) { near = d; best = cell; }
        }
    return best;
}

static void mendBuilding(Game *g, bool enemy, int which, float amount) {
    if (enemy) {
        Foe *f = &g->foes[which];
        f->hp = fminf(f->hp + amount, f->max);
    } else g->damage[which] = fmaxf(g->damage[which] - amount, 0);
}

// Point defense: the nearest shot or missile of the other side is worn down or destroyed.
static bool pointDefense(Game *g, const Unit *u, bool enemy, float damage, float range) {
    int goal = -1;
    float best = range;
    for (int i = 0; i < g->bulletCount; i++) {
        const Bullet *b = &g->bullets[i];
        if (b->enemy == enemy || !(b->damage > 0 || b->flak < 0)) continue;
        float d = hypotf(b->x - u->x, b->y - u->y);
        if (d < best) { best = d; goal = i; }
    }
    if (enemy)
        for (int i = 0; i < MAX_MISSILES; i++) {          // yours are the only missiles
            Missile *m = &g->missiles[i];
            if (m->life && hypotf(m->x - u->x, m->y - u->y) < best) { m->hp -= damage; flash(g, u->x, u->y, m->x, m->y); return true; }
        }
    if (goal < 0) return false;
    Bullet *b = &g->bullets[goal];
    float bx = b->x, by = b->y;
    if (b->damage > damage) b->damage -= damage;
    else g->bullets[goal] = g->bullets[--g->bulletCount];
    flash(g, u->x, u->y, bx, by);
    return true;
}

// The energy field of an aegires: zaps what is hostile and heals what is not, 25 at most.
static void energyField(Game *g, Unit *u, bool enemy) {
    const float range = 22.5f;
    int hits = 25, count;
    Unit *foes = teamUnits(g, !enemy, &count);
    for (int i = 0; i < count && hits; i++) {
        if (hypotf(foes[i].x - u->x, foes[i].y - u->y) > range) continue;
        hurtUnit(&foes[i], 40);
        foes[i].zap = 360;
        flash(g, u->x, u->y, foes[i].x, foes[i].y);
        hits--;
    }
    if (!enemy) {
        for (int i = 0; i < g->foeCount && hits; i++) {
            const Foe *f = &g->foes[i];
            float fx = f->x + f->size * 0.5f, fy = f->y + 1 - f->size * 0.5f;
            if (f->hp <= 0 || hypotf(fx - u->x, fy - u->y) > range) continue;
            flash(g, u->x, u->y, fx, fy);
            hurtFoe(g, i, 40);
            hits--;
        }
    } else
        for (int i = 0; i < g->defenseCount && hits; i++) {
            const Defense *d = &g->defenses[i];
            if (hypotf(d->x + 0.5f - u->x, d->y + 0.5f - u->y) > range) continue;
            flash(g, u->x, u->y, d->x + 0.5f, d->y + 0.5f);
            hurtBuilding(g, d->y * g->w + d->x, 40);
            hits--;
        }
    Unit *friends = teamUnits(g, enemy, &count);
    for (int i = 0; i < count && hits; i++) {
        float full = fullHealth(g, &friends[i], enemy);
        if (friends[i].hp >= full || hypotf(friends[i].x - u->x, friends[i].y - u->y) > range) continue;
        mendUnit(g, &friends[i], enemy, full * (friends[i].type == u->type ? 0.0075f : 0.015f));
        hits--;
    }
    int hurt = hurtBuildingNear(g, enemy, u->x, u->y, range);
    if (hurt >= 0 && hits && !suppressed(g, u->x, u->y, enemy))
        mendBuilding(g, enemy, hurt, (enemy ? g->foes[hurt].max : BLOCKS[toolOf(g->kind[hurt])].health) * 0.015f);
}

// A walker in deep water, tar or slag goes under, the bigger ones more slowly.
static void drown(Game *g, Unit *u) {
    int x = (int)u->x, y = (int)u->y;
    if (u->aloft || unitFlies(u->type) || unitSails(u->type) || unitHovers(u->type) || unitLegs(u->type) || !inside(g, x, y)) return;
    int tile = g->tiles[y * g->w + x];
    if (!(tile & 0x80) || !(tile & 0x60) || g->kind[y * g->w + x]) { u->sunk = 0; return; }
    int time = (tile & 0x40) && !(tile & 0x20) ? 200 : 230;
    if (++u->sunk >= time * fmaxf(1, UNIT_HIT[u->type] / 8)) u->hp = 0;
}

static void weatherOn(Game *g, Unit *u);
static void tickTeam(Game *g, bool enemy) {
    int count;
    Unit *list = teamUnits(g, enemy, &count);
    for (int i = 0; i < count; i++) {
        Unit *u = &list[i];
        unsigned t = g->pulse + i * 7;                    // not all on the same tick
        int bubble = bubbleOf(u->type);
        if (bubble >= 0 && u->shield < BUBBLES[bubble].max) u->shield = fminf(u->shield + BUBBLES[bubble].regen, BUBBLES[bubble].max);
        if (u->type == UNIT_TECTA && u->arc < ARC_MAX) u->arc = fminf(u->arc + ARC_REGEN, ARC_MAX);

        // repair fields
        float mend = 0, reach = 0;
        int every = 0;
        if (u->type == UNIT_NOVA) { mend = 20; every = 120; reach = 12.5f; }
        else if (u->type == UNIT_POLY) { mend = 5; every = 480; reach = 6.25f; }
        else if (u->type == UNIT_OCT) { mend = 130; every = 120; reach = 17.5f; }
        if (every && t % every == 0)
            for (int k = 0; k < count; k++)
                if (hypotf(list[k].x - u->x, list[k].y - u->y) <= reach) mendUnit(g, &list[k], enemy, mend);

        // shield regen fields
        float give = 0, cap = 0;
        every = 0;
        if (u->type == UNIT_PULSAR) { give = 20; cap = 40; every = 300; }
        else if (u->type == UNIT_BRYDE) { give = 20; cap = 40; every = 240; }
        else if (u->type == UNIT_SCEPTER) { give = 25; cap = 250; every = 60; }
        if (every && t % every == 0)
            for (int k = 0; k < count; k++) {
                Unit *o = &list[k];
                if (o->shield < cap && hypotf(o->x - u->x, o->y - u->y) <= 7.5f) o->shield = fminf(o->shield + give, cap);
            }

        if (u->type == UNIT_OXYNOE && t % 360 == 0)       // overclock all around
            for (int k = 0; k < count; k++)
                if (hypotf(list[k].x - u->x, list[k].y - u->y) <= 7.5f) list[k].hype = 360;

        if (u->type == UNIT_AEGIRES && t % 65 == 0) energyField(g, u, enemy);

        // point defense
        if (u->type == UNIT_OXYNOE && t % 9 == 0) pointDefense(g, u, enemy, 17, 12.5f);
        else if (u->type == UNIT_CLEROI && t % 9 == 0) pointDefense(g, u, enemy, 28.5f, 12.5f);
        else if (u->type == UNIT_AEGIRES && t % 2 == 0) pointDefense(g, u, enemy, 30, 22.5f);

        // repair beams
        float beam = u->type == UNIT_VELA ? 2.8f : u->type == UNIT_RETUSA ? 0.75f : u->type == UNIT_CYERCE ? 1.4f : 0;
        if (beam) {
            float range = u->type == UNIT_CYERCE ? 16 : 15;
            Unit *worst = NULL;
            float missing = 0;
            for (int k = 0; k < count; k++) {
                float lack = fullHealth(g, &list[k], enemy) - list[k].hp;
                if (k != i && lack > missing && hypotf(list[k].x - u->x, list[k].y - u->y) <= range) { missing = lack; worst = &list[k]; }
            }
            if (worst) {
                mendUnit(g, worst, enemy, beam);
                if (t % 20 == 0) flash(g, u->x, u->y, worst->x, worst->y);
            } else {
                int hurt = hurtBuildingNear(g, enemy, u->x, u->y, range);
                if (hurt >= 0 && !suppressed(g, u->x, u->y, enemy)) mendBuilding(g, enemy, hurt, beam);
            }
        }
        tickStatus(u);
        drown(g, u);
        weatherOn(g, u);
    }
}

static void tickAbilities(Game *g) {
    g->pulse++;
    tickTeam(g, false);
    tickTeam(g, true);
}

// ---- weapons -------------------------------------------------------------------------------------
// A unit fires: its statuses weigh on the damage, part of which spreads around where it lands.
static void unitShot(Game *g, Unit *u, float tx, float ty, float damage, int target, bool enemy) {
    const UnitStats *s = &UNITS[u->type];
    int before = g->bulletCount;
    damage *= unitDamageMul(u);
    float share = UNIT_SPLASH[u->type][0], radius = UNIT_SPLASH[u->type][1];
    shoot(g, u->x, u->y, tx, ty, s->shot, damage * (1 - share), target, enemy, u->type == UNIT_MACE);
    if (g->bulletCount == before) return;
    Bullet *b = &g->bullets[before];
    b->source = u->type + 1;
    b->splash = damage * share;
    b->radius = radius;
    // sap weapons feed their shooter
    float sap = u->type == UNIT_SPIROCT ? 0.5f : u->type == UNIT_ARKYID ? 0.85f : 0;
    if (sap) mendUnit(g, u, enemy, damage * sap);
}

// Where an enemy unit's shot lands: its splash, on your units, your drone and your buildings.
static void splashYours(Game *g, const Bullet *b) {
    for (int i = 0; i < g->allyCount; i++)
        if (hypotf(g->allies[i].x - b->x, g->allies[i].y - b->y) <= b->radius + 0.5f) {
            hurtUnit(&g->allies[i], b->splash);
            afflict(&g->allies[i], b->source - 1);
        }
    if (!g->drone.respawn && hypotf(g->drone.x - b->x, g->drone.y - b->y) <= b->radius) {
        g->drone.hp -= b->splash;
        if (g->drone.hp <= 0) { g->drone.respawn = 180; g->drone.carried = 0; }
    }
    int r = (int)b->radius + 1;
    bool core = false;
    for (int y = (int)b->y - r; y <= (int)b->y + r; y++)
        for (int x = (int)b->x - r; x <= (int)b->x + r; x++) {
            if (!inside(g, x, y) || hypotf(x + 0.5f - b->x, y + 0.5f - b->y) > b->radius) continue;
            int cell = y * g->w + x;
            if (isCore(g, x, y)) core = true;
            else if (g->kind[cell] != CELL_EMPTY && anchor(g, cell) == cell) hurtBuilding(g, cell, b->splash);
        }
    if (core) hurtBuilding(g, g->coreY * g->w + g->coreX, b->splash);
}

// A quad's bomb also mends its own side's buildings.
static void bombHeals(Game *g, const Bullet *b) {
    if (b->source - 1 != UNIT_QUAD) return;
    for (int tries = 0; tries < 24; tries++) {
        int hurt = hurtBuildingNear(g, b->enemy, b->x, b->y, b->radius);
        if (hurt < 0 || suppressed(g, b->x, b->y, b->enemy)) return;
        mendBuilding(g, b->enemy, hurt, (b->enemy ? g->foes[hurt].max : BLOCKS[toolOf(g->kind[hurt])].health) * 0.15f);
    }
}
