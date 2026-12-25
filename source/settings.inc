// The options and their screen. Included by main.c. GPL-3.0.
#define SETTINGS_MAGIC 0x32544553u   // "SET2"
#define SETTINGS_V1 0x31544553u      // without the volume of the effects
typedef struct { uint32_t magic; uint8_t french, music, difficulty, invasions, fps, sfx, test; } Settings;
static Settings settings = {SETTINGS_MAGIC, 0, 8, 2, 1, 0, 8, 0};
static bool audioReady;
#define L(en, fr) (settings.french ? (fr) : (en))

static void readSettings(void) {
    FILE *f = fopen(SAVE_DIR "/settings.bin", "rb");
    if (!f) return;
    Settings read;
    if (fread(&read, sizeof read, 1, f) == 1 && (read.magic == SETTINGS_MAGIC || read.magic == SETTINGS_V1)
            && read.french < 2 && read.music <= 10 && read.difficulty < 5) {
        if (read.magic == SETTINGS_V1 || read.sfx > 10) read.sfx = settings.sfx;
        if (read.test > 1) read.test = 0;
        read.magic = SETTINGS_MAGIC;
        settings = read;
    }
    fclose(f);
}

// The test mode has its own games and progress: the real ones are left alone.
static const char *saveDir(void) { return settings.test ? SAVE_DIR "/test" : SAVE_DIR; }

static void writeSettings(void) {
    FILE *f = fopen(SAVE_DIR "/settings.bin", "wb");
    if (f) { fwrite(&settings, sizeof settings, 1, f); fclose(f); }
}
