// Erekir's wall drills and vents. Included by game.c. GPL-3.0.
#define SIDE_WALL(t) (((t) & 0x80) && !((t) & 0x60))     // rock, not water or tar

// A plasma bore mines the wall ore ahead of one side: the side with the most is taken.
// Returns how many of its beams find something, with the item and the side.
// Wall drills face the way they were placed, as in the game; want < 0 looks every way.
static int boreAim(const Game *g, int x, int y, int size, int range, int *item, int want) {
    int best = 0;
    for (int s = 0; s < 4; s++) {
        if (want >= 0 && s != want) continue;
        int found = 0, what = ITEM_NONE;
        for (int lane = 0; lane < size; lane++)
            for (int k = 1; k <= range; k++) {
                int tx = s == 0 ? x + size - 1 + k : s == 2 ? x - k : x + lane;
                int ty = s == 1 ? y + k : s == 3 ? y - size + 1 - k : y - lane;
                if (!inside(g, tx, ty)) break;
                uint8_t t = g->tiles[ty * g->w + tx];
                if (!(t & 0x80)) continue;
                if (tileOre(t) && (!what || tileOre(t) == what)) { what = tileOre(t); found++; }
                break;                                   // the first wall stops the beam
            }
        if (found > best) { best = found; *item = what; }
    }
    return best;
}

// The wall tiles touching one side of a cliff crusher, the best side.
static int crusherWalls(const Game *g, int x, int y, int size, int want) {
    int best = 0;
    for (int s = 0; s < 4; s++) {
        if (want >= 0 && s != want) continue;
        int found = 0;
        for (int lane = 0; lane < size; lane++) {
            int tx = s == 0 ? x + size : s == 2 ? x - 1 : x + lane, ty = s == 1 ? y + 1 : s == 3 ? y - size : y - lane;
            found += inside(g, tx, ty) && SIDE_WALL(g->tiles[ty * g->w + tx]);
        }
        if (found > best) best = found;
    }
    return best;
}

static bool isWallDrill(int tool) { return tool == TOOL_BORE || tool == TOOL_LBORE || tool == TOOL_CRUSHER || tool == TOOL_LCRUSHER; }

// What a wall drill there would have to mine facing that way (every way: dir < 0).
static int wallDrillYield(const Game *g, int tool, int x, int y, int dir) {
    int item, size = gameSize(tool);
    if (tool == TOOL_CRUSHER || tool == TOOL_LCRUSHER) return crusherWalls(g, x, y, size, dir);
    return boreAim(g, x, y, size, tool == TOOL_BORE ? BORE_RANGE : LBORE_RANGE, &item, dir);
}

bool gameDirected(int tool) { return isWallDrill(tool) || tool == TOOL_DIODE; }
bool gameFaces(const Game *g, int tool, int x, int y, int dir) { return !isWallDrill(tool) || wallDrillYield(g, tool, x, y, dir) > 0; }

// The vent tiles under a turbine condenser.
// The heat under a thermal generator, its four tiles added up.
static float heatUnder(const Game *g, int x, int y) {
    int n = 0;
    for (int dy = -1; dy <= 0; dy++)
        for (int dx = 0; dx < 2; dx++) n += inside(g, x + dx, y + dy) ? g->hot[(y + dy) * g->w + x + dx] : 0;
    return n / 20.0f;
}

static int vents(const Game *g, int x, int y) {
    int n = 0;
    for (int dy = -2; dy <= 0; dy++)
        for (int dx = 0; dx < 3; dx++)
            n += inside(g, x + dx, y + dy) && (g->tiles[(y + dy) * g->w + x + dx] & TILE_ITEM) == TILE_VENT;
    return n;
}

// Both keep what they mined in ammo, of the kind in item; angle is the share of power.
static void mineInto(Game *g, Defense *d, int item, float lanes, float time) {
    float rate = d->angle * boostOf(g, d->y * g->w + d->x);
    d->item = item;
    if (lanes > 0 && d->ammo < 10 && (d->progress += lanes * rate) >= time) { d->progress -= time; d->ammo++; }
    if (++d->reload >= DUMP_TICKS) {
        d->reload = 0;
        if (d->ammo && dump(g, d->x, d->y, &d->next, d->item)) d->ammo--;
    }
}

// The big ones need hydrogen to work at all.
static bool breathe(Game *g, const Defense *d, float amount) {
    int cell = d->y * g->w + d->x;
    if (g->fluid[cell] != FLUID_HYDROGEN || g->liquid[cell] < amount) return false;
    g->liquid[cell] -= amount;
    return true;
}

static void tickBore(Game *g, Defense *d) {
    bool large = g->kind[d->y * g->w + d->x] == CELL_LBORE;
    int item = d->item;
    int lanes = boreAim(g, d->x, d->y, large ? 3 : 2, large ? LBORE_RANGE : BORE_RANGE, &item, d->from);
    if (large && lanes && d->ammo < 10 && !breathe(g, d, LBORE_HYDROGEN * d->angle)) lanes = 0;
    mineInto(g, d, item, lanes, large ? LBORE_TIME : BORE_TIME);
}

static void tickCrusher(Game *g, Defense *d) {
    bool large = g->kind[d->y * g->w + d->x] == CELL_LCRUSHER;
    int walls = crusherWalls(g, d->x, d->y, large ? 3 : 2, d->from);
    if (large && walls && d->ammo < 10 && !breathe(g, d, LCRUSHER_HYDROGEN * d->angle)) walls = 0;
    mineInto(g, d, ITEM_SAND, walls, large ? LCRUSHER_TIME : CRUSHER_TIME);
}

// The impact drill stands on the ore, and strikes once in a while: one item for every tile of it.
static int impactOre(const Game *g, int x, int y, int size, int *item) {
    int count[ITEM_COUNT] = {0}, best = 0;
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++)
            if (inside(g, x + dx, y + dy)) count[tileOre(g->tiles[(y + dy) * g->w + x + dx])]++;
    for (int i = 1; i < ITEM_COUNT; i++)                 // tungsten first, as the harder one
        if (count[i] && (i == ITEM_TUNGSTEN || (best != ITEM_TUNGSTEN && count[i] > count[best]))) best = i;
    *item = best;
    return best ? count[best] : 0;
}

static void tickImpact(Game *g, Defense *d) {
    int cell = d->y * g->w + d->x, item = 0;
    bool big = g->kind[cell] == CELL_ERUPTION;
    int tiles = impactOre(g, d->x, d->y, big ? 5 : 4, &item);
    float rate = d->angle * boostOf(g, cell), use = (big ? ERUPTION_HYDROGEN : IMPACTDRILL_WATER) * rate;
    d->item = item;
    if (tiles && rate > 0 && d->ammo + tiles <= (big ? ERUPTION_CAPACITY : IMPACTDRILL_CAPACITY)
        && g->fluid[cell] == (big ? FLUID_HYDROGEN : FLUID_WATER) && g->liquid[cell] >= use) {
        g->liquid[cell] -= use;
        if ((d->progress += rate) >= (big ? ERUPTION_TIME : IMPACTDRILL_TIME)) { d->progress = 0; d->ammo += tiles; }
    }
    if (++d->reload >= DUMP_TICKS) {
        d->reload = 0;
        for (int i = 0; i < 4; i++)
            if (d->ammo && dump(g, d->x, d->y, &d->next, d->item)) d->ammo--;
    }
}
