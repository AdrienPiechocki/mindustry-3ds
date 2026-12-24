// The options and their screen. Included by main.c. GPL-3.0.
#define SETTINGS_MAGIC 0x31544553u   // "SET1"
typedef struct { uint32_t magic; uint8_t french, music, difficulty, invasions, fps; } Settings;
static Settings settings = {SETTINGS_MAGIC, 0, 8, 2, 1, 0};
static bool audioReady;
#define L(en, fr) (settings.french ? (fr) : (en))

static void readSettings(void) {
    FILE *f = fopen(SAVE_DIR "/settings.bin", "rb");
    if (!f) return;
    Settings read;
    if (fread(&read, sizeof read, 1, f) == 1 && read.magic == SETTINGS_MAGIC && read.french < 2
            && read.music <= 10 && read.difficulty < 5) settings = read;
    fclose(f);
}

static void writeSettings(void) {
    FILE *f = fopen(SAVE_DIR "/settings.bin", "wb");
    if (f) { fwrite(&settings, sizeof settings, 1, f); fclose(f); }
}
