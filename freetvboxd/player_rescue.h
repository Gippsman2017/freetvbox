#ifndef FREETVBOX_PLAYER_RESCUE_H
#define FREETVBOX_PLAYER_RESCUE_H

#include <stdint.h>
#include "cjson/cJSON.h"

#define PLAYER_RESCUE_DUE_SECONDS (5 * 60)
#define PLAYER_RESCUE_LIMIT 3
#define PLAYER_RESCUE_LIMIT_SECONDS (24 * 60 * 60)

enum player_rescue_plan {
  PLAYER_RESCUE_NONE,
  PLAYER_RESCUE_AFTER_UPDATE,
  PLAYER_RESCUE_AFTER_CHECK,
  PLAYER_RESCUE_AFTER_RECORDING,
  PLAYER_RESCUE_AFTER_SCAN,
  PLAYER_RESCUE_BY_HAND,
  PLAYER_RESCUE_RESTART,
};

struct player_rescue_recordings {
  int running;
  int planned;
  int64_t ends_at;
};

struct player_rescue_input {
  int stopped_for_good;
  int updating;
  int tvheadend_answered;
  struct player_rescue_recordings recordings;
  int scanning;
  int recent_restarts;
  int restarts_not_saved;
};

struct player_rescue_restarts {
  int64_t at[PLAYER_RESCUE_LIMIT];
};

enum player_rescue_plan player_rescue_decide(const struct player_rescue_input *input);
void player_rescue_read_upcoming(const cJSON *upcoming, int64_t now,
  struct player_rescue_recordings *out);
int player_rescue_recent(const struct player_rescue_restarts *restarts, int64_t now);
void player_rescue_note(struct player_rescue_restarts *restarts, int64_t now);

#endif
