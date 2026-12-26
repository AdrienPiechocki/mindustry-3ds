// The logic of the game: processors running mlog, one instruction after another, with the memory cells,
// messages, switches and displays they read and drive, the buildings they control and the units they
// bind. Coordinates are the game's: tiles, a tile's centre whole, y going up. Included by game.c. GPL-3.0.

enum {                                              // what sensor can ask, under the game's names
    S_totalItems, S_firstItem, S_totalLiquids, S_totalPower, S_itemCapacity, S_liquidCapacity, S_powerCapacity,
    S_powerNetStored, S_powerNetCapacity, S_powerNetIn, S_powerNetOut, S_ammo, S_ammoCapacity, S_currentAmmoType,
    S_memoryCapacity, S_health, S_maxHealth, S_heat, S_shield, S_armor, S_efficiency, S_progress, S_timescale,
    S_rotation, S_x, S_y, S_velocityX, S_velocityY, S_shootX, S_shootY, S_displayWidth, S_displayHeight,
    S_bufferSize, S_operations, S_size, S_solid, S_dead, S_range, S_shooting, S_boosting, S_mineX, S_mineY,
    S_mining, S_buildX, S_buildY, S_building, S_breaking, S_speed, S_team, S_type, S_flag, S_flying,
    S_controlled, S_controller, S_name, S_payloadCount, S_payloadType, S_totalPayload, S_payloadCapacity,
    S_maxUnits, S_id, S_enabled, S_shoot, S_shootp, S_config, S_color, S_COUNT };
static const char *const SENSORS[S_COUNT] = {
    "totalItems", "firstItem", "totalLiquids", "totalPower", "itemCapacity", "liquidCapacity", "powerCapacity",
    "powerNetStored", "powerNetCapacity", "powerNetIn", "powerNetOut", "ammo", "ammoCapacity", "currentAmmoType",
    "memoryCapacity", "health", "maxHealth", "heat", "shield", "armor", "efficiency", "progress", "timescale",
    "rotation", "x", "y", "velocityX", "velocityY", "shootX", "shootY", "displayWidth", "displayHeight",
    "bufferSize", "operations", "size", "solid", "dead", "range", "shooting", "boosting", "mineX", "mineY",
    "mining", "buildX", "buildY", "building", "breaking", "speed", "team", "type", "flag", "flying",
    "controlled", "controller", "name", "payloadCount", "payloadType", "totalPayload", "payloadCapacity",
    "maxUnits", "id", "enabled", "shoot", "shootp", "config", "color"};

enum {
    I_NOOP, I_READ, I_WRITE, I_DRAW, I_PRINT, I_PRINTCHAR, I_FORMAT, I_DRAWFLUSH, I_PRINTFLUSH, I_GETLINK,
    I_CONTROL, I_RADAR, I_SENSOR, I_SET, I_OP, I_SELECT, I_WAIT, I_STOP, I_LOOKUP, I_PACKCOLOR, I_UNPACKCOLOR,
    I_END, I_JUMP, I_UBIND, I_UCONTROL, I_URADAR, I_ULOCATE, I_COUNT };
static const char *const INSTRUCTIONS[I_COUNT] = {
    "noop", "read", "write", "draw", "print", "printchar", "format", "drawflush", "printflush", "getlink",
    "control", "radar", "sensor", "set", "op", "select", "wait", "stop", "lookup", "packcolor", "unpackcolor",
    "end", "jump", "ubind", "ucontrol", "uradar", "ulocate"};

static const char *const OPS[] = {
    "add", "sub", "mul", "div", "idiv", "mod", "emod", "pow", "equal", "notEqual", "land", "lessThan",
    "lessThanEq", "greaterThan", "greaterThanEq", "strictEqual", "shl", "shr", "ushr", "or", "and", "xor",
    "not", "max", "min", "angle", "angleDiff", "len", "noise", "abs", "sign", "log", "logn", "log10", "floor",
    "ceil", "round", "sqrt", "rand", "sin", "cos", "tan", "asin", "acos", "atan", NULL};
static const char *const CONDITIONS[] = {
    "equal", "notEqual", "lessThan", "lessThanEq", "greaterThan", "greaterThanEq", "strictEqual", "always", NULL};
static const char *const DRAWS[] = {
    "clear", "color", "col", "stroke", "line", "rect", "lineRect", "poly", "linePoly", "triangle", "image",
    "print", "translate", "scale", "rotate", "reset", NULL};
enum { D_CLEAR, D_COLOR, D_COL, D_STROKE, D_LINE, D_RECT, D_LINERECT, D_POLY, D_LINEPOLY, D_TRIANGLE, D_IMAGE,
       D_PRINT, D_TRANSLATE, D_SCALE, D_ROTATE, D_RESET };
static const char *const LOOKUPS[] = {"block", "unit", "item", "liquid", NULL};
static const char *const FILTERS[] = {"any", "enemy", "ally", "player", "attacker", "flying", "boss", "ground", NULL};
static const char *const SORTS[] = {"distance", "health", "shield", "armor", "maxHealth", NULL};
static const char *const UNIT_ORDERS[] = {
    "idle", "stop", "move", "approach", "pathfind", "autoPathfind", "boost", "target", "targetp", "itemDrop",
    "itemTake", "payDrop", "payTake", "payEnter", "mine", "flag", "build", "deconstruct", "getBlock", "within",
    "unbind", NULL};
enum { U_IDLE, U_STOP, U_MOVE, U_APPROACH, U_PATHFIND, U_AUTOPATHFIND, U_BOOST, U_TARGET, U_TARGETP, U_ITEMDROP,
       U_ITEMTAKE, U_PAYDROP, U_PAYTAKE, U_PAYENTER, U_MINE, U_FLAG, U_BUILD, U_DECONSTRUCT, U_GETBLOCK, U_WITHIN,
       U_UNBIND };
static const char *const LOCATES[] = {"ore", "building", "spawn", "damaged", NULL};
static const char *const FLAGS[] = {"core", "storage", "generator", "turret", "factory", "repair", "battery",
                                    "reactor", "drill", "extinguisher", "shield", NULL};
static const char *const LOGIC_FLUID_NAMES[FLUID_COUNT] = {"", "water", "oil", "slag", "cryofluid", "hydrogen", "ozone", "cyanogen", "nitrogen", "arkycite"};
#define LOGIC_FLUIDS FLUID_COUNT
static int blockNamed(const char *word) {
    for (int i = 0; i < TOOL_COUNT; i++) if (!strcmp(BLOCKS[i].name, word)) return i;
    return -1;
}
static const char *const TEAMS[] = {"derelict", "sharded", "crux"};
// values only worked out when they are read
enum { G_NONE, G_TIME, G_TICK, G_SECOND, G_MINUTE, G_WAVE, G_WAVETIME, G_LINKS };

#define CELL_PROC_SIZE(k) ((k) == CELL_MICRO ? 1 : (k) == CELL_LOGIC ? 2 : 3)
static bool isProcessor(int kind) { return kind == CELL_MICRO || kind == CELL_LOGIC || kind == CELL_HYPER; }
static bool isMemory(int kind) { return kind == CELL_MEMCELL || kind == CELL_MEMBANK; }
static bool isMessage(int kind) { return kind == CELL_MESSAGE || kind == CELL_RMESSAGE; }
static bool isDisplay(int kind) { return kind == CELL_DISPLAY || kind == CELL_BIGDISPLAY; }
float gameProcRange(int kind) { return kind == CELL_MICRO ? 10 : kind == CELL_LOGIC ? 22 : 42; }
static int procSpeed(int kind) { return kind == CELL_MICRO ? 2 : kind == CELL_LOGIC ? 8 : 25; }

// ---- where the blocks keep what is theirs ----

Proc *gameProc(Game *g, int cell) {
    Proc *free_one = NULL;
    if (cell < 0 || !isProcessor(g->kind[cell])) return NULL;
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g->logic.procs[i].cell == cell + 1) return &g->logic.procs[i];
        if (!free_one && !g->logic.procs[i].cell) free_one = &g->logic.procs[i];
    }
    if (free_one) { memset(free_one, 0, sizeof *free_one); free_one->cell = cell + 1; }
    return free_one;
}
#define KEPT_BY(field, limit, test, type) \
    if (cell < 0 || !test(g->kind[cell])) return NULL; \
    type *spare = NULL; \
    for (int i = 0; i < limit; i++) { \
        if (g->logic.field[i].cell == cell + 1) return &g->logic.field[i]; \
        if (!spare && !g->logic.field[i].cell) spare = &g->logic.field[i]; \
    } \
    if (spare) { memset(spare, 0, sizeof *spare); spare->cell = cell + 1; }
static Memory *memoryAt(Game *g, int cell) { KEPT_BY(mems, MAX_MEMS, isMemory, Memory) return spare; }
double *gameMemory(Game *g, int cell, int *size) {
    Memory *m = memoryAt(g, cell);
    if (size) *size = !m ? 0 : g->kind[cell] == CELL_MEMCELL ? 64 : MEMORY_BANK;
    return m ? m->value : NULL;
}
Message *gameMessage(Game *g, int cell) { KEPT_BY(messages, MAX_MESSAGES, isMessage, Message) return spare; }
static void screenReset(Screen *s) {
    static const float same[6] = {1, 0, 0, 0, 1, 0};
    memcpy(s->mat, same, sizeof same);
}
Screen *gameScreen(Game *g, int cell) {
    KEPT_BY(screens, MAX_SCREENS, isDisplay, Screen)
    if (spare) {
        spare->side = g->kind[cell] == CELL_DISPLAY ? 80 : SCREEN_SIDE;
        spare->color = 0xffffffff;
        spare->stroke = 1;
        screenReset(spare);
    }
    return spare;
}

// A block is gone: what was kept for it goes too, and whatever it had switched off starts again.
static void logicForget(Game *g, int cell) {
    Logic *l = &g->logic;
    for (int i = 0; i < MAX_PROCS; i++)
        if (l->procs[i].cell == cell + 1) {
            for (int c = 0; c < g->w * g->h; c++) if (g->off[c] == i + 1) g->off[c] = 0;
            l->procs[i].cell = 0;
        }
    for (int i = 0; i < MAX_MEMS; i++) if (l->mems[i].cell == cell + 1) l->mems[i].cell = 0;
    for (int i = 0; i < MAX_MESSAGES; i++) if (l->messages[i].cell == cell + 1) l->messages[i].cell = 0;
    for (int i = 0; i < MAX_SCREENS; i++) if (l->screens[i].cell == cell + 1) l->screens[i].cell = 0;
    for (int i = 0; i < MAX_AIMS; i++) if (l->aims[i].cell == cell + 1) l->aims[i].cell = 0;
    g->off[cell] = 0;
}

// ---- links ----

// A link's name is the last word of the block's: processor1, cell2, wall3.
static void linkBase(int kind, char *out, int size) {
    const char *name = BLOCKS[toolOf(kind)].name;
    int end = strlen(name), start;
    for (;;) {
        start = end;
        while (start > 0 && name[start - 1] != '-') start--;
        bool skip = !strncmp(name + start, "large", end - start) || (name[start] >= '0' && name[start] <= '9');
        if (!skip || !start) break;
        end = start - 1;
    }
    snprintf(out, size, "%.*s", end - start, name + start);
}

void gameProcName(const Game *g, const Proc *p, int link, char *out, int size) {
    char base[24], other[24];
    linkBase(g->kind[p->links[link]], base, sizeof base);
    int n = 1;
    for (int i = 0; i < link; i++) {
        linkBase(g->kind[p->links[i]], other, sizeof other);
        n += !strcmp(base, other);
    }
    snprintf(out, size, "%s%d", base, n);
}

static bool linkReaches(const Game *g, const Proc *p, int cell) {
    int at = p->cell - 1, a = sizeOf(g->kind[at]), b = sizeOf(g->kind[cell]);
    float dx = at % g->w + a / 2.0f - (cell % g->w + b / 2.0f), dy = at / g->w - a / 2.0f - (cell / g->w - b / 2.0f);
    return hypotf(dx, dy) <= gameProcRange(g->kind[at]) + b / 2.0f;
}

bool gameProcLink(Game *g, Proc *p, int cell) {
    if (cell < 0 || cell >= g->w * g->h || g->kind[cell] == CELL_EMPTY) return false;
    cell = anchor(g, cell);
    if (cell == p->cell - 1) return false;
    for (int i = 0; i < p->linkCount; i++)
        if (p->links[i] == cell) {
            memmove(p->links + i, p->links + i + 1, (p->linkCount - i - 1) * sizeof *p->links);
            p->linkCount--;
            p->ready = false;
            return true;
        }
    if (p->linkCount >= LOGIC_LINKS || !linkReaches(g, p, cell)) return false;
    p->links[p->linkCount++] = cell;
    p->ready = false;
    return true;
}

void gameProcCode(Proc *p, const char *code) {
    snprintf(p->code, sizeof p->code, "%s", code);
    p->ready = false;
}

// ---- values ----

static Value number(double n) { return (Value){V_NUM, isfinite(n) ? n : 0}; }
static Value object(int type, double n) { return (Value){type, n}; }
static const Value NONE = {V_NULL, 0};

static int indexOfId(const uint32_t *ids, int count, double id) {
    for (int i = 0; i < count; i++) if (ids[i] == (uint32_t)id) return i;
    return -1;
}
static Value allyValue(Game *g, int i) {
    if (!g->allyId[i]) g->allyId[i] = ++g->logic.nextId;
    return object(V_ALLY, g->allyId[i]);
}
static Value enemyValue(Game *g, int i) {
    if (!g->unitId[i]) g->unitId[i] = ++g->logic.nextId;
    return object(V_ENEMY, g->unitId[i]);
}
static Value buildValue(Game *g, int cell) { return object(V_BUILD, anchor(g, cell) + 1); }

// An object that no longer exists reads as null.
static Value alive(Game *g, Value v) {
    if (v.type == V_BUILD && g->kind[(int)v.num - 1] == CELL_EMPTY) return NONE;
    if (v.type == V_FOE && !g->foeAt[(int)v.num - 1]) return NONE;
    if (v.type == V_ALLY && indexOfId(g->allyId, g->allyCount, v.num) < 0) return NONE;
    if (v.type == V_ENEMY && indexOfId(g->unitId, g->unitCount, v.num) < 0) return NONE;
    return v;
}
static double asNumber(Value v) { return v.type == V_NUM ? v.num : v.type != V_NULL; }
static bool asBool(Value v) { return fabs(asNumber(v)) >= 0.00001; }
static int asInt(Value v) { double n = asNumber(v); return n > 2e9 ? 2000000000 : n < -2e9 ? -2000000000 : (int)n; }

static Value read(Game *g, Proc *p, int v) {
    LogicVar *var = &p->vars[v];
    switch (var->global) {
    case G_TIME: return number(g->pulse * 1000.0 / 60);
    case G_TICK: return number(g->pulse);
    case G_SECOND: return number(g->pulse / 60.0);
    case G_MINUTE: return number(g->pulse / 3600.0);
    case G_WAVE: return number(g->wave);
    case G_WAVETIME: return number(g->waveTimer / 60.0);
    case G_LINKS: return number(p->linkCount);
    }
    return alive(g, var->value);
}
static void write(Proc *p, int v, Value value) { if (!p->vars[v].fixed) p->vars[v].value = value; }

static const char *stringOf(const Proc *p, Value v) { return p->pool + (int)v.num; }

static const char *nameOf(const Game *g, const Proc *p, Value v) {
    static char name[40];
    switch (v.type) {
    case V_NULL: return "null";
    case V_STR: return stringOf(p, v);
    case V_BUILD: return BLOCKS[toolOf(g->kind[(int)v.num - 1])].name;
    case V_FOE: return "enemy-block";
    case V_ALLY: { int i = indexOfId(g->allyId, g->allyCount, v.num); return i < 0 ? "null" : LOGIC_UNIT_NAMES[g->allies[i].type]; }
    case V_ENEMY: { int i = indexOfId(g->unitId, g->unitCount, v.num); return i < 0 ? "null" : LOGIC_UNIT_NAMES[g->units[i].type]; }
    case V_PLAYER: return "alpha";
    case V_ITEM: return LOGIC_ITEM_NAMES[(int)v.num];
    case V_FLUID: return LOGIC_FLUID_NAMES[(int)v.num];
    case V_BLOCK: return BLOCKS[(int)v.num].name;
    case V_UNITTYPE: return LOGIC_UNIT_NAMES[(int)v.num];
    case V_SENSOR: return SENSORS[(int)v.num];
    case V_TEAM: return TEAMS[(int)v.num];
    default: snprintf(name, sizeof name, "[object]"); return name;
    }
}

// A number as print shows it: a whole one without its point.
static void numberText(double n, char *out, int size) {
    if (fabs(n - floor(n + 0.5)) < 0.00001 && fabs(n) < 1e18) snprintf(out, size, "%lld", (long long)floor(n + 0.5));
    else snprintf(out, size, "%.10g", n);
}

// ---- assembling ----

static int findName(const char *const *list, const char *word) {
    for (int i = 0; list[i]; i++) if (!strcmp(list[i], word)) return i;
    return -1;
}
static int findIn(const char *const *list, int count, const char *word) {
    for (int i = 0; i < count; i++) if (list[i] && !strcmp(list[i], word)) return i;
    return -1;
}

static int poolAdd(Proc *p, const char *s, int len) {
    if (p->poolLen + len + 1 > LOGIC_POOL) return LOGIC_POOL - 1;
    int at = p->poolLen;
    memcpy(p->pool + at, s, len);
    p->pool[at + len] = 0;
    p->poolLen += len + 1;
    return at;
}

static uint32_t rgba(int r, int g, int b, int a) { return (uint32_t)r << 24 | (uint32_t)g << 16 | (uint32_t)b << 8 | (uint32_t)a; }
static double colorBits(uint32_t c) { uint64_t bits = c; double d; memcpy(&d, &bits, sizeof d); return d; }
static uint32_t colorOf(double d) { uint64_t bits; memcpy(&bits, &d, sizeof bits); return (uint32_t)bits; }

static const struct { const char *name; uint32_t color; } NAMED_COLORS[] = {
    {"White", 0xffffffff}, {"LightGray", 0xbfbfbfff}, {"Gray", 0x7f7f7fff}, {"DarkGray", 0x3f3f3fff}, {"Black", 0x000000ff},
    {"Blue", 0x0000ffff}, {"Navy", 0x000080ff}, {"Royal", 0x4169e1ff}, {"Slate", 0x708090ff}, {"Sky", 0x87ceebff},
    {"Cyan", 0x00ffffff}, {"Teal", 0x008080ff}, {"Green", 0x38d667ff}, {"Acid", 0x7fff00ff}, {"Lime", 0x32cd32ff},
    {"Forest", 0x228b22ff}, {"Olive", 0x6b8e23ff}, {"Yellow", 0xffff00ff}, {"Gold", 0xffd700ff},
    {"Goldenrod", 0xdaa520ff}, {"Orange", 0xffa500ff}, {"Brown", 0x8b4513ff}, {"Tan", 0xd2b48cff}, {"Brick", 0xb22222ff},
    {"Red", 0xe55454ff}, {"Scarlet", 0xff341cff}, {"Coral", 0xff7f50ff}, {"Salmon", 0xfa8072ff}, {"Pink", 0xff69b4ff},
    {"Magenta", 0xff00ffff}, {"Purple", 0xa020f0ff}, {"Violet", 0xee82eeff}, {"Maroon", 0xb03060ff}, {NULL, 0}};

// A name the game knows: content, properties, teams, numbers of the map.
static bool constant(Game *g, Proc *p, const char *word, LogicVar *var) {
    var->fixed = 1;
    if (!strcmp(word, "true") || !strcmp(word, "false")) { var->value = number(word[0] == 't'); return true; }
    if (!strcmp(word, "null")) { var->value = NONE; return true; }
    if (word[0] != '@') return false;
    const char *w = word + 1;
    int i;
    int at = p->cell - 1, size = sizeOf(g->kind[at]);
    static const char *const times[] = {"time", "tick", "second", "minute", "waveNumber", "waveTime", "links", NULL};
    if ((i = findName(times, w)) >= 0) { var->global = G_TIME + i; return true; }
    if (!strcmp(w, "this")) { var->value = object(V_BUILD, at + 1); return true; }
    if (!strcmp(w, "thisx")) { var->value = number(at % g->w + size / 2.0 - 0.5); return true; }
    if (!strcmp(w, "thisy")) { var->value = number(g->h - (at / g->w + 1 - size / 2.0) - 0.5); return true; }
    if (!strcmp(w, "ipt")) { var->value = number(procSpeed(g->kind[at])); return true; }
    if (!strcmp(w, "mapw")) { var->value = number(g->w); return true; }
    if (!strcmp(w, "maph")) { var->value = number(g->h); return true; }
    if (!strcmp(w, "pi")) { var->value = number(3.14159265358979); return true; }
    if (!strcmp(w, "e")) { var->value = number(2.718281828459045); return true; }
    if (!strcmp(w, "degToRad")) { var->value = number(0.017453292519943); return true; }
    if (!strcmp(w, "radToDeg")) { var->value = number(57.29577951308232); return true; }
    static const char *const ctrl[] = {"ctrlProcessor", "ctrlPlayer", "ctrlCommand", NULL};
    if ((i = findName(ctrl, w)) >= 0) { var->value = number(i + 1); return true; }
    if (!strncmp(w, "color", 5))
        for (int k = 0; NAMED_COLORS[k].name; k++)
            if (!strcmp(w + 5, NAMED_COLORS[k].name)) { var->value = number(colorBits(NAMED_COLORS[k].color)); return true; }
    static const char *const aligns[] = {"center", "top", "bottom", "left", "right", "topLeft", "topRight", "bottomLeft", "bottomRight", NULL};
    static const int align_bits[] = {1, 2, 4, 8, 16, 10, 18, 12, 20};
    if ((i = findName(aligns, w)) >= 0) { var->value = number(align_bits[i]); return true; }
    if ((i = findIn(SENSORS, S_COUNT, w)) >= 0) { var->value = object(V_SENSOR, i); return true; }
    if ((i = findIn(TEAMS, 3, w)) >= 0) { var->value = object(V_TEAM, i); return true; }
    if ((i = findIn(LOGIC_ITEM_NAMES, ITEM_COUNT, w)) > 0) { var->value = object(V_ITEM, i); return true; }
    if ((i = findIn(LOGIC_FLUID_NAMES, LOGIC_FLUIDS, w)) > 0) { var->value = object(V_FLUID, i); return true; }
    if ((i = findIn(LOGIC_UNIT_NAMES, UNIT_TYPES, w)) >= 0) { var->value = object(V_UNITTYPE, i); return true; }
    if ((i = blockNamed(w)) >= 0) { var->value = object(V_BLOCK, i); return true; }
    var->value = NONE;
    return true;
}

static int variable(Game *g, Proc *p, const char *word) {
    for (int i = 0; i < p->varCount; i++) if (!strcmp(p->vars[i].name, word)) return i;
    if (p->varCount >= LOGIC_VARS) return 1;                    // too many: they all land on null
    LogicVar *var = &p->vars[p->varCount];
    memset(var, 0, sizeof *var);
    snprintf(var->name, sizeof var->name, "%s", word);
    int len = strlen(word);
    if (len >= 2 && word[0] == '"' && word[len - 1] == '"') {
        char out[LOGIC_PRINT];
        int n = 0;
        for (int i = 1; i < len - 1 && n < LOGIC_PRINT - 1; i++) {
            if (word[i] == '\\' && word[i + 1] == 'n') { out[n++] = '\n'; i++; }
            else out[n++] = word[i];
        }
        var->value = object(V_STR, poolAdd(p, out, n));
        var->fixed = 1;
        var->name[0] = 1;                                       // never found again: two strings may share a start
    } else if (word[0] == '%' && (len == 7 || len == 9)) {
        uint32_t c = strtoul(word + 1, NULL, 16);
        var->value = number(colorBits(len == 7 ? c << 8 | 255 : c));
        var->fixed = 1;
    } else if (!constant(g, p, word, var)) {
        const char *digits = word + (word[0] == '-' || word[0] == '+');
        char *end = NULL;
        double n = 0;
        bool numeric = (*digits >= '0' && *digits <= '9') || *digits == '.';
        if (numeric && digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'b')) {
            n = (double)strtoull(digits + 2, &end, digits[1] == 'x' ? 16 : 2);
            if (word[0] == '-') n = -n;
        } else if (numeric) n = strtod(word, &end);
        if (numeric && end && !*end) { var->value = number(n); var->fixed = 1; }
        else { var->fixed = 0; var->value = NONE; }
    }
    return p->varCount++;
}

// The words of a line; a string is one word, and a # outside one ends the line.
static int words(const char *line, int len, char word[][LOGIC_PRINT], int max) {
    int count = 0;
    for (int i = 0; i < len && count < max;) {
        while (i < len && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r' || line[i] == ';')) i++;
        if (i >= len || line[i] == '#') break;
        int n = 0;
        bool quoted = line[i] == '"';
        do {
            if (n < LOGIC_PRINT - 1) word[count][n++] = line[i];
            i++;
        } while (i < len && (quoted ? line[i] != '"' : line[i] != ' ' && line[i] != '\t' && line[i] != '\r' && line[i] != ';'));
        if (quoted && i < len) { if (n < LOGIC_PRINT - 1) word[count][n++] = '"'; i++; }
        word[count++][n] = 0;
    }
    return count;
}

// The next line holding a statement; false at the end. labels are lines of one word ending in a colon.
static bool statement(const char **at, char word[][LOGIC_PRINT], int *count) {
    while (**at) {
        const char *end = strchr(*at, '\n');
        int len = end ? end - *at : (int)strlen(*at);
        *count = words(*at, len, word, 10);
        *at += len + (end != NULL);
        if (*count) return true;
    }
    return false;
}
static bool isLabel(char word[][LOGIC_PRINT], int count) {
    int len = strlen(word[0]);
    return count == 1 && len > 1 && word[0][len - 1] == ':';
}

static void compile(Game *g, Proc *p) {
    static char word[10][LOGIC_PRINT], label[64][24];
    static int labelAt[64];
    int labels = 0, count = 0, n;
    p->count = p->varCount = p->poolLen = p->textLen = p->drawCount = 0;
    p->credit = 0;
    p->stopped = false;
    p->ready = true;
    memset(p->binds, 0, sizeof p->binds);
    p->pool[LOGIC_POOL - 1] = 0;
    variable(g, p, "@counter");
    p->vars[0].fixed = 0; p->vars[0].global = G_NONE; p->vars[0].value = number(0);
    variable(g, p, "null");                                     // the second: where the overflow goes
    int unit = variable(g, p, "@unit");
    p->vars[unit].value = NONE;                                 // set by ubind only
    for (int i = 0; i < p->linkCount; i++) {
        if (g->kind[p->links[i]] == CELL_EMPTY || !linkReaches(g, p, p->links[i])) continue;
        char name[24];
        gameProcName(g, p, i, name, sizeof name);
        int v = variable(g, p, name);
        p->vars[v].value = object(V_BUILD, p->links[i] + 1);
        p->vars[v].fixed = 1;
    }
    for (const char *at = p->code; statement(&at, word, &n);) {
        if (isLabel(word, n)) {
            if (labels < 64) { snprintf(label[labels], 24, "%.*s", (int)strlen(word[0]) - 1, word[0]); labelAt[labels++] = count; }
        } else count++;
    }
    for (const char *at = p->code; p->count < LOGIC_LINES && statement(&at, word, &n);) {
        if (isLabel(word, n)) continue;
        Instr *in = &p->ins[p->count++];
        memset(in, 0, sizeof *in);
        in->jump = -1;
        int op = findIn(INSTRUCTIONS, I_COUNT, word[0]);
        in->op = op < 0 ? I_NOOP : op;
        for (int i = n; i < 10; i++) strcpy(word[i], "0");
        int first = 1, kind;                                    // the words that are values
        switch (in->op) {
        case I_DRAW: kind = findName(DRAWS, word[1]); in->sub = kind < 0 ? D_RESET : kind; first = 2; break;
        case I_OP: kind = findName(OPS, word[1]); in->sub = kind < 0 ? 0 : kind; first = 2; break;
        case I_CONTROL: kind = findIn(SENSORS, S_COUNT, word[1]); in->sub = kind < 0 ? S_enabled : kind; first = 2; break;
        case I_LOOKUP: kind = findName(LOOKUPS, word[1]); in->sub = kind < 0 ? 0 : kind; first = 2; break;
        case I_UCONTROL: kind = findName(UNIT_ORDERS, word[1]); in->sub = kind < 0 ? U_IDLE : kind; first = 2; break;
        case I_RADAR: case I_URADAR:
            for (int k = 0; k < 3; k++) { kind = findName(FILTERS, word[1 + k]); in->extra[k] = kind < 0 ? 0 : kind; }
            kind = findName(SORTS, word[4]); in->sub = kind < 0 ? 0 : kind; first = 5; break;
        case I_ULOCATE:
            kind = findName(LOCATES, word[1]); in->sub = kind < 0 ? 1 : kind;
            kind = findName(FLAGS, word[2]); in->extra[0] = kind < 0 ? 0 : kind; first = 3; break;
        case I_JUMP: {
            char *end;
            long to = strtol(word[1], &end, 10);
            if (*end) { to = -1; for (int i = 0; i < labels; i++) if (!strcmp(label[i], word[1])) to = labelAt[i]; }
            in->jump = to >= 0 && to < count ? to : -1;
            kind = findName(CONDITIONS, word[2]); in->sub = kind < 0 ? 7 : kind; first = 3; break;
        }
        case I_SELECT:
            kind = findName(CONDITIONS, word[2]); in->sub = kind < 0 ? 1 : kind;
            strcpy(word[2], word[1]); first = 2; break;
        }
        for (int i = 0; i < 7; i++) in->arg[i] = first + i < n ? variable(g, p, word[first + i]) : variable(g, p, "0");
    }
}

#include "logicworld.inc"
#include "logicdraw.inc"

// ---- running ----

static bool compare(Value a, Value b, int condition) {
    if (condition == 7) return true;
    if (condition == 6) return a.type == b.type && a.num == b.num;
    if (condition <= 1) {
        bool same;
        if (a.type > V_NUM && b.type > V_NUM) same = a.type == b.type && a.num == b.num;
        else same = fabs(asNumber(a) - asNumber(b)) < 0.000001;
        return condition ? !same : same;
    }
    double x = asNumber(a), y = asNumber(b);
    return condition == 2 ? x < y : condition == 3 ? x <= y : condition == 4 ? x > y : x >= y;
}

static double noise2(double x, double y) {                  // smooth, repeatable, -1 to 1
    int ix = (int)floor(x), iy = (int)floor(y);
    double fx = x - ix, fy = y - iy, v[4];
    for (int k = 0; k < 4; k++) {
        uint32_t h = (uint32_t)(ix + (k & 1)) * 374761393u + (uint32_t)(iy + (k >> 1)) * 668265263u;
        h = (h ^ h >> 13) * 1274126177u;
        v[k] = (h ^ h >> 16) / 2147483648.0 - 1;
    }
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    return (v[0] + (v[1] - v[0]) * fx) * (1 - fy) + (v[2] + (v[3] - v[2]) * fx) * fy;
}

static double chance(Game *g) {
    g->logic.seed = g->logic.seed * 1103515245u + 12345u;
    return (g->logic.seed >> 8) / 16777216.0;
}

static double operate(Game *g, int op, Value va, Value vb) {
    double a = asNumber(va), b = asNumber(vb);
    const double rad = 0.017453292519943, deg = 57.29577951308232;
    long long ia = fabs(a) < 9e18 ? (long long)a : 0, ib = fabs(b) < 9e18 ? (long long)b : 0;
    switch (op) {
    case 0: return a + b;
    case 1: return a - b;
    case 2: return a * b;
    case 3: return a / b;
    case 4: return floor(a / b);
    case 5: return fmod(a, b);
    case 6: return fmod(fmod(a, b) + b, b);
    case 7: return pow(a, b);
    case 8: return compare(va, vb, 0);
    case 9: return compare(va, vb, 1);
    case 10: return a != 0 && b != 0;
    case 11: return a < b;
    case 12: return a <= b;
    case 13: return a > b;
    case 14: return a >= b;
    case 15: return compare(va, vb, 6);
    case 16: return (double)(long long)((uint64_t)ia << (ib & 63));
    case 17: return (double)(ia >> (ib & 63));
    case 18: return (double)(long long)((uint64_t)ia >> (ib & 63));
    case 19: return (double)(ia | ib);
    case 20: return (double)(ia & ib);
    case 21: return (double)(ia ^ ib);
    case 22: return (double)~ia;
    case 23: return a > b ? a : b;
    case 24: return a < b ? a : b;
    case 25: { double d = atan2(b, a) * deg; return d < 0 ? d + 360 : d; }
    case 26: { double d = fabs(fmod(a - b, 360)); return d > 180 ? 360 - d : d; }
    case 27: return hypot(a, b);
    case 28: return noise2(a, b);
    case 29: return fabs(a);
    case 30: return (a > 0) - (a < 0);
    case 31: return log(a);
    case 32: return log(a) / log(b);
    case 33: return log10(a);
    case 34: return floor(a);
    case 35: return ceil(a);
    case 36: return floor(a + 0.5);
    case 37: return sqrt(a);
    case 38: return chance(g) * a;
    case 39: return sin(a * rad);
    case 40: return cos(a * rad);
    case 41: return tan(a * rad);
    case 42: return asin(a) * deg;
    case 43: return acos(a) * deg;
    default: return atan(a) * deg;
    }
}

static void printText(Proc *p, const char *s) {
    int room = LOGIC_PRINT - 1 - p->textLen, len = strlen(s);
    if (len > room) len = room;
    memcpy(p->text + p->textLen, s, len);
    p->textLen += len;
    p->text[p->textLen] = 0;
}

// One instruction; false if the processor gives up the rest of its tick.
static bool step(Game *g, Proc *p) {
    int at = asInt(p->vars[0].value);
    if (at < 0 || at >= p->count) at = 0;
    Instr *in = &p->ins[at];
    p->vars[0].value = number(at + 1);
    #define IN(k) read(g, p, in->arg[k])
    #define OUT(k, v) write(p, in->arg[k], v)
    switch (in->op) {
    case I_SET: OUT(0, IN(1)); break;
    case I_OP: OUT(0, number(operate(g, in->sub, IN(1), IN(2)))); break;
    case I_JUMP: if (in->jump >= 0 && compare(IN(0), IN(1), in->sub)) p->vars[0].value = number(in->jump); break;
    case I_SELECT: OUT(0, compare(IN(1), IN(2), in->sub) ? IN(3) : IN(4)); break;
    case I_END: p->vars[0].value = number(p->count); break;
    case I_STOP: p->vars[0].value = number(at); p->stopped = true; return false;
    case I_WAIT: {
        double seconds = asNumber(IN(0));
        if (seconds <= 0) { in->waited = 0; return false; }
        if (in->waited > 0 && (g->pulse - in->at) / 60.0 + 1e-6 >= seconds) { in->waited = 0; break; }
        if (in->waited <= 0) { in->waited = 1; in->at = g->pulse; }
        p->vars[0].value = number(at);
        return false;
    }
    case I_PRINT: {
        Value v = IN(0);
        char out[40];
        if (v.type == V_NUM) { numberText(v.num, out, sizeof out); printText(p, out); }
        else printText(p, nameOf(g, p, v));
        break;
    }
    case I_PRINTCHAR: {
        Value v = IN(0);
        if (v.type != V_NUM) break;
        unsigned c = (unsigned)asInt(v);
        char out[4] = {0};
        if (c < 0x80) out[0] = c;
        else if (c < 0x800) { out[0] = 0xc0 | c >> 6; out[1] = 0x80 | (c & 63); }
        else { out[0] = 0xe0 | (c >> 12 & 15); out[1] = 0x80 | (c >> 6 & 63); out[2] = 0x80 | (c & 63); }
        printText(p, out);
        break;
    }
    case I_FORMAT: {
        int found = -1, lowest = 10;
        for (int i = 0; i + 2 < p->textLen; i++)
            if (p->text[i] == '{' && p->text[i + 2] == '}' && p->text[i + 1] >= '0' && p->text[i + 1] - '0' < lowest) {
                lowest = p->text[i + 1] - '0';
                found = i;
            }
        if (found < 0) break;
        static char rest[LOGIC_PRINT];
        strcpy(rest, p->text + found + 3);
        p->textLen = found;
        p->text[found] = 0;
        Value v = IN(0);
        char out[40];
        if (v.type == V_NUM) { numberText(v.num, out, sizeof out); printText(p, out); }
        else printText(p, nameOf(g, p, v));
        printText(p, rest);
        break;
    }
    case I_PRINTFLUSH: {
        Value to = IN(0);
        if (to.type == V_BUILD && procLinked(g, p, (int)to.num - 1)) {
            Message *m = gameMessage(g, (int)to.num - 1);
            if (m) snprintf(m->text, sizeof m->text, "%.*s", p->textLen, p->text);
        }
        p->textLen = 0;
        p->text[0] = 0;
        break;
    }
    case I_GETLINK: {
        int i = asInt(IN(1));
        OUT(0, i >= 0 && i < p->linkCount && g->kind[p->links[i]] != CELL_EMPTY ? object(V_BUILD, p->links[i] + 1) : NONE);
        break;
    }
    case I_READ: {
        Value from = IN(1);
        int i = asInt(IN(2));
        Value got = NONE;
        if (from.type == V_STR) {
            const char *s = stringOf(p, from);
            if (i >= 0 && i < (int)strlen(s)) got = number((unsigned char)s[i]);
        } else if (from.type == V_BUILD && procLinked(g, p, (int)from.num - 1)) {
            int size, cell = (int)from.num - 1;
            double *memory = gameMemory(g, cell, &size);
            if (memory) { if (i >= 0 && i < size) got = number(memory[i]); }
            else if (isMessage(g->kind[cell])) {
                Message *m = gameMessage(g, cell);
                if (m && i >= 0 && i < (int)strlen(m->text)) got = number((unsigned char)m->text[i]);
            } else if (isProcessor(g->kind[cell])) got = remote(g, p, gameProc(g, cell), IN(2));
        }
        OUT(0, got);
        break;
    }
    case I_WRITE: {
        Value value = IN(0), to = IN(1);
        if (to.type != V_BUILD || !procLinked(g, p, (int)to.num - 1)) break;
        int size, cell = (int)to.num - 1;
        double *memory = gameMemory(g, cell, &size);
        int i = asInt(IN(2));
        if (memory) { if (i >= 0 && i < size) memory[i] = asNumber(value); }
        else if (isProcessor(g->kind[cell])) remoteWrite(g, p, gameProc(g, cell), IN(2), value);
        break;
    }
    case I_SENSOR: {
        Value from = IN(1), what = IN(2), got = NONE;
        if (from.type == V_NULL && what.type == V_SENSOR && (int)what.num == S_dead) got = number(1);
        else if (from.type == V_STR) {
            if (what.type == V_SENSOR && ((int)what.num == S_size || (int)what.num == S_bufferSize)) got = number(strlen(stringOf(p, from)));
        } else got = sense(g, p, from, what);
        OUT(0, got);
        break;
    }
    case I_CONTROL: control(g, p, IN(0), in->sub, IN(1), IN(2), IN(3)); break;
    case I_RADAR: case I_URADAR: {
        if (g->pulse - in->at >= 30 || !in->at) {                // looked at twice a second
            in->at = g->pulse ? g->pulse : 1;
            Value from = in->op == I_RADAR ? IN(0) : read(g, p, variable(g, p, "@unit"));
            in->kept = radar(g, p, from, in->extra, in->sub, asBool(IN(1)));
        }
        OUT(2, alive(g, in->kept));
        break;
    }
    case I_LOOKUP: {
        int i = asInt(IN(1));
        Value got = NONE;
        if (in->sub == 0 && i >= 0 && i < TOOL_COUNT) got = object(V_BLOCK, i);
        if (in->sub == 1 && i >= 0 && i < UNIT_TYPES) got = object(V_UNITTYPE, i);
        if (in->sub == 2 && i >= 0 && i + 1 < ITEM_COUNT) got = object(V_ITEM, i + 1);
        if (in->sub == 3 && i >= 0 && i + 1 < LOGIC_FLUIDS) got = object(V_FLUID, i + 1);
        OUT(0, got);
        break;
    }
    case I_PACKCOLOR: {
        int c[4];
        for (int k = 0; k < 4; k++) { double v = asNumber(IN(1 + k)); c[k] = v <= 0 ? 0 : v >= 1 ? 255 : (int)(v * 255); }
        OUT(0, number(colorBits(rgba(c[0], c[1], c[2], c[3]))));
        break;
    }
    case I_UNPACKCOLOR: {
        uint32_t c = colorOf(asNumber(IN(4)));
        for (int k = 0; k < 4; k++) OUT(k, number((c >> (24 - 8 * k) & 255) / 255.0));
        break;
    }
    case I_DRAW: {
        if (p->drawCount >= LOGIC_DRAWS) break;
        DrawCmd *d = &p->draws[p->drawCount];
        if (in->sub == D_PRINT) { drawText(p, asInt(IN(0)), asInt(IN(1)), asInt(IN(2))); break; }
        memset(d, 0, sizeof *d);
        d->type = in->sub;
        if (in->sub == D_COL) d->color = colorOf(asNumber(IN(0)));
        else if (in->sub == D_SCALE || in->sub == D_TRANSLATE) {
            d->x = clamp16(asNumber(IN(0)) * (in->sub == D_SCALE ? 20 : 1));
            d->y = clamp16(asNumber(IN(1)) * (in->sub == D_SCALE ? 20 : 1));
        } else if (in->sub == D_IMAGE) {
            Value what = IN(2);
            d->x = clamp16(asNumber(IN(0))); d->y = clamp16(asNumber(IN(1)));
            d->color = what.type << 16 | (uint16_t)(int)what.num;
            d->p2 = clamp16(asNumber(IN(3))); d->p3 = clamp16(asNumber(IN(4)));
        } else {
            d->x = clamp16(asNumber(IN(0))); d->y = clamp16(asNumber(IN(1)));
            d->p1 = clamp16(asNumber(IN(2))); d->p2 = clamp16(asNumber(IN(3)));
            d->p3 = clamp16(asNumber(IN(4))); d->p4 = clamp16(asNumber(IN(5)));
        }
        p->drawCount++;
        break;
    }
    case I_DRAWFLUSH: {
        Value to = IN(0);
        if (to.type == V_BUILD && procLinked(g, p, (int)to.num - 1)) {
            Screen *s = gameScreen(g, (int)to.num - 1);
            if (s) screenDraw(s, p->draws, p->drawCount);
        }
        p->drawCount = 0;
        break;
    }
    case I_UBIND: bind(g, p, IN(0), variable(g, p, "@unit")); break;
    case I_UCONTROL: unitControl(g, p, in, read(g, p, variable(g, p, "@unit"))); break;
    case I_ULOCATE: unitLocate(g, p, in, read(g, p, variable(g, p, "@unit"))); break;
    }
    #undef IN
    #undef OUT
    return true;
}

static void tickLogic(Game *g) {
    tickLogicUnits(g);
    for (int i = 0; i < MAX_PROCS; i++) {
        Proc *p = &g->logic.procs[i];
        if (!p->cell) continue;
        int cell = p->cell - 1, kind = g->kind[cell];
        if (!isProcessor(kind)) { logicForget(g, cell); continue; }
        if (g->todo[cell] || (g->off[cell] && g->off[cell] != i + 1)) continue;
        if (!p->ready) compile(g, p);
        if (!p->count || p->stopped) continue;
        float speed = procSpeed(kind) * boostOf(g, cell);
        if (kind == CELL_HYPER) {                               // it has to be cooled
            float use = 0.08f;
            if (g->fluid[cell] != FLUID_CRYO || g->liquid[cell] < use) continue;
            g->liquid[cell] -= use;
        }
        p->credit += speed;
        while (p->credit >= 1) {
            p->credit--;
            if (!step(g, p)) { p->credit = 0; break; }
        }
    }
}
