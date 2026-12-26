#include "sound_mix.h"
#include "sound_queue.h"

#define DRY_GAP_US 1000

static int64_t length_us(uint32_t frames);

void sound_queue_forget(struct sound_queue *queue) {
  *queue = (struct sound_queue){0};
}

void sound_queue_set(struct sound_queue *queue, int64_t now_us, uint32_t frames) {
  queue->known = 1;
  queue->empty_at_us = now_us + length_us(frames);
}

void sound_queue_wrote(struct sound_queue *queue, int64_t now_us, uint32_t frames) {
  if (queue->known && queue->empty_at_us + DRY_GAP_US < now_us) queue->dry++;
  queue->empty_at_us = sound_queue_next_heard_us(queue, now_us) + length_us(frames);
  queue->known = 1;
}

uint32_t sound_queue_frames(const struct sound_queue *queue, int64_t now_us) {
  const int64_t left_us = queue->empty_at_us - now_us;
  return left_us > 0 ? (uint32_t)(left_us * SOUND_OUTPUT_RATE / 1000000) : 0;
}

int64_t sound_queue_next_heard_us(const struct sound_queue *queue, int64_t now_us) {
  return queue->empty_at_us > now_us ? queue->empty_at_us : now_us;
}

static int64_t length_us(uint32_t frames) {
  return (int64_t)frames * 1000000 / SOUND_OUTPUT_RATE;
}
