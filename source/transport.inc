// What your units do on order in command mode: nova, pulsar, quasar and vela boost over the ground;
// mega, quad, oct, quell and disrupt pick up units and blocks and set them down elsewhere. GPL-3.0.
static float boostOfUnit(int type) {
    return type == UNIT_NOVA || type == UNIT_QUASAR ? 2 : type == UNIT_PULSAR ? 1.6f : type == UNIT_VELA ? 2.4f : 0;
}
static int capacityOf(int type) {                        // payload room, in the game's square units
    return type == UNIT_MEGA ? 256 : type == UNIT_QUAD ? 576 : type == UNIT_OCT ? 1936
         : type == UNIT_QUELL ? 1024 : type == UNIT_DISRUPT ? 2304 : 0;
}
bool gameCanBoost(int type) { return boostOfUnit(type) > 0; }
bool gameCanCarry(int type) { return capacityOf(type) > 0; }

void gameBoost(Game *g) {                                // up if one of the chosen is down
    bool up = false;
    for (int i = 0; i < g->allyCount; i++)
        up = up || (g->chosen[i] && gameCanBoost(g->allies[i].type) && !g->allies[i].aloft);
    for (int i = 0; i < g->allyCount; i++)
        if (g->chosen[i] && gameCanBoost(g->allies[i].type)) g->allies[i].aloft = up;
}

int gameCarried(const Game *g, int ally) {
    int n = 0;
    for (int i = 0; i < g->cargoCount; i++) n += g->cargo[i].owner == ally;
    return n;
}

static int roomLeft(const Game *g, int ally) {
    int room = capacityOf(g->allies[ally].type);
    for (int i = 0; i < g->cargoCount; i++) {
        const Cargo *c = &g->cargo[i];
        if (c->owner != ally) continue;
        float side = c->tool ? gameSize(c->tool - 1) * 8 : UNIT_HIT[c->unit.type];
        room -= (int)(side * side);
    }
    return room;
}

// The nearest of your ground units under a carrier, else the block it is over.
static bool pickUp(Game *g, int i) {
    if (g->cargoCount >= MAX_CARGO) return false;
    const Unit *u = &g->allies[i];
    int room = roomLeft(g, i), found = -1;
    float best = 1.8f;
    for (int k = 0; k < g->allyCount; k++) {
        const Unit *o = &g->allies[k];
        if (k == i || unitFlies(o->type) || o->aloft || UNIT_HIT[o->type] * UNIT_HIT[o->type] > room) continue;
        float d = hypotf(o->x - u->x, o->y - u->y);
        if (d < best) { best = d; found = k; }
    }
    if (found >= 0) {
        g->cargo[g->cargoCount++] = (Cargo){.owner = i, .unit = g->allies[found]};
        removeAlly(g, found);                            // the carrier's number may change with it
        g->allyDirty = true;
        return true;
    }
    int x = (int)u->x, y = (int)u->y;
    if (!inside(g, x, y) || isCore(g, x, y)) return false;
    int cell = y * g->w + x, kind = g->kind[cell];
    if (kind == CELL_EMPTY) return false;
    int at = anchor(g, cell), size = gameSize(kind - 1);
    if (g->todo[at] || size * size * 64 > room) return false;
    Cargo c = {.owner = i, .tool = kind, .damage = g->damage[at], .liquid = g->liquid[at], .fluid = g->fluid[at]};
    if (isBeltTool(kind - 1)) c.dir = g->conveyors[g->index[at]].dir;
    else if (!isDrill(kind)) c.block = g->defenses[g->index[at]];
    g->cargo[g->cargoCount++] = c;
    erase(g, at, false);
    compactPending(g);
    g->pathDirty = g->allyDirty = true;
    return true;
}

// Set the last thing picked up down where the carrier is, if there is room for it there.
static bool setDown(Game *g, int i) {
    int last = -1;
    for (int k = 0; k < g->cargoCount; k++) if (g->cargo[k].owner == i) last = k;
    if (last < 0) return false;
    Cargo c = g->cargo[last];
    int x = (int)g->allies[i].x, y = (int)g->allies[i].y;
    if (!inside(g, x, y)) return false;
    if (!c.tool) {
        int tile = g->tiles[y * g->w + x];
        if (g->allyCount >= MAX_ALLIES || (!unitHovers(c.unit.type) && (tile & 0x80)) || g->kind[y * g->w + x]) return false;
        c.unit.x = x + 0.5f; c.unit.y = y + 0.5f;
        int k = g->allyCount++;
        g->allies[k] = c.unit;
        g->order[k] = ORDER_MOVE; g->chosen[k] = 0;
        g->orderX[k] = c.unit.x; g->orderY[k] = c.unit.y;
    } else {
        int tool = c.tool - 1, size = gameSize(tool), ax = x - (size - 1) / 2, ay = y + (size - 1) / 2;
        for (int k = 1; k < ITEM_COUNT; k++) g->inventory[k] += BLOCKS[tool].cost[k];      // moving it is free
        if (!gameBuild(g, tool, ax, ay, isBeltTool(tool) ? c.dir : c.block.from)) {
            for (int k = 1; k < ITEM_COUNT; k++) g->inventory[k] -= BLOCKS[tool].cost[k];
            return false;
        }
        int cell = ay * g->w + ax;
        g->todo[cell] = 0;
        compactPending(g);
        g->damage[cell] = c.damage; g->liquid[cell] = c.liquid; g->fluid[cell] = c.fluid;
        if (!isBeltTool(tool) && !isDrill(c.tool)) {     // with what it held
            c.block.x = ax; c.block.y = ay;
            g->defenses[g->index[cell]] = c.block;
        }
    }
    g->cargo[last] = g->cargo[--g->cargoCount];
    g->pathDirty = g->allyDirty = true;
    return true;
}

void gamePickUp(Game *g) {
    for (int i = 0; i < g->allyCount; i++)               // chosen[] follows the units as they move down
        if (g->chosen[i] && gameCanCarry(g->allies[i].type)) pickUp(g, i);
}
void gameSetDown(Game *g) {
    for (int i = 0; i < g->allyCount; i++)
        if (g->chosen[i] && gameCanCarry(g->allies[i].type)) setDown(g, i);
}
