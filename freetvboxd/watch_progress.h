#ifndef FREETVBOX_WATCH_PROGRESS_H
#define FREETVBOX_WATCH_PROGRESS_H

#define WATCH_PROGRESS_MIN_MS 30000U
#define WATCH_PROGRESS_TAIL_MS 180000U
#define WATCH_PROGRESS_TAIL_DIVISOR 20
#define WATCH_PROGRESS_TAIL_LIMIT_DIVISOR 4

enum watch_progress { WATCH_PROGRESS_START, WATCH_PROGRESS_PART, WATCH_PROGRESS_FINISHED };

enum watch_progress watch_progress_of(unsigned position_ms, unsigned total_ms,
  int still_recording);

#endif
