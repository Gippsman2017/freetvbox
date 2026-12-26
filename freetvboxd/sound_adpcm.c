#include "sound_adpcm.h"

static const int16_t steps[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
  34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
  253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
  1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
  5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
  22385, 24623, 27086, 29794, 32767};
static const int8_t index_steps[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

int16_t sound_adpcm_start(struct sound_adpcm *state, const uint8_t *clip) {
  state->predicted = (int16_t)(clip[0] | clip[1] << 8);
  state->index = 0;
  return (int16_t)state->predicted;
}

int16_t sound_adpcm_sample(struct sound_adpcm *state, const uint8_t *clip, uint32_t index) {
  const uint8_t byte = clip[SOUND_ADPCM_HEADER_BYTES + (index - 1) / 2];
  const int code = (index - 1) & 1 ? byte >> 4 : byte & 15;
  const int32_t step = steps[state->index];
  int32_t change = step >> 3;
  if (code & 4) change += step;
  if (code & 2) change += step >> 1;
  if (code & 1) change += step >> 2;
  int32_t next = state->predicted + (code & 8 ? -change : change);
  if (next > INT16_MAX) next = INT16_MAX;
  if (next < INT16_MIN) next = INT16_MIN;
  state->predicted = next;
  state->index += index_steps[code & 7];
  if (state->index < 0) state->index = 0;
  if (state->index > 88) state->index = 88;
  return (int16_t)next;
}

uint32_t sound_adpcm_bytes(uint32_t samples) {
  return SOUND_ADPCM_HEADER_BYTES + samples / 2;
}
