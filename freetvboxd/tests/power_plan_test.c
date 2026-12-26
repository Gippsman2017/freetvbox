#include <stdio.h>
#include <string.h>
#include "power_plan.h"

static int failures;

static void test_wake(void);
static void test_standby(void);
static void test_tv_switch(void);
static void test_state_names(void);
static void test_power_while_starting(void);
static struct power_plan plan_of(int standing_by, enum power_wanted wanted, int tv_wanted,
  int tv_control);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_wake();
  test_standby();
  test_tv_switch();
  test_state_names();
  test_power_while_starting();
  if (failures) {
    fprintf(stderr, "power_plan_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("power_plan_test: ok\n");
  return 0;
}

static void test_wake(void) {
  const char *test = "wake";
  expect(plan_of(1, POWER_WANTED_ON, 1, 1).step == POWER_WAKE, test, "standby wakes");
  const struct power_plan awake = plan_of(0, POWER_WANTED_ON, 1, 1);
  expect(awake.step == POWER_STAY, test, "an awake box stays as it is");
  expect(!awake.switch_tv, test, "an awake box leaves the TV alone");
}

static void test_power_while_starting(void) {
  const char *test = "Power while the box starts";
  expect(!power_key_counts(0, 0), test, "a press from before the menu does not turn the box off");
  expect(!power_key_counts(0, POWER_START_MS - 1), test, "nor does one during the start");
  expect(power_key_counts(0, POWER_START_MS), test, "a later press does");
  expect(power_key_counts(1, 0), test, "a box that starts in standby wakes at once");
}

static void test_standby(void) {
  const char *test = "standby";
  expect(plan_of(0, POWER_WANTED_STANDBY, 1, 1).step == POWER_GO_TO_STANDBY, test,
    "an awake box goes to standby");
  const struct power_plan resting = plan_of(1, POWER_WANTED_STANDBY, 1, 1);
  expect(resting.step == POWER_STAY, test, "a box in standby stays in standby");
  expect(!resting.switch_tv, test, "a box in standby leaves the TV alone");
}

static void test_tv_switch(void) {
  const char *test = "tv switch";
  expect(plan_of(1, POWER_WANTED_ON, 1, 1).switch_tv, test, "wake with tv turns the TV on");
  expect(!plan_of(1, POWER_WANTED_ON, 0, 1).switch_tv, test, "quiet wake leaves the TV off");
  expect(!plan_of(1, POWER_WANTED_ON, 1, 0).switch_tv, test,
    "TV control off leaves the TV off");
  expect(plan_of(0, POWER_WANTED_STANDBY, 1, 1).switch_tv, test,
    "standby with tv turns the TV off");
  expect(!plan_of(0, POWER_WANTED_STANDBY, 0, 1).switch_tv, test,
    "quiet standby leaves the TV on");
  expect(!plan_of(0, POWER_WANTED_STANDBY, 1, 0).switch_tv, test,
    "TV control off leaves the TV on");
}

static void test_state_names(void) {
  const char *test = "state names";
  expect(!strcmp(power_state_name(0), "on"), test, "awake is on");
  expect(!strcmp(power_state_name(1), "standby"), test, "standing by is standby");
}

static struct power_plan plan_of(int standing_by, enum power_wanted wanted, int tv_wanted,
  int tv_control) {
  const struct power_request request = {wanted, tv_wanted};
  return power_plan_for(standing_by, &request, tv_control);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "power_plan_test %s: %s\n", test, what);
}
