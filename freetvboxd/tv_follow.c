#include <string.h>
#include "tv_follow.h"

#define POWER_ON 0x00
#define POWER_STANDBY 0x01
#define POWER_TURNING_OFF 0x03
#define VIERA_POWER_CHANGE 0x20
#define VIERA_POWERED_UP 0x00
#define VIERA_POWERED_DOWN 0x01
#define VIERA_SOURCE_CHECK 0x06
#define VIERA_SOURCE_CHECK_READY 0x05

static const uint8_t panasonic_vendor[3] = {0x00, 0x80, 0x45};

static enum tv_input input_after(enum tv_input before, const struct cec_frame *frame,
  const uint8_t physical[2]);
static enum cec_tv_power power_after(enum cec_tv_power before, const struct cec_frame *frame);
static enum tv_follow_action turned_off(struct tv_follow *follow, int enabled, int64_t now_ms);
static void note_standby_frame(struct tv_follow *follow, int64_t now_ms);
static void forget_standby_frame(struct tv_follow *follow);
static int asks_again(const struct tv_standby_frame *frame, int64_t now_ms);
static int asked_enough(const struct tv_standby_frame *frame);
static int64_t silent_off_ms(const struct tv_follow *follow);
static int64_t later_of(int64_t first_ms, int64_t second_ms);
static int guarded_after_wake(const struct tv_follow *follow, int64_t now_ms);
static int shows_tv_on(const struct cec_frame *frame);
static int is_direct_question(const struct cec_frame *frame);
static int may_come_while_turning_off(const struct cec_frame *frame);
static int is_reply_in_standby(const struct cec_frame *frame);
static int reports_off(const struct cec_frame *frame);
static int wakes_box(const struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2], int64_t now_ms);
static int returns_to_box(const struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2], int64_t now_ms);
static int chooses_box(const struct cec_frame *frame, const uint8_t physical[2]);
static int names_box(const struct cec_frame *frame, unsigned at, const uint8_t physical[2]);
static int is_viera_command(const struct cec_frame *frame, uint8_t command);
static int is_source_check(const struct cec_frame *frame);

enum tv_follow_action tv_follow_frame(struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2], int enabled, int64_t now_ms) {
  follow->input = input_after(follow->input, frame, physical);
  if (shows_tv_on(frame) || returns_to_box(follow, frame, physical, now_ms)) {
    forget_standby_frame(follow);
  }
  if (frame->source != CEC_ADDRESS_TV) return TV_FOLLOW_NOTHING;
  if (frame->opcode == CEC_STANDBY) {
    const int may_follow = enabled && follow->cause == STANDBY_CAUSE_NONE;
    const int sent_to_all = frame->destination == CEC_ADDRESS_BROADCAST;
    if (may_follow && sent_to_all && !follow->standby_frame.heard) {
      note_standby_frame(follow, now_ms);
    }
    follow->standby_frame.said_ms = now_ms;
    if (!may_follow) follow->off_ms = now_ms;
    return may_follow ? TV_FOLLOW_CHECK_POWER : TV_FOLLOW_NOTHING;
  }
  if (follow->standby_frame.heard && may_come_while_turning_off(frame)) {
    note_standby_frame(follow, now_ms);
    return TV_FOLLOW_CHECK_POWER;
  }
  const enum cec_tv_power before = follow->power;
  follow->power = power_after(before, frame);
  const int confirms_standby_frame = follow->standby_frame.heard && reports_off(frame);
  const int switched_off = confirms_standby_frame ||
    (before == CEC_TV_POWER_ON && follow->power == CEC_TV_POWER_STANDBY);
  if (switched_off) return turned_off(follow, enabled, now_ms);
  return wakes_box(follow, frame, physical, now_ms) ? TV_FOLLOW_WAKE : TV_FOLLOW_NOTHING;
}

enum tv_follow_action tv_follow_silence(struct tv_follow *follow, int enabled, int64_t now_ms) {
  const struct tv_standby_frame *frame = &follow->standby_frame;
  const int gave_up = frame->heard && !asked_enough(frame) &&
    now_ms - frame->heard_ms >= TV_FOLLOW_GIVE_UP_MS;
  if (!enabled || gave_up) forget_standby_frame(follow);
  if (asks_again(frame, now_ms)) return TV_FOLLOW_CHECK_POWER;
  if (!asked_enough(frame) || now_ms < silent_off_ms(follow)) return TV_FOLLOW_NOTHING;
  forget_standby_frame(follow);
  follow->power = CEC_TV_POWER_STANDBY;
  return turned_off(follow, enabled, now_ms);
}

int tv_follow_seconds_left(const struct tv_follow *follow, int64_t now_ms) {
  if (!asked_enough(&follow->standby_frame)) return 0;
  const int64_t left_ms = silent_off_ms(follow) - now_ms;
  if (left_ms > TV_FOLLOW_COUNTDOWN_MS) return 0;
  return left_ms > 0 ? (int)((left_ms + 999) / 1000) : 1;
}

int tv_follow_take_off(struct tv_follow *follow) {
  const int wanted = follow->off_wanted;
  follow->off_wanted = 0;
  return wanted;
}

void tv_follow_note_asked(struct tv_follow *follow, int sent, int64_t now_ms) {
  struct tv_standby_frame *frame = &follow->standby_frame;
  if (!frame->heard || now_ms < frame->heard_ms) return;
  frame->asked_ms = now_ms;
  if (!sent || asked_enough(frame)) return;
  frame->questions++;
  frame->enough_asked_ms = now_ms;
}

void tv_follow_note_use(struct tv_follow *follow) {
  forget_standby_frame(follow);
}

void tv_follow_enter_standby(struct tv_follow *follow, enum standby_cause cause, int64_t now_ms) {
  forget_standby_frame(follow);
  if (follow->cause != cause) follow->off_ms = now_ms;
  follow->cause = cause;
}

void tv_follow_wake(struct tv_follow *follow, int64_t now_ms) {
  forget_standby_frame(follow);
  follow->cause = STANDBY_CAUSE_NONE;
  follow->awake_since_ms = now_ms;
}

const char *tv_follow_input_name(enum tv_input input) {
  if (input == TV_INPUT_OURS) return "ours";
  return input == TV_INPUT_OTHER ? "other" : "unknown";
}

static enum tv_input input_after(enum tv_input before, const struct cec_frame *frame,
  const uint8_t physical[2]) {
  const uint8_t opcode = frame->opcode;
  const int names_path = opcode == CEC_ACTIVE_SOURCE || opcode == CEC_SET_STREAM_PATH ||
    opcode == CEC_ROUTING_INFORMATION;
  if (names_path && frame->operand_count >= 2) {
    return names_box(frame, 0, physical) ? TV_INPUT_OURS : TV_INPUT_OTHER;
  }
  if (opcode == CEC_ROUTING_CHANGE && frame->operand_count >= 4) {
    return names_box(frame, 2, physical) ? TV_INPUT_OURS : TV_INPUT_OTHER;
  }
  return is_source_check(frame) ? TV_INPUT_OURS : before;
}

static enum cec_tv_power power_after(enum cec_tv_power before, const struct cec_frame *frame) {
  if (frame->opcode == CEC_REPORT_POWER_STATUS && frame->operand_count >= 1) {
    const uint8_t power = frame->operands[0];
    if (power == POWER_ON) return CEC_TV_POWER_ON;
    if (power == POWER_STANDBY || power == POWER_TURNING_OFF) return CEC_TV_POWER_STANDBY;
    return before;
  }
  if (!is_viera_command(frame, VIERA_POWER_CHANGE) || frame->operand_count < 5) return before;
  if (frame->operands[4] == VIERA_POWERED_UP) return CEC_TV_POWER_ON;
  return frame->operands[4] == VIERA_POWERED_DOWN ? CEC_TV_POWER_STANDBY : before;
}

static enum tv_follow_action turned_off(struct tv_follow *follow, int enabled, int64_t now_ms) {
  follow->input = TV_INPUT_UNKNOWN;
  const int guarded = guarded_after_wake(follow, now_ms);
  const int awake_and_wanted = enabled && follow->cause == STANDBY_CAUSE_NONE;
  if (awake_and_wanted && guarded) follow->power = CEC_TV_POWER_ON;
  follow->off_wanted = awake_and_wanted && !guarded;
  return follow->off_wanted ? TV_FOLLOW_GO_TO_STANDBY : TV_FOLLOW_NOTHING;
}

static void note_standby_frame(struct tv_follow *follow, int64_t now_ms) {
  const int64_t settled_ms = follow->awake_since_ms
    ? follow->awake_since_ms + TV_FOLLOW_LATE_FRAME_MS
    : 0;
  const int64_t heard_ms = later_of(now_ms, settled_ms);
  follow->standby_frame = (struct tv_standby_frame){
    .heard = 1, .said_ms = follow->standby_frame.said_ms, .heard_ms = heard_ms,
    .asked_ms = heard_ms - TV_FOLLOW_ASK_AGAIN_MS,
  };
}

static void forget_standby_frame(struct tv_follow *follow) {
  follow->standby_frame = (struct tv_standby_frame){0};
  follow->off_wanted = 0;
}

static int asks_again(const struct tv_standby_frame *frame, int64_t now_ms) {
  return frame->heard && !asked_enough(frame) &&
    now_ms - frame->asked_ms >= TV_FOLLOW_ASK_AGAIN_MS;
}

static int asked_enough(const struct tv_standby_frame *frame) {
  return frame->questions >= TV_FOLLOW_SILENT_QUESTIONS;
}

static int64_t silent_off_ms(const struct tv_follow *follow) {
  const struct tv_standby_frame *frame = &follow->standby_frame;
  const int64_t silent_ms = later_of(frame->heard_ms + TV_FOLLOW_SILENCE_MS,
    frame->enough_asked_ms + TV_FOLLOW_COUNTDOWN_MS);
  return later_of(silent_ms, follow->awake_since_ms + TV_FOLLOW_GUARD_MS);
}

static int64_t later_of(int64_t first_ms, int64_t second_ms) {
  return first_ms > second_ms ? first_ms : second_ms;
}

static int guarded_after_wake(const struct tv_follow *follow, int64_t now_ms) {
  return now_ms - follow->awake_since_ms < TV_FOLLOW_GUARD_MS;
}

static int shows_tv_on(const struct cec_frame *frame) {
  if (frame->opcode == CEC_ACTIVE_SOURCE) return 1;
  if (frame->source != CEC_ADDRESS_TV) return 0;
  if (frame->opcode == CEC_USER_CONTROL_PRESSED || is_direct_question(frame)) return 1;
  if (frame->opcode == CEC_REPORT_POWER_STATUS) return !reports_off(frame);
  return power_after(CEC_TV_POWER_UNKNOWN, frame) == CEC_TV_POWER_ON;
}

static int is_direct_question(const struct cec_frame *frame) {
  if (frame->destination == CEC_ADDRESS_BROADCAST) return 0;
  switch (frame->opcode) {
  case CEC_GIVE_POWER_STATUS:
  case CEC_GIVE_PHYSICAL_ADDRESS:
  case CEC_GIVE_OSD_NAME:
  case CEC_GIVE_DEVICE_VENDOR_ID:
  case CEC_GET_CEC_VERSION:
    return 1;
  default:
    return 0;
  }
}

static int may_come_while_turning_off(const struct cec_frame *frame) {
  return !is_reply_in_standby(frame) && !reports_off(frame);
}

static int is_reply_in_standby(const struct cec_frame *frame) {
  return frame->opcode == CEC_FEATURE_ABORT || frame->opcode == CEC_SET_OSD_NAME ||
    frame->opcode == CEC_DEVICE_VENDOR_ID;
}

static int reports_off(const struct cec_frame *frame) {
  return power_after(CEC_TV_POWER_UNKNOWN, frame) == CEC_TV_POWER_STANDBY;
}

static int wakes_box(const struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2], int64_t now_ms) {
  if (follow->cause != STANDBY_CAUSE_TV_OFF) return 0;
  if (now_ms - follow->off_ms < TV_FOLLOW_PATH_AFTER_OFF_MS) return 0;
  if (chooses_box(frame, physical)) return 1;
  return frame->opcode == CEC_REQUEST_ACTIVE_SOURCE && follow->input == TV_INPUT_OURS;
}

static int returns_to_box(const struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2], int64_t now_ms) {
  return frame->source == CEC_ADDRESS_TV && chooses_box(frame, physical) &&
    now_ms - follow->standby_frame.said_ms > TV_FOLLOW_PATH_AFTER_OFF_MS;
}

static int chooses_box(const struct cec_frame *frame, const uint8_t physical[2]) {
  if (frame->opcode == CEC_SET_STREAM_PATH && frame->operand_count >= 2) {
    return names_box(frame, 0, physical);
  }
  return frame->opcode == CEC_ROUTING_CHANGE && frame->operand_count >= 4 &&
    names_box(frame, 2, physical);
}

static int names_box(const struct cec_frame *frame, unsigned at, const uint8_t physical[2]) {
  const int unset = !physical[0] && !physical[1];
  const int invalid = physical[0] == 0xff && physical[1] == 0xff;
  if (unset || invalid) return 0;
  return frame->operands[at] == physical[0] && frame->operands[at + 1] == physical[1];
}

static int is_viera_command(const struct cec_frame *frame, uint8_t command) {
  return frame->opcode == CEC_VENDOR_COMMAND_WITH_ID && frame->operand_count >= 4 &&
    !memcmp(frame->operands, panasonic_vendor, 3) && frame->operands[3] == command;
}

static int is_source_check(const struct cec_frame *frame) {
  return frame->source == CEC_ADDRESS_TV && frame->destination != CEC_ADDRESS_BROADCAST &&
    is_viera_command(frame, VIERA_SOURCE_CHECK) && frame->operand_count >= 5 &&
    frame->operands[4] == VIERA_SOURCE_CHECK_READY;
}
