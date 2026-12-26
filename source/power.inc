// Power networks, combustion generators and menders. Included by game.c. GPL-3.0.
// What the newer blocks draw.

// A generator keeps each of its liquids apart, in hundredths; the flux reactor also wants heat, and the
// neoplasia one a phase fabric now and then. What it makes besides runs out into the pipes around.
static float generate(Game *g, Defense *d, const GenDef *gen) {
    int cell = d->y * g->w + d->x;
    float share = gen->heat ? fminf(1, (float)d->queued[1] / gen->heat) : 1;
    d->queued[0] = 0;
    for (int k = 0; k < 2; k++)
        if (gen->use[k] > 0 && d->held[k] < (int)(gen->use[k] * 100) + 1) return 0;
    if (gen->item) {
        if (d->progress <= 0) {
            if (!d->held[2]) return 0;
            d->held[2]--;
            d->progress = gen->item_ticks;
        }
        d->progress -= 1;
    }
    if (share <= 0) return 0;
    for (int k = 0; k < 2; k++) {
        int spent = (int)(gen->use[k] * share * 100 + 0.5f);
        d->held[k] -= spent < d->held[k] ? spent : d->held[k];
    }
    if (gen->made != FLUID_NONE) {
        g->fluid[cell] = gen->made;
        g->liquid[cell] = fminf(g->liquid[cell] + gen->made_rate, gen->hold);
    }
    d->queued[0] = gen->gives;
    return gen->power * share;
}

static float powerUse(int kind) {
    if (erTurret(kind)) return erTurret(kind)->power;
    switch (kind) {
    case CELL_PARALLAX: return PARALLAX_POWER;
    case CELL_SEGMENT: return SEGMENT_POWER;
    case CELL_MELTDOWN: return MELTDOWN_POWER;
    case CELL_FORESHADOW: return FORESHADOW_POWER;
    case CELL_MENDPRO: return MENDPRO_POWER;
    case CELL_OVERDRIVE: return OVERDRIVE_POWER;
    case CELL_DOME: return DOME_POWER;
    case CELL_FORCE: return FORCE_POWER;
    case CELL_REPAIR: return POINT_POWER;
    case CELL_REPAIRTURRET: return REPAIRTURRET_POWER;
    case CELL_RPUMP: return RPUMP_POWER;
    case CELL_IPUMP: return IPUMP_POWER;
    case CELL_PHBRIDGE: case CELL_PHCONDUIT: return PHASE_POWER;
    case CELL_INCINERATOR: return INCINERATOR_POWER;
    case CELL_ADVPAD: return ADVPAD_POWER;
    case CELL_BORE: return BORE_POWER;
    case CELL_LBORE: return LBORE_POWER;
    case CELL_UNITTOWER: return UNITTOWER_POWER;
    case CELL_PAYDRIVER: return PAYDRIVER_POWER;
    case CELL_LPAYDRIVER: return LPAYDRIVER_POWER;
    case CELL_CONSTRUCTOR: return CONSTRUCTOR_POWER;
    case CELL_LCONSTRUCTOR: return LCONSTRUCTOR_POWER;
    case CELL_DECONSTRUCTOR: return DECONSTRUCTOR_POWER;
    case CELL_SDECONSTRUCTOR: return SDECONSTRUCTOR_POWER;
    case CELL_LOADPAY: return LOADPAY_POWER;
    case CELL_UNLOADPAY: return UNLOADPAY_POWER;
    case CELL_CARGOLOADER: return CARGOLOADER_POWER;
    case CELL_REGEN: return REGEN_POWER;
    case CELL_BUILDTOWER: return BUILDTOWER_POWER;
    case CELL_SHOCKTOWER: return SHOCKTOWER_POWER;
    case CELL_LCRUSHER: return LCRUSHER_POWER;
    case CELL_ERUPTION: return ERUPTION_POWER;
    case CELL_CRUSHER: return CRUSHER_POWER;
    case CELL_IMPACTDRILL: return IMPACTDRILL_POWER;
    case CELL_MASSDRIVER: return DRIVER_POWER;
    case CELL_ACCELERATOR: return ACCELERATOR_POWER;
    case CELL_IMPACT: return IMPACT_INPUT;
    case CELL_RADAR: return RADAR_POWER;
    default: return recipeOf(kind) ? recipeOf(kind)->power : 0;
    }
}
static bool usesPower(int kind) { return kind == CELL_NODE || kind == CELL_GENERATOR || kind == CELL_MENDER
    || kind == CELL_STEAM || kind == CELL_KILN || kind == CELL_SMELTER || kind == CELL_ARC || kind == CELL_LANCER || isFactory(kind)
    || kind == CELL_BATTERY || kind == CELL_BIGBATTERY || kind == CELL_BIGNODE || kind == CELL_SOLAR || kind == CELL_DIFF || kind == CELL_RTG || kind == CELL_REACTOR
    || kind == CELL_BIGSOLAR || kind == CELL_SURGETOWER || kind == CELL_CONDENSER || kind == CELL_BEAMNODE || genOf(kind) || kind == CELL_BEAMTOWER || kind == CELL_BEAMLINK || kind == CELL_THERMAL || powerUse(kind) > 0; }
static float nodeRange(int kind) { return kind == CELL_NODE ? NODE_RANGE : kind == CELL_BIGNODE ? BIG_NODE_RANGE : kind == CELL_SURGETOWER ? SURGETOWER_RANGE : kind == CELL_BEAMNODE ? BEAM_RANGE : kind == CELL_BEAMTOWER ? BEAMTOWER_RANGE : 0; }
static int gap(int a0, int a1, int b0, int b1) { return a0 > b1 ? a0 - b1 : b0 > a1 ? b0 - a1 : 0; }

// As in the game: touching blocks share power, and a node reaches any power block around it.
bool powerLinked(const Game *g, const Defense *a, const Defense *b) {
    int ka = g->kind[a->y * g->w + a->x], kb = g->kind[b->y * g->w + b->x];
    if (!usesPower(ka) || !usesPower(kb)) return false;
    // distance between the two footprints
    int sa = sizeOf(ka), sb = sizeOf(kb);
    int dx = gap(a->x, a->x + sa - 1, b->x, b->x + sb - 1), dy = gap(a->y - sa + 1, a->y, b->y - sb + 1, b->y);
    if (dx + dy == 1) return true;
    if (ka == CELL_BEAMLINK && kb == CELL_BEAMLINK) return dx * dx + dy * dy <= BEAMLINK_RANGE * BEAMLINK_RANGE;
    float range = nodeRange(ka) > nodeRange(kb) ? nodeRange(ka) : nodeRange(kb);
    return dx * dx + dy * dy <= range * range;
}

static int netOf[MAX_DEFENSES];
static float lastSupply[MAX_DEFENSES], lastDemand[MAX_DEFENSES];      // what logic reads
// Number the networks.
static void findNetworks(Game *g) {
    static int list[MAX_DEFENSES], stack[MAX_DEFENSES];
    int n = 0;
    for (int i = 0; i < g->defenseCount; i++) {
        int cell = g->defenses[i].y * g->w + g->defenses[i].x;
        if (usesPower(g->kind[cell])) {
            netOf[i] = -1;
            if (!g->todo[cell]) list[n++] = i;
        }
    }
    int nets = 0;
    for (int i = 0; i < n; i++) {
        if (netOf[list[i]] >= 0) continue;
        int top = 0;
        stack[top++] = list[i];
        netOf[list[i]] = nets;
        while (top) {
            const Defense *a = &g->defenses[stack[--top]];
            for (int k = 0; k < n; k++) {
                Defense *b = &g->defenses[list[k]];
                if (netOf[list[k]] < 0 && powerLinked(g, a, b)) { netOf[list[k]] = nets; stack[top++] = list[k]; }
            }
        }
        nets++;
    }
}

// What a network's batteries hold, and the room they have in all.
static float charge(const Game *g, int net, float *room) {
    float held = 0;
    *room = 0;
    for (int i = 0; i < g->defenseCount; i++) {
        const Defense *d = &g->defenses[i];
        int kind = g->kind[d->y * g->w + d->x];
        if ((kind != CELL_BATTERY && kind != CELL_BIGBATTERY) || netOf[i] != net) continue;
        held += d->progress;
        *room += kind == CELL_BATTERY ? BATTERY_CAPACITY : BIG_BATTERY_CAPACITY;
    }
    return held;
}
static void shareCharge(Game *g, int net, float part) {      // every battery of a network, as full
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int kind = g->kind[d->y * g->w + d->x];
        if ((kind == CELL_BATTERY || kind == CELL_BIGBATTERY) && netOf[i] == net)
            d->progress = part * (kind == CELL_BATTERY ? BATTERY_CAPACITY : BIG_BATTERY_CAPACITY);
    }
}

// A diode lets the charge of the batteries behind it flow to those in front, never back.
static void moveThroughDiodes(Game *g) {
    for (int i = 0; i < g->defenseCount; i++) {
        const Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x;
        if (g->kind[cell] != CELL_DIODE || g->todo[cell]) continue;
        int net[2] = {-1, -1};
        for (int side = 0; side < 2; side++) {
            int x = d->x + (side ? DX[d->from] : -DX[d->from]), y = d->y + (side ? DY[d->from] : -DY[d->from]);
            if (!inside(g, x, y) || g->kind[y * g->w + x] == CELL_EMPTY) continue;
            int at = anchor(g, y * g->w + x), kind = g->kind[at];
            if (usesPower(kind) && !isDrill(kind)) net[side] = netOf[g->index[at]];
        }
        if (net[0] < 0 || net[1] < 0 || net[0] == net[1]) continue;
        float backRoom, frontRoom, back = charge(g, net[0], &backRoom), front = charge(g, net[1], &frontRoom);
        if (backRoom <= 0 || frontRoom <= 0 || back / backRoom <= front / frontRoom) continue;
        float amount = back * (back / backRoom - front / frontRoom) / 2;
        amount = fminf(amount, frontRoom - front);
        shareCharge(g, net[0], (back - amount) / backRoom);
        shareCharge(g, net[1], (front + amount) / frontRoom);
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

// The laser and airblast drills draw power like a block: from a neighbour or a node in reach.
#define LDRILL_DRAW 1.1f
#define BLASTDRILL_DRAW 3.0f
static int drillNet[MAX_DRILLS];
static float drillShare[MAX_DRILLS];
static float drillDraw(int tool) { return tool == TOOL_LDRILL ? LDRILL_DRAW : tool == TOOL_BLASTDRILL ? BLASTDRILL_DRAW : 0; }

static void findDrillNetworks(const Game *g) {
    for (int k = 0; k < g->drillCount; k++) {
        const Drill *m = &g->drills[k];
        drillNet[k] = -1;
        if (drillDraw(m->tool) <= 0 || g->todo[m->y * g->w + m->x]) continue;
        int size = gameSize(m->tool);
        for (int i = 0; i < g->defenseCount && drillNet[k] < 0; i++) {
            const Defense *b = &g->defenses[i];
            int kind = g->kind[b->y * g->w + b->x];
            if (!usesPower(kind) || netOf[i] < 0) continue;
            int other = sizeOf(kind);
            int dx = gap(m->x, m->x + size - 1, b->x, b->x + other - 1), dy = gap(m->y - size + 1, m->y, b->y - other + 1, b->y);
            float range = nodeRange(kind);
            if (dx + dy == 1 || (range > 0 && dx * dx + dy * dy <= range * range)) drillNet[k] = netOf[i];
        }
    }
}

// How much of its power a drill gets: all of it for those that need none.
float gameDrillPower(const Game *g, int i) { return drillDraw(g->drills[i].tool) > 0 ? drillShare[i] : 1; }

static void tickPower(Game *g) {
    static float supply[MAX_DEFENSES], demand[MAX_DEFENSES];
    int melted = -1;
    // the networks only change with the buildings: looked at again when they do
    static unsigned seen;
    static const Game *of;
    unsigned now = (unsigned)g->defenseCount * 2654435761u ^ (unsigned)g->pendingCount * 40503u ^ layoutClock * 7919u
                 ^ (unsigned)g->drillCount * 69069u;
    if (now != seen || of != g) { findNetworks(g); findDrillNetworks(g); seen = now; of = g; }
    for (int i = 0; i < g->defenseCount; i++) supply[i] = demand[i] = 0;
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x, kind = g->kind[cell];
        if (!usesPower(kind) || netOf[i] < 0 || g->off[cell]) continue;
        if (kind == CELL_GENERATOR) {
            if (d->progress <= 0 && d->ammo) { d->ammo--; d->progress = BURN_TIME; }
            if (d->progress > 0) { d->progress -= 1; supply[netOf[i]] += GENERATOR_POWER; }
        } else if (kind == CELL_STEAM) {                     // coal and water
            if (d->progress <= 0 && d->ammo) { d->ammo--; d->progress = STEAM_BURN; }
            if (d->progress > 0 && g->liquid[cell] >= STEAM_WATER) {
                d->progress -= 1;
                g->liquid[cell] -= STEAM_WATER;
                supply[netOf[i]] += STEAM_POWER;
            }
        } else if (genOf(kind)) supply[netOf[i]] += generate(g, d, genOf(kind));
        else if (kind == CELL_CONDENSER) supply[netOf[i]] += CONDENSER_POWER * vents(g, d->x, d->y);
        else if (kind == CELL_SOLAR) supply[netOf[i]] += SOLAR_POWER * skyLight(g);
        else if (kind == CELL_THERMAL) supply[netOf[i]] += THERMAL_POWER * heatUnder(g, d->x, d->y);
        else if (kind == CELL_BIGSOLAR) supply[netOf[i]] += BIGSOLAR_POWER * skyLight(g);
        else if (kind == CELL_DIFF || kind == CELL_RTG || kind == CELL_REACTOR || kind == CELL_IMPACT) {
            float made = heavyPower(g, d, kind, d->item > 500);       // item: an impact reactor's own supply
            if (made < 0) { melted = cell; made = 0; }
            supply[netOf[i]] += made;
            if (kind == CELL_IMPACT) demand[netOf[i]] += IMPACT_INPUT;
        }
        else if (kind == CELL_MENDER) demand[netOf[i]] += MENDER_POWER;
        else if (isFactory(kind)) demand[netOf[i]] += PLANS[factoryPlan(g, d)].power;
        else if (kind == CELL_ARC) demand[netOf[i]] += ARC_POWER;
        else if (kind == CELL_LANCER) demand[netOf[i]] += LANCER_POWER;
        else if (kind == CELL_KILN) demand[netOf[i]] += KILN_POWER;
        else if (kind == CELL_SMELTER) demand[netOf[i]] += SMELTER_POWER;
        else demand[netOf[i]] += powerUse(kind);
    }
    for (int k = 0; k < g->drillCount; k++)
        if (drillNet[k] >= 0 && g->drills[k].stored < DRILL_STORAGE) demand[drillNet[k]] += drillDraw(g->drills[k].tool);
    memcpy(lastSupply, supply, g->defenseCount * sizeof *supply);
    memcpy(lastDemand, demand, g->defenseCount * sizeof *demand);
    moveThroughDiodes(g);
    // batteries take what is left over, and make up what is missing; progress is what each holds
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int kind = g->kind[d->y * g->w + d->x];
        if ((kind != CELL_BATTERY && kind != CELL_BIGBATTERY) || netOf[i] < 0) continue;
        float *have = &supply[netOf[i]], *need = &demand[netOf[i]];
        float spare = *have - *need, room = (kind == CELL_BATTERY ? BATTERY_CAPACITY : BIG_BATTERY_CAPACITY) - d->progress;
        if (spare > 0) {
            float in = spare < room ? spare : room;
            d->progress += in;
            *have -= in;
        } else {
            float out = -spare < d->progress ? -spare : d->progress;
            d->progress -= out;
            *have += out;
        }
    }
    for (int k = 0; k < g->drillCount; k++) {
        int net = drillNet[k];
        drillShare[k] = net < 0 ? 0 : demand[net] > 0 ? fminf(1, supply[net] / demand[net]) : supply[net] > 0;
    }
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int kind = g->kind[d->y * g->w + d->x];
        if (kind != CELL_MENDER && kind != CELL_KILN && kind != CELL_SMELTER && kind != CELL_ARC && kind != CELL_LANCER
            && !isFactory(kind) && powerUse(kind) <= 0) continue;
        float share = netOf[i] >= 0 && demand[netOf[i]] > 0 ? supply[netOf[i]] / demand[netOf[i]] : 0;
        if (share > 1) share = 1;
        if (kind == CELL_ARC || kind == CELL_LANCER) { d->item = (int)(share * 1000); continue; }   // angle is the aim
        if ((kind >= CELL_ADVPAD && kind <= CELL_MASSDRIVER) || kind == CELL_BORE || kind == CELL_CRUSHER || kind == CELL_IMPACTDRILL
            || kind == CELL_LBORE || kind == CELL_LCRUSHER || kind == CELL_ERUPTION) { d->angle = share; continue; }
        if (powerUse(kind) > 0 && !isCrafter(kind)) { d->item = (int)(share * 1000); continue; }
        if (kind != CELL_MENDER) { d->angle = share; continue; }
        d->item = share > 0;                                 // powered
        d->progress += share;
        if (d->progress >= MENDER_RELOAD) { d->progress = 0; mend(g, d); }
    }
    if (melted >= 0) {
        float x = melted % g->w + 1.5f, y = melted / g->w - 0.5f;
        erase(g, melted, false);
        blowUp(g, x, y, 19, 5000);
    }
}
