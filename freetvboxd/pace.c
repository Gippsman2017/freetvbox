#include "pace.h"

int pace_allows(struct pace *pace, int64_t now_ms, int64_t gap_ms) {
  if (pace->started && now_ms - pace->started_ms < gap_ms) return 0;
  pace->started = 1;
  pace->started_ms = now_ms;
  return 1;
}
