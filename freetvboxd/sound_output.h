#ifndef FREETVBOX_SOUND_OUTPUT_H
#define FREETVBOX_SOUND_OUTPUT_H

#include "sound_engine.h"
#include "sound_pack.h"
#include "sound_ring.h"

enum sound_hold {
  SOUND_HOLD_PLAYER = 1 << 0,
  SOUND_HOLD_STANDBY = 1 << 1,
  SOUND_HOLD_EXPERIMENT = 1 << 2,
  SOUND_HOLD_START = 1 << 3,
};

enum sound_intro_state {
  SOUND_INTRO_SILENT,
  SOUND_INTRO_OPENING,
  SOUND_INTRO_READY,
  SOUND_INTRO_PLAYING,
};

void sound_output_start(void);
void sound_output_play(const char *name);
int sound_output_cue(const char *name, int big);
struct sound_pack *sound_output_use_pack(struct sound_pack *pack);
void sound_output_engine(const struct sound_engine_drive *drive);
void sound_output_attach_game(struct sound_ring *ring);
void sound_output_detach_game(void);
void sound_output_pause_game(int paused);
void sound_output_music(const char *song);
void sound_output_pause_music(int paused);
int sound_output_intro_prepare(const struct sound_clip *clip);
void sound_output_intro_start(void);
enum sound_intro_state sound_output_intro_state(int *starts_in_ms);
void sound_output_intro_stop(void);
void sound_output_hold(enum sound_hold reason, int held);

#endif
