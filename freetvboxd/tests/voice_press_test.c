#include <stdio.h>
#include "voice_press.h"

#define GAP 300
#define REPORT_MS 8

static int failures;

static void test_a_hold_is_one_clip(void);
static void test_a_press_while_decoding_is_skipped_to_its_release(void);
static void test_a_full_clip_ends_at_once_and_skips_the_rest(void);
static void test_two_quick_presses_merge(void);
static void test_a_dropped_link_ends_the_clip(void);
static long long hold(struct voice_press *press, long long from, int ms, int *started,
  int *skipped);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_a_hold_is_one_clip();
  test_a_press_while_decoding_is_skipped_to_its_release();
  test_a_full_clip_ends_at_once_and_skips_the_rest();
  test_two_quick_presses_merge();
  test_a_dropped_link_ends_the_clip();
  if (failures) {
    printf("voice_press_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("voice_press_test: all passed\n");
  return 0;
}

static void test_a_hold_is_one_clip(void) {
  struct voice_press press = {0};
  int started = 0;
  int skipped = 0;
  const long long last = hold(&press, 1000, 2000, &started, &skipped);
  expect(started == 1 && !skipped, "hold", "one start, nothing skipped");
  expect(!voice_press_ended(&press, last + GAP - 1, GAP), "hold", "still listening in the gap");
  expect(voice_press_ended(&press, last + GAP, GAP), "hold", "ends after the gap");
  expect(!voice_press_ended(&press, last + 2 * GAP, GAP), "hold", "ends once");
}

static void test_a_press_while_decoding_is_skipped_to_its_release(void) {
  struct voice_press press = {.decoding = 1};
  int started = 0;
  int skipped = 0;
  long long last = hold(&press, 0, 600, &started, &skipped);
  press.decoding = 0;
  last = hold(&press, last + REPORT_MS, 900, &started, &skipped);
  expect(!started, "busy", "the rest of a press made while decoding is skipped");
  expect(!voice_press_ended(&press, last + GAP, GAP), "busy", "nothing to decode");
  hold(&press, last + GAP + 50, 400, &started, &skipped);
  expect(started == 1, "busy", "the next press starts a clip");
}

static void test_a_full_clip_ends_at_once_and_skips_the_rest(void) {
  struct voice_press press = {0};
  int started = 0;
  int skipped = 0;
  long long last = hold(&press, 0, 8000, &started, &skipped);
  voice_press_mark_full(&press);
  expect(voice_press_ended(&press, last + REPORT_MS, GAP), "full", "a full clip ends at once");
  skipped = 0;
  last = hold(&press, last + REPORT_MS, 3000, &started, &skipped);
  expect(skipped && started == 1, "full", "the rest of the ramble is skipped");
  expect(!voice_press_ended(&press, last + GAP, GAP), "full", "no second clip");
}

static void test_two_quick_presses_merge(void) {
  struct voice_press press = {0};
  int started = 0;
  int skipped = 0;
  long long last = hold(&press, 0, 500, &started, &skipped);
  expect(!voice_press_ended(&press, last + GAP / 2, GAP), "quick", "no end within the gap");
  hold(&press, last + GAP / 2, 500, &started, &skipped);
  expect(started == 1, "quick", "a press inside the gap joins the clip");
}

static void test_a_dropped_link_ends_the_clip(void) {
  struct voice_press press = {0};
  int started = 0;
  int skipped = 0;
  const long long last = hold(&press, 0, 700, &started, &skipped);
  expect(voice_press_ended(&press, last + 5000, GAP), "link", "reports stop: the clip ends");
}

static long long hold(struct voice_press *press, long long from, int ms, int *started,
  int *skipped) {
  long long now = from;
  for (; now < from + ms; now += REPORT_MS) {
    voice_press_ended(press, now, GAP);
    const enum voice_press_report kind = voice_press_report(press, now);
    *started += kind == VOICE_PRESS_START;
    *skipped += kind == VOICE_PRESS_SKIP;
  }
  return now - REPORT_MS;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
