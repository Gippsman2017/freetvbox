#include <string.h>
#include "sound_ring.h"

#define FRAME_MASK (SOUND_RING_FRAMES - 1u)

static uint32_t room_of(const struct sound_ring *ring);

void sound_ring_reset(struct sound_ring *ring) {
  ring->rate = 0;
  ring->written = 0;
  ring->read = 0;
  memset(ring->samples, 0, sizeof ring->samples);
}

uint32_t sound_ring_write(struct sound_ring *ring, const int16_t *frames, uint32_t count) {
  const uint32_t room = room_of(ring);
  const uint32_t taken = count < room ? count : room;
  const uint32_t start = ring->written;
  for (uint32_t i = 0; i < taken; i++) {
    int16_t *slot = ring->samples + ((start + i) & FRAME_MASK) * SOUND_RING_CHANNELS;
    slot[0] = frames[i * SOUND_RING_CHANNELS];
    slot[1] = frames[i * SOUND_RING_CHANNELS + 1];
  }
  __sync_synchronize();
  ring->written = start + taken;
  return taken;
}

uint32_t sound_ring_fill(struct sound_ring *ring) {
  const uint32_t fill = ring->written - ring->read;
  __sync_synchronize();
  if (fill <= SOUND_RING_FRAMES) return fill;
  ring->read = ring->written;
  return 0;
}

uint32_t sound_ring_rate(const struct sound_ring *ring) {
  const uint32_t rate = ring->rate;
  return rate >= SOUND_RING_RATE_LOWEST && rate <= SOUND_RING_RATE_HIGHEST ? rate : 0;
}

void sound_ring_peek(const struct sound_ring *ring, uint32_t offset, int16_t frame[2]) {
  const int16_t *slot = ring->samples + ((ring->read + offset) & FRAME_MASK) * SOUND_RING_CHANNELS;
  frame[0] = slot[0];
  frame[1] = slot[1];
}

void sound_ring_skip(struct sound_ring *ring, uint32_t count) {
  __sync_synchronize();
  ring->read += count;
}

void sound_ring_flush(struct sound_ring *ring) {
  ring->read = ring->written;
}

static uint32_t room_of(const struct sound_ring *ring) {
  const uint32_t fill = ring->written - ring->read;
  return fill < SOUND_RING_FRAMES ? SOUND_RING_FRAMES - fill : 0;
}
