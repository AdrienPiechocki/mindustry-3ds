// GPL-3.0. Simplified from Mindustry's Drill, Conveyor and core behaviour.
#include "game.h"
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static unsigned layoutClock;              // counts what is built and pulled down

#define ITEM_SPACE 0.4f
#define ROUTER_SPEED (BLOCKS[TOOL_ROUTER].speed)
#define DUMP_TICKS 5
#define DUO_BULLET_SPEED 0.3125f
#define DRONE_HEALTH 150.0f
#define DRONE_SPEED 0.375f
#define DRONE_RANGE 18.0f
#define DRONE_RELOAD 17
#define DRONE_DAMAGE 11.0f
#define DRONE_MINE_SPEED 6.5f
#define DRONE_CAPACITY 30
#define DRONE_TRANSFER 27.5f

static const int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};
static const int HARDNESS[ITEM_COUNT] = {0, 1, 1, 0, 2, 0, 0, 0, 0, 3, 4, 0, 0, 0, 0, 0, 0, 3, 5, 0, 0};
#define SAILABLE(tile) (((tile) & 0x60) == 0x40)        // water, not tar

static void supplyReset(void);
static void shipsReset(void);

void gameInit(Game *g, int w, int h, int coreX, int coreY, const uint8_t *tiles) {
    layoutClock++;
    supplyReset();
    shipsReset();
    memset(g, 0, sizeof *g);
    g->areaX1 = w;
    g->areaY1 = h;
    g->w = w; g->h = h; g->coreX = coreX; g->coreY = coreY; g->tiles = tiles;
    g->coreLeft = coreX - 1; g->coreTop = coreY - 1; g->coreSize = 3;
    g->inventory[ITEM_COPPER] = 100;
    g->coreHealth = 1100;
    memset(&g->unlocked, 0xff, sizeof g->unlocked);
    g->building = -1;
    g->drone.mineCell = -1;
    g->drone = (Drone){.x = coreX + 2.5f, .y = coreY + 0.5f, .angle = -1.5708f, .hp = DRONE_HEALTH, .mineCell = -1};
    g->waveTimer = SECTORS[0].firstWaveTicks;
    g->lastWave = SECTORS[0].lastWave;
    g->healthScale = g->spawnScale = g->waveScale = 1;
    g->pathDirty = true;
}

int gameSize(int tool) { return BLOCKS[tool].size; }

bool gameAffordable(const int *inventory, int tool) {
    for (int i = 1; i < ITEM_COUNT; i++) if (inventory[i] < BLOCKS[tool].cost[i]) return false;
    return true;
}

static int toolOf(int kind) { return kind - 1; }
static int sizeOf(int kind) { return BLOCKS[kind - 1].size; }
bool isBelt(int kind) { return kind == CELL_CONVEYOR || kind == CELL_TICONVEYOR || kind == CELL_ARMORED || kind == CELL_STACK || kind == CELL_DUCT || kind == CELL_ADUCT || kind == CELL_SURGEBELT; }
static bool isRouter(int kind) { return kind == CELL_ROUTER || kind == CELL_DROUTER || kind == CELL_SURGEROUTER; }
static bool isBeltTool(int tool) { return isBelt(tool + 1); }
static bool isConduit(int kind) { return kind == CELL_CONDUIT || kind == CELL_PCONDUIT || kind == CELL_PLCONDUIT || kind == CELL_RCONDUIT; }
static bool isPipeTool(int tool) { return isConduit(tool + 1); }
// The liquid under a tile that the reinforced pump can draw, or none.
static int floorFluid(uint8_t t) {
    return (t & 0xe0) == 0xa0 ? FLUID_SLAG : (t & 0xe0) == 0x60 ? FLUID_ARKYCITE : (t & 0xe0) == 0x40 ? FLUID_WATER : FLUID_NONE;
}
static bool isHeatCarrier(int kind) { return kind == CELL_HEATREDIRECTOR || kind == CELL_SMALLREDIRECTOR || kind == CELL_HEATROUTER; }
static const GenDef *genOf(int kind) { return kind >= CELL_CHEMGEN && kind <= CELL_NEOGEN ? &GENDEFS[kind - CELL_CHEMGEN] : NULL; }
// Erekir's heavier turrets, or nothing.
static const ErTurret *erTurret(int kind) {
    return kind >= CELL_SUBLIMATE && kind <= CELL_MALIGN ? &ER_TURRET[kind - CELL_SUBLIMATE] : NULL;
}
static bool isPump(int kind) { return kind == CELL_PUMP || kind == CELL_RPUMP || kind == CELL_IPUMP; }
static bool isTank(int kind) { return kind == CELL_LROUTER || kind == CELL_LCONTAINER || kind == CELL_LTANK
    || kind == CELL_ERLROUTER || kind == CELL_ERLCONTAINER || kind == CELL_ERLTANK; }
static bool isLiquidJunction(int kind) { return kind == CELL_LJUNCTION || kind == CELL_ERLJUNCTION; }
bool isDrill(int kind) { return kind == CELL_DRILL || kind == CELL_PDRILL || kind == CELL_LDRILL || kind == CELL_BLASTDRILL; }
bool isFactory(int kind) {
    return kind == CELL_FACTORY || kind == CELL_AIR || kind == CELL_ADDITIVE || kind == CELL_MULTI
        || kind == CELL_NAVAL || kind == CELL_EXPONENTIAL || kind == CELL_TETRATIVE || kind == CELL_TANKFAB || kind == CELL_SHIPFAB || kind == CELL_MECHFAB
        || kind == CELL_TANKREFAB || kind == CELL_MECHREFAB || kind == CELL_PRIMEREFAB
        || kind == CELL_TANKASSEMBLER || kind == CELL_SHIPASSEMBLER || kind == CELL_MECHASSEMBLER
        || kind == CELL_SHIPREFAB;
}
// Ships are built on the water.
static bool onWater(int tool) { return tool == TOOL_PUMP || tool == TOOL_RPUMP || tool == TOOL_IPUMP || tool == TOOL_NAVAL; }
static bool isDrillTool(int tool) { return isDrill(tool + 1); }

static bool inside(const Game *g, int x, int y) { return x >= 0 && y >= 0 && x < g->w && y < g->h; }
static bool isCore(const Game *g, int x, int y) {
    return x >= g->coreLeft && x < g->coreLeft + g->coreSize && y >= g->coreTop && y < g->coreTop + g->coreSize;
}
bool gameCoreAt(const Game *g, int x, int y) { return isCore(g, x, y); }
// water: a pump, which needs water under it and may stand on deep water.
static bool isFree(const Game *g, int x, int y, int water) {   // 2: a tile of slag
    for (int i = 0; i < g->spawnCount; i++)
        if (hypotf(x - g->spawn[i][0], y - g->spawn[i][1]) < SECTORS[g->sector].dropZone) return false;
    if (!inside(g, x, y) || g->kind[y * g->w + x] != CELL_EMPTY || g->foeAt[y * g->w + x]) return false;
    for (int i = 0; i < g->coreCount; i++)                  // enemy cores keep builders away
        if (hypotf(x + 0.5f - g->cores[i][0], y + 0.5f - g->cores[i][1]) < SECTORS[g->sector].noBuild) return false;
    if (water == 2) return floorFluid(g->tiles[y * g->w + x]) == FLUID_SLAG;
    return water ? (g->tiles[y * g->w + x] & 0x40) != 0 : !(g->tiles[y * g->w + x] & 0x80);
}

static int anchor(const Game *g, int cell);
static int toolOf(int kind);
static void pour(Game *g, int from, int x, int y, int dir, bool level);
static float coolantOf(int fluid);
static bool isShellTurret(int kind);
static bool feedShells(Defense *t, int kind, int item);
static bool suppressed(Game *g, float x, float y, bool enemyBuilding);
static float skyLight(const Game *g);
static void logicForget(Game *g, int cell);
static const uint16_t *(*iconOf)(int type, int id);
void gameSetIcons(const uint16_t *(*icon)(int type, int id)) { iconOf = icon; }
static const uint16_t *gameIcon(int type, int id) { return iconOf ? iconOf(type, id) : NULL; }
static float skyWater(const Game *g);
static void resetWeather(Game *g);
static Unit forcedAim, *forced;       // where logic points the turret being run
#include "logistics.inc"
#include "defense.inc"
static bool dump(Game *g, int x, int y, int *next, int item);
static int vents(const Game *g, int x, int y);
static float heatUnder(const Game *g, int x, int y);
#include "industry.inc"
#include "heat.inc"
#include "erekir.inc"
#include "transfer.inc"
#include "payload.inc"

// Which item a drill with this bottom-left tile would mine, and on how many tiles.
static int drillOre(const Game *g, int x, int y, int tool, int *amount) {
    int tier = tool == TOOL_BLASTDRILL ? 5 : tool == TOOL_LDRILL ? 4 : tool == TOOL_PDRILL ? 3 : 2, size = gameSize(tool);   // thorium needs the laser drill
    int count[ITEM_COUNT] = {0}, best = ITEM_NONE;
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++)
            if (inside(g, x + dx, y + dy)) count[tileOre(g->tiles[(y + dy) * g->w + x + dx])]++;
    // sand and scrap only win when there is nothing better, as in the game
    for (int i = 1; i < ITEM_COUNT; i++) {
        if (!count[i] || HARDNESS[i] > tier) continue;
        bool low = i == ITEM_SAND || i == ITEM_SCRAP;
        bool bestLow = best == ITEM_SAND || best == ITEM_SCRAP;
        if (best == ITEM_NONE || (bestLow && !low) || (bestLow == low && count[i] > count[best])) best = i;
    }
    *amount = count[best];
    return best;
}

bool gameCanBuild(const Game *g, int tool, int x, int y) {
    if (g->state != STATE_PLAYING || !bitHas(&g->unlocked, tool)) return false;
    int size = gameSize(tool), amount;
    if (!gameInArea(g, x, y) || !gameInArea(g, x + size - 1, y - size + 1)) return false;
    if (!gameSeen(g, x, y) || !gameSeen(g, x + size - 1, y - size + 1)) return false;    // not into the dark
    if (tool == TOOL_ACCELERATOR) {                      // too dear for a core alone: the reserve helps
        for (int i = 1; i < ITEM_COUNT; i++) if (g->inventory[i] + g->stock[i] < BLOCKS[tool].cost[i]) return false;
    } else if (!gameAffordable(g->inventory, tool)) return false;
    if (coreLevelOf(tool)) {                             // a bigger core goes on the core
        if (coreLevelOf(tool) <= g->coreLevel) return false;
        int old = 0;                                     // it takes the whole of the old one, and free ground
        for (int dy = 1 - size; dy <= 0; dy++)
            for (int dx = 0; dx < size; dx++)
                if (isCore(g, x + dx, y + dy)) old++;
                else if (!isFree(g, x + dx, y + dy, 0)) return false;
        return old == g->coreSize * g->coreSize;
    }
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++)
            if (!isFree(g, x + dx, y + dy, onWater(tool)) && !(tool == TOOL_ERPUMP && isFree(g, x + dx, y + dy, 2))) return false;
    if (tool == TOOL_ERPUMP) {                           // it needs a liquid under it
        int wet = 0;
        for (int dy = 1 - size; dy <= 0; dy++)
            for (int dx = 0; dx < size; dx++) wet += floorFluid(g->tiles[(y + dy) * g->w + x + dx]) != FLUID_NONE;
        return g->defenseCount < MAX_DEFENSES && wet > 0;
    }
    if (isBeltTool(tool)) return g->conveyorCount < MAX_CONVEYORS;
    if (tool == TOOL_BORE || tool == TOOL_LBORE) {
        return g->defenseCount < MAX_DEFENSES && wallDrillYield(g, tool, x, y, -1) > 0;
    }
    if (tool == TOOL_CRUSHER || tool == TOOL_LCRUSHER) return g->defenseCount < MAX_DEFENSES && wallDrillYield(g, tool, x, y, -1) > 0;
    if (tool == TOOL_CONDENSER) return g->defenseCount < MAX_DEFENSES && vents(g, x, y) > 0;
    if (tool == TOOL_THERMAL) return g->defenseCount < MAX_DEFENSES && heatUnder(g, x, y) > 0;
    if (tool == TOOL_VCONDENSER) return g->defenseCount < MAX_DEFENSES && vents(g, x, y) > 0;
    if (tool == TOOL_IMPACTDRILL || tool == TOOL_ERUPTION) { int item; return g->defenseCount < MAX_DEFENSES && impactOre(g, x, y, gameSize(tool), &item) > 0; }
    if (isDrillTool(tool))
        return g->drillCount < MAX_DRILLS && drillOre(g, x, y, tool, &amount) != ITEM_NONE;
    return g->defenseCount < MAX_DEFENSES;
}

// Point every tile of a block at its list entry.
static void occupy(Game *g, int x, int y, int kind, int index) {
    layoutClock++;
    int size = sizeOf(kind);
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++) {
            g->kind[(y + dy) * g->w + x + dx] = kind;
            g->index[(y + dy) * g->w + x + dx] = index;
        }
}

// Tile that holds the damage and construction state of the building covering it.
static int anchor(const Game *g, int cell);

bool gameReady(const Game *g, int cell) { return g->todo[anchor(g, cell)] == 0; }

// Forget finished or removed blocks.
static void compactPending(Game *g) {
    int n = 0;
    for (int i = 0; i < g->pendingCount; i++)
        if (g->todo[g->pending[i]]) g->pending[n++] = g->pending[i];
    g->pendingCount = n;
}

static void queueWork(Game *g, int cell, int ticks, bool remove) {
    // a removed block may have left this cell in the queue: do not list it twice
    int n = 0;
    for (int i = 0; i < g->pendingCount; i++)
        if (g->pending[i] != (uint32_t)cell && g->todo[g->pending[i]]) g->pending[n++] = g->pending[i];
    g->pendingCount = n;
    if (n >= MAX_PENDING) return;                       // queue full: built at once
    g->todo[cell] = ticks;
    g->removing[cell] = remove;
    g->pending[g->pendingCount++] = cell;
}

static void queueBuild(Game *g, int cell, int tool) {
    if (g->timed) queueWork(g, cell, BLOCKS[tool].buildTicks, false);
}

static void erase(Game *g, int cell, bool refund);

// A sound for the interface to play. The same one twice in a frame is heard once.
static void sound(Game *g, int id, float x, float y) {
    if (!id) return;
    for (int i = 0; i < g->heardCount; i++) if (g->heard[i].id == id) return;
    if (g->heardCount < MAX_HEARD) g->heard[g->heardCount++] = (Heard){id, x, y};
}

// Blocks sound according to their size.
static const int PLACE_SOUNDS[3] = {SND_BLOCK_PLACE_1, SND_BLOCK_PLACE_2, SND_BLOCK_PLACE_3},
                 BREAK_SOUNDS[3] = {SND_BLOCK_BREAK_1, SND_BLOCK_BREAK_2, SND_BLOCK_BREAK_3},
                 BLAST_SOUNDS[3] = {SND_BLOCK_EXPLODE_1, SND_BLOCK_EXPLODE_2, SND_BLOCK_EXPLODE_3};
static int bySize(const int *sounds, int size) { return sounds[size < 3 ? size - 1 : 2]; }

// The drone works on the oldest block within reach, one at a time.
static void finishBuilding(Game *g, int cell) {
    layoutClock++;
    if (g->removing[cell]) erase(g, cell, true);
    else sound(g, bySize(PLACE_SOUNDS, sizeOf(g->kind[cell])), cell % g->w, cell / g->w);
    compactPending(g);
    g->pathDirty = true;
}

static void tickBuilding(Game *g) {
    g->building = -1;
    if (g->drone.respawn) return;
    for (int i = 0; i < g->pendingCount; i++) {
        int cell = g->pending[i];
        if (!g->todo[cell]) continue;
        if (hypotf(cell % g->w + 0.5f - g->drone.x, cell / g->w + 0.5f - g->drone.y) > BUILD_RANGE) continue;
        g->building = cell;
        if (--g->todo[cell] == 0) finishBuilding(g, cell);
        return;
    }
}

bool gameBuild(Game *g, int tool, int x, int y, int dir) {
    // building a conduit on a conduit turns it, as for conveyors
    if ((isPipeTool(tool) || isPayTool(tool)) && inside(g, x, y) && g->kind[y * g->w + x] == tool + 1) {
        g->defenses[g->index[y * g->w + x]].from = dir;
        return true;
    }
    // building a conveyor on a conveyor turns it, for free
    if (isBeltTool(tool) && inside(g, x, y) && g->kind[y * g->w + x] == tool + 1) {
        g->conveyors[g->index[y * g->w + x]].dir = dir;
        return true;
    }
    if (gameDirected(tool) && inside(g, x, y) && g->kind[y * g->w + x] == tool + 1) {      // turned in place
        Defense *d = &g->defenses[g->index[y * g->w + x]];
        if (!gameFaces(g, tool, d->x, d->y, dir)) return false;
        d->from = dir;
        return true;
    }
    if (!gameCanBuild(g, tool, x, y) || !gameFaces(g, tool, x, y, dir)) return false;
    for (int i = 1; i < ITEM_COUNT; i++) {
        int rest = BLOCKS[tool].cost[i] - g->inventory[i];
        if (rest > 0) { g->stock[i] -= rest; g->taken[i] += rest; g->inventory[i] += rest; }
        g->inventory[i] -= BLOCKS[tool].cost[i];
    }
    if (coreLevelOf(tool)) {
        g->coreLevel = coreLevelOf(tool);
        g->coreSize = gameSize(tool); g->coreLeft = x; g->coreTop = y - g->coreSize + 1;
        g->pathDirty = g->allyDirty = true;
        g->coreHealth = gameCoreMax(g);
        sound(g, SND_UNIT_CREATE, g->coreX, g->coreY);
        return true;
    }
    g->pathDirty = true;
    if (isBeltTool(tool)) {
        g->conveyors[g->conveyorCount] = (Conveyor){.x = x, .y = y, .dir = dir};
        occupy(g, x, y, tool + 1, g->conveyorCount++);
    } else if (isDrillTool(tool)) {
        Drill d = {.x = x, .y = y, .tool = tool};
        d.item = drillOre(g, x, y, tool, &d.ores);
        g->drills[g->drillCount] = d;
        occupy(g, x, y, tool + 1, g->drillCount++);
    } else {
        g->defenses[g->defenseCount] = (Defense){.x = x, .y = y, .angle = -1.5708f};
        if (isPipeTool(tool) || isPayTool(tool) || gameDirected(tool)) g->defenses[g->defenseCount].from = dir;
        if (tool == TOOL_REACTOR || tool == TOOL_IMPACT) g->defenses[g->defenseCount].angle = 0;
        if (tool == TOOL_KILN || tool == TOOL_SMELTER || isFactory(tool + 1) || isCrafter(tool + 1)) g->defenses[g->defenseCount].angle = 0;
        if ((tool >= TOOL_ADVPAD && tool <= TOOL_MASSDRIVER) || tool == TOOL_BORE || tool == TOOL_CRUSHER || tool == TOOL_IMPACTDRILL
            || tool == TOOL_LBORE || tool == TOOL_LCRUSHER || tool == TOOL_ERUPTION)
            g->defenses[g->defenseCount].angle = 0;
        occupy(g, x, y, tool + 1, g->defenseCount++);
        if (tool == TOOL_MASSDRIVER || tool == TOOL_PAYDRIVER || tool == TOOL_LPAYDRIVER) linkDriver(g, y * g->w + x);
        if (isBridge(tool + 1)) {                              // led from the bridge placed before
            if (g->lastBridge) linkBridge(g, g->lastBridge - 1, y * g->w + x);
            g->lastBridge = y * g->w + x + 1;
        }
    }
    queueBuild(g, y * g->w + x, tool);
    if (!g->todo[y * g->w + x]) sound(g, bySize(PLACE_SOUNDS, sizeOf(tool + 1)), x, y);
    return true;
}

static void refundHalf(Game *g, int tool) {
    for (int i = 1; i < ITEM_COUNT; i++) {
        g->refund[i] += BLOCKS[tool].cost[i] * 0.5f;          // Mindustry gives half back
        int whole = (int)g->refund[i];
        g->refund[i] -= whole;
        g->inventory[i] += whole;
    }
}

static int anchor(const Game *g, int cell) {
    int kind = g->kind[cell], i = g->index[cell];
    if (kind == CELL_EMPTY || sizeOf(kind) == 1) return cell;
    if (isDrill(kind)) return g->drills[i].y * g->w + g->drills[i].x;
    return g->defenses[i].y * g->w + g->defenses[i].x;
}

static void erase(Game *g, int cell, bool refund) {
    layoutClock++;
    int kind = g->kind[cell], i = g->index[cell];
    if (kind == CELL_EMPTY) return;
    int at = anchor(g, cell), x = at % g->w, y = at / g->w, size = sizeOf(kind);
    bool unfinished = g->todo[at] != 0 && !g->removing[at];
    sound(g, bySize(refund ? BREAK_SOUNDS : BLAST_SOUNDS, size), x, y);
    g->damage[at] = 0;
    g->liquid[at] = 0;
    g->fluid[at] = FLUID_NONE;
    g->boost[at] = 0;
    g->todo[at] = 0;
    g->removing[at] = 0;
    logicForget(g, at);
    if (refund && unfinished) {                              // never built: everything back
        for (int k = 1; k < ITEM_COUNT; k++) g->inventory[k] += BLOCKS[toolOf(kind)].cost[k];
    } else if (refund) refundHalf(g, toolOf(kind));
    g->pathDirty = true;
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++) g->kind[(y + dy) * g->w + x + dx] = CELL_EMPTY;
    if (isBelt(kind)) {                                      // the last entry takes the free slot
        g->conveyors[i] = g->conveyors[--g->conveyorCount];
        if (i < g->conveyorCount) {
            const Conveyor *m = &g->conveyors[i];
            occupy(g, m->x, m->y, g->kind[m->y * g->w + m->x], i);
        }
    } else if (isDrill(kind)) {
        g->drills[i] = g->drills[--g->drillCount];
        if (i < g->drillCount) occupy(g, g->drills[i].x, g->drills[i].y, g->drills[i].tool + 1, i);
    } else {
        g->defenses[i] = g->defenses[--g->defenseCount];
        if (i < g->defenseCount) {
            const Defense *m = &g->defenses[i];
            occupy(g, m->x, m->y, g->kind[m->y * g->w + m->x], i);
        }
    }
}

void gameRemove(Game *g, int x, int y) {
    if (!inside(g, x, y) || g->state != STATE_PLAYING) return;
    int cell = y * g->w + x;
    if (g->kind[cell] == CELL_EMPTY) return;
    int at = anchor(g, cell);
    // cancelling a block that was never finished is immediate
    if (!g->timed || (g->todo[at] && !g->removing[at])) erase(g, cell, true);
    else if (!g->removing[at]) queueWork(g, at, BLOCKS[toolOf(g->kind[cell])].buildTicks, true);
}

void gameStroke(Game *g, int tool, bool erase, int *dir, int x, int y, int toX, int toY) {
    while (x != toX || y != toY) {
        int mx = x != toX ? (toX > x ? 1 : -1) : 0;
        int my = mx ? 0 : (toY > y ? 1 : -1);
        int nx = x + mx, ny = y + my;
        if (erase) gameRemove(g, nx, ny);
        else if (isBeltTool(tool) || isPipeTool(tool)) {
            *dir = mx > 0 ? DIR_EAST : mx < 0 ? DIR_WEST : my > 0 ? DIR_SOUTH : DIR_NORTH;
            if (inside(g, x, y) && g->kind[y * g->w + x] == tool + 1) gameBuild(g, tool, x, y, *dir);
            if (inside(g, nx, ny) && g->kind[ny * g->w + nx] != tool + 1) {
                if (isBeltTool(tool) && isBelt(g->kind[ny * g->w + nx])) gameReplace(g, tool, nx, ny, *dir);   // upgrade
                else gameBuild(g, tool, nx, ny, *dir);
            }
        } else gameBuild(g, tool, nx, ny, *dir);
        x = nx; y = ny;
    }
}

void gameLineEnd(int x0, int y0, int *x, int *y) {
    if (abs(*x - x0) >= abs(*y - y0)) *y = y0;
    else *x = x0;
}

int gameLineDir(int x0, int y0, int x1, int y1, int dir) {
    if (x1 != x0) return x1 > x0 ? DIR_EAST : DIR_WEST;
    if (y1 != y0) return y1 > y0 ? DIR_SOUTH : DIR_NORTH;
    return dir;
}

// A dragged line of bridges: as far apart as they reach, each led to the next.
static void bridgeLine(Game *g, int tool, int dir, int x, int y, int toX, int toY) {
    if (inside(g, x, y) && g->kind[y * g->w + x] == tool + 1) {        // carry on from this one
        if (g->lastBridge) linkBridge(g, g->lastBridge - 1, y * g->w + x);
        g->lastBridge = y * g->w + x + 1;
    } else if (!gameReplace(g, tool, x, y, dir)) return;
    int sx = (toX > x) - (toX < x), sy = (toY > y) - (toY < y);
    while (x != toX || y != toY) {
        int left = abs(toX - x) + abs(toY - y), step = left < bridgeRange(tool + 1) ? left : bridgeRange(tool + 1);
        for (; step; step--) {
            int nx = x + sx * step, ny = y + sy * step;
            if (inside(g, nx, ny) && g->kind[ny * g->w + nx] == tool + 1) {
                linkBridge(g, g->lastBridge - 1, ny * g->w + nx);
                g->lastBridge = ny * g->w + nx + 1;
                break;
            }
            if (gameBuild(g, tool, nx, ny, dir)) break;
        }
        if (!step) return;
        x += sx * step; y += sy * step;
    }
}

void gameLine(Game *g, int tool, bool erase, int *dir, int x0, int y0, int x1, int y1) {
    gameLineEnd(x0, y0, &x1, &y1);
    *dir = gameLineDir(x0, y0, x1, y1, *dir);
    if (!erase && isBridge(tool + 1)) {
        bridgeLine(g, tool, *dir, x0, y0, x1, y1);
        return;
    }
    if (erase) gameRemove(g, x0, y0);
    else gameReplace(g, tool, x0, y0, *dir);
    gameStroke(g, tool, erase, dir, x0, y0, x1, y1);
}

// The cells a tool covers when placed at (x, y).
static int footprint(const Game *g, int tool, int x, int y, int *cells) {
    int size = gameSize(tool), n = 0;
    for (int dy = 1 - size; dy <= 0; dy++)
        for (int dx = 0; dx < size; dx++) {
            if (!inside(g, x + dx, y + dy)) return 0;
            cells[n++] = (y + dy) * g->w + x + dx;
        }
    return n;
}

bool gameCanReplace(const Game *g, int tool, int x, int y) {
    int cells[25], n = footprint(g, tool, x, y, cells), taken = 0, amount;
    bool drill = isDrillTool(tool);
    if (!n || g->state != STATE_PLAYING || !bitHas(&g->unlocked, tool)) return false;
    for (int i = 0; i < n; i++) {
        if (tool == TOOL_NAVAL ? !SAILABLE(g->tiles[cells[i]]) : onWater(tool) ? !(g->tiles[cells[i]] & 0x40) : (g->tiles[cells[i]] & 0x80)) return false;
        if (g->foeAt[cells[i]]) return false;
        int kind = g->kind[cells[i]];
        if (kind == CELL_EMPTY) continue;
        taken++;
        // starting a belt or a pipe must not destroy anything that took some work
        if ((isBeltTool(tool) || isPipeTool(tool)) && !isBelt(kind) && !isConduit(kind)
            && !isRouter(kind) && kind != CELL_JUNCTION && kind != CELL_WALL && kind != CELL_BIGWALL
            && kind != CELL_LROUTER && kind != CELL_ERLROUTER && !isLiquidJunction(kind) && !isSorter(kind) && !isBridge(kind)
            && kind != CELL_OVERFLOW && kind != CELL_UNDERFLOW && kind != CELL_DOVERFLOW && kind != CELL_DUNDERFLOW) return false;
        // the same block in the same place: nothing to do
        if (kind == tool + 1 && anchor(g, cells[i]) == y * g->w + x) return false;
    }
    if (drill && drillOre(g, x, y, tool, &amount) == ITEM_NONE) return false;
    return taken && gameAffordable(g->inventory, tool);
}

bool gameReplace(Game *g, int tool, int x, int y, int dir) {
    if (gameCanReplace(g, tool, x, y)) {
        int cells[25], n = footprint(g, tool, x, y, cells);
        for (int i = 0; i < n; i++) erase(g, cells[i], true);
    }
    return gameBuild(g, tool, x, y, dir);
}

bool researchOpen(const Progress *p, int tool) {
    int parent = RESEARCH[tool].parent, sector = RESEARCH[tool].sector;
    return (parent < 0 || bitHas(&p->researched, parent)) && (sector < 0 || bitHas(&p->captured, sector));
}

bool researchSpend(Progress *p, int tool, int *inventory) {
    if (bitHas(&p->researched, tool) || !researchOpen(p, tool)) return false;
    bool paid = false, done = true;
    for (int i = 1; i < ITEM_COUNT; i++) {
        int need = RESEARCH[tool].cost[i] - p->paid[tool][i];
        int give = inventory[i] < need ? inventory[i] : need;
        if (give > 0) { inventory[i] -= give; p->paid[tool][i] += give; paid = true; }
        if (p->paid[tool][i] < RESEARCH[tool].cost[i]) done = false;
    }
    if (done) bitSet(&p->researched, tool);
    return paid;
}

bool sectorUnlocked(const Progress *p, int sector) {
    const Sector *s = &SECTORS[sector];
    for (int i = 0; i < TOOL_WORDS; i++) if (s->blocks.word[i] & ~p->researched.word[i]) return false;
    for (int i = 0; i < TOOL_WORDS; i++) if (s->after.word[i] & ~p->captured.word[i]) return false;
    return true;
}

// Erekir starts with what its first sector needs.
void gameStartResearch(Progress *p) {
    static const int START[] = {TOOL_DUCT, TOOL_DROUTER, TOOL_DBRIDGE, TOOL_BORE, TOOL_CRUSHER, TOOL_CONDENSER, TOOL_BEAMNODE,
                                TOOL_BEWALL, TOOL_BREACH, TOOL_ARCFURNACE, TOOL_TANKFAB};
    for (int i = 0; i < (int)(sizeof START / sizeof *START); i++) bitSet(&p->researched, START[i]);
}

// Each planet has its own blocks.
Bits gameSectorBlocks(const Progress *p, int sector) {
    static Progress with;
    with.researched = p->researched;
    gameStartResearch(&with);
    Bits b = with.researched;
    bool erekir = SECTORS[sector].planet == 1;
    for (int t = 0; t < TOOL_COUNT; t++)
        if ((t >= TOOL_DUCT) != erekir) b.word[t / 32] &= ~(1u << (t % 32));
    return b;
}

int progressTurn(Progress *p, const Bits *eligible, const Bits *near, uint32_t roll) {
    int found = -1;
    for (int i = 0; i < SECTOR_COUNT; i++) {
        if (!bitHas(&p->captured, i) || bitHas(&p->contested, i)) continue;
        if (p->held[i] < 0xffff) p->held[i]++;
        if (found >= 0 || !bitHas(eligible, i) || p->held[i] <= 10) continue;     // twenty quiet minutes first
        int enemies = 0;
        for (int k = 0; k < SECTOR_COUNT; k++) enemies += bitHas(&near[i], k) && !bitHas(&p->captured, k);
        roll ^= roll << 13; roll ^= roll >> 17; roll ^= roll << 5;
        // the game's odds: 1% a turn, more with several enemy sectors around
        if (enemies && roll % 1000 < (uint32_t)(8 + 3 * (enemies - 1))) found = i;
    }
    if (found >= 0) bitSet(&p->contested, found);
    return found;
}

void progressProduce(Progress *p, int running) {
    for (int s = 0; s < SECTOR_COUNT; s++) {
        if (s == running || !bitHas(&p->captured, s) || bitHas(&p->contested, s)) continue;
        int *reserve = p->reserve[SECTORS[s].planet];
        for (int i = 1; i < ITEM_COUNT; i++) {
            int total = reserve[i] + 2 * p->produce[s][i];       // a turn is two minutes
            reserve[i] = total > 200000 ? 200000 : total;
        }
    }
}

static const AmmoDef *ammoList(int kind, int *count, int *max);

static void coreAdd(Game *g, int item) {
    g->delivered[item]++;
    if (g->inventory[item] < gameCoreCapacity(g)) g->inventory[item]++;
}

static bool isShellTurret(int kind) { return kind == CELL_SWARMER || kind == CELL_CYCLONE || kind == CELL_SPECTRE; }
static const ShellDef *shellList(int kind, int *count, int *max) {
    if (kind == CELL_SWARMER) { *count = SWARMER_AMMOS; *max = SWARMER_MAX_AMMO; return SWARMER_AMMO; }
    if (kind == CELL_CYCLONE) { *count = CYCLONE_AMMOS; *max = CYCLONE_MAX_AMMO; return CYCLONE_AMMO; }
    *count = SPECTRE_AMMOS; *max = SPECTRE_MAX_AMMO;
    return SPECTRE_AMMO;
}
// One kind of shell at a time.
static bool feedShells(Defense *t, int kind, int item) {
    if (kind == CELL_FORESHADOW) {
        if (item != ITEM_SURGE || t->ammo >= FORESHADOW_MAX_AMMO) return false;
        t->ammo++;
        return true;
    }
    int count, max;
    const ShellDef *list = shellList(kind, &count, &max);
    for (int i = 0; i < count; i++) {
        if (list[i].item != item || (t->ammo && t->held[0] != item) || t->ammo + list[i].multiplier > max) continue;
        t->ammo += list[i].multiplier;
        t->held[0] = item;
        return true;
    }
    return false;
}

static float lowest(const Conveyor *c) { return c->count ? c->pos[c->count - 1] : 1.0f; }

#include "tutorial.inc"

static bool stackLoad(Game *g, Conveyor *c, int item);

// Hand an item moving in direction `dir` to the tile (x, y).
static bool offer(Game *g, int x, int y, int dir, int item) {
    if (isCore(g, x, y)) { coreAdd(g, item); note(g, GOAL_DELIVER, item); return true; }
    if (!inside(g, x, y)) return false;
    if (g->kind[y * g->w + x] != CELL_EMPTY && !gameReady(g, y * g->w + x)) return false;
    int kind = g->kind[y * g->w + x];
    if ((kind >= CELL_BRIDGE && kind <= CELL_VAULT) || kind == CELL_PHBRIDGE || kind == CELL_DBRIDGE || kind == CELL_DOVERFLOW || kind == CELL_DUNDERFLOW
        || kind == CELL_ERCONTAINER || kind == CELL_ERVAULT) return logisticsTake(g, x, y, dir, item);
    if (kind == CELL_DUO || kind == CELL_HAIL || kind == CELL_SALVO || kind == CELL_BREACH || kind == CELL_DIFFUSE
        || (erTurret(kind) && !erTurret(kind)->liquid_ammo && erTurret(kind)->ammo[0].item)) {   // one kind of shell at a time
        Defense *t = &g->defenses[g->index[y * g->w + x]];
        int count, max;
        const AmmoDef *list = ammoList(kind, &count, &max);
        int loaded = t->item ? t->item : list[0].item;
        for (int i = 0; i < count; i++) {
            if (list[i].item != item || (t->ammo && loaded != item) || t->ammo + list[i].multiplier > max) continue;
            t->ammo += list[i].multiplier;
            t->item = item;
            return true;
        }
        return false;
    }
    if (isFactory(kind)) {                                   // counted in held, up to two units' worth
        Defense *k = &g->defenses[g->index[y * g->w + x]];
        const UnitPlan *p = &PLANS[factoryPlan(g, k)];
        for (int i = 0; i < 4; i++)
            if (p->item[i] == item && k->held[item] < 2 * p->amount[i]) { k->held[item]++; return true; }
        return false;
    }
    if (kind == CELL_RIPPLE || kind == CELL_FUSE) {
        Defense *t = &g->defenses[g->index[y * g->w + x]];
        const AmmoDef *list = kind == CELL_RIPPLE ? RIPPLE_AMMO : FUSE_AMMO;
        int max = kind == CELL_RIPPLE ? RIPPLE_MAX_AMMO : FUSE_MAX_AMMO;
        for (int i = 0; i < (kind == CELL_RIPPLE ? RIPPLE_AMMOS : FUSE_AMMOS); i++) {
            if (list[i].item != item || (t->ammo && t->item != item) || t->ammo + list[i].multiplier > max) continue;
            t->ammo += list[i].multiplier;
            t->item = item;
            return true;
        }
        return false;
    }
    if (isCrafter(kind)) return recipeTakes(&g->defenses[g->index[y * g->w + x]], recipeOf(kind), item);
    if (kind >= CELL_ADVPAD && kind <= CELL_MASSDRIVER) return transferTakes(g, &g->defenses[g->index[y * g->w + x]], kind, item);
    if (kind == CELL_NEOGEN) {
        Defense *k = &g->defenses[g->index[y * g->w + x]];
        if (item != ITEM_PHASE || k->held[2] >= 10) return false;
        k->held[2]++;
        return true;
    }
    if (isPayload(kind) || kind == CELL_CARGOLOADER) return payloadAccepts(g, &g->defenses[g->index[y * g->w + x]], kind, item);
    if (kind == CELL_SLAGINCINERATOR) return g->liquid[y * g->w + x] > 0.001f;
    if (kind == CELL_INCINERATOR) return g->defenses[g->index[y * g->w + x]].item > 0;      // burns anything
    if (kind == CELL_DIFF || kind == CELL_RTG || kind == CELL_REACTOR || kind == CELL_IMPACT) {
        Defense *k = &g->defenses[g->index[y * g->w + x]];
        int most = kind == CELL_DIFF ? DIFF_ITEMS : kind == CELL_RTG ? RTG_ITEMS : kind == CELL_REACTOR ? REACTOR_ITEMS : IMPACT_ITEMS;
        bool fuel = kind == CELL_DIFF ? item == ITEM_PYRATITE : kind == CELL_RTG ? item == ITEM_THORIUM || item == ITEM_PHASE
                  : kind == CELL_REACTOR ? item == ITEM_THORIUM : item == ITEM_BLAST;
        if (!fuel || k->ammo >= most) return false;
        k->ammo++;
        return true;
    }
    if (kind == CELL_MENDPRO || kind == CELL_OVERDRIVE || kind == CELL_DOME || kind == CELL_FORCE) {
        Defense *k = &g->defenses[g->index[y * g->w + x]];
        if ((item != ITEM_PHASE && !(kind == CELL_DOME && item == ITEM_SILICON)) || k->held[item] >= 10) return false;
        k->held[item]++;
        return true;
    }
    if (isShellTurret(kind) || kind == CELL_FORESHADOW) return feedShells(&g->defenses[g->index[y * g->w + x]], kind, item);
    if (kind == CELL_KILN || kind == CELL_SMELTER) {         // two inputs
        Defense *k = &g->defenses[g->index[y * g->w + x]];
        int first = kind == CELL_KILN ? ITEM_LEAD : ITEM_COAL;
        int *held = item == first ? &k->ammo : item == ITEM_SAND ? &k->from : NULL;
        if (!held || *held >= 10) return false;
        (*held)++;
        return true;
    }
    if (kind == CELL_STEAM) {
        Defense *s = &g->defenses[g->index[y * g->w + x]];
        if (item != ITEM_COAL || s->ammo >= 10) return false;
        s->ammo++;
        return true;
    }
    if (kind == CELL_SCATTER || kind == CELL_SCORCH || kind == CELL_PRESS || kind == CELL_GENERATOR) {
        Defense *t = &g->defenses[g->index[y * g->w + x]];
        int units = 0, max = 0;
        if (kind == CELL_SCORCH && (item == ITEM_COAL || item == ITEM_PYRATITE)) { units = item == ITEM_COAL ? SCORCH_MULTIPLIER : 6; max = SCORCH_MAX_AMMO; }
        if ((kind == CELL_PRESS || kind == CELL_GENERATOR) && item == ITEM_COAL) { units = 1; max = 10; }
        if (kind == CELL_SCATTER)
            for (int i = 0; i < 3; i++)                 // one kind of shell at a time
                if (FLAK[i].item == item && (!t->ammo || t->item == item)) { units = FLAK[i].multiplier; max = SCATTER_MAX_AMMO; }
        if (!units || t->ammo + units > max) return false;
        t->ammo += units;
        if (kind == CELL_SCATTER) t->item = item;
        return true;
    }
    if (isRouter(g->kind[y * g->w + x])) {
        Defense *r = &g->defenses[g->index[y * g->w + x]];
        if (r->item) return false;
        r->item = item;
        r->progress = 0;
        return true;
    }
    if (g->kind[y * g->w + x] == CELL_JUNCTION) {       // items keep their direction
        Defense *j = &g->defenses[g->index[y * g->w + x]];
        if (j->queued[dir] >= JUNCTION_CAPACITY) return false;
        j->wait[dir][j->queued[dir]] = JUNCTION_TIME;
        j->queue[dir][j->queued[dir]++] = item;
        return true;
    }
    if (!isBelt(g->kind[y * g->w + x])) return false;
    Conveyor *c = &g->conveyors[g->index[y * g->w + x]];
    if (g->kind[y * g->w + x] == CELL_STACK) return c->dir != (dir + 2) % 4 && stackLoad(g, c, item);
    if (c->dir == (dir + 2) % 4 || c->count >= CONVEYOR_CAPACITY) return false;   // head on or full
    bool behind = c->dir == dir;
    if (behind ? lowest(c) < ITEM_SPACE : lowest(c) <= 0.7f) return false;
    c->pos[c->count] = behind ? 0.0f : 0.5f;      // side inputs join in the middle
    c->item[c->count++] = item;
    return true;
}

static bool makesItems(int kind), makesLiquid(int kind);

// A neighbour feeds a conveyor if it is a conveyor pointing into it, or a drill.
static bool feeds(const Game *g, const Conveyor *c, int side) {
    int x = c->x + DX[side], y = c->y + DY[side];
    if (!inside(g, x, y)) return false;
    int cell = y * g->w + x;
    int kind = g->kind[cell];
    if (isDrill(kind) || kind == CELL_PRESS || kind == CELL_KILN || kind == CELL_SMELTER
        || isRouter(kind) || kind == CELL_DOVERFLOW || kind == CELL_DUNDERFLOW || kind == CELL_JUNCTION || (kind >= CELL_BRIDGE && kind <= CELL_DISTRIBUTOR)
        || kind == CELL_UNLOADER || kind == CELL_DUNLOADER || kind == CELL_UNLOADPAY || kind == CELL_DECONSTRUCTOR
        || kind == CELL_SDECONSTRUCTOR || kind == CELL_CARGOPOINT || kind == CELL_ERCONTAINER || kind == CELL_ERVAULT
        || kind == CELL_PHBRIDGE || makesItems(kind)) return true;
    return isBelt(kind) && g->conveyors[g->index[cell]].dir == (side + 2) % 4;
}

static int shapeOf(bool back, bool right, bool left, bool *flip) {
    *flip = false;
    if (back && right && left) return 3;
    if (right && left) return 4;
    if (right && back) return 2;
    if (left && back) { *flip = true; return 2; }
    if (right) { *flip = true; return 1; }
    return left ? 1 : 0;
}

// Same choice as the game's Autotiler: 0 straight, 1 corner, 2 T, 3 three ways, 4 both sides.
int gameConveyorShape(const Game *g, const Conveyor *c, bool *flip) {
    bool back = feeds(g, c, (c->dir + 2) % 4), right = feeds(g, c, (c->dir + 1) % 4),
         left = feeds(g, c, (c->dir + 3) % 4);
    return shapeOf(back, right, left, flip);
}

static bool feedsPipe(const Game *g, const Defense *d, int side) {
    int x = d->x + DX[side], y = d->y + DY[side];
    if (!inside(g, x, y)) return false;
    int cell = y * g->w + x, kind = g->kind[cell];
    // only what gives liquid bends a pipe: not every machine beside it
    if (isPump(kind) || isTank(kind) || isLiquidJunction(kind) || kind == CELL_BCONDUIT || kind == CELL_ERBCONDUIT
        || kind == CELL_PHCONDUIT || kind == CELL_PYROGEN || makesLiquid(kind)) return true;
    return isConduit(kind) && g->defenses[g->index[cell]].from == (side + 2) % 4;
}

int gameConduitShape(const Game *g, const Defense *d, bool *flip) {
    return shapeOf(feedsPipe(g, d, (d->from + 2) % 4), feedsPipe(g, d, (d->from + 1) % 4),
                   feedsPipe(g, d, (d->from + 3) % 4), flip);
}

// Plastanium conveyors carry stacks, as in the game: a tile holds one (count 1: item[0] is what,
// item[1] how many). The first tile of a line loads it, and it leaves once full; the last unloads it.
#define STACK_SIZE 10

static bool stackFed(const Game *g, const Conveyor *c) {        // whether another stack belt leads into it
    for (int side = 0; side < 4; side++) {
        int x = c->x + DX[side], y = c->y + DY[side];
        if (inside(g, x, y) && g->kind[y * g->w + x] == CELL_STACK
            && g->conveyors[g->index[y * g->w + x]].dir == (side + 2) % 4) return true;
    }
    return false;
}

static bool stackLoad(Game *g, Conveyor *c, int item) {
    if (stackFed(g, c)) return false;                        // only the start of a line takes items
    if (!c->count) {
        c->count = 1;
        c->pos[0] = 0;
        c->item[0] = item;
        c->item[1] = 1;
        return true;
    }
    if (c->item[0] != item || c->item[1] >= STACK_SIZE || c->pos[0] > 0) return false;
    c->item[1]++;
    return true;
}

static void tickStack(Game *g, Conveyor *c) {
    if (!c->count || (c->item[1] < STACK_SIZE && !stackFed(g, c))) return;          // still filling
    int cell = c->y * g->w + c->x, nx = c->x + DX[c->dir], ny = c->y + DY[c->dir];
    Conveyor *next = inside(g, nx, ny) && g->kind[ny * g->w + nx] == CELL_STACK
                   ? &g->conveyors[g->index[ny * g->w + nx]] : NULL;
    if (next && next->dir == (c->dir + 2) % 4) next = NULL;
    if (next && next->count) return;                         // the tile ahead is taken
    c->pos[0] += BLOCKS[TOOL_STACK].speed * boostOf(g, cell);
    if (c->pos[0] < 1) return;
    c->pos[0] = 1;
    if (next) {
        if (!gameReady(g, ny * g->w + nx)) return;
        next->count = 1;
        next->pos[0] = 0;
        next->item[0] = c->item[0];
        next->item[1] = c->item[1];
        c->count = 0;
        return;
    }
    for (int k = 0; k < 4; k++) {                            // the end of the line: ahead, then around
        int d = k == 0 ? c->dir : k == 1 ? (c->dir + 1) % 4 : k == 2 ? (c->dir + 3) % 4 : -1;
        while (d >= 0 && c->count && offer(g, c->x + DX[d], c->y + DY[d], d, c->item[0]))
            if (c->item[1] <= 1) c->count = 0;
            else c->item[1]--;
    }
}

static void tickConveyor(Game *g, Conveyor *c) {
    if (!gameReady(g, c->y * g->w + c->x)) return;
    if (g->kind[c->y * g->w + c->x] == CELL_STACK) { tickStack(g, c); return; }
    int nx = c->x + DX[c->dir], ny = c->y + DY[c->dir];
    float end = 1.0f;
    if (inside(g, nx, ny) && isBelt(g->kind[ny * g->w + nx]) && g->kind[ny * g->w + nx] != CELL_STACK) {
        const Conveyor *n = &g->conveyors[g->index[ny * g->w + nx]];
        float room = ITEM_SPACE - lowest(n);
        if (n->dir == c->dir && room > 0) end -= room;    // keep spacing across tiles
    }
    for (int i = 0; i < c->count; i++) {
        float limit = i == 0 ? end : c->pos[i - 1] - ITEM_SPACE;
        float to = c->pos[i] + BLOCKS[g->kind[c->y * g->w + c->x] - 1].speed * boostOf(g, c->y * g->w + c->x);
        if (to > limit) to = limit;
        if (to > c->pos[i]) c->pos[i] = to;
    }
    if (c->count && c->pos[0] >= 1.0f && offer(g, nx, ny, c->dir, c->item[0])) {
        c->count--;
        memmove(c->pos, c->pos + 1, c->count * sizeof c->pos[0]);
        memmove(c->item, c->item + 1, c->count);
    }
}

static void tickRouter(Game *g, Defense *r) {
    if (!r->item) return;
    r->progress += 1.0f / ROUTER_SPEED;
    for (int k = 0; k < 4; k++) {
        int d = (r->next + k) % 4, x = r->x + DX[d], y = r->y + DY[d];
        // as in the game, only a hand-over to another router has to wait
        if (r->progress < 1 && inside(g, x, y) && isRouter(g->kind[y * g->w + x])) continue;
        if (offer(g, x, y, d, r->item)) {
            r->item = ITEM_NONE;
            r->next = (d + 1) % 4;
            return;
        }
    }
}

static void tickJunction(Game *g, Defense *j) {
    for (int d = 0; d < 4; d++) {
        for (int i = 0; i < j->queued[d]; i++) if (j->wait[d][i]) j->wait[d][i]--;
        if (j->queued[d] && !j->wait[d][0] && offer(g, j->x + DX[d], j->y + DY[d], d, j->queue[d][0])) {
            j->queued[d]--;
            memmove(j->queue[d], j->queue[d] + 1, j->queued[d]);
            memmove(j->wait[d], j->wait[d] + 1, j->queued[d]);
        }
    }
}

// Hand one item to whatever touches a block of this size at (x, y), taking sides in turn.
static bool dump(Game *g, int x, int y, int *next, int item) {
    int cell = y * g->w + x, size = g->kind[cell] == CELL_EMPTY ? 2 : sizeOf(g->kind[cell]), sides = 4 * size;
    for (int k = 0; k < sides; k++) {
        int n = (*next + k) % sides, side = n / size, along = n % size, tx, ty, dir;
        if (side == 0) { tx = x + along; ty = y - size; dir = DIR_NORTH; }
        else if (side == 1) { tx = x + size; ty = y - size + 1 + along; dir = DIR_EAST; }
        else if (side == 2) { tx = x + size - 1 - along; ty = y + 1; dir = DIR_SOUTH; }
        else { tx = x - 1; ty = y - along; dir = DIR_WEST; }
        if (offer(g, tx, ty, dir, item)) {
            *next = (n + 1) % sides;
            return true;
        }
    }
    return false;
}

// Graphite press: coal in, graphite out. progress counts ticks, reload paces the output.
static void tickPress(Game *g, Defense *p) {
    if (p->ammo >= PRESS_COAL && p->item < 10 && (p->progress += boostOf(g, p->y * g->w + p->x)) >= PRESS_TIME) {
        p->progress = 0;
        p->ammo -= PRESS_COAL;
        p->item++;
    }
    if (++p->reload >= DUMP_TICKS) {
        p->reload = 0;
        if (p->item && dump(g, p->x, p->y, &p->next, ITEM_GRAPHITE)) p->item--;
    }
}

// Kiln and silicon smelter: two inputs and power. progress counts ticks, reload paces the output.
static void tickCrafter(Game *g, Defense *k, int kind) {
    bool kiln = kind == CELL_KILN;
    int a = kiln ? KILN_LEAD : SMELTER_COAL, b = kiln ? KILN_SAND : SMELTER_SAND;
    if (k->ammo >= a && k->from >= b && k->item < 10) {
        k->progress += k->angle * boostOf(g, k->y * g->w + k->x);   // share of the power it gets
        if (k->progress >= (kiln ? KILN_TIME : SMELTER_TIME)) {
            k->progress = 0;
            k->ammo -= a;
            k->from -= b;
            k->item++;
        }
    }
    if (++k->reload >= DUMP_TICKS) {
        k->reload = 0;
        if (k->item && dump(g, k->x, k->y, &k->next, kiln ? ITEM_METAGLASS : ITEM_SILICON)) k->item--;
    }
}

#include "liquid.inc"
#include "power.inc"
#include "combat.inc"
#include "transport.inc"
#include "fog.inc"
#include "weather.inc"
#include "schematic.inc"
#include "logic.inc"
#include "objectives.inc"
#include "scripts.inc"
#include "save.inc"

static void tickObjectives(Game *g);
static void tickScripts(Game *g);
void gameTick(Game *g) {
    if (++g->rateClock >= 3600) {                        // what reaches the core in a minute
        for (int i = 1; i < ITEM_COUNT; i++) { g->rate[i] = g->delivered[i]; g->delivered[i] = 0; }
        g->rateClock = 0;
    }
    if (g->state == STATE_PLAYING) {
        tickScripts(g);               // before the objectives: what a script sends is then counted
        tickObjectives(g);
    }
    if (g->state != STATE_PLAYING) return;
    tickBuilding(g);
    if (++g->boostClock >= 30) g->boostClock = 0;
    if (!g->boostClock) clearBoosts(g);
    for (int i = 0; i < g->drillCount; i++) {
        Drill *d = &g->drills[i];
        if (g->todo[d->y * g->w + d->x] || g->off[d->y * g->w + d->x]) continue;
        float need = (d->tool == TOOL_BLASTDRILL ? BLASTDRILL_TIME : d->tool == TOOL_LDRILL ? LDRILL_TIME : d->tool == TOOL_PDRILL ? PDRILL_TIME : DRILL_TIME)
                   + DRILL_HARDNESS_TIME * HARDNESS[d->item];
        if (d->stored < DRILL_STORAGE) {
            // water speeds a drill up
            float use = d->tool == TOOL_BLASTDRILL ? BLASTDRILL_WATER : d->tool == TOOL_LDRILL ? LDRILL_WATER : d->tool == TOOL_PDRILL ? PDRILL_WATER : DRILL_WATER, boost = 1;
            int at = d->y * g->w + d->x;
            float power = gameDrillPower(g, i);
            if (power > 0 && g->liquid[at] >= use) { g->liquid[at] -= use; boost = DRILL_BOOST; }
            d->progress += d->ores * boost * boostOf(g, at) * power;
            if (d->progress >= need) { d->progress -= need; d->stored++; }
        }
        if (++d->dump >= DUMP_TICKS) {
            d->dump = 0;
            if (d->stored && dump(g, d->x, d->y, &d->next, d->item)) d->stored--;
        }
    }
    for (int i = 0; i < g->conveyorCount; i++)
        if (!g->off[g->conveyors[i].y * g->w + g->conveyors[i].x]) tickConveyor(g, &g->conveyors[i]);
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *b = &g->defenses[i];
        if (g->todo[b->y * g->w + b->x] || g->off[b->y * g->w + b->x]) continue;
        int kind = g->kind[b->y * g->w + b->x];
        if (isRouter(kind)) tickRouter(g, b);
        else if (kind == CELL_BORE || kind == CELL_LBORE) tickBore(g, b);
        else if (kind == CELL_CRUSHER || kind == CELL_LCRUSHER) tickCrusher(g, b);
        else if (kind == CELL_IMPACTDRILL || kind == CELL_ERUPTION) tickImpact(g, b);
        else if (kind == CELL_DBRIDGE) tickBridge(g, b);
        else if (kind == CELL_JUNCTION) tickJunction(g, b);
        else if (kind == CELL_PRESS) tickPress(g, b);
        else if (kind == CELL_KILN || kind == CELL_SMELTER) tickCrafter(g, b, kind);
        else if (kind == CELL_BRIDGE || (kind == CELL_PHBRIDGE && b->item > 0)) tickBridge(g, b);
        else if (kind >= CELL_ADVPAD && kind <= CELL_MASSDRIVER) tickTransfer(g, b, kind);
        else if (isCrafter(kind)) tickRecipe(g, b, kind);
        else if (isPayload(kind)) tickPayload(g, b, kind);
        else if (kind == CELL_CARGOLOADER || kind == CELL_CARGOPOINT) tickCargo(g, b, kind);
        else if (kind >= CELL_UNITTOWER && kind <= CELL_SHOCKTOWER) tickTower(g, b, kind);
        else if (kind >= CELL_MENDPRO && kind <= CELL_REPAIRTURRET) tickDefense(g, b, kind);
        else if (kind == CELL_UNLOADER || kind == CELL_DUNLOADER) tickUnloader(g, b);
        else if (kind == CELL_SLAGINCINERATOR) g->liquid[b->y * g->w + b->x] = fmaxf(0, g->liquid[b->y * g->w + b->x] - 0.01f);
        else if (kind == CELL_DISTRIBUTOR && b->item && dump(g, b->x, b->y, &b->next, b->item)) b->item = ITEM_NONE;
    }
    tickHeat(g);
    tickLiquids(g);
    tickPower(g);
    tickWeather(g);
    tickLogic(g);
    tickCombat(g);
    tickFog(g);
}
