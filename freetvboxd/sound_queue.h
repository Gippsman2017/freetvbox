#ifndef FREETVBOX_SOUND_QUEUE_H
#define FREETVBOX_SOUND_QUEUE_H

#include <stdint.h>

struct sound_queue {
  int known;
  int64_t empty_at_us;
  uint32_t dry;
};

void sound_queue_forget(struct sound_queue *queue);
void sound_queue_set(struct sound_queue *queue, int64_t now_us, uint32_t frames);
void sound_queue_wrote(struct sound_queue *queue, int64_t now_us, uint32_t frames);
uint32_t sound_queue_frames(const struct sound_queue *queue, int64_t now_us);
int64_t sound_queue_next_heard_us(const struct sound_queue *queue, int64_t now_us);

#endif
