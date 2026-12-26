#include <stdio.h>
#include "kids_gate.h"

#define STREAM "stream-0000000000000090"

static int failures;
static int channel_asked;
static int recording_asked;

static struct ui_kids_rules rules;

static enum ui_kids_refusal check_stream(int index);
static void expect(int condition, const char *what);
static enum ui_kids_refusal allow_channel(int index);
static enum ui_kids_refusal allow_recording(int index);

int main(void) {
  const struct kids_gate gate = {allow_channel, allow_recording};
  expect(!kids_gate_media(&gate, UI_MEDIA_CHANNEL, 4) && channel_asked == 4,
    "a channel is checked as a channel");
  expect(!kids_gate_media(&gate, UI_MEDIA_RECORDING, 7) && recording_asked == 7,
    "a recording is checked as a recording");
  expect(!kids_gate_watch(&gate, WATCH_CHANNEL, 5) && channel_asked == 5 &&
    !kids_gate_watch(&gate, WATCH_RECORDING, 8) && recording_asked == 8,
    "a phone sends a channel or a recording");
  channel_asked = recording_asked = -1;
  for (int kind = 2; kind < 12; kind++) {
    expect(kids_gate_media(&gate, (enum ui_media)kind, 1) == UI_KIDS_NOT_CHOSEN,
      "files and own streams never play in the kids menu");
    expect(kids_gate_watch(&gate, (enum watch_kind)kind, 1) == UI_KIDS_NOT_CHOSEN,
      "a phone cannot send any other kind");
  }
  expect(channel_asked == -1 && recording_asked == -1,
    "another kind is never checked as a channel or a recording");
  const struct kids_gate streams = {check_stream, allow_recording};
  snprintf(rules.channels[rules.channel_count++], sizeof rules.channels[0], "%s", STREAM);
  expect(kids_gate_media(&streams, UI_MEDIA_CHANNEL, 0) == UI_KIDS_NOT_CHOSEN,
    "the TV plays no internet stream in the kids menu");
  expect(kids_gate_watch(&streams, WATCH_CHANNEL, 0) == UI_KIDS_NOT_CHOSEN,
    "a phone sends no internet stream");
  static const enum ui_kids_phase shown[] = {UI_KIDS_OPEN, UI_KIDS_BEDTIME, UI_KIDS_NO_CLOCK};
  for (int i = 0; i < 3; i++) {
    const struct ui_kids_state open = {.phase = shown[i]};
    const struct ui_kids_state locked = {.phase = shown[i], .locked = 1};
    expect(kids_gate_from_outside(&open, UI_KIDS_ALLOWED) == KIDS_LEAVES_FIRST &&
      kids_gate_from_outside(&open, UI_KIDS_NOT_CHOSEN) == KIDS_LEAVES_FIRST,
      "an open kids menu makes way for a phone and an AI app");
    expect(kids_gate_from_outside(&locked, UI_KIDS_NOT_CHOSEN) == KIDS_REFUSES &&
      kids_gate_from_outside(&locked, UI_KIDS_CLOSED) == KIDS_REFUSES &&
      kids_gate_from_outside(&locked, UI_KIDS_ALLOWED) == KIDS_PLAYS,
      "a locked kids menu lets only chosen things through");
  }
  const struct ui_kids_state left = {.phase = UI_KIDS_FULL_MENU, .locked = 1};
  expect(kids_gate_from_outside(&left, UI_KIDS_NOT_CHOSEN) == KIDS_PLAYS,
    "a parent who left the locked menu plays everything");
  if (failures) return 1;
  printf("kids gate: all tests passed\n");
  return 0;
}

static enum ui_kids_refusal check_stream(int index) {
  (void)index;
  const struct ui_parental parental = {.pin_set = 1};
  const struct ui_watch_subject radio = {0, UI_RATING_NONE, 1};
  return ui_kids_live_refusal(&rules, &parental, STREAM, radio, 1);
}

static enum ui_kids_refusal allow_channel(int index) {
  channel_asked = index;
  return UI_KIDS_ALLOWED;
}

static enum ui_kids_refusal allow_recording(int index) {
  recording_asked = index;
  return UI_KIDS_ALLOWED;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL kids gate: %s\n", what);
  failures++;
}
