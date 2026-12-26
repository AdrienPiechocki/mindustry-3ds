// Erekir's fog of war, as in the game: ground never seen is black, ground seen but not watched is
// dimmed and hides the enemy. Kept on squares of two tiles. GPL-3.0.
static int sectorFog(const Game *g) { return SECTORS[g->sector].fog; }

bool gameSeen(const Game *g, int x, int y) {
    return !sectorFog(g) || (inside(g, x, y) && g->seen[y / FOG_CELL * FOG_SIDE + x / FOG_CELL]);
}
bool gameSighted(const Game *g, int x, int y) {
    return !sectorFog(g) || (inside(g, x, y) && g->sighted[y / FOG_CELL * FOG_SIDE + x / FOG_CELL]);
}

static void reveal(Game *g, float x, float y, float radius) {
    float cx = x / FOG_CELL, cy = y / FOG_CELL, r = radius / FOG_CELL;
    int wide = (g->w + FOG_CELL - 1) / FOG_CELL, tall = (g->h + FOG_CELL - 1) / FOG_CELL;
    int y0 = (int)(cy - r), y1 = (int)(cy + r);
    for (int j = y0 < 0 ? 0 : y0; j <= y1 && j < tall; j++) {
        float dy = j + 0.5f - cy, half = r * r - dy * dy;
        if (half < 0) continue;
        half = sqrtf(half);
        int a = (int)(cx - half + 0.5f), b = (int)(cx + half + 0.5f);
        if (a < 0) a = 0;
        if (b > wide) b = wide;
        if (b > a) {
            memset(&g->sighted[j * FOG_SIDE + a], 1, b - a);
            memset(&g->seen[j * FOG_SIDE + a], 1, b - a);
        }
    }
}

void gameSee(Game *g, int x, int y) { reveal(g, x + 0.5f, y + 0.5f, 6); }

// What everything of yours can see: the core and radars far, turrets to their range, units around them.
static void lookAround(Game *g) {
    memset(g->sighted, 0, sizeof g->sighted);
    reveal(g, g->coreLeft + g->coreSize * 0.5f, g->coreTop + g->coreSize * 0.5f,
           (int)((30 + 20 * g->coreSize) / 8.0f * 3) + 13);
    for (int i = 0; i < g->defenseCount; i++) {
        const Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x, kind = g->kind[cell];
        if (g->todo[cell]) continue;
        float size = sizeOf(kind), radius = 3;
        if (kind == CELL_RADAR) radius = RADAR_RANGE * d->progress;
        else if (isTurret(kind)) radius = turretOf(kind)->range;
        if (radius > 0) reveal(g, d->x + size * 0.5f, d->y + 1 - size * 0.5f, radius);
    }
    for (int i = 0; i < g->drillCount; i++) reveal(g, g->drills[i].x + 0.5f, g->drills[i].y + 0.5f, 3);
    for (int i = 0; i < g->allyCount; i++) reveal(g, g->allies[i].x, g->allies[i].y, 21.75f);
    if (!g->drone.respawn) reveal(g, g->drone.x, g->drone.y, 21.75f);
}

static void tickFog(Game *g) {
    if (!sectorFog(g)) return;
    for (int i = 0; i < g->defenseCount; i++) {          // a radar opens up over ten seconds
        Defense *d = &g->defenses[i];
        int cell = d->y * g->w + d->x;
        if (g->kind[cell] != CELL_RADAR || g->todo[cell]) continue;
        d->progress = fminf(1, d->progress + d->item / 1000.0f / RADAR_TICKS);
    }
    if (g->pulse % 12 == 0) lookAround(g);
}
