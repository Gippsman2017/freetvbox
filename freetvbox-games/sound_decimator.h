#ifndef FREETVBOX_SOUND_DECIMATOR_H
#define FREETVBOX_SOUND_DECIMATOR_H

#include <stdint.h>

#define SOUND_DECIMATOR_FACTOR_HIGHEST 8u
#define SOUND_DECIMATOR_TAPS_PER_FACTOR 16u
#define SOUND_DECIMATOR_TAPS_HIGHEST \
  (SOUND_DECIMATOR_FACTOR_HIGHEST * SOUND_DECIMATOR_TAPS_PER_FACTOR)

struct sound_decimator {
  uint32_t factor;
  uint32_t taps;
  uint32_t waiting;
  uint32_t position;
  int32_t weights[SOUND_DECIMATOR_TAPS_HIGHEST];
  int16_t left[SOUND_DECIMATOR_TAPS_HIGHEST * 2];
  int16_t right[SOUND_DECIMATOR_TAPS_HIGHEST * 2];
};

uint32_t sound_decimator_set_rate(struct sound_decimator *decimator, uint32_t rate);
uint32_t sound_decimator_run(struct sound_decimator *decimator, const int16_t *frames,
  uint32_t count, int16_t *out);

#endif
