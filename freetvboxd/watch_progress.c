#include "watch_progress.h"

static unsigned tail_of(unsigned total_ms);

enum watch_progress watch_progress_of(unsigned position_ms, unsigned total_ms,
  int still_recording) {
  const unsigned tail = tail_of(total_ms);
  const int at_end = total_ms > tail && position_ms + tail >= total_ms;
  if (at_end && !still_recording) return WATCH_PROGRESS_FINISHED;
  return position_ms >= WATCH_PROGRESS_MIN_MS ? WATCH_PROGRESS_PART : WATCH_PROGRESS_START;
}

static unsigned tail_of(unsigned total_ms) {
  const unsigned share = total_ms / WATCH_PROGRESS_TAIL_DIVISOR;
  const unsigned wanted = share > WATCH_PROGRESS_TAIL_MS ? share : WATCH_PROGRESS_TAIL_MS;
  const unsigned limit = total_ms / WATCH_PROGRESS_TAIL_LIMIT_DIVISOR;
  return wanted < limit ? wanted : limit;
}
