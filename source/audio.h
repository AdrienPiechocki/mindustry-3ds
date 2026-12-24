// One stream of music, decoded on its own thread. GPL-3.0.
#pragma once
#include <stdbool.h>

bool audioInit(void);                  // false without the DSP firmware dumped on the console
void audioPlay(const char *path);      // an Ogg Vorbis file, played once; NULL stops
bool audioPlaying(void);
void audioVolume(float volume);        // 0..1
void audioExit(void);
