#ifndef FREETVBOX_SOUND_RING_H
#define FREETVBOX_SOUND_RING_H

#include <stdint.h>

#define SOUND_RING_FRAMES 8192u
#define SOUND_RING_CHANNELS 2
#define SOUND_RING_RATE_LOWEST 8000u
#define SOUND_RING_RATE_HIGHEST 96000u

struct sound_ring {
  volatile uint32_t rate;
  volatile uint32_t written;
  volatile uint32_t read;
  uint32_t reserved;
  int16_t samples[SOUND_RING_FRAMES * SOUND_RING_CHANNELS];
};

void sound_ring_reset(struct sound_ring *ring);
uint32_t sound_ring_write(struct sound_ring *ring, const int16_t *frames, uint32_t count);
uint32_t sound_ring_fill(struct sound_ring *ring);
uint32_t sound_ring_rate(const struct sound_ring *ring);
void sound_ring_peek(const struct sound_ring *ring, uint32_t offset, int16_t frame[2]);
void sound_ring_skip(struct sound_ring *ring, uint32_t count);
void sound_ring_flush(struct sound_ring *ring);

#endif
