// Saved games. Included by game.c. GPL-3.0.
#define SAVE_MAGIC 0x3453444du     // "MDS4"
#define PROGRESS_MAGIC 0x3250444du // "MDP2"

#define PUT(v) do { if (fwrite(&(v), sizeof(v), 1, f) != 1) return false; } while (0)
#define GET(v) do { if (fread(&(v), sizeof(v), 1, f) != 1) return false; } while (0)

bool gameSave(const Game *g, FILE *f) {
    uint32_t head[6] = {SAVE_MAGIC, sizeof(Conveyor), sizeof(Drill), sizeof(Defense), sizeof(Unit), sizeof(Drone)};
    PUT(head);
    PUT(g->w); PUT(g->h); PUT(g->sector); PUT(g->wave); PUT(g->waveTimer); PUT(g->state);
    PUT(g->coreHealth); PUT(g->refund); PUT(g->seed); PUT(g->inventory); PUT(g->drone);
    PUT(g->conveyorCount); PUT(g->drillCount); PUT(g->defenseCount); PUT(g->unitCount);
    for (int i = 0; i < g->conveyorCount; i++) {
        int cell = g->conveyors[i].y * g->w + g->conveyors[i].x;
        PUT(g->conveyors[i]); PUT(g->damage[cell]);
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
    return true;
}

bool gameLoad(Game *g, FILE *f) {
    uint32_t head[6], want[6] = {SAVE_MAGIC, sizeof(Conveyor), sizeof(Drill), sizeof(Defense), sizeof(Unit), sizeof(Drone)};
    GET(head);
    if (memcmp(head, want, sizeof head)) return false;
    int w, h, sector;
    GET(w); GET(h); GET(sector);
    if (w != g->w || h != g->h || sector != g->sector) return false;
    GET(g->wave); GET(g->waveTimer); GET(g->state);
    GET(g->coreHealth); GET(g->refund); GET(g->seed); GET(g->inventory); GET(g->drone);
    GET(g->conveyorCount); GET(g->drillCount); GET(g->defenseCount); GET(g->unitCount);
    if ((unsigned)g->conveyorCount > MAX_CONVEYORS || (unsigned)g->drillCount > MAX_DRILLS
        || (unsigned)g->defenseCount > MAX_DEFENSES || (unsigned)g->unitCount > MAX_UNITS) return false;
    for (int i = 0; i < g->conveyorCount; i++) {
        Conveyor *c = &g->conveyors[i];
        GET(*c);
        if (!inside(g, c->x, c->y) || (unsigned)c->count > CONVEYOR_CAPACITY) return false;
        int cell = c->y * g->w + c->x;
        g->kind[cell] = CELL_CONVEYOR; g->index[cell] = i;
        GET(g->damage[cell]);
    }
    for (int i = 0; i < g->drillCount; i++) {
        Drill *d = &g->drills[i];
        GET(*d);
        if (!inside(g, d->x, d->y - 1) || !inside(g, d->x + 1, d->y)
            || (d->tool != TOOL_DRILL && d->tool != TOOL_PDRILL)) return false;
        occupy(g, d->x, d->y, d->tool + 1, i);
        GET(g->damage[d->y * g->w + d->x]);
    }
    for (int i = 0; i < g->defenseCount; i++) {
        Defense *d = &g->defenses[i];
        uint8_t kind;
        GET(*d);
        GET(kind);
        if (kind == CELL_EMPTY || kind > TOOL_COUNT || isDrill(kind) || !inside(g, d->x, d->y)
            || !inside(g, d->x + sizeOf(kind) - 1, d->y - sizeOf(kind) + 1)) return false;
        occupy(g, d->x, d->y, kind, i);
        GET(g->damage[d->y * g->w + d->x]);
    }
    for (int i = 0; i < g->unitCount; i++) GET(g->units[i]);
    GET(g->pendingCount);
    if ((unsigned)g->pendingCount > MAX_PENDING) return false;
    for (int i = 0; i < g->pendingCount; i++) {
        GET(g->pending[i]);
        if (g->pending[i] >= g->w * g->h) return false;
        GET(g->todo[g->pending[i]]);
        GET(g->removing[g->pending[i]]);
    }
    g->bulletCount = 0;
    g->pathDirty = true;
    return true;
}
bool gameSaveUsable(FILE *f) {
    uint32_t magic;
    return fread(&magic, sizeof magic, 1, f) == 1 && magic == SAVE_MAGIC;
}

bool progressWrite(const Progress *p, FILE *f) {
    uint32_t magic = PROGRESS_MAGIC;
    PUT(magic); PUT(*p);
    return true;
}

bool progressRead(Progress *p, FILE *f) {
    struct { uint32_t captured, researched; int reserve[6], paid[6]; } old;   // copper only
    uint32_t data[1 + sizeof(Progress) / 4];
    size_t got = fread(data, 1, sizeof data, f);
    memset(p, 0, sizeof *p);
    if (got == sizeof data && data[0] == PROGRESS_MAGIC) {
        memcpy(p, data + 1, sizeof *p);
    } else if (got == sizeof old) {
        memcpy(&old, data, sizeof old);
        p->captured = old.captured;
        p->researched = old.researched;
        for (int i = 0; i < 6; i++) { p->reserve[i] = old.reserve[i]; p->paid[i][ITEM_COPPER] = old.paid[i]; }
    } else if (got == 4) p->captured = data[0];           // the first version
    else return false;
    return true;
}
#undef PUT
#undef GET
