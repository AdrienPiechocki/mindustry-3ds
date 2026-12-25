// The options screen. Included by main.c, after the drawing helpers. GPL-3.0.
enum { OPTION_LANGUAGE, OPTION_MUSIC, OPTION_SFX, OPTION_DIFFICULTY, OPTION_INVASIONS, OPTION_FPS, OPTION_TEST, OPTION_ERASE, OPTION_COUNT };
#define OPTION_Y 26
#define OPTION_H 22

static bool wipeArmed, wiped;         // erasing asks for a second tap
static int optionShown;

static const char *difficultyName(int level) {
    static const char *const NAMES[2][5] = {{"Casual", "Easy", "Normal", "Hard", "Eradication"},
                                            {"Détendu", "Facile", "Normal", "Difficile", "Éradication"}};
    return NAMES[settings.french][level];
}

// A tap on the left half of a row goes back, on the right half goes on.
static void tapSettings(int px, int py) {
    int row = py >= OPTION_Y && px >= 16 && px < 304 ? (py - OPTION_Y) / OPTION_H : -1;
    if (row >= OPTION_COUNT) row = -1;
    int way = px < 160 ? -1 : 1;
    if (row >= 0) optionShown = row;
    if (row == OPTION_LANGUAGE) settings.french = !settings.french;
    if (row == OPTION_MUSIC) settings.music = settings.music + way * 2 > 10 ? 10 : settings.music + way * 2 < 0 ? 0 : settings.music + way * 2;
    if (row == OPTION_SFX) settings.sfx = settings.sfx + way * 2 > 10 ? 10 : settings.sfx + way * 2 < 0 ? 0 : settings.sfx + way * 2;
    if (row == OPTION_DIFFICULTY) settings.difficulty = (settings.difficulty + 5 + way) % 5;
    if (row == OPTION_INVASIONS) settings.invasions = !settings.invasions;
    if (row == OPTION_FPS) settings.fps = !settings.fps;
    if (row == OPTION_TEST) { settings.test = !settings.test; switchMode(); }
    if (row >= 0 && row < OPTION_ERASE) writeSettings();
    if (row == OPTION_ERASE && wipeArmed) { eraseSave(); wiped = true; }
    wipeArmed = row == OPTION_ERASE && !wipeArmed;
}

static void drawSettings(void) {
    u32 red = C2D_Color32(230, 80, 80, 255);
    text(16, 4, 0.55f, ACCENT, L("Settings", "Réglages"));
    for (int row = 0; row < OPTION_COUNT; row++) {
        float y = OPTION_Y + row * OPTION_H;
        pane(16, y, 288, OPTION_H - 3);
        if (row == optionShown) frameRect(16, y, 288, OPTION_H - 3, row == OPTION_ERASE ? red : ACCENT);
        const char *name = "", *value = "";
        char volume[16];
        switch (row) {
        case OPTION_LANGUAGE: name = L("Language", "Langue"); value = L("English", "Français"); break;
        case OPTION_MUSIC:
            name = L("Music", "Musique");
            snprintf(volume, sizeof volume, "%d %%", settings.music * 10);
            value = volume;
            break;
        case OPTION_SFX:
            name = L("Sound effects", "Effets sonores");
            snprintf(volume, sizeof volume, "%d %%", settings.sfx * 10);
            value = volume;
            break;
        case OPTION_DIFFICULTY: name = L("Difficulty", "Difficulté"); value = difficultyName(settings.difficulty); break;
        case OPTION_INVASIONS: name = L("Sector invasions", "Secteurs contestés"); value = settings.invasions ? L("On", "Oui") : L("Off", "Non"); break;
        case OPTION_FPS: name = L("Frame rate", "Images par seconde"); value = settings.fps ? L("Shown", "Affiché") : L("Hidden", "Masqué"); break;
        case OPTION_TEST: name = L("Test mode", "Mode test"); value = settings.test ? L("On", "Oui") : L("Off", "Non"); break;
        }
        if (row == OPTION_ERASE) text(28, y + 2, 0.43f, red, wipeArmed ? L("Tap again to confirm", "Toucher encore pour confirmer")
                                      : wiped ? L("All data erased", "Sauvegarde effacée") : L("Erase all data", "Effacer toute la sauvegarde"));
        else {
            text(28, y + 2, 0.43f, WHITE, name);
            text(196, y + 2, 0.43f, ACCENT, value);
        }
    }
    backButton();
}

// The top screen explains the chosen option.
static void drawSettingsHelp(void) {
    const char *help[OPTION_COUNT] = {
        L("English or French.", "Anglais ou français."),
        L("Tap the left half to lower, the right half to raise.\n\nSound needs the DSP firmware of your console\n(see below if it is missing).",
          "Toucher à gauche pour baisser, à droite pour monter.\n\nLe son demande le firmware DSP de la console\n(voir ci-dessous s'il manque)."),
        L("Shots, building, explosions and buttons.\nTap the left half to lower, the right half to raise.",
          "Tirs, construction, explosions et boutons.\nToucher à gauche pour baisser, à droite pour monter."),
        L("Changes the number and health of the enemies,\nand the time between waves.\nIt applies to waves still to come.",
          "Change le nombre et la vie des ennemis,\net le temps entre les vagues.\nS'applique aux vagues à venir."),
        L("While you play, your captured sectors may come\nunder attack. They blink red on the planet:\ngo back and defend them, or lose them\nif their core falls.",
          "Pendant que tu joues, tes secteurs capturés peuvent\nêtre attaqués. Ils clignotent en rouge sur la planète :\nretourne les défendre. Ils sont perdus si leur\nnoyau tombe."),
        L("Shows how smooth the game runs (60 at best).", "Montre la fluidité du jeu (60 au mieux)."),
        L("Every sector and block open, a full core that\ncannot fall, instant building, no tutorial.\n\nIt has its own saves: your real campaign\nis left as it is.",
          "Tous les secteurs et blocs ouverts, un noyau plein\nqui ne tombe pas, construction instantanée,\npas de tutoriel.\n\nIl a ses propres sauvegardes : ta vraie\ncampagne n'est pas touchée."),
        L("Games, captured sectors, research and reserve\nwill all be lost. Settings are kept.",
          "Parties, secteurs capturés, recherche et réserve\nseront perdus. Les réglages restent."),
    };
    text(20, 24, 0.6f, ACCENT, L("Settings", "Réglages"));
    text(20, 64, 0.45f, WHITE, help[optionShown]);
    if (!audioReady) text(20, 160, 0.42f, C2D_Color32(240, 120, 120, 255),
        L("No sound: dump the DSP firmware once.\nPress L + Down + Select, then Miscellaneous\noptions, Dump DSP firmware.",
          "Pas de son : extraire le firmware DSP une fois.\nAppuyer sur L + Bas + Select, puis Miscellaneous\noptions, Dump DSP firmware."));
}
