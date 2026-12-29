#include <math.h>
#include <string.h>
#include "sound_decimator.h"
#include "sound_ring.h"

#define PI 3.14159265358979323846
#define CUTOFF_OF_OUTPUT_RATE 0.39
#define WEIGHT_BITS 14
#define WEIGHT_ONE (1 << WEIGHT_BITS)

static uint32_t factor_for(uint32_t rate);
static void use_factor(struct sound_decimator *decimator, uint32_t factor);
static double hamming_sinc(uint32_t tap, uint32_t taps, double cutoff);
static void remember(struct sound_decimator *decimator, const int16_t *frame);
static int16_t filtered(const struct sound_decimator *decimator, const int16_t *history);

uint32_t sound_decimator_set_rate(struct sound_decimator *decimator, uint32_t rate) {
  const uint32_t factor = factor_for(rate);
  if (factor != decimator->factor) use_factor(decimator, factor);
  return (rate + factor / 2) / factor;
}

uint32_t sound_decimator_run(struct sound_decimator *decimator, const int16_t *frames,
  uint32_t count, int16_t *out) {
  uint32_t made = 0;
  for (uint32_t i = 0; i < count; i++) {
    remember(decimator, frames + i * SOUND_RING_CHANNELS);
    if (++decimator->waiting < decimator->factor) continue;
    decimator->waiting = 0;
    out[made * SOUND_RING_CHANNELS] = filtered(decimator, decimator->left);
    out[made * SOUND_RING_CHANNELS + 1] = filtered(decimator, decimator->right);
    made++;
  }
  return made;
}

static uint32_t factor_for(uint32_t rate) {
  uint32_t factor = 1;
  while (factor < SOUND_DECIMATOR_FACTOR_HIGHEST && rate / factor > SOUND_RING_RATE_HIGHEST) {
    factor *= 2;
  }
  return factor;
}

static void use_factor(struct sound_decimator *decimator, uint32_t factor) {
  memset(decimator, 0, sizeof *decimator);
  decimator->factor = factor;
  decimator->taps = factor * SOUND_DECIMATOR_TAPS_PER_FACTOR;
  const double cutoff = CUTOFF_OF_OUTPUT_RATE / factor;
  double sum = 0;
  for (uint32_t i = 0; i < decimator->taps; i++) sum += hamming_sinc(i, decimator->taps, cutoff);
  for (uint32_t i = 0; i < decimator->taps; i++) {
    const double weight = hamming_sinc(i, decimator->taps, cutoff) / sum;
    decimator->weights[i] = (int32_t)lrint(weight * WEIGHT_ONE);
  }
}

static double hamming_sinc(uint32_t tap, uint32_t taps, double cutoff) {
  const double from_middle = tap - (taps - 1) / 2.0;
  const double window = 0.54 - 0.46 * cos(2 * PI * tap / (taps - 1));
  return window * sin(2 * PI * cutoff * from_middle) / (PI * from_middle);
}

static void remember(struct sound_decimator *decimator, const int16_t *frame) {
  const uint32_t at = decimator->position;
  decimator->left[at] = decimator->left[at + decimator->taps] = frame[0];
  decimator->right[at] = decimator->right[at + decimator->taps] = frame[1];
  decimator->position = at + 1 < decimator->taps ? at + 1 : 0;
}

static int16_t filtered(const struct sound_decimator *decimator, const int16_t *history) {
  const int16_t *oldest = history + decimator->position;
  int32_t sum = WEIGHT_ONE / 2;
  for (uint32_t i = 0; i < decimator->taps; i++) sum += decimator->weights[i] * oldest[i];
  const int32_t value = sum >> WEIGHT_BITS;
  if (value > INT16_MAX) return INT16_MAX;
  return value < INT16_MIN ? INT16_MIN : (int16_t)value;
}
