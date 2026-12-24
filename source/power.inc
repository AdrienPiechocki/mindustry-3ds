// Power networks, combustion generators and menders. Included by game.c. GPL-3.0.
static bool usesPower(int kind) { return kind == CELL_NODE || kind == CELL_GENERATOR || kind == CELL_MENDER; }

// As in the game: touching blocks share power, and a node reaches any power block around it.
bool powerLinked(const Game *g, const Defense *a, const Defense *b) {
    int ka = g->kind[a->y * g->w + a->x], kb = g->kind[b->y * g->w + b->x];
    if (!usesPower(ka) || !usesPower(kb)) return false;
    int dx = a->x - b->x, dy = a->y - b->y;
    if (abs(dx) + abs(dy) == 1) return true;
    return (ka == CELL_NODE || kb == CELL_NODE) && dx * dx + dy * dy <= NODE_RANGE * NODE_RANGE;
}

// Number the networks, keeping the number in next.
static void findNetworks(Game *g) {
    static int list[MAX_DEFENSES], stack[MAX_DEFENSES];
    int n = 0;
    for (int i = 0; i < g->defenseCount; i++) {
        int cell = g->defenses[i].y * g->w + g->defenses[i].x;
        if (usesPower(g->kind[cell])) {
            g->defenses[i].next = -1;
            if (!g->todo[cell]) list[n++] = i;
        }
    }
    int nets = 0;
    for (int i = 0; i < n; i++) {
        if (g->defenses[list[i]].next >= 0) continue;
        int top = 0;
        stack[top++] = list[i];
        g->defenses[list[i]].next = nets;
        while (top) {
            const Defense *a = &g->defenses[stack[--top]];
            for (int k = 0; k < n; k++) {
                Defense *b = &g->defenses[list[k]];
                if (b->next < 0 && powerLinked(g, a, b)) { b->next = nets; stack[top++] = list[k]; }
            }
        }
        nets++;
    }
}

// Heal every damaged building around the mender.
static void mend(Game *g, const Defense *m) {
    int r = (int)MENDER_RANGE;
    for (int y = m->y - r; y <= m->y + r; y++)
        for (int x = m->x - r; x <= m->x + r; x++) {
            if (!inside(g, x, y) || hypotf(x - m->x, y - m->y) > MENDER_RANGE) continue;
            int cell = y * g->w + x;
            if (g->kind[cell] == CELL_EMPTY || anchor(g, cell) != cell || g->damage[cell] <= 0) continue;
            float healed = g->damage[cell] - BLOCKS[toolOf(g->kind[cell])].health * MENDER_HEAL;
            g->damage[cell] = healed > 0 ? healed : 0;
        }
}

static void tickPower(Game *g) {
    static float supply[MAX_DEFENSES], demand[MAX_DEFENSES];
    findNetworks(g);
    for (int i = 0; i < g->defenseCount; i++) supply[i] = demand[i] = 0;
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int kind = g->kind[d->y * g->w + d->x];
        if (!usesPower(kind) || d->next < 0) continue;
        if (kind == CELL_GENERATOR) {
            if (d->progress <= 0 && d->ammo) { d->ammo--; d->progress = BURN_TIME; }
            if (d->progress > 0) { d->progress -= 1; supply[d->next] += GENERATOR_POWER; }
        } else if (kind == CELL_MENDER) demand[d->next] += MENDER_POWER;
    }
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        if (g->kind[d->y * g->w + d->x] != CELL_MENDER || d->next < 0) continue;
        float share = demand[d->next] > 0 ? supply[d->next] / demand[d->next] : 0;
        d->item = share > 0;                               // powered
        d->progress += share > 1 ? 1 : share;
        if (d->progress >= MENDER_RELOAD) { d->progress = 0; mend(g, d); }
    }
}
