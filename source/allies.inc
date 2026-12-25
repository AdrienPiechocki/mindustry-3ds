// What your units do besides shooting: move over land, water or air, mine, repair and build. GPL-3.0.

// Ships find their way over the water: one field towards the enemy cores, one towards the last order.
// Allocated only when a ship of yours sails.
static struct { const Game *of; uint16_t *auto_, *order; int cores, cell; } ships;

static void shipsReset(void) {
    free(ships.auto_);
    free(ships.order);
    memset(&ships, 0, sizeof ships);
}

// Steps over water from the sources already marked 0.
static void shipFlood(const Game *g, uint16_t *way, int *queue, int tail) {
    for (int head = 0; head < tail; head++) {
        int cell = queue[head];
        for (int d = 0; d < 4; d++) {
            int x = cell % g->w + DX[d], y = cell / g->w + DY[d], n = y * g->w + x;
            if (!inside(g, x, y) || way[n] != 0xffff || !SAILABLE(g->tiles[n]) || way[cell] >= 0xfffe) continue;
            way[n] = way[cell] + 1;
            queue[tail++] = n;
        }
    }
}

// Marks the water nearest to a point as the goal; returns the new end of the queue.
static int shipGoal(const Game *g, uint16_t *way, int *queue, int tail, int cx, int cy) {
    for (int r = 0; r < 24; r++) {
        int before = tail;
        for (int y = cy - r; y <= cy + r; y++)
            for (int x = cx - r; x <= cx + r; x++) {
                if ((abs(x - cx) != r && abs(y - cy) != r) || !inside(g, x, y)) continue;
                int n = y * g->w + x;
                if (SAILABLE(g->tiles[n]) && way[n]) { way[n] = 0; queue[tail++] = n; }
            }
        if (tail > before) break;
    }
    return tail;
}

static const uint16_t *shipWay(const Game *g, int order, float x, float y) {
    if (ships.of != g) { shipsReset(); ships.of = g; }
    int cells = g->w * g->h, cell = (int)y * g->w + (int)x;
    uint16_t **way = order ? &ships.order : &ships.auto_;
    if (*way && (order ? ships.cell == cell : ships.cores == g->coreCount)) return *way;
    if (!*way && !(*way = malloc(cells * sizeof **way))) return NULL;
    int *queue = malloc(cells * sizeof *queue), tail = 0;
    if (!queue) return NULL;
    memset(*way, 0xff, cells * sizeof **way);
    if (order) { tail = shipGoal(g, *way, queue, tail, (int)x, (int)y); ships.cell = cell; }
    else {
        for (int c = 0; c < g->coreCount; c++) tail = shipGoal(g, *way, queue, tail, (int)g->cores[c][0], (int)g->cores[c][1]);
        ships.cores = g->coreCount;
    }
    shipFlood(g, *way, queue, tail);
    free(queue);
    return *way;
}

static float boostOfUnit(int type);
// A step toward a point. Ships stay on the water and hovering units off the walls; both slide along them.
static void steer(Game *g, Unit *u, float tx, float ty) {
    const UnitStats *s = &UNITS[u->type];
    float dx = tx - u->x, dy = ty - u->y, len = hypotf(dx, dy);
    u->vx = u->vy = 0;
    if (len <= 0.01f) return;
    float speed = s->speed * unitSpeedMul(u) * (u->aloft ? boostOfUnit(u->type) : 1), step = len < speed ? len : speed, angle = atan2f(dy, dx);
    static const float TURN[5] = {0, 0.8f, -0.8f, 1.5708f, -1.5708f};
    bool sails = unitSails(u->type), hovers = unitHovers(u->type);
    for (int i = 0; i < (sails || hovers ? 5 : 1); i++) {
        float x = u->x + cosf(angle + TURN[i]) * step, y = u->y + sinf(angle + TURN[i]) * step;
        if (sails && !(inside(g, (int)x, (int)y) && SAILABLE(g->tiles[(int)y * g->w + (int)x]))) continue;
        if (hovers && !(inside(g, (int)x, (int)y) && HOVERABLE(g->tiles[(int)y * g->w + (int)x]))) continue;
        u->vx = x - u->x; u->vy = y - u->y;
        u->x = x; u->y = y;
        u->angle = angle + TURN[i];
        return;
    }
}

// Mono: to the nearest copper or lead, a load of twenty, back to the core. It never shoots, so reload
// keeps its trip: the tile, which ore, the load and a timer.
static void mineAway(Game *g, Unit *u) {
    int cell = u->reload >> 12, lead = u->reload >> 11 & 1, load = u->reload >> 6 & 31, timer = u->reload & 63;
    if (load >= 20) {                                    // home
        float x = g->coreX + 0.5f, y = g->coreY + 0.5f;
        steer(g, u, x, y);
        if (hypotf(x - u->x, y - u->y) < 2) { g->inventory[lead ? ITEM_LEAD : ITEM_COPPER] += load; u->reload = 0; }
        return;
    }
    if (!cell) {                                         // a new trip, for what the core has least of
        if (timer) { u->reload--; return; }              // no ore was found: look again in a second
        lead = g->inventory[ITEM_LEAD] < g->inventory[ITEM_COPPER];
        for (int pass = 0; pass < 2 && !cell; pass++) {
            if (pass) lead = !lead;
            int want = lead ? ITEM_LEAD : ITEM_COPPER, best = 1 << 30;
            for (int y = 0; y < g->h; y++)
                for (int x = 0; x < g->w; x++) {
                    int t = g->tiles[y * g->w + x];
                    if ((t & TILE_ITEM) != want || (t & 0xc0) || g->kind[y * g->w + x]) continue;
                    int d = (x - g->coreX) * (x - g->coreX) + (y - g->coreY) * (y - g->coreY);
                    if (d < best) { best = d; cell = y * g->w + x; }
                }
        }
        u->reload = cell ? cell << 12 | lead << 11 : 60;
        return;
    }
    float x = cell % g->w + 0.5f, y = cell / g->w + 0.5f;
    steer(g, u, x, y);
    if (hypotf(x - u->x, y - u->y) > 0.6f) return;
    if (++timer >= 60) { timer = 0; load += 5; }         // five a second
    u->reload = cell << 12 | lead << 11 | load << 6 | timer;
}

static bool helps(int type) {
    return type == UNIT_NOVA || type == UNIT_PULSAR || type == UNIT_QUASAR || type == UNIT_POLY || type == UNIT_MEGA || type == UNIT_OCT;
}

// Healers go to the nearest damaged building and repair it; the poly also finishes what is being built.
static bool assist(Game *g, Unit *u, bool fighting) {
    const UnitStats *s = &UNITS[u->type];
    bool flies = unitFlies(u->type);
    int goal = -1;
    float near = flies ? 1e9f : 12;                      // walkers only help around them
    if (u->type == UNIT_POLY)
        for (int i = 0; i < g->pendingCount; i++) {
            int cell = g->pending[i];
            float d = hypotf(cell % g->w + 0.5f - u->x, cell / g->w + 0.5f - u->y);
            if (g->todo[cell] > 1 && !g->removing[cell] && d < near) { near = d; goal = cell; }
        }
    bool building = goal >= 0;
    for (int i = 0; !building && i < g->defenseCount; i++) {
        const Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x;
        if (g->damage[cell] <= 0) continue;
        float away = hypotf(d->x + 0.5f - u->x, d->y + 0.5f - u->y);
        if (away < near) { near = away; goal = cell; }
    }
    if (goal < 0 || (fighting && !flies)) return false;
    float x = goal % g->w + 0.5f, y = goal / g->w + 0.5f;
    if (near > 3) steer(g, u, x, y);
    else {
        u->vx = u->vy = 0;
        u->angle = atan2f(y - u->y, x - u->x);
        if (building) g->todo[goal]--;                   // the drone places the last stroke
        else {
            g->damage[goal] -= s->hp / 400;              // a little each tick, more for the big ones
            if (g->damage[goal] < 0) g->damage[goal] = 0;
        }
    }
    return true;
}
