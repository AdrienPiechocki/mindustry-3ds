// Saved games. Included by game.c. GPL-3.0.
#define SAVE_MAGIC 0x4753444du     // "MDSG"
#define SAVE_VF 0x4653444du        // factories counted their inputs in three fields
#define SAVE_VE 0x4553444du        // 13 kinds of items
#define SAVE_VD 0x4453444du        // 10 kinds of items, one liquid
#define SAVE_VC 0x4353444du        // one kind of conveyor
#define SAVE_VB 0x4253444du        // units without wave effects
#define SAVE_VA 0x4153444du        // no invasions
#define SAVE_V9 0x3953444du        // no tutorial
#define SAVE_V8 0x3853444du        // 10 items
#define SAVE_V7 0x3753444du        // the same layout, older enemy type numbers
#define SAVE_V6 0x3653444du        // no enemy base
#define SAVE_V5 0x3553444du        // 9 items, 16-bit queue
#define SAVE_V4 0x3453444du        // 7 items and no water
#define PROGRESS_MAGIC 0x3850444du // "MDP8": sectors counted in bits
#define PROGRESS_V7 0x3750444du    // 32 sectors at most
#define PROGRESS_V6 0x3650444du    // 64 blocks at most
#define PROGRESS_V5 0x3550444du    // no contested sectors
#define PROGRESS_V4 0x3450444du    // 32 blocks at most
#define PROGRESS_V3 0x3350444du    // 7 items
#define PROGRESS_V2 0x3250444du    // the same without the block count, with 11 blocks

#define PUT(v) do { if (fwrite(&(v), sizeof(v), 1, f) != 1) return false; } while (0)
#define GET(v) do { if (fread(&(v), sizeof(v), 1, f) != 1) return false; } while (0)

// Before MDSC a unit had no effect, its last field.
static bool readUnit(Unit *u, size_t size, FILE *f) {
    *u = (Unit){0};
    return fread(u, size, 1, f) == 1 && u->type >= 0 && u->type < UNIT_TYPES
        && u->effect >= 0 && u->effect <= STATUS_OVERCLOCK;
}

// Logic: programs and links, memories, messages, and what your units carry. The rest is made again.
#define LOGIC_MAGIC 0x31434c4du
static bool saveLogic(const Game *g, FILE *f) {
    uint32_t magic = LOGIC_MAGIC;
    int procs = 0, mems = 0, messages = 0;
    for (int i = 0; i < MAX_PROCS; i++) procs += g->logic.procs[i].cell > 0;
    for (int i = 0; i < MAX_MEMS; i++) mems += g->logic.mems[i].cell > 0;
    for (int i = 0; i < MAX_MESSAGES; i++) messages += g->logic.messages[i].cell > 0;
    PUT(magic); PUT(procs); PUT(mems); PUT(messages);
    for (int i = 0; i < MAX_PROCS; i++) {
        const Proc *p = &g->logic.procs[i];
        if (!p->cell) continue;
        int length = strlen(p->code);
        PUT(p->cell); PUT(p->linkCount); PUT(p->links); PUT(length);
        if (length && fwrite(p->code, 1, length, f) != (size_t)length) return false;
    }
    for (int i = 0; i < MAX_MEMS; i++) if (g->logic.mems[i].cell) PUT(g->logic.mems[i]);
    for (int i = 0; i < MAX_MESSAGES; i++) if (g->logic.messages[i].cell) PUT(g->logic.messages[i]);
    for (int i = 0; i < g->allyCount; i++) { PUT(g->allyItem[i]); PUT(g->allyAmount[i]); PUT(g->allyFlag[i]); }
    return true;
}
static void loadLogic(Game *g, FILE *f) {             // a save from before logic simply ends here
    uint32_t magic = 0;
    int procs, mems, messages;
    memset(&g->logic, 0, sizeof g->logic);
    if (fread(&magic, sizeof magic, 1, f) != 1 || magic != LOGIC_MAGIC) return;
    if (fread(&procs, sizeof procs, 1, f) != 1 || fread(&mems, sizeof mems, 1, f) != 1 || fread(&messages, sizeof messages, 1, f) != 1
        || (unsigned)procs > MAX_PROCS || (unsigned)mems > MAX_MEMS || (unsigned)messages > MAX_MESSAGES) return;
    for (int i = 0; i < procs; i++) {
        Proc *p = &g->logic.procs[i];
        int cell, links, length;
        if (fread(&cell, sizeof cell, 1, f) != 1 || fread(&links, sizeof links, 1, f) != 1 || fread(p->links, sizeof p->links, 1, f) != 1
            || fread(&length, sizeof length, 1, f) != 1 || cell < 1 || cell > g->w * g->h || (unsigned)links > LOGIC_LINKS
            || (unsigned)length >= LOGIC_TEXT || fread(p->code, 1, length, f) != (size_t)length) return;
        p->code[length] = 0;
        p->cell = cell;
        p->linkCount = links;
        for (int k = 0; k < links; k++) if (p->links[k] < 0 || p->links[k] >= g->w * g->h) p->linkCount = 0;
    }
    for (int i = 0; i < mems; i++)
        if (fread(&g->logic.mems[i], sizeof(Memory), 1, f) != 1) return;
    for (int i = 0; i < messages; i++) {
        if (fread(&g->logic.messages[i], sizeof(Message), 1, f) != 1) return;
        g->logic.messages[i].text[MESSAGE_TEXT - 1] = 0;
    }
    for (int i = 0; i < g->allyCount; i++)
        if (fread(&g->allyItem[i], 1, 1, f) != 1 || fread(&g->allyAmount[i], sizeof *g->allyAmount, 1, f) != 1
            || fread(&g->allyFlag[i], sizeof *g->allyFlag, 1, f) != 1 || g->allyItem[i] >= ITEM_COUNT) { g->allyItem[i] = g->allyAmount[i] = 0; return; }
}

bool gameSave(const Game *g, FILE *f) {
    static char buffer[1 << 16];
    setvbuf(f, buffer, _IOFBF, sizeof buffer);
    uint32_t head[6] = {SAVE_MAGIC, sizeof(Conveyor), sizeof(Drill), sizeof(Defense), sizeof(Unit), sizeof(Drone)};
    PUT(head);
    PUT(g->w); PUT(g->h); PUT(g->sector); PUT(g->wave); PUT(g->waveTimer); PUT(g->state);
    PUT(g->coreHealth); PUT(g->refund); PUT(g->seed); PUT(g->inventory); PUT(g->drone);
    PUT(g->conveyorCount); PUT(g->drillCount); PUT(g->defenseCount); PUT(g->unitCount);
    for (int i = 0; i < g->conveyorCount; i++) {
        int cell = g->conveyors[i].y * g->w + g->conveyors[i].x;
        PUT(g->conveyors[i]); PUT(g->damage[cell]); PUT(g->kind[cell]);
    }
    for (int i = 0; i < g->drillCount; i++) {
        int cell = g->drills[i].y * g->w + g->drills[i].x;
        PUT(g->drills[i]); PUT(g->damage[cell]);
    }
    for (int i = 0; i < g->defenseCount; i++) {
        int cell = g->defenses[i].y * g->w + g->defenses[i].x;
        PUT(g->defenses[i]); PUT(g->kind[cell]); PUT(g->damage[cell]);
    }
    for (int i = 0; i < g->unitCount; i++) PUT(g->units[i]);
    PUT(g->pendingCount);
    for (int i = 0; i < g->pendingCount; i++) { PUT(g->pending[i]); PUT(g->todo[g->pending[i]]); PUT(g->removing[g->pending[i]]); }
    for (int i = 0; i < g->defenseCount; i++) PUT(g->liquid[g->defenses[i].y * g->w + g->defenses[i].x]);
    for (int i = 0; i < g->drillCount; i++) PUT(g->liquid[g->drills[i].y * g->w + g->drills[i].x]);
    PUT(g->foeCount); PUT(g->allyCount);
    for (int i = 0; i < g->foeCount; i++) PUT(g->foes[i]);
    for (int i = 0; i < g->allyCount; i++) PUT(g->allies[i]);
    PUT(g->tutorial); PUT(g->tutorialCount);
    PUT(g->lastWave); PUT(g->invaded);
    for (int i = 0; i < g->defenseCount; i++) PUT(g->fluid[g->defenses[i].y * g->w + g->defenses[i].x]);
    // added later, and read only if there
    PUT(g->coreLevel); PUT(g->accelerated); PUT(g->delivered); PUT(g->rate); PUT(g->rateClock);
    PUT(g->goalsDone); PUT(g->goalTicks); PUT(g->hideGoals);
    for (int i = 0; i < g->allyCount; i++) { PUT(g->order[i]); PUT(g->orderX[i]); PUT(g->orderY[i]); }
    PUT(g->clockTicks); PUT(g->fired);
    PUT(g->coreLeft); PUT(g->coreTop); PUT(g->coreSize);
    int each = sizeof(Cargo);
    PUT(each); PUT(g->cargoCount);
    for (int i = 0; i < g->cargoCount; i++) PUT(g->cargo[i]);
    static uint8_t bits[FOG_SIDE * FOG_SIDE / 8];        // the ground seen, a bit a square
    memset(bits, 0, sizeof bits);
    for (int i = 0; i < FOG_SIDE * FOG_SIDE; i++) if (g->seen[i]) bits[i / 8] |= 1 << i % 8;
    PUT(bits);
    PUT(g->weatherWait); PUT(g->weatherLeft); PUT(g->wind);
    return saveLogic(g, f);
}

bool gameLoad(Game *g, FILE *f) {
    static char buffer[1 << 16];
    setvbuf(f, buffer, _IOFBF, sizeof buffer);
    layoutClock++;
    uint32_t head[6], want[6] = {SAVE_MAGIC, sizeof(Conveyor), sizeof(Drill), sizeof(Defense), sizeof(Unit), sizeof(Drone)};
    GET(head);
    bool v4 = head[0] == SAVE_V4, v5 = head[0] == SAVE_V5, v6 = head[0] == SAVE_V6, v7 = head[0] == SAVE_V7, v8 = head[0] == SAVE_V8, v9 = head[0] == SAVE_V9, va = head[0] == SAVE_VA, vb = head[0] == SAVE_VB, vc = head[0] == SAVE_VC, vd = head[0] == SAVE_VD, ve = head[0] == SAVE_VE, vf = head[0] == SAVE_VF, latest = head[0] == SAVE_MAGIC || vf;
    bool old = v4 || v5 || v6 || v7 || v8 || v9 || va || vb;     // units without effects
    size_t unit = old ? sizeof(Unit) - sizeof(int) : sizeof(Unit);
    // Defense ends with one count per item, from MDSE on
    size_t defense = latest ? sizeof(Defense) : offsetof(Defense, held) + (ve ? 14 * sizeof(uint16_t) : 0);
    if (!latest) { want[0] = head[0]; want[3] = defense; want[4] = unit; }
    if (vf) want[0] = head[0];                                   // same layout, another magic
    if (!(latest || old || vc || vd || ve)) return false;
    if (memcmp(head, want, sizeof head)) return false;
    size_t items = (v4 ? 7 : v5 || v6 || v7 ? (v5 ? 9 : 10) : v8 ? 10 : latest ? ITEM_COUNT : ve ? 14 : 11) * sizeof(int);
    int w, h, sector;
    GET(w); GET(h); GET(sector);
    if (w != g->w || h != g->h || sector != g->sector) return false;
    GET(g->wave); GET(g->waveTimer); GET(g->state);
    GET(g->coreHealth);
    if (fread(g->refund, items, 1, f) != 1) return false;
    GET(g->seed);
    if (fread(g->inventory, items, 1, f) != 1) return false;
    GET(g->drone);
    GET(g->conveyorCount); GET(g->drillCount); GET(g->defenseCount); GET(g->unitCount);
    if ((unsigned)g->conveyorCount > MAX_CONVEYORS || (unsigned)g->drillCount > MAX_DRILLS
        || (unsigned)g->defenseCount > MAX_DEFENSES || (unsigned)g->unitCount > MAX_UNITS) return false;
    for (int i = 0; i < g->conveyorCount; i++) {
        Conveyor *c = &g->conveyors[i];
        GET(*c);
        if (!inside(g, c->x, c->y) || (unsigned)c->count > CONVEYOR_CAPACITY) return false;
        int cell = c->y * g->w + c->x;
        uint8_t kind = CELL_CONVEYOR;
        GET(g->damage[cell]);
        if (latest || vd || ve) GET(kind);
        if (!isBelt(kind)) return false;
        g->kind[cell] = kind; g->index[cell] = i;
    }
    for (int i = 0; i < g->drillCount; i++) {
        Drill *d = &g->drills[i];
        GET(*d);
        if (!inside(g, d->x, d->y - 2) && d->tool == TOOL_LDRILL) return false;
        if (!inside(g, d->x, d->y - 1) || !inside(g, d->x + 1, d->y)
            || d->tool < 0 || d->tool >= TOOL_COUNT || !isDrill(d->tool + 1)) return false;
        occupy(g, d->x, d->y, d->tool + 1, i);
        GET(g->damage[d->y * g->w + d->x]);
    }
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        uint8_t kind;
        *d = (Defense){0};
        if (fread(d, defense, 1, f) != 1) return false;
        GET(kind);
        if (kind == CELL_EMPTY || kind > TOOL_COUNT || isDrill(kind) || !inside(g, d->x, d->y)
            || !inside(g, d->x + sizeOf(kind) - 1, d->y - sizeOf(kind) + 1)) return false;
        occupy(g, d->x, d->y, kind, i);
        if (!latest && !ve && isStore(kind)) {                      // stores counted in the queues
            for (int item = 1; item <= 10; item++)
                memcpy(&d->held[item], (const uint8_t *)d->queue + 2 * (item - 1), 2);
            memset(d->queue, 0, sizeof d->queue);
            memset(d->queued, 0, sizeof d->queued);
        }
        GET(g->damage[d->y * g->w + d->x]);
    }
    for (int i = 0; i < g->unitCount; i++) if (!readUnit(&g->units[i], unit, f)) return false;
    GET(g->pendingCount);
    if ((unsigned)g->pendingCount > MAX_PENDING) return false;
    for (int i = 0; i < g->pendingCount; i++) {
        if (v4 || v5) {
            uint16_t cell;
            GET(cell);
            g->pending[i] = cell;
        } else GET(g->pending[i]);
        if (g->pending[i] >= (uint32_t)(g->w * g->h)) return false;
        GET(g->todo[g->pending[i]]);
        GET(g->removing[g->pending[i]]);
    }
    if (!v4) {
        for (int i = 0; i < g->defenseCount; i++) GET(g->liquid[g->defenses[i].y * g->w + g->defenses[i].x]);
        for (int i = 0; i < g->drillCount; i++) GET(g->liquid[g->drills[i].y * g->w + g->drills[i].x]);
    }
    if (!v4 && !v5 && !v6) {                             // the enemy base replaces the map's
        int foes, allies;
        GET(foes); GET(allies);
        if ((unsigned)foes > MAX_FOES || (unsigned)allies > MAX_ALLIES) return false;
        // the map already gave the base: keep the buildings still standing, with their health
        static float left[MAX_FOES], charge[MAX_FOES];
        static int count[MAX_FOES];
        for (int i = 0; i < g->foeCount; i++) left[i] = 0;
        for (int i = 0; i < foes; i++) {
            Foe o;
            GET(o);
            if (!inside(g, o.x, o.y)) return false;
            int at = g->foeAt[o.y * g->w + o.x];
            if (at) { left[at - 1] = o.hp; count[at - 1] = o.reload; charge[at - 1] = o.angle; }
        }
        for (int i = g->foeCount - 1; i >= 0; i--) {
            if (left[i] > 0) {
                g->foes[i].hp = left[i];
                g->foes[i].reload = count[i];                  // factories and shields carry on
                g->foes[i].angle = charge[i];
            }
            else hurtFoe(g, i, 1e9f);
        }
        g->allyCount = allies;
        for (int i = 0; i < allies; i++) if (!readUnit(&g->allies[i], unit, f)) return false;
    }
    g->tutorial = g->tutorialCount = 0;
    if (latest || va || vb || vc || vd || ve) { GET(g->tutorial); GET(g->tutorialCount); }
    g->lastWave = SECTORS[sector].lastWave;
    g->invaded = false;
    if (latest || vb || vc || vd || ve) { GET(g->lastWave); GET(g->invaded); }
    for (int i = 0; i < g->defenseCount; i++) {
        int cell = g->defenses[i].y * g->w + g->defenses[i].x;
        g->fluid[cell] = FLUID_WATER;                        // the only one before MDSE
        if (latest || ve) GET(g->fluid[cell]);
    }
    for (int i = 0; i < g->drillCount; i++) g->fluid[g->drills[i].y * g->w + g->drills[i].x] = FLUID_WATER;
    for (int i = 0; head[0] != SAVE_MAGIC && i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        int kind = g->kind[d->y * g->w + d->x];
        if (!isFactory(kind)) continue;
        int had[3] = {d->ammo, d->from, d->next};
        d->ammo = 0;                                     // the first unit, as before
        const UnitPlan *p = &PLANS[factoryPlan(g, d)];
        for (int k = 0; k < 3; k++) if (p->item[k]) d->held[p->item[k]] = had[k];
        d->from = d->next = 0;
    }
    g->coreLevel = g->rateClock = 0;
    g->accelerated = g->hideGoals = false;
    g->goalsDone = 0;
    memset(g->goalTicks, 0, sizeof g->goalTicks);
    memset(g->delivered, 0, sizeof g->delivered);
    memset(g->rate, 0, sizeof g->rate);
    if (fread(&g->coreLevel, sizeof g->coreLevel, 1, f) == 1 && (unsigned)g->coreLevel <= 2) {
        GET(g->accelerated); GET(g->delivered); GET(g->rate); GET(g->rateClock);
        if (fread(&g->goalsDone, sizeof g->goalsDone, 1, f) == 1) { GET(g->goalTicks); GET(g->hideGoals); }
    } else g->coreLevel = 0;
    memset(g->order, 0, sizeof g->order);
    memset(g->chosen, 0, sizeof g->chosen);
    for (int i = 0; i < g->allyCount; i++)
        if (fread(&g->order[i], 1, 1, f) != 1 || fread(&g->orderX[i], sizeof(float), 1, f) != 1
            || fread(&g->orderY[i], sizeof(float), 1, f) != 1 || g->order[i] > ORDER_ATTACK) { g->order[i] = ORDER_NONE; break; }
    g->fired = 0;
    memset(g->soak, 0, sizeof g->soak);
    memset(g->puddles, 0, sizeof g->puddles);
    memset(g->missiles, 0, sizeof g->missiles);
    if (fread(&g->clockTicks, sizeof g->clockTicks, 1, f) == 1) GET(g->fired);
    else g->clockTicks = 0;
    int core[3];                                         // added later: older saves keep the first footprint
    if (fread(core, sizeof core, 1, f) == 1 && core[2] >= 3 && core[2] <= 6) {
        g->coreLeft = core[0]; g->coreTop = core[1]; g->coreSize = core[2];
    }
    int load[2];                                         // what carriers hold
    g->cargoCount = 0;
    if (fread(load, sizeof load, 1, f) == 1 && load[0] == (int)sizeof(Cargo) && load[1] >= 0 && load[1] <= MAX_CARGO) {
        for (int i = 0; i < load[1]; i++) {
            Cargo *c = &g->cargo[i];
            if (fread(c, sizeof *c, 1, f) != 1 || c->owner < 0 || c->owner >= g->allyCount || c->tool < 0 || c->tool > TOOL_CARGOPOINT + 1
                || (!c->tool && (c->unit.type < 0 || c->unit.type >= UNIT_TYPES))) break;
            g->cargoCount++;
        }
    }
    static uint8_t bits[FOG_SIDE * FOG_SIDE / 8];
    if (fread(bits, sizeof bits, 1, f) == 1)
        for (int i = 0; i < FOG_SIDE * FOG_SIDE; i++) g->seen[i] = bits[i / 8] >> i % 8 & 1;
    resetWeather(g);
    int wait[WEATHER_ENTRIES], left[WEATHER_ENTRIES];    // added later
    float wind;
    if (fread(wait, sizeof wait, 1, f) == 1 && fread(left, sizeof left, 1, f) == 1 && fread(&wind, sizeof wind, 1, f) == 1) {
        memcpy(g->weatherWait, wait, sizeof wait);
        memcpy(g->weatherLeft, left, sizeof left);
        g->wind = wind;
    }
    loadLogic(g, f);
    if (sectorFog(g)) lookAround(g);
    gameRefreshArea(g);
    for (int i = 0; i < g->defenseCount; i++) {          // wall drills saved before they had a facing
        Defense *d = &g->defenses[i];
        int tool = g->kind[d->y * g->w + d->x] - 1;
        if (tool < 0 || !isWallDrill(tool) || gameFaces(g, tool, d->x, d->y, d->from)) continue;
        for (int dir = 0; dir < 4; dir++) if (gameFaces(g, tool, d->x, d->y, dir)) d->from = dir;
    }
    g->fieldKnown = 0;
    g->fieldDirty = false;
    g->bulletCount = 0;
    g->search = 0;
    g->pathKnown = g->allyKnown = g->legKnown = false;
    g->pathDirty = g->allyDirty = true;
    return true;
}
bool gameSaveUsable(FILE *f) {
    uint32_t magic;
    return fread(&magic, sizeof magic, 1, f) == 1 && (magic == SAVE_MAGIC || magic == SAVE_VF || magic == SAVE_VE || magic == SAVE_VD || magic == SAVE_VC || magic == SAVE_VB || magic == SAVE_VA || magic == SAVE_V9 || magic == SAVE_V8 || magic == SAVE_V7 || magic == SAVE_V6 || magic == SAVE_V5 || magic == SAVE_V4);
}

// Saves from when both planets shared one reserve: what only Erekir has goes to it.
static void splitReserve(Progress *p) {
    static const int THEIRS[] = {ITEM_BERYLLIUM, ITEM_TUNGSTEN, ITEM_OXIDE, ITEM_CARBIDE};
    for (int k = 0; k < 4; k++) {
        p->reserve[1][THEIRS[k]] += p->reserve[0][THEIRS[k]];
        p->reserve[0][THEIRS[k]] = 0;
    }
}

bool progressWrite(const Progress *p, FILE *f) {
    uint32_t magic = PROGRESS_MAGIC, tools = TOOL_COUNT, items = ITEM_COUNT;
    uint32_t sectors = SECTOR_COUNT;
    PUT(magic); PUT(tools); PUT(items); PUT(sectors); PUT(p->captured); PUT(p->researched); PUT(p->reserve[0]);
    for (int t = 0; t < TOOL_COUNT; t++) PUT(p->paid[t]);
    PUT(p->contested); PUT(p->held);
    if (SECTOR_COUNT & 1) { uint16_t pad = 0; PUT(pad); }      // the reader counts in words
    PUT(p->clock); PUT(p->produce);
    if (sizeof p->produce % 4) { uint16_t pad = 0; PUT(pad); }
    PUT(p->reserve[1]);                                        // added later: Erekir's own reserve
    return true;
}

bool progressRead(Progress *p, FILE *f) {
    static uint32_t data[16384];
    size_t got = fread(data, 1, sizeof data, f);
    memset(p, 0, sizeof *p);
    if (got >= 16 && data[0] == PROGRESS_MAGIC) {        // magic, blocks, items, sectors, then the fields
        size_t tools = data[1], items = data[2], sectors = data[3];
        size_t held = (sectors + 1) / 2;                  // two to a word
        size_t words = tools > OLD_TOOL_WORDS * 32 ? TOOL_WORDS : OLD_TOOL_WORDS;
        if (tools > TOOL_COUNT || items > ITEM_COUNT || sectors > SECTOR_COUNT
            || got < (4 + 2 * words + items * (tools + 1) + words + held + 1) * 4) return false;
        const uint32_t *at = data + 4;
        memcpy(p->captured.word, at, words * 4);
        memcpy(p->researched.word, at + words, words * 4);
        at += 2 * words;
        memcpy(p->reserve[0], at, items * 4);
        for (size_t t = 0; t < tools; t++) memcpy(p->paid[t], at + items * (t + 1), items * 4);
        at += items * (tools + 1);
        memcpy(p->contested.word, at, words * 4);
        memcpy(p->held, at + words, sectors * 2);
        p->clock = (int)at[words + held];
        at += words + held + 1;                      // production, if saved: items kinds by sector
        if (got >= (size_t)(at - data) * 4 + sectors * items * 2)
            for (size_t s = 0; s < sectors; s++) memcpy(p->produce[s], (const uint16_t *)at + s * items, items * 2);
        size_t after = (size_t)(at - data) + (sectors * items + 1) / 2;
        if (got >= (after + items) * 4) memcpy(p->reserve[1], data + after, items * 4);
        else splitReserve(p);
        return true;
    }
    bool v7 = data[0] == PROGRESS_V7, latest = v7 || data[0] == PROGRESS_V6;
    size_t tail = latest ? 1 + 16 + 1 : 0;                // contested, 32 turn counts and the clock
    bool wide = latest || data[0] == PROGRESS_V5, counted = wide || data[0] == PROGRESS_V4;   // item count in the file
    if (got >= 12 && (counted || data[0] == PROGRESS_V3 || data[0] == PROGRESS_V2)) {
        size_t tools = data[0] == PROGRESS_V2 ? 11 : data[1], items = counted ? data[2] : 7;
        size_t at = counted ? 3 : data[0] == PROGRESS_V3 ? 2 : 1;
        size_t bits = v7 ? OLD_TOOL_WORDS : wide ? 2 : 1, words = 1 + bits;    // captured, then the research
        if (tools > TOOL_COUNT || items > ITEM_COUNT || got != (at + words + items * (tools + 1) + tail) * 4) return false;
        p->captured.word[0] = data[at];
        memcpy(p->researched.word, data + at + 1, bits * 4);
        const uint32_t *values = data + at + words;
        memcpy(p->reserve[0], values, items * 4);
        for (size_t t = 0; t < tools; t++) memcpy(p->paid[t], values + items * (t + 1), items * 4);
        if (latest) {
            const uint32_t *end = values + items * (tools + 1);
            p->contested.word[0] = end[0];
            memcpy(p->held, end + 1, 32 * 2);
            p->clock = (int)end[17];
        }
    } else if (got == 56) {                              // copper-only layout
        const int *old = (const int *)data;
        p->captured.word[0] = data[0];
        p->researched.word[0] = data[1];
        for (int i = 0; i < 6; i++) { p->reserve[0][i] = old[2 + i]; p->paid[i][ITEM_COPPER] = old[8 + i]; }
    } else if (got == 4) p->captured.word[0] = data[0];           // the first version
    else return false;
    splitReserve(p);
    return true;
}
#undef PUT
#undef GET
