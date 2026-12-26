// Sound effects through ndsp, channel 0 being the music's. GPL-3.0.
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sfx.h"
#include "sounds_gen.h"

#define RATE 22050
#define VOICES 12
#define SPACING 5                      // frames between two starts of the same sound

static const struct { const char *file[2]; float gain; } SOUNDS[SOUND_COUNT] = SOUND_FILES;
static struct { s16 *data; u32 samples; } clips[SOUND_COUNT][2];
static ndspWaveBuf waves[VOICES];
static int playing[VOICES], quiet[SOUND_COUNT];
static const char *const LOOPS[LOOP_COUNT] = LOOP_FILES;
static struct { s16 *data; u32 samples; } loops[LOOP_COUNT];
static ndspWaveBuf loopWaves[LOOP_VOICES];
static int looping[LOOP_VOICES];
static bool ready;

void sfxInit(void) {
    for (int id = 1; id < SOUND_COUNT; id++)
        for (int v = 0; v < 2 && SOUNDS[id].file[v]; v++) {
            char path[80];
            snprintf(path, sizeof path, "romfs:/sfx/%s.raw", SOUNDS[id].file[v]);
            FILE *f = fopen(path, "rb");
            if (!f) continue;
            fseek(f, 0, SEEK_END);
            long size = ftell(f);
            rewind(f);
            s16 *data = size > 1 ? linearAlloc(size) : NULL;
            if (data && fread(data, 1, size, f) == (size_t)size) {
                DSP_FlushDataCache(data, size);
                clips[id][v].data = data;
                clips[id][v].samples = size / 2;
            }
            fclose(f);
        }
    for (int i = 0; i < VOICES; i++) {
        ndspChnReset(i + 1);
        ndspChnSetInterp(i + 1, NDSP_INTERP_LINEAR);
        ndspChnSetFormat(i + 1, NDSP_FORMAT_MONO_PCM16);
    }
    for (int id = 1; id < LOOP_COUNT; id++) {
        char path[80];
        snprintf(path, sizeof path, "romfs:/sfx/%s.raw", LOOPS[id]);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        rewind(f);
        s16 *data = size > 1 ? linearAlloc(size) : NULL;
        if (data && fread(data, 1, size, f) == (size_t)size) {
            DSP_FlushDataCache(data, size);
            loops[id].data = data;
            loops[id].samples = size / 2;
        }
        fclose(f);
    }
    for (int i = 0; i < LOOP_VOICES; i++) {
        int channel = VOICES + 1 + i;
        ndspChnReset(channel);
        ndspChnSetInterp(channel, NDSP_INTERP_LINEAR);
        ndspChnSetFormat(channel, NDSP_FORMAT_MONO_PCM16);
        ndspChnSetRate(channel, RATE);
    }
    memset(waves, 0, sizeof waves);
    ready = true;
}

void sfxPlay(int id, float volume, float pan) {
    if (!ready || id <= 0 || id >= SOUND_COUNT || volume <= 0.02f || quiet[id]) return;
    int v = SOUNDS[id].file[1] ? rand() & 1 : 0;
    if (!clips[id][v].data) return;
    int free = -1, alike = 0;
    for (int i = 0; i < VOICES; i++) {
        bool busy = waves[i].status == NDSP_WBUF_QUEUED || waves[i].status == NDSP_WBUF_PLAYING;
        if (!busy) free = i;
        else alike += playing[i] == id;
    }
    if (free < 0 || alike >= 3) return;
    quiet[id] = SPACING;
    playing[free] = id;
    float level = volume * SOUNDS[id].gain, mix[12] = {0};
    mix[0] = level * (pan > 0 ? 1 - pan : 1);
    mix[1] = level * (pan < 0 ? 1 + pan : 1);
    ndspChnSetMix(free + 1, mix);
    ndspChnSetRate(free + 1, RATE * (0.95f + (rand() % 100) / 1000.0f));     // never twice the same
    memset(&waves[free], 0, sizeof waves[free]);
    waves[free].data_pcm16 = clips[id][v].data;
    waves[free].nsamples = clips[id][v].samples;
    ndspChnWaveBufAdd(free + 1, &waves[free]);
}

void sfxLoop(int voice, int loop, float volume) {
    if (!ready || voice < 0 || voice >= LOOP_VOICES) return;
    int channel = VOICES + 1 + voice;
    if (volume <= 0.002f || loop <= 0 || loop >= LOOP_COUNT || !loops[loop].data) loop = 0;
    if (loop != looping[voice]) {
        looping[voice] = loop;
        ndspChnWaveBufClear(channel);
        if (loop) {
            memset(&loopWaves[voice], 0, sizeof loopWaves[voice]);
            loopWaves[voice].data_pcm16 = loops[loop].data;
            loopWaves[voice].nsamples = loops[loop].samples;
            loopWaves[voice].looping = true;
            ndspChnWaveBufAdd(channel, &loopWaves[voice]);
        }
    }
    if (loop) {
        float mix[12] = {volume, volume};
        ndspChnSetMix(channel, mix);
    }
}

void sfxFrame(void) {
    for (int id = 0; id < SOUND_COUNT; id++) if (quiet[id]) quiet[id]--;
}

void sfxExit(void) {
    if (!ready) return;
    for (int i = 0; i < VOICES + LOOP_VOICES; i++) ndspChnReset(i + 1);
    for (int id = 0; id < LOOP_COUNT; id++) if (loops[id].data) linearFree(loops[id].data);
    for (int id = 0; id < SOUND_COUNT; id++)
        for (int v = 0; v < 2; v++) if (clips[id][v].data) linearFree(clips[id][v].data);
    ready = false;
}
