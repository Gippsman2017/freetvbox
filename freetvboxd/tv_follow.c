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
static int wakes_box(const struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2]);
static int names_box(const struct cec_frame *frame, unsigned at, const uint8_t physical[2]);
static int is_viera_command(const struct cec_frame *frame, uint8_t command);
static int is_source_check(const struct cec_frame *frame);

enum tv_follow_action tv_follow_frame(struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2], int enabled, int64_t now_ms) {
  follow->input = input_after(follow->input, frame, physical);
  if (frame->source != CEC_ADDRESS_TV) return TV_FOLLOW_NOTHING;
  if (frame->opcode == CEC_STANDBY) {
    const int may_follow = enabled && follow->cause == STANDBY_CAUSE_NONE;
    return may_follow ? TV_FOLLOW_CHECK_POWER : TV_FOLLOW_NOTHING;
  }
  const enum cec_tv_power before = follow->power;
  follow->power = power_after(before, frame);
  const int switched_off = before == CEC_TV_POWER_ON && follow->power == CEC_TV_POWER_STANDBY;
  if (switched_off) return turned_off(follow, enabled, now_ms);
  return wakes_box(follow, frame, physical) ? TV_FOLLOW_WAKE : TV_FOLLOW_NOTHING;
}

void tv_follow_enter_standby(struct tv_follow *follow, enum standby_cause cause) {
  follow->cause = cause;
}

void tv_follow_wake(struct tv_follow *follow, int64_t now_ms) {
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
  const int guarded = now_ms - follow->awake_since_ms < TV_FOLLOW_GUARD_MS;
  const int awake_and_wanted = enabled && follow->cause == STANDBY_CAUSE_NONE;
  if (awake_and_wanted && guarded) follow->power = CEC_TV_POWER_ON;
  return awake_and_wanted && !guarded ? TV_FOLLOW_GO_TO_STANDBY : TV_FOLLOW_NOTHING;
}

static int wakes_box(const struct tv_follow *follow, const struct cec_frame *frame,
  const uint8_t physical[2]) {
  if (follow->cause != STANDBY_CAUSE_TV_OFF) return 0;
  if (frame->opcode == CEC_SET_STREAM_PATH && frame->operand_count >= 2) {
    return names_box(frame, 0, physical);
  }
  if (frame->opcode == CEC_ROUTING_CHANGE && frame->operand_count >= 4) {
    return names_box(frame, 2, physical);
  }
  return frame->opcode == CEC_REQUEST_ACTIVE_SOURCE && follow->input == TV_INPUT_OURS;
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
