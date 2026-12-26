#include <stdio.h>
#include "no_use.h"

#define HOUR 3600

static int failures;

static void test_phases(void);
static void test_use_restarts(void);
static void test_hold_pauses(void);
static void test_off(void);
static void test_choices(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_phases();
  test_use_restarts();
  test_hold_pauses();
  test_off();
  test_choices();
  if (failures) {
    printf("no_use_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("no_use_test: all passed\n");
  return 0;
}

static void test_phases(void) {
  const char *test = "phases";
  struct no_use clock;
  no_use_start(&clock, 240, 1000);
  expect(no_use_phase(&clock, 1000) == NO_USE_RUNNING, test, "running at once");
  expect(no_use_phase(&clock, 1000 + 4 * HOUR - 61) == NO_USE_RUNNING, test,
    "running until the last minute");
  expect(no_use_phase(&clock, 1000 + 4 * HOUR - 60) == NO_USE_WARNING, test,
    "countdown for the last 60 seconds");
  expect(no_use_seconds_left(&clock, 1000 + 4 * HOUR - 60) == 60, test, "60 seconds shown");
  expect(no_use_phase(&clock, 1000 + 4 * HOUR) == NO_USE_DUE, test, "due after 4 hours");
  expect(no_use_seconds_left(&clock, 1000 + 5 * HOUR) == 0, test, "never negative");
}

static void test_use_restarts(void) {
  const char *test = "use restarts";
  struct no_use clock;
  no_use_start(&clock, 60, 0);
  no_use_note(&clock, HOUR - 30);
  expect(no_use_phase(&clock, HOUR - 30) == NO_USE_RUNNING, test,
    "a key in the countdown cancels it");
  expect(no_use_phase(&clock, 2 * HOUR - 91) == NO_USE_RUNNING, test, "a full hour again");
  expect(no_use_phase(&clock, 2 * HOUR - 30) == NO_USE_DUE, test, "due an hour after the key");
  no_use_note(&clock, 10 * HOUR);
  expect(no_use_phase(&clock, 10 * HOUR) == NO_USE_RUNNING, test,
    "a wake after hours in standby starts a fresh hour");
}

static void test_hold_pauses(void) {
  const char *test = "hold";
  struct no_use clock;
  no_use_start(&clock, 60, 0);
  no_use_hold(&clock, 1, 1800);
  expect(no_use_phase(&clock, 5 * HOUR) == NO_USE_RUNNING, test, "a game holds the clock");
  expect(no_use_seconds_left(&clock, 5 * HOUR) == 1800, test, "time left frozen");
  no_use_hold(&clock, 0, 5 * HOUR);
  expect(no_use_seconds_left(&clock, 5 * HOUR) == 1800, test, "the clock resumes where it was");
  expect(no_use_phase(&clock, 5 * HOUR + 1800) == NO_USE_DUE, test, "due after the rest");
  no_use_hold(&clock, 1, 6 * HOUR);
  no_use_note(&clock, 6 * HOUR + 10);
  no_use_hold(&clock, 0, 7 * HOUR);
  expect(no_use_seconds_left(&clock, 7 * HOUR) == HOUR, test,
    "keys during a game restart the full time");
}

static void test_off(void) {
  const char *test = "off";
  struct no_use clock;
  no_use_start(&clock, 0, 0);
  expect(no_use_phase(&clock, 100 * HOUR) == NO_USE_OFF, test, "off never ends");
  expect(no_use_seconds_left(&clock, 100 * HOUR) == 0, test, "no time left shown");
}

static void test_choices(void) {
  const char *test = "choices";
  expect(no_use_choice(0) == 0, test, "Off");
  expect(no_use_choice(60) == 60, test, "1 hour");
  expect(no_use_choice(120) == 120, test, "2 hours");
  expect(no_use_choice(240) == 240, test, "4 hours");
  expect(no_use_choice(-5) == 0, test, "negative is off");
  expect(no_use_choice(30) == NO_USE_DEFAULT_MINUTES, test, "unknown is the default");
  expect(NO_USE_DEFAULT_MINUTES == 240, test, "default 4 hours");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}
