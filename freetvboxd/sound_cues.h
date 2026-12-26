#ifndef FREETVBOX_SOUND_CUES_H
#define FREETVBOX_SOUND_CUES_H

#include <stdint.h>
#include "sound_pack.h"

#define SOUND_CUE_LINES 32
#define SOUND_CUE_VOICE_GAP_MS 3000
#define SOUND_CUE_VOICE_LINE_MS 10000
#define SOUND_CUE_CROWD_GAP_MS 1500
#define SOUND_CUE_CROWD_LINE_MS 4000
#define SOUND_CUE_VOICE_DELAY_MS 450
#define SOUND_CUE_AFTER_EFFECT_MS 80
#define SOUND_CUE_EFFECT_WAIT_MS 1200
#define SOUND_CUE_SAME_EVENT_MS 40

enum sound_cue_slot { SOUND_CUE_ANNOUNCER, SOUND_CUE_CROWD };

struct sound_cue_line {
  char name[SOUND_PACK_NAME_BYTES];
  int last_take;
  int64_t ready_ms;
};

struct sound_cues {
  struct sound_cue_line lines[SOUND_CUE_LINES];
  int line_count;
  int64_t slot_ready_ms[2];
  int waiting_clip;
  int64_t waiting_due_ms;
  int64_t waiting_since_ms;
};

void sound_cues_reset(struct sound_cues *cues);
int sound_cues_pick(struct sound_cues *cues, const char *name, int takes, int64_t now_ms,
  uint32_t random, int big);
enum sound_cue_slot sound_cue_slot_of(const char *name);
int64_t sound_cue_voice_due_ms(int64_t now_ms, int64_t effect_left_ms);
void sound_cues_wait(struct sound_cues *cues, int clip, int64_t now_ms,
  int64_t effect_left_ms);
void sound_cues_effect_started(struct sound_cues *cues, int64_t now_ms, int64_t effect_ms);
int sound_cues_take_due(struct sound_cues *cues, int64_t now_ms);
int sound_cues_waiting(const struct sound_cues *cues);
void sound_cues_cancel(struct sound_cues *cues);

#endif
