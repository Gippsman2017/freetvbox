#include <stdio.h>
#include "sleep_timer.h"
#include "ui.h"

static int failures;

static void test_phases(void);
static void test_off(void);
static void test_choices(void);
static void test_minutes_left(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_phases();
  test_off();
  test_choices();
  test_minutes_left();
  if (failures) {
    fprintf(stderr, "sleep_timer_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("sleep_timer_test: ok\n");
  return 0;
}

static void test_phases(void) {
  const char *test = "phases";
  struct sleep_timer timer;
  sleep_timer_set(&timer, 30, 1000);
  expect(sleep_timer_phase(&timer, 1000) == SLEEP_TIMER_RUNNING, test, "running at once");
  expect(sleep_timer_phase(&timer, 1000 + 29 * 60 - 1) == SLEEP_TIMER_RUNNING, test,
    "running until the last minute");
  expect(sleep_timer_phase(&timer, 1000 + 29 * 60) == SLEEP_TIMER_WARNING, test,
    "warning for the last 60 seconds");
  expect(sleep_timer_seconds_left(&timer, 1000 + 29 * 60) == 60, test, "60 seconds shown");
  expect(sleep_timer_phase(&timer, 1000 + 30 * 60) == SLEEP_TIMER_DUE, test, "due at the end");
  expect(sleep_timer_seconds_left(&timer, 1000 + 31 * 60) == 0, test, "never negative");
}

static void test_off(void) {
  const char *test = "off";
  struct sleep_timer timer;
  sleep_timer_set(&timer, 60, 1000);
  sleep_timer_clear(&timer);
  expect(sleep_timer_phase(&timer, 1000 + 61 * 60) == SLEEP_TIMER_OFF, test, "cleared");
  sleep_timer_set(&timer, 0, 1000);
  expect(sleep_timer_phase(&timer, 1000) == SLEEP_TIMER_OFF, test, "zero is off");
  expect(sleep_timer_minutes_left(&timer, 1000) == 0, test, "no minutes left");
}

static void test_choices(void) {
  const char *test = "choices";
  expect(UI_SLEEP_CHOICE_COUNT == 5, test, "Off and four times");
  expect(sleep_timer_choice(-5) == 0, test, "negative is off");
  expect(sleep_timer_choice(10) == 30, test, "short rounds up to 30");
  expect(sleep_timer_choice(30) == 30, test, "30 kept");
  expect(sleep_timer_choice(45) == 60, test, "45 rounds to 60");
  expect(sleep_timer_choice(90) == 90, test, "90 kept");
  expect(sleep_timer_choice(500) == 120, test, "long caps at 120");
}

static void test_minutes_left(void) {
  const char *test = "minutes left";
  struct sleep_timer timer;
  sleep_timer_set(&timer, 90, 0);
  expect(sleep_timer_minutes_left(&timer, 0) == 90, test, "full time");
  expect(sleep_timer_minutes_left(&timer, 1) == 90, test, "rounds up");
  expect(sleep_timer_minutes_left(&timer, 60 * 60) == 30, test, "after an hour");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "sleep_timer_test %s: %s\n", test, what);
  failures++;
}
