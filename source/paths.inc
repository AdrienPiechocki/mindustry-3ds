// Walking costs to the core (enemies) and to the enemy cores or the rally point (your units).
// Included by combat.inc. A search is spread over several ticks: its result replaces the old one when done.
#define SEARCH_BUDGET 1500             // tiles settled per tick

static uint32_t found[MAX_SIDE * MAX_SIDE];
static uint64_t openHeap[MAX_SIDE * MAX_SIDE];
static int openSize;

static void openPush(uint32_t cost, int cell) {
    uint64_t key = (uint64_t)cost << 32 | (uint32_t)cell;
    if (openSize >= MAX_SIDE * MAX_SIDE) return;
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
    if (kind == 1) {
        for (int y = g->coreY - 1; y <= g->coreY + 1; y++)
            for (int x = g->coreX - 1; x <= g->coreX + 1; x++) addSource(y * g->w + x);
    } else if (g->rally) {
        addSource((int)g->rallyY * g->w + (int)g->rallyX);
    } else {
        for (int i = 0; i < g->foeCount; i++) {
            const Foe *f = &g->foes[i];
            if (f->type != FOE_CORE) continue;
            for (int dy = 1 - f->size; dy <= 0; dy++)
                for (int dx = 0; dx < f->size; dx++) addSource((f->y + dy) * g->w + f->x + dx);
        }
    }
}

// Buildings in the way cost more: they have to be shot down.
static void runSearch(Game *g, int budget) {
    int kind = g->search;
    while (openSize && budget-- > 0) {
        uint64_t key = openPop();
        uint32_t cost = key >> 32;
        int cell = (uint32_t)key;
        if (cost > found[cell]) continue;
        for (int d = 0; d < 4; d++) {
            int x = cell % g->w + DX[d], y = cell / g->w + DY[d];
            if (!inside(g, x, y) || (g->tiles[y * g->w + x] & 0x80)) continue;
            int n = y * g->w + x;
            uint32_t extra;
            if (kind == 1) extra = g->kind[n] == CELL_WALL || g->kind[n] == CELL_BIGWALL ? 24 : g->kind[n] ? 8 : 0;
            else extra = !g->foeAt[n] ? 0 : g->foes[g->foeAt[n] - 1].type == FOE_WALL ? 24 : 8;
            if (cost + 1 + extra < found[n]) { found[n] = cost + 1 + extra; openPush(found[n], n); }
        }
    }
    if (openSize) return;
    memcpy(kind == 1 ? g->dist : g->allyDist, found, sizeof found[0] * g->w * g->h);
    if (kind == 1) g->pathKnown = true;
    else g->allyKnown = true;
    g->search = 0;
}

static void tickPaths(Game *g) {
    g->pathAge++;
    g->allyAge++;
    bool enemy = g->unitCount && g->pathDirty, ours = g->allyCount && g->allyDirty;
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
    if (g->search) runSearch(g, SEARCH_BUDGET);
    if (g->unitCount && !g->waterKnown)      // the water never changes: once is enough
        for (int i = 0; i < g->unitCount; i++)
            if (unitSails(g->units[i].type)) { findWaterPaths(g); g->waterKnown = true; break; }
}

void gameCommand(Game *g) {
    g->rally = !g->rally;
    g->rallyX = g->drone.x;
    g->rallyY = g->drone.y;
    g->search = 0;                           // a search under way may be for the old order
    g->allyDirty = true;
    g->allyKnown = false;
    g->pathDirty = true;
}
