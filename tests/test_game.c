#include <math.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/game.h"
#include "../source/unpack.h"
#include "../source/objectives_gen.h"
#include "../source/scripts_gen.h"
static size_t loadTiles(FILE *f, uint8_t *out, size_t max) {       // unpacked size, or 0
    static uint8_t in[MAX_SIDE * MAX_SIDE];
    size_t n = fread(in, 1, sizeof in, f);
    uLongf got = max;
    return uncompress(out, &got, in, n) == Z_OK ? got : 0;
}
#define LAST_WAVE (SECTORS[g.sector].lastWave)

static Game g;
static uint8_t tiles[32 * 32];
static Bits bits(int n, ...) {
    Bits b = {{0}};
    va_list list;
    va_start(list, n);
    while (n--) bitSet(&b, va_arg(list, int));
    va_end(list);
    return b;
}
static void run(int ticks) { while (ticks--) gameTick(&g); }

static bool heard(int id) {
    for (int i = 0; i < g.heardCount; i++) if (g.heard[i].id == id) return true;
    return false;
}

static void testSounds(void) {
    static uint8_t ground[32 * 32];
    gameInit(&g, 32, 32, 16, 16, ground);
    gameSetSector(&g, 0);
    g.inventory[ITEM_COPPER] = 500;
    assert(gameBuild(&g, TOOL_WALL, 5, 5, 0));
    assert(heard(SND_BLOCK_PLACE_1) && g.heard[0].x == 5 && g.heard[0].y == 5);
    g.heardCount = 0;
    gameRemove(&g, 5, 5);
    assert(heard(SND_BLOCK_BREAK_1) && g.heardCount == 1);
    g.heardCount = 0;
    gameAddSpawn(&g, 4, 16);
    gameCallWave(&g);
    assert(heard(SND_WAVE_SPAWN) && g.heard[0].x < 0);
    for (int i = 0; i < 4000; i++) gameTick(&g);           // never emptied: it only fills up
    assert(g.heardCount <= MAX_HEARD && heard(SND_SHOOT_ALPHA) && heard(SND_UNIT_EXPLODE_1));
}

static void testRules(void);
static void testLogistics(void);
static void testWorks(void);
static void testIndustry(void);
static void testUnits(void);
static void testTransfers(void);
static void testObjectives(void);
static void testErekir(void);
static void testErekirWorks(void);
static void testPayloads(void);
static void loadMakers(int sector);
static void flat(int w, int h) {                 // an empty map with the core on the left
    static uint8_t ground[64 * 64];
    memset(ground, 0, sizeof ground);
    gameInit(&g, w, h, 4, h / 2, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 100000;
    g.waveTimer = 1 << 30;
}

static void testErekirTurrets(void);
// The enemy base lives on its belts and power lines: cut them and it stops.
static void testSupply(void) {
    flat(64, 64);
    // 0 generator, 1 power node, 2 arc turret, 3 drill, 4 belt, 5 duo
    gameAddFoe(&g, 40, 10, 1, FOE_OTHER, 100, 0);
    gameAddFoe(&g, 41, 10, 1, FOE_OTHER, 100, 0);
    gameAddFoe(&g, 45, 10, 1, FOE_TURRET, 100, 0);
    gameAddFoe(&g, 40, 20, 1, FOE_OTHER, 100, 0);
    gameAddFoe(&g, 41, 20, 1, FOE_OTHER, 100, 0);
    gameAddFoe(&g, 42, 20, 1, FOE_TURRET, 100, 0);
    static const uint8_t flags[6] = {16, 0, 1, 8, 0, 2};                  // gives current, needs it...
    static const uint16_t links[] = {0, 1, 2, 1, 2, 2, 3, 4, 0, 4, 5, 0};
    gameSetSupply(&g, flags, 6, links, 4);
    assert(!gameFoeStarved(&g, 2) && !gameFoeStarved(&g, 5));
    gameHurtFoe(&g, 0, 1e9f);                                 // the generator goes: the last building takes its slot
    for (int t = 0; t < 120; t++) gameTick(&g);
    assert(gameFoeStarved(&g, 2) == 1 && !gameFoeStarved(&g, 0));          // the arc is cut, the duo still fed
    gameHurtFoe(&g, 4, 1e9f);                                 // the belt
    for (int t = 0; t < 120; t++) gameTick(&g);
    assert(!gameFoeStarved(&g, 0));                            // what is in the magazine lasts a while
    for (int t = 0; t < 30 * 45; t++) gameTick(&g);
    assert(gameFoeStarved(&g, 0) == 2);
}

static void testAbilities(void);
static void testGround(void);
int main(void) {
    {                                       // the logic blocks are Serpulo's, though they end the list
        static Progress all;
        memset(&all.researched, 255, sizeof all.researched);
        Bits serpulo = gameSectorBlocks(&all, 0), erekir = gameSectorBlocks(&all, 98);
        for (int t = TOOL_MESSAGE; t <= TOOL_BIGDISPLAY; t++) assert(bitHas(&serpulo, t) && !bitHas(&erekir, t));
        assert(bitHas(&serpulo, TOOL_THERMAL) && bitHas(&serpulo, TOOL_DIODE) && bitHas(&erekir, TOOL_RADAR) && bitHas(&erekir, TOOL_RMESSAGE));
        assert(!bitHas(&serpulo, TOOL_RADAR) && bitHas(&erekir, TOOL_DUCT) && bitHas(&serpulo, TOOL_CONVEYOR));
    }
    for (int y = 9; y <= 10; y++) for (int x = 2; x <= 3; x++) tiles[y * 32 + x] = ITEM_COPPER;
    gameInit(&g, 32, 32, 12, 10, tiles);
    assert(g.inventory[ITEM_COPPER] == 100);
    assert(!gameCanBuild(&g, TOOL_DRILL, 6, 10));              // no ore there
    assert(gameBuild(&g, TOOL_DRILL, 2, 10, 0));
    assert(!gameCanBuild(&g, TOOL_CONVEYOR, 3, 9));            // occupied
    for (int x = 4; x <= 10; x++) assert(gameBuild(&g, TOOL_CONVEYOR, x, 10, DIR_EAST));
    assert(g.inventory[ITEM_COPPER] == 81);
    run(60 * 60);
    int mined = g.inventory[ITEM_COPPER] - 81;                 // 4 ores, 650 ticks each
    printf("copper delivered in 60 s: %d (drill makes %d)\n", mined, 3600 * 4 / 650);
    assert(mined >= 18 && mined <= 22);

    // a blocked belt fills up and the drill stops, nothing is lost
    gameRemove(&g, 10, 10);
    run(60 * 200);
    int stuck = 0;
    for (int i = 0; i < g.conveyorCount; i++) stuck += g.conveyors[i].count;
    printf("items queued on 6 blocked conveyors: %d, stored in drill: %d\n", stuck, g.drills[0].stored);
    assert(stuck >= 12 && stuck <= 18 && g.drills[0].stored == 10);

    // side feeding, refunds and index upkeep after random edits
    srand(1);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 100000;
    for (int k = 0; k < 200000; k++) {
        int x = rand() % 32, y = rand() % 32;
        if (rand() % 3) gameBuild(&g, rand() % TOOL_COUNT, x, y, rand() % 4); else gameRemove(&g, x, y);
        if (k % 100 == 0) run(20);
    }
    for (int i = 0; i < g.conveyorCount; i++) {
        Conveyor *c = &g.conveyors[i];
        assert(isBelt(g.kind[c->y * 32 + c->x]) && g.index[c->y * 32 + c->x] == i);
        assert(c->count <= CONVEYOR_CAPACITY);
    }
    // a fed turret kills the first wave; an undefended core falls
    static uint8_t open_[64 * 64];
    for (int y = 29; y <= 30; y++) for (int x = 20; x <= 21; x++) open_[y * 64 + x] = ITEM_COPPER;
    gameInit(&g, 64, 64, 12, 30, open_);
    gameSetSpawn(&g, 63, 30);
    assert(gameBuild(&g, TOOL_DRILL, 20, 30, 0));
    assert(gameBuild(&g, TOOL_DUO, 22, 30, 0));
    run(600);
    assert(g.defenses[0].ammo > 0);
    gameCallWave(&g);
    run(60 * 60);
    printf("wave 1 with a fed duo: units left %d, core %.0f\n", g.unitCount, g.coreHealth);
    assert(g.unitCount == 0 && g.coreHealth > 900);

    gameInit(&g, 64, 64, 12, 30, open_);
    gameSetSpawn(&g, 63, 30);
    while (g.wave < LAST_WAVE) gameCallWave(&g);
    printf("units after 10 waves: %d\n", g.unitCount);
    run(60 * 600);
    assert(g.state == STATE_LOST);

    // on the real Ground Zero data the spawn must be connected to the core
    FILE *f = fopen("romfs/tiles0.bin", "rb");
    static uint8_t real[256 * 256];
    assert(f && loadTiles(f, real, sizeof real) == sizeof real);
    fclose(f);
    gameInit(&g, 256, 256, 129, 200, real);
    gameSetSpawn(&g, 135, 25);
    gameCallWave(&g);
    int ticks = 0;
    while (g.coreHealth == CORE_HEALTH && ticks < 60 * 300) { gameTick(&g); ticks++; }
    printf("first dagger hurts the core after %d s\n", ticks / 60);
    assert(g.coreHealth < CORE_HEALTH);
    // corners: a belt coming from the north, turning east
    static uint8_t flat[64 * 64];
    gameInit(&g, 64, 64, 50, 50, flat);
    g.inventory[ITEM_COPPER] = 100;
    bool flip;
    gameBuild(&g, TOOL_CONVEYOR, 10, 9, DIR_SOUTH);
    gameBuild(&g, TOOL_CONVEYOR, 10, 10, DIR_EAST);
    assert(gameConveyorShape(&g, &g.conveyors[1], &flip) == 1 && !flip);
    gameBuild(&g, TOOL_CONVEYOR, 10, 11, DIR_NORTH);
    assert(gameConveyorShape(&g, &g.conveyors[1], &flip) == 4);
    gameRemove(&g, 10, 9);
    assert(gameConveyorShape(&g, &g.conveyors[g.index[10 * 64 + 10]], &flip) == 1 && flip);

    // the drone mines copper when hovering on it, and flies with the stick
    flat[50 * 64 + 54] = ITEM_COPPER;
    gameInit(&g, 64, 64, 50, 50, flat);
    g.drone.x = 54.5f; g.drone.y = 50.5f;
    run(600);
    printf("copper mined by the drone in 10 s: %d\n", g.inventory[ITEM_COPPER] - 100);
    assert(g.inventory[ITEM_COPPER] >= 155);
    g.inputX = -1;
    run(60);
    assert(g.drone.x < 40);
    // a router shares copper between two turrets; a junction lets two belts cross
    static uint8_t ground[64 * 64];
    gameInit(&g, 64, 64, 30, 10, ground);
    g.inventory[ITEM_COPPER] = 500;
    gameBuild(&g, TOOL_CONVEYOR, 10, 20, DIR_EAST);
    gameBuild(&g, TOOL_ROUTER, 11, 20, 0);
    gameBuild(&g, TOOL_DUO, 11, 19, 0);
    gameBuild(&g, TOOL_DUO, 11, 21, 0);
    for (int k = 0; k < 10; k++) { g.conveyors[0].count = 1; g.conveyors[0].pos[0] = 1; g.conveyors[0].item[0] = ITEM_COPPER; run(10); }
    int left = g.defenses[g.index[19 * 64 + 11]].ammo, right = g.defenses[g.index[21 * 64 + 11]].ammo;
    printf("router feeding two duos: %d and %d ammo\n", left, right);
    assert(left == 10 && right == 10);

    gameInit(&g, 64, 64, 30, 10, ground);
    g.inventory[ITEM_COPPER] = 500;
    gameBuild(&g, TOOL_CONVEYOR, 19, 40, DIR_EAST);
    gameBuild(&g, TOOL_JUNCTION, 20, 40, 0);
    gameBuild(&g, TOOL_CONVEYOR, 21, 40, DIR_EAST);
    gameBuild(&g, TOOL_CONVEYOR, 20, 39, DIR_SOUTH);
    gameBuild(&g, TOOL_CONVEYOR, 20, 41, DIR_SOUTH);
    Conveyor *west = &g.conveyors[0], *north = &g.conveyors[2];
    west->count = north->count = 1; west->pos[0] = north->pos[0] = 1;
    west->item[0] = ITEM_COPPER; north->item[0] = ITEM_LEAD;
    run(60);
    Conveyor *east = &g.conveyors[1], *south = &g.conveyors[3];
    assert(east->count == 1 && east->item[0] == ITEM_COPPER && south->count == 1 && south->item[0] == ITEM_LEAD);
    // a stylus stroke going right then down lays a belt with a corner
    gameInit(&g, 64, 64, 50, 50, ground);
    int d = DIR_EAST;
    gameBuild(&g, TOOL_CONVEYOR, 5, 5, d);
    gameStroke(&g, TOOL_CONVEYOR, false, &d, 5, 5, 8, 5);
    gameStroke(&g, TOOL_CONVEYOR, false, &d, 8, 5, 8, 8);
    assert(g.conveyorCount == 7 && d == DIR_SOUTH);
    assert(g.conveyors[g.index[5 * 64 + 8]].dir == DIR_SOUTH && g.conveyors[g.index[5 * 64 + 7]].dir == DIR_EAST);
    bool turned;
    assert(gameConveyorShape(&g, &g.conveyors[g.index[5 * 64 + 8]], &turned) == 1);
    gameStroke(&g, TOOL_CONVEYOR, true, &d, 8, 8, 8, 5);
    assert(g.conveyorCount == 4);
    // a duo must hit a stopped enemy that is not in line with its heading
    gameInit(&g, 64, 64, 10, 30, ground);
    g.inventory[ITEM_COPPER] = 100;
    gameBuild(&g, TOOL_DUO, 12, 20, 0);
    g.defenses[0].ammo = 30;
    g.drone.respawn = 100000;
    g.units[0] = (Unit){.type = UNIT_DAGGER, .hp = 150, .x = 12.6f, .y = 30.5f, .angle = 3.14159f};
    g.unitCount = 1;
    run(700);
    assert(g.unitCount == 0);

    // tapping another block replaces the one below
    gameInit(&g, 64, 64, 50, 50, ground);
    g.inventory[ITEM_COPPER] = 100;
    gameBuild(&g, TOOL_WALL, 5, 5, 0);
    assert(!gameBuild(&g, TOOL_DUO, 5, 5, 0));
    assert(gameReplace(&g, TOOL_DUO, 5, 5, 0) && g.kind[5 * 64 + 5] == CELL_DUO && g.defenseCount == 1);
    assert(!gameReplace(&g, TOOL_CONVEYOR, 5, 5, 0) && g.kind[5 * 64 + 5] == CELL_DUO);
    gameBuild(&g, TOOL_CONVEYOR, 7, 7, DIR_EAST);
    assert(gameReplace(&g, TOOL_JUNCTION, 7, 7, 0) && g.kind[7 * 64 + 7] == CELL_JUNCTION && !g.conveyorCount);
    int before = g.inventory[ITEM_COPPER];
    assert(!gameReplace(&g, TOOL_JUNCTION, 7, 7, 0) && g.inventory[ITEM_COPPER] == before);
    // Frozen Forest: three spawns, 15 waves, every unit type placed
    gameInit(&g, 64, 64, 30, 50, ground);
    gameSetSector(&g, 1);
    gameAddSpawn(&g, 5, 5); gameAddSpawn(&g, 30, 5); gameAddSpawn(&g, 55, 5);
    assert(LAST_WAVE == 15 && g.waveTimer == SECTORS[1].firstWaveTicks);
    gameCallWave(&g);
    assert(g.unitCount == 3);                      // one dagger per spawn
    while (g.wave < 5) gameCallWave(&g);
    int crawlers = 0;
    for (int k = 0; k < g.unitCount; k++) crawlers += g.units[k].type == UNIT_CRAWLER;
    printf("Frozen Forest after 5 waves: %d units, %d crawlers\n", g.unitCount, crawlers);
    assert(crawlers == 6);
    run(60 * 600);
    assert(g.state == STATE_LOST);

    // save, then load into a fresh game: same buildings, same resources, and it keeps running
    gameInit(&g, 64, 64, 30, 50, ground);
    gameSetSector(&g, 1);
    gameSetSpawn(&g, 63, 0);
    g.inventory[ITEM_COPPER] = 500;
    gameBuild(&g, TOOL_WALL, 5, 40, 0);
    gameBuild(&g, TOOL_DUO, 6, 40, 0);
    gameBuild(&g, TOOL_CONVEYOR, 7, 40, DIR_WEST);
    gameBuild(&g, TOOL_JUNCTION, 8, 40, 0);
    g.damage[40 * 64 + 5] = 100;
    run(100);
    static Game copy;
    FILE *save = tmpfile();
    assert(save && gameSave(&g, save));
    rewind(save);
    gameInit(&copy, 64, 64, 30, 50, ground);
    gameSetSector(&copy, 1);
    gameSetSpawn(&copy, 63, 0);
    assert(gameLoad(&copy, save));
    assert(!memcmp(copy.kind, g.kind, sizeof g.kind) && !memcmp(copy.damage, g.damage, sizeof g.damage));
    assert(copy.waveTimer == g.waveTimer && copy.inventory[ITEM_COPPER] == g.inventory[ITEM_COPPER]);
    assert(copy.defenses[copy.index[40 * 64 + 6]].ammo == g.defenses[g.index[40 * 64 + 6]].ammo);
    for (int k = 0; k < 600; k++) gameTick(&copy);
    rewind(save);
    gameInit(&copy, 64, 64, 30, 50, ground);       // wrong sector: refused
    assert(!gameLoad(&copy, save));
    fclose(save);
    // construction takes the game's time, one block after the other, and only near the drone
    gameInit(&g, 64, 64, 50, 50, ground);
    g.timed = true;
    g.inventory[ITEM_COPPER] = 200;
    g.drone.x = 10; g.drone.y = 10;
    gameBuild(&g, TOOL_WALL, 10, 12, 0);
    gameBuild(&g, TOOL_DUO, 11, 12, 0);
    assert(!gameReady(&g, 12 * 64 + 10) && !gameReady(&g, 12 * 64 + 11));
    run(BLOCKS[TOOL_WALL].buildTicks);
    assert(gameReady(&g, 12 * 64 + 10) && !gameReady(&g, 12 * 64 + 11));
    run(BLOCKS[TOOL_DUO].buildTicks);
    assert(gameReady(&g, 12 * 64 + 11) && g.pendingCount == 0);
    gameBuild(&g, TOOL_WALL, 60, 60, 0);                  // out of reach
    run(600);
    assert(!gameReady(&g, 60 * 64 + 60));
    int copper = g.inventory[ITEM_COPPER];
    gameRemove(&g, 60, 60);                                // cancelling gives everything back
    assert(g.inventory[ITEM_COPPER] == copper + BLOCKS[TOOL_WALL].cost[ITEM_COPPER]);
    printf("build ticks: conveyor %d, duo %d, wall %d\n", BLOCKS[0].buildTicks, BLOCKS[2].buildTicks,
           BLOCKS[3].buildTicks);
    // demolition takes the same time; the block stops working at once and then refunds half
    gameInit(&g, 64, 64, 50, 50, ground);
    g.timed = true;
    g.inventory[ITEM_COPPER] = 100;
    g.drone.x = 10; g.drone.y = 10;
    gameBuild(&g, TOOL_DUO, 10, 12, 0);
    run(100);
    int have = g.inventory[ITEM_COPPER];
    gameRemove(&g, 10, 12);
    assert(g.kind[12 * 64 + 10] == CELL_DUO && !gameReady(&g, 12 * 64 + 10));
    run(BLOCKS[TOOL_DUO].buildTicks - 1);
    assert(g.kind[12 * 64 + 10] == CELL_DUO && g.inventory[ITEM_COPPER] == have);
    run(1);
    assert(g.kind[12 * 64 + 10] == CELL_EMPTY && g.inventory[ITEM_COPPER] == have + 17 && !g.pendingCount);
    // research follows the tree, takes partial payments and gates Frozen Forest
    Progress p = {0};
    int bag[ITEM_COUNT] = {0, 30};
    assert(!researchOpen(&p, TOOL_ROUTER) && !researchSpend(&p, TOOL_JUNCTION, bag));
    assert(researchSpend(&p, TOOL_CONVEYOR, bag) && bag[ITEM_COPPER] == 25 && bitHas(&p.researched, 0));
    assert(researchSpend(&p, TOOL_JUNCTION, bag) && bag[ITEM_COPPER] == 0 && p.paid[TOOL_JUNCTION][ITEM_COPPER] == 25);
    bag[ITEM_COPPER] = 200;
    assert(researchSpend(&p, TOOL_JUNCTION, bag) && bag[ITEM_COPPER] == 125);
    assert(researchSpend(&p, TOOL_ROUTER, bag) && !sectorUnlocked(&p, 1));
    p.captured.word[0] = 1;
    assert(sectorUnlocked(&p, 1));
    gameInit(&g, 64, 64, 50, 50, ground);
    g.unlocked = bits(1, TOOL_CONVEYOR);
    assert(!gameBuild(&g, TOOL_DUO, 5, 5, 0) && gameBuild(&g, TOOL_CONVEYOR, 5, 5, 0));
    assert(!gameReplace(&g, TOOL_WALL, 5, 5, 0) && g.kind[5 * 64 + 5] == CELL_CONVEYOR);
    // mining follows the drone while it moves, stops in build mode and out of range
    static uint8_t ore[64 * 64];
    memset(ore, 0, sizeof ore);
    ore[20 * 64 + 20] = ITEM_COPPER;
    gameInit(&g, 64, 64, 22, 22, ore);
    g.drone.x = 20.5f; g.drone.y = 20.5f;
    int start = g.inventory[ITEM_COPPER];
    g.mineOff = true;
    run(120);
    assert(g.inventory[ITEM_COPPER] == start && g.drone.mineCell == -1);
    g.mineOff = false;
    run(60);
    g.inputX = 1;
    run(10);
    assert(g.drone.x > 21.5f && g.drone.mineCell == 20 * 64 + 20 && g.inventory[ITEM_COPPER] > start);
    run(60);
    assert(g.drone.mineCell == -1);
    // large blocks: all four tiles, refunds in every resource, anchors kept after removals
    gameInit(&g, 64, 64, 50, 50, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 1000;
    assert(gameBuild(&g, TOOL_BIGWALL, 10, 11, 0) && gameBuild(&g, TOOL_SCATTER, 14, 11, 0));
    assert(g.inventory[ITEM_COPPER] == 1000 - 24 - 85 && g.inventory[ITEM_LEAD] == 955);
    assert(g.kind[10 * 64 + 11] == CELL_BIGWALL && g.kind[11 * 64 + 15] == CELL_SCATTER);
    gameRemove(&g, 11, 10);
    assert(g.kind[11 * 64 + 10] == CELL_EMPTY && g.defenseCount == 1 && g.index[10 * 64 + 15] == 0);
    gameRemove(&g, 15, 10);
    assert(g.defenseCount == 0 && g.kind[11 * 64 + 14] == CELL_EMPTY && g.inventory[ITEM_LEAD] == 977);

    // a drill on coal feeds a press, and the press sends graphite to the core
    static uint8_t coal[64 * 64];
    memset(coal, 0, sizeof coal);
    for (int y = 29; y <= 30; y++) for (int x = 20; x <= 21; x++) coal[y * 64 + x] = ITEM_COAL;
    gameInit(&g, 64, 64, 27, 30, coal);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 200;
    g.inventory[ITEM_GRAPHITE] = 10;
    assert(gameBuild(&g, TOOL_PDRILL, 20, 30, 0) && g.inventory[ITEM_GRAPHITE] == 0);
    assert(gameBuild(&g, TOOL_PRESS, 22, 30, 0));
    for (int x = 24; x <= 25; x++) assert(gameBuild(&g, TOOL_CONVEYOR, x, 30, DIR_EAST));
    run(60 * 60);
    printf("graphite made from coal in 60 s: %d\n", g.inventory[ITEM_GRAPHITE]);
    assert(g.inventory[ITEM_GRAPHITE] >= 10);

    // scatter shoots aircraft only, scorch ground units only
    for (int turret = TOOL_SCATTER; turret <= TOOL_SCORCH; turret++)
        for (int unit = UNIT_DAGGER; unit <= UNIT_FLARE; unit += UNIT_FLARE - UNIT_DAGGER) {
            gameInit(&g, 64, 64, 60, 60, ground);
            for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 500;
            gameBuild(&g, turret, 10, 11, 0);
            g.defenses[0].ammo = 30;
            g.defenses[0].item = ITEM_LEAD;
            g.drone.x = g.drone.y = 62;
            for (int k = 0; k < 120; k++) {
                if (!k) g.units[g.unitCount++] = (Unit){.type = unit, .hp = 1000, .x = 15, .y = 11, .reload = 10000};
                g.units[0].x = 15; g.units[0].y = 11;
                gameTick(&g);
            }
            bool hit = g.units[0].hp < 1000, should = (turret == TOOL_SCATTER) == (unit == UNIT_FLARE);
            printf("%s on a %s: %.0f damage\n", BLOCKS[turret].name, unit == UNIT_FLARE ? "flare" : "dagger",
                   1000 - g.units[0].hp);
            assert(hit == should);
        }

    // research needs every resource, and the sector when the game asks for it
    Progress r = {0};
    int stock[ITEM_COUNT] = {0, 5000, 5000, 0, 0, 0, 5000, 5000, 5000, 5000, 5000};
    assert(researchSpend(&r, TOOL_DUO, stock) && researchSpend(&r, TOOL_SCATTER, stock));
    assert(bitHas(&r.researched, TOOL_SCATTER) && stock[ITEM_LEAD] == 4930);
    assert(researchSpend(&r, TOOL_DRILL, stock) && researchSpend(&r, TOOL_PRESS, stock));
    assert(!researchOpen(&r, TOOL_PDRILL));
    r.captured.word[0] = 2;
    assert(researchOpen(&r, TOOL_PDRILL));

    // progress survives a round trip, and the previous layout is still understood
    FILE *pf = tmpfile();
    Progress back;
    assert(progressWrite(&r, pf));
    rewind(pf);
    assert(progressRead(&back, pf) && !memcmp(&back, &r, sizeof r));
    fclose(pf);
    struct { uint32_t captured, researched; int reserve[6], paid[6]; } old = {1, 5, {0, 70, 8}, {5, 0, 50}};
    pf = tmpfile();
    fwrite(&old, sizeof old, 1, pf);
    rewind(pf);
    assert(progressRead(&back, pf) && back.captured.word[0] == 1 && back.researched.word[0] == 5);
    assert(back.reserve[0][ITEM_COPPER] == 70 && back.reserve[0][ITEM_LEAD] == 8 && back.paid[2][ITEM_COPPER] == 50);
    fclose(pf);
    // a generator fed with coal powers a mender through a node; without power nothing heals
    gameInit(&g, 64, 64, 50, 50, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 500;
    g.drone.x = g.drone.y = 62;
    gameBuild(&g, TOOL_GENERATOR, 10, 10, 0);
    gameBuild(&g, TOOL_NODE, 14, 10, 0);
    gameBuild(&g, TOOL_MENDER, 19, 10, 0);
    gameBuild(&g, TOOL_WALL, 20, 10, 0);
    g.damage[10 * 64 + 20] = 100;
    run(MENDER_RELOAD * 2);
    assert(g.damage[10 * 64 + 20] == 100);
    g.defenses[0].ammo = 10;
    run(MENDER_RELOAD + 5);
    printf("wall damage after one powered mender cycle: %.1f\n", g.damage[10 * 64 + 20]);
    assert(g.damage[10 * 64 + 20] < 100 - 12 && g.defenses[0].ammo < 10);

    // sectors unlock in order, with their research
    Progress u = {0};
    assert(sectorUnlocked(&u, 0) && !sectorUnlocked(&u, 1) && !sectorUnlocked(&u, 2) && !sectorUnlocked(&u, 3));
    u.captured.word[0] = 3;
    u.researched = bits(2, TOOL_MENDER, TOOL_GENERATOR);
    assert(sectorUnlocked(&u, 2) && !sectorUnlocked(&u, 3));
    u.captured.word[0] = 7;
    bitSet(&u.researched, TOOL_NODE); bitSet(&u.researched, TOOL_SCATTER); bitSet(&u.researched, TOOL_PRESS);
    bitSet(&u.researched, TOOL_STEAM); bitSet(&u.researched, TOOL_FACTORY);
    assert(sectorUnlocked(&u, 3));

    // the previous progress file (11 blocks) is still read
    uint32_t v2[1 + 2 + 7 + 11 * 7] = {0x3250444du, 3, 5};
    v2[3 + 1] = 90;
    v2[3 + 7 + 7 * 2 + 1] = 50;
    FILE *old2 = tmpfile();
    fwrite(v2, sizeof v2, 1, old2);
    rewind(old2);
    assert(progressRead(&back, old2) && back.captured.word[0] == 3 && back.researched.word[0] == 5);
    assert(back.reserve[0][ITEM_COPPER] == 90 && back.paid[TOOL_DUO][ITEM_COPPER] == 50);
    fclose(old2);

    // on every map, each spawn can walk to the core
    for (int s = 0; s < SECTOR_COUNT; s++) {
        char path[64];
        snprintf(path, sizeof path, "romfs/map%d.bin", s);
        FILE *mf = fopen(path, "rb");
        uint16_t head[5], spawn[32][2];
        assert(mf && fread(head, 2, 5, mf) == 5 && fread(spawn, sizeof spawn, 1, mf) == 1);
        fclose(mf);
        snprintf(path, sizeof path, "romfs/tiles%d.bin", s);
        FILE *tf = fopen(path, "rb");
        static uint8_t data[MAX_SIDE * MAX_SIDE];
        assert(tf && loadTiles(tf, data, (size_t)head[0] * head[1]) == (size_t)head[0] * head[1]);
        fclose(tf);
        gameInit(&g, head[0], head[1], head[2], head[3], data);
        gameSetSector(&g, s);
        for (int k = 0; k < head[4]; k++) gameAddSpawn(&g, spawn[k][0], spawn[k][1]);
        gameCallWave(&g);
        for (int k = 0; k < 40; k++) gameTick(&g);
        for (int k = 0; k < head[4]; k++) {
            int cell = spawn[k][1] * head[0] + spawn[k][0];
            printf("%s spawn %d: path cost %u\n", SECTORS[s].name, k, g.dist[cell]);
            fflush(stdout);
            assert(g.dist[cell] != NO_PATH || (data[cell] & 0x80) || SECTORS[s].attack || s == 7
                   || !strcmp(SECTORS[s].name, "Ravine"));      // its far spawns only send what flies
        }
    }
    // a pump on water fills conduits, which feed a junction, a router, a drill and a turret
    static uint8_t pond[64 * 64];
    memset(pond, 0, sizeof pond);
    pond[10 * 64 + 10] = 0x40 | 0x80;                     // deep water: only a pump goes there
    for (int y = 11; y <= 12; y++) for (int x = 16; x <= 17; x++) pond[y * 64 + x] = ITEM_COPPER;
    gameInit(&g, 64, 64, 50, 50, pond);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 500;
    g.drone.x = g.drone.y = 62;
    assert(!gameCanBuild(&g, TOOL_PUMP, 9, 10) && !gameCanBuild(&g, TOOL_WALL, 10, 10));
    assert(gameBuild(&g, TOOL_PUMP, 10, 10, 0));
    gameBuild(&g, TOOL_CONDUIT, 11, 10, DIR_EAST);
    gameBuild(&g, TOOL_LJUNCTION, 12, 10, 0);
    gameBuild(&g, TOOL_CONDUIT, 13, 10, DIR_EAST);
    gameBuild(&g, TOOL_LROUTER, 14, 10, 0);
    gameBuild(&g, TOOL_DUO, 14, 9, 0);
    gameBuild(&g, TOOL_CONDUIT, 15, 10, DIR_EAST);
    gameBuild(&g, TOOL_CONDUIT, 16, 10, DIR_SOUTH);
    assert(gameBuild(&g, TOOL_DRILL, 16, 12, 0));
    run(60 * 60);
    printf("water after 60 s: router %.0f, duo %.0f, drill %.1f\n", g.liquid[10 * 64 + 14], g.liquid[9 * 64 + 14],
           g.liquid[12 * 64 + 16]);
    assert(g.liquid[9 * 64 + 14] > 1 && g.drills[0].stored == 10);

    // sand and lead become metaglass, coal and sand silicon, only with power
    gameInit(&g, 64, 64, 50, 50, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 500;
    g.drone.x = g.drone.y = 62;
    gameBuild(&g, TOOL_KILN, 10, 11, 0);
    gameBuild(&g, TOOL_SMELTER, 14, 11, 0);
    g.defenses[0].ammo = 5; g.defenses[0].from = 5;
    g.defenses[1].ammo = 5; g.defenses[1].from = 10;
    run(600);
    assert(g.defenses[0].ammo == 5 && g.defenses[1].ammo == 5);
    gameBuild(&g, TOOL_NODE, 12, 13, 0);
    gameBuild(&g, TOOL_GENERATOR, 12, 14, 0);
    g.defenses[3].ammo = 10;
    run(900);
    printf("crafted: metaglass left %d, silicon left %d\n", g.defenses[0].item, g.defenses[1].item);
    assert(g.defenses[0].ammo < 5 && g.defenses[1].ammo < 5 && g.defenses[0].item && g.defenses[1].item);

    // water survives a save, and a save of the previous format still loads
    gameInit(&g, 64, 64, 50, 50, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 100 + i;
    gameBuild(&g, TOOL_LROUTER, 10, 10, 0);
    g.liquid[10 * 64 + 10] = 33;
    FILE *ws = tmpfile();
    assert(gameSave(&g, ws));
    rewind(ws);
    gameInit(&copy, 64, 64, 50, 50, ground);
    assert(gameSaveUsable(ws));
    rewind(ws);
    assert(gameLoad(&copy, ws) && copy.liquid[10 * 64 + 10] == 33 && copy.inventory[ITEM_SILICON] == 108);
    fclose(ws);
    // the stylus builds straight lines, snapped to the longer axis
    gameInit(&g, 64, 64, 50, 50, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 500;
    int way = DIR_EAST;
    gameLine(&g, TOOL_CONVEYOR, false, &way, 10, 10, 15, 13);
    assert(g.conveyorCount == 6 && way == DIR_EAST);
    for (int x = 10; x <= 15; x++) assert(g.conveyors[g.index[10 * 64 + x]].dir == DIR_EAST);
    gameLine(&g, TOOL_CONVEYOR, false, &way, 20, 20, 21, 15);
    assert(way == DIR_NORTH && g.conveyorCount == 12 && g.kind[15 * 64 + 20] == CELL_CONVEYOR);
    gameLine(&g, TOOL_BIGWALL, false, &way, 30, 30, 24, 31);       // large blocks, going left
    assert(g.defenseCount == 4 && g.kind[30 * 64 + 24] == CELL_BIGWALL);
    gameLine(&g, TOOL_CONVEYOR, true, &way, 15, 10, 10, 12);
    assert(g.conveyorCount == 6);
    gameLine(&g, TOOL_WALL, false, &way, 40, 40, 40, 40);          // a tap builds one block
    assert(g.defenseCount == 5);
    // titanium needs the pneumatic drill
    static uint8_t ti[64 * 64];
    memset(ti, 0, sizeof ti);
    for (int y = 9; y <= 10; y++) for (int x = 9; x <= 10; x++) ti[y * 64 + x] = ITEM_TITANIUM;
    gameInit(&g, 64, 64, 50, 50, ti);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 500;
    assert(!gameCanBuild(&g, TOOL_DRILL, 9, 10) && gameCanBuild(&g, TOOL_PDRILL, 9, 10));

    // hail shells ground units from afar, salvo fires bursts at anything
    for (int turret = TOOL_HAIL; turret <= TOOL_SALVO; turret++)
        for (int unit = UNIT_DAGGER; unit <= UNIT_FLARE; unit += UNIT_FLARE - UNIT_DAGGER) {
            gameInit(&g, 64, 64, 25, 30, ground);
            for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 500;
            gameBuild(&g, turret, 10, 11, 0);
            g.defenses[0].ammo = 30;
            g.defenses[0].item = turret == TOOL_HAIL ? ITEM_GRAPHITE : ITEM_COPPER;
            g.drone.x = g.drone.y = 62;
            for (int k = 0; k < 180; k++) {
                if (!k) g.units[g.unitCount++] = (Unit){.type = unit, .hp = 1000, .x = 25, .y = 11, .reload = 100000};
                gameTick(&g);
            }
            printf("%s on a %s: %.0f damage, %d ammo left\n", BLOCKS[turret].name, unit == UNIT_FLARE ? "flare" : "dagger",
                   1000 - g.units[0].hp, g.defenses[0].ammo);
            assert((g.units[0].hp < 1000) == !(turret == TOOL_HAIL && unit == UNIT_FLARE));
        }
    // Fungal Pass: daggers from a few factories must be able to take both enemy cores
    {
        int attack = 5;
        static uint8_t pass[MAX_SIDE * MAX_SIDE];
        FILE *f = fopen("romfs/map5.bin", "rb");
        uint16_t head[69];
        assert(f && fread(head, 2, 69, f) == 69);
        fclose(f);
        f = fopen("romfs/tiles5.bin", "rb");
        assert(f && loadTiles(f, pass, (size_t)head[0] * head[1]) == (size_t)head[0] * head[1]);
        fclose(f);
        gameInit(&g, head[0], head[1], head[2], head[3], pass);
        gameSetSector(&g, attack);
        for (int i = 0; i < head[4]; i++) gameAddSpawn(&g, head[5 + 2 * i], head[6 + 2 * i]);
        f = fopen("romfs/foe5.bin", "rb");
        uint16_t count, foe[6];
        assert(f && fread(&count, 2, 1, f) == 1);
        int cores = 0;
        for (int i = 0; i < count; i++) {
            assert(fread(foe, 2, 6, f) == 6);
            gameAddFoe(&g, foe[0], foe[1], foe[2], foe[3], foe[4], foe[5]);
            cores += foe[3] == FOE_CORE;
        }
        fclose(f);
        printf("Fungal Pass: %d enemy buildings, %d cores, core at %d,%d\n", g.foeCount, cores, g.coreX, g.coreY);
        assert(cores == 2);
        for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 5000;
        // four factories, each with two generators and a node
        int built = 0;
        for (int y = g.coreY - 24; y < g.coreY + 15 && built < 4; y++)
            for (int x = 4; x < g.w - 10 && built < 4; x++) {
                if (hypotf(x - g.coreX, y - g.coreY) > 30 || !gameCanBuild(&g, TOOL_FACTORY, x, y)
                    || !gameCanBuild(&g, TOOL_NODE, x + 3, y) || !gameCanBuild(&g, TOOL_GENERATOR, x + 4, y)
                    || !gameCanBuild(&g, TOOL_GENERATOR, x + 3, y - 1)) continue;
                gameBuild(&g, TOOL_FACTORY, x, y, 0);
                gameBuild(&g, TOOL_NODE, x + 3, y, 0);
                gameBuild(&g, TOOL_GENERATOR, x + 4, y, 0);
                gameBuild(&g, TOOL_GENERATOR, x + 3, y - 1, 0);
                built++;
            }
        assert(built == 4);
        g.coreHealth = 1e9f;                          // only the attack is measured here
        g.drone.x = g.coreX; g.drone.y = g.coreY;
        int second, alive = g.foeCount;
        for (second = 0; second < 1800 && g.state == STATE_PLAYING; second++) {
            for (int i = 0; i < g.defenseCount; i++) {
                Defense *d = &g.defenses[i];
                int kind = g.kind[d->y * g.w + d->x];
                if (kind == CELL_FACTORY) for (int k = 0; k < 2; k++) d->held[PLANS[0].item[k]] = 2 * PLANS[0].amount[k];
                if (kind == CELL_GENERATOR) d->ammo = 10;
                g.damage[d->y * g.w + d->x] = 0;
            }
            for (int k = 0; k < 60; k++) gameTick(&g);
            if (second % 120 == 0) printf("  %4d s: %d enemy buildings, %d daggers, wave %d\n", second, g.foeCount, g.allyCount, g.wave);
        }
        printf("attack ended after %d s, state %d, %d buildings destroyed\n", second, g.state, alive - g.foeCount);
        assert(alive > g.foeCount);
        FILE *as = tmpfile();
        assert(gameSave(&g, as));
        rewind(as);
        static Game again;
        gameInit(&again, g.w, g.h, g.coreX, g.coreY, pass);
        gameSetSector(&again, attack);
        f = fopen("romfs/foe5.bin", "rb");
        assert(f && fread(&count, 2, 1, f) == 1);
        for (int i = 0; i < count && fread(foe, 2, 6, f) == 6; i++)
            gameAddFoe(&again, foe[0], foe[1], foe[2], foe[3], foe[4], foe[5]);
        fclose(f);
        assert(gameLoad(&again, as) && again.foeCount == g.foeCount && again.allyCount == g.allyCount);
        fclose(as);
    }
    // every sector loads, its waves come and its units move
    for (int sector = 0; sector < SECTOR_COUNT; sector++) {
        static uint8_t ground2[MAX_SIDE * MAX_SIDE];
        char path[64];
        uint16_t head[69], foe[6], count = 0;
        snprintf(path, sizeof path, "romfs/map%d.bin", sector);
        FILE *f = fopen(path, "rb");
        assert(f && fread(head, 2, 69, f) == 69);
        fclose(f);
        snprintf(path, sizeof path, "romfs/tiles%d.bin", sector);
        f = fopen(path, "rb");
        assert(f && loadTiles(f, ground2, (size_t)head[0] * head[1]) == (size_t)head[0] * head[1]);
        fclose(f);
        gameInit(&g, head[0], head[1], head[2], head[3], ground2);
        gameSetSector(&g, sector);
        for (int i = 0; i < head[4]; i++) gameAddSpawn(&g, head[5 + 2 * i], head[6 + 2 * i]);
        snprintf(path, sizeof path, "romfs/foe%d.bin", sector);
        f = fopen(path, "rb");
        assert(f && fread(&count, 2, 1, f) == 1);
        for (int i = 0; i < count && fread(foe, 2, 6, f) == 6; i++)
            gameAddFoe(&g, foe[0], foe[1], foe[2], foe[3], foe[4], foe[5]);
        fclose(f);
        loadMakers(sector);
        g.coreHealth = 1e9f;
        for (int i = 0; i < 8; i++) gameCallWave(&g);
        int units = g.unitCount;
        for (int k = 0; k < 1200; k++) gameTick(&g);
        printf("%-22s %dx%d, %d spawns, %d enemy buildings, %d cores, %d units\n", SECTORS[sector].name, g.w, g.h,
               g.spawnCount, g.foeCount, g.coreCount, units);
        fflush(stdout);
        assert(g.spawnCount && (units || !SECTORS[sector].timed) && (!SECTORS[sector].attack || g.coreCount));
    }
    // the maps of Erekir: they grow, their factories start on cue, strikes and arrivals come
    int scripted = 0, enemyMakers = 0;
    for (int i = 0; SCRIPTS[i].list; i++) {
        int sector = SCRIPTS[i].sector, count;
        static uint8_t ground3[MAX_SIDE * MAX_SIDE];
        char path[64];
        uint16_t head[69], foe[6], n = 0;
        snprintf(path, sizeof path, "romfs/map%d.bin", sector);
        FILE *f = fopen(path, "rb");
        assert(f && fread(head, 2, 69, f) == 69);
        fclose(f);
        snprintf(path, sizeof path, "romfs/tiles%d.bin", sector);
        f = fopen(path, "rb");
        assert(f && loadTiles(f, ground3, (size_t)head[0] * head[1]) == (size_t)head[0] * head[1]);
        fclose(f);
        gameInit(&g, head[0], head[1], head[2], head[3], ground3);
        gameSetSector(&g, sector);
        for (int k = 0; k < head[4]; k++) gameAddSpawn(&g, head[5 + 2 * k], head[6 + 2 * k]);
        snprintf(path, sizeof path, "romfs/foe%d.bin", sector);
        f = fopen(path, "rb");
        assert(f && fread(&n, 2, 1, f) == 1);
        for (int k = 0; k < n && fread(foe, 2, 6, f) == 6; k++) gameAddFoe(&g, foe[0], foe[1], foe[2], foe[3], foe[4], foe[5]);
        fclose(f);
        loadMakers(sector);
        gameRefreshArea(&g);
        assert(gameInArea(&g, g.coreX, g.coreY));
        int opening = (g.areaX1 - g.areaX0) * (g.areaY1 - g.areaY0);
        const Script *list = SCRIPTS[i].list;
        count = SCRIPTS[i].count;
        for (int k = 0; k < count; k++)
            if (list[k].does == DO_ENABLE) {               // something that makes units stands there
                int at = list[k].y * g.w + list[k].x;
                bool found = false;
                for (int m = 0; m < g.makerCount; m++) {
                    found |= g.makers[m].cell == at;
                    for (int st = 0; st < g.makers[m].stages; st++) found |= g.makers[m].stage[st] == at;
                }
                if (!found) printf("%s: nothing is fed at %d,%d\n", SECTORS[sector].name, list[k].x, list[k].y);
                assert(g.foeAt[at] && (g.foes[g.foeAt[at] - 1].type == FOE_FACTORY || g.foes[g.foeAt[at] - 1].type == FOE_RECONSTRUCTOR));
                scripted++;
            }
        g.goalsDone = ~0u; g.clockTicks = 20 * 3600; g.wave = 2;
        gameRefreshArea(&g);
        int whole = (g.areaX1 - g.areaX0) * (g.areaY1 - g.areaY0);
        assert(whole >= opening);
        g.coreHealth = 1e9f;
        for (int k = 0; k < 40000 && !g.unitCount && g.makerCount; k++) gameTick(&g);
        printf("%s: area %d -> %d, %d makers, %d units\n", SECTORS[sector].name, opening, whole, g.makerCount, g.unitCount);
        fflush(stdout);
        enemyMakers += g.makerCount;
    }
    assert(scripted > 20 && enemyMakers > 30);

    // the late arsenal: laser drill, powered turrets, heavy ammunition, stronger units, many research bits
    static uint8_t th[64 * 64];
    memset(th, 0, sizeof th);
    for (int y = 8; y <= 10; y++) for (int x = 9; x <= 11; x++) th[y * 64 + x] = ITEM_THORIUM;
    gameInit(&g, 64, 64, 30, 30, th);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 5000;
    assert(!gameCanBuild(&g, TOOL_PDRILL, 9, 10) && gameBuild(&g, TOOL_LDRILL, 9, 10, 0));
    run(1200);
    assert(g.drills[0].stored == 0);                       // a laser drill needs power
    assert(gameBuild(&g, TOOL_NODE, 14, 10, 0));
    for (int k = 0; k < 2; k++) assert(gameBuild(&g, TOOL_GENERATOR, 14 + k, 12, 0));
    run(600);
    for (int k = 0; k < g.defenseCount; k++) g.defenses[k].ammo = 5;
    run(1200);
    assert(g.drills[0].stored > 0 && g.drills[0].item == ITEM_THORIUM);
    for (int turret = TOOL_ARC; turret <= TOOL_FUSE; turret++) {
        gameInit(&g, 64, 64, 60, 60, ground);
        for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 5000;
        g.drone.x = g.drone.y = 62;
        assert(gameBuild(&g, turret, 20, 20, 0));
        gameBuild(&g, TOOL_NODE, 20, 23, 0);
        for (int k = 0; k < 8; k++) gameBuild(&g, TOOL_GENERATOR, 16 + k, 24, 0);
        g.defenses[0].ammo = 30;
        g.defenses[0].item = turret == TOOL_RIPPLE ? ITEM_GRAPHITE : turret == TOOL_FUSE ? ITEM_TITANIUM : 0;
        g.units[g.unitCount++] = (Unit){.type = UNIT_DAGGER, .hp = 5000, .x = 27, .y = 19, .reload = 100000};
        for (int k = 0; k < 300; k++) {
            for (int i = 1; i < g.defenseCount; i++) g.defenses[i].ammo = 5;
            g.units[0].x = 27; g.units[0].y = 19;
            gameTick(&g);
        }
        printf("%s: %.0f damage in 5 s\n", BLOCKS[turret].name, 5000 - g.units[0].hp);
        assert(g.units[0].hp < 5000);
    }
    // a wave turret wets what it hits, leaving a puddle; cryofluid slows
    gameInit(&g, 64, 64, 60, 60, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 5000;
    g.drone.x = g.drone.y = 62;
    assert(gameBuild(&g, TOOL_WAVE, 10, 20, 0));
    run(900);
    g.liquid[20 * 64 + 10] = 10; g.fluid[20 * 64 + 10] = FLUID_CRYO;
    g.units[0] = (Unit){.type = UNIT_DAGGER, .hp = 5000, .x = 14, .y = 19};
    g.unitCount = 1;
    run(30);
    assert(g.soak[0] >> 8 == FLUID_CRYO && g.puddles[0].ticks);

    // Scathe sends a missile, which flies to what it was aimed at and explodes
    gameInit(&g, 64, 64, 60, 60, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 5000;
    g.drone.x = g.drone.y = 62;
    assert(gameBuild(&g, TOOL_SCATHE, 10, 20, 0));
    run(2000);
    Defense *sc = &g.defenses[0];
    sc->item = ITEM_CARBIDE; sc->ammo = 15;
    g.units[0] = (Unit){.type = UNIT_DAGGER, .hp = 500, .x = 30, .y = 19};
    g.unitCount = 1;
    bool flew = false;
    for (int t = 0; t < 1200 && g.unitCount; t++) {
        g.liquid[20 * 64 + 10] = 20; g.fluid[20 * 64 + 10] = FLUID_WATER;
        g.units[0].x = 30; g.units[0].y = 19;
        gameTick(&g);
        for (int i = 0; i < MAX_MISSILES; i++) flew |= g.missiles[i].life > 0;
    }
    assert(flew && !g.unitCount);

    // a reconstructor turns a dagger into a mace
    gameInit(&g, 64, 64, 60, 60, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 5000;
    g.drone.x = g.drone.y = 62;
    gameBuild(&g, TOOL_ADDITIVE, 10, 20, 0);
    gameBuild(&g, TOOL_NODE, 14, 20, 0);
    for (int k = 0; k < 4; k++) gameBuild(&g, TOOL_GENERATOR, 13 + k, 22, 0);
    g.allies[g.allyCount++] = (Unit){.type = UNIT_DAGGER, .hp = 150, .x = 8, .y = 8};
    g.defenses[0].held[ITEM_SILICON] = 80; g.defenses[0].held[ITEM_GRAPHITE] = 80;
    for (int k = 0; k < 900; k++) {                  // away from it, the dagger stays a dagger
        for (int i = 2; i < g.defenseCount; i++) g.defenses[i].ammo = 5;
        g.allies[0].x = g.allies[0].y = 8;
        gameTick(&g);
    }
    assert(g.allies[0].type == UNIT_DAGGER);
    g.allies[0].x = 11.5f; g.allies[0].y = 18.5f;
    g.order[0] = ORDER_MOVE; g.orderX[0] = 11.5f; g.orderY[0] = 18.5f;
    for (int k = 0; k < 900; k++) {
        for (int i = 2; i < g.defenseCount; i++) g.defenses[i].ammo = 5;
        gameTick(&g);
    }
    assert(g.allyCount == 1 && g.allies[0].type == UNIT_MACE);
    Progress wide = {0}, again5;
    wide.researched = bits(2, TOOL_MULTI, TOOL_DUO);
    wide.paid[TOOL_MULTI][ITEM_THORIUM] = 77;
    FILE *wf2 = tmpfile();
    assert(progressWrite(&wide, wf2));
    rewind(wf2);
    assert(progressRead(&again5, wf2) && !memcmp(&again5.researched, &wide.researched, sizeof wide.researched) && again5.paid[TOOL_MULTI][ITEM_THORIUM] == 77);
    fclose(wf2);
    // the campaign cannot get stuck: playing every sector as it opens reaches all sectors and all research
    {
        Progress all = {0};
        bool ore[ITEM_COUNT] = {0};
        for (bool moved = true; moved;) {
            moved = false;
            for (int s = 0; s < SECTOR_COUNT; s++) {
                if (bitHas(&all.captured, s) || !sectorUnlocked(&all, s)) continue;
                bitSet(&all.captured, s);
                moved = true;
                char path[64];
                snprintf(path, sizeof path, "romfs/tiles%d.bin", s);
                FILE *f = fopen(path, "rb");
                static uint8_t t[MAX_SIDE * MAX_SIDE];
                size_t n = loadTiles(f, t, sizeof t);
                fclose(f);
                for (size_t i = 0; i < n; i++) ore[tileOre(t[i])] = true;
            }
            bool have[ITEM_COUNT];
            for (int i = 0; i < ITEM_COUNT; i++) have[i] = ore[i];
            have[ITEM_TITANIUM] = ore[ITEM_TITANIUM] && bitHas(&all.researched, TOOL_PDRILL);
            have[ITEM_THORIUM] = ore[ITEM_THORIUM] && bitHas(&all.researched, TOOL_LDRILL);
            have[ITEM_GRAPHITE] = have[ITEM_COAL] && bitHas(&all.researched, TOOL_PRESS);
            have[ITEM_METAGLASS] = have[ITEM_SAND] && have[ITEM_LEAD] && bitHas(&all.researched, TOOL_KILN);
            have[ITEM_SILICON] = have[ITEM_SAND] && have[ITEM_COAL] && bitHas(&all.researched, TOOL_SMELTER);
            have[ITEM_PLASTANIUM] = have[ITEM_TITANIUM] && bitHas(&all.researched, TOOL_COMPRESSOR);
            have[ITEM_SURGE] = have[ITEM_TITANIUM] && have[ITEM_SILICON] && bitHas(&all.researched, TOOL_SURGE);
            have[ITEM_OXIDE] = ore[ITEM_BERYLLIUM] && bitHas(&all.researched, TOOL_ELECTROLYZER) && bitHas(&all.researched, TOOL_OXIDATION);
            have[ITEM_CARBIDE] = ore[ITEM_TUNGSTEN] && have[ITEM_GRAPHITE] && bitHas(&all.researched, TOOL_CARBIDE);
            have[ITEM_PHASE] = have[ITEM_THORIUM] && have[ITEM_SAND] && bitHas(&all.researched, TOOL_WEAVER);
            for (int tool = 0; tool < TOOL_COUNT; tool++) {
                if (bitHas(&all.researched, tool) || !researchOpen(&all, tool)) continue;
                bool can = true;
                for (int i = 1; i < ITEM_COUNT; i++) can = can && (!RESEARCH[tool].cost[i] || have[i]);
                if (can) { bitSet(&all.researched, tool); moved = true; }
            }
        }
        for (int s = 0; s < SECTOR_COUNT; s++)
            if (!bitHas(&all.captured, s))
                printf("unreachable sector %s (after %x, blocks missing %llx)\n", SECTORS[s].name, SECTORS[s].after.word[0] & ~all.captured.word[0],
                       (unsigned long long)(SECTORS[s].blocks.word[0] & ~all.researched.word[0]));
        for (int tool = 0; tool < TOOL_COUNT; tool++)
            if (!bitHas(&all.researched, tool))
                printf("unreachable research %s (parent %d, sector %d)\n", BLOCKS[tool].name, RESEARCH[tool].parent, RESEARCH[tool].sector);
        fflush(stdout);
        for (int s = 0; s < SECTOR_COUNT; s++) assert(bitHas(&all.captured, s));
        for (int t = 0; t < TOOL_COUNT; t++) assert(bitHas(&all.researched, t));
    }
    // command mode: the selected units go where they are told, then act by themselves again
    gameInit(&g, 64, 64, 60, 60, ground);
    g.allies[g.allyCount++] = (Unit){.type = UNIT_DAGGER, .hp = 150, .x = 10, .y = 10};
    g.allies[g.allyCount++] = (Unit){.type = UNIT_DAGGER, .hp = 150, .x = 10, .y = 40};
    assert(gameSelect(&g, 8, 8, 12, 12) == 1 && gameSelected(&g) == 1);
    gameOrder(&g, 30.5f, 12.5f);
    assert(g.order[0] == ORDER_MOVE && g.order[1] == ORDER_NONE);
    run(900);
    assert(hypotf(g.allies[0].x - 30.5f, g.allies[0].y - 12.5f) < 4);
    gameAddFoe(&g, 40, 12, 1, FOE_OTHER, 50, 0);
    gameOrder(&g, 40.5f, 12.5f);
    assert(g.order[0] == ORDER_ATTACK);
    run(900);
    assert(!g.foeCount && g.order[0] == ORDER_MOVE);
    gameOrderClear(&g);
    assert(g.order[0] == ORDER_NONE);
    // a path search spread over ticks gives the same result as one done at once
    static uint8_t wide_map[200 * 200];
    gameInit(&g, 200, 200, 100, 100, wide_map);
    g.coreHealth = 1e9f;
    g.units[g.unitCount++] = (Unit){.type = UNIT_DAGGER, .hp = 1e6f, .x = 2, .y = 2};
    run(2);
    assert(g.pathKnown && g.dist[5 * 200 + 5] != NO_PATH);
    uint32_t open_cost = g.dist[5 * 200 + 5];
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 5000;
    for (int x = 2; x < 180; x++) gameBuild(&g, TOOL_WALL, x, 50, 0);
    run(10);
    assert(g.dist[5 * 200 + 5] == open_cost);                // still searching: the old paths stand
    run(200);
    assert(!g.search && g.dist[5 * 200 + 5] > open_cost);
    // in every survival sector, every ground enemy of the first waves gets on its way
    for (int sector = 0; sector < SECTOR_COUNT; sector++) {
        if (SECTORS[sector].attack) continue;
        static uint8_t land_[MAX_SIDE * MAX_SIDE];
        static float from[MAX_UNITS][2];
        char path[64];
        uint16_t head[69];
        snprintf(path, sizeof path, "romfs/map%d.bin", sector);
        FILE *f = fopen(path, "rb");
        assert(f && fread(head, 2, 69, f) == 69);
        fclose(f);
        snprintf(path, sizeof path, "romfs/tiles%d.bin", sector);
        f = fopen(path, "rb");
        assert(f && loadTiles(f, land_, (size_t)head[0] * head[1]) == (size_t)head[0] * head[1]);
        fclose(f);
        gameInit(&g, head[0], head[1], head[2], head[3], land_);
        gameSetSector(&g, sector);
        for (int i = 0; i < head[4]; i++) gameAddSpawn(&g, head[5 + 2 * i], head[6 + 2 * i]);
        g.coreHealth = 1e9f;
        g.drone.x = g.coreX; g.drone.y = g.coreY;
        for (int i = 0; i < 6; i++) gameCallWave(&g);
        int count = g.unitCount;
        for (int i = 0; i < count; i++) { from[i][0] = g.units[i].x; from[i][1] = g.units[i].y; }
        for (int k = 0; k < 600; k++) gameTick(&g);
        int stuck = 0;
        for (int i = 0; i < g.unitCount && i < count; i++) {
            const Unit *u = &g.units[i];
            if (u->type == UNIT_DAGGER || u->type == UNIT_CRAWLER)
                stuck += hypotf(u->x - from[i][0], u->y - from[i][1]) < 2 && hypotf(u->x - g.coreX, u->y - g.coreY) > 40;
        }
        if (stuck) printf("%s: %d of %d stuck\n", SECTORS[sector].name, stuck, count);
        assert(!stuck);
    }
    // the tutorial follows what you do, and holds the waves back until you are ready
    gameInit(&g, 64, 64, 32, 32, ground);
    gameSetSector(&g, 0);
    gameTutorialStart(&g);
    assert(g.tutorial == 1 && gameTutorialText(&g, false) && gameTutorialCalm(&g));
    int calm = g.waveTimer;
    run(60);
    assert(g.waveTimer == calm);
    g.tutorialCount = 15;
    run(1);
    assert(g.tutorial == 2 && gameTutorialTool(&g) == TOOL_DRILL);
    // once the walls are up, the first wave is not long to wait
    g.tutorial = 8;
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 500;
    for (int x = 10; x < 16; x++) assert(gameBuild(&g, TOOL_WALL, x, 10, 0));
    run(1);
    assert(g.tutorial == 9 && g.waveTimer <= 45 * 60 && !gameTutorialCalm(&g));
    g.tutorial = 2;
    FILE *keep = tmpfile();
    assert(gameSave(&g, keep));
    rewind(keep);
    g.tutorial = 0;
    assert(gameLoad(&g, keep) && g.tutorial == 2);
    fclose(keep);
    gameInit(&g, 64, 64, 32, 32, ground);
    gameSetSector(&g, 5);
    gameTutorialStart(&g);
    assert(!g.tutorial && !gameTutorialText(&g, false));
    // difficulty changes how many enemies come and how strong they are
    gameInit(&g, 64, 64, 32, 32, ground);
    gameAddSpawn(&g, 2, 2);
    gameCallWave(&g);
    int normal = g.unitCount;
    float tough = g.units[0].hp;
    gameInit(&g, 64, 64, 32, 32, ground);
    gameAddSpawn(&g, 2, 2);
    gameSetDifficulty(&g, 4);
    gameCallWave(&g);
    assert(g.unitCount >= normal && g.units[0].hp > tough * 1.4f);
    // a captured sector comes under attack after some quiet turns, and only next to enemy ground
    static Progress camp;
    memset(&camp, 0, sizeof camp);
    camp.captured.word[0] = 1;
    static Bits near[SECTOR_COUNT], all;
    near[0].word[0] = 2;
    all.word[0] = 1;
    int hit = -1, turns = 0;
    for (; hit < 0 && turns < 2000; turns++) hit = progressTurn(&camp, &all, near, 12345u + turns * 2654435761u);
    assert(hit == 0 && camp.contested.word[0] == 1 && turns >= 5);
    camp.contested.word[0] = 0; camp.captured.word[0] = 3;
    for (turns = 0; turns < 2000; turns++) assert(progressTurn(&camp, &all, near, turns * 2654435761u + 1) < 0);
    // progress keeps the contested sectors
    camp.contested.word[0] = 2; bitSet(&camp.captured, 70); camp.held[70] = 9; camp.clock = 100;
    FILE *kept = tmpfile();
    assert(progressWrite(&camp, kept));
    rewind(kept);
    static Progress again;
    assert(progressRead(&again, kept) && again.contested.word[0] == 2 && again.held[70] == 9 && bitHas(&again.captured, 70) && again.clock == 100 && again.captured.word[0] == 3);
    fclose(kept);
    // defending: every sector sends enemies again, and surviving the waves wins
    for (int sector = 0; sector < SECTOR_COUNT; sector++) {
        static uint8_t land_[MAX_SIDE * MAX_SIDE];
        char path[64];
        uint16_t head[69];
        snprintf(path, sizeof path, "romfs/map%d.bin", sector);
        FILE *f = fopen(path, "rb");
        assert(f && fread(head, 2, 69, f) == 69);
        fclose(f);
        snprintf(path, sizeof path, "romfs/tiles%d.bin", sector);
        f = fopen(path, "rb");
        assert(f && loadTiles(f, land_, (size_t)head[0] * head[1]) == (size_t)head[0] * head[1]);
        fclose(f);
        gameInit(&g, head[0], head[1], head[2], head[3], land_);
        gameSetSector(&g, sector);
        for (int i = 0; i < head[4]; i++) gameAddSpawn(&g, head[5 + 2 * i], head[6 + 2 * i]);
        g.wave = SECTORS[sector].lastWave < 200 ? SECTORS[sector].lastWave : 20;
        gameInvade(&g, 10);
        g.coreHealth = 1e9f;
        int start = g.wave;
        gameCallWave(&g);
        if (!g.unitCount) printf("%s: invasion without enemies (%d spawns)\n", SECTORS[sector].name, g.spawnCount);
        assert(g.unitCount && g.wave == start + 1 && g.state == STATE_PLAYING);
        while (g.wave < g.lastWave) gameCallWave(&g);
        g.unitCount = 0;
        gameTick(&g);
        assert(g.state == STATE_WON);
    }
    testRules();
    testSounds();
    testLogistics();
    testWorks();
    testIndustry();
    testErekirTurrets();
    testUnits();
    testTransfers();
    testObjectives();
    testErekir();
    testErekirWorks();
    testPayloads();
    testSupply();
    testAbilities();
    testGround();
    puts("all tests passed");
    return 0;
}

// The enemy factories of a sector, as the game loads them.
static void loadMakers(int sector) {
    char path[64];
    snprintf(path, sizeof path, "romfs/make%d.bin", sector);
    FILE *f = fopen(path, "rb");
    uint16_t count = 0, made[19];
    assert(f && fread(&count, sizeof count, 1, f) == 1);
    for (int i = 0; i < count; i++) {
        assert(fread(made, sizeof made, 1, f) == 1);
        gameAddMaker(&g, made);
    }
    fclose(f);
    assert(g.makerCount == count);
}

// A flat field with everything in stock, away from the core.
static void field(void) {
    static uint8_t ground[64 * 64];
    memset(ground, 0, sizeof ground);
    gameInit(&g, 64, 64, 4, 4, ground);
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 3000;
    g.waveTimer = 1 << 30;
}
static Defense *at(int x, int y) { return &g.defenses[g.index[y * g.w + x]]; }
static void build(int tool, int x, int y, int dir) {
    if (!gameBuild(&g, tool, x, y, dir)) { fprintf(stderr, "cannot build %d at %d,%d kind %d\n", tool, x, y, g.kind[y * g.w + x]); assert(0); }
}
// An unloader beside a store sends its items east, one belt tile from (x, y).
static void source(int x, int y, int item) {
    build(TOOL_CONTAINER, x - 2, y, 0);
    build(TOOL_UNLOADER, x, y, 0);
    gameConfigure(&g, x, y, item);
}
static void fill(int x, int y, int item, int count) {
    at(x, y)->held[item] = count;
}
static int held(int x, int y, int item) { return gameStored(&g, at(x, y), item); }

static void testLogistics(void) {
    // bridges: a dragged line leaves gaps of four tiles, and carries items over a wall
    field();
    int dir = DIR_EAST;
    source(10, 20, ITEM_LEAD);
    fill(8, 20, ITEM_LEAD, 50);
    gameLine(&g, TOOL_BRIDGE, false, &dir, 11, 20, 20, 20);
    assert(g.kind[20 * 64 + 11] == CELL_BRIDGE && g.kind[20 * 64 + 15] == CELL_BRIDGE && g.kind[20 * 64 + 19] == CELL_BRIDGE);
    assert(g.kind[20 * 64 + 20] == CELL_BRIDGE && g.kind[20 * 64 + 13] == CELL_EMPTY);
    assert(gameBridgeEnd(&g, at(11, 20)) == 20 * 64 + 15 && gameBridgeEnd(&g, at(19, 20)) == 20 * 64 + 20);
    assert(gameBridgeEnd(&g, at(20, 20)) < 0);
    build(TOOL_WALL, 13, 20, 0);
    build(TOOL_CONTAINER, 21, 20, 0);
    run(60 * 10);
    assert(held(21, 20, ITEM_LEAD) == 50 && held(8, 20, ITEM_LEAD) == 0);
    // the far end removed: the items stay and come out where the span now ends
    gameRemove(&g, 20, 20);
    assert(gameBridgeEnd(&g, at(19, 20)) < 0);

    // a sorter keeps its item going straight and turns the rest aside
    field();
    source(10, 20, 0);
    fill(8, 20, ITEM_LEAD, 20);
    fill(8, 20, ITEM_COPPER, 20);
    build(TOOL_CONVEYOR, 11, 20, DIR_EAST);
    build(TOOL_SORTER, 12, 20, 0);
    gameConfigure(&g, 12, 20, ITEM_LEAD);
    build(TOOL_CONTAINER, 13, 20, 0);
    build(TOOL_CONTAINER, 11, 19, 0);                       // north of the sorter
    run(60 * 10);
    assert(held(13, 20, ITEM_LEAD) == 20 && held(13, 20, ITEM_COPPER) == 0);
    assert(held(11, 19, ITEM_COPPER) == 20 && held(11, 19, ITEM_LEAD) == 0);

    // overflow goes straight until that is full, underflow the other way round
    for (int tool = TOOL_OVERFLOW; tool <= TOOL_UNDERFLOW; tool++) {
        field();
        source(10, 20, ITEM_LEAD);
        fill(8, 20, ITEM_LEAD, 100);
        build(TOOL_CONVEYOR, 11, 20, DIR_EAST);
        build(tool, 12, 20, 0);
        build(TOOL_CONTAINER, 13, 20, 0);
        build(TOOL_CONTAINER, 11, 19, 0);
        fill(13, 20, ITEM_LEAD, tool == TOOL_OVERFLOW ? 290 : 0);
        fill(11, 19, ITEM_LEAD, tool == TOOL_UNDERFLOW ? 290 : 0);
        run(60 * 25);
        int ahead = held(13, 20, ITEM_LEAD), aside = held(11, 19, ITEM_LEAD);
        assert(tool == TOOL_OVERFLOW ? ahead == 300 && aside == 90 : aside == 300 && ahead == 90);
    }

    // gates facing each other do not loop for ever
    field();
    source(10, 20, ITEM_LEAD);
    fill(8, 20, ITEM_LEAD, 5);
    for (int x = 11; x <= 12; x++) for (int y = 20; y <= 21; y++) build(TOOL_OVERFLOW, x, y, 0);
    run(600);

    // the unloader takes from the core too; a distributor hands out; titanium belts are faster
    field();
    build(TOOL_UNLOADER, 6, 4, 0);
    gameConfigure(&g, 6, 4, ITEM_LEAD);
    build(TOOL_TICONVEYOR, 7, 4, DIR_EAST);
    build(TOOL_DISTRIBUTOR, 8, 4, 0);
    build(TOOL_CONTAINER, 10, 4, 0);
    int lead = g.inventory[ITEM_LEAD];
    run(60 * 10);
    int moved = lead - g.inventory[ITEM_LEAD], in = held(10, 4, ITEM_LEAD);
    printf("unloaded from the core in 10 s: %d\n", moved);
    assert(moved > 60 && in > 50 && moved - in < 8);
    int before = g.inventory[ITEM_LEAD];
    gameRemove(&g, 7, 4);                                     // the last belt entry takes its place
    assert(g.conveyorCount == 0 && before <= g.inventory[ITEM_LEAD]);

    // dragging titanium over copper belts upgrades them
    field();
    dir = DIR_EAST;
    gameLine(&g, TOOL_CONVEYOR, false, &dir, 10, 30, 15, 30);
    gameLine(&g, TOOL_TICONVEYOR, false, &dir, 10, 30, 15, 30);
    for (int x = 10; x <= 15; x++) assert(g.kind[30 * 64 + x] == CELL_TICONVEYOR);
    assert(g.conveyorCount == 6);

    // water crosses a bridge conduit
    field();
    static uint8_t pool[64 * 64];
    pool[30 * 64 + 10] = 0x40;
    g.tiles = pool;
    build(TOOL_PUMP, 10, 30, 0);
    build(TOOL_BCONDUIT, 11, 30, 0);
    build(TOOL_BCONDUIT, 15, 30, 0);
    build(TOOL_LROUTER, 16, 30, 0);
    run(600);
    assert(gameBridgeEnd(&g, at(11, 30)) == 30 * 64 + 15 && g.liquid[30 * 64 + 16] > 1);

    // power: solar panels fill a battery, which then feeds a big node's reach
    field();
    build(TOOL_SOLAR, 10, 40, 0);
    build(TOOL_BATTERY, 11, 40, 0);
    run(600);
    assert(at(11, 40)->progress > 60 && at(11, 40)->progress < 90);
    float stored = at(11, 40)->progress;
    build(TOOL_BIGNODE, 24, 40, 0);
    build(TOOL_MENDER, 36, 40, 0);
    run(60);
    assert(at(36, 40)->item == 1 && at(11, 40)->progress < stored);

    // saving keeps the kind of each belt, what stores hold and where bridges lead
    field();
    build(TOOL_TICONVEYOR, 20, 20, DIR_EAST);
    build(TOOL_CONVEYOR, 21, 20, DIR_EAST);
    build(TOOL_VAULT, 30, 30, 0);
    fill(30, 30, ITEM_THORIUM, 999);
    build(TOOL_BRIDGE, 10, 10, 0);
    build(TOOL_BRIDGE, 14, 10, 0);
    FILE *f = tmpfile();
    assert(gameSave(&g, f));
    rewind(f);
    field();
    assert(gameLoad(&g, f));
    fclose(f);
    assert(g.kind[20 * 64 + 20] == CELL_TICONVEYOR && g.kind[20 * 64 + 21] == CELL_CONVEYOR);
    assert(held(30, 30, ITEM_THORIUM) == 999 && gameBridgeEnd(&g, at(10, 10)) == 10 * 64 + 14);
}

static Unit *enemy(int type, float x, float y) {
    Unit *u = &g.units[g.unitCount++];
    *u = (Unit){.type = type, .x = x, .y = y, .hp = unitHealth(type, 0)};
    return u;
}
static void powerAt(int x, int y) {                   // a big battery, kept full
    build(TOOL_BIGBATTERY, x, y, 0);
    at(x, y)->progress = BIG_BATTERY_CAPACITY;
}

static void testWorks(void) {
    // plastanium: oil from a tar pool, titanium and power
    field();
    static uint8_t tar[64 * 64];
    memset(tar, 0, sizeof tar);
    tar[40 * 64 + 10] = 0x60 | 0x80;
    g.tiles = tar;
    build(TOOL_PUMP, 10, 40, 0);
    build(TOOL_COMPRESSOR, 11, 40, 0);
    powerAt(13, 40);
    at(11, 40)->held[ITEM_TITANIUM] = 20;
    build(TOOL_CONTAINER, 11, 42, 0);
    run(60 * 20);
    assert(g.fluid[40 * 64 + 11] == FLUID_OIL && held(11, 42, ITEM_PLASTANIUM) >= 5);

    // a surge smelter and a phase weaver, fed by belts and handing out on every side
    field();
    build(TOOL_SURGE, 20, 20, 0);
    powerAt(23, 20);
    for (int i = 0; i < 4; i++) at(20, 20)->held[RECIPES[1].in[i]] = RECIPES[1].need[i];
    build(TOOL_CONTAINER, 18, 20, 0);
    build(TOOL_WEAVER, 30, 20, 0);
    powerAt(32, 20);
    for (int i = 0; i < 2; i++) at(30, 20)->held[RECIPES[2].in[i]] = RECIPES[2].need[i];
    build(TOOL_CONTAINER, 28, 20, 0);
    run(60 * 5);
    assert(held(18, 20, ITEM_SURGE) == 1 && held(28, 20, ITEM_PHASE) == 1);

    // the shell turrets take their ammunition and hit
    int shells[] = {TOOL_SWARMER, TOOL_CYCLONE, TOOL_SPECTRE, TOOL_FORESHADOW};
    int item[] = {ITEM_SURGE, ITEM_METAGLASS, ITEM_THORIUM, ITEM_SURGE};
    for (int i = 0; i < 4; i++) {
        field();
        build(shells[i], 30, 30, 0);
        at(30, 30)->ammo = 20; at(30, 30)->held[0] = item[i];
        if (shells[i] == TOOL_FORESHADOW) powerAt(34, 30);
        Unit *u = enemy(UNIT_FORTRESS, 40.5f, 29.5f);
        u->reload = 100000;                             // it would wreck the battery
        float had = u->hp;
        for (int t = 0; t < 60 * 6 && g.unitCount; t++) { g.units[0].x = 40.5f; g.units[0].y = 29.5f; gameTick(&g); }
        fprintf(stderr, "turret %d: %g of %g left, power %d progress %g angle %g ammo %d\n", shells[i], g.unitCount ? g.units[0].hp : 0.0, had, at(30, 30)->item, at(30, 30)->progress, at(30, 30)->angle, at(30, 30)->ammo);
        assert(!g.unitCount || g.units[0].hp < had - 100);
    }

    // meltdown charges and burns a line; parallax drags a flyer in; a wave of water pushes
    field();
    build(TOOL_MELTDOWN, 30, 30, 0);
    powerAt(34, 30);
    powerAt(26, 30);
    enemy(UNIT_FORTRESS, 40.5f, 28.5f);
    for (int t = 0; t < 60 * 8 && g.unitCount; t++) { g.units[0].x = 40.5f; g.units[0].y = 28.5f; g.units[0].reload = 100; gameTick(&g); }
    assert(!g.unitCount);
    field();
    build(TOOL_PARALLAX, 30, 30, 0);
    powerAt(32, 30);
    enemy(UNIT_FLARE, 50.5f, 29.5f)->reload = 10000;
    run(60);
    assert(!g.unitCount || g.units[0].hp < unitHealth(UNIT_FLARE, 0));
    field();
    build(TOOL_WAVE, 30, 30, 0);
    g.liquid[30 * 64 + 30] = WAVE_LIQUID; g.fluid[30 * 64 + 30] = FLUID_WATER;
    enemy(UNIT_DAGGER, 38.5f, 29.5f)->reload = 10000;
    run(60);
    assert(g.liquid[30 * 64 + 30] < WAVE_LIQUID);

    // a force projector stops enemy shots, segment too
    field();
    build(TOOL_FORCE, 30, 30, 0);
    powerAt(33, 30);
    run(30);
    assert(at(30, 30)->item > 0);
    g.bullets[g.bulletCount++] = (Bullet){.x = 31.5f, .y = 26, .vy = 0.1f, .damage = 100, .ttl = 100, .enemy = true, .target = -1};
    run(2);
    assert(!g.bulletCount && at(30, 30)->progress > 90);
    field();
    build(TOOL_SEGMENT, 30, 30, 0);
    powerAt(32, 30);
    run(2);
    g.bullets[g.bulletCount++] = (Bullet){.x = 36, .y = 29, .vx = -0.01f, .damage = 20, .ttl = 100, .enemy = true, .target = -1};
    run(30);
    assert(!g.bulletCount);

    // doors: shut they block, open they do not; a mine shocks what walks on it
    field();
    build(TOOL_DOOR, 30, 30, 0);
    assert(gameConfigurable(&g, 30, 30));
    gameConfigure(&g, 30, 30, 1);
    assert(at(30, 30)->item == 1);
    build(TOOL_MINE, 40, 40, 0);
    enemy(UNIT_DAGGER, 40.5f, 40.5f)->reload = 10000;
    float had = g.units[0].hp;
    run(1);
    assert(!g.unitCount || g.units[0].hp < had - 50);

    // overdrive speeds a drill up; repair points heal your drone
    field();
    static uint8_t ore[64 * 64];
    memset(ore, 0, sizeof ore);
    for (int y = 19; y <= 20; y++) for (int x = 20; x <= 21; x++) ore[y * 64 + x] = ITEM_COPPER;
    g.tiles = ore;
    build(TOOL_DRILL, 20, 20, 0);
    build(TOOL_OVERDRIVE, 23, 20, 0);
    powerAt(25, 20);
    run(90);
    assert(g.boost[20 * 64 + 20] == OVERDRIVE_BOOST);
    field();
    build(TOOL_REPAIR, 12, 12, 0);
    powerAt(13, 12);
    g.drone.x = 14; g.drone.y = 14; g.drone.hp = 50;
    run(120);
    assert(g.drone.hp > 90);

    // saving keeps liquids apart and what crafters hold
    field();
    build(TOOL_CONDUIT, 20, 20, 0);
    g.liquid[20 * 64 + 20] = 3; g.fluid[20 * 64 + 20] = FLUID_OIL;
    build(TOOL_SURGE, 30, 30, 0);
    at(30, 30)->held[ITEM_LEAD] = 7;
    FILE *f = tmpfile();
    assert(gameSave(&g, f));
    rewind(f);
    field();
    assert(gameLoad(&g, f));
    fclose(f);
    assert(g.fluid[20 * 64 + 20] == FLUID_OIL && at(30, 30)->held[ITEM_LEAD] == 7);
}

// Every Erekir turret, fed and powered, hurts what comes in reach.
static void testErekirTurrets(void) {
    for (int tool = 0; tool < TOOL_COUNT; tool++) {
        if (tool != TOOL_BREACH && tool != TOOL_DIFFUSE && !(tool >= TOOL_SUBLIMATE && tool <= TOOL_MALIGN)) continue;
        field();
        build(tool, 20, 30, 0);
        powerAt(20 + gameSize(tool), 30);
        int cell = 30 * 64 + 20;
        Defense *t = at(20, 30);
        const ErTurret *e = tool >= TOOL_SUBLIMATE ? &ER_TURRET[tool - TOOL_SUBLIMATE] : NULL;
        if (!e) { t->item = tool == TOOL_BREACH ? ITEM_BERYLLIUM : ITEM_GRAPHITE; t->ammo = 30; }
        else if (e->liquid_ammo) { g.liquid[cell] = 1000; g.fluid[cell] = e->ammo[0].item; }
        else {
            if (e->ammo[0].item) { t->item = e->ammo[0].item; t->ammo = e->max_ammo; }
            if (e->fluid) { g.liquid[cell] = 1000; g.fluid[cell] = e->fluid; }
        }
        for (int i = 0; e && e->heat && i < 2; i++) {       // slag heaters above it
            int x = 17 + 3 * i, y = 30 - e->size;
            build(TOOL_SLAGHEATER, x, y, 0);
            g.liquid[y * 64 + x] = 700;
            g.fluid[y * 64 + x] = FLUID_SLAG;
        }
        g.units[0] = (Unit){.type = tool == TOOL_DISPERSE ? UNIT_AVERT : UNIT_STELL, .x = 27, .y = 29, .hp = 1e6f};
        g.unitCount = 1;
        for (int i = 0; i < 900 && g.units[0].hp == 1e6f; i++) {
            at(20 + gameSize(tool), 30)->progress = BIG_BATTERY_CAPACITY;
            run(1);
            g.units[0].x = 27; g.units[0].y = 29; g.units[0].vx = g.units[0].vy = 0;
        }
        if (g.units[0].hp == 1e6f) fprintf(stderr, "turret of tool %d never hit\n", tool);
        assert(g.units[0].hp < 1e6f);
    }
}

static void testIndustry(void) {
    // every recipe runs: inputs in, its item or its liquid out
    for (int tool = 0; tool < TOOL_COUNT; tool++) {
        if (RECIPE_OF[tool] < 0) continue;
        const Recipe *r = &RECIPES[RECIPE_OF[tool]];
        field();
        static uint8_t sand[64 * 64];
        memset(sand, ITEM_SAND, sizeof sand);
        if (tool == TOOL_VCONDENSER) memset(sand, TILE_VENT, sizeof sand);    // it stands on vents
        if (tool == TOOL_ERPUMP) memset(sand, 0x40, sizeof sand);
        g.tiles = sand;
        build(tool, 20, 30, 0);
        powerAt(20 + gameSize(tool), 30);
        if (r->heat)                                        // two slag heaters above it
            for (int i = 0; i < 2; i++) {
                int x = 17 + 3 * i, y = 30 - gameSize(tool);
                build(TOOL_SLAGHEATER, x, y, 0);
                g.liquid[y * 64 + x] = 500;
                g.fluid[y * 64 + x] = FLUID_SLAG;
            }
        for (int k = 0; k < 4; k++) if (r->in[k]) at(20, 30)->held[r->in[k]] = r->need[k] * 2;
        if (r->fluid && r->made) at(20, 30)->held[0] = 400;
        else if (r->fluid) { g.liquid[30 * 64 + 20] = r->hold; g.fluid[30 * 64 + 20] = r->fluid; }
        int before = g.inventory[ITEM_COPPER];
        run(r->heat ? r->ticks * 16 + 20 : r->ticks ? r->ticks + 2 : 60);
        bool made = r->made ? g.liquid[30 * 64 + 20] > 0 && g.fluid[30 * 64 + 20] == r->made : at(20, 30)->item > 0;
        if (tool == TOOL_ERPUMP) made = g.liquid[30 * 64 + 20] > 0 && g.fluid[30 * 64 + 20] == FLUID_WATER;
        if (r->gives && !r->out) made = at(20, 30)->queued[0] > 0;       // a heater
        if (!made) fprintf(stderr, "recipe of tool %d gave nothing\n", tool);
        assert(made && g.inventory[ITEM_COPPER] == before);
    }

    // liquids: a pump fills a tank through pipes, a phase conduit leaps twelve tiles
    field();
    static uint8_t pool[64 * 64];
    for (int y = 29; y <= 30; y++) for (int x = 10; x <= 11; x++) pool[y * 64 + x] = 0x40;
    g.tiles = pool;
    build(TOOL_RPUMP, 10, 30, 0);
    powerAt(10, 33);
    build(TOOL_PCONDUIT, 12, 30, DIR_EAST);
    build(TOOL_LTANK, 13, 31, 0);
    build(TOOL_PHCONDUIT, 16, 30, 0);
    build(TOOL_PHCONDUIT, 28, 30, 0);
    powerAt(16, 33);
    build(TOOL_LROUTER, 29, 30, 0);
    run(60 * 20);
    assert(g.liquid[31 * 64 + 13] > 100 && gameBridgeEnd(&g, at(16, 30)) == 30 * 64 + 28 && g.liquid[30 * 64 + 29] > 1);

    // items leap with a powered phase conveyor; armored belts carry; an incinerator burns
    field();
    source(10, 20, ITEM_LEAD);
    fill(8, 20, ITEM_LEAD, 60);
    build(TOOL_ARMORED, 11, 20, DIR_EAST);
    build(TOOL_PHBRIDGE, 12, 20, 0);
    build(TOOL_PHBRIDGE, 24, 20, 0);
    powerAt(12, 23);
    powerAt(24, 23);
    build(TOOL_CONTAINER, 25, 20, 0);
    run(60 * 15);
    assert(held(25, 20, ITEM_LEAD) == 60);
    field();
    source(10, 20, ITEM_LEAD);
    fill(8, 20, ITEM_LEAD, 20);
    build(TOOL_INCINERATOR, 11, 20, 0);
    powerAt(12, 20);
    run(60 * 5);
    assert(held(8, 20, ITEM_LEAD) == 0);

    // the airblast drill takes thorium
    field();
    static uint8_t ore[64 * 64];
    memset(ore, 0, sizeof ore);
    for (int y = 17; y <= 20; y++) for (int x = 20; x <= 23; x++) ore[y * 64 + x] = ITEM_THORIUM;
    g.tiles = ore;
    build(TOOL_BLASTDRILL, 20, 20, 0);
    build(TOOL_CONTAINER, 24, 20, 0);
    run(60 * 10);
    assert(held(24, 20, ITEM_THORIUM) == 0);
    powerAt(17, 18);
    run(60 * 10);
    assert(held(24, 20, ITEM_THORIUM) > 8);

    // plastanium conveyors: ten items gather, then travel together and unload
    field();
    build(TOOL_CONVEYOR, 19, 20, 0);
    for (int x = 20; x < 24; x++) build(TOOL_STACK, x, 20, 0);
    build(TOOL_CONTAINER, 24, 20, 0);
    Conveyor *in = &g.conveyors[g.index[20 * 64 + 19]], *first = &g.conveyors[g.index[20 * 64 + 20]];
    for (int n = 0; n < 9; n++) {
        in->count = 1; in->item[0] = ITEM_COPPER; in->pos[0] = 1;
        run(2);
    }
    assert(first->count == 1 && first->item[1] == 9 && held(24, 20, ITEM_COPPER) == 0);
    run(60);
    assert(first->item[1] == 9);                              // not full: it waits
    in->count = 1; in->item[0] = ITEM_COPPER; in->pos[0] = 1;
    run(180);
    assert(!first->count && held(24, 20, ITEM_COPPER) == 10);

    // a thorium reactor lasts with cryofluid and melts down without it
    field();
    build(TOOL_REACTOR, 30, 30, 0);
    build(TOOL_BIGBATTERY, 33, 30, 0);
    build(TOOL_WALL, 36, 30, 0);
    at(30, 30)->ammo = 30;
    for (int t = 0; t < 60 * 6; t++) { g.liquid[30 * 64 + 30] = 30; g.fluid[30 * 64 + 30] = FLUID_CRYO; gameTick(&g); }
    assert(g.kind[30 * 64 + 30] == CELL_REACTOR && at(33, 30)->progress > 1000);
    g.liquid[30 * 64 + 30] = 0;
    run(60 * 6);
    assert(g.kind[30 * 64 + 30] == CELL_EMPTY && g.kind[30 * 64 + 36] == CELL_EMPTY);
}

static void testUnits(void) {
    // every plan turns out its unit, from a factory that was set to it or a reconstructor fed the right one
    static uint8_t sea[64 * 64];
    for (int i = 0; i < PLAN_COUNT; i++) {
        const UnitPlan *p = &PLANS[i];
        int tool = i < AIR_PLAN ? TOOL_FACTORY : i < NAVAL_PLAN ? TOOL_AIR : i < TANKFAB_PLAN ? TOOL_NAVAL : i < SHIPFAB_PLAN ? TOOL_TANKFAB : i < MECHFAB_PLAN ? TOOL_SHIPFAB : i < ADDITIVE_PLAN ? TOOL_MECHFAB
                 : i < MULTIPLICATIVE_PLAN ? TOOL_ADDITIVE : i < EXPONENTIAL_PLAN ? TOOL_MULTI
                 : i < TETRATIVE_PLAN ? TOOL_EXPONENTIAL : i < TANKREFAB_PLAN ? TOOL_TETRATIVE
                 : i < MECHREFAB_PLAN ? TOOL_TANKREFAB : i < SHIPREFAB_PLAN ? TOOL_MECHREFAB : i < PRIMEREFAB_PLAN ? TOOL_SHIPREFAB
                 : i < TANKASSEMBLER_PLAN ? TOOL_PRIMEREFAB : i < SHIPASSEMBLER_PLAN ? TOOL_TANKASSEMBLER
                 : i < MECHASSEMBLER_PLAN ? TOOL_SHIPASSEMBLER : TOOL_MECHASSEMBLER;
        field();
        for (int k = 1; k < ITEM_COUNT; k++) g.inventory[k] = 100000;
        memset(sea, tool == TOOL_NAVAL ? 0x40 : 0, sizeof sea);
        g.tiles = sea;
        if (tool == TOOL_NAVAL) sea[30 * 64 + 20 + gameSize(tool)] = 0;     // ground for the power node
        build(tool, 20, 30, 0);
        powerAt(20 + gameSize(tool), 30);
        Defense *d = at(20, 30);
        if (factoryChoices(g.kind[30 * 64 + 20])) {
            int first = tool == TOOL_FACTORY ? GROUND_PLAN : tool == TOOL_AIR ? AIR_PLAN : tool == TOOL_TANKFAB ? TANKFAB_PLAN : tool == TOOL_SHIPFAB ? SHIPFAB_PLAN : tool == TOOL_MECHFAB ? MECHFAB_PLAN
                : tool == TOOL_TANKASSEMBLER ? TANKASSEMBLER_PLAN : tool == TOOL_SHIPASSEMBLER ? SHIPASSEMBLER_PLAN
                : tool == TOOL_MECHASSEMBLER ? MECHASSEMBLER_PLAN : NAVAL_PLAN;
            if (tool >= TOOL_TANKASSEMBLER && tool <= TOOL_MECHASSEMBLER && (i - first) % 2) build(TOOL_ASMMODULE, 20, 30 - gameSize(tool), 0);
            gameConfigure(&g, 20, 30, i - first);
        } else {
            g.allies[0] = (Unit){.type = p->from, .x = 21, .y = 29, .hp = 100};      // brought onto it
            g.order[0] = ORDER_MOVE; g.orderX[0] = 21; g.orderY[0] = 29;
            g.allyCount = 1;
        }
        for (int k = 0; k < 4; k++) if (p->amount[k]) d->held[p->item[k]] = p->amount[k];
        if (i >= TANKASSEMBLER_PLAN) {                        // units brought to it, walls delivered
            int unit, units, wall, walls;
            gameAssemblyOf(i, &unit, &units, &wall, &walls);
            for (int k = 0; k < units; k++) g.allies[k] = (Unit){.type = unit, .x = 21, .y = 29, .hp = 100};
            g.allyCount = units;
            d->queue[0][1] = walls;
        }
        if (p->liquid > 0) g.fluid[30 * 64 + 20] = i < TANKREFAB_PLAN ? FLUID_CRYO : i < PRIMEREFAB_PLAN ? FLUID_HYDROGEN
                                          : i < TANKASSEMBLER_PLAN ? FLUID_NITROGEN : FLUID_CYANOGEN;
        int t = 0;
        for (; t < p->ticks * 3 + 60; t++) {
            if (p->liquid > 0) g.liquid[30 * 64 + 20] = 30;
            at(20 + gameSize(tool), 30)->progress = BIG_BATTERY_CAPACITY;
            for (int k = 0; k < g.defenseCount; k++) g.damage[g.defenses[k].y * 64 + g.defenses[k].x] = 0;
            gameTick(&g);
            if (g.allyCount && g.allies[0].type == p->to) break;
        }
        if (!(g.allyCount == 1 && g.allies[0].type == p->to)) fprintf(stderr, "plan %d made nothing: share %f progress %f held %d %d %d liquid %f allies %d todo %d\n", i, d->angle, d->progress, d->held[p->item[0]], d->held[p->item[1]], d->held[p->item[2]], g.liquid[30*64+20], g.allyCount, g.todo[30*64+20]);
        assert(g.allyCount == 1 && g.allies[0].type == p->to);
    }

    // a factory against a reconstructor hands it its unit
    field();
    for (int k = 1; k < ITEM_COUNT; k++) g.inventory[k] = 100000;
    build(TOOL_FACTORY, 20, 30, 0);
    build(TOOL_ADDITIVE, 20 + gameSize(TOOL_FACTORY), 30, 0);
    powerAt(20 + gameSize(TOOL_FACTORY) + gameSize(TOOL_ADDITIVE), 30);
    for (int k = 0; k < 2; k++)
        for (int i = 1; i < ITEM_COUNT; i++) g.defenses[k].held[i] = 200;
    for (int t = 0; t < 6000 && !(g.allyCount && g.allies[0].type == UNIT_MACE); t++) {
        at(20 + gameSize(TOOL_FACTORY) + gameSize(TOOL_ADDITIVE), 30)->progress = BIG_BATTERY_CAPACITY;
        gameTick(&g);
    }
    assert(g.allyCount && g.allies[0].type == UNIT_MACE);
    // a payload conveyor delivers a great wall into an assembler
    field();
    for (int k = 1; k < ITEM_COUNT; k++) g.inventory[k] = 100000;
    build(TOOL_TANKASSEMBLER, 20, 30, 0);
    build(TOOL_PAYCONVEYOR, 20 - gameSize(TOOL_PAYCONVEYOR), 29, 0);
    Defense *belt = &g.defenses[g.index[29 * 64 + 20 - gameSize(TOOL_PAYCONVEYOR)]];
    belt->held[0] = TOOL_TUBIG + 1;
    run(60 * 10);
    assert(!belt->held[0] && g.defenses[0].queue[0][1] == 1);
    // a ship goes round a headland
    field();
    static uint8_t bay[64 * 64];
    memset(bay, 0, sizeof bay);
    for (int y = 30; y < 50; y++) for (int x = 10; x < 40; x++) bay[y * 64 + x] = 0x40;
    for (int y = 30; y < 45; y++) for (int x = 24; x < 27; x++) bay[y * 64 + x] = 0;
    g.tiles = bay;
    g.allies[0] = (Unit){.type = UNIT_RISSO, .x = 14, .y = 34, .hp = 280};
    g.allyCount = 1;
    gameSelect(&g, 0, 0, 64, 64);
    gameOrder(&g, 36.5f, 34.5f);
    run(60 * 60);
    assert(hypotf(g.allies[0].x - 36.5f, g.allies[0].y - 34.5f) < 3);

    // a mono brings ore home, a nova repairs, a ship keeps to the water
    field();
    static uint8_t ore[64 * 64];
    memset(ore, 0, sizeof ore);
    ore[10 * 64 + 10] = ITEM_COPPER;
    g.tiles = ore;
    int before = g.inventory[ITEM_COPPER];
    g.allies[0] = (Unit){.type = UNIT_MONO, .x = 12, .y = 12, .hp = 100};
    g.allyCount = 1;
    run(60 * 60);
    assert(g.inventory[ITEM_COPPER] >= before + 20);
    field();
    build(TOOL_WALL, 20, 20, 0);
    g.damage[20 * 64 + 20] = 100;
    g.allies[0] = (Unit){.type = UNIT_NOVA, .x = 26, .y = 20, .hp = 100};
    g.allyCount = 1;
    run(60 * 10);
    assert(g.damage[20 * 64 + 20] == 0);
    field();
    memset(sea, 0, sizeof sea);
    for (int x = 10; x < 30; x++) for (int y = 40; y < 43; y++) sea[y * 64 + x] = 0x40;
    g.tiles = sea;
    g.allies[0] = (Unit){.type = UNIT_RISSO, .x = 12, .y = 41, .hp = 280};
    g.allyCount = 1;
    gameSelect(&g, 0, 0, 64, 64);
    gameOrder(&g, 26.5f, 41.5f);
    run(60 * 20);
    assert(g.allies[0].x > 25 && g.allies[0].x < 30 && sea[(int)g.allies[0].y * 64 + (int)g.allies[0].x] == 0x40);
}

static void testTransfers(void) {
    // the core grows: more room, more health, more units
    field();
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 4000;
    assert(!gameCanBuild(&g, TOOL_FOUNDATION, 20, 20));
    assert(gameBuild(&g, TOOL_FOUNDATION, g.coreX - 1, g.coreY + 1, 0));
    assert(g.coreLevel == 1 && gameCoreCapacity(&g) == 9000 && g.coreHealth == 3500);
    assert(!gameCanBuild(&g, TOOL_FOUNDATION, g.coreX - 1, g.coreY + 1));
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 9000;
    assert(gameBuild(&g, TOOL_NUCLEUS, g.coreX - 1, g.coreY + 1, 0) && g.coreLevel == 2);
    assert(g.coreSize == 5 && gameCoreAt(&g, g.coreLeft + 4, g.coreTop + 4) && !gameCoreAt(&g, g.coreLeft + 5, g.coreTop));
    FILE *f = tmpfile();
    assert(gameSave(&g, f));
    rewind(f);
    g.coreLevel = 0;
    assert(gameLoad(&g, f) && g.coreLevel == 2);
    fclose(f);

    // a launch pad sends a hundred, a landing pad brings them back
    field();
    source(10, 20, ITEM_LEAD);
    fill(8, 20, ITEM_LEAD, 130);
    build(TOOL_ADVPAD, 11, 21, 0);
    powerAt(11, 24);
    for (int t = 0; t < 60 * 60; t++) { g.liquid[21 * 64 + 11] = 40; g.fluid[21 * 64 + 11] = FLUID_OIL; at(11, 24)->progress = BIG_BATTERY_CAPACITY; gameTick(&g); }
    assert(g.sent[ITEM_LEAD] == 100);
    field();
    build(TOOL_LANDPAD, 20, 30, 0);
    build(TOOL_CONTAINER, 24, 30, 0);
    gameConfigure(&g, 20, 30, ITEM_THORIUM);
    g.stock[ITEM_THORIUM] = 250;
    for (int t = 0; t < 60 * 60; t++) { g.liquid[30 * 64 + 20] = 3000; g.fluid[30 * 64 + 20] = FLUID_WATER; gameTick(&g); }
    assert(g.taken[ITEM_THORIUM] == 200 && g.stock[ITEM_THORIUM] == 50 && held(24, 30, ITEM_THORIUM) == 200);

    // mass drivers throw across the map
    field();
    source(10, 20, ITEM_LEAD);
    fill(8, 20, ITEM_LEAD, 60);
    build(TOOL_MASSDRIVER, 11, 21, 0);
    build(TOOL_MASSDRIVER, 50, 21, 0);
    build(TOOL_CONTAINER, 53, 21, 0);
    powerAt(11, 24);
    for (int t = 0; t < 60 * 60; t++) { at(11, 24)->progress = BIG_BATTERY_CAPACITY; gameTick(&g); }
    assert(held(53, 21, ITEM_LEAD) >= 50);

    // captured sectors keep feeding the reserve, unless under attack
    static Progress p;
    memset(&p, 0, sizeof p);
    bitSet(&p.captured, 3); bitSet(&p.captured, 4); bitSet(&p.contested, 4);
    p.produce[3][ITEM_COPPER] = 100; p.produce[4][ITEM_COPPER] = 50;
    progressProduce(&p, -1);
    assert(p.reserve[0][ITEM_COPPER] == 200);
    f = tmpfile();
    assert(progressWrite(&p, f));
    rewind(f);
    static Progress back;
    assert(progressRead(&back, f) && back.produce[3][ITEM_COPPER] == 100 && back.reserve[0][ITEM_COPPER] == 200);
    // Erekir keeps its own reserve, and saves it
    p.reserve[1][ITEM_BERYLLIUM] = 55;
    rewind(f);
    assert(progressWrite(&p, f));
    rewind(f);
    assert(progressRead(&back, f) && back.reserve[1][ITEM_BERYLLIUM] == 55 && back.reserve[0][ITEM_BERYLLIUM] == 0);
    fclose(f);
}

// The first objective of a numbered or named sector shows, counts, and leads to the next.
static void testObjectives(void) {
    field();
    g.sector = OBJECTIVES[0].sector;                 // fungal pass: a factory, then units
    char said[256];
    int have, need;
    assert(gameObjective(&g, 0, said, sizeof said, &have, &need) && have == 0 && need == 1);
    build(TOOL_FACTORY, 20, 30, 0);
    for (int t = 0; t < 61; t++) gameTick(&g);
    assert((g.goalsDone & 1) && gameObjective(&g, 1, said, sizeof said, &have, &need) && need == 3);
    FILE *f = tmpfile();
    assert(gameSave(&g, f));
    rewind(f);
    g.goalsDone = 0;
    assert(gameLoad(&g, f) && (g.goalsDone & 1));
    fclose(f);
    g.hideGoals = true;
    assert(!gameObjective(&g, 0, said, sizeof said, &have, &need));
}

// Erekir: wall drills, vents and the sector's own blocks.
static void testErekir(void) {
    static uint8_t rock[64 * 64];
    field();
    memcpy(rock, g.tiles, sizeof rock);
    g.tiles = rock;
    rock[20 * 64 + 25] = rock[19 * 64 + 25] = 0x80 | ITEM_BERYLLIUM;
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 1000;
    assert(gameCanBuild(&g, TOOL_BORE, 20, 20));
    assert(!gameCanBuild(&g, TOOL_BORE, 40, 40) && !gameCanBuild(&g, TOOL_CONDENSER, 40, 40));
    build(TOOL_BORE, 20, 20, 0);
    build(TOOL_CONTAINER, 18, 20, 0);
    for (int dy = -2; dy <= 0; dy++) for (int dx = 0; dx < 3; dx++) rock[(26 + dy) * 64 + 20 + dx] = TILE_VENT;
    build(TOOL_CONDENSER, 20, 26, 0);
    build(TOOL_BEAMNODE, 20, 22, 0);
    for (int t = 0; t < 60 * 30; t++) gameTick(&g);
    assert(held(18, 20, ITEM_BERYLLIUM) > 5);

    static Progress p;
    memset(&p, 0, sizeof p);
    bitSet(&p.researched, TOOL_DUO);
    Bits there = gameSectorBlocks(&p, SECTOR_COUNT - 1), home = gameSectorBlocks(&p, 0);
    assert(bitHas(&there, TOOL_DUCT) && !bitHas(&there, TOOL_DUO));
    assert(bitHas(&home, TOOL_DUO) && !bitHas(&home, TOOL_DUCT));

    // a lake of slag: elude units hover over it, tanks stay on their side
    static uint8_t lake[64 * 32];
    memset(lake, 0, sizeof lake);
    for (int y = 0; y < 32; y++)
        for (int x = 20; x < 30; x++) lake[y * 64 + x] = 0xa0;
    flat(64, 32);
    g.tiles = lake;
    g.allies[0] = (Unit){.type = UNIT_ELUDE, .x = 10, .y = 10, .hp = 100};
    g.allies[1] = (Unit){.type = UNIT_STELL, .x = 10, .y = 20, .hp = 100};
    g.allyCount = 2;
    gameSelect(&g, 0, 0, 64, 64);
    gameOrder(&g, 45.5f, 16.5f);
    for (int t = 0; t < 2000; t++) gameTick(&g);
    assert(g.allies[0].x > 35 && g.allies[1].x < 20);
    // legs step over walls
    for (int y = 0; y < 32; y++)
        for (int x = 20; x < 30; x++) lake[y * 64 + x] = 0x80;
    g.allies[1] = (Unit){.type = UNIT_MERUI, .x = 10, .y = 20, .hp = 100};
    gameSelect(&g, 0, 0, 64, 64);
    gameOrder(&g, 45.5f, 16.5f);
    for (int t = 0; t < 3000; t++) gameTick(&g);
    assert(g.allies[1].x > 35);

    // the bases already standing on Aegis and Lake can all be built where their maps have them
    for (int sector = 99; sector <= 100; sector++) {
        char path[64];
        uint16_t head[5], count = 0, one[4];
        static uint8_t data[MAX_SIDE * MAX_SIDE];
        snprintf(path, sizeof path, "romfs/map%d.bin", sector);
        FILE *mf = fopen(path, "rb");
        assert(mf && fread(head, 2, 5, mf) == 5);
        fclose(mf);
        snprintf(path, sizeof path, "romfs/tiles%d.bin", sector);
        FILE *tf = fopen(path, "rb");
        assert(tf && loadTiles(tf, data, (size_t)head[0] * head[1]) == (size_t)head[0] * head[1]);
        fclose(tf);
        gameInit(&g, head[0], head[1], head[2], head[3], data);
        gameSetSector(&g, sector);
        snprintf(path, sizeof path, "romfs/pre%d.bin", sector);
        FILE *pf = fopen(path, "rb");
        assert(pf && fread(&count, 2, 1, pf) == 1 && count > 100);
        int refused = 0;
        for (int i = 0; i < count; i++) {
            assert(fread(one, sizeof one, 1, pf) == 1);
            for (int k = 1; k < ITEM_COUNT; k++) g.inventory[k] = 100000;
            gameSee(&g, one[1], one[2]);
            if (!gameBuild(&g, one[0], one[1], one[2], one[3])) {
                fprintf(stderr, "refused: sector %d tool %d at %d,%d\n", sector, one[0], one[1], one[2]);
                refused++;
            }
        }
        fclose(pf);
        assert(!refused);
    }
}

static void testRules(void) {
    // Guardians: the effect of the wave makes them tougher, and every filtered group finds its spawn
    int guardians = 0, filtered = 0;
    for (int sector = 0; sector < 29; sector++)          // the named ones, counted in the game's maps
        for (int k = 0; k < SECTORS[sector].groups; k++) {
            guardians += SECTORS[sector].group[k].effect == STATUS_BOSS;
            filtered += SECTORS[sector].group[k].sx >= 0;
        }
    printf("guardian groups: %d, groups tied to one spawn: %d\n", guardians, filtered);
    assert(guardians == 42 && filtered == 397);
    assert(unitHealth(UNIT_FORTRESS, STATUS_BOSS) == unitHealth(UNIT_FORTRESS, STATUS_NONE) * 1.5f);

    // the duo takes graphite and silicon, and reaches further with graphite
    flat(64, 32);
    assert(gameBuild(&g, TOOL_DUO, 30, 16, 0) && gameBuild(&g, TOOL_CONVEYOR, 29, 16, DIR_EAST));
    g.conveyors[0].count = 1; g.conveyors[0].pos[0] = 1; g.conveyors[0].item[0] = ITEM_GRAPHITE;
    gameTick(&g);
    assert(g.defenses[0].ammo == 4 && g.defenses[0].item == ITEM_GRAPHITE);
    g.units[g.unitCount++] = (Unit){.type = UNIT_DAGGER, .hp = 1000, .x = 30.5f + 21, .y = 16.5f, .reload = 100000};
    float was = g.defenses[0].angle;
    gameTick(&g);
    assert(g.defenses[0].angle != was && fabsf(g.defenses[0].angle - was) < 0.18f);   // it turns, 10 degrees a tick
    assert(g.defenses[0].ammo == 4);                                                 // not aimed yet
    run(30);
    assert(g.defenses[0].ammo < 4);                                                  // 21 tiles: graphite range

    // a unit shoots what matters most, but a wall in the way takes the hit
    flat(64, 32);
    assert(gameBuild(&g, TOOL_DUO, 40, 16, 0) && gameBuild(&g, TOOL_CONVEYOR, 46, 16, DIR_EAST));
    g.defenses[0].ammo = 0;
    g.units[g.unitCount++] = (Unit){.type = UNIT_DAGGER, .hp = 1000, .x = 50.5f, .y = 16.5f};
    run(60);
    assert(g.damage[16 * 64 + 40] > 0 && g.damage[16 * 64 + 46] == 0);               // past the belt, on the turret
    assert(gameBuild(&g, TOOL_WALL, 43, 16, 0));
    run(1);
    g.bulletCount = 0;                                                               // shots already on their way
    g.units[0].x = 50.5f; g.units[0].y = 16.5f; g.units[0].reload = 0;
    float duo = g.damage[16 * 64 + 40];
    run(60);
    assert(g.damage[16 * 64 + 43] > 0 && g.damage[16 * 64 + 40] == duo);

    // walkers cross a belt; legs step over a wall
    flat(64, 32);
    for (int y = 0; y < 32; y++) assert(gameBuild(&g, TOOL_WALL, 30, y, 0));
    g.units[g.unitCount++] = (Unit){.type = UNIT_ATRAX, .hp = 1000, .x = 40.5f, .y = 16.5f, .reload = 100000};
    g.units[g.unitCount++] = (Unit){.type = UNIT_DAGGER, .hp = 1000, .x = 40.5f, .y = 18.5f, .reload = 100000};
    run(60 * 20);
    printf("behind a wall: atrax at %.1f, dagger at %.1f\n", g.units[0].x, g.units[1].x);
    assert(g.units[0].x < 29 && g.units[1].x > 30.9f);

    // deep water is only crossed when there is no other way
    static uint8_t lake[64 * 32];
    for (int y = 0; y < 32; y++) lake[y * 64 + 30] = y == 2 ? 0 : 0xc0;
    gameInit(&g, 64, 32, 4, 16, lake);
    g.waveTimer = 1 << 30;
    g.units[g.unitCount++] = (Unit){.type = UNIT_DAGGER, .hp = 1000, .x = 40.5f, .y = 16.5f, .reload = 100000};
    run(2);
    assert(g.dist[16 * 64 + 40] < 1000);                        // round by the ford
    lake[2 * 64 + 30] = 0xc0;
    gameInit(&g, 64, 32, 4, 16, lake);
    g.waveTimer = 1 << 30;
    g.units[g.unitCount++] = (Unit){.type = UNIT_DAGGER, .hp = 1000, .x = 40.5f, .y = 16.5f, .reload = 100000};
    run(2);
    assert(g.dist[16 * 64 + 40] > 6000 && g.dist[16 * 64 + 40] != NO_PATH);

    // eight units of a kind, no more
    flat(64, 32);
    assert(gameBuild(&g, TOOL_FACTORY, 30, 16, 0) && gameBuild(&g, TOOL_GENERATOR, 29, 16, 0));
    for (int i = 0; i < 4000; i++) {
        g.defenses[0].held[ITEM_SILICON] = 20; g.defenses[0].held[ITEM_LEAD] = 20; g.defenses[1].ammo = 10;
        g.defenses[0].progress = 1e9f;
        gameTick(&g);
    }
    assert(g.allyCount == UNIT_CAP);

    // an enemy factory feeding a reconstructor: nothing for two minutes, then upgraded units
    flat(64, 32);
    g.healthScale = 1;
    gameAddFoe(&g, 40, 18, 3, FOE_FACTORY, 10000, 0);
    gameAddFoe(&g, 43, 18, 3, FOE_RECONSTRUCTOR, 10000, 0);
    uint16_t made[19] = {40, 18, UNIT_DAGGER, 900, 46, 17, 1, 43, 18, UNIT_MACE, 600};
    gameAddMaker(&g, made);
    assert(g.makerCount == 1);
    run(7200 + 899);
    assert(g.unitCount == 0);
    run(2);
    assert(g.unitCount == 1 && g.units[0].type == UNIT_MACE);
    FILE *f = tmpfile();                                     // a save keeps the factory going
    run(500);
    int made_so_far = g.foes[0].reload;
    assert(made_so_far > 0 && gameSave(&g, f));
    rewind(f);
    g.foes[0].reload = -7200;
    assert(gameLoad(&g, f) && g.foes[0].reload == made_so_far);
    fclose(f);
    gameAddFoe(&g, 50, 8, 1, FOE_OTHER, 100, 0);
    g.foes[1].hp = 0.5f;
    for (int i = 0; i < g.foeCount; i++) if (g.foes[i].type == FOE_RECONSTRUCTOR) {   // destroy it
        g.foes[i] = g.foes[--g.foeCount];
        for (int y = 16; y <= 18; y++) for (int x = 43; x <= 45; x++) g.foeAt[y * 64 + x] = 0;
        g.foeAt[8 * 64 + 50] = i + 1;
        break;
    }
    g.unitCount = 0;
    run(400);
    assert(g.unitCount == 1 && g.units[0].type == UNIT_DAGGER);

    // menders heal the base, repair points the units
    flat(64, 32);
    gameAddFoe(&g, 40, 17, 2, FOE_MEND, 320, 0);
    gameAddFoe(&g, 44, 16, 1, FOE_OTHER, 1000, 0);
    gameAddFoe(&g, 40, 20, 2, FOE_BIGREPAIR, 200, 0);
    g.foes[1].hp = 100;
    g.units[g.unitCount++] = (Unit){.type = UNIT_DAGGER, .hp = 10, .x = 41, .y = 22, .reload = 100000};
    run(30);
    assert(g.units[0].hp > 90);
    run(250);
    assert(g.foes[1].hp == 210);                             // 11% of 1000

    // a shield stops your shots, and gives way once it has soaked up enough
    flat(64, 32);
    gameAddFoe(&g, 45, 17, 3, FOE_SHIELD, 100000, 0);
    gameAddFoe(&g, 38, 16, 1, FOE_OTHER, 100000, 0);          // inside the shield
    assert(gameBuild(&g, TOOL_DUO, 30, 16, 0));
    g.defenses[0].ammo = 30;
    run(120);
    assert(g.foes[1].hp == 100000 && g.foes[0].angle > 0);
    for (int t = 0; t < 1200; t++) { g.defenses[0].ammo = 30; run(1); }
    assert(!g.foes[0].reload && g.foes[1].hp == 100000);     // one duo never gets through
    g.foes[0].angle = 1000;                                  // as if heavier guns had been at it
    for (int t = 0; t < 60 && !g.foes[0].reload; t++) { g.defenses[0].ammo = 30; run(1); }
    assert(g.foes[0].reload);
    g.defenses[0].ammo = 30;
    run(120);
    assert(g.foes[1].hp < 100000);
}

// the big drills and the generators: fed, they mine and make power
static void testErekirWorks(void) {
    // a build tower finishes what the drone is too far from
    field();
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 100000;
    build(TOOL_BUILDTOWER, 40, 40, 0);
    g.timed = true;
    build(TOOL_SHOCKTOWER, 45, 40, 0);
    assert(!gameReady(&g, 40 * 64 + 45));
    for (int t = 0; t < 3000 && !gameReady(&g, 40 * 64 + 45); t++) {
        g.fluid[40 * 64 + 40] = FLUID_NITROGEN; g.liquid[40 * 64 + 40] = 10;
        g.defenses[g.index[40 * 64 + 40]].item = 1000;
        gameTick(&g);
    }
    assert(gameReady(&g, 40 * 64 + 45));
    field();
    uint8_t *ground = (uint8_t *)g.tiles;
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 100000;
    for (int y = 30 - 2; y <= 30; y++) ground[y * 64 + 27] = 0x80 | ITEM_BERYLLIUM;      // a wall face for each
    for (int y = 40 - 2; y <= 40; y++) ground[y * 64 + 23] = 0x80;
    for (int y = 50 - 4; y <= 50; y++)
        for (int x = 20; x < 25; x++) ground[y * 64 + x] = ITEM_BERYLLIUM;
    build(TOOL_LBORE, 20, 30, 0);
    build(TOOL_LCRUSHER, 20, 40, 0);
    build(TOOL_ERUPTION, 20, 50, 0);
    build(TOOL_CHEMGEN, 40, 30, 0);
    build(TOOL_FLUXGEN, 40, 45, 0);
    for (int t = 0; t < 1500; t++) {
        int at[3] = {30 * 64 + 20, 40 * 64 + 20, 50 * 64 + 20};
        for (int i = 0; i < 3; i++) {
            g.fluid[at[i]] = FLUID_HYDROGEN; g.liquid[at[i]] = 10;
            g.defenses[g.index[at[i]]].angle = 1;
        }
        Defense *chem = &g.defenses[g.index[30 * 64 + 40]];
        chem->held[0] = chem->held[1] = 500;
        for (int k = 0; k < g.defenseCount; k++) g.damage[g.defenses[k].y * 64 + g.defenses[k].x] = 0;
        gameTick(&g);
        for (int i = 0; i < 3; i++) g.defenses[g.index[at[i]]].angle = 1;
    }
    for (int i = 0; i < 3; i++) {
        int cell = (30 + 10 * i) * 64 + 20;
        if (!g.defenses[g.index[cell]].ammo) fprintf(stderr, "big drill %d mined nothing\n", i);
        assert(g.defenses[g.index[cell]].ammo);
    }
    assert(g.defenses[g.index[30 * 64 + 40]].held[0] < 500);          // the chamber burnt what it was given
}

// a constructor's wall rides the conveyor to the deconstructor, which gives its materials back
static void testPayloads(void) {
    field();
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 100000;
    build(TOOL_CONSTRUCTOR, 20, 30, 0);
    build(TOOL_PAYCONVEYOR, 23, 30, 0);
    build(TOOL_SDECONSTRUCTOR, 26, 30, 0);
    Defense *make = &g.defenses[g.index[30 * 64 + 20]], *apart = &g.defenses[g.index[30 * 64 + 26]];
    int wall = gameBuildChoice(CELL_CONSTRUCTOR, 0);
    for (int i = 1; i < ITEM_COUNT; i++) make->held[i] = BLOCKS[wall].cost[i];
    int back = 0;
    for (int t = 0; t < 3000 && !back; t++) {
        make->item = apart->item = 1000;                 // powered
        gameTick(&g);
        make->item = apart->item = 1000;
        for (int i = 1; i < ITEM_COUNT; i++) back += apart->held[i];
    }
    assert(back > 0);
}

static void ally(int type, float x, float y) {
    g.order[g.allyCount] = ORDER_MOVE; g.orderX[g.allyCount] = x; g.orderY[g.allyCount] = y; g.chosen[g.allyCount] = 0;
    g.allies[g.allyCount++] = (Unit){.type = type, .x = x, .y = y, .hp = unitHealth(type, 0)};
}
static void testGround(void) {
    // hot rock powers a thermal generator, and only there can it be built
    field();
    assert(!gameCanBuild(&g, TOOL_THERMAL, 20, 30));
    for (int k = 0; k < 4; k++) g.hot[(29 + k / 2) * 64 + 20 + k % 2] = 10;
    build(TOOL_THERMAL, 20, 30, 0);
    build(TOOL_BATTERY, 22, 30, 0);
    run(600);
    assert(at(22, 30)->progress > 100);
    // a diode passes that charge on, one way only
    build(TOOL_DIODE, 23, 30, 0);
    build(TOOL_BATTERY, 24, 30, 0);
    run(120);
    assert(at(24, 30)->progress > 50);
    at(22, 30)->progress = 0;
    gameRemove(&g, 20, 30);
    run(600);
    float ahead = at(24, 30)->progress;
    run(120);
    assert(at(24, 30)->progress == ahead && at(22, 30)->progress == 0);

    // Erekir's fog: nothing is built in the dark, a radar opens it up
    field();
    int plain = g.sector;
    while (!SECTORS[g.sector].fog) g.sector++;
    static uint8_t bare[200 * 200];
    gameInit(&g, 200, 200, 4, 4, bare);
    while (!SECTORS[g.sector].fog) g.sector++;
    for (int i = 1; i < ITEM_COUNT; i++) g.inventory[i] = 3000;
    g.waveTimer = 1 << 30;
    run(30);
    g.areaX0 = g.areaY0 = 0; g.areaX1 = g.areaY1 = 200;     // no script holds any of it back
    assert(gameSighted(&g, 10, 10) && !gameSeen(&g, 150, 150) && !gameCanBuild(&g, TOOL_DUO, 150, 150));
    build(TOOL_RADAR, 30, 30, 0);
    build(TOOL_SOLAR, 31, 30, 0);
    for (int i = 0; i < 20; i++) build(TOOL_SOLAR, 31 + i % 5, 29 - i / 5, 0);
    run(2000);
    assert(at(30, 30)->progress > 0.9f && gameSeen(&g, 60, 30));
    g.sector = plain;

    // a sector's weather comes and goes on its schedule
    field();
    int back = g.sector;
    for (g.sector = 0; g.sector < 98; g.sector++) {
        for (int i = 0; i < 4; i++) g.weatherWait[i] = 1;
        run(2);
        if (gameWeather(&g)) break;
    }
    assert(g.sector < 98 && g.sky);
    run(200000);
    g.sector = back;

    // a schematic keeps facings, settings and bridge links, and turns
    field();
    build(TOOL_CONVEYOR, 20, 30, DIR_EAST);
    build(TOOL_SORTER, 21, 30, 0);
    gameConfigure(&g, 21, 30, ITEM_LEAD);
    build(TOOL_BRIDGE, 20, 31, 0);
    build(TOOL_BRIDGE, 23, 31, 0);
    build(TOOL_DUO, 22, 30, 0);
    static Schematic plan;
    assert(gameCopy(&g, 23, 31, 20, 30, &plan) == 5 && plan.w == 4 && plan.h == 2);
    assert(gamePaste(&g, &plan, 20, 40) == 5);
    assert(g.conveyors[g.index[40 * 64 + 20]].dir == DIR_EAST && at(21, 40)->ammo == ITEM_LEAD && at(20, 41)->ammo == 41 * 64 + 23 + 1);
    gameTurnSchematic(&plan);
    assert(plan.w == 2 && plan.h == 4 && gamePaste(&g, &plan, 40, 30) == 5);
    assert(g.conveyors[g.index[30 * 64 + 41]].dir == DIR_SOUTH && g.kind[31 * 64 + 41] == CELL_SORTER
           && at(40, 30)->ammo == 33 * 64 + 40 + 1);

    // logic: a processor reads, computes, writes to a cell, a message, a display and a switch
    field();
    build(TOOL_MICRO, 10, 10, 0);
    build(TOOL_MEMCELL, 12, 10, 0);
    build(TOOL_MESSAGE, 13, 10, 0);
    build(TOOL_DISPLAY, 14, 12, 0);
    build(TOOL_SWITCH, 10, 12, 0);
    build(TOOL_CONVEYOR, 11, 14, DIR_EAST);
    Proc *p = gameProc(&g, 10 * 64 + 10);
    assert(p);
    assert(gameProcLink(&g, p, 10 * 64 + 12) && gameProcLink(&g, p, 10 * 64 + 13) && gameProcLink(&g, p, 12 * 64 + 14)
           && gameProcLink(&g, p, 12 * 64 + 10) && gameProcLink(&g, p, 14 * 64 + 11) && !gameProcLink(&g, p, 40 * 64 + 40));
    gameProcCode(p, "set i 0\n"
                    "loop:\n"
                    "op add i i 1\n"
                    "jump loop lessThan i 5   # five times\n"
                    "write i cell1 3\n"
                    "read back cell1 3\n"
                    "op mul twice back 2\n"
                    "write twice cell1 4\n"
                    "print \"sum {0} of \"\n"
                    "format twice\n"
                    "print @copper\n"
                    "printflush message1\n"
                    "draw clear 0 0 0\n"
                    "draw color 255 0 0 255\n"
                    "draw rect 10 10 20 20\n"
                    "drawflush display1\n"
                    "control enabled switch1 1\n"
                    "control enabled conveyor1 0\n"
                    "getlink first 0\n"
                    "sensor where first @x\n"
                    "write where cell1 5\n"
                    "stop\n");
    run(120);
    int size;
    double *mem = gameMemory(&g, 10 * 64 + 12, &size);
    assert(size == 64 && mem[3] == 5 && mem[4] == 10 && mem[5] == 12);
    assert(!strcmp(gameMessage(&g, 10 * 64 + 13)->text, "sum 10 of copper"));
    Screen *screen = gameScreen(&g, 12 * 64 + 14);
    assert(screen->pixel[(79 - 15) * 80 + 15] == 0xf800 && screen->pixel[0] == 0);
    assert(at(10, 12)->item == 1 && g.off[14 * 64 + 11]);
    FILE *kept = tmpfile();
    assert(gameSave(&g, kept));
    rewind(kept);
    field();
    assert(gameLoad(&g, kept));
    fclose(kept);
    p = gameProc(&g, 10 * 64 + 10);
    assert(p->linkCount == 5 && strstr(p->code, "write i cell1 3") && gameMemory(&g, 10 * 64 + 12, &size)[4] == 10);
    // a schematic carries the program and its links
    static Schematic logicPlan;
    gameCopy(&g, 10, 9, 17, 14, &logicPlan);
    gamePaste(&g, &logicPlan, 10, 29);
    Proc *copy = gameProc(&g, 30 * 64 + 10);
    assert(copy && copy->linkCount == 5 && !strcmp(copy->code, p->code));
    gameRemove(&g, 10, 10);
    run(5);
    assert(!g.off[14 * 64 + 11]);

    // logic drives a unit: it goes to the ore, digs it and brings it to the core
    field();
    ally(UNIT_MONO, 20.5f, 20.5f);
    build(TOOL_MICRO, 10, 10, 0);
    p = gameProc(&g, 10 * 64 + 10);
    gameProcCode(p, "ubind @mono\n"
                    "ucontrol flag 7\n"
                    "sensor f @unit @flag\n"
                    "ucontrol move 30 30\n"
                    "ucontrol within 30 30 3 there\n"
                    "uradar ally any any distance 0 1 other\n"
                    "end\n");
    run(600);
    assert(g.allyFlag[0] == 7 && g.allyLogic[0] && hypotf(g.allies[0].x - 30.5f, g.allies[0].y - (g.h - 30.5f)) < 3);

    // a dagger set in deep water drowns
    field();
    static uint8_t deep[64 * 64];
    memset(deep, 0xc0, sizeof deep);
    g.tiles = deep;
    ally(UNIT_DAGGER, 30, 30);
    run(150);
    assert(g.allyCount == 1);
    run(150);
    assert(!g.allyCount);
}
static void testAbilities(void) {
    // a nova mends those around it, a pulsar gives them a shield
    field();
    ally(UNIT_NOVA, 30, 30);
    ally(UNIT_DAGGER, 31, 30);
    ally(UNIT_PULSAR, 30, 31);
    g.allies[1].hp = 10;
    run(700);
    assert(g.allies[1].hp > 30 && g.allies[1].shield == 40);

    // a quasar's bubble grows and stops a shot coming in
    field();
    ally(UNIT_QUASAR, 30, 30);
    run(600);
    float full = g.allies[0].shield;
    assert(full > 200);
    g.bullets[g.bulletCount++] = (Bullet){.x = 38, .y = 30, .vx = -1, .ttl = 40, .damage = 50, .enemy = true, .target = -1};
    run(3);
    assert(!g.bulletCount && g.allies[0].shield < full && g.allies[0].hp == unitHealth(UNIT_QUASAR, 0));

    // burning goes on after the hit; a navanax keeps a mender from working
    field();
    ally(UNIT_DAGGER, 30, 30);
    g.allies[0].burn = 100;
    run(100);
    assert(g.allies[0].hp < unitHealth(UNIT_DAGGER, 0) - 15 && !g.allies[0].burn);

    // a mega carries a unit, then a turret with its ammunition, elsewhere
    field();
    ally(UNIT_DAGGER, 30.5f, 30.5f);
    ally(UNIT_MEGA, 30.5f, 30.5f);
    g.chosen[1] = 1;
    gamePickUp(&g);
    assert(g.allyCount == 1 && g.allies[0].type == UNIT_MEGA && gameCarried(&g, 0) == 1);
    g.allies[0].x = 40.5f; g.chosen[0] = 1;
    gameSetDown(&g);
    assert(g.allyCount == 2 && g.allies[1].type == UNIT_DAGGER && g.allies[1].x == 40.5f && !gameCarried(&g, 0));
    build(TOOL_DUO, 20, 20, 0);
    g.todo[20 * 64 + 20] = 0;
    at(20, 20)->held[ITEM_COPPER] = 7;
    g.damage[20 * 64 + 20] = 30;
    int copper = g.inventory[ITEM_COPPER];
    g.allies[0].x = 20.5f; g.allies[0].y = 20.5f;
    gamePickUp(&g);
    assert(!g.kind[20 * 64 + 20] && gameCarried(&g, 0) == 1);
    g.allies[0].x = 25.5f;
    gameSetDown(&g);
    assert(g.kind[20 * 64 + 25] == CELL_DUO && at(25, 20)->held[ITEM_COPPER] == 7 && g.damage[20 * 64 + 25] == 30
           && !g.todo[20 * 64 + 25] && g.inventory[ITEM_COPPER] == copper);
}
