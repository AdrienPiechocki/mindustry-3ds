// The later turrets: liquid jets, the tractor beam, point defence, heavy shells and beams.
// Included by combat.inc. GPL-3.0.
// The last enemy takes the place of one that is gone, with what is on it.
static void removeUnit(Game *g, int i) {
    g->units[i] = g->units[--g->unitCount];
    g->unitId[i] = g->unitId[g->unitCount]; g->unitId[g->unitCount] = 0;
    g->soak[i] = g->soak[g->unitCount];
    g->soak[g->unitCount] = 0;
}

// What a liquid does to what it wets, for two seconds: water and cryofluid slow, oil tars, slag burns.
#define SOAK_TICKS 120
static void soak(Game *g, const Unit *u, int fluid) { g->soak[u - g->units] = fluid << 8 | SOAK_TICKS; }

static void spill(Game *g, int x, int y, int fluid) {
    if (!inside(g, x, y)) return;
    int cell = y * g->w + x, at = 0;
    for (int i = 0; i < MAX_PUDDLES; i++) {                  // the same puddle, or the driest one
        if (g->puddles[i].cell == cell && g->puddles[i].ticks) { at = i; break; }
        if (g->puddles[i].ticks < g->puddles[at].ticks) at = i;
    }
    g->puddles[at] = (Puddle){.cell = cell, .fluid = fluid, .ticks = 300};
}

static void unitsGone(Game *g) {
    for (int i = 0; i < g->unitCount; i++) {
        if (g->units[i].hp > 0) continue;
        Unit dead = g->units[i];
        removeUnit(g, i--);
        unitDied(g, &dead);
    }
}

static Unit *closest(Game *g, float x, float y, float range, bool air, bool ground) {
    Unit *found = NULL;
    if (forced) return hypotf(forced->x - x, forced->y - y) < range ? forced : NULL;
    for (int i = 0; i < g->unitCount; i++) {
        if (unitFlies(g->units[i].type) ? !air : !ground) continue;
        float d = hypotf(g->units[i].x - x, g->units[i].y - y);
        if (d < range) { range = d; found = &g->units[i]; }
    }
    return found;
}

// How far along a line from (x, y) a unit stands, or -1 when the line misses it.
static float onLine(const Unit *u, float x, float y, float angle, float length, float width) {
    float dx = u->x - x, dy = u->y - y, along = dx * cosf(angle) + dy * sinf(angle), aside = dy * cosf(angle) - dx * sinf(angle);
    return along >= 0 && along <= length && fabsf(aside) <= width ? along : -1;
}

static void flash(Game *g, float x, float y, float tx, float ty) {      // a shot only for show
    int before = g->bulletCount;
    shoot(g, x, y, tx, ty, 3.0f, 0, -1, true, false);
    if (g->bulletCount > before) g->bullets[before].target = -1;
}

// Water makes a turret reload faster.
static void coolDown(Game *g, Defense *t, int kind) {
    float use = 0, more = 0;
    #define COOL(cell, name) if (kind == cell) { use = name##_COOLANT; more = name##_COOLING; }
    COOL(CELL_SWARMER, SWARMER) COOL(CELL_CYCLONE, CYCLONE) COOL(CELL_SPECTRE, SPECTRE)
    COOL(CELL_MELTDOWN, MELTDOWN) COOL(CELL_FORESHADOW, FORESHADOW)
    #undef COOL
    int at = t->y * g->w + t->x;
    if (use <= 0 || t->reload <= 0 || coolantOf(g->fluid[at]) <= 0 || g->liquid[at] < use) return;
    g->liquid[at] -= use;
    t->from += (int)(1000 * more * coolantOf(g->fluid[at]));
    for (; t->from >= 1000; t->from -= 1000) if (t->reload > 0) t->reload--;
}

static void tickBig(Game *g, Defense *t, int kind) {
    int at = t->y * g->w + t->x, size = gameSize(kind - 1), who = (int)(t - g->defenses);
    float cx = t->x + size * 0.5f, cy = t->y + 1 - size * 0.5f, power = t->item / 1000.0f;
    const FoeTurret *turn = turretOf(kind);
    if (t->reload > 0 && kind != CELL_PARALLAX) t->reload--;
    coolDown(g, t, kind);

    if (kind == CELL_WAVE || kind == CELL_TSUNAMI) {      // a jet that shoves enemies back
        bool big = kind == CELL_TSUNAMI;
        Unit *u = closest(g, cx, cy, big ? TSUNAMI_RANGE : WAVE_RANGE, true, true);
        if (!u || !aim(&t->angle, atan2f(u->y - cy, u->x - cx), turn) || t->reload || g->liquid[at] < 1) return;
        g->liquid[at] -= 1;
        t->reload = big ? TSUNAMI_RELOAD : WAVE_RELOAD;
        float push = big ? 0.06f : 0.03f;
        u->x += cosf(t->angle) * push; u->y += sinf(t->angle) * push;
        if (big) hurtUnit(u, 0.4f);
        if (g->fluid[at] == FLUID_SLAG) u->hp -= big ? 4.75f : 4;
        soak(g, u, g->fluid[at]);
        if (!unitFlies(u->type)) spill(g, (int)u->x, (int)u->y, g->fluid[at]);
        flash(g, cx, cy, u->x, u->y);
        unitsGone(g);
        return;
    }
    if (kind == CELL_PARALLAX) {                          // drags flyers in, hurting them
        t->progress = 0;
        Unit *u = closest(g, cx, cy, PARALLAX_RANGE, true, false);
        if (!u || power <= 0 || !aim(&t->angle, atan2f(u->y - cy, u->x - cx), turn)) return;
        float away = hypotf(u->x - cx, u->y - cy);
        if (away > 1) { u->x -= (u->x - cx) / away * 0.04f * power; u->y -= (u->y - cy) / away * 0.04f * power; }
        u->hp -= PARALLAX_DAMAGE * power;
        t->progress = away;                               // length of the beam, for the screen
        unitsGone(g);
        return;
    }
    if (kind == CELL_SEGMENT) {                           // shoots enemy bullets out of the air
        if (t->reload || power <= 0) return;
        Bullet *near = NULL;
        float best = SEGMENT_RANGE;
        for (int i = 0; i < g->bulletCount; i++) {
            Bullet *b = &g->bullets[i];
            float d = hypotf(b->x - cx, b->y - cy);
            if (b->enemy && b->damage > 0 && d < best) { best = d; near = b; }
        }
        if (!near) return;
        t->angle = atan2f(near->y - cy, near->x - cx);
        float x = near->x, y = near->y;
        near->damage -= SEGMENT_DAMAGE;
        if (near->damage <= 0) *near = g->bullets[--g->bulletCount];
        t->reload = (int)(SEGMENT_RELOAD / power) + 1;
        flash(g, cx, cy, x, y);
        return;
    }
    if (kind == CELL_MELTDOWN) {                          // charges, then holds a beam for a while
        Unit *u = closest(g, cx, cy, MELTDOWN_RANGE, true, true), building;
        if (!u && nearestFoe(g, who, cx, cy, MELTDOWN_RANGE, &building)) u = &building;
        if (t->from < 0) t->from = 0;
        if (t->ammo > 0) {                                // ammo: ticks of beam left
            t->ammo--;
            if (u) aim(&t->angle, atan2f(u->y - cy, u->x - cx), turn);
            if (t->ammo % 5 == 0) {
                for (int i = 0; i < g->unitCount; i++)
                    if (onLine(&g->units[i], cx, cy, t->angle, MELTDOWN_RANGE, 1.1f) >= 0) hurtUnit(&g->units[i], MELTDOWN_DAMAGE);
                for (int i = g->foeCount - 1; i >= 0; i--) {
                    Unit mid = {.x = g->foes[i].x + g->foes[i].size * 0.5f, .y = g->foes[i].y + 1 - g->foes[i].size * 0.5f};
                    if (onLine(&mid, cx, cy, t->angle, MELTDOWN_RANGE, 0.6f + g->foes[i].size * 0.5f) >= 0) hurtFoe(g, i, MELTDOWN_DAMAGE);
                }
                unitsGone(g);
            }
            if (!t->ammo) t->progress = 0;
            return;
        }
        if (!u || power <= 0 || !aim(&t->angle, atan2f(u->y - cy, u->x - cx), turn)) return;
        t->progress += power;
        if (t->progress >= MELTDOWN_RELOAD) { t->ammo = MELTDOWN_DURATION; sound(g, TURRET_SOUND[turn - FOE_TURRETS], cx, cy); }
        return;
    }
    if (kind == CELL_FORESHADOW) {                        // one huge shot at the toughest enemy
        Unit *u = NULL;
        for (int i = 0; i < g->unitCount; i++)
            if (hypotf(g->units[i].x - cx, g->units[i].y - cy) < FORESHADOW_RANGE && (!u || g->units[i].hp > u->hp)) u = &g->units[i];
        Unit building;
        if (!u && nearestFoe(g, who, cx, cy, FORESHADOW_RANGE, &building)) u = &building;
        if (forced) u = hypotf(forced->x - cx, forced->y - cy) < FORESHADOW_RANGE ? forced : NULL;
        if (t->progress < FORESHADOW_RELOAD) t->progress += power;
        if (!u || !aim(&t->angle, atan2f(u->y - cy, u->x - cx), turn)) return;
        if (t->progress < FORESHADOW_RELOAD || t->ammo < FORESHADOW_AMMO_PER_SHOT) return;
        t->progress = 0;
        t->ammo -= FORESHADOW_AMMO_PER_SHOT;
        sound(g, TURRET_SOUND[turn - FOE_TURRETS], cx, cy);
        flash(g, cx, cy, u->x, u->y);
        if (u == &building) {
            int foe = g->foeAt[(int)building.y * g->w + (int)building.x];
            if (foe) hurtFoe(g, foe - 1, FORESHADOW_DAMAGE);
            return;
        }
        float left = FORESHADOW_DAMAGE, done = -1;        // goes through them in order until it is spent
        while (left > 0) {
            Unit *next = NULL;
            float best = 1e9f;
            for (int i = 0; i < g->unitCount; i++) {
                float along = onLine(&g->units[i], cx, cy, t->angle, FORESHADOW_RANGE, 0.9f);
                if (along > done && along < best) { best = along; next = &g->units[i]; }
            }
            if (!next) break;
            float had = next->hp;
            hurtUnit(next, left);
            left -= had;
            done = best;
        }
        unitsGone(g);
        return;
    }
    // swarmer, cyclone and spectre: shells
    int count, max;
    const ShellDef *a = shellList(kind, &count, &max);
    while (t->held[0] && a->item != t->held[0]) a++;
    float range = kind == CELL_SWARMER ? SWARMER_RANGE : kind == CELL_CYCLONE ? CYCLONE_RANGE : SPECTRE_RANGE;
    Unit *u = closest(g, cx, cy, range, true, true), building;
    if (!u && nearestFoe(g, who, cx, cy, range, &building)) u = &building;
    if (!u) { t->progress = 0; return; }
    float lead = hypotf(u->x - cx, u->y - cy) / a->speed;
    float ax = u->x + u->vx * lead, ay = u->y + u->vy * lead;
    if (!aim(&t->angle, atan2f(ay - cy, ax - cx), turn) || t->reload || t->ammo <= 0) return;
    float angle = t->angle + scatterBy(g, turn->spread), away = hypotf(ax - cx, ay - cy);
    int before = g->bulletCount;
    shoot(g, cx, cy, cx + cosf(angle) * away, cy + sinf(angle) * away, a->speed, a->damage, -1, false, false);
    if (g->bulletCount == before) return;
    Bullet *b = &g->bullets[before];
    b->ttl = (int)(range / a->speed) + 1;
    b->homing = a->homing;
    b->splash = a->splash; b->radius = a->radius;
    b->frags = a->frags; b->fragDamage = a->fragDamage;
    b->pierce = a->pierce - 1;
    sound(g, TURRET_SOUND[turn - FOE_TURRETS], cx, cy);
    if (kind == CELL_SWARMER) {                           // four rockets in a row, one shell of ammunition
        if (t->progress <= 0) { t->progress = SWARMER_SHOTS; t->ammo--; }
        t->progress -= 1;
        t->reload = t->progress > 0 ? 5 : a->reload;
    } else { t->ammo--; t->reload = a->reload; }
}

// What a heavy shell does around the point it strikes.
static void shellBurst(Game *g, const Bullet *b) {
    if (b->radius > 0) {
        for (int i = 0; i < g->unitCount; i++)
            if (hypotf(g->units[i].x - b->x, g->units[i].y - b->y) <= b->radius) hurtUnit(&g->units[i], b->splash);
        blastFoes(g, b->x, b->y, b->radius, b->splash);
    }
    float x = b->x, y = b->y, harm = b->fragDamage;
    for (int i = 0, n = b->frags; i < n; i++) {
        float angle = scatterBy(g, 3.14159265f);
        int before = g->bulletCount;
        shoot(g, x, y, x + cosf(angle), y + sinf(angle), 0.4f, harm, -1, false, false);
        if (g->bulletCount > before) g->bullets[before].ttl = 8;
    }
}

// Mines shock the walking enemy that steps on them, and wear out doing it.
static bool tickMine(Game *g, Defense *m) {
    if (m->reload > 0) { m->reload--; return false; }
    for (int i = 0; i < g->unitCount; i++) {
        Unit *u = &g->units[i];
        if (unitFlies(u->type) || (int)u->x != m->x || (int)u->y != m->y) continue;
        hurtUnit(u, MINE_DAMAGE);
        sound(g, SND_SHOOT_ARC, m->x, m->y);
        m->reload = MINE_COOLDOWN;
        unitsGone(g);
        int before = g->defenseCount;
        hurtBuilding(g, m->y * g->w + m->x, 7);
        return g->defenseCount < before;
    }
    return false;
}

// Walls that answer back: false when the shot was sent back instead of landing.
static bool wallTakes(Game *g, Bullet *b) {
    int x = b->target % g->w, y = b->target / g->w, kind = g->kind[b->target];
    float roll = (scatterBy(g, 1) + 1) / 2;
    if ((kind == CELL_PHWALL || kind == CELL_PHBIG) && !isCore(g, x, y) && roll * b->damage < PHASE_DEFLECT) {
        b->enemy = false; b->flame = false; b->target = -1; b->flak = 0; b->homing = 0;
        b->vx = -b->vx; b->vy = -b->vy; b->ttl = 30;
        b->splash = b->radius = b->fragDamage = 0; b->frags = b->pierce = 0;
        b->x += b->vx * 2; b->y += b->vy * 2;
        return false;
    }
    if ((kind == CELL_SUWALL || kind == CELL_SUBIG) && !isCore(g, x, y) && roll < SURGE_LIGHTNING_CHANCE) {
        Unit *u = closest(g, x + 0.5f, y + 0.5f, 6, false, true);
        if (u) { hurtUnit(u, SURGE_LIGHTNING_DAMAGE); flash(g, x + 0.5f, y + 0.5f, u->x, u->y); }
    }
    return true;
}
