// Water: pumps, conduits, routers and junctions. Included by game.c. GPL-3.0.
static float liquidRoom(int kind) {
    if (erTurret(kind)) return erTurret(kind)->fluid || erTurret(kind)->liquid_ammo ? erTurret(kind)->hold : 0;
    switch (kind) {
    case CELL_PUMP: return PUMP_LIQUID;
    case CELL_RPUMP: return RPUMP_LIQUID;
    case CELL_IPUMP: return IPUMP_LIQUID;
    case CELL_CONDUIT: return CONDUIT_LIQUID;
    case CELL_RCONDUIT: return RCONDUIT_LIQUID;
    case CELL_IMPACTDRILL: return IMPACTDRILL_LIQUID;
    case CELL_LBORE: return LBORE_LIQUID;
    case CELL_UNITTOWER: return UNITTOWER_LIQUID;
    case CELL_CARGOLOADER: return 40;
    case CELL_REGEN: return REGEN_LIQUID;
    case CELL_BUILDTOWER: return BUILDTOWER_LIQUID;
    case CELL_SHOCKTOWER: return SHOCKTOWER_LIQUID;
    case CELL_LCRUSHER: return LCRUSHER_LIQUID;
    case CELL_ERUPTION: return ERUPTION_LIQUID;
    case CELL_CHEMGEN: case CELL_PYROGEN: case CELL_FLUXGEN: case CELL_NEOGEN: return genOf(kind)->hold;
    case CELL_PCONDUIT: return PCONDUIT_LIQUID;
    case CELL_PLCONDUIT: return PLCONDUIT_LIQUID;
    case CELL_PHCONDUIT: return PHCONDUIT_LIQUID;
    case CELL_LCONTAINER: return LCONTAINER_LIQUID;
    case CELL_ERLCONTAINER: return ERLCONTAINER_LIQUID;
    case CELL_ERLTANK: return ERLTANK_LIQUID;
    case CELL_ERLROUTER: return LROUTER_LIQUID;
    case CELL_ERBCONDUIT: return BRIDGE_CONDUIT_LIQUID;
    case CELL_SLAGINCINERATOR: return 20;
    case CELL_LTANK: return LTANK_LIQUID;
    case CELL_EXPONENTIAL: return EXPONENTIAL_LIQUID;
    case CELL_TETRATIVE: return TETRATIVE_LIQUID;
    case CELL_TANKREFAB: return TANKREFAB_LIQUID;
    case CELL_MECHREFAB: return MECHREFAB_LIQUID;
    case CELL_PRIMEREFAB: return PRIMEREFAB_LIQUID;
    case CELL_TANKASSEMBLER: return TANKASSEMBLER_LIQUID;
    case CELL_SHIPASSEMBLER: return SHIPASSEMBLER_LIQUID;
    case CELL_MECHASSEMBLER: return MECHASSEMBLER_LIQUID;
    case CELL_SHIPREFAB: return SHIPREFAB_LIQUID;
    case CELL_ADVPAD: return ADVPAD_LIQUID;
    case CELL_HYPER: return 10;
    case CELL_LANDPAD: return LANDING_LIQUID;
    case CELL_DIFF: return DIFF_LIQUID;
    case CELL_REACTOR: return REACTOR_LIQUID;
    case CELL_IMPACT: return IMPACT_LIQUID;
    case CELL_BLASTDRILL: return BLASTDRILL_LIQUID;
    case CELL_LROUTER: return LROUTER_LIQUID;
    case CELL_BCONDUIT: return BRIDGE_CONDUIT_LIQUID;
    case CELL_STEAM: return STEAM_LIQUID;
    case CELL_DRILL: return DRILL_LIQUID;
    case CELL_PDRILL: return PDRILL_LIQUID;
    case CELL_LDRILL: return LDRILL_LIQUID;
    case CELL_WAVE: return WAVE_LIQUID;
    case CELL_TSUNAMI: return TSUNAMI_LIQUID;
    case CELL_SWARMER: case CELL_CYCLONE: case CELL_SPECTRE: case CELL_MELTDOWN: case CELL_FORESHADOW: case CELL_FORCE:
    case CELL_DUO: case CELL_SCATTER: case CELL_SCORCH: case CELL_HAIL: case CELL_SALVO: return TURRET_LIQUID;
    default: { const Recipe *r = recipeOf(kind); return r && (r->fluid || r->made) ? r->hold : 0; }
    }
}

// Move water from the block anchored on `from` into the tile (x, y), going in direction dir.
// level: only let it run towards a block that is emptier, so that routers do not trade it back and forth.
// Water cools a turret or a drill; cryofluid does it better.
static float coolantOf(int fluid) { return fluid == FLUID_WATER ? 1 : fluid == FLUID_CRYO ? 2.25f : 0; }

static int factoryFluid(int kind) {
    if (kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER) return FLUID_CYANOGEN;
    if (kind == CELL_PRIMEREFAB) return FLUID_NITROGEN;
    return kind == CELL_TANKREFAB || kind == CELL_MECHREFAB || kind == CELL_SHIPREFAB ? FLUID_HYDROGEN : FLUID_CRYO;
}

// Whether a block takes this liquid: pipes take any, the rest what they burn or cool with.
static bool takes(int kind, int fluid) {
    if (isConduit(kind) || isTank(kind) || isBridge(kind) || kind == CELL_WAVE || kind == CELL_TSUNAMI) return true;
    const Recipe *r = recipeOf(kind);
    if (r) return fluid == r->fluid;
    if (kind == CELL_HYPER) return fluid == FLUID_CRYO;
    if (kind == CELL_SLAGINCINERATOR) return fluid == FLUID_SLAG;
    const ErTurret *er = erTurret(kind);
    if (er && er->liquid_ammo) return fluid == er->ammo[0].item || fluid == er->ammo[1].item;
    if (er) return fluid == er->fluid;
    if (kind == CELL_ADVPAD) return fluid == FLUID_OIL;
    if (kind == CELL_TANKREFAB || kind == CELL_MECHREFAB || kind == CELL_SHIPREFAB || kind == CELL_PRIMEREFAB
        || kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER) return fluid == factoryFluid(kind);
    if (kind == CELL_IMPACTDRILL) return fluid == FLUID_WATER;
    if (kind == CELL_UNITTOWER) return fluid == FLUID_OZONE;
    if (kind == CELL_CARGOLOADER) return fluid == FLUID_NITROGEN;
    if (kind == CELL_REGEN) return fluid == FLUID_HYDROGEN;
    if (kind == CELL_BUILDTOWER) return fluid == FLUID_NITROGEN;
    if (kind == CELL_SHOCKTOWER) return fluid == FLUID_CYANOGEN;
    if (kind == CELL_LBORE || kind == CELL_LCRUSHER || kind == CELL_ERUPTION) return fluid == FLUID_HYDROGEN;
    if (kind == CELL_DIFF || kind == CELL_REACTOR || kind == CELL_IMPACT || kind == CELL_EXPONENTIAL || kind == CELL_TETRATIVE)
        return fluid == FLUID_CRYO;
    if (isTurret(kind) || kind == CELL_FORCE) return coolantOf(fluid) > 0;
    return fluid == FLUID_WATER;
}

static void pour(Game *g, int from, int x, int y, int dir, bool level) {
    for (int hops = 0; hops < 8; hops++) {
        if (!inside(g, x, y) || !isLiquidJunction(g->kind[y * g->w + x]) || !gameReady(g, y * g->w + x)) break;
        x += DX[dir]; y += DY[dir];                          // a junction carries it straight on
    }
    if (!inside(g, x, y)) return;
    int cell = y * g->w + x, kind = g->kind[cell];
    if (kind == CELL_EMPTY || isPump(kind) || !gameReady(g, cell)) return;
    if (isConduit(kind) && g->defenses[g->index[cell]].from == (dir + 2) % 4) return;   // head on
    int to = anchor(g, cell);
    float room = liquidRoom(kind);
    const Recipe *r = recipeOf(kind);
    if (r && r->fluid && r->made) {                       // what it uses is kept apart from what it makes
        Defense *e = &g->defenses[g->index[cell]];
        float cap = r->use * 10 > 4 ? r->use * 10 : 4, space = cap - e->held[0] / 100.0f, in = g->liquid[from] < space ? g->liquid[from] : space;
        if (to != from && g->fluid[from] == r->fluid && in >= 0.01f) { e->held[0] += (int)(in * 100); g->liquid[from] -= (int)(in * 100) / 100.0f; }
        return;
    }
    int fluid = g->fluid[from];
    const GenDef *gen = genOf(g->kind[to]);
    if (gen) {                                             // each liquid into its own store
        Defense *e = &g->defenses[g->index[cell]];
        for (int k = 0; k < 2 && to != from; k++) {
            if (gen->fluid[k] != fluid || gen->use[k] <= 0) continue;
            float cap = gen->use[k] * 30 > 8 ? gen->use[k] * 30 : 8, space = cap - e->held[k] / 100.0f;
            float in = g->liquid[from] < space ? g->liquid[from] : space;
            if (in >= 0.01f) { e->held[k] += (int)(in * 100); g->liquid[from] -= (int)(in * 100) / 100.0f; }
        }
        return;
    }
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
        if (!isPump(kind) && !isConduit(kind) && !isTank(kind) && kind != CELL_PYROGEN && kind != CELL_BCONDUIT && kind != CELL_ERBCONDUIT && kind != CELL_PHCONDUIT) continue;
        if (g->todo[cell]) continue;
        if (isPump(kind)) {                                  // the powered ones: item is their share
            int fluid = g->tiles[cell] & TILE_OIL ? FLUID_OIL : FLUID_WATER;
            float rate = kind == CELL_PUMP ? PUMP_RATE : (kind == CELL_RPUMP ? RPUMP_RATE : IPUMP_RATE) * d->item / 1000.0f;
            if (g->liquid[cell] < 0.001f) g->fluid[cell] = fluid;
            if (g->fluid[cell] == fluid) g->liquid[cell] += rate * boostOf(g, cell);
            if (g->liquid[cell] > liquidRoom(kind)) g->liquid[cell] = liquidRoom(kind);
        }
        if (g->liquid[cell] <= 0) continue;
        bool bridge = kind == CELL_BCONDUIT || kind == CELL_ERBCONDUIT || kind == CELL_PHCONDUIT;
        if (isConduit(kind)) pour(g, cell, d->x + DX[d->from], d->y + DY[d->from], d->from, false);
        else if (bridge && gameBridgeEnd(g, d) >= 0) {       // across the span
            int to = gameBridgeEnd(g, d);
            if (kind != CELL_PHCONDUIT || d->item > 0) pour(g, cell, to % g->w, to / g->w, 0, false);
        } else if (sizeOf(kind) == 1) {
            for (int dir = 0; dir < 4; dir++)
                if (!bridge || !bridgeFeeds(g, d, dir)) pour(g, cell, d->x + DX[dir], d->y + DY[dir], dir, isTank(kind));
        } else pourAround(g, cell, d->x, d->y, isTank(kind));
    }
}
