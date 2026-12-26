#include <errno.h>
#include <time.h>
#include "open_pace.h"

int open_pace_wait_ms(int64_t *due_ms, int64_t now_ms) {
  if (*due_ms < now_ms) *due_ms = now_ms;
  const int64_t early = *due_ms - now_ms - (OPEN_PACE_AT_ONCE - 1) * OPEN_PACE_GAP_MS;
  *due_ms += OPEN_PACE_GAP_MS;
  return early > 0 ? (int)early : 0;
}

void open_pace_hold(void) {
  static int64_t due_ms;
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  const int wait_ms = open_pace_wait_ms(&due_ms, (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000);
  struct timespec left = {wait_ms / 1000, (long)(wait_ms % 1000) * 1000000};
  while (wait_ms && nanosleep(&left, &left) && errno == EINTR) continue;
}
