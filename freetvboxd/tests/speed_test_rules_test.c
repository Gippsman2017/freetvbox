#include <stdio.h>
#include <string.h>
#include "speed_test_rules.h"

static int failures;

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  printf("FAILED %s\n", what);
}

static void expect_read(const char *measured, enum ui_speed_state state, double megabits) {
  double found = -1;
  const enum ui_speed_state answer = speed_test_read(measured, &found);
  expect(answer == state && found > megabits - 0.001 && found < megabits + 0.001, measured);
}

int main(void) {
  expect_read("200 57000000 0.500000 10.000000\n", UI_SPEED_DONE, 48);
  expect_read("200 5000000 0.500000 10.000000\n", UI_SPEED_DONE, 4.2);
  expect_read("200 30000 1.000000 10.000000\n", UI_SPEED_DONE, 0.1);
  expect_read("200 120000000 0.200000 5.000000\n", UI_SPEED_DONE, 200);
  expect_read("000 0 0.000000 5.001000\n", UI_SPEED_NO_INTERNET, 0);
  expect_read("200 0 0.000000 10.000000\n", UI_SPEED_NO_INTERNET, 0);
  expect_read("404 9 0.300000 0.300000\n", UI_SPEED_UNAVAILABLE, 0);
  expect_read("", UI_SPEED_NO_INTERNET, 0);
  expect_read("nonsense", UI_SPEED_NO_INTERNET, 0);
  expect(speed_test_seconds_left(1000, 1000) == 10, "ten seconds at the start");
  expect(speed_test_seconds_left(1000, 5400) == 6, "whole seconds left");
  expect(speed_test_seconds_left(1000, 60000) == 1, "never zero while it runs");
  char json[128];
  speed_test_json(&(struct ui_speed){UI_SPEED_DONE, 0, 4.2, 1797900000}, json, sizeof json);
  expect(!strcmp(json, "{\"state\":\"done\",\"megabits_per_second\":4.2,"
    "\"tested_at\":1797900000}\n"), "result JSON");
  speed_test_json(&(struct ui_speed){UI_SPEED_TESTING, 6, 0, 0}, json, sizeof json);
  expect(!strcmp(json, "{\"state\":\"testing\",\"seconds_left\":6}\n"), "running JSON");
  speed_test_json(&(struct ui_speed){UI_SPEED_NO_INTERNET, 0, 0, 0}, json, sizeof json);
  expect(!strcmp(json, "{\"state\":\"failed\"}\n"), "failed JSON");
  printf(failures ? "speed_test_rules_test: %d failed\n" : "speed_test_rules_test: ok\n", failures);
  return failures != 0;
}
