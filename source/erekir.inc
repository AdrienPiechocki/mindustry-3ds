// Erekir's wall drills and vents. Included by game.c. GPL-3.0.
#define SIDE_WALL(t) (((t) & 0x80) && !((t) & 0x60))     // rock, not water or tar

// A plasma bore mines the wall ore ahead of one side: the side with the most is taken.
// Returns how many of its two beams find something, with the item and the side.
static int boreAim(const Game *g, int x, int y, int *item, int *side) {
    int best = 0;
    for (int s = 0; s < 4; s++) {
        int found = 0, what = ITEM_NONE;
        for (int lane = 0; lane < 2; lane++)
            for (int k = 1; k <= BORE_RANGE; k++) {
                int tx = s == 0 ? x + 1 + k : s == 2 ? x - k : x + lane;
                int ty = s == 1 ? y + k : s == 3 ? y - 1 - k : y - lane;
                if (!inside(g, tx, ty)) break;
                uint8_t t = g->tiles[ty * g->w + tx];
                if (!(t & 0x80)) continue;
                if (tileOre(t) && (!what || tileOre(t) == what)) { what = tileOre(t); found++; }
                break;                                   // the first wall stops the beam
            }
        if (found > best) { best = found; *item = what; *side = s; }
    }
    return best;
}

// The wall tiles touching one side of a cliff crusher, the best side.
static int crusherWalls(const Game *g, int x, int y) {
    int best = 0;
    for (int s = 0; s < 4; s++) {
        int found = 0;
        for (int lane = 0; lane < 2; lane++) {
            int tx = s == 0 ? x + 2 : s == 2 ? x - 1 : x + lane, ty = s == 1 ? y + 1 : s == 3 ? y - 2 : y - lane;
            found += inside(g, tx, ty) && SIDE_WALL(g->tiles[ty * g->w + tx]);
        }
        if (found > best) best = found;
    }
    return best;
}

// The vent tiles under a turbine condenser.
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

static void tickBore(Game *g, Defense *d) {
    int item = d->item, side = 0, lanes = boreAim(g, d->x, d->y, &item, &side);
    d->from = side;
    mineInto(g, d, item, lanes, BORE_TIME);
}

static void tickCrusher(Game *g, Defense *d) {
    mineInto(g, d, ITEM_SAND, crusherWalls(g, d->x, d->y), CRUSHER_TIME);
}

// The impact drill stands on the ore, and strikes once in a while: one item for every tile of it.
static int impactOre(const Game *g, int x, int y, int *item) {
    int count[ITEM_COUNT] = {0}, best = 0;
    for (int dy = -3; dy <= 0; dy++)
        for (int dx = 0; dx < 4; dx++)
            if (inside(g, x + dx, y + dy)) count[tileOre(g->tiles[(y + dy) * g->w + x + dx])]++;
    for (int i = 1; i < ITEM_COUNT; i++)                 // tungsten first, as the harder one
        if (count[i] && (i == ITEM_TUNGSTEN || (best != ITEM_TUNGSTEN && count[i] > count[best]))) best = i;
    *item = best;
    return best ? count[best] : 0;
}

static void tickImpact(Game *g, Defense *d) {
    int cell = d->y * g->w + d->x, item = 0, tiles = impactOre(g, d->x, d->y, &item);
    float rate = d->angle * boostOf(g, cell), water = IMPACTDRILL_WATER * rate;
    d->item = item;
    if (tiles && rate > 0 && d->ammo + tiles <= IMPACTDRILL_CAPACITY && g->fluid[cell] == FLUID_WATER && g->liquid[cell] >= water) {
        g->liquid[cell] -= water;
        if ((d->progress += rate) >= IMPACTDRILL_TIME) { d->progress = 0; d->ammo += tiles; }
    }
    if (++d->reload >= DUMP_TICKS) {
        d->reload = 0;
        for (int i = 0; i < 4; i++)
            if (d->ammo && dump(g, d->x, d->y, &d->next, d->item)) d->ammo--;
    }
}
