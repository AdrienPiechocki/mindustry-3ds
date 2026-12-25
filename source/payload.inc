// Erekir's payloads: blocks made by constructors, carried, thrown, filled and taken apart. Included by game.c.
// A payload block keeps what it carries in held[0] (tool + 1), a container's contents in queue[0][0] (the item)
// and next (how many); from is the way it faces, progress its timer. GPL-3.0.

static bool isPayload(int kind) { return kind >= CELL_PAYCONVEYOR && kind <= CELL_DECONSTRUCTOR; }
static bool isPayTool(int tool) { return isPayload(tool + 1); }

// What each constructor can make: walls and stores.
static const int SMALL_BUILDS[] = {TOOL_BEWALL, TOOL_BEBIG, TOOL_TUWALL, TOOL_TUBIG, TOOL_CAWALL, TOOL_CABIG,
                                   TOOL_ERSUWALL, TOOL_ERSUBIG, TOOL_ERCONTAINER};
static const int LARGE_BUILDS[] = {TOOL_ERVAULT, TOOL_PAYCONVEYOR, TOOL_PAYROUTER};
static int buildChoices(int kind) {
    return kind == CELL_CONSTRUCTOR ? (int)(sizeof SMALL_BUILDS / sizeof *SMALL_BUILDS)
         : kind == CELL_LCONSTRUCTOR ? (int)(sizeof LARGE_BUILDS / sizeof *LARGE_BUILDS) : 0;
}
int gameBuildChoice(int kind, int i) {
    return i < 0 || i >= buildChoices(kind) ? -1 : kind == CELL_CONSTRUCTOR ? SMALL_BUILDS[i] : LARGE_BUILDS[i];
}
int gameBuildChoices(int kind) { return buildChoices(kind); }

static int cargoRoom(int tool) {
    return tool == TOOL_ERCONTAINER ? ERCONTAINER_CAPACITY : tool == TOOL_ERVAULT ? ERVAULT_CAPACITY : 0;
}

// Whether a payload block can be handed one.
static bool payTakes(const Game *g, int cell, int cargo) {
    int kind = g->kind[cell];
    if ((kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER) && gameReady(g, cell)) {
        int unit, units, wall, walls;                        // the walls an assembler still lacks
        const Defense *a = &g->defenses[g->index[cell]];
        gameAssembly(g, a, &unit, &units, &wall, &walls);
        return cargo == wall && a->queue[0][1] < walls;
    }
    if (!isPayload(kind) || kind == CELL_CONSTRUCTOR || kind == CELL_LCONSTRUCTOR || !gameReady(g, cell)) return false;
    return g->defenses[g->index[cell]].held[0] == 0;
}

static void payHand(Game *g, Defense *from, int cell) {
    Defense *to = &g->defenses[g->index[cell]];
    int kind = g->kind[cell];
    if (kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER) {
        to->queue[0][1]++;
        from->held[0] = 0;
        from->queue[0][0] = 0;
        from->next = 0;
        from->progress = 0;
        return;
    }
    to->held[0] = from->held[0];
    to->queue[0][0] = from->queue[0][0];
    to->queue[0][1] = 0;
    to->next = from->next;
    to->progress = 0;
    from->held[0] = 0;
    from->queue[0][0] = 0;
    from->next = 0;
    from->progress = 0;
}

// Push the payload out of the front; true if something took it.
static bool payEject(Game *g, Defense *d, int dir) {
    int size = sizeOf(g->kind[d->y * g->w + d->x]), reach = size / 2 + 1;
    int x = d->x + size / 2 + DX[dir] * reach, y = d->y - size / 2 + DY[dir] * reach;
    if (!inside(g, x, y) || !payTakes(g, y * g->w + x, d->held[0] - 1)) return false;
    payHand(g, d, y * g->w + x);
    return true;
}

static void tickPayload(Game *g, Defense *d, int kind) {
    int cargo = d->held[0] ? d->held[0] - 1 : -1;
    float share = d->item / 1000.0f;                      // the power it gets, for those that use it
    if (kind == CELL_CONSTRUCTOR || kind == CELL_LCONSTRUCTOR) {
        int tool = gameBuildChoice(kind, d->ammo % buildChoices(kind));
        if (cargo >= 0) { payEject(g, d, d->from); return; }
        for (int i = 1; i < ITEM_COUNT; i++) if (d->held[i] < BLOCKS[tool].cost[i]) return;
        d->progress += share * (kind == CELL_CONSTRUCTOR ? CONSTRUCTOR_SPEED : LCONSTRUCTOR_SPEED);
        if (d->progress < BLOCKS[tool].buildTicks) return;
        for (int i = 1; i < ITEM_COUNT; i++) d->held[i] -= BLOCKS[tool].cost[i];
        d->held[0] = tool + 1;
        d->progress = 0;
        return;
    }
    if (kind == CELL_DECONSTRUCTOR || kind == CELL_SDECONSTRUCTOR) {
        for (int n = 0; n < 4; n++) dumpHeld(g, d);
        if (cargo < 0) return;
        d->progress += share * (kind == CELL_DECONSTRUCTOR ? DECONSTRUCTOR_SPEED : SDECONSTRUCTOR_SPEED);
        if (d->progress < BLOCKS[cargo].buildTicks) return;
        for (int i = 1; i < ITEM_COUNT; i++) d->held[i] += BLOCKS[cargo].cost[i];
        if (d->queue[0][0]) d->held[d->queue[0][0]] += d->next;
        d->held[0] = 0;
        d->queue[0][0] = 0;
        d->next = 0;
        d->progress = 0;
        return;
    }
    if (kind == CELL_UNLOADPAY) {                         // empties a container, then passes it on
        for (int n = 0; n < 4; n++) dumpHeld(g, d);
        if (cargo < 0) return;
        int item = d->queue[0][0];
        if (item && d->next > 0) {
            if (share <= 0) return;
            int n = d->next < PAYLOAD_LOAD ? d->next : PAYLOAD_LOAD;
            if (d->held[item] + n > PAYLOAD_HOLD) return;
            d->held[item] += n;
            d->next -= n;
            return;
        }
        d->queue[0][0] = 0;
        payEject(g, d, d->from);
        return;
    }
    if (cargo < 0) return;
    if (kind == CELL_LOADPAY) {                           // fills a container with one item, then passes it on
        int item = d->queue[0][0];
        for (int i = 1; !item && i < ITEM_COUNT; i++) if (d->held[i]) item = i;
        if (cargoRoom(cargo) && d->next < cargoRoom(cargo)) {
            if (share <= 0 || !item || !d->held[item]) return;
            int n = d->held[item] < PAYLOAD_LOAD ? d->held[item] : PAYLOAD_LOAD;
            if (n > cargoRoom(cargo) - d->next) n = cargoRoom(cargo) - d->next;
            d->held[item] -= n;
            d->queue[0][0] = item;
            d->next += n;
            return;
        }
        payEject(g, d, d->from);
        return;
    }
    if (kind == CELL_PAYDRIVER || kind == CELL_LPAYDRIVER) {
        int to = d->ammo - 1;
        if (d->ammo && (to >= g->w * g->h || g->kind[to] != kind)) d->ammo = 0;
        if (!d->ammo || d->queue[0][1]) { payEject(g, d, d->from); return; }      // the far end lets it out
        d->progress += share;
        if (d->progress < (kind == CELL_PAYDRIVER ? PAYDRIVER_RELOAD : LPAYDRIVER_RELOAD) || !payTakes(g, to, d->held[0] - 1)) return;
        payHand(g, d, to);
        g->defenses[g->index[to]].queue[0][1] = 1;
        return;
    }
    if (++d->progress < PAYLOAD_TIME) return;
    if (kind == CELL_PAYROUTER) {
        for (int k = 0; k < 4; k++) {                     // each way out in turn, never back
            int dir = (d->reload + k) % 4;
            if (payEject(g, d, dir)) { d->reload = dir + 1; return; }
        }
    } else payEject(g, d, d->from);
}

// The cargo loader sends a unit's worth of items to an unload point that asks for one it holds.
static void tickCargo(Game *g, Defense *d, int kind) {
    if (kind == CELL_CARGOPOINT) {
        for (int n = 0; n < 2; n++) dumpHeld(g, d);
        return;
    }
    float share = d->item / 1000.0f;
    int cell = d->y * g->w + d->x;
    if (share <= 0 || (d->progress += share) < CARGO_TIME) return;
    if (g->fluid[cell] != FLUID_NITROGEN || g->liquid[cell] < CARGO_NITROGEN) return;
    for (int k = 0; k < g->defenseCount; k++) {
        int i = (d->reload + k) % g->defenseCount;
        Defense *p = &g->defenses[i];
        int at = p->y * g->w + p->x, item = p->item;
        if (g->kind[at] != CELL_CARGOPOINT || item <= 0 || item >= ITEM_COUNT || !d->held[item] || !gameReady(g, at)) continue;
        if (heldTotal(p) >= CARGOPOINT_CAPACITY) continue;
        int n = d->held[item] < CARGO_LOAD ? d->held[item] : CARGO_LOAD;
        d->held[item] -= n;
        p->held[item] += n;
        g->liquid[cell] -= CARGO_NITROGEN;
        d->progress = 0;
        d->reload = i + 1;
        return;
    }
}

static bool payloadAccepts(Game *g, Defense *d, int kind, int item) {
    if (kind == CELL_CONSTRUCTOR || kind == CELL_LCONSTRUCTOR) {
        int tool = gameBuildChoice(kind, d->ammo % buildChoices(kind));
        if (d->held[item] >= BLOCKS[tool].cost[item] * 2) return false;
    } else if (kind == CELL_LOADPAY) {
        if (d->held[item] >= PAYLOAD_HOLD) return false;
    } else if (kind == CELL_CARGOLOADER) {
        if (heldTotal(d) >= CARGOLOADER_CAPACITY) return false;
    } else return false;
    (void)g;
    d->held[item]++;
    return true;
}
