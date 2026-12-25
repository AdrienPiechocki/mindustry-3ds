// Walking costs to the core (enemies) and to the enemy cores or a command's target (your units).
// Included by combat.inc. A search is spread over several ticks: its result replaces the old one when done.
#define SEARCH_BUDGET 800              // tiles settled per tick

static uint32_t found[MAX_SIDE * MAX_SIDE];
#define OPEN_SIZE (1 << 17)          // the front of the search, not every tile: the 2DS is short of memory
static uint64_t openHeap[OPEN_SIZE];
static int openSize;

static void openPush(uint32_t cost, int cell) {
    uint64_t key = (uint64_t)cost << 32 | (uint32_t)cell;
    if (openSize >= OPEN_SIZE) return;
    int i = openSize++;
    while (i && openHeap[(i - 1) / 2] > key) { openHeap[i] = openHeap[(i - 1) / 2]; i = (i - 1) / 2; }
    openHeap[i] = key;
}

static uint64_t openPop(void) {
    uint64_t top = openHeap[0], last = openHeap[--openSize];
    int i = 0;
    for (;;) {
        int k = 2 * i + 1;
        if (k >= openSize) break;
        if (k + 1 < openSize && openHeap[k + 1] < openHeap[k]) k++;
        if (openHeap[k] >= last) break;
        openHeap[i] = openHeap[k]; i = k;
    }
    openHeap[i] = last;
    return top;
}

static void addSource(int cell) {
    found[cell] = 0;
    openPush(0, cell);
}

static void startSearch(Game *g, int kind) {
    g->search = kind;
    openSize = 0;
    memset(found, 0xff, sizeof found[0] * g->w * g->h);
    if (kind == 1 || kind == 3) {
        for (int y = g->coreTop; y < g->coreTop + g->coreSize; y++)
            for (int x = g->coreLeft; x < g->coreLeft + g->coreSize; x++) addSource(y * g->w + x);
    } else if (kind == 4) {
        addSource(g->fieldCell);
    } else {
        for (int i = 0; i < g->foeCount; i++) {
            const Foe *f = &g->foes[i];
            if (f->type != FOE_CORE) continue;
            for (int dy = 1 - f->size; dy <= 0; dy++)
                for (int dx = 0; dx < f->size; dx++) addSource((f->y + dy) * g->w + f->x + dx);
        }
    }
}

// Cliffs, and water too deep to build on.
static bool isDeep(int tile) { return (tile & 0xc0) == 0xc0; }
static bool isWall(int tile) { return (tile & 0xc0) == 0x80; }
// Legs climb over the edge of a cliff, not into the thick of it.
static bool legsBlocked(const Game *g, int x, int y) {
    if (!isWall(g->tiles[y * g->w + x])) return false;
    for (int d = 0; d < 4; d++)
        if (inside(g, x + DX[d], y + DY[d]) && !isWall(g->tiles[(y + DY[d]) * g->w + x + DX[d]])) return false;
    return true;
}

// Buildings in the way cost more: they have to be shot down. As in the game, walkers
// wade through deep water only when there is hardly another way.
static void runSearch(Game *g, int budget) {
    int kind = g->search;
    while (openSize && budget-- > 0) {
        uint64_t key = openPop();
        uint32_t cost = key >> 32;
        int cell = (uint32_t)key;
        if (cost > found[cell]) continue;
        for (int d = 0; d < 4; d++) {
            int x = cell % g->w + DX[d], y = cell / g->w + DY[d];
            if (!inside(g, x, y)) continue;
            int n = y * g->w + x, tile = g->tiles[n];
            if (kind == 2 || kind == 4 ? (tile & 0x80) != 0 : kind == 3 ? legsBlocked(g, x, y) : isWall(tile)) continue;
            uint32_t extra;
            if (kind == 1) extra = (isDeep(tile) ? 6000 : 0) + (!solidAt(g, n) ? 0 :
                                   BLOCKS[toolOf(g->kind[n])].priority == -3 ? 24 : 8);
            else if (kind == 3) extra = (isDeep(tile) ? 6000 : 0) + (isWall(tile) || solidAt(g, n) ? 5 : 0);
            else extra = !g->foeAt[n] ? 0 : g->foes[g->foeAt[n] - 1].type == FOE_WALL ? 24 : 8;
            if (cost + 1 + extra < found[n]) { found[n] = cost + 1 + extra; openPush(found[n], n); }
        }
    }
    if (openSize) return;
    if (kind == 4) {                                 // in 16 bits: the 2DS is short of memory
        for (int i = 0; i < g->w * g->h; i++) g->orderDist[i] = found[i] > 65535 ? 65535 : found[i];
        g->fieldKnown = true;
        g->search = 0;
        return;
    }
    memcpy(kind == 1 ? g->dist : kind == 3 ? g->legDist : g->allyDist, found, sizeof found[0] * g->w * g->h);
    if (kind == 1) g->pathKnown = true;
    else if (kind == 3) g->legKnown = true;
    else g->allyKnown = true;
    g->search = 0;
}

static void tickPaths(Game *g) {
    g->pathAge++;
    g->allyAge++;
    g->legAge++;
    if (g->pathDirty) g->legDirty = true;
    bool enemy = g->unitCount && g->pathDirty, ours = g->allyCount && g->allyDirty, legs = false;
    for (int i = 0; i < g->unitCount && !legs; i++) legs = unitLegs(g->units[i].type);
    legs = legs && g->legDirty;
    // the very first paths are needed at once
    if (enemy && !g->pathKnown) {
        startSearch(g, 1);
        runSearch(g, 1 << 30);
        g->pathDirty = enemy = false;
        g->pathAge = 0;
    }
    if (ours && !g->allyKnown) {
        startSearch(g, 2);
        runSearch(g, 1 << 30);
        g->allyDirty = ours = false;
        g->allyAge = 0;
    }
    if (legs && !g->legKnown && !g->search) {
        startSearch(g, 3);
        runSearch(g, 1 << 30);
        g->legDirty = legs = false;
        g->legAge = 0;
    }
    if (!g->search && legs && g->legAge >= 90) {
        startSearch(g, 3);
        g->legDirty = false;
        g->legAge = 0;
    }
    if (!g->search && g->fieldDirty) {
        startSearch(g, 4);
        g->fieldDirty = false;
    }
    if (!g->search) {                        // the one that has waited longer goes first
        if (enemy && g->pathAge >= 30 && (!ours || g->pathAge >= g->allyAge)) {
            startSearch(g, 1);
            g->pathDirty = false;
            g->pathAge = 0;
        } else if (ours && g->allyAge >= 30) {
            startSearch(g, 2);
            g->allyDirty = false;
            g->allyAge = 0;
        }
    }
    if (g->search) runSearch(g, g->search == 4 ? 4 * SEARCH_BUDGET : SEARCH_BUDGET);   // an order cannot wait long
    if (g->unitCount && !g->waterKnown)      // the water never changes: once is enough
        for (int i = 0; i < g->unitCount; i++)
            if (unitSails(g->units[i].type)) { findWaterPaths(g); g->waterKnown = true; break; }
}

int gameSelect(Game *g, float x0, float y0, float x1, float y1) {
    int n = 0;
    for (int i = 0; i < g->allyCount; i++) {
        const Unit *u = &g->allies[i];
        g->chosen[i] = u->x >= x0 && u->x <= x1 && u->y >= y0 && u->y <= y1;
        n += g->chosen[i];
    }
    return n;
}

int gameSelected(const Game *g) {
    int n = 0;
    for (int i = 0; i < g->allyCount; i++) n += g->chosen[i] != 0;
    return n;
}

void gameOrder(Game *g, float x, float y) {
    if (x < 0 || y < 0 || x >= g->w || y >= g->h) return;
    int order = ORDER_MOVE, cell = (int)y * g->w + (int)x;
    if (g->foeAt[cell]) order = ORDER_ATTACK;
    for (int i = 0; i < g->unitCount; i++)
        if (hypotf(g->units[i].x - x, g->units[i].y - y) < 1.5f) order = ORDER_ATTACK;
    bool walkers = false;
    for (int i = 0; i < g->allyCount; i++) {
        if (!g->chosen[i]) continue;
        g->order[i] = order;
        g->orderX[i] = x; g->orderY[i] = y;
        int type = g->allies[i].type;
        walkers = walkers || !(unitFlies(type) || unitHovers(type) || unitLegs(type) || unitSails(type));
    }
    if (walkers && (cell != g->fieldCell || !g->fieldKnown)) {
        if (g->search == 4) g->search = 0;               // one for an older order
        g->fieldCell = cell;
        g->fieldKnown = false;
        g->fieldDirty = true;
    }
}

void gameOrderClear(Game *g) {
    for (int i = 0; i < g->allyCount; i++) if (g->chosen[i]) g->order[i] = ORDER_NONE;
}
