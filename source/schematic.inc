// Schematics: the buildings of a rectangle, kept with their facing and settings, to be turned and put
// down again elsewhere. GPL-3.0.
static int anchorOf(const Game *g, int cell) { return anchor(g, cell); }

// Where a block keeps what it was set to.
static bool configInItem(int kind) { return kind == CELL_CARGOPOINT || kind == CELL_SWITCH || kind == CELL_DOOR || kind == CELL_BIGDOOR || kind == CELL_BLASTDOOR; }
static bool linked(int kind) { return isBridge(kind) || kind == CELL_MASSDRIVER || kind == CELL_PAYDRIVER || kind == CELL_LPAYDRIVER; }

// What stands wholly inside the rectangle, its corners given in any order. Returns how many blocks.
static bool isProcessor(int kind);

// A processor's part of a schematic: the number of its links, each as two offsets, then its program.
static void copyProc(const Game *g, int cell, Part *p, Schematic *s) {
    for (int i = 0; i < MAX_PROCS; i++) {
        const Proc *q = &g->logic.procs[i];
        if (q->cell != cell + 1) continue;
        int need = 1 + 2 * q->linkCount + (int)strlen(q->code) + 1;
        if (s->used + need > SCHEMATIC_CODE) return;
        char *at = s->code + s->used;
        *at++ = q->linkCount;
        for (int k = 0; k < q->linkCount; k++) {
            *at++ = (char)(q->links[k] % g->w - cell % g->w);
            *at++ = (char)(q->links[k] / g->w - cell / g->w);
        }
        strcpy(at, q->code);
        p->config = s->used + 1;
        s->used += need;
    }
}

int gameCopy(const Game *g, int x0, int y0, int x1, int y1, Schematic *s) {
    if (x1 < x0) { int t = x0; x0 = x1; x1 = t; }
    if (y1 < y0) { int t = y0; y0 = y1; y1 = t; }
    if (x1 - x0 >= SCHEMATIC_SIDE) x1 = x0 + SCHEMATIC_SIDE - 1;
    if (y1 - y0 >= SCHEMATIC_SIDE) y1 = y0 + SCHEMATIC_SIDE - 1;
    memset(s, 0, sizeof *s);
    s->w = x1 - x0 + 1; s->h = y1 - y0 + 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!inside(g, x, y)) continue;
            int cell = y * g->w + x, kind = g->kind[cell];
            if (kind == CELL_EMPTY || anchorOf(g, cell) != cell || s->count >= SCHEMATIC_PARTS) continue;
            int tool = toolOf(kind), size = gameSize(tool);
            if (coreLevelOf(tool) || x + size - 1 > x1 || y - size + 1 < y0) continue;
            Part *p = &s->part[s->count++];
            *p = (Part){.tool = tool, .x = x - x0, .y = y - y0};
            if (isBelt(kind)) p->dir = g->conveyors[g->index[cell]].dir;
            else if (isProcessor(kind)) copyProc(g, cell, p, s);
            else if (!isDrill(kind)) {
                const Defense *d = &g->defenses[g->index[cell]];
                p->dir = d->from;
                if (linked(kind)) {
                    int to = d->ammo - 1;
                    if (to >= 0 && to % g->w >= x0 && to % g->w <= x1 && to / g->w >= y0 && to / g->w <= y1) {
                        p->link = 1;
                        p->lx = to % g->w - x; p->ly = to / g->w - y;
                    }
                } else if (gameConfigurable(g, x, y)) p->config = configInItem(kind) ? d->item : d->ammo;
            }
        }
    return s->count;
}

// A quarter turn to the right.
void gameTurnSchematic(Schematic *s) {
    for (int i = 0; i < s->count; i++) {
        Part *p = &s->part[i];
        int size = gameSize(p->tool), x = p->x, y = p->y;
        p->x = s->h - 1 - y;
        p->y = x + size - 1;
        p->dir = (p->dir + 1) % 4;
        int lx = p->lx;
        p->lx = -p->ly;
        p->ly = lx;
        if (p->config && p->tool >= TOOL_MICRO && p->tool <= TOOL_HYPER) {      // its links turn with it
            char *at = s->code + p->config - 1;
            for (int k = 0, n = *at++; k < n; k++, at += 2) {
                // offsets run between bottom-left tiles: the other block's size is not known, a tile is meant
                signed char dx = at[0], dy = at[1];
                at[0] = -dy; at[1] = dx;
            }
        }
    }
    int w = s->w;
    s->w = s->h; s->h = w;
}

// Put it down with its top left corner there: what can be built is, the rest is left out.
int gamePaste(Game *g, const Schematic *s, int x, int y) {
    static bool placed[SCHEMATIC_PARTS];
    int n = 0, bridge = g->lastBridge, driver = g->lastDriver;
    for (int i = 0; i < s->count; i++) {
        const Part *p = &s->part[i];
        g->lastBridge = g->lastDriver = 0;               // their links are set below
        placed[i] = gameBuild(g, p->tool, x + p->x, y + p->y, p->dir);
        n += placed[i];
    }
    g->lastBridge = bridge; g->lastDriver = driver;
    for (int i = 0; i < s->count; i++) {
        const Part *p = &s->part[i];
        if (!placed[i]) continue;
        int cx = x + p->x, cy = y + p->y, cell = cy * g->w + cx, kind = g->kind[cell];
        if (kind == CELL_EMPTY || isDrill(kind) || isBelt(kind)) continue;
        Defense *d = &g->defenses[g->index[cell]];
        if (isProcessor(kind) && p->config) {
            Proc *q = gameProc(g, cell);
            const char *at = s->code + p->config - 1;
            int links = *at++;
            if (q) {
                q->linkCount = 0;
                for (int k = 0; k < links; k++, at += 2) {
                    int to = cell + (signed char)at[1] * g->w + (signed char)at[0];
                    if (to >= 0 && to < g->w * g->h && q->linkCount < LOGIC_LINKS) q->links[q->linkCount++] = to;
                }
                gameProcCode(q, at);
            }
        } else if (p->link && inside(g, cx + p->lx, cy + p->ly) && g->kind[(cy + p->ly) * g->w + cx + p->lx] == kind)
            d->ammo = (cy + p->ly) * g->w + cx + p->lx + 1;
        else if (gameConfigurable(g, cx, cy) && p->config) gameConfigure(g, cx, cy, p->config);
    }
    return n;
}
