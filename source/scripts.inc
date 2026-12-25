// What the maps of Erekir script: a map that grows, enemy factories that start on cue, and the odd
// strike or arrival. Included by game.c. GPL-3.0. The tables come from the maps' world processors.
#include "scripts_gen.h"

static const Script *scripts(const Game *g, int *count) {
    for (int i = 0; SCRIPTS[i].list; i++)
        if (SCRIPTS[i].sector == g->sector) { *count = SCRIPTS[i].count; return SCRIPTS[i].list; }
    *count = 0;
    return NULL;
}

bool gameInArea(const Game *g, int x, int y) {
    return x >= g->areaX0 && x < g->areaX1 && y >= g->areaY0 && y < g->areaY1;
}

static int foeCores(const Game *g) {
    int n = 0;
    for (int i = 0; i < g->coreCount; i++) n += g->foeAt[(int)g->cores[i][1] * g->w + (int)g->cores[i][0]] != 0;
    return n;
}

static bool happened(const Game *g, const Script *s) {
    switch (s->when) {
    case WHEN_GOAL: return g->goalsDone >> s->at & 1;
    case WHEN_MINUTE: return g->clockTicks >= s->at * 3600;
    case WHEN_WAVE: return g->wave >= s->at;
    case WHEN_GONE: return !g->foeAt[s->gy * g->w + s->gx];
    case WHEN_LASTCORE: return foeCores(g) == 1;
    default: return true;
    }
}

// Once a sector is taken, all of it is open and nothing is scripted any more.
void gameRefreshArea(Game *g) {
    int count;
    const Script *list = scripts(g, &count);
    g->areaX0 = g->areaY0 = 0;
    g->areaX1 = g->w;
    g->areaY1 = g->h;
    for (int i = 0; !g->invaded && i < count; i++) {
        const Script *s = &list[i];
        if (s->does != DO_AREA || !happened(g, s)) continue;
        g->areaX0 = s->x; g->areaY0 = s->y;
        g->areaX1 = s->x + s->w; g->areaY1 = s->y + s->h;
    }
}

// Whether the enemy building on this cell is working yet.
static bool enabledAt(const Game *g, int cell) {
    int count;
    const Script *list = scripts(g, &count);
    for (int i = 0; !g->invaded && i < count; i++)
        if (list[i].does == DO_ENABLE && list[i].y * g->w + list[i].x == cell) return happened(g, &list[i]);
    return true;
}

// The current wave, arriving at one point.
static void arrive(Game *g, int x, int y) {
    const Sector *sector = &SECTORS[g->sector];
    for (int k = 0; k < sector->groups; k++) {
        const SpawnGroup *s = &sector->group[k];
        if (g->wave < s->begin || g->wave > s->end || (g->wave - s->begin) % s->spacing) continue;
        int n = s->amount + (int)(((g->wave - s->begin) / s->spacing) / s->scaling);
        if (n > s->max) n = s->max;
        if (n > 0) spawnAt(g, x, y, false, s, (int)(n * g->spawnScale + 0.5f), 0);
    }
    sound(g, SND_WAVE_SPAWN, -1, -1);
    g->wave++;
}

// A strike on your side. The port has no spare cores to fall back on, so the core is spared.
static void blast(Game *g, int cx, int cy, int radius, int damage) {
    for (int y = cy - radius; y <= cy + radius; y++)
        for (int x = cx - radius; x <= cx + radius; x++)
            if (inside(g, x, y) && hypotf(x - cx, y - cy) <= radius && !isCore(g, x, y) && g->kind[y * g->w + x])
                hurtBuilding(g, y * g->w + x, damage);
    for (int i = 0; i < g->allyCount; i++)
        if (hypotf(g->allies[i].x - cx - 0.5f, g->allies[i].y - cy - 0.5f) <= radius) hurtUnit(&g->allies[i], damage);
    sound(g, SND_EXPLOSION_CORE, cx, cy);
}

static void tickScripts(Game *g) {
    int count;
    const Script *list = scripts(g, &count);
    if (!count || g->invaded || g->clockTicks % 30) return;
    gameRefreshArea(g);
    for (int i = 0; i < count; i++) {
        const Script *s = &list[i];
        if (s->does == DO_AREA || s->does == DO_ENABLE || !happened(g, s)) continue;
        if (s->when == WHEN_LASTCORE) {                       // once a minute while it holds
            if (g->clockTicks % 3600 == 0) arrive(g, s->x, s->y);
            continue;
        }
        if (g->fired >> i & 1) continue;
        g->fired |= 1u << i;
        if (s->does == DO_BLAST) blast(g, s->x, s->y, s->w, s->h);
        else if (s->does == DO_WAVE) arrive(g, s->x, s->y);
        else if (s->does == DO_SPAWN)
            for (int k = 0; k < s->h && g->unitCount < MAX_UNITS; k++)
                g->units[g->unitCount++] = (Unit){.type = s->w, .hp = UNITS[s->w].hp * g->healthScale,
                                                  .x = s->x + 0.5f + k, .y = s->y + 0.5f, .angle = 1.5708f};
    }
}
