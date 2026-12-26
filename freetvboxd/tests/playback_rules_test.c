#include <stdio.h>
#include <string.h>
#include "ui_playback_rules.h"

static int failures;

static void expect(int passed, const char *check) {
  if (passed) return;
  printf("FAIL %s\n", check);
  failures++;
}

static void expect_text(const char *shown, const char *wanted) {
  if (!strcmp(shown, wanted)) return;
  printf("FAIL \"%s\" must be \"%s\"\n", shown, wanted);
  failures++;
}

static void test_choices(void) {
  expect(ui_skip_next(10) == 30 && ui_skip_next(30) == 120, "OK steps from 10 s to 30 s to 2 min");
  expect(ui_skip_next(120) == 300 && ui_skip_next(300) == 10, "5 min comes next, then 10 s again");
  expect(ui_skip_choice(120, 10) == 120, "2 minutes is a choice");
  expect(ui_skip_choice(60, 10) == 10, "1 minute falls back");
}

static void test_ring(void) {
  expect(ui_skip_ring_number(10) == 10 && ui_skip_ring_number(30) == 30, "seconds fill the ring");
  expect(!ui_skip_ring_number(120) && !ui_skip_ring_number(300), "minutes leave the ring empty");
}

static void test_texts(void) {
  char text[64];
  ui_skip_length_text(10, text, sizeof text);
  expect_text(text, "10 seconds");
  ui_skip_length_text(300, text, sizeof text);
  expect_text(text, "5 minutes");
  ui_skip_banner_text(-30, text, sizeof text);
  expect_text(text, "Back 30s");
  ui_skip_banner_text(-300, text, sizeof text);
  expect_text(text, "Back 5 min");
  ui_skip_banner_text(10, text, sizeof text);
  expect_text(text, "Forward 10s");
  ui_skip_banner_text(120, text, sizeof text);
  expect_text(text, "Forward 2 min");
  ui_skip_summary_text(10, 30, text, sizeof text);
  expect_text(text, "10 s back, 30 s forward");
  ui_skip_summary_text(30, 120, text, sizeof text);
  expect_text(text, "30 s back, 2 min forward");
  ui_skip_help_text(10, 120, text, sizeof text);
  expect_text(text, "Back 10 seconds, forward 2 minutes");
  ui_live_pause_length_text(1, text, sizeof text);
  expect_text(text, "Up to 1 hour");
  ui_live_pause_length_text(4, text, sizeof text);
  expect_text(text, "Up to 4 hours");
}

static void test_gigabytes(void) {
  expect(ui_live_pause_gigabytes(1, 1.57) == 2, "1 hour uses about 2GB");
  expect(ui_live_pause_gigabytes(2, 1.57) == 4, "2 hours use about 4GB");
  expect(ui_live_pause_gigabytes(4, 1.57) == 7, "4 hours use about 7GB");
}

int main(void) {
  test_choices();
  test_ring();
  test_texts();
  test_gigabytes();
  if (failures) return 1;
  printf("playback_rules_test: all passed\n");
  return 0;
}
