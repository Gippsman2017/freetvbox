#ifndef FREETVBOX_GROWING_RECORDING_H
#define FREETVBOX_GROWING_RECORDING_H

#include <stdint.h>

#define GROWING_PATH_TEXT 384
#define GROWING_WAIT_BELOW_MS 2000
#define GROWING_PLAYS_ON_FROM_MS 5000
#define GROWING_NO_DATA_MS 10000

struct growing_recording {
  char path[GROWING_PATH_TEXT];
  int followed;
  int written;
  int refused;
  uint64_t size;
  int64_t total_ms;
  uint64_t clock;
  int clock_known;
  int64_t asked_ms;
  int64_t grown_ms;
};

void growing_recording_begin(struct growing_recording *growing, const char *path, uint64_t size,
  unsigned total_ms, int64_t now_ms);
void growing_recording_look(struct growing_recording *growing, int64_t now_ms);
int growing_recording_waits(const struct growing_recording *growing, unsigned position_ms,
  int waiting);
int growing_recording_stands_still(const struct growing_recording *growing, int64_t now_ms);
int growing_recording_too_near(const struct growing_recording *growing, unsigned position_ms,
  int speed);

#endif
