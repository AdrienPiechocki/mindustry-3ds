// Music through ndsp, decoded with Tremor. GPL-3.0.
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <tremor/ivorbisfile.h>
#include "audio.h"

#define RATE 32000                     // the music is re-encoded to this, in mono
#define SAMPLES 4096                   // per buffer, about an eighth of a second
#define BUFFERS 4

static ndspWaveBuf waves[BUFFERS];
static s16 *data;
static Thread thread;
static LightEvent wake;
static LightLock lock;
static char wanted[64];
static volatile bool quit, changed, playing;
static bool ready;

static void needMore(void *unused) { (void)unused; LightEvent_Signal(&wake); }

static void stream(void *unused) {
    (void)unused;
    static OggVorbis_File file;
    bool open = false;
    int section = 0;
    while (!quit) {
        if (changed) {
            char path[sizeof wanted];
            LightLock_Lock(&lock);
            strcpy(path, wanted);
            changed = false;
            LightLock_Unlock(&lock);
            if (open) ov_clear(&file);
            open = false;
            ndspChnWaveBufClear(0);
            for (int i = 0; i < BUFFERS; i++) waves[i].status = NDSP_WBUF_DONE;
            FILE *f = path[0] ? fopen(path, "rb") : NULL;
            if (f && ov_open(f, &file, NULL, 0)) { fclose(f); f = NULL; }
            open = f != NULL;
            if (!open && !changed) playing = false;
        }
        for (int i = 0; open && !changed && i < BUFFERS; i++) {
            if (waves[i].status != NDSP_WBUF_DONE && waves[i].status != NDSP_WBUF_FREE) continue;
            char *out = (char *)waves[i].data_pcm16;
            int filled = 0;
            while (filled < SAMPLES * 2) {
                long got = ov_read(&file, out + filled, SAMPLES * 2 - filled, &section);
                if (got <= 0) break;
                filled += got;
            }
            if (filled < 2) {                            // the end
                ov_clear(&file);
                open = false;
                break;
            }
            waves[i].nsamples = filled / 2;
            DSP_FlushDataCache(out, filled);
            ndspChnWaveBufAdd(0, &waves[i]);
        }
        if (!open && !changed && !ndspChnIsPlaying(0)) playing = false;
        LightEvent_Wait(&wake);
    }
    if (open) ov_clear(&file);
}

bool audioInit(void) {
    if (R_FAILED(ndspInit())) return false;
    data = linearAlloc(SAMPLES * 2 * BUFFERS);
    if (!data) { ndspExit(); return false; }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(0);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, RATE);
    ndspChnSetFormat(0, NDSP_FORMAT_MONO_PCM16);
    memset(waves, 0, sizeof waves);
    for (int i = 0; i < BUFFERS; i++) {
        waves[i].data_pcm16 = data + i * SAMPLES;
        waves[i].status = NDSP_WBUF_DONE;
    }
    LightEvent_Init(&wake, RESET_ONESHOT);
    LightLock_Init(&lock);
    ndspSetCallback(needMore, NULL);
    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    thread = threadCreate(stream, NULL, 32 * 1024, priority - 1, -2, false);   // ahead of the game
    ready = thread != NULL;
    if (!ready) { linearFree(data); ndspExit(); }
    return ready;
}

void audioPlay(const char *path) {
    if (!ready) return;
    LightLock_Lock(&lock);
    snprintf(wanted, sizeof wanted, "%s", path ? path : "");
    changed = true;
    playing = path != NULL;
    LightLock_Unlock(&lock);
    LightEvent_Signal(&wake);
}

bool audioPlaying(void) { return ready && playing; }

void audioVolume(float volume) {
    if (!ready) return;
    float mix[12] = {volume, volume};
    ndspChnSetMix(0, mix);
}

void audioExit(void) {
    if (!ready) return;
    quit = true;
    LightEvent_Signal(&wake);
    threadJoin(thread, U64_MAX);
    threadFree(thread);
    ndspChnReset(0);
    linearFree(data);
    ndspExit();
    ready = false;
}
