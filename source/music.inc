// Which track plays when, after the game's own rules. Included by main.c. GPL-3.0.
enum { MUSIC_MENU, MUSIC_PLANET, MUSIC_GAME };

static void track(const char *name) {
    char path[48];
    snprintf(path, sizeof path, "romfs:/music/%s.ogg", name);
    audioPlay(path);
}

static void musicFrame(int mode) {
    static const char *const AMBIENT[] = {"game1", "game3", "game6", "game8", "game9", "fine"},
                      *const DARK[] = {"game2", "game5", "game7", "game4"}, *const BOSS[] = {"boss1", "boss2", "game2", "game5"};
    static int now = -1, silence, wave, alarm, fade;
    static bool finale;
    bool entered = mode != now;
    now = mode;
    if (entered) fade = 0;
    if (fade < 120) fade++;
    audioVolume(settings.music / 10.0f * fade / 120);
    if (!settings.music) {
        if (audioPlaying()) audioPlay(NULL);
        now = -1;
        return;
    }
    if (mode != MUSIC_GAME) {                                  // one track, over and over
        if (entered || !audioPlaying()) track(mode == MUSIC_MENU ? "menu" : "launch");
        return;
    }
    if (entered) { track("land"); silence = 0; wave = game.wave; alarm = 0; finale = false; return; }
    if (game.wave > wave) alarm = 10 * 60;                     // some waves start a track
    wave = game.wave;
    bool wanted = false;
    if (alarm && !--alarm) wanted = rand() % 100 < 46;
    if (!audioPlaying() && ++silence > 3 * 60 * 60) {          // and now and then, after a quiet time
        silence = 0;
        wanted = rand() % 100 < 80;
    }
    bool last = game.state == STATE_PLAYING && game.wave >= game.lastWave && game.unitCount;
    if (last && !finale) {                                     // the last wave
        finale = true;
        track(BOSS[rand() % 4]);
    } else if (wanted && !audioPlaying()) {
        bool dark = game.coreHealth < gameCoreMax(&game) * 0.85f || rand() % 100 < 10 + game.unitCount * 100 / 70;
        track(dark ? DARK[rand() % 4] : AMBIENT[rand() % 6]);
        silence = 0;
    }
}
