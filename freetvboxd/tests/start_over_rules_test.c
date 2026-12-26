#include <stdio.h>
#include "ui_start_over_rules.h"

#define SEVEN_PM 1796803200
#define MINUTE 60

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static struct ui_start_over_facts watched_since(int minutes_after_start) {
  return (struct ui_start_over_facts){
    .start = SEVEN_PM,
    .stop = SEVEN_PM + 120 * MINUTE,
    .now = SEVEN_PM + 32 * MINUTE,
    .playable = 1,
    .channel_watched = 1,
    .kept_since = SEVEN_PM + minutes_after_start * MINUTE,
  };
}

static void test_live_range(void) {
  struct ui_start_over_facts facts = watched_since(-5);
  expect(ui_start_over_choice(&facts) == UI_START_OVER_FROM_LIVE, "live: tuned before the start");
  facts = watched_since(1);
  expect(ui_start_over_choice(&facts) == UI_START_OVER_FROM_LIVE,
    "live: tuned in the first minute");
  facts.kept_since++;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_NOT_KEPT,
    "live: tuned after the first minute");
  facts.kept_since = 0;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_NOT_KEPT, "live: nothing kept yet");
}

static void test_programme_on_now(void) {
  struct ui_start_over_facts facts = watched_since(-5);
  facts.now = facts.stop;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_NONE, "on now: a finished programme");
  facts.now = facts.start - 1;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_NONE, "on now: a later programme");
  facts.now = facts.start;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_FROM_LIVE, "on now: the first second");
  facts.playable = 0;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_NONE, "on now: radio or a locked channel");
}

static void test_recording(void) {
  struct ui_start_over_facts facts = watched_since(12);
  facts.recording_start = SEVEN_PM;
  facts.recording_began = SEVEN_PM - 2 * MINUTE;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_FROM_RECORDING,
    "recording: covers a start that live TV does not keep");
  facts.channel_watched = 0;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_FROM_RECORDING,
    "recording: another channel that records");
  facts.recording_began = SEVEN_PM + 10 * MINUTE;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_OTHER_CHANNEL,
    "recording: started part way through");
  facts.recording_start = SEVEN_PM - 60 * MINUTE;
  facts.recording_began = SEVEN_PM - 62 * MINUTE;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_OTHER_CHANNEL,
    "recording: the programme before this one");
  facts = watched_since(-5);
  facts.recording_start = SEVEN_PM;
  facts.recording_began = SEVEN_PM;
  expect(ui_start_over_choice(&facts) == UI_START_OVER_FROM_LIVE,
    "recording: live TV is used when it keeps the start");
}

static void test_skip(void) {
  expect(ui_start_over_skip_seconds(SEVEN_PM, SEVEN_PM + 1920, 0) == -1920,
    "skip: from live back to the start");
  expect(ui_start_over_skip_seconds(SEVEN_PM, SEVEN_PM + 1920, 600) == -1320,
    "skip: from 10 minutes behind live");
  expect(ui_start_over_skip_seconds(SEVEN_PM, SEVEN_PM + 1920, 2400) == 480,
    "skip: forward from the programme before");
}

int main(void) {
  test_live_range();
  test_programme_on_now();
  test_recording();
  test_skip();
  if (failures) printf("start_over_rules_test: %d failed\n", failures);
  else printf("start_over_rules_test: all passed\n");
  return failures != 0;
}
