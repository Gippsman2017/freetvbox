#ifndef FREETVBOX_TV_FOLLOW_H
#define FREETVBOX_TV_FOLLOW_H

#include <stdint.h>
#include "cec_messages.h"

#define TV_FOLLOW_GUARD_MS 120000

enum tv_follow_action {
  TV_FOLLOW_NOTHING,
  TV_FOLLOW_CHECK_POWER,
  TV_FOLLOW_GO_TO_STANDBY,
  TV_FOLLOW_WAKE,
};

enum tv_input {
  TV_INPUT_UNKNOWN,
  TV_INPUT_OURS,
  TV_INPUT_OTHER,
};

enum standby_cause {
  STANDBY_CAUSE_NONE,
  STANDBY_CAUSE_BOX,
  STANDBY_CAUSE_TV_OFF,
};

struct tv_follow {
  enum cec_tv_power power;
  enum tv_input input;
  enum standby_cause cause;
  int64_t awake_since_ms;
};

enum tv_follow_action tv_follow_frame(struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2], int enabled, int64_t now_ms);
void tv_follow_enter_standby(struct tv_follow *follow, enum standby_cause cause);
void tv_follow_wake(struct tv_follow *follow, int64_t now_ms);
const char *tv_follow_input_name(enum tv_input input);

#endif
