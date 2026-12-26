// Sound effects, mixed by the DSP beside the music. GPL-3.0.
#pragma once

void sfxInit(void);                   // after a successful audioInit
// volume 0..1, pan -1 (left) .. 1 (right). A sound asked for too often is dropped.
void sfxPlay(int id, float volume, float pan);
// One of the loop voices: what plays there and how loud; 0 silences it.
#define LOOP_VOICES 5
void sfxLoop(int voice, int loop, float volume);
void sfxFrame(void);                  // once a frame
void sfxExit(void);                   // before audioExit
