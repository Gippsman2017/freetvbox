#ifndef FREETVBOX_UPDATE_WINDOW_H
#define FREETVBOX_UPDATE_WINDOW_H

#include <stdint.h>
#include "cjson/cJSON.h"

#define UPDATE_DUE_MARGIN_SECONDS (30 * 60)
#define UPDATE_STANDBY_SECONDS (10 * 60)
#define UPDATE_WINDOW_FIRST_HOUR 3
#define UPDATE_WINDOW_END_HOUR 5
#define UPDATE_PROMPT_AFTER_SECONDS (3 * 24 * 60 * 60)
#define UPDATE_PROMPT_SNOOZE_SECONDS (24 * 60 * 60)

enum update_wait {
  UPDATE_GO,
  UPDATE_WAIT_CLOCK,
  UPDATE_WAIT_TVHEADEND,
  UPDATE_WAIT_RECORDING,
  UPDATE_WAIT_DUE,
  UPDATE_WAIT_IN_USE,
};

enum update_revert {
  UPDATE_REVERT_STARTED,
  UPDATE_REVERT_NO_PREVIOUS,
  UPDATE_REVERT_INSTALLING,
};

struct update_window_input {
  int clock_synced;
  int tvheadend_answered;
  int recording_now;
  int64_t now;
  int64_t next_start;
  int standby_seconds;
  int local_hour;
  int forced;
  int reset_waiting;
};

struct update_recordings {
  int recording_now;
  int64_t next_start;
};

enum update_wait update_window_decide(const struct update_window_input *input);
enum update_revert update_window_revert(int has_previous, int installing);
int update_window_prompt_due(int64_t ready_since, int64_t snooze_until, int64_t now);
void update_window_read_upcoming(const cJSON *upcoming, int64_t now,
  struct update_recordings *out);

#endif
