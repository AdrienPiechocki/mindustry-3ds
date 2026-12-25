// Heat passes by contact: from a heater to what touches it, shared between everything it reaches,
// through redirectors and routers if need be. queued[0] is what a block gives, queued[1] what it gets.
#define HEAT_REACH 64
static int heatNeed(int kind) {
    const Recipe *r = recipeOf(kind);
    return r ? r->heat : genOf(kind) ? genOf(kind)->heat : erTurret(kind) ? erTurret(kind)->heat : 0;
}

static void tickHeat(Game *g) {
    bool any = false;
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        const Recipe *r = recipeOf(g->kind[d->y * g->w + d->x]);
        if (heatNeed(g->kind[d->y * g->w + d->x])) d->queued[1] = 0;
        if (((r && r->gives) || g->kind[d->y * g->w + d->x] == CELL_NEOGEN) && d->queued[0]) any = true;
    }
    if (!any) return;
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *from = &g->defenses[i];
        const Recipe *r = recipeOf(g->kind[from->y * g->w + from->x]);
        if (!((r && r->gives) || g->kind[from->y * g->w + from->x] == CELL_NEOGEN) || !from->queued[0]) continue;
        int seen[HEAT_REACH], found = 1, takers[HEAT_REACH], takerCount = 0;
        seen[0] = i;
        for (int n = 0; n < found; n++) {
            Defense *d = &g->defenses[seen[n]];
            int size = sizeOf(g->kind[d->y * g->w + d->x]);
            for (int j = 0; j < 4 * size; j++) {
                int side = j / size, along = j % size;
                int x = side == 0 ? d->x + size : side == 2 ? d->x - 1 : d->x + along, y = side == 1 ? d->y + 1 : side == 3 ? d->y - size : d->y - along;
                if (!inside(g, x, y)) continue;
                int cell = y * g->w + x, kind = g->kind[cell];
                if (!isHeatCarrier(kind) && !heatNeed(kind)) continue;
                if (!gameReady(g, cell)) continue;
                int index = g->index[cell], k = 0;
                if (isHeatCarrier(kind)) {
                    while (k < found && seen[k] != index) k++;
                    if (k == found && found < HEAT_REACH) seen[found++] = index;
                } else {
                    while (k < takerCount && takers[k] != index) k++;
                    if (k == takerCount && takerCount < HEAT_REACH) takers[takerCount++] = index;
                }
            }
        }
        for (int k = 0; k < takerCount; k++) {
            int got = g->defenses[takers[k]].queued[1] + (from->queued[0] + takerCount - 1) / takerCount;
            g->defenses[takers[k]].queued[1] = got > 255 ? 255 : got;
        }
    }
}
