// The first two sectors teach the game, as the original objectives do. Included by game.c. GPL-3.0.
// Texts follow the game's, rewritten for the 3DS controls.
enum { GOAL_MINE, GOAL_BUILT, GOAL_DELIVER, GOAL_AMMO, GOAL_POWER, GOAL_DEFEND, GOAL_CAPTURE };
typedef struct { int goal, what, need; bool calm; const char *en, *fr; } Lesson;   // calm: no waves meanwhile

static const Lesson GROUND_ZERO[] = {
    {GOAL_MINE, ITEM_COPPER, 15, true, "Move near copper (stick) and\nhold A to mine it.",
        "Va près du cuivre (stick) et\nmaintiens A pour le miner."},
    {GOAL_BUILT, TOOL_DRILL, 1, true, "R: build mode. Place a\nmechanical drill on the copper.",
        "R : mode construction. Pose une\nforeuse mécanique sur le cuivre."},
    {GOAL_DELIVER, ITEM_COPPER, 5, true, "Draw conveyors with the stylus\nfrom the drill to your core.",
        "Trace des convoyeurs au stylet\nde la foreuse jusqu'au noyau."},
    {GOAL_DELIVER, ITEM_COPPER, 40, true, "Place more drills and bring\ntheir copper to the core.",
        "Pose d'autres foreuses et\namène leur cuivre au noyau."},
    {GOAL_DELIVER, ITEM_LEAD, 15, true, "Lead is useful too.\nBring some lead to the core.",
        "Le plomb aussi est utile.\nAmène du plomb au noyau."},
    {GOAL_BUILT, TOOL_DUO, 2, true, "Place 2 Duo turrets to\ndefend your core.",
        "Pose 2 Duos pour défendre\nton noyau."},
    {GOAL_AMMO, TOOL_DUO, 2, true, "Duos shoot copper.\nSupply them with conveyors.",
        "Les Duos tirent avec du cuivre.\nAmène-le-leur par convoyeur."},
    {GOAL_BUILT, TOOL_WALL, 6, true, "Surround your turrets with\ncopper walls.",
        "Entoure tes tourelles de murs\nde cuivre."},
    {GOAL_DEFEND, 0, 1, false, "Enemies are coming!\nDefend (SELECT: call wave).",
        "Des ennemis arrivent !\nDéfends-toi (SELECT : vague)."},
    {GOAL_BUILT, TOOL_SCATTER, 1, false, "Against flying units,\nplace a Scatter turret.",
        "Contre les unités volantes,\npose un Disperseur."},
    {GOAL_AMMO, TOOL_SCATTER, 1, false, "Supply the Scatter with lead\nusing conveyors.",
        "Alimente le Disperseur en plomb\navec des convoyeurs."},
    {GOAL_CAPTURE, 0, 0, false, "Reinforce and survive to the\nlast wave to capture!",
        "Renforce ta base et tiens jusqu'à\nla dernière vague : capture !"},
};
static const Lesson FROZEN_FOREST[] = {
    {GOAL_DELIVER, ITEM_COAL, 5, false, "Mine coal with drills and\nbring it to the core.",
        "Mine du charbon avec des foreuses\net amène-le au noyau."},
    {GOAL_BUILT, TOOL_PRESS, 1, false, "Place a graphite press.",
        "Pose une presse à graphite."},
    {GOAL_DELIVER, ITEM_GRAPHITE, 5, false, "Feed the press with coal, then\nbring its graphite to the core.",
        "Amène du charbon à la presse, puis\nson graphite au noyau."},
    {GOAL_BUILT, TOOL_GENERATOR, 1, false, "Coal also makes power:\nplace a combustion generator.",
        "Le charbon fait aussi de l'énergie :\npose un générateur à combustion."},
    {GOAL_POWER, 0, 1, false, "Bring coal to the generator.",
        "Amène du charbon au générateur."},
    {GOAL_BUILT, TOOL_NODE, 1, false, "Power nodes carry power.\nPlace one near the generator.",
        "Un transmetteur porte l'énergie.\nPose-en un près du générateur."},
    {GOAL_BUILT, TOOL_ARC, 1, false, "The Arc turret uses power.\nPlace one near the node.",
        "La tourelle Arc utilise l'énergie.\nPose-en une près du transmetteur."},
};

static const Lesson *lessons(const Game *g, int *count) {
    if (g->sector == 0) { *count = sizeof GROUND_ZERO / sizeof *GROUND_ZERO; return GROUND_ZERO; }
    if (g->sector == 1) { *count = sizeof FROZEN_FOREST / sizeof *FROZEN_FOREST; return FROZEN_FOREST; }
    *count = 0;
    return NULL;
}

static const Lesson *lesson(const Game *g) {
    int count;
    const Lesson *list = lessons(g, &count);
    return g->tutorial > 0 && g->tutorial <= count ? &list[g->tutorial - 1] : NULL;
}

// Something the running step counts: an item mined by the drone, or brought by a belt.
static void note(Game *g, int goal, int item) {
    const Lesson *l = lesson(g);
    if (l && l->goal == goal && l->what == item) g->tutorialCount++;
}

static int lessonHave(const Game *g, const Lesson *l) {
    int have = 0, cell;
    switch (l->goal) {
    case GOAL_MINE:
    case GOAL_DELIVER: return g->tutorialCount;
    case GOAL_BUILT:
        for (int i = 0; i < g->conveyorCount; i++) {
            cell = g->conveyors[i].y * g->w + g->conveyors[i].x;
            have += g->kind[cell] == l->what + 1 && !g->todo[cell];
        }
        for (int i = 0; i < g->drillCount; i++) {
            cell = g->drills[i].y * g->w + g->drills[i].x;
            have += g->kind[cell] == l->what + 1 && !g->todo[cell];
        }
        for (int i = 0; i < g->defenseCount; i++) {
            cell = g->defenses[i].y * g->w + g->defenses[i].x;
            have += g->kind[cell] == l->what + 1 && !g->todo[cell];
        }
        return have;
    case GOAL_AMMO:
        for (int i = 0; i < g->defenseCount; i++) {
            cell = g->defenses[i].y * g->w + g->defenses[i].x;
            have += g->kind[cell] == l->what + 1 && g->defenses[i].ammo > 0;
        }
        return have;
    case GOAL_POWER:
        for (int i = 0; i < g->defenseCount; i++) {
            cell = g->defenses[i].y * g->w + g->defenses[i].x;
            have += g->kind[cell] == CELL_GENERATOR && g->defenses[i].progress > 0;
        }
        return have;
    case GOAL_DEFEND: return g->wave > 0 && !g->unitCount;
    }
    return 0;
}

static void tickTutorial(Game *g) {
    for (;;) {
        const Lesson *l = lesson(g);
        if (!l || l->goal == GOAL_CAPTURE || lessonHave(g, l) < l->need) return;
        int count;
        lessons(g, &count);
        g->tutorialCount = 0;
        g->tutorial = g->tutorial < count ? g->tutorial + 1 : 0;
        const Lesson *next = lesson(g);                  // no long wait for the first enemies
        if (next && next->goal == GOAL_DEFEND && g->waveTimer > 45 * 60) g->waveTimer = 45 * 60;
    }
}

void gameTutorialStart(Game *g) {
    int count;
    g->tutorial = lessons(g, &count) ? 1 : 0;
    g->tutorialCount = 0;
}

bool gameTutorialCalm(const Game *g) {
    const Lesson *l = lesson(g);
    return l && l->calm;
}

const char *gameTutorialText(const Game *g, bool french) {
    const Lesson *l = lesson(g);
    return !l ? NULL : french ? l->fr : l->en;
}

int gameTutorialTool(const Game *g) {
    const Lesson *l = lesson(g);
    if (!l) return -1;
    if (l->goal == GOAL_DELIVER) return TOOL_CONVEYOR;
    return l->goal == GOAL_BUILT || l->goal == GOAL_AMMO ? l->what : -1;
}

void gameTutorialProgress(const Game *g, int *have, int *need) {
    const Lesson *l = lesson(g);
    *have = *need = 0;
    if (!l || l->goal == GOAL_CAPTURE || l->goal == GOAL_DEFEND) return;
    *need = l->need;
    *have = lessonHave(g, l);
    if (*have > *need) *have = *need;
}
