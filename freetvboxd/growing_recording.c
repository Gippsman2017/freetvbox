#include <stdio.h>
#include <string.h>
#include "growing_recording.h"
#include "open_files.h"
#include "recorded_length.h"

#define PROC_ROOT "/proc"
#define ASK_AGAIN_MS 3000
#define CLOCK_LIMIT (1ULL << 33)
#define CLOCK_TICKS_PER_MS 90
#define LONGEST_STEP_MS 3600000
#define FORWARD_MARGIN_MS 8000

static void take_step(struct growing_recording *growing, uint64_t clock);

void growing_recording_begin(struct growing_recording *growing, const char *path, uint64_t size,
  unsigned total_ms, int64_t now_ms) {
  memset(growing, 0, sizeof *growing);
  snprintf(growing->path, sizeof growing->path, "%s", path);
  growing->written = open_files_written(PROC_ROOT, path);
  growing->asked_ms = now_ms;
  growing->grown_ms = now_ms;
  growing->size = size;
  growing->total_ms = total_ms;
  uint64_t size_now = size;
  growing->clock_known = !recorded_clock_before(path, size, &size_now, &growing->clock);
  growing->followed = growing->written || size_now > size;
}

void growing_recording_look(struct growing_recording *growing, int64_t now_ms) {
  uint64_t size = 0;
  uint64_t clock = 0;
  const int clock_known = !recorded_clock_before(growing->path, UINT64_MAX, &size, &clock);
  if (size > growing->size) {
    growing->size = size;
    growing->asked_ms = now_ms;
    growing->grown_ms = now_ms;
    if (clock_known) take_step(growing, clock);
    return;
  }
  if (!growing->written || now_ms - growing->asked_ms < ASK_AGAIN_MS) return;
  growing->written = open_files_written(PROC_ROOT, growing->path);
  growing->asked_ms = now_ms;
}

int growing_recording_waits(const struct growing_recording *growing, unsigned position_ms,
  int waiting) {
  if (!growing->written || !growing->total_ms) return 0;
  const int64_t left_ms = growing->total_ms - position_ms;
  return left_ms < (waiting ? GROWING_PLAYS_ON_FROM_MS : GROWING_WAIT_BELOW_MS);
}

int growing_recording_stands_still(const struct growing_recording *growing, int64_t now_ms) {
  return growing->written && now_ms - growing->grown_ms >= GROWING_NO_DATA_MS;
}

int growing_recording_too_near(const struct growing_recording *growing, unsigned position_ms,
  int speed) {
  if (!growing->followed || !growing->written || speed <= 1) return 0;
  return growing->total_ms - position_ms < speed * 1000LL + FORWARD_MARGIN_MS;
}

static void take_step(struct growing_recording *growing, uint64_t clock) {
  const uint64_t gone = (clock + CLOCK_LIMIT - growing->clock) % CLOCK_LIMIT;
  const int64_t gone_ms = (int64_t)(gone / CLOCK_TICKS_PER_MS);
  const int adds = growing->total_ms && growing->clock_known && gone_ms <= LONGEST_STEP_MS;
  if (adds) growing->total_ms += gone_ms;
  growing->clock = clock;
  growing->clock_known = 1;
}
