// Sorters, gates, bridges, stores and unloaders. Included by game.c. GPL-3.0.
// Sorters and unloaders keep their item in ammo; a bridge keeps the tile it reaches (plus one) in ammo,
// the items on their way in queue[0] and those that arrived in queue[1]; stores count items in held.

static bool offer(Game *g, int x, int y, int dir, int item);

static bool isStore(int kind) { return kind == CELL_CONTAINER || kind == CELL_VAULT || kind == CELL_ERCONTAINER || kind == CELL_ERVAULT; }
static int storeSize(int kind) {
    return kind == CELL_VAULT ? VAULT_CAPACITY : kind == CELL_ERVAULT ? ERVAULT_CAPACITY : kind == CELL_ERCONTAINER ? ERCONTAINER_CAPACITY : CONTAINER_CAPACITY;
}
static bool isBridge(int kind) { return kind == CELL_BRIDGE || kind == CELL_BCONDUIT || kind == CELL_PHBRIDGE || kind == CELL_PHCONDUIT || kind == CELL_DBRIDGE || kind == CELL_ERBCONDUIT; }
static int bridgeRange(int kind) { return kind == CELL_DBRIDGE ? DUCT_BRIDGE_RANGE : kind == CELL_PHBRIDGE || kind == CELL_PHCONDUIT ? PHASE_RANGE : BRIDGE_RANGE; }
static bool isSorter(int kind) { return kind == CELL_SORTER || kind == CELL_INVSORTER; }
int factoryChoices(int kind) { return kind == CELL_FACTORY ? GROUND_PLANS : kind == CELL_AIR ? AIR_PLANS : kind == CELL_NAVAL ? NAVAL_PLANS : kind == CELL_TANKFAB ? TANKFAB_PLANS : kind == CELL_SHIPFAB ? SHIPFAB_PLANS : kind == CELL_MECHFAB ? MECHFAB_PLANS
    : kind == CELL_TANKASSEMBLER ? TANKASSEMBLER_PLANS : kind == CELL_SHIPASSEMBLER ? SHIPASSEMBLER_PLANS : kind == CELL_MECHASSEMBLER ? MECHASSEMBLER_PLANS : 0; }

int gameStored(const Game *g, const Defense *d, int item) {
    (void)g;
    return d->held[item];
}

static void store(Defense *d, int item, int count) { d->held[item] = count; }

bool gameConfigurable(const Game *g, int x, int y) {
    if (!inside(g, x, y)) return false;
    int kind = g->kind[y * g->w + x];
    return isSorter(kind) || kind == CELL_UNLOADER || kind == CELL_DUNLOADER || kind == CELL_DOOR || kind == CELL_BIGDOOR || kind == CELL_BLASTDOOR || kind == CELL_SWITCH
        || kind == CELL_CONSTRUCTOR || kind == CELL_LCONSTRUCTOR || kind == CELL_CARGOPOINT
        || kind == CELL_FACTORY || kind == CELL_AIR || kind == CELL_NAVAL || kind == CELL_LANDPAD
        || kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER;    // which unit, or what to land
}

void gameConfigure(Game *g, int x, int y, int item) {
    if (!gameConfigurable(g, x, y) || item < 0 || item >= ITEM_COUNT) return;
    if (isFactory(g->kind[y * g->w + x]) && item >= factoryChoices(g->kind[y * g->w + x])) return;
    int made = gameBuildChoices(g->kind[y * g->w + x]);
    if (made && item >= made) return;
    int kind = g->kind[y * g->w + x];
    Defense *d = &g->defenses[g->index[y * g->w + x]];
    if (kind == CELL_SWITCH) d->item = item != 0;
    else if (kind == CELL_DOOR || kind == CELL_BIGDOOR || kind == CELL_BLASTDOOR) {      // a door is opened (1) or shut (0)
        d->item = item != 0;
        g->pathDirty = g->allyDirty = true;
    } else if (kind == CELL_CARGOPOINT) d->item = item;
    else {
        if (d->ammo != item && (kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER))
            d->queue[0][0] = d->queue[0][1] = 0;             // another unit: it starts over
        d->ammo = item;
    }
}

// Whether a bridge of this kind could reach from one tile to the other: straight, four tiles at most.
static bool inReach(const Game *g, int from, int to) {
    int dx = abs(from % g->w - to % g->w), dy = abs(from / g->w - to / g->w);
    return (!dx || !dy) && dx + dy >= 1 && dx + dy <= bridgeRange(g->kind[from]);
}

// The tile a bridge leads to, or -1.
int gameBridgeEnd(const Game *g, const Defense *d) {
    int cell = d->y * g->w + d->x, to = d->ammo - 1;
    return to >= 0 && to < g->w * g->h && g->kind[to] == g->kind[cell] && inReach(g, cell, to) ? to : -1;
}

// Lead the bridge on `from` to the one on `to`, unless it already leads somewhere.
static void linkBridge(Game *g, int from, int to) {
    if (from < 0 || from >= g->w * g->h || !isBridge(g->kind[to]) || g->kind[from] != g->kind[to] || !inReach(g, from, to)) return;
    Defense *a = &g->defenses[g->index[from]];
    if (gameBridgeEnd(g, a) >= 0 || gameBridgeEnd(g, &g->defenses[g->index[to]]) == from) return;
    a->ammo = to + 1;
}

// Whether the block next to this bridge, on side d, leads into it.
static bool bridgeFeeds(const Game *g, const Defense *b, int side) {
    int x = b->x + DX[side], y = b->y + DY[side];
    if (!inside(g, x, y) || g->kind[y * g->w + x] != g->kind[b->y * g->w + b->x]) return false;
    return gameBridgeEnd(g, &g->defenses[g->index[y * g->w + x]]) == b->y * g->w + b->x;
}

static bool queuePush(Defense *d, int q, int item, int wait) {
    if (d->queued[q] >= JUNCTION_CAPACITY) return false;
    d->wait[q][d->queued[q]] = wait;
    d->queue[q][d->queued[q]++] = item;
    return true;
}

static void queuePop(Defense *d, int q) {
    d->queued[q]--;
    memmove(d->queue[q], d->queue[q] + 1, d->queued[q]);
    memmove(d->wait[q], d->wait[q] + 1, d->queued[q]);
}

#define BRIDGE_TICKS (JUNCTION_CAPACITY * 60 / 11)        // 11 items a second

// An item handed to a sorter, gate, store or bridge moving in direction dir.
static bool logisticsTake(Game *g, int x, int y, int dir, int item) {
    int kind = g->kind[y * g->w + x];
    Defense *d = &g->defenses[g->index[y * g->w + x]];
    if (isStore(kind)) {
        int held = gameStored(g, d, item);
        if (held >= storeSize(kind)) return false;
        store(d, item, held + 1);
        return true;
    }
    if (kind == CELL_BRIDGE || kind == CELL_PHBRIDGE) return gameBridgeEnd(g, d) >= 0 ? queuePush(d, 0, item, kind == CELL_PHBRIDGE ? 12 : BRIDGE_TICKS) : queuePush(d, 1, item, 0);
    if (kind == CELL_DISTRIBUTOR) {
        if (d->item) return false;
        d->item = item;
        return true;
    }
    if (!isSorter(kind) && kind != CELL_OVERFLOW && kind != CELL_UNDERFLOW && kind != CELL_DOVERFLOW && kind != CELL_DUNDERFLOW) return false;
    // these pass the item on at once; a ring of them must not go round for ever
    static int depth;
    if (depth >= 4) return false;
    bool straight = isSorter(kind) && (item == d->ammo) == (kind == CELL_SORTER), done = false;
    depth++;
    for (int step = 0; step < 2 && !done; step++) {
        bool forward = isSorter(kind) ? straight : (kind == CELL_OVERFLOW || kind == CELL_DOVERFLOW) == (step == 0);
        if (forward) done = offer(g, x + DX[dir], y + DY[dir], dir, item);
        else for (int k = 0; k < 2 && !done; k++) {       // the two sides in turn
            int side = (dir + ((d->next + k) % 2 ? 3 : 1)) % 4;
            done = offer(g, x + DX[side], y + DY[side], side, item);
            if (done) d->next++;
        }
        if (isSorter(kind)) break;                        // a sorter has no second choice
    }
    depth--;
    return done;
}

static void tickBridge(Game *g, Defense *b) {
    for (int i = 0; i < b->queued[0]; i++) if (b->wait[0][i]) b->wait[0][i]--;
    int to = gameBridgeEnd(g, b);
    if (to >= 0) {
        if (b->queued[0] && !b->wait[0][0] && gameReady(g, to)) {
            Defense *far = &g->defenses[g->index[to]];
            bool on = gameBridgeEnd(g, far) >= 0;           // crosses the next span too
            if (queuePush(far, on ? 0 : 1, b->queue[0][0], on ? (g->kind[to] == CELL_PHBRIDGE ? 12 : BRIDGE_TICKS) : 0)) queuePop(b, 0);
        }
        return;
    }
    if (b->queued[0] && !b->wait[0][0] && queuePush(b, 1, b->queue[0][0], 0)) queuePop(b, 0);   // the far end is gone
    for (int k = 0; k < 4 && b->queued[1]; k++) {
        int side = (b->next + k) % 4;
        if (!bridgeFeeds(g, b, side) && offer(g, b->x + DX[side], b->y + DY[side], side, b->queue[1][0])) {
            queuePop(b, 1);
            b->next = (side + 1) % 4;
        }
    }
}

// Takes one item at a time out of the core or a store beside it, and hands it to another neighbour.
static void tickUnloader(Game *g, Defense *u) {
    if (u->progress < UNLOADER_TICKS) u->progress += 1;
    if (u->progress < UNLOADER_TICKS) return;
    for (int n = 0; n < ITEM_COUNT - 1; n++) {
        int item = u->ammo ? u->ammo : (u->item + n) % (ITEM_COUNT - 1) + 1;
        for (int from = 0; from < 4; from++) {
            int x = u->x + DX[from], y = u->y + DY[from];
            Defense *source = NULL;
            if (isCore(g, x, y)) { if (!g->inventory[item]) continue; }
            else {
                if (!inside(g, x, y) || !isStore(g->kind[y * g->w + x]) || !gameReady(g, y * g->w + x)) continue;
                source = &g->defenses[g->index[y * g->w + x]];
                if (!gameStored(g, source, item)) continue;
            }
            for (int k = 0; k < 4; k++) {
                int side = (u->next + k) % 4, tx = u->x + DX[side], ty = u->y + DY[side];
                if (isCore(g, tx, ty) || (inside(g, tx, ty) && isStore(g->kind[ty * g->w + tx]))) continue;
                if (!offer(g, tx, ty, side, item)) continue;
                if (source) store(source, item, gameStored(g, source, item) - 1);
                else g->inventory[item]--;
                u->next = (side + 1) % 4;
                u->item = item % (ITEM_COUNT - 1);           // the next kind next time
                u->progress = 0;
                return;
            }
        }
        if (u->ammo) break;
    }
}
