// What logic sees and does in the world: links, properties, control, radar and the units it binds.
// Included by logic.inc. GPL-3.0.

static bool procLinked(Game *g, const Proc *p, int cell) {
    for (int i = 0; i < p->linkCount; i++) if (p->links[i] == cell) return linkReaches(g, p, cell);
    return cell == p->cell - 1;
}

// Another processor's variables, read and written by name.
static int remoteVar(Game *g, const Proc *p, Proc *other, Value name) {
    if (!other || name.type != V_STR) return -1;
    if (!other->ready) compile(g, other);
    for (int i = 0; i < other->varCount; i++) if (!strcmp(other->vars[i].name, stringOf(p, name))) return i;
    return -1;
}
static Value remote(Game *g, const Proc *p, Proc *other, Value name) {
    int v = remoteVar(g, p, other, name);
    if (v < 0) return NONE;
    Value got = read(g, other, v);
    return got.type == V_STR ? NONE : got;                       // strings stay at home
}
static void remoteWrite(Game *g, const Proc *p, Proc *other, Value name, Value value) {
    int v = remoteVar(g, p, other, name);
    if (v >= 0 && value.type != V_STR) write(other, v, value);
}

// ---- where things are ----

static double logicX(float x) { return x - 0.5f; }
static double logicY(const Game *g, float y) { return g->h - y - 0.5f; }
static float worldX(double x) { return (float)x + 0.5f; }
static float worldY(const Game *g, double y) { return g->h - (float)y - 0.5f; }
static int cellAt(const Game *g, double x, double y) {
    int cx = (int)floor(x + 0.5), cy = g->h - 1 - (int)floor(y + 0.5);
    return inside(g, cx, cy) ? cy * g->w + cx : -1;
}
static double degrees(float angle) { double d = fmod(-angle * 57.29577951308232, 360); return d < 0 ? d + 360 : d; }

// The unit a value stands for, or NULL; *mine tells whose it is and *index where.
static Unit *unitOf(Game *g, Value v, bool *mine, int *index) {
    if (v.type == V_ALLY) {
        int i = indexOfId(g->allyId, g->allyCount, v.num);
        if (i < 0) return NULL;
        *mine = true; *index = i;
        return &g->allies[i];
    }
    if (v.type == V_ENEMY) {
        int i = indexOfId(g->unitId, g->unitCount, v.num);
        if (i < 0) return NULL;
        *mine = false; *index = i;
        return &g->units[i];
    }
    return NULL;
}

static const AmmoDef *ammoList(int kind, int *count, int *max);

static int heldSum(const Defense *d) { int n = 0; for (int i = 1; i < ITEM_COUNT; i++) n += d->held[i]; return n; }

// How many of one item a building of yours holds; item 0: all of them.
static int itemsIn(const Game *g, int cell, int item) {
    int kind = g->kind[cell];
    if (isCore(g, cell % g->w, cell / g->w)) {
        if (item) return g->inventory[item];
        int n = 0;
        for (int i = 1; i < ITEM_COUNT; i++) n += g->inventory[i];
        return n;
    }
    if (isDrill(kind)) { const Drill *d = &g->drills[g->index[cell]]; return !item || item == d->item ? d->stored : 0; }
    if (isBelt(kind)) {
        const Conveyor *c = &g->conveyors[g->index[cell]];
        int n = 0;
        for (int i = 0; i < c->count; i++) n += !item || c->item[i] == item;
        return n;
    }
    const Defense *d = &g->defenses[g->index[cell]];
    int n = item ? d->held[item] : heldSum(d);
    if (kind == CELL_PRESS) n += (!item || item == ITEM_COAL ? d->ammo : 0) + (!item || item == ITEM_GRAPHITE ? d->item : 0);
    if (kind == CELL_GENERATOR || kind == CELL_STEAM) n += !item || item == ITEM_COAL ? d->ammo : 0;
    const Recipe *r = recipeOf(kind);
    if (r && r->out != ITEM_NONE && !r->results && (!item || item == r->out)) n += d->item;
    return n;
}

static float buildingMax(const Game *g, int kind) { (void)g; return maxHealth(kind); }

static Value senseBuilding(Game *g, int cell, Value what) {
    bool core = isCore(g, cell % g->w, cell / g->w);
    int kind = g->kind[cell];
    int size = core ? g->coreSize : sizeOf(kind);
    float cx = core ? g->coreLeft + size * 0.5f : cell % g->w + size * 0.5f;
    float cy = core ? g->coreTop + size * 0.5f : cell / g->w + 1 - size * 0.5f;
    Defense *d = !core && !isDrill(kind) && !isBelt(kind) ? &g->defenses[g->index[cell]] : NULL;
    if (what.type == V_ITEM) return number(itemsIn(g, cell, (int)what.num));
    if (what.type == V_FLUID) return number(g->fluid[cell] == (int)what.num ? g->liquid[cell] : 0);
    if (what.type != V_SENSOR) return NONE;
    int net = d ? netOf[g->index[cell]] : -1;
    bool turret = d && isTurret(kind);
    bool battery = kind == CELL_BATTERY || kind == CELL_BIGBATTERY;
    switch ((int)what.num) {
    case S_x: return number(logicX(cx));
    case S_y: return number(logicY(g, cy));
    case S_size: return number(size);
    case S_dead: return number(0);
    case S_team: return object(V_TEAM, 1);
    case S_type: return object(V_BLOCK, toolOf(kind));
    case S_name: return object(V_BLOCK, toolOf(kind));
    case S_solid: return number(!isBelt(kind));
    case S_health: return number(core ? g->coreHealth : maxHealth(kind) - g->damage[cell]);
    case S_maxHealth: return number(core ? gameCoreMax(g) : buildingMax(g, kind));
    case S_enabled: return number(kind == CELL_SWITCH ? d->item : !g->off[cell]);
    case S_timescale: return number(1 + g->boost[cell] / 100.0);
    case S_rotation: return number((4 - (isBelt(kind) ? g->conveyors[g->index[cell]].dir : d ? d->from & 3 : 0)) % 4);
    case S_totalItems: return number(itemsIn(g, cell, 0));
    case S_firstItem:
        for (int i = 1; i < ITEM_COUNT; i++) if (itemsIn(g, cell, i)) return object(V_ITEM, i);
        return NONE;
    case S_itemCapacity: return number(core ? gameCoreCapacity(g) : isDrill(kind) ? DRILL_STORAGE : isBelt(kind) ? CONVEYOR_CAPACITY
                                       : kind == CELL_CONTAINER ? CONTAINER_CAPACITY : kind == CELL_VAULT ? VAULT_CAPACITY
                                       : kind == CELL_ERCONTAINER ? ERCONTAINER_CAPACITY : kind == CELL_ERVAULT ? ERVAULT_CAPACITY : 10);
    case S_totalLiquids: return number(g->liquid[cell]);
    case S_liquidCapacity: return number(liquidRoom(kind));
    case S_powerCapacity: return number(kind == CELL_BATTERY ? BATTERY_CAPACITY : kind == CELL_BIGBATTERY ? BIG_BATTERY_CAPACITY : 0);
    case S_totalPower: return number(battery ? d->progress : 0);
    case S_powerNetStored: case S_powerNetCapacity: {
        if (net < 0) return number(0);
        float room, held = charge(g, net, &room);
        return number((int)what.num == S_powerNetStored ? held : room);
    }
    case S_powerNetIn: return number(net < 0 ? 0 : lastSupply[net] * 60);
    case S_powerNetOut: return number(net < 0 ? 0 : lastDemand[net] * 60);
    case S_ammo: return number(turret ? d->ammo : 0);
    case S_ammoCapacity: {
        if (!turret) return number(0);
        if (kind == CELL_DUO || kind == CELL_SALVO || kind == CELL_HAIL || kind == CELL_BREACH || kind == CELL_DIFFUSE || erTurret(kind)) {
            int count, max;
            ammoList(kind, &count, &max);
            return number(max);
        }
        return number(10);
    }
    case S_currentAmmoType: return turret && d->ammo && d->item > 0 && d->item < ITEM_COUNT ? object(V_ITEM, d->item) : NONE;
    case S_range: return number(turret ? turretOf(kind)->range : isProcessor(kind) ? gameProcRange(kind) : 0);
    case S_shooting: return number(turret && d->reload > 0);
    case S_shootX: case S_shootY: {
        if (!turret) return number(0);
        float r = turretOf(kind)->range;
        return number((int)what.num == S_shootX ? logicX(cx + cosf(d->angle) * r) : logicY(g, cy + sinf(d->angle) * r));
    }
    case S_heat: return number(kind == CELL_REACTOR || kind == CELL_IMPACT ? d->angle : 0);
    case S_efficiency: return number(d && (kind == CELL_KILN || kind == CELL_SMELTER || isFactory(kind)) ? d->angle : !g->todo[cell]);
    case S_progress:
        if (g->todo[cell]) return number(0);
        if (d && isFactory(kind)) return number(d->progress / PLANS[factoryPlan(g, d)].ticks);
        return number(0);
    case S_memoryCapacity: return number(kind == CELL_MEMCELL ? 64 : kind == CELL_MEMBANK ? MEMORY_BANK : 0);
    case S_displayWidth: case S_displayHeight: return number(kind == CELL_DISPLAY ? 80 : kind == CELL_BIGDISPLAY ? SCREEN_SIDE : 0);
    case S_bufferSize: case S_operations: {
        Screen *s = gameScreen(g, cell);
        return number(s && (int)what.num == S_operations ? s->ops : 0);
    }
    case S_config:
        if (d && isFactory(kind)) return object(V_UNITTYPE, PLANS[factoryPlan(g, d)].to);
        if (d && gameConfigurable(g, cell % g->w, cell / g->w)) {
            int item = kind == CELL_CARGOPOINT ? d->item : d->ammo;
            return item > 0 && item < ITEM_COUNT ? object(V_ITEM, item) : NONE;
        }
        return NONE;
    default: return NONE;
    }
}

static Value senseFoe(Game *g, int cell, Value what) {
    const Foe *f = &g->foes[g->foeAt[cell] - 1];
    if (what.type != V_SENSOR) return number(0);
    switch ((int)what.num) {
    case S_x: return number(logicX(f->x + f->size * 0.5f));
    case S_y: return number(logicY(g, f->y + 1 - f->size * 0.5f));
    case S_size: return number(f->size);
    case S_health: return number(f->hp);
    case S_maxHealth: return number(f->max);
    case S_team: return object(V_TEAM, 2);
    case S_dead: return number(0);
    case S_solid: return number(1);
    default: return NONE;
    }
}

static int allyCapacity(int type) { return LOGIC_UNITS[type].items; }

static Value senseUnit(Game *g, Value who, Value what) {
    bool mine = false;
    int i = 0;
    Unit *u = unitOf(g, who, &mine, &i);
    bool player = who.type == V_PLAYER;
    if (!u && !player) return NONE;
    int type = player ? -1 : u->type;
    float x = player ? g->drone.x : u->x, y = player ? g->drone.y : u->y;
    const UnitStats *s = player ? NULL : &UNITS[type];
    if (what.type == V_ITEM) return number(mine && g->allyItem[i] == (int)what.num ? g->allyAmount[i] : player && g->drone.carriedItem == (int)what.num ? g->drone.carried : 0);
    if (what.type != V_SENSOR) return NONE;
    switch ((int)what.num) {
    case S_x: return number(logicX(x));
    case S_y: return number(logicY(g, y));
    case S_dead: return number(0);
    case S_team: return object(V_TEAM, player || mine ? 1 : 2);
    case S_health: return number(player ? g->drone.hp : u->hp);
    case S_maxHealth: return number(player ? DRONE_HEALTH : mine ? s->hp : s->hp * g->healthScale);
    case S_type: case S_name: return player ? NONE : object(V_UNITTYPE, type);
    case S_flying: return number(player || unitFlies(type) || u->aloft);
    case S_size: return number(player ? 1 : UNIT_HIT[type] / 8);
    case S_range: return number(player ? DRONE_RANGE : s->range);
    case S_rotation: return number(player ? degrees(g->drone.angle) : degrees(u->angle));
    case S_velocityX: return number((player ? g->drone.vx : u->vx) * 60);
    case S_velocityY: return number(-(player ? g->drone.vy : u->vy) * 60);
    case S_speed: return number(player ? DRONE_SPEED * 60 : s->speed * 60);
    case S_shield: return number(player ? 0 : u->shield);
    case S_armor: return number(player ? 0 : s->armor);
    case S_shooting: return number(!player && u->reload > 0);
    case S_boosting: return number(!player && u->aloft);
    case S_flag: return number(mine ? g->allyFlag[i] : 0);
    case S_controlled: return number(mine && g->allyLogic[i] ? 1 : player ? 2 : mine && g->order[i] ? 3 : 0);
    case S_controller: return NONE;
    case S_id: return number(who.num);
    case S_totalItems: return number(mine ? g->allyAmount[i] : player ? g->drone.carried : 0);
    case S_itemCapacity: return number(player ? DRONE_CAPACITY : allyCapacity(type));
    case S_firstItem:
        if (mine && g->allyAmount[i]) return object(V_ITEM, g->allyItem[i]);
        return player && g->drone.carried ? object(V_ITEM, g->drone.carriedItem) : NONE;
    case S_mining: return number(mine && g->allyMine[i] > 0);
    case S_mineX: return number(mine && g->allyMine[i] ? logicX((g->allyMine[i] - 1) % g->w + 0.5f) : -1);
    case S_mineY: return number(mine && g->allyMine[i] ? logicY(g, (g->allyMine[i] - 1) / g->w + 0.5f) : -1);
    case S_payloadCount: return number(mine ? gameCarried(g, i) : 0);
    case S_payloadType: {
        if (!mine) return NONE;
        for (int k = 0; k < g->cargoCount; k++)
            if (g->cargo[k].owner == i) return g->cargo[k].tool ? object(V_BLOCK, g->cargo[k].tool - 1) : object(V_UNITTYPE, g->cargo[k].unit.type);
        return NONE;
    }
    default: return NONE;
    }
}

static Value sense(Game *g, const Proc *p, Value from, Value what) {
    (void)p;
    if (from.type == V_BUILD) return senseBuilding(g, (int)from.num - 1, what);
    if (from.type == V_FOE) return senseFoe(g, (int)from.num - 1, what);
    if (from.type == V_ALLY || from.type == V_ENEMY || from.type == V_PLAYER) return senseUnit(g, from, what);
    return NONE;
}

// ---- control of buildings ----

static void control(Game *g, Proc *p, Value target, int what, Value a, Value b, Value c) {
    if (target.type != V_BUILD || !procLinked(g, p, (int)target.num - 1)) return;
    int cell = (int)target.num - 1, kind = g->kind[cell], me = (int)(p - g->logic.procs) + 1;
    if (isCore(g, cell % g->w, cell / g->w)) return;
    if (what == S_enabled) {
        if (kind == CELL_SWITCH) g->defenses[g->index[cell]].item = asBool(a);
        else if (cell != p->cell - 1) g->off[cell] = asBool(a) ? 0 : me;
        return;
    }
    if (what == S_config) {
        int x = cell % g->w, y = cell / g->w;
        if (!gameConfigurable(g, x, y)) return;
        if (isFactory(kind)) {
            Defense *d = &g->defenses[g->index[cell]];
            if (a.type != V_UNITTYPE) return;
            int kept = d->ammo, found = -1;
            for (int i = 0; i < factoryChoices(kind) && found < 0; i++) {
                d->ammo = i;
                if (PLANS[factoryPlan(g, d)].to == (int)a.num) found = i;
            }
            d->ammo = kept;
            if (found >= 0) gameConfigure(g, x, y, found);
        } else if (a.type == V_ITEM) gameConfigure(g, x, y, (int)a.num);
        else if (a.type == V_NULL || a.type == V_NUM) gameConfigure(g, x, y, (int)asNumber(a));
        return;
    }
    if ((what == S_shoot || what == S_shootp) && isTurret(kind)) {
        float x, y;
        bool shoot;
        if (what == S_shootp) {
            bool mine;
            int i;
            Unit *u = unitOf(g, a, &mine, &i);
            if (a.type == V_PLAYER) { x = g->drone.x; y = g->drone.y; }
            else if (u) { x = u->x + u->vx * 15; y = u->y + u->vy * 15; }
            else if (a.type == V_FOE && g->foeAt[(int)a.num - 1]) { x = ((int)a.num - 1) % g->w + 0.5f; y = ((int)a.num - 1) / g->w + 0.5f; }
            else return;
            shoot = asBool(b);
        } else {
            x = worldX(asNumber(a)); y = worldY(g, asNumber(b));
            shoot = asBool(c);
        }
        LogicAim *spare = NULL;
        for (int i = 0; i < MAX_AIMS; i++) {
            LogicAim *at = &g->logic.aims[i];
            if (at->cell == cell + 1) { spare = at; break; }
            if (!spare && !at->cell) spare = at;
        }
        if (spare) *spare = (LogicAim){cell + 1, 120, x, y, shoot};
    }
}

// ---- radar ----

static bool radarPasses(int filter, bool enemy, bool player, bool attacker, bool flying, bool boss) {
    switch (filter) {
    case 1: return enemy;
    case 2: return !enemy;
    case 3: return player;
    case 4: return attacker;
    case 5: return flying;
    case 6: return boss;
    case 7: return !flying;
    default: return true;
    }
}

static Value radar(Game *g, const Proc *p, Value from, const uint8_t *filters, int sort, bool order) {
    float x, y, range;
    bool mine;
    int i;
    Unit *self = NULL;
    if (from.type == V_BUILD && g->kind[(int)from.num - 1] != CELL_EMPTY) {
        int cell = (int)from.num - 1, kind = g->kind[cell], size = sizeOf(kind);
        x = cell % g->w + size * 0.5f; y = cell / g->w + 1 - size * 0.5f;
        range = isTurret(kind) ? turretOf(kind)->range : isProcessor(kind) ? gameProcRange(kind) : 0;
    } else if ((self = unitOf(g, from, &mine, &i)) && mine) {
        x = self->x; y = self->y; range = UNITS[self->type].range;
    } else return NONE;
    (void)p;
    if (range <= 0) return NONE;
    float best = 0;
    Value found = NONE;
    for (int side = 0; side < 3; side++) {                  // the enemy, your units, you
        int count = side == 0 ? g->unitCount : side == 1 ? g->allyCount : !g->drone.respawn;
        for (int k = 0; k < count; k++) {
            const Unit *u = side == 0 ? &g->units[k] : side == 1 ? &g->allies[k] : NULL;
            if (u && (u == self || u->hp <= 0)) continue;
            float ux = u ? u->x : g->drone.x, uy = u ? u->y : g->drone.y, away = hypotf(ux - x, uy - y);
            if (away > range) continue;
            bool enemy = side == 0, player = side == 2;
            bool attacker = !u || UNITS[u->type].damage > 0, flying = !u || unitFlies(u->type) || u->aloft, boss = u && u->effect == STATUS_BOSS;
            bool passes = true;
            for (int f = 0; f < 3; f++) passes = passes && radarPasses(filters[f], enemy, player, attacker, flying, boss);
            if (!passes) continue;
            float value = sort == 0 ? -away : sort == 1 ? (u ? u->hp : g->drone.hp) : sort == 2 ? (u ? u->shield : 0)
                        : sort == 3 ? (u ? UNITS[u->type].armor : 0) : (u ? UNITS[u->type].hp : DRONE_HEALTH);
            if (!order) value = -value;
            if (found.type == V_NULL || value > best) {
                best = value;
                found = side == 0 ? enemyValue(g, k) : side == 1 ? allyValue(g, k) : object(V_PLAYER, 0);
            }
        }
    }
    return found;
}

// ---- units ----

static void bind(Game *g, Proc *p, Value what, int unit) {
    Value got = NONE;
    if (what.type == V_UNITTYPE) {
        int type = (int)what.num, count = 0;
        for (int i = 0; i < g->allyCount; i++) count += g->allies[i].type == type;
        if (count) {
            int pick = p->binds[type & 63] % count;
            for (int i = 0; i < g->allyCount; i++)
                if (g->allies[i].type == type && !pick--) { got = allyValue(g, i); break; }
            p->binds[type & 63] = (p->binds[type & 63] % count) + 1;
        }
    } else if (what.type == V_ALLY) got = what;
    p->vars[unit].value = got;
}

// Logic takes a unit in hand: it stays for ten seconds after the last word.
static void takeHold(Game *g, int i) {
    if (!g->allyLogic[i]) {
        g->order[i] = ORDER_MOVE;
        g->orderX[i] = g->allies[i].x; g->orderY[i] = g->allies[i].y;
        g->allyShoot[i] = 1;
    }
    g->allyLogic[i] = 600;
}
static void letGo(Game *g, int i) {
    g->allyLogic[i] = g->allyShoot[i] = 0;
    g->allyMine[i] = g->allyBuild[i] = 0;
    g->order[i] = ORDER_NONE;
}
static void headFor(Game *g, int i, float x, float y) {
    g->order[i] = ORDER_MOVE;
    g->orderX[i] = x; g->orderY[i] = y;
}

// A building takes some of what a unit carries.
static int putInto(Game *g, int cell, int item, int count) {
    int given = 0;
    if (isCore(g, cell % g->w, cell / g->w)) {
        int room = gameCoreCapacity(g) - g->inventory[item];
        given = count < room ? count : room > 0 ? room : 0;
        g->inventory[item] += given;
        g->delivered[item] += given;
    } else
        while (given < count && offer(g, cell % g->w, cell / g->w, DIR_EAST, item)) given++;
    return given;
}
static int takeFrom(Game *g, int cell, int item, int count) {
    int have = itemsIn(g, cell, item);
    if (count > have) count = have;
    if (count <= 0) return 0;
    if (isCore(g, cell % g->w, cell / g->w)) g->inventory[item] -= count;
    else if (isDrill(g->kind[cell])) g->drills[g->index[cell]].stored -= count;
    else if (isBelt(g->kind[cell])) return 0;
    else {
        Defense *d = &g->defenses[g->index[cell]];
        const Recipe *r = recipeOf(g->kind[cell]);
        if (d->held[item] >= count) d->held[item] -= count;
        else if (r && r->out == item && d->item >= count) d->item -= count;
        else if (g->kind[cell] == CELL_PRESS && item == ITEM_GRAPHITE && d->item >= count) d->item -= count;
        else return 0;
    }
    return count;
}

// What ulocate calls a building, of yours (by block) or of the enemy's (by its kind).
static bool logicFlag(int tool, int foe, int flag) {
    static const int ENEMY[] = {FOE_CORE, -1, -1, FOE_TURRET, FOE_FACTORY, FOE_REPAIR, -1, -1, -1, -1, FOE_SHIELD};
    if (foe >= 0) return flag == 3 ? foe >= FOE_TURRET : foe == ENEMY[flag] || (flag == 4 && foe == FOE_RECONSTRUCTOR);
    int kind = tool + 1;
    switch (flag) {
    case 1: return isStore(kind);
    case 2: return kind == CELL_GENERATOR || kind == CELL_STEAM || genOf(kind) || kind == CELL_SOLAR || kind == CELL_BIGSOLAR
                   || kind == CELL_DIFF || kind == CELL_RTG || kind == CELL_THERMAL || kind == CELL_CONDENSER;
    case 3: return isTurret(kind);
    case 4: return isFactory(kind);
    case 5: return kind >= CELL_MENDPRO && kind <= CELL_REPAIRTURRET;
    case 6: return kind == CELL_BATTERY || kind == CELL_BIGBATTERY;
    case 7: return kind == CELL_REACTOR || kind == CELL_IMPACT;
    case 10: return kind == CELL_FORCE;
    default: return false;
    }
}

static void unitControl(Game *g, Proc *p, Instr *in, Value who) {
    bool mine;
    int i;
    Unit *u = unitOf(g, who, &mine, &i);
    #define IN(k) read(g, p, in->arg[k])
    #define OUT(k, v) write(p, in->arg[k], v)
    if (!u || !mine) return;
    int order = in->sub;
    if (order == U_UNBIND) { if (g->allyLogic[i]) letGo(g, i); return; }
    float x = worldX(asNumber(IN(0))), y = worldY(g, asNumber(IN(1)));
    if (order == U_WITHIN) { OUT(3, number(hypotf(u->x - x, u->y - y) <= asNumber(IN(2)))); return; }
    takeHold(g, i);
    switch (order) {
    case U_IDLE: case U_STOP:
        headFor(g, i, u->x, u->y);
        if (order == U_STOP) g->allyMine[i] = g->allyBuild[i] = 0;
        break;
    case U_MOVE: case U_PATHFIND: headFor(g, i, x, y); break;
    case U_APPROACH:
        if (hypotf(u->x - x, u->y - y) > asNumber(IN(2))) headFor(g, i, x, y);
        else headFor(g, i, u->x, u->y);
        break;
    case U_AUTOPATHFIND:
        if (g->coreCount) headFor(g, i, g->cores[0][0], g->cores[0][1]);
        break;
    case U_BOOST: if (gameCanBoost(u->type)) u->aloft = asBool(IN(0)); break;
    case U_TARGET:
        g->allyShoot[i] = asBool(IN(2)) ? 2 : 1;
        g->allyAimX[i] = x; g->allyAimY[i] = y;
        break;
    case U_TARGETP: {
        bool other;
        int k;
        Value at = IN(0);
        Unit *t = unitOf(g, at, &other, &k);
        g->allyShoot[i] = asBool(IN(1)) && (t || at.type == V_FOE) ? 2 : 1;
        if (t) { g->allyAimX[i] = t->x + t->vx * 10; g->allyAimY[i] = t->y + t->vy * 10; }
        else if (at.type == V_FOE) { g->allyAimX[i] = ((int)at.num - 1) % g->w + 0.5f; g->allyAimY[i] = ((int)at.num - 1) / g->w + 0.5f; }
        break;
    }
    case U_FLAG: g->allyFlag[i] = asNumber(IN(0)); break;
    case U_MINE: {
        int cell = cellAt(g, asNumber(IN(0)), asNumber(IN(1)));
        int item = cell >= 0 ? g->tiles[cell] & TILE_ITEM : 0;
        bool can = item && !(g->tiles[cell] & 0x80) && g->kind[cell] == CELL_EMPTY && HARDNESS[item] <= LOGIC_UNITS[u->type].tier
                   && hypotf(cell % g->w + 0.5f - u->x, cell / g->w + 0.5f - u->y) < 9;
        g->allyMine[i] = can ? cell + 1 : 0;
        break;
    }
    case U_ITEMDROP: {
        Value to = IN(0);
        if (to.type == V_BLOCK && !strcmp(BLOCKS[(int)to.num].name, "air")) to = NONE;
        if (to.type == V_NULL) { g->allyAmount[i] = 0; break; }      // @air: thrown away
        if (to.type != V_BUILD || g->allyWait[i] || !g->allyAmount[i]) break;
        int cell = (int)to.num - 1, count = asInt(IN(1));
        if (count > g->allyAmount[i]) count = g->allyAmount[i];
        if (count <= 0 || hypotf(cell % g->w + 0.5f - u->x, cell / g->w + 0.5f - u->y) > 5.6f + sizeOf(g->kind[cell])) break;
        int given = putInto(g, cell, g->allyItem[i], count);
        g->allyAmount[i] -= given;
        if (given) g->allyWait[i] = 90;
        break;
    }
    case U_ITEMTAKE: {
        Value from = IN(0), what = IN(1);
        if (from.type != V_BUILD || what.type != V_ITEM || g->allyWait[i]) break;
        int cell = (int)from.num - 1, item = (int)what.num;
        if (hypotf(cell % g->w + 0.5f - u->x, cell / g->w + 0.5f - u->y) > 5.6f + sizeOf(g->kind[cell])) break;
        if (g->allyAmount[i] && g->allyItem[i] != item) break;
        int count = asInt(IN(2)), room = allyCapacity(u->type) - g->allyAmount[i];
        if (count > room) count = room;
        int got = takeFrom(g, cell, item, count);
        if (got) { g->allyItem[i] = item; g->allyAmount[i] += got; g->allyWait[i] = 90; }
        break;
    }
    case U_PAYDROP: case U_PAYTAKE: {
        if (g->allyWait[i] || !gameCanCarry(u->type)) break;
        uint8_t kept[MAX_ALLIES];
        memcpy(kept, g->chosen, sizeof kept);
        memset(g->chosen, 0, sizeof g->chosen);
        g->chosen[i] = 1;
        if (order == U_PAYDROP) gameSetDown(g);
        else gamePickUp(g);
        memcpy(g->chosen, kept, sizeof kept);
        g->allyWait[i] = 90;
        break;
    }
    case U_BUILD: {
        Value what = IN(2);
        if (!LOGIC_UNITS[u->type].build || what.type != V_BLOCK) break;
        int tool = (int)what.num;
        if (!bitHas(&g->unlocked, tool)) break;
        int size = gameSize(tool);
        int cx = (int)floor(asNumber(IN(0))) - (size - 1) / 2, cy = g->h - 1 - ((int)floor(asNumber(IN(1))) - (size - 1) / 2);
        if (!inside(g, cx, cy) || hypotf(cx - u->x, cy - u->y) > BUILD_RANGE) break;
        int cell = cy * g->w + cx;
        if (g->kind[cell] == tool + 1) { g->allyBuild[i] = cell + 1; break; }
        if (!gameBuild(g, tool, cx, cy, (4 - (asInt(IN(3)) & 3)) % 4)) break;
        g->allyBuild[i] = cell + 1;
        Value conf = IN(4);
        if (conf.type == V_ITEM) gameConfigure(g, cx, cy, (int)conf.num);
        break;
    }
    case U_DECONSTRUCT: {
        int cell = cellAt(g, asNumber(IN(0)), asNumber(IN(1)));
        if (!LOGIC_UNITS[u->type].build || cell < 0 || g->kind[cell] == CELL_EMPTY) break;
        int at = anchor(g, cell);
        if (hypotf(at % g->w - u->x, at / g->w - u->y) > BUILD_RANGE) break;
        if (!g->removing[at]) gameRemove(g, at % g->w, at / g->w);
        g->allyBuild[i] = at + 1;
        break;
    }
    case U_GETBLOCK: {
        int cell = cellAt(g, asNumber(IN(0)), asNumber(IN(1)));
        float range = UNITS[u->type].range > BUILD_RANGE ? UNITS[u->type].range : BUILD_RANGE;
        Value block = NONE, building = NONE, floor = NONE;
        if (cell >= 0 && hypotf(cell % g->w + 0.5f - u->x, cell / g->w + 0.5f - u->y) <= range) {
            if (g->kind[cell] != CELL_EMPTY) { block = object(V_BLOCK, toolOf(g->kind[cell])); building = buildValue(g, cell); }
            else if (g->foeAt[cell]) building = object(V_FOE, cell + 1);
            if (g->tiles[cell] & TILE_ITEM) floor = object(V_ITEM, g->tiles[cell] & TILE_ITEM);
        }
        OUT(2, block); OUT(3, building); OUT(4, floor);
        break;
    }
    }
}

// The nearest ore, building, enemy spawn or damaged building, for the bound unit.
static void unitLocate(Game *g, Proc *p, Instr *in, Value who) {
    bool mine;
    int i;
    Unit *u = unitOf(g, who, &mine, &i);
    if (!u || !mine) { OUT(5, number(0)); return; }
    takeHold(g, i);
    if (g->pulse - in->at >= 60 || !in->at) {                   // searched once a second
        in->at = g->pulse ? g->pulse : 1;
        float best = 1e9f;
        Value building = NONE;
        int found = -1;
        #define NEARER(cell, size) do { float far_ = hypotf((cell) % g->w + (size) * 0.5f - u->x, (cell) / g->w + 1 - (size) * 0.5f - u->y); \
            if (far_ < best) { best = far_; found = (cell); } } while (0)
        bool enemy = asBool(IN(0));
        if (in->sub == 0) {
            Value ore = IN(1);
            if (ore.type == V_ITEM)
                for (int c = 0; c < g->w * g->h; c++)
                    if ((g->tiles[c] & TILE_ITEM) == (int)ore.num && !(g->tiles[c] & 0x80) && g->kind[c] == CELL_EMPTY) NEARER(c, 1);
        } else if (in->sub == 2) {
            for (int s = 0; s < g->spawnCount; s++) NEARER(g->spawn[s][1] * g->w + g->spawn[s][0], 1);
        } else if (in->sub == 3) {
            for (int c = 0; c < g->w * g->h; c++)
                if (g->damage[c] > 0 && g->kind[c] != CELL_EMPTY) NEARER(c, sizeOf(g->kind[c]));
            if (found >= 0) building = object(V_BUILD, found + 1);
        } else if (enemy) {
            for (int f = 0; f < g->foeCount; f++)
                if (g->foes[f].hp > 0 && logicFlag(0, g->foes[f].type, in->extra[0]))
                    NEARER(g->foes[f].y * g->w + g->foes[f].x, g->foes[f].size);
            if (found >= 0 && g->foeAt[found]) building = object(V_FOE, found + 1);
        } else {
            if (in->extra[0] == 0) NEARER((g->coreTop + g->coreSize - 1) * g->w + g->coreLeft, g->coreSize);
            for (int d = 0; d < g->defenseCount; d++) {
                int c = g->defenses[d].y * g->w + g->defenses[d].x;
                if (logicFlag(toolOf(g->kind[c]), -1, in->extra[0])) NEARER(c, sizeOf(g->kind[c]));
            }
            if (in->extra[0] == 8)
                for (int d = 0; d < g->drillCount; d++) NEARER(g->drills[d].y * g->w + g->drills[d].x, sizeOf(g->drills[d].tool + 1));
            if (found >= 0) building = object(V_BUILD, found + 1);
        }
        #undef NEARER
        in->waited = found + 1;
        in->kept = building;
    }
    int found = (int)in->waited - 1;
    if (found >= 0) {
        int size = in->kept.type == V_BUILD && g->kind[found] != CELL_EMPTY ? sizeOf(g->kind[found]) : 1;
        OUT(3, number(logicX(found % g->w + size * 0.5f)));
        OUT(4, number(logicY(g, found / g->w + 1 - size * 0.5f)));
    }
    OUT(5, number(found >= 0));
    OUT(6, alive(g, in->kept));
}
#undef IN
#undef OUT

// What logic told the units and turrets wears off; the digging and building it asked for go on.
static void tickLogicUnits(Game *g) {
    for (int i = 0; i < MAX_AIMS; i++)
        if (g->logic.aims[i].cell && --g->logic.aims[i].ticks <= 0) g->logic.aims[i].cell = 0;
    for (int i = 0; i < g->allyCount; i++) {
        if (g->allyWait[i]) g->allyWait[i]--;
        if (!g->allyLogic[i]) continue;
        if (!--g->allyLogic[i]) { letGo(g, i); continue; }
        Unit *u = &g->allies[i];
        if (g->allyMine[i]) {
            int cell = g->allyMine[i] - 1, item = g->tiles[cell] & TILE_ITEM;
            bool near = hypotf(cell % g->w + 0.5f - u->x, cell / g->w + 0.5f - u->y) < 9;
            if (!near || g->kind[cell] != CELL_EMPTY || (g->allyAmount[i] && g->allyItem[i] != item) || g->allyAmount[i] >= allyCapacity(u->type)) g->allyMine[i] = 0;
            else {
                g->allyWork[i] += (int)(LOGIC_UNITS[u->type].mine * 10);
                if (g->allyWork[i] >= 10 * (50 + 15 * HARDNESS[item])) { g->allyWork[i] = 0; g->allyItem[i] = item; g->allyAmount[i]++; }
            }
        }
        if (g->allyBuild[i]) {                               // it works beside your drone, as fast as its kind
            int cell = g->allyBuild[i] - 1;
            if (!g->todo[cell]) g->allyBuild[i] = 0;
            else {
                int by = (int)LOGIC_UNITS[u->type].build + (g->pulse % 10 < (unsigned)(LOGIC_UNITS[u->type].build * 10) % 10);
                for (; by > 0 && g->todo[cell]; by--) if (--g->todo[cell] == 0) finishBuilding(g, cell);
            }
        }
    }
}
