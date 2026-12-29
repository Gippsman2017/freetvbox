#ifndef FREETVBOX_TV_FOLLOW_H
#define FREETVBOX_TV_FOLLOW_H

#include <stdint.h>
#include "cec_messages.h"

#define TV_FOLLOW_GUARD_MS 120000
#define TV_FOLLOW_LATE_FRAME_MS 15000
#define TV_FOLLOW_SILENCE_MS 30000
#define TV_FOLLOW_SILENT_QUESTIONS 3
#define TV_FOLLOW_ASK_AGAIN_MS 10000
#define TV_FOLLOW_COUNTDOWN_MS 10000
#define TV_FOLLOW_GIVE_UP_MS 300000
#define TV_FOLLOW_PATH_AFTER_OFF_MS 5000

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

struct tv_standby_frame {
  int heard;
  int questions;
  int64_t said_ms;
  int64_t heard_ms;
  int64_t asked_ms;
  int64_t enough_asked_ms;
};

struct tv_follow {
  enum cec_tv_power power;
  enum tv_input input;
  enum standby_cause cause;
  int64_t awake_since_ms;
  int64_t off_ms;
  int off_wanted;
  struct tv_standby_frame standby_frame;
};

enum tv_follow_action tv_follow_frame(struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2], int enabled, int64_t now_ms);
enum tv_follow_action tv_follow_silence(struct tv_follow *follow, int enabled, int64_t now_ms);
int tv_follow_seconds_left(const struct tv_follow *follow, int64_t now_ms);
int tv_follow_take_off(struct tv_follow *follow);
void tv_follow_note_asked(struct tv_follow *follow, int sent, int64_t now_ms);
void tv_follow_note_use(struct tv_follow *follow);
void tv_follow_enter_standby(struct tv_follow *follow, enum standby_cause cause, int64_t now_ms);
void tv_follow_wake(struct tv_follow *follow, int64_t now_ms);
const char *tv_follow_input_name(enum tv_input input);

#endif
