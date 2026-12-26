#include <stdio.h>
#include <string.h>
#include "recording_light_rules.h"

static int failures;

static void test_off_choice(void);
static void test_recording_turns_light_on_and_off(void);
static void test_standby_reapplies_lit_light(void);
static void test_standby_leaves_dark_light(void);
static void test_changing_light_while_recording(void);
static void test_changing_light_while_idle(void);
static void test_names(void);
static void test_recording_ends_in_standby(void);
static void test_recording_starts_in_standby(void);
static int steps_for(struct recording_light_view shown, struct recording_light_view wanted,
  struct recording_light_step *steps);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_off_choice();
  test_recording_turns_light_on_and_off();
  test_standby_reapplies_lit_light();
  test_standby_leaves_dark_light();
  test_changing_light_while_recording();
  test_changing_light_while_idle();
  test_names();
  test_recording_ends_in_standby();
  test_recording_starts_in_standby();
  if (failures) {
    fprintf(stderr, "recording_light_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("recording_light_test: ok\n");
  return 0;
}

static void test_off_choice(void) {
  const char *test = "off choice";
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  const int count = steps_for((struct recording_light_view){RECORDING_LIGHT_OFF, 0, 0},
    (struct recording_light_view){RECORDING_LIGHT_OFF, 1, 1}, steps);
  expect(count == 0, test, "no light calls when the switch is off");
}

static void test_recording_turns_light_on_and_off(void) {
  const char *test = "recording";
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  int count = steps_for((struct recording_light_view){RECORDING_LIGHT_NET_ON, 0, 0},
    (struct recording_light_view){RECORDING_LIGHT_NET_ON, 1, 0}, steps);
  expect(count == 1 && steps[0].light == RECORDING_LIGHT_NET_ON && steps[0].on, test,
    "light on when a recording starts");
  count = steps_for((struct recording_light_view){RECORDING_LIGHT_NET_ON, 1, 0},
    (struct recording_light_view){RECORDING_LIGHT_NET_ON, 1, 0}, steps);
  expect(count == 0, test, "no repeat call while nothing changes");
  count = steps_for((struct recording_light_view){RECORDING_LIGHT_NET_ON, 1, 1},
    (struct recording_light_view){RECORDING_LIGHT_NET_ON, 0, 1}, steps);
  expect(count == 1 && !steps[0].on, test, "light off when the recording ends");
}

static void test_standby_reapplies_lit_light(void) {
  const char *test = "standby while lit";
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  int count = steps_for((struct recording_light_view){RECORDING_LIGHT_NET_ON, 1, 0},
    (struct recording_light_view){RECORDING_LIGHT_NET_ON, 1, 1}, steps);
  expect(count == 1 && steps[0].on, test, "light set again after entering standby");
  count = steps_for((struct recording_light_view){RECORDING_LIGHT_IR, 1, 1},
    (struct recording_light_view){RECORDING_LIGHT_IR, 1, 0}, steps);
  expect(count == 1 && steps[0].on, test, "light set again after leaving standby");
}

static void test_standby_leaves_dark_light(void) {
  const char *test = "standby while dark";
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  const int count = steps_for((struct recording_light_view){RECORDING_LIGHT_NET_ON, 0, 0},
    (struct recording_light_view){RECORDING_LIGHT_NET_ON, 0, 1}, steps);
  expect(count == 0, test, "no call when no recording runs");
}

static void test_changing_light_while_recording(void) {
  const char *test = "change while recording";
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  const int count = steps_for((struct recording_light_view){RECORDING_LIGHT_NET_ON, 1, 0},
    (struct recording_light_view){RECORDING_LIGHT_IR, 1, 0}, steps);
  expect(count == 2, test, "two calls");
  expect(steps[0].light == RECORDING_LIGHT_NET_ON && !steps[0].on, test, "old light off first");
  expect(steps[1].light == RECORDING_LIGHT_IR && steps[1].on, test, "new light on");
}

static void test_changing_light_while_idle(void) {
  const char *test = "change while idle";
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  int count = steps_for((struct recording_light_view){RECORDING_LIGHT_NET_ON, 0, 0},
    (struct recording_light_view){RECORDING_LIGHT_NET_OFF, 0, 0}, steps);
  expect(count == 0, test, "no calls while no recording runs");
  count = steps_for((struct recording_light_view){RECORDING_LIGHT_IR, 1, 0},
    (struct recording_light_view){RECORDING_LIGHT_OFF, 1, 0}, steps);
  expect(count == 1 && steps[0].light == RECORDING_LIGHT_IR && !steps[0].on, test,
    "switching off during a recording turns the light off");
}

static void test_names(void) {
  const char *test = "names";
  expect(!strcmp(recording_light_name(RECORDING_LIGHT_IR), "ir"), test, "ir");
  expect(!strcmp(recording_light_name(RECORDING_LIGHT_NET_OFF), "net-off"), test, "net-off");
}

static void test_recording_ends_in_standby(void) {
  const char *test = "recording ends in standby";
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  const int count = steps_for((struct recording_light_view){RECORDING_LIGHT_IR, 1, 1},
    (struct recording_light_view){RECORDING_LIGHT_IR, 0, 1}, steps);
  expect(count == 1 && steps[0].light == RECORDING_LIGHT_IR && !steps[0].on, test,
    "a stopped or failed recording turns the light off in standby");
}

static void test_recording_starts_in_standby(void) {
  const char *test = "recording starts in standby";
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  const int count = steps_for((struct recording_light_view){RECORDING_LIGHT_IR, 0, 1},
    (struct recording_light_view){RECORDING_LIGHT_IR, 1, 1}, steps);
  expect(count == 1 && steps[0].light == RECORDING_LIGHT_IR && steps[0].on, test,
    "the remote light comes on when a recording starts in standby");
}

static int steps_for(struct recording_light_view shown, struct recording_light_view wanted,
  struct recording_light_step *steps) {
  return recording_light_steps(&shown, &wanted, steps);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "recording_light_test %s: %s\n", test, what);
}
