#include <stddef.h>
#include <stdlib.h>
#include "playback_tempo_rules.h"

#define NORMAL_SOUND_RATE 1000
#define SOUND_RATE_PER_PERCENT 10
#define FULL_HD_FROM_HEIGHT 721
#define FASTEST_FULL_HD_CODE 5
#define STILL_LIMIT 4
#define FIRST_PICTURE_MS 5000
#define SEEK_NEAR_MS 3000
#define SEEK_SEEN_MS 5000
#define FASTEST_PERCENT 200
#define END_MARGIN_MS 6000

struct tempo {
  int percent;
  struct playback_clock clock;
};

static const struct tempo tempos[] = {{125, {5, 3}}, {150, {3, 1}}, {175, {7, 3}}};

static const struct tempo *tempo_of(int percent) {
  for (size_t i = 0; i < sizeof tempos / sizeof tempos[0]; i++) {
    if (tempos[i].percent == percent) return &tempos[i];
  }
  return NULL;
}

static int stretched(uint32_t rate) {
  return rate && rate != NORMAL_SOUND_RATE;
}

int playback_tempo_known(int percent) {
  return percent == PLAYBACK_TEMPO_NORMAL || tempo_of(percent);
}

struct playback_clock playback_tempo_clock(int percent, struct playback_clock asked) {
  const struct tempo *tempo = tempo_of(percent);
  const int normal = asked.increment == 1 && !asked.prescale;
  return tempo && normal ? tempo->clock : asked;
}

struct playback_sound playback_tempo_sound(int percent, const struct playback_sound *asked) {
  struct playback_sound sound = *asked;
  const int normal = asked->rate == NORMAL_SOUND_RATE && !asked->stopped && !asked->muted;
  if (tempo_of(percent) && normal) sound.rate = (uint32_t)percent * SOUND_RATE_PER_PERCENT;
  if (!tempo_of(percent) && stretched(asked->rate)) sound.rate = NORMAL_SOUND_RATE;
  return sound;
}

int playback_tempo_restarts_sound(const struct playback_sound *now,
  const struct playback_sound *next) {
  const int running = !now->stopped && !next->stopped;
  return running && stretched(next->rate) && !stretched(now->rate);
}

int playback_tempo_fits_picture(unsigned height, unsigned frame_rate_code) {
  if (!height) return 0;
  return height < FULL_HD_FROM_HEIGHT ||
    (frame_rate_code >= 1 && frame_rate_code <= FASTEST_FULL_HD_CODE);
}

int playback_tempo_fits_place(const struct playback_place *place) {
  if (!place->still_recording) return 1;
  return place->length_seconds - place->position_seconds >= PLAYBACK_TEMPO_END_SECONDS;
}

int playback_tempo_stuck(struct playback_watch *watch, const struct playback_sight *sight) {
  const int near_end = sight->total_ms && sight->position_ms + END_MARGIN_MS >= sight->total_ms;
  const int starting = !sight->pts && sight->since_change_ms < FIRST_PICTURE_MS;
  const int still = sight->pts == watch->last_pts && !near_end && !starting;
  watch->still = still ? watch->still + 1 : 0;
  watch->last_pts = sight->pts;
  return watch->still >= STILL_LIMIT;
}

int playback_seek_position(struct playback_seek *seek, const struct playback_reading *reading,
  unsigned *position_ms) {
  if (seek->waiting) {
    const int64_t since_ms = reading->now_ms - seek->at_ms;
    const int64_t apart_ms = llabs((int64_t)reading->position_ms - seek->target_ms);
    const int new_picture = reading->pts && reading->pts != seek->pts;
    const int near = apart_ms <= SEEK_NEAR_MS + since_ms * FASTEST_PERCENT / 100;
    const int only_sound = !seek->pts && !reading->pts && reading->position_ms;
    const int seen = new_picture || only_sound || since_ms >= SEEK_SEEN_MS;
    seek->waiting = !(reading->known && near && seen);
  }
  *position_ms = seek->waiting ? seek->target_ms : reading->position_ms;
  return seek->waiting || reading->known;
}
