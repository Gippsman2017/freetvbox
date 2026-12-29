#include <stdio.h>
#include <string.h>
#include "tv_follow.h"
#include "wrap_points.h"

#define BOX_LOGICAL 0x8
#define AFTER_GUARD_MS (TV_FOLLOW_GUARD_MS + 1000)

static const uint8_t ours[2] = {0x30, 0x00};
static int failures;

static void test_on_to_standby_follows(void);
static void test_unknown_to_standby_ignored(void);
static void test_input_change_ignored(void);
static void test_standby_frame_checks_power(void);
static void test_guard_after_wake(void);
static void test_setting_off(void);
static void test_box_standby_not_relabelled(void);
static void test_wake_on_our_address(void);
static void test_no_wake_on_other_input(void);
static void test_no_wake_after_box_standby(void);
static void test_request_active_source_needs_our_input(void);
static void test_unset_address_never_matches(void);
static void test_guard_across_wraps(void);
static void test_silence_across_wraps(void);
static enum tv_follow_action send(struct tv_follow *follow, uint8_t source, uint8_t destination,
  const uint8_t *bytes, unsigned length, int64_t now_ms);
static enum tv_follow_action report_power(struct tv_follow *follow, uint8_t power, int64_t now);
static struct tv_follow tv_on(void);
static struct tv_follow followed_standby(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_on_to_standby_follows();
  test_unknown_to_standby_ignored();
  test_input_change_ignored();
  test_standby_frame_checks_power();
  test_guard_after_wake();
  test_setting_off();
  test_box_standby_not_relabelled();
  test_wake_on_our_address();
  test_no_wake_on_other_input();
  test_no_wake_after_box_standby();
  test_request_active_source_needs_our_input();
  test_unset_address_never_matches();
  test_guard_across_wraps();
  test_silence_across_wraps();
  if (failures) {
    printf("tv_follow_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("tv_follow_test: all passed\n");
  return 0;
}

static void test_on_to_standby_follows(void) {
  const char *test = "on to standby";
  struct tv_follow follow = tv_on();
  expect(report_power(&follow, 0x00, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING, test,
    "on stays on");
  expect(report_power(&follow, 0x01, AFTER_GUARD_MS) == TV_FOLLOW_GO_TO_STANDBY, test,
    "standby report after on follows");
  expect(report_power(&follow, 0x01, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING, test,
    "a second standby report does nothing");
  follow = tv_on();
  expect(report_power(&follow, 0x03, AFTER_GUARD_MS) == TV_FOLLOW_GO_TO_STANDBY, test,
    "turning off counts as standby");
  follow = tv_on();
  expect(report_power(&follow, 0x02, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING &&
    follow.power == CEC_TV_POWER_ON, test, "turning on keeps the last state");
  follow = tv_on();
  const uint8_t down[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x01, 0x10};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, down, 7, AFTER_GUARD_MS) ==
    TV_FOLLOW_GO_TO_STANDBY, test, "VIERA power down follows");
}

static void test_unknown_to_standby_ignored(void) {
  const char *test = "unknown to standby";
  struct tv_follow follow = {0};
  expect(report_power(&follow, 0x01, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING, test,
    "TV already off when the box starts");
  expect(follow.power == CEC_TV_POWER_STANDBY, test, "state recorded");
}

static void test_input_change_ignored(void) {
  const char *test = "input change";
  struct tv_follow follow = tv_on();
  const uint8_t other_source[] = {CEC_ACTIVE_SOURCE, 0x10, 0x00};
  expect(send(&follow, 4, CEC_ADDRESS_BROADCAST, other_source, 3, AFTER_GUARD_MS) ==
    TV_FOLLOW_NOTHING, test, "another device's Active Source");
  expect(follow.input == TV_INPUT_OTHER, test, "input recorded as another");
  const uint8_t route[] = {CEC_ROUTING_CHANGE, 0x30, 0x00, 0x20, 0x00};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, route, 5, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "TV routing change away");
  const uint8_t tuner[] = {CEC_ACTIVE_SOURCE, 0x00, 0x00};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, tuner, 3, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "TV's own tuner");
  expect(report_power(&follow, 0x00, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING, test,
    "TV still on after the change");
  expect(follow.cause == STANDBY_CAUSE_NONE, test, "box stays awake");
}

static void test_standby_frame_checks_power(void) {
  const char *test = "standby frame";
  struct tv_follow follow = tv_on();
  const uint8_t standby[] = {CEC_STANDBY};
  expect(send(&follow, 0, BOX_LOGICAL, standby, 1, AFTER_GUARD_MS) == TV_FOLLOW_CHECK_POWER,
    test, "directed standby asks for the power state");
  expect(follow.power == CEC_TV_POWER_ON, test, "standby frame alone changes nothing");
  expect(report_power(&follow, 0x00, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING, test,
    "TV still on: no standby");
  send(&follow, 0, CEC_ADDRESS_BROADCAST, standby, 1, AFTER_GUARD_MS);
  expect(report_power(&follow, 0x01, AFTER_GUARD_MS) == TV_FOLLOW_GO_TO_STANDBY, test,
    "TV off: the reply follows");
  follow = tv_on();
  expect(send(&follow, 4, CEC_ADDRESS_BROADCAST, standby, 1, AFTER_GUARD_MS) ==
    TV_FOLLOW_NOTHING, test, "a soundbar's standby ignored");
}

static void test_guard_after_wake(void) {
  const char *test = "guard after wake";
  struct tv_follow follow = tv_on();
  tv_follow_wake(&follow, 50000);
  expect(report_power(&follow, 0x01, 50000 + TV_FOLLOW_GUARD_MS - 1) == TV_FOLLOW_NOTHING, test,
    "standby inside two minutes ignored");
  expect(report_power(&follow, 0x01, 50000 + TV_FOLLOW_GUARD_MS + 1) == TV_FOLLOW_GO_TO_STANDBY,
    test, "the next standby report after two minutes still follows");
}

static void test_guard_across_wraps(void) {
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    const char *test = wrap_points[i].name;
    const int64_t at = wrap_points[i].ms;
    struct tv_follow follow = tv_on();
    tv_follow_wake(&follow, at - TV_FOLLOW_GUARD_MS / 2);
    expect(report_power(&follow, 0x01, at) == TV_FOLLOW_NOTHING, test,
      "standby inside the guard across the wrap ignored");
    expect(report_power(&follow, 0x01, at + TV_FOLLOW_GUARD_MS) == TV_FOLLOW_GO_TO_STANDBY, test,
      "standby after the guard across the wrap follows");
    follow = tv_on();
    expect(report_power(&follow, 0x01, at) == TV_FOLLOW_GO_TO_STANDBY, test,
      "a box never woken follows standby at the wrap");
  }
}

static void test_silence_across_wraps(void) {
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    const char *test = wrap_points[i].name;
    const int64_t said_ms = wrap_points[i].ms - TV_FOLLOW_SILENCE_MS / 2;
    const uint8_t standby[] = {CEC_STANDBY};
    struct tv_follow follow = {0};
    send(&follow, 0, CEC_ADDRESS_BROADCAST, standby, 1, said_ms);
    for (int question = 0; question < TV_FOLLOW_SILENT_QUESTIONS; question++) {
      const int64_t asked_ms = said_ms + question * TV_FOLLOW_ASK_AGAIN_MS;
      if (question) {
        expect(tv_follow_silence(&follow, 1, asked_ms) == TV_FOLLOW_CHECK_POWER, test,
          "asks again across the wrap");
      }
      tv_follow_note_asked(&follow, 1, asked_ms);
    }
    const int64_t due_ms = said_ms + TV_FOLLOW_SILENCE_MS;
    expect(tv_follow_silence(&follow, 1, due_ms - 1) == TV_FOLLOW_NOTHING, test,
      "waits across the wrap");
    expect(tv_follow_silence(&follow, 1, due_ms) == TV_FOLLOW_GO_TO_STANDBY, test,
      "follows a silent TV across the wrap");
  }
}

static void test_setting_off(void) {
  const char *test = "setting off";
  struct tv_follow follow = tv_on();
  const struct cec_frame frame = {0, BOX_LOGICAL, CEC_REPORT_POWER_STATUS, {0x01}, 1};
  expect(tv_follow_frame(&follow, &frame, ours, 0, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING, test,
    "no standby with the setting off");
  expect(follow.power == CEC_TV_POWER_STANDBY, test, "state still recorded");
}

static void test_box_standby_not_relabelled(void) {
  const char *test = "Power key standby";
  struct tv_follow follow = tv_on();
  tv_follow_enter_standby(&follow, STANDBY_CAUSE_BOX, 0);
  expect(report_power(&follow, 0x01, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING, test,
    "TV turned off by the box: nothing");
  expect(follow.cause == STANDBY_CAUSE_BOX, test, "cause stays the Power key");
}

static void test_wake_on_our_address(void) {
  const char *test = "wake on our address";
  struct tv_follow follow = followed_standby();
  report_power(&follow, 0x00, AFTER_GUARD_MS);
  const uint8_t path[] = {CEC_SET_STREAM_PATH, 0x30, 0x00};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, path, 3, AFTER_GUARD_MS) == TV_FOLLOW_WAKE,
    test, "Set Stream Path to us wakes");
  follow = followed_standby();
  const uint8_t route[] = {CEC_ROUTING_CHANGE, 0x10, 0x00, 0x30, 0x00};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, route, 5, AFTER_GUARD_MS) == TV_FOLLOW_WAKE,
    test, "Routing Change to us wakes");
  tv_follow_wake(&follow, AFTER_GUARD_MS);
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, route, 5, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "already awake: nothing");
}

static void test_no_wake_on_other_input(void) {
  const char *test = "no wake on another input";
  struct tv_follow follow = followed_standby();
  report_power(&follow, 0x00, AFTER_GUARD_MS);
  const uint8_t path[] = {CEC_SET_STREAM_PATH, 0x10, 0x00};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, path, 3, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "Set Stream Path to another input");
  const uint8_t route[] = {CEC_ROUTING_CHANGE, 0x30, 0x00, 0x20, 0x00};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, route, 5, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "Routing Change away from us");
  const uint8_t up[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x00, 0x00};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, up, 7, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "TV power up alone");
  const uint8_t path_ours[] = {CEC_SET_STREAM_PATH, 0x30, 0x00};
  expect(send(&follow, 4, CEC_ADDRESS_BROADCAST, path_ours, 3, AFTER_GUARD_MS) ==
    TV_FOLLOW_NOTHING, test, "Set Stream Path from another device");
}

static void test_no_wake_after_box_standby(void) {
  const char *test = "no wake after Power key";
  struct tv_follow follow = tv_on();
  tv_follow_enter_standby(&follow, STANDBY_CAUSE_BOX, 0);
  report_power(&follow, 0x01, AFTER_GUARD_MS);
  report_power(&follow, 0x00, AFTER_GUARD_MS);
  const uint8_t path[] = {CEC_SET_STREAM_PATH, 0x30, 0x00};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, path, 3, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "Set Stream Path after a Power key standby");
  const uint8_t ask[] = {CEC_REQUEST_ACTIVE_SOURCE};
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, ask, 1, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "Request Active Source after a Power key standby");
}

static void test_request_active_source_needs_our_input(void) {
  const char *test = "Request Active Source";
  struct tv_follow follow = followed_standby();
  const uint8_t ask[] = {CEC_REQUEST_ACTIVE_SOURCE};
  expect(follow.input == TV_INPUT_UNKNOWN, test, "input unknown after the TV turned off");
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, ask, 1, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "unknown input: no wake");
  const uint8_t other[] = {CEC_ACTIVE_SOURCE, 0x10, 0x00};
  send(&follow, 4, CEC_ADDRESS_BROADCAST, other, 3, AFTER_GUARD_MS);
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, ask, 1, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING,
    test, "another input: no wake");
  const uint8_t check[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x06, 0x05};
  send(&follow, 0, BOX_LOGICAL, check, 6, AFTER_GUARD_MS);
  expect(follow.input == TV_INPUT_OURS, test, "VIERA source check marks our input");
  expect(send(&follow, 0, CEC_ADDRESS_BROADCAST, ask, 1, AFTER_GUARD_MS) == TV_FOLLOW_WAKE,
    test, "our input: wake");
}

static void test_unset_address_never_matches(void) {
  const char *test = "unset address";
  struct tv_follow follow = followed_standby();
  const uint8_t unset[2] = {0x00, 0x00};
  const uint8_t path[] = {CEC_SET_STREAM_PATH, 0x00, 0x00};
  struct cec_frame frame = {0, CEC_ADDRESS_BROADCAST, path[0], {path[1], path[2]}, 2};
  expect(tv_follow_frame(&follow, &frame, unset, 1, AFTER_GUARD_MS) == TV_FOLLOW_NOTHING, test,
    "address 0.0.0.0 never names the box");
}

static enum tv_follow_action send(struct tv_follow *follow, uint8_t source, uint8_t destination,
  const uint8_t *bytes, unsigned length, int64_t now_ms) {
  struct cec_frame frame = {source, destination, bytes[0], {0}, length - 1};
  memcpy(frame.operands, bytes + 1, length - 1);
  return tv_follow_frame(follow, &frame, ours, 1, now_ms);
}

static enum tv_follow_action report_power(struct tv_follow *follow, uint8_t power, int64_t now) {
  const uint8_t report[] = {CEC_REPORT_POWER_STATUS, power};
  return send(follow, 0, BOX_LOGICAL, report, 2, now);
}

static struct tv_follow tv_on(void) {
  struct tv_follow follow = {0};
  report_power(&follow, 0x00, AFTER_GUARD_MS);
  return follow;
}

static struct tv_follow followed_standby(void) {
  struct tv_follow follow = tv_on();
  report_power(&follow, 0x01, AFTER_GUARD_MS);
  tv_follow_enter_standby(&follow, STANDBY_CAUSE_TV_OFF, 0);
  return follow;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}
