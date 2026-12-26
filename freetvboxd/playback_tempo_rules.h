#ifndef FREETVBOX_PLAYBACK_TEMPO_RULES_H
#define FREETVBOX_PLAYBACK_TEMPO_RULES_H

#include <stdint.h>

#define PLAYBACK_TEMPO_NORMAL 100
#define PLAYBACK_TEMPO_END_SECONDS 60

struct playback_clock {
  unsigned increment;
  unsigned prescale;
};

struct playback_sound {
  uint8_t stopped;
  uint32_t rate;
  uint8_t muted;
  uint8_t in_step;
  uint8_t unknown[2];
};

struct playback_place {
  int still_recording;
  int position_seconds;
  int length_seconds;
};

struct playback_watch {
  uint32_t last_pts;
  int still;
};

struct playback_sight {
  uint32_t pts;
  int64_t since_change_ms;
  unsigned position_ms;
  unsigned total_ms;
};

struct playback_seek {
  int waiting;
  unsigned target_ms;
  uint32_t pts;
  int64_t at_ms;
};

struct playback_reading {
  int known;
  unsigned position_ms;
  uint32_t pts;
  int64_t now_ms;
};

int playback_tempo_known(int percent);
int playback_seek_position(struct playback_seek *seek, const struct playback_reading *reading,
  unsigned *position_ms);
struct playback_clock playback_tempo_clock(int percent, struct playback_clock asked);
struct playback_sound playback_tempo_sound(int percent, const struct playback_sound *asked);
int playback_tempo_restarts_sound(const struct playback_sound *now,
  const struct playback_sound *next);
int playback_tempo_fits_picture(unsigned height, unsigned frame_rate_code);
int playback_tempo_fits_place(const struct playback_place *place);
int playback_tempo_stuck(struct playback_watch *watch, const struct playback_sight *sight);

#endif
