// Logic: processors running the game's mlog language, and the memory, messages and displays they drive.
// Included by game.h. GPL-3.0.
#define MAX_PROCS 48
#define MAX_MEMS 32
#define MAX_MESSAGES 64
#define MAX_SCREENS 8
#define LOGIC_TEXT 4096             // bytes of code in a processor
#define LOGIC_LINES 256
#define LOGIC_VARS 192
#define LOGIC_LINKS 32
#define LOGIC_POOL 2048             // strings of a processor
#define LOGIC_PRINT 401             // the game's text buffer
#define LOGIC_DRAWS 256
#define MESSAGE_TEXT 221
#define MEMORY_BANK 512
#define SCREEN_SIDE 176             // pixels of the large display; the small one uses 80

enum { V_NULL, V_NUM, V_STR, V_BUILD, V_FOE, V_ALLY, V_ENEMY, V_PLAYER, V_ITEM, V_FLUID, V_BLOCK, V_UNITTYPE, V_SENSOR, V_TEAM };
typedef struct { uint8_t type; double num; } Value;
typedef struct { char name[24]; Value value; uint8_t fixed, global; } LogicVar;      // global: computed when read
typedef struct { uint8_t op, sub, extra[3]; uint16_t arg[7]; int jump; float waited; uint32_t at; Value kept; } Instr;
typedef struct { uint8_t type; int16_t x, y, p1, p2, p3, p4; uint32_t color; } DrawCmd;
typedef struct {
    int cell;                       // plus one; 0: free
    char code[LOGIC_TEXT];
    int links[LOGIC_LINKS], linkCount;
    // all the rest is made again from the code, and never saved
    bool ready, stopped;
    int count, varCount, poolLen, textLen, drawCount;
    float credit;
    Instr ins[LOGIC_LINES];
    LogicVar vars[LOGIC_VARS];
    char pool[LOGIC_POOL];
    char text[LOGIC_PRINT];
    DrawCmd draws[LOGIC_DRAWS];
    uint16_t binds[64];             // the next unit of each kind ubind hands out
} Proc;
typedef struct { int cell; double value[MEMORY_BANK]; } Memory;
typedef struct { int cell; char text[MESSAGE_TEXT]; } Message;
typedef struct {
    int cell, side;                 // side: 80 or 176 pixels
    unsigned version, ops;          // version changes whenever the picture does
    uint32_t color;
    float stroke, mat[6];
    uint16_t pixel[SCREEN_SIDE * SCREEN_SIDE];      // RGB565, the first row at the top
} Screen;
typedef struct { int cell, ticks; float x, y; bool shoot; } LogicAim;
#define MAX_AIMS 32
typedef struct {
    Proc procs[MAX_PROCS];
    Memory mems[MAX_MEMS];
    Message messages[MAX_MESSAGES];
    Screen screens[MAX_SCREENS];
    LogicAim aims[MAX_AIMS];
    uint32_t nextId, seed;
} Logic;
