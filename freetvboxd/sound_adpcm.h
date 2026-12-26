#ifndef FREETVBOX_SOUND_ADPCM_H
#define FREETVBOX_SOUND_ADPCM_H

#include <stdint.h>

#define SOUND_ADPCM_HEADER_BYTES 4u

struct sound_adpcm {
  int32_t predicted;
  int index;
};

int16_t sound_adpcm_start(struct sound_adpcm *state, const uint8_t *clip);
int16_t sound_adpcm_sample(struct sound_adpcm *state, const uint8_t *clip, uint32_t index);
uint32_t sound_adpcm_bytes(uint32_t samples);

#endif
