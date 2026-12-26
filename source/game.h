// Game rules of the port, free of any 3DS code so they can be tested on a PC.
// Values taken from Mindustry (GPL-3.0). This file is GPL-3.0 too.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum { ITEM_NONE, ITEM_COPPER, ITEM_LEAD, ITEM_SAND, ITEM_COAL, ITEM_SCRAP, ITEM_GRAPHITE, ITEM_METAGLASS, ITEM_SILICON, ITEM_TITANIUM, ITEM_THORIUM,
       ITEM_PLASTANIUM, ITEM_PHASE, ITEM_SURGE, ITEM_PYRATITE, ITEM_BLAST, ITEM_SPORE,
       ITEM_BERYLLIUM, ITEM_TUNGSTEN, ITEM_OXIDE, ITEM_CARBIDE, ITEM_COUNT };
enum { FLUID_NONE, FLUID_WATER, FLUID_OIL, FLUID_SLAG, FLUID_CRYO, FLUID_HYDROGEN, FLUID_OZONE, FLUID_CYANOGEN, FLUID_NITROGEN, FLUID_ARKYCITE, FLUID_COUNT };
// Low bits of a map tile: the ore. 0x20: the liquid is oil, 0x40: liquid, 0x80: nothing can be built.
#define TILE_ITEM 0x1f
#define TILE_VENT 31               // in the item bits: a steam vent, nothing to mine
static inline int tileOre(uint8_t t) { return (t & TILE_ITEM) == TILE_VENT ? 0 : t & TILE_ITEM; }
#define TILE_OIL 0x20
// One bit per block: more than fit in one number.
#define TOOL_WORDS 8
#define OLD_TOOL_WORDS 5          // how wide the bit sets were in files of up to 160 blocks
typedef struct { uint32_t word[TOOL_WORDS]; } Bits;
static inline bool bitHas(const Bits *b, int tool) { return b->word[tool / 32] >> (tool % 32) & 1; }
static inline void bitSet(Bits *b, int tool) { b->word[tool / 32] |= 1u << (tool % 32); }
static inline void bitClear(Bits *b, int tool) { b->word[tool / 32] &= ~(1u << (tool % 32)); }
enum { UNIT_DAGGER, UNIT_MACE, UNIT_FLARE, UNIT_CRAWLER,
       UNIT_ZENITH, UNIT_NOVA, UNIT_ATRAX, UNIT_SPIROCT,
       UNIT_FORTRESS, UNIT_HORIZON, UNIT_PULSAR, UNIT_POLY, UNIT_MEGA, UNIT_QUAD, UNIT_OCT, UNIT_QUASAR, UNIT_VELA,
       UNIT_CORVUS, UNIT_ANTUMBRA, UNIT_ECLIPSE, UNIT_SCEPTER, UNIT_REIGN, UNIT_ARKYID, UNIT_TOXOPID, UNIT_RISSO,
       UNIT_MINKE, UNIT_BRYDE, UNIT_SEI, UNIT_OMURA, UNIT_RETUSA, UNIT_OXYNOE, UNIT_CYERCE, UNIT_AEGIRES,
       UNIT_NAVANAX, UNIT_MONO, UNIT_STELL, UNIT_ELUDE, UNIT_MERUI, UNIT_AVERT, UNIT_LOCUS, UNIT_CLEROI, UNIT_PRECEPT, UNIT_ANTHICUS, UNIT_OBVIATE, UNIT_VANQUISH, UNIT_CONQUER, UNIT_QUELL, UNIT_DISRUPT, UNIT_TECTA, UNIT_COLLARIS };                      // in the order of gen_blocks.py
#include "blocks_gen.h"
#include "sectors_gen.h"
#include "sounds_gen.h"

#define MAX_SIDE 600
#define MAX_CONVEYORS 4096
#define MAX_DRILLS 512
#define CONVEYOR_CAPACITY 3

enum { TOOL_CONVEYOR, TOOL_DRILL, TOOL_DUO, TOOL_WALL, TOOL_ROUTER, TOOL_JUNCTION,
       TOOL_BIGWALL, TOOL_SCATTER, TOOL_SCORCH, TOOL_PRESS, TOOL_PDRILL,
       TOOL_NODE, TOOL_GENERATOR, TOOL_MENDER,
       TOOL_PUMP, TOOL_CONDUIT, TOOL_LROUTER, TOOL_LJUNCTION, TOOL_STEAM, TOOL_KILN, TOOL_SMELTER,
       TOOL_HAIL, TOOL_SALVO, TOOL_FACTORY,
       TOOL_LDRILL, TOOL_TIWALL, TOOL_TIBIG, TOOL_THWALL, TOOL_THBIG, TOOL_ARC, TOOL_LANCER, TOOL_RIPPLE, TOOL_FUSE,
       TOOL_AIR, TOOL_ADDITIVE, TOOL_MULTI,
       TOOL_TICONVEYOR, TOOL_BRIDGE, TOOL_SORTER, TOOL_INVSORTER, TOOL_OVERFLOW, TOOL_UNDERFLOW, TOOL_DISTRIBUTOR,
       TOOL_CONTAINER, TOOL_VAULT, TOOL_UNLOADER, TOOL_BCONDUIT, TOOL_BATTERY, TOOL_BIGBATTERY, TOOL_BIGNODE, TOOL_SOLAR,
       TOOL_WAVE, TOOL_TSUNAMI, TOOL_PARALLAX, TOOL_SEGMENT, TOOL_SWARMER, TOOL_CYCLONE, TOOL_SPECTRE, TOOL_MELTDOWN, TOOL_FORESHADOW, TOOL_MINE, TOOL_DOOR, TOOL_BIGDOOR, TOOL_SCWALL, TOOL_SCBIG, TOOL_PLWALL, TOOL_PLBIG, TOOL_SUWALL, TOOL_SUBIG, TOOL_PHWALL, TOOL_PHBIG, TOOL_MENDPRO, TOOL_OVERDRIVE, TOOL_DOME, TOOL_FORCE, TOOL_REPAIR, TOOL_REPAIRTURRET, TOOL_EXTRACTOR, TOOL_COMPRESSOR, TOOL_SURGE, TOOL_WEAVER,
       TOOL_PYRATITE, TOOL_BLASTMIXER, TOOL_CULTIVATOR, TOOL_SPOREPRESS, TOOL_CENTRIFUGE, TOOL_MULTIPRESS, TOOL_CRUCIBLE, TOOL_PULVERIZER, TOOL_MELTER, TOOL_SEPARATOR, TOOL_DISASSEMBLER, TOOL_CRYOMIXER, TOOL_INCINERATOR, TOOL_RPUMP, TOOL_IPUMP, TOOL_WEXTRACTOR, TOOL_LCONTAINER, TOOL_LTANK, TOOL_PCONDUIT, TOOL_PLCONDUIT, TOOL_PHCONDUIT, TOOL_BLASTDRILL, TOOL_PHBRIDGE, TOOL_ARMORED, TOOL_DIFF, TOOL_RTG, TOOL_REACTOR, TOOL_IMPACT, TOOL_BIGSOLAR, TOOL_SURGETOWER, TOOL_SCHUGE, TOOL_SCGIANT, TOOL_NAVAL, TOOL_EXPONENTIAL, TOOL_TETRATIVE, TOOL_FOUNDATION, TOOL_NUCLEUS, TOOL_ADVPAD, TOOL_LANDPAD, TOOL_ACCELERATOR, TOOL_MASSDRIVER, TOOL_STACK, TOOL_DUCT, TOOL_DROUTER, TOOL_DBRIDGE, TOOL_DOVERFLOW, TOOL_BORE, TOOL_CRUSHER, TOOL_CONDENSER, TOOL_BEAMNODE, TOOL_BEWALL, TOOL_BEBIG, TOOL_BREACH, TOOL_ARCFURNACE, TOOL_TANKFAB, TOOL_RCONDUIT, TOOL_VCONDENSER, TOOL_IMPACTDRILL, TOOL_TUWALL, TOOL_TUBIG, TOOL_DIFFUSE, TOOL_SHIPFAB, TOOL_MECHFAB, TOOL_ELECTROLYZER, TOOL_TANKREFAB, TOOL_MECHREFAB, TOOL_SHIPREFAB, TOOL_ERPUMP, TOOL_OXIDATION, TOOL_EHEATER, TOOL_SLAGHEATER, TOOL_PHASEHEATER, TOOL_HEATREDIRECTOR, TOOL_SMALLREDIRECTOR, TOOL_HEATROUTER, TOOL_CARBIDE, TOOL_SURGECRUCIBLE, TOOL_PHASESYNTH, TOOL_CONCENTRATOR, TOOL_CYANOGEN, TOOL_SUBLIMATE, TOOL_TITAN, TOOL_DISPERSE, TOOL_AFFLICT, TOOL_LUSTRE, TOOL_SCATHE, TOOL_SMITE, TOOL_MALIGN, TOOL_PRIMEREFAB, TOOL_TANKASSEMBLER, TOOL_SHIPASSEMBLER, TOOL_MECHASSEMBLER, TOOL_ASMMODULE, TOOL_BLASTDOOR, TOOL_ERSUWALL, TOOL_ERSUBIG, TOOL_SHIELDWALL, TOOL_CAWALL, TOOL_CABIG, TOOL_ERLJUNCTION, TOOL_ERBCONDUIT, TOOL_ERLROUTER, TOOL_ERLCONTAINER, TOOL_ERLTANK, TOOL_ERCONTAINER, TOOL_ERVAULT, TOOL_DUNLOADER, TOOL_SLAGINCINERATOR, TOOL_ADUCT, TOOL_SURGEBELT, TOOL_SURGEROUTER, TOOL_DUNDERFLOW, TOOL_LBORE, TOOL_ERUPTION, TOOL_LCRUSHER, TOOL_CHEMGEN, TOOL_PYROGEN, TOOL_FLUXGEN, TOOL_NEOGEN, TOOL_BEAMTOWER, TOOL_BEAMLINK, TOOL_UNITTOWER, TOOL_REGEN, TOOL_BUILDTOWER, TOOL_SHOCKTOWER, TOOL_CITADEL, TOOL_ACROPOLIS, TOOL_PAYCONVEYOR, TOOL_PAYROUTER, TOOL_PAYDRIVER, TOOL_LPAYDRIVER, TOOL_LOADPAY, TOOL_UNLOADPAY, TOOL_CONSTRUCTOR, TOOL_LCONSTRUCTOR, TOOL_SDECONSTRUCTOR, TOOL_DECONSTRUCTOR, TOOL_CARGOLOADER, TOOL_CARGOPOINT, TOOL_THERMAL, TOOL_DIODE, TOOL_RADAR, TOOL_MESSAGE, TOOL_SWITCH, TOOL_MICRO, TOOL_LOGIC, TOOL_HYPER, TOOL_MEMCELL, TOOL_MEMBANK, TOOL_DISPLAY, TOOL_BIGDISPLAY, TOOL_RMESSAGE,
       TOOL_COUNT };
enum { DIR_EAST, DIR_SOUTH, DIR_WEST, DIR_NORTH };   // screen directions
enum { CELL_EMPTY, CELL_CONVEYOR, CELL_DRILL, CELL_DUO, CELL_WALL, CELL_ROUTER, CELL_JUNCTION,
       CELL_BIGWALL, CELL_SCATTER, CELL_SCORCH, CELL_PRESS, CELL_PDRILL,
       CELL_NODE, CELL_GENERATOR, CELL_MENDER,
       CELL_PUMP, CELL_CONDUIT, CELL_LROUTER, CELL_LJUNCTION, CELL_STEAM, CELL_KILN, CELL_SMELTER,
       CELL_HAIL, CELL_SALVO, CELL_FACTORY,
       CELL_LDRILL, CELL_TIWALL, CELL_TIBIG, CELL_THWALL, CELL_THBIG, CELL_ARC, CELL_LANCER, CELL_RIPPLE, CELL_FUSE,
       CELL_AIR, CELL_ADDITIVE, CELL_MULTI,
       CELL_TICONVEYOR, CELL_BRIDGE, CELL_SORTER, CELL_INVSORTER, CELL_OVERFLOW, CELL_UNDERFLOW, CELL_DISTRIBUTOR,
       CELL_CONTAINER, CELL_VAULT, CELL_UNLOADER, CELL_BCONDUIT, CELL_BATTERY, CELL_BIGBATTERY, CELL_BIGNODE, CELL_SOLAR,
       CELL_WAVE, CELL_TSUNAMI, CELL_PARALLAX, CELL_SEGMENT, CELL_SWARMER, CELL_CYCLONE, CELL_SPECTRE, CELL_MELTDOWN, CELL_FORESHADOW, CELL_MINE, CELL_DOOR, CELL_BIGDOOR, CELL_SCWALL, CELL_SCBIG, CELL_PLWALL, CELL_PLBIG, CELL_SUWALL, CELL_SUBIG, CELL_PHWALL, CELL_PHBIG, CELL_MENDPRO, CELL_OVERDRIVE, CELL_DOME, CELL_FORCE, CELL_REPAIR, CELL_REPAIRTURRET, CELL_EXTRACTOR, CELL_COMPRESSOR, CELL_SURGE, CELL_WEAVER,
       CELL_PYRATITE, CELL_BLASTMIXER, CELL_CULTIVATOR, CELL_SPOREPRESS, CELL_CENTRIFUGE, CELL_MULTIPRESS, CELL_CRUCIBLE, CELL_PULVERIZER, CELL_MELTER, CELL_SEPARATOR, CELL_DISASSEMBLER, CELL_CRYOMIXER, CELL_INCINERATOR, CELL_RPUMP, CELL_IPUMP, CELL_WEXTRACTOR, CELL_LCONTAINER, CELL_LTANK, CELL_PCONDUIT, CELL_PLCONDUIT, CELL_PHCONDUIT, CELL_BLASTDRILL, CELL_PHBRIDGE, CELL_ARMORED, CELL_DIFF, CELL_RTG, CELL_REACTOR, CELL_IMPACT, CELL_BIGSOLAR, CELL_SURGETOWER, CELL_SCHUGE, CELL_SCGIANT, CELL_NAVAL, CELL_EXPONENTIAL, CELL_TETRATIVE, CELL_FOUNDATION, CELL_NUCLEUS, CELL_ADVPAD, CELL_LANDPAD, CELL_ACCELERATOR, CELL_MASSDRIVER, CELL_STACK, CELL_DUCT, CELL_DROUTER, CELL_DBRIDGE, CELL_DOVERFLOW, CELL_BORE, CELL_CRUSHER, CELL_CONDENSER, CELL_BEAMNODE, CELL_BEWALL, CELL_BEBIG, CELL_BREACH, CELL_ARCFURNACE, CELL_TANKFAB, CELL_RCONDUIT, CELL_VCONDENSER, CELL_IMPACTDRILL, CELL_TUWALL, CELL_TUBIG, CELL_DIFFUSE, CELL_SHIPFAB, CELL_MECHFAB, CELL_ELECTROLYZER, CELL_TANKREFAB, CELL_MECHREFAB, CELL_SHIPREFAB, CELL_ERPUMP, CELL_OXIDATION, CELL_EHEATER, CELL_SLAGHEATER, CELL_PHASEHEATER, CELL_HEATREDIRECTOR, CELL_SMALLREDIRECTOR, CELL_HEATROUTER, CELL_CARBIDE, CELL_SURGECRUCIBLE, CELL_PHASESYNTH, CELL_CONCENTRATOR, CELL_CYANOGEN, CELL_SUBLIMATE, CELL_TITAN, CELL_DISPERSE, CELL_AFFLICT, CELL_LUSTRE, CELL_SCATHE, CELL_SMITE, CELL_MALIGN, CELL_PRIMEREFAB, CELL_TANKASSEMBLER, CELL_SHIPASSEMBLER, CELL_MECHASSEMBLER, CELL_ASMMODULE, CELL_BLASTDOOR, CELL_ERSUWALL, CELL_ERSUBIG, CELL_SHIELDWALL, CELL_CAWALL, CELL_CABIG, CELL_ERLJUNCTION, CELL_ERBCONDUIT, CELL_ERLROUTER, CELL_ERLCONTAINER, CELL_ERLTANK, CELL_ERCONTAINER, CELL_ERVAULT, CELL_DUNLOADER, CELL_SLAGINCINERATOR, CELL_ADUCT, CELL_SURGEBELT, CELL_SURGEROUTER, CELL_DUNDERFLOW, CELL_LBORE, CELL_ERUPTION, CELL_LCRUSHER, CELL_CHEMGEN, CELL_PYROGEN, CELL_FLUXGEN, CELL_NEOGEN, CELL_BEAMTOWER, CELL_BEAMLINK, CELL_UNITTOWER, CELL_REGEN, CELL_BUILDTOWER, CELL_SHOCKTOWER, CELL_CITADEL, CELL_ACROPOLIS, CELL_PAYCONVEYOR, CELL_PAYROUTER, CELL_PAYDRIVER, CELL_LPAYDRIVER, CELL_LOADPAY, CELL_UNLOADPAY, CELL_CONSTRUCTOR, CELL_LCONSTRUCTOR, CELL_SDECONSTRUCTOR, CELL_DECONSTRUCTOR, CELL_CARGOLOADER, CELL_CARGOPOINT, CELL_THERMAL, CELL_DIODE, CELL_RADAR, CELL_MESSAGE, CELL_SWITCH, CELL_MICRO, CELL_LOGIC, CELL_HYPER, CELL_MEMCELL, CELL_MEMBANK, CELL_DISPLAY, CELL_BIGDISPLAY, CELL_RMESSAGE };   // always tool + 1
enum { STATE_PLAYING, STATE_WON, STATE_LOST };

#define DRILL_STORAGE 10
#define MAX_DEFENSES 2048
#define MAX_FOES 45056
#define MAX_CORES 32
#define MAX_ALLIES 48
#define UNIT_CAP 8                  // of each kind, with the first core
#define MAX_UNITS 384
#define MAX_SPAWNS 32
#define MAX_PENDING 4096
#define WEATHER_ENTRIES_MAX 4
enum { WEATHER_NONE, WEATHER_RAIN, WEATHER_SNOW, WEATHER_SAND, WEATHER_SPORES, WEATHER_MIST, WEATHER_KINDS };
#define FOG_CELL 2                  // tiles to a side of one square of fog
#define FOG_SIDE (MAX_SIDE / FOG_CELL)
#define BUILD_RANGE 27.5f
#define MAX_BULLETS 512
#define CORE_HEALTH 1100
#define NO_PATH 0xffffffffu

// Any block that is neither a conveyor nor a drill. Large ones keep their bottom-left tile.
// Power blocks: the generator holds coal in ammo, progress is the fuel left.
// A conduit keeps its direction in from. Kilns and smelters hold their two inputs in ammo and from,
// their output in item, and how well they are powered in angle. Turrets count cooling in from.
// The graphite press holds coal in ammo and graphite in item; scatter keeps its ammo type in item.
typedef struct {
    int x, y, ammo, reload;
    float angle;
    int item, from, next;                              // router: held item, round robin
    float progress;
    uint8_t queue[4][JUNCTION_CAPACITY], queued[4], wait[4][JUNCTION_CAPACITY];   // junction
    uint16_t held[ITEM_COUNT];                         // stores and factories with several inputs
} Defense;
// The wave effects of the game, numbered as in gen_sectors.py.
enum { STATUS_NONE, STATUS_BOSS, STATUS_FAST, STATUS_SLOW, STATUS_OVERDRIVE, STATUS_OVERCLOCK };
typedef struct { int type, reload; float x, y, hp, angle, vx, vy; int effect;
                 float shield, arc; uint16_t burn, melt, sap, zap, hype, aloft, sunk, slowed; } Unit;   // position and speed in tiles
typedef struct { float x, y, vx, vy, damage; int ttl, target; bool enemy, flame; int flak; float homing;
                 float splash, radius, fragDamage; int frags, pierce; uint8_t source; } Bullet;    // flak: 1 + FLAK index, -1 - HAIL_AMMO index; then heavy shells

// An enemy building, with its bottom-left tile.
enum { FOE_OTHER, FOE_WALL, FOE_CORE, FOE_MEND, FOE_SHIELD, FOE_REPAIR, FOE_BIGREPAIR, FOE_FACTORY,
       FOE_RECONSTRUCTOR, FOE_TURRET = 16 };                  // turrets: FOE_TURRET + FOE_TURRETS number
typedef struct { int x, y, size, type, sprite, reload; float hp, max, angle; } Foe;

// An enemy factory: what it makes, where the unit comes out and the reconstructors on the way.
#define MAX_MAKERS 128
#define MAX_MISSILES 32
typedef struct { float x, y, angle, tx, ty, hp; int kind, life; } Missile;     // Scathe's

#define MAX_CARGO 16
// What a carrier holds: one of your units (tool 0), or a block with its contents (tool: kind).
typedef struct { int owner, tool, dir; float damage, liquid; int fluid; Unit unit; Defense block; } Cargo;
#define MAX_PUDDLES 64
typedef struct { int cell; uint16_t fluid, ticks; } Puddle;
typedef struct { int cell, unit, ticks, x, y, stages, stage[3], better[3], time[3]; } Maker;

typedef struct {
    int x, y, dir, count;
    float pos[CONVEYOR_CAPACITY];      // 0 = entry, 1 = exit, sorted front first
    uint8_t item[CONVEYOR_CAPACITY];
} Conveyor;

typedef struct {
    int x, y;                          // bottom-left tile; covers x..x+1, y-1..y
    int item, ores, stored, dump, next, tool;
    float progress;
} Drill;

typedef struct {
    float x, y, vx, vy, angle, hp;     // position in tiles
    int reload, respawn, mineTimer, mineCell, carried, carriedItem;
} Drone;

// A schematic: blocks by their place from the top left corner of the rectangle copied.
#define SCHEMATIC_PARTS 160
#define SCHEMATIC_SIDE 32
typedef struct { uint16_t tool, config; int8_t x, y, lx, ly; uint8_t dir, link; } Part;
#define SCHEMATIC_CODE 8192         // the processors' links and programs: config is where theirs start, plus one
typedef struct { int count, w, h; Part part[SCHEMATIC_PARTS]; int used; char code[SCHEMATIC_CODE]; } Schematic;

// Campaign progress, shared by every sector.
typedef struct {
    Bits captured;                     // one bit per sector
    Bits researched;                   // one bit per block
    int reserve[2][ITEM_COUNT];        // brought back from captured sectors, one per planet
    int paid[TOOL_COUNT][ITEM_COUNT];  // partial research, as in the game
    Bits contested;                    // captured sectors under attack, one bit each
    uint16_t held[SECTOR_COUNT];       // turns since each sector was taken or defended
    int clock;                         // ticks played towards the next turn
    uint16_t produce[SECTOR_COUNT][ITEM_COUNT];    // items a minute each captured sector yields
} Progress;

// Something that was heard this frame, at a place in tiles; x < 0: everywhere.
#define MAX_HEARD 24
typedef struct { uint8_t id; float x, y; } Heard;

#include "logic.h"

typedef struct {
    int w, h, coreX, coreY;
    Bits unlocked;                     // blocks that may be built, one bit per tool
    const uint8_t *tiles;              // bit 7 solid, low bits item
    uint8_t kind[MAX_SIDE * MAX_SIDE];
    uint8_t hot[MAX_SIDE * MAX_SIDE];     // the heat of the floor, in twentieths (hot rock, magma rock)
    uint16_t index[MAX_SIDE * MAX_SIDE];
    Conveyor conveyors[MAX_CONVEYORS];
    Drill drills[MAX_DRILLS];
    int conveyorCount, drillCount;
    int inventory[ITEM_COUNT];
    float refund[ITEM_COUNT];          // fractions of items not yet given back
    uint32_t seed;                     // scatter inaccuracy
    Defense defenses[MAX_DEFENSES];
    Unit units[MAX_UNITS];
    Bullet bullets[MAX_BULLETS];
    int defenseCount, unitCount, bulletCount;
    Drone drone;
    float inputX, inputY;              // stick, -1..1
    bool mineOff;                      // the drone does not mine (build mode)
    float damage[MAX_SIDE * MAX_SIDE]; // taken by the building anchored on this tile
    float liquid[MAX_SIDE * MAX_SIDE]; // liquid held by the building anchored on this tile
    uint8_t fluid[MAX_SIDE * MAX_SIDE];    // FLUID_: which liquid
    uint8_t boost[MAX_SIDE * MAX_SIDE];    // overdrive, percent more; never saved
    int boostClock;
    uint32_t dist[MAX_SIDE * MAX_SIDE];// walking cost to the core
    int spawn[MAX_SPAWNS][2], spawnCount, sector;
    int wave, waveTimer, state, pathAge;
    int lastWave;                      // the wave to survive
    bool invaded;                      // defending a captured sector
    float healthScale, spawnScale, waveScale;          // difficulty
    float coreHealth;
    // the core's upgrades, and what goes to and comes from the other sectors
    int coreLevel, lastDriver;
    bool accelerated;
    int stock[ITEM_COUNT], sent[ITEM_COUNT], taken[ITEM_COUNT];    // the campaign reserve; launched; landed or spent
    int delivered[ITEM_COUNT], rate[ITEM_COUNT], rateClock;        // items reaching the core, a minute
    bool pathDirty;
    bool timed;                        // construction takes time, done by the drone
    uint16_t todo[MAX_SIDE * MAX_SIDE];// ticks of work left on the block anchored here
    uint8_t removing[MAX_SIDE * MAX_SIDE];   // the work is a demolition
    uint32_t pending[MAX_PENDING];     // anchors waiting to be built, oldest first
    int pendingCount, building;        // building: anchor being worked on, or -1
    // attack sectors: the enemy base, and the units made to destroy it
    Foe foes[MAX_FOES];
    uint16_t foeAt[MAX_SIDE * MAX_SIDE];     // foe number + 1
    Unit allies[MAX_ALLIES];
    Maker makers[MAX_MAKERS];
    int makerCount;
    int foeCount, allyCount, allyAge;
    bool hadCores, allyDirty;
    // the path searches run a little every tick, so that large maps do not freeze
    int search;                              // 0 none, 1 enemy paths, 2 your units' paths, 3 legs
    bool pathKnown, allyKnown, waterKnown;
    unsigned goalsDone;                      // the sector's objectives, one bit each
    int goalTicks[32], clockTicks;
    int areaX0, areaY0, areaX1, areaY1;      // the part of the map in play, ends excluded
    uint32_t fired;                          // the one-off scripts already run, one bit each
    bool hideGoals;
    int tutorial, tutorialCount;             // step shown (0: none) and what it has counted
    // command mode: what each of your units was told, and which are selected
    uint8_t order[MAX_ALLIES], chosen[MAX_ALLIES];
    Cargo cargo[MAX_CARGO];
    int cargoCount;
    uint8_t seen[FOG_SIDE * FOG_SIDE], sighted[FOG_SIDE * FOG_SIDE];   // fog of war
    int weatherWait[WEATHER_ENTRIES_MAX], weatherLeft[WEATHER_ENTRIES_MAX], sky;    // ticks; sky: falling now
    float wind;
    unsigned pulse;                          // paces the unit abilities
    uint16_t soak[MAX_UNITS];                // the liquid on each enemy: which << 8 | ticks left
    Missile missiles[MAX_MISSILES];
    int coreLeft, coreTop, coreSize;         // the tiles the core covers, which grows when upgraded
    Puddle puddles[MAX_PUDDLES];             // what the liquid turrets leave on the ground
    float orderX[MAX_ALLIES], orderY[MAX_ALLIES];
    int fieldCell, fieldKnown;               // the last ground order, and whether the way to it is worked out
    bool fieldDirty;
    uint16_t orderDist[MAX_SIDE * MAX_SIDE];
    uint32_t coreSpawns;                     // spawn points that are an enemy core, one bit each
    int coreCount;                           // enemy cores still standing, and their centres
    float cores[MAX_CORES][2];
    uint32_t waterDist[MAX_SIDE * MAX_SIDE]; // the way to the core for ships
    uint32_t allyDist[MAX_SIDE * MAX_SIDE];  // walking cost to the enemy core
    uint32_t legDist[MAX_SIDE * MAX_SIDE];   // the way to the core for units on legs
    bool legKnown, legDirty;
    int legAge;
    Heard heard[MAX_HEARD];                  // for the interface to play and empty; never saved
    int heardCount;
    int lastBridge;                          // the bridge the next one is led from, plus one; not saved
    // logic: what processors switched off (their number plus one), and the units they drive
    uint8_t off[MAX_SIDE * MAX_SIDE];
    uint32_t allyId[MAX_ALLIES], unitId[MAX_UNITS];      // given when first looked at; 0: none yet
    uint16_t allyLogic[MAX_ALLIES];                      // ticks of control left
    float allyFlag[MAX_ALLIES];
    uint8_t allyItem[MAX_ALLIES], allyShoot[MAX_ALLIES]; // what it carries; 1 hold fire, 2 aimed
    uint16_t allyAmount[MAX_ALLIES], allyWork[MAX_ALLIES];
    int allyMine[MAX_ALLIES];                            // the ore tile it digs, plus one
    float allyAimX[MAX_ALLIES], allyAimY[MAX_ALLIES];
    int allyBuild[MAX_ALLIES];
    uint8_t allyWait[MAX_ALLIES];                        // between two handovers
    Logic logic;
} Game;

void gameInit(Game *g, int w, int h, int coreX, int coreY, const uint8_t *tiles);
void gameTick(Game *g);                // 1/60 s
bool gameCanBuild(const Game *g, int tool, int x, int y);
bool gameBuild(Game *g, int tool, int x, int y, int dir);
int gameCopy(const Game *g, int x0, int y0, int x1, int y1, Schematic *s);    // how many blocks it took
void gameTurnSchematic(Schematic *s);                                         // a quarter turn right
int gamePaste(Game *g, const Schematic *s, int x, int y);                     // how many went down
void gameRemove(Game *g, int x, int y);
// Build over an existing player block, which is removed first (with its refund).
bool gameCanReplace(const Game *g, int tool, int x, int y);
bool gameReplace(Game *g, int tool, int x, int y, int dir);
// Drag from one tile to another, one step at a time: lays blocks (or removes them when erase is set).
// A dragged conveyor turns to follow the path, and *dir is updated.
void gameStroke(Game *g, int tool, bool erase, int *dir, int x, int y, int toX, int toY);
// A dragged line is straight: (x, y) is moved onto the row or column of the start, whichever is closer.
void gameLineEnd(int x0, int y0, int *x, int *y);
int gameLineDir(int x0, int y0, int x1, int y1, int dir);      // direction of the line, or dir if it is a point
// Build (or remove) the straight line. A single point may replace the block under it.
void gameLine(Game *g, int tool, bool erase, int *dir, int x0, int y0, int x1, int y1);
bool gameAffordable(const int *inventory, int tool);
int gameSize(int tool);                             // width and height in tiles
bool researchOpen(const Progress *p, int tool);                  // its parent is researched
bool researchSpend(Progress *p, int tool, int *inventory);       // true if anything was paid
bool sectorUnlocked(const Progress *p, int sector);
bool unitFlies(int type);
float unitHealth(int type, int effect);      // full health, before difficulty
bool isTurret(int kind);
bool isBelt(int kind);
// Sorters and unloaders are told which item to look for (0: none).
bool gameConfigurable(const Game *g, int x, int y);
int gameBuildChoices(int kind);             // the blocks a constructor offers
int gameBuildChoice(int kind, int i);
void gameConfigure(Game *g, int x, int y, int item);
int gameStored(const Game *g, const Defense *d, int item);   // what a container or vault holds
int gameBridgeEnd(const Game *g, const Defense *d);          // the tile a bridge leads to, or -1
bool isDrill(int kind);
bool isCrafter(int kind);                    // the factories fed through held
bool isFactory(int kind);
void gameSetSupply(Game *g, const uint8_t *flags, int count, const uint16_t *links, int linkCount);
void gameHurtFoe(Game *g, int i, float damage);
int gameFoeStarved(const Game *g, int i);    // an enemy building cut off: 1 without current, 2 without ammunition
int gameCoreMax(const Game *g);
int gameCoreCapacity(const Game *g);
int factoryChoices(int kind);                       // how many units a factory can be set to make
int factoryPlan(const Game *g, const Defense *d);   // the PLANS entry it is working on
bool powerLinked(const Game *g, const Defense *a, const Defense *b);    // wired together directly
bool gameReady(const Game *g, int cell);             // false while still under construction
void gameSetSpawn(Game *g, int x, int y);          // a single spawn point
void gameAddSpawn(Game *g, int x, int y);
void gameSetSector(Game *g, int sector);            // waves and starting copper
bool gameInArea(const Game *g, int x, int y);       // whether a cell is in the part of the map in play
float gameDrillPower(const Game *g, int i);       // the share of its power drill i gets (1 if it needs none)
bool gameDirected(int tool);                        // wall drills: the player chooses which way they face
bool gameFaces(const Game *g, int tool, int x, int y, int dir);      // whether facing so they would mine
bool gameCoreAt(const Game *g, int x, int y);        // whether the core covers a tile
void gameRefreshArea(Game *g);
void gameSee(Game *g, int x, int y);              // what stands there already is known
// Processors, memory cells, messages and displays of the block anchored on a cell, made on first use.
Proc *gameProc(Game *g, int cell);
Message *gameMessage(Game *g, int cell);
Screen *gameScreen(Game *g, int cell);
double *gameMemory(Game *g, int cell, int *size);
bool gameProcLink(Game *g, Proc *p, int cell);              // add or remove a link; false if out of reach
void gameProcName(const Game *g, const Proc *p, int link, char *out, int size);
void gameProcCode(Proc *p, const char *code);               // the processor starts again
float gameProcRange(int kind);                              // in tiles
// The little pictures draw image paints: ICON_SIDE squared RGBA4 pixels, or NULL.
#define ICON_SIDE 16
void gameSetIcons(const uint16_t *(*icon)(int type, int id));
int gameWeather(const Game *g);                  // a bit for each kind falling
bool gameSeen(const Game *g, int x, int y);      // ever, and now (always, without fog)
bool gameSighted(const Game *g, int x, int y);
void gameAssemblyOf(int plan, int *unit, int *units, int *wall, int *walls);       // by PLANS entry
void gameAssembly(const Game *g, const Defense *d, int *unit, int *units, int *wall, int *walls);     // an assembler's needs                      // call once a sector is loaded
void gameAddFoe(Game *g, int x, int y, int size, int type, int hp, int sprite);
void gameAddMaker(Game *g, const uint16_t *record);    // 19 numbers from the sector's make file
bool gameShieldUp(const Foe *f);
// Saved games. gameLoad expects a game already set up for the same map and sector.
bool gameSave(const Game *g, FILE *f);
bool gameSaveUsable(FILE *f);                       // written by this version
bool progressRead(Progress *p, FILE *f);            // also reads the older layouts
bool progressWrite(const Progress *p, FILE *f);
bool gameLoad(Game *g, FILE *f);
void gameCallWave(Game *g);
void gameTutorialStart(Game *g);
bool gameObjective(const Game *g, int lang, char *out, int size, int *have, int *need);        // the first two sectors only
bool gameTutorialCalm(const Game *g);   // no waves during this step
const char *gameTutorialText(const Game *g, bool french);   // NULL when there is nothing to teach
int gameTutorialTool(const Game *g);                   // the block the step is about, or -1
void gameTutorialProgress(const Game *g, int *have, int *need);   // need 0: nothing to count
#define TURN_TICKS (2 * 60 * 60)       // a campaign turn lasts two minutes of play, as in the game
void gameSetDifficulty(Game *g, int level);            // 0 casual .. 4 eradication
void gameInvade(Game *g, int waves);                   // enemies come back to a captured sector
// One turn: a sector may come under attack. eligible: sectors whose base is kept;
// near[i]: the sectors around sector i, the uncaptured ones being enemy ground. Returns it, or -1.
void gameStartResearch(Progress *p);                       // what is known from the outset
Bits gameSectorBlocks(const Progress *p, int sector);      // what may be built there
void progressProduce(Progress *p, int running);        // the captured sectors keep producing
int progressTurn(Progress *p, const Bits *eligible, const Bits *near, uint32_t roll);
enum { ORDER_NONE, ORDER_MOVE, ORDER_ATTACK };
bool gameCanBoost(int type);
bool gameCanCarry(int type);
void gameBoost(Game *g);                     // the chosen units that can, up or down
void gamePickUp(Game *g);                    // the chosen carriers pick up what is under them
void gameSetDown(Game *g);                   // and set it down where they are
int gameCarried(const Game *g, int ally);
int gameSelect(Game *g, float x0, float y0, float x1, float y1);     // your units in the box; returns how many
int gameSelected(const Game *g);
void gameOrder(Game *g, float x, float y);   // send the selected units there, or at what stands there
void gameOrderClear(Game *g);                // the selected ones go back to acting by themselves
int gameConveyorShape(const Game *g, const Conveyor *c, bool *flip);
int gameConduitShape(const Game *g, const Defense *d, bool *flip);
