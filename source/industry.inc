// Factories driven by a recipe, far pipes and pumps, and the heavy power blocks. Included by game.c. GPL-3.0.
static const Recipe *recipeOf(int kind) { return kind != CELL_EMPTY && RECIPE_OF[kind - 1] >= 0 ? &RECIPES[RECIPE_OF[kind - 1]] : NULL; }
bool isCrafter(int kind) { return recipeOf(kind) != NULL; }
static bool makesItems(int kind) { const Recipe *r = recipeOf(kind); return r && (r->out != ITEM_NONE || r->results); }
static bool makesLiquid(int kind) {
    const Recipe *r = recipeOf(kind);
    return r && (r->made != FLUID_NONE || r->extra != FLUID_NONE);
}

static void hurtBuilding(Game *g, int cell, float damage);
static void sound(Game *g, int id, float x, float y);

// A recipe takes what it needs from belts, up to twice a batch and a little more.
static bool recipeTakes(Defense *k, const Recipe *r, int item) {
    for (int i = 0; i < 4; i++)
        if (r->in[i] == item && k->held[item] < 2 * r->need[i] + 4) { k->held[item]++; return true; }
    return false;
}

// Give what a block holds of one liquid to the pipes all around it.
static void pourAround(Game *g, int cell, int x, int y, bool level) {
    int size = sizeOf(g->kind[cell]);
    for (int i = 0; i < 4 * size && g->liquid[cell] > 0; i++) {
        int side = i / size, along = i % size;
        int tx = side == 0 ? x + size : side == 2 ? x - 1 : x + along, ty = side == 1 ? y + 1 : side == 3 ? y - size : y - along;
        pour(g, cell, tx, ty, side, level);
    }
}

// The electrolyzer: ozone leaves by the left side, or for whatever wants it; hydrogen by the other three.
static void pourTwo(Game *g, Defense *k, int cell, const Recipe *r) {
    int size = sizeOf(g->kind[cell]), main = g->fluid[cell];
    float kept = 0;
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {
            kept = g->liquid[cell];
            g->fluid[cell] = r->extra;
            g->liquid[cell] = k->held[1] / 100.0f;
        }
        for (int i = 0; i < 4 * size && g->liquid[cell] > 0.001f; i++) {
            int side = i / size, along = i % size;
            int x = side == 0 ? k->x + size : side == 2 ? k->x - 1 : k->x + along, y = side == 1 ? k->y + 1 : side == 3 ? k->y - size : k->y - along;
            const Recipe *to = inside(g, x, y) ? recipeOf(g->kind[y * g->w + x]) : NULL;
            if (pass ? side != 2 && !(to && to->fluid == r->extra) : side == 2) continue;
            pour(g, cell, x, y, side, false);
        }
    }
    k->held[1] = (int)(g->liquid[cell] * 100);
    g->liquid[cell] = kept;
    g->fluid[cell] = main;
}

static int sandUnder(const Game *g, const Defense *k, int size) {
    int tiles = 0;
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++) tiles += (g->tiles[(k->y + dy) * g->w + k->x + dx] & TILE_ITEM) == ITEM_SAND;
    return tiles;
}

// progress counts ticks, reload paces the output. A block with liquid going in and liquid coming out
// keeps what comes in apart, in held[0], in hundredths.
static void tickRecipe(Game *g, Defense *k, int kind) {
    const Recipe *r = recipeOf(kind);
    int cell = k->y * g->w + k->x;
    float rate = (r->power > 0 ? k->angle : 1) * boostOf(g, cell);    // angle: share of the power it gets
    if (r->heat) {                                                // queued[1]: the heat it receives
        float share = k->queued[1] / (float)r->heat;
        rate *= share > 4 ? 4 : share;
    }
    bool both = r->made && r->fluid;
    bool ready = k->item <= (r->results ? 0 : 10);
    for (int i = 0; i < 4; i++) if (r->in[i] && k->held[r->in[i]] < r->need[i]) ready = false;
    float use = r->use * rate;
    if (r->fluid) {
        float have = both ? k->held[0] / 100.0f : g->fluid[cell] == r->fluid ? g->liquid[cell] : 0;
        if (have < use || use <= 0) ready = false;
    }
    int made = r->made, wet = 0;
    if (kind == CELL_ERPUMP) {                                    // what it draws is what lies under it
        made = FLUID_NONE;
        for (int dy = -1; dy <= 0; dy++)
            for (int dx = 0; dx < 2; dx++) {
                int under = floorFluid(g->tiles[(k->y + dy) * g->w + k->x + dx]);
                if (under && (!made || under == made)) { made = under; wet++; }
            }
    }
    if (made) {
        if (g->liquid[cell] >= r->hold || (g->liquid[cell] > 0.001f && g->fluid[cell] != made)) ready = false;
    }
    if (r->gives) k->queued[0] = ready && rate > 0 ? (uint8_t)(r->gives * (rate > 1 ? 1 : rate) + 0.5f) : 0;
    if (ready && rate > 0) {
        if (r->fluid) {
            if (both) k->held[0] -= (int)(use * 100);
            else g->liquid[cell] -= use;
        }
        if (r->made) {                                            // a steady flow
            float yield = r->rate * rate;
            if (g->kind[cell] == CELL_WEXTRACTOR) yield *= skyWater(g);
            if (kind == CELL_VCONDENSER) yield *= vents(g, k->x, k->y) / 9.0f;
            if (kind == CELL_EXTRACTOR) yield *= sandUnder(g, k, 3) / 9.0f * 0.7f;
            if (kind == CELL_ERPUMP) yield *= wet;
            g->liquid[cell] += yield;
            g->fluid[cell] = made;
            if (r->extra && k->held[1] < r->hold * 100) k->held[1] += (int)(r->extra_rate * rate * 100 + 0.5f);
        }
        if (r->ticks && (k->progress += rate) >= r->ticks) {
            k->progress = 0;
            for (int i = 0; i < 4; i++) if (r->in[i]) k->held[r->in[i]] -= r->need[i];
            if (r->results) {                                     // one of several, by weight: from holds which
                int total = 0;
                for (int i = 0; i < r->results; i++) total += r->weight[i];
                g->seed = g->seed * 1103515245u + 12345u;
                int roll = (g->seed >> 16) % total, i = 0;
                while (roll >= r->weight[i]) roll -= r->weight[i++];
                k->from = r->result[i];
                k->item = 1;
            } else k->item += r->count;
        }
    }
    if (r->extra) pourTwo(g, k, cell, r);
    else if (r->made && g->liquid[cell] > 0) pourAround(g, cell, k->x, k->y, false);
    if (++k->reload >= DUMP_TICKS) {
        k->reload = 0;
        int out = r->results ? k->from : r->out;
        for (int i = 0; i < (r->count > 2 ? 3 : 1); i++)
            if (k->item && out && dump(g, k->x, k->y, &k->next, out)) k->item--;
    }
}

// Everything within reach is hit: what a failing reactor does.
static void blowUp(Game *g, float cx, float cy, float radius, float damage) {
    sound(g, SND_EXPLOSION_CORE, cx, cy);
    for (int y = (int)(cy - radius); y <= (int)(cy + radius); y++)
        for (int x = (int)(cx - radius); x <= (int)(cx + radius); x++) {
            if (!inside(g, x, y) || isCore(g, x, y) || hypotf(x + 0.5f - cx, y + 0.5f - cy) > radius) continue;
            int cell = y * g->w + x;
            if (g->kind[cell] != CELL_EMPTY && anchor(g, cell) == cell) hurtBuilding(g, cell, damage);
        }
    if (hypotf(g->coreX + 0.5f - cx, g->coreY + 0.5f - cy) <= radius + 1.5f) hurtBuilding(g, g->coreY * g->w + g->coreX, damage);
    for (int i = 0; i < g->unitCount; i++)
        if (hypotf(g->units[i].x - cx, g->units[i].y - cy) <= radius) g->units[i].hp -= damage;
    if (!g->drone.respawn && hypotf(g->drone.x - cx, g->drone.y - cy) <= radius) { g->drone.respawn = 180; g->drone.carried = 0; }
}

// Power made this tick by the heavier generators. ammo holds fuel, progress what is left of the piece burning;
// angle is the heat of a reactor, or how far an impact reactor has warmed up.
static float heavyPower(Game *g, Defense *d, int kind, bool fed) {
    int cell = d->y * g->w + d->x;
    bool cryo = g->fluid[cell] == FLUID_CRYO;
    if (kind == CELL_DIFF) {
        if (!cryo || g->liquid[cell] < DIFF_COOLANT || (d->progress <= 0 && !d->ammo)) return 0;
        if (d->progress <= 0) { d->ammo--; d->progress = DIFF_BURN; }
        d->progress--;
        g->liquid[cell] -= DIFF_COOLANT;
        return DIFF_POWER;
    }
    if (kind == CELL_RTG) {
        if (d->progress <= 0 && d->ammo) { d->ammo--; d->progress = RTG_BURN; }
        if (d->progress <= 0) return 0;
        d->progress--;
        return RTG_POWER;
    }
    if (kind == CELL_REACTOR) {
        float full = (d->ammo + (d->progress > 0)) / (float)REACTOR_ITEMS;
        if (full > 1) full = 1;
        if (d->progress <= 0 && d->ammo) { d->ammo--; d->progress = REACTOR_BURN; }
        if (d->progress > 0) d->progress--;
        d->angle += full * REACTOR_HEATING;
        if (cryo && g->liquid[cell] > 0) {                        // 0.125 of heat for each unit
            float use = d->angle / 0.125f;
            if (use > g->liquid[cell]) use = g->liquid[cell];
            g->liquid[cell] -= use;
            d->angle -= use * 0.125f;
        }
        if (d->angle >= 1) return -1;                             // meltdown
        return REACTOR_POWER * full;
    }
    // impact reactor: needs power, blast compound and cryofluid, and takes a long time to get going
    bool run = fed && cryo && g->liquid[cell] >= IMPACT_COOLANT && (d->progress > 0 || d->ammo);
    if (run) {
        if (d->progress <= 0) { d->ammo--; d->progress = IMPACT_BURN; }
        d->progress--;
        g->liquid[cell] -= IMPACT_COOLANT;
        d->angle += (1 - d->angle) * 0.001f;
    } else d->angle *= 0.99f;
    return IMPACT_POWER * powf(d->angle, 5);
}
