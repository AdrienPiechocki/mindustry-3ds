// Core upgrades, launch and landing pads, mass drivers and the accelerator. Included by game.c. GPL-3.0.
static const int CORE_CAP[3] = {4000, 9000, 13000}, CORE_HP[3] = {1100, 3500, 6000};
static const int ER_CORE_CAP[3] = {BASTION_CAPACITY, CITADEL_CAPACITY, ACROPOLIS_CAPACITY},
                 ER_CORE_HP[3] = {BASTION_HEALTH, CITADEL_HEALTH, ACROPOLIS_HEALTH};
int gameCoreMax(const Game *g) { return SECTORS[g->sector].planet ? ER_CORE_HP[g->coreLevel] : CORE_HP[g->coreLevel]; }
int gameCoreCapacity(const Game *g) { return SECTORS[g->sector].planet ? ER_CORE_CAP[g->coreLevel] : CORE_CAP[g->coreLevel]; }
static int coreLevelOf(int tool) {
    return tool == TOOL_FOUNDATION || tool == TOOL_CITADEL ? 1 : tool == TOOL_NUCLEUS || tool == TOOL_ACROPOLIS ? 2 : 0;
}

static int heldTotal(const Defense *d) {
    int n = 0;
    for (int i = 1; i < ITEM_COUNT; i++) n += d->held[i];
    return n;
}

// Give one of whatever is held to a neighbour.
static void dumpHeld(Game *g, Defense *d) {
    if (++d->reload < 4) return;
    d->reload = 0;
    for (int k = 1; k < ITEM_COUNT; k++) {
        int item = 1 + (d->next + k) % (ITEM_COUNT - 1), turn = d->from;
        if (!d->held[item]) continue;
        if (dump(g, d->x, d->y, &turn, item)) { d->held[item]--; d->next = item - 1; }
        d->from = turn;
        return;
    }
}

static bool transferTakes(Game *g, Defense *d, int kind, int item) {
    if (kind == CELL_ADVPAD) {
        if (heldTotal(d) >= PAD_CAPACITY) return false;
    } else if (kind == CELL_MASSDRIVER) {
        if (!d->ammo || heldTotal(d) >= DRIVER_CAPACITY) return false;   // only a sender loads
    } else return false;
    (void)g;
    d->held[item]++;
    return true;
}

// angle: share of the power it gets.
static void tickTransfer(Game *g, Defense *d, int kind) {
    int cell = d->y * g->w + d->x;
    float rate = d->angle * boostOf(g, cell);
    if (kind == CELL_ADVPAD) {
        if (heldTotal(d) < PAD_CAPACITY || rate <= 0) return;
        float use = ADVPAD_OIL * rate;
        if (g->fluid[cell] != FLUID_OIL || g->liquid[cell] < use) return;
        g->liquid[cell] -= use;
        if ((d->progress += rate) < ADVPAD_TICKS) return;
        d->progress = 0;
        for (int i = 1; i < ITEM_COUNT; i++) { g->sent[i] += d->held[i]; g->delivered[i] += d->held[i]; d->held[i] = 0; }
        sound(g, SND_UNIT_CREATE, d->x, d->y);
    } else if (kind == CELL_LANDPAD) {                   // what was brought back from other sectors
        if (heldTotal(d)) { dumpHeld(g, d); return; }
        int item = d->ammo;
        if (d->progress < LANDING_TICKS) { d->progress++; return; }
        if (!item || g->stock[item] < PAD_CAPACITY || g->fluid[cell] != FLUID_WATER || g->liquid[cell] < LANDING_WATER) return;
        d->progress = 0;
        g->liquid[cell] -= LANDING_WATER;
        g->stock[item] -= PAD_CAPACITY;
        g->taken[item] += PAD_CAPACITY;
        d->held[item] = PAD_CAPACITY;
        sound(g, SND_UNIT_CREATE, d->x, d->y);
    } else if (kind == CELL_MASSDRIVER) {
        if (d->item > 0) d->item--;                      // the trail of the last shot
        int to = d->ammo - 1;
        if (to < 0 || to >= g->w * g->h || g->kind[to] != CELL_MASSDRIVER) { d->ammo = 0; dumpHeld(g, d); return; }
        Defense *far = &g->defenses[g->index[to]];
        int n = heldTotal(d);
        if (n < 10 || rate <= 0 || g->todo[to] || heldTotal(far) + n > DRIVER_CAPACITY) return;
        if ((d->progress += rate) < DRIVER_RELOAD) return;
        d->progress = 0;
        d->item = 12;
        for (int i = 1; i < ITEM_COUNT; i++) { far->held[i] += d->held[i]; d->held[i] = 0; }
        sound(g, SND_UNIT_CREATE, d->x, d->y);
    } else if (kind == CELL_ACCELERATOR) {
        if (rate > 0 && d->progress < 600 && (d->progress += rate) >= 600) g->accelerated = true;
    }
}

// A new mass driver receives from the last one still without a target.
static void linkDriver(Game *g, int cell) {
    int from = g->lastDriver - 1;
    if (from >= 0 && g->kind[from] == g->kind[cell]) {
        Defense *a = &g->defenses[g->index[from]];
        float away = hypotf(from % g->w - cell % g->w, from / g->w - cell / g->w);
        if (!a->ammo && away <= (g->kind[cell] == CELL_PAYDRIVER ? 87 : g->kind[cell] == CELL_LPAYDRIVER ? 262 : DRIVER_RANGE)) { a->ammo = cell + 1; g->lastDriver = 0; return; }
    }
    g->lastDriver = cell + 1;
}
