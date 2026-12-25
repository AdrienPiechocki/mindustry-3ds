// The sectors' objectives, as their maps script them. Included by game.c. GPL-3.0.
#include "objectives_gen.h"

static const Objective *objectives(const Game *g, int *count) {
    for (int i = 0; OBJECTIVES[i].list; i++)
        if (OBJECTIVES[i].sector == g->sector) { *count = OBJECTIVES[i].count; return OBJECTIVES[i].list; }
    *count = 0;
    return NULL;
}

// How far an objective has got. Its aim is o->count, or o->ticks for a timer.
static int reached(const Game *g, const Objective *o, int i) {
    int n = 0;
    switch (o->kind) {
    case OBJ_TIMER: return g->goalTicks[i];
    case OBJ_DESTROYUNITS: return g->unitCount ? 0 : o->count;       // the ones a script sent
    case OBJ_BUILDCOUNT:
        for (int k = 0; k < g->w * g->h && n < o->count; k++)
            if (g->kind[k] == o->what + 1 && !g->todo[k] && anchor(g, k) == k) n++;
        return n;
    case OBJ_UNITCOUNT:
        for (int k = 0; k < g->allyCount; k++) n += g->allies[k].type == o->what;
        return n;
    case OBJ_COREITEM: case OBJ_ITEM: case OBJ_PRODUCE: return g->inventory[o->what];
    case OBJ_DESTROYBLOCK: case OBJ_DESTROYBLOCKS:
        return inside(g, o->x, o->y) && g->foeAt[o->y * g->w + o->x] ? 0 : o->count;
    default: return o->count;                            // nothing the port can check
    }
}

static void tickObjectives(Game *g) {
    int count;
    const Objective *list = objectives(g, &count);
    for (int i = 0; i < count; i++) {
        const Objective *o = &list[i];
        if ((g->goalsDone >> i & 1) || (g->goalsDone & o->parents) != o->parents) continue;
        if (o->kind == OBJ_TIMER) g->goalTicks[i]++;
        else if ((g->clockTicks % 30) != 0) continue;    // counting the map is slow
        if (reached(g, o, i) >= (o->kind == OBJ_TIMER ? o->ticks : o->count)) g->goalsDone |= 1u << i;
    }
    g->clockTicks++;
}

bool gameObjective(const Game *g, int lang, char *out, int size, int *have, int *need) {
    int count;
    const Objective *list = objectives(g, &count);
    if (g->hideGoals) return false;
    for (int i = 0; i < count; i++) {
        const Objective *o = &list[i];
        if ((g->goalsDone >> i & 1) || (g->goalsDone & o->parents) != o->parents) continue;
        const char *said = o->text[lang];
        const char *mark = strstr(said, "{0}");
        if (o->kind == OBJ_TIMER && mark && o->event) {  // a countdown to something scripted
            int left = (o->ticks - g->goalTicks[i]) / 60;
            if (left < 0) left = 0;
            snprintf(out, size, "%.*s%d:%02d%s", (int)(mark - said), said, left / 60, left % 60, mark + 3);
            *need = *have = 0;
            return true;
        }
        if (o->kind == OBJ_TIMER) {                      // drop countdowns to events the port has not got
            if (mark) { const char *line = strchr(mark, '\n'); said = line ? line + 1 : ""; }
        }
        if (!*said) continue;
        snprintf(out, size, "%s", said);
        *need = o->kind == OBJ_BUILDCOUNT || o->kind == OBJ_UNITCOUNT || o->kind == OBJ_COREITEM ? o->count : 0;
        *have = *need ? reached(g, o, i) : 0;
        return true;
    }
    return false;
}
