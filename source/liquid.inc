// Water: pumps, conduits, routers and junctions. Included by game.c. GPL-3.0.
static float liquidRoom(int kind) {
    switch (kind) {
    case CELL_PUMP: return PUMP_LIQUID;
    case CELL_CONDUIT: return CONDUIT_LIQUID;
    case CELL_LROUTER: return LROUTER_LIQUID;
    case CELL_BCONDUIT: return BRIDGE_CONDUIT_LIQUID;
    case CELL_STEAM: return STEAM_LIQUID;
    case CELL_DRILL: return DRILL_LIQUID;
    case CELL_PDRILL: return PDRILL_LIQUID;
    case CELL_LDRILL: return LDRILL_LIQUID;
    case CELL_EXTRACTOR: return EXTRACTOR_LIQUID;
    case CELL_COMPRESSOR: return COMPRESSOR_LIQUID;
    case CELL_WAVE: return WAVE_LIQUID;
    case CELL_TSUNAMI: return TSUNAMI_LIQUID;
    case CELL_SWARMER: case CELL_CYCLONE: case CELL_SPECTRE: case CELL_MELTDOWN: case CELL_FORESHADOW: case CELL_FORCE:
    case CELL_DUO: case CELL_SCATTER: case CELL_SCORCH: case CELL_HAIL: case CELL_SALVO: return TURRET_LIQUID;
    default: return 0;
    }
}

// Move water from the block anchored on `from` into the tile (x, y), going in direction dir.
// level: only let it run towards a block that is emptier, so that routers do not trade it back and forth.
// Whether a block takes this liquid: pipes take any, the rest what they burn or cool with.
static bool takes(int kind, int fluid) {
    if (kind == CELL_CONDUIT || kind == CELL_LROUTER || kind == CELL_BCONDUIT) return true;
    if (kind == CELL_WAVE || kind == CELL_TSUNAMI) return true;
    if (kind == CELL_COMPRESSOR) return fluid == FLUID_OIL;
    return fluid == FLUID_WATER;
}

static void pour(Game *g, int from, int x, int y, int dir, bool level) {
    for (int hops = 0; hops < 8; hops++) {
        if (!inside(g, x, y) || g->kind[y * g->w + x] != CELL_LJUNCTION || !gameReady(g, y * g->w + x)) break;
        x += DX[dir]; y += DY[dir];                          // a junction carries it straight on
    }
    if (!inside(g, x, y)) return;
    int cell = y * g->w + x, kind = g->kind[cell];
    if (kind == CELL_EMPTY || kind == CELL_PUMP || !gameReady(g, cell)) return;
    if (kind == CELL_CONDUIT && g->defenses[g->index[cell]].from == (dir + 2) % 4) return;   // head on
    int to = anchor(g, cell);
    float room = liquidRoom(kind);
    if (kind == CELL_EXTRACTOR) {                          // its water is kept apart from its oil
        Defense *e = &g->defenses[g->index[cell]];
        float in = g->liquid[from] < 2 - e->held[0] / 100.0f ? g->liquid[from] : 2 - e->held[0] / 100.0f;
        if (g->fluid[from] == FLUID_WATER && in >= 0.01f) { e->held[0] += (int)(in * 100); g->liquid[from] -= (int)(in * 100) / 100.0f; }
        return;
    }
    int fluid = g->fluid[from];
    if (to == from || room <= 0 || !takes(g->kind[to], fluid)) return;
    if (g->liquid[to] > 0.001f && g->fluid[to] != fluid) return;   // one liquid at a time
    float amount = g->liquid[from], space = room - g->liquid[to];
    if (level) {
        float above = g->liquid[from] / liquidRoom(g->kind[from]) - g->liquid[to] / room;
        if (above <= 0) return;
        float share = above * (room < liquidRoom(g->kind[from]) ? room : liquidRoom(g->kind[from])) / 2;
        if (share < amount) amount = share;
    }
    if (amount > space) amount = space;
    if (amount <= 0) return;
    g->liquid[from] -= amount;
    g->liquid[to] += amount;
    g->fluid[to] = fluid;
}

static void tickLiquids(Game *g) {
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x, kind = g->kind[cell];
        if (kind != CELL_PUMP && kind != CELL_CONDUIT && kind != CELL_LROUTER && kind != CELL_BCONDUIT) continue;
        if (g->todo[cell]) continue;
        if (kind == CELL_PUMP) {
            g->fluid[cell] = g->tiles[cell] & TILE_OIL ? FLUID_OIL : FLUID_WATER;
            g->liquid[cell] += PUMP_RATE * boostOf(g, cell);
            if (g->liquid[cell] > PUMP_LIQUID) g->liquid[cell] = PUMP_LIQUID;
        }
        if (g->liquid[cell] <= 0) continue;
        if (kind == CELL_CONDUIT) pour(g, cell, d->x + DX[d->from], d->y + DY[d->from], d->from, false);
        else if (kind == CELL_BCONDUIT && gameBridgeEnd(g, d) >= 0) {       // across the span
            int to = gameBridgeEnd(g, d);
            pour(g, cell, to % g->w, to / g->w, 0, false);
        } else for (int dir = 0; dir < 4; dir++)
            if (kind != CELL_BCONDUIT || !bridgeFeeds(g, d, dir))
                pour(g, cell, d->x + DX[dir], d->y + DY[dir], dir, kind == CELL_LROUTER);
    }
}
