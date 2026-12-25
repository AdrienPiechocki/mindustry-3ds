// Doors, mines, projectors and repairers. Included by game.c. GPL-3.0.
static bool isDoor(int kind) { return kind == CELL_DOOR || kind == CELL_BIGDOOR || kind == CELL_BLASTDOOR; }

// Transport lines and mines lie under the bullets and can be walked over, as can an open door.
static bool solidAt(const Game *g, int cell) {
    int kind = g->kind[cell];
    if (kind == CELL_EMPTY || !BLOCKS[toolOf(kind)].solid) return false;
    return !isDoor(kind) || !g->defenses[g->index[cell]].item;
}

static float boostOf(const Game *g, int cell) { return 1 + g->boost[cell] / 100.0f; }

// Overdrive: every block in range works faster while the projector has power.
static void applyBoost(Game *g, const Defense *p, int range, int percent) {
    int size = sizeOf(g->kind[p->y * g->w + p->x]);
    float cx = p->x + size * 0.5f, cy = p->y + 1 - size * 0.5f;
    for (int y = (int)cy - range - 1; y <= (int)cy + range + 1; y++)
        for (int x = (int)cx - range - 1; x <= (int)cx + range + 1; x++) {
            if (!inside(g, x, y) || hypotf(x + 0.5f - cx, y + 0.5f - cy) > range) continue;
            int cell = y * g->w + x;
            if (g->kind[cell] != CELL_EMPTY && g->boost[anchor(g, cell)] < percent) g->boost[anchor(g, cell)] = percent;
        }
}

static void clearBoosts(Game *g) {
    for (int i = 0; i < g->defenseCount; i++) g->boost[g->defenses[i].y * g->w + g->defenses[i].x] = 0;
    for (int i = 0; i < g->drillCount; i++) g->boost[g->drills[i].y * g->w + g->drills[i].x] = 0;
    for (int i = 0; i < g->conveyorCount; i++) g->boost[g->conveyors[i].y * g->w + g->conveyors[i].x] = 0;
}

// The items a projector feeds on: one every `ticks`, and true while it lasts.
static bool fuelled(Defense *d, bool both, int ticks) {
    if (d->reload > 0) { d->reload--; return true; }
    if (!d->held[ITEM_PHASE] || (both && !d->held[ITEM_SILICON])) return false;
    d->held[ITEM_PHASE]--;
    if (both) d->held[ITEM_SILICON]--;
    d->reload = ticks;
    return true;
}

static void mendAround(Game *g, const Defense *m, float range, float part) {
    if (suppressed(g, m->x + 0.5f, m->y + 0.5f, false)) return;
    int r = (int)range + 1;
    for (int y = m->y - r; y <= m->y + r; y++)
        for (int x = m->x - r; x <= m->x + r; x++) {
            if (!inside(g, x, y) || hypotf(x - m->x, y - m->y) > range) continue;
            int cell = y * g->w + x;
            if (g->kind[cell] == CELL_EMPTY || anchor(g, cell) != cell || g->damage[cell] <= 0) continue;
            float healed = g->damage[cell] - BLOCKS[toolOf(g->kind[cell])].health * part;
            g->damage[cell] = healed > 0 ? healed : 0;
        }
}

// Repair the most hurt of your units in range, the drone included.
static void repairUnits(Game *g, Defense *d, float cx, float cy, float range, float speed) {
    Unit *worst = NULL;
    float missing = 0;
    for (int i = 0; i < g->allyCount; i++) {
        Unit *u = &g->allies[i];
        float lack = unitHealth(u->type, u->effect) - u->hp;
        if (lack > missing && hypotf(u->x - cx, u->y - cy) <= range) { missing = lack; worst = u; }
    }
    if (worst) {
        worst->hp += speed < missing ? speed : missing;
        d->angle = atan2f(worst->y - cy, worst->x - cx);
    } else if (!g->drone.respawn && g->drone.hp < DRONE_HEALTH && hypotf(g->drone.x - cx, g->drone.y - cy) <= range) {
        g->drone.hp += speed;
        if (g->drone.hp > DRONE_HEALTH) g->drone.hp = DRONE_HEALTH;
        d->angle = atan2f(g->drone.y - cy, g->drone.x - cx);
    }
}

// Erekir's towers: each burns its own gas while it works; progress paces it.
static bool towerGas(Game *g, const Defense *d, int fluid, float amount) {
    int cell = d->y * g->w + d->x;
    if (g->fluid[cell] != fluid || g->liquid[cell] < amount) return false;
    g->liquid[cell] -= amount;
    return true;
}

static void finishBuilding(Game *g, int cell);
static void tickTower(Game *g, Defense *d, int kind) {
    float share = d->item / 1000.0f;                      // the power it gets
    if (share <= 0) return;
    float cx = d->x + gameSize(kind - 1) * 0.5f, cy = d->y + 1 - gameSize(kind - 1) * 0.5f;
    if (kind == CELL_UNITTOWER) {
        bool hurt = false;
        for (int i = 0; i < g->allyCount; i++) {
            Unit *u = &g->allies[i];
            float full = unitHealth(u->type, u->effect);
            if (u->hp < full && hypotf(u->x - cx, u->y - cy) <= UNITTOWER_RANGE) hurt = true;
        }
        if (!hurt || !towerGas(g, d, FLUID_OZONE, UNITTOWER_USE * share)) return;
        for (int i = 0; i < g->allyCount; i++) {
            Unit *u = &g->allies[i];
            if (hypotf(u->x - cx, u->y - cy) <= UNITTOWER_RANGE)
                u->hp = fminf(u->hp + UNITTOWER_HEAL * share, unitHealth(u->type, u->effect));
        }
    } else if (kind == CELL_REGEN) {
        if (!towerGas(g, d, FLUID_HYDROGEN, REGEN_USE * share) || (d->progress += share) < 30) return;
        d->progress -= 30;
        if (suppressed(g, cx, cy, false)) return;
        for (int y = d->y - 1 - REGEN_RANGE / 2; y <= d->y - 1 + REGEN_RANGE / 2; y++)
            for (int x = d->x + 1 - REGEN_RANGE / 2; x <= d->x + 1 + REGEN_RANGE / 2; x++) {
                if (!inside(g, x, y)) continue;
                int cell = y * g->w + x;
                if (g->kind[cell] == CELL_EMPTY || anchor(g, cell) != cell || g->damage[cell] <= 0) continue;
                float left = g->damage[cell] - BLOCKS[toolOf(g->kind[cell])].health * REGEN_HEAL * 30;
                g->damage[cell] = left > 0 ? left : 0;
            }
    } else if (kind == CELL_BUILDTOWER) {
        for (int i = 0; i < g->pendingCount; i++) {
            int cell = g->pending[i];
            if (!g->todo[cell] || hypotf(cell % g->w + 0.5f - cx, cell / g->w + 0.5f - cy) > BUILDTOWER_RANGE) continue;
            if (!towerGas(g, d, FLUID_NITROGEN, BUILDTOWER_USE * share)) return;
            for (d->progress += BUILDTOWER_SPEED * share; d->progress >= 1 && g->todo[cell]; d->progress -= 1)
                if (--g->todo[cell] == 0) finishBuilding(g, cell);
            return;
        }
    } else if (kind == CELL_SHOCKTOWER) {                 // wears down every shot coming in
        if (d->progress < SHOCKTOWER_RELOAD) d->progress += share;
        if (d->progress < SHOCKTOWER_RELOAD) return;
        bool near = false;
        for (int i = 0; i < g->bulletCount; i++)
            near = near || (g->bullets[i].enemy && g->bullets[i].damage > 0
                            && hypotf(g->bullets[i].x - cx, g->bullets[i].y - cy) <= SHOCKTOWER_RANGE);
        if (!near || !towerGas(g, d, FLUID_CYANOGEN, SHOCKTOWER_USE * SHOCKTOWER_RELOAD)) return;
        d->progress = 0;
        for (int i = 0; i < g->bulletCount; i++) {
            Bullet *b = &g->bullets[i];
            if (!b->enemy || b->damage <= 0 || hypotf(b->x - cx, b->y - cy) > SHOCKTOWER_RANGE) continue;
            if (b->damage > SHOCKTOWER_DAMAGE) b->damage -= SHOCKTOWER_DAMAGE;
            else g->bullets[i--] = g->bullets[--g->bulletCount];
        }
    }
}

// The force projector's shield: false once it is broken. progress is the damage it has taken.
static bool shieldUp(const Game *g, const Defense *d) {
    return g->kind[d->y * g->w + d->x] == CELL_FORCE && !d->next && d->item > 0 && !g->todo[d->y * g->w + d->x];
}

// An enemy shot entering a shield is stopped there.
static bool absorbed(Game *g, const Bullet *b) {
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        if (!shieldUp(g, d)) continue;
        if (hypotf(b->x - d->x - 1.5f, b->y - d->y + 0.5f) > FORCE_RADIUS) continue;
        d->progress += b->damage;
        if (d->progress >= FORCE_HEALTH + (d->reload ? 400 : 0)) d->next = 1;     // broken until it cools
        return true;
    }
    return false;
}

static void tickDefense(Game *g, Defense *d, int kind) {
    int cell = d->y * g->w + d->x;
    float share = d->item / 1000.0f, size = sizeOf(kind);
    float cx = d->x + size * 0.5f, cy = d->y + 1 - size * 0.5f;
    if (kind == CELL_MENDPRO) {
        bool phase = share > 0 && fuelled(d, false, MENDPRO_USE);
        d->progress += share;
        if (d->progress >= MENDPRO_RELOAD) {
            d->progress = 0;
            mendAround(g, d, MENDPRO_RANGE + (phase ? 6.25f : 0), MENDPRO_HEAL + (phase ? 0.15f : 0));
        }
    } else if (kind == CELL_OVERDRIVE || kind == CELL_DOME) {
        bool dome = kind == CELL_DOME;
        bool phase = share > 0 && fuelled(d, dome, dome ? DOME_USE : OVERDRIVE_USE);
        if (share <= 0 || (dome && !phase)) return;
        applyBoost(g, d, (int)(dome ? DOME_RANGE : OVERDRIVE_RANGE),
                   (int)(share * (dome ? DOME_BOOST : OVERDRIVE_BOOST + (phase ? OVERDRIVE_PHASE : 0))));
    } else if (kind == CELL_FORCE) {
        d->reload = d->held[ITEM_PHASE] > 0;                 // phase fabric: a stronger shield
        if (d->reload && ++d->from >= 600) { d->from = 0; d->held[ITEM_PHASE]--; }
        float cool = coolantOf(g->fluid[cell]) > 0 && g->liquid[cell] >= 0.1f && d->progress > 0 ? 1.5f : 1;
        if (cool > 1) g->liquid[cell] -= 0.1f;
        if (d->progress > 0) d->progress -= (d->next ? 0.35f : 1.75f) * cool;
        if (d->progress <= 0) { d->progress = 0; d->next = 0; }
    } else if (kind == CELL_REPAIR && share > 0) repairUnits(g, d, cx, cy, POINT_RANGE, POINT_SPEED * share * boostOf(g, cell));
    else if (kind == CELL_REPAIRTURRET && share > 0) repairUnits(g, d, cx, cy, REPAIRTURRET_RANGE, REPAIRTURRET_SPEED * share * boostOf(g, cell));
}
