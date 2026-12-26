#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nexus_spike_plan.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void test_refusals(void) {
  const struct spike_state idle = {0};
  expect(spike_refusal(&idle) == NULL, "idle box runs the spike");
  const struct spike_state recording = {.recordings_now = 1};
  expect(!strcmp(spike_refusal(&recording), "recording_in_progress"), "recording refuses");
  const struct spike_state playing = {.player_busy = 1};
  expect(!strcmp(spike_refusal(&playing), "tv_or_recording_playing"), "playback refuses");
  const struct spike_state asleep = {.standing_by = 1};
  expect(!strcmp(spike_refusal(&asleep), "standing_by"), "standby refuses");
  const struct spike_state hidden = {.layer_hidden = 1};
  expect(!strcmp(spike_refusal(&hidden), "graphics_layer_hidden"), "hidden layer refuses");
  const struct spike_state both = {.recordings_now = 2, .player_busy = 1};
  expect(!strcmp(spike_refusal(&both), "recording_in_progress"), "recording reason first");
}

static void test_over_tv_refusals(void) {
  const struct spike_state idle = {0};
  expect(!strcmp(spike_over_tv_refusal(&idle), "no_tv_or_recording_playing"),
    "over-TV spike needs something playing");
  const struct spike_state playing = {.player_busy = 1, .recordings_now = 1};
  expect(spike_over_tv_refusal(&playing) == NULL, "over-TV spike runs over playback");
  const struct spike_state asleep = {.player_busy = 1, .standing_by = 1};
  expect(!strcmp(spike_over_tv_refusal(&asleep), "standing_by"), "over-TV spike refuses standby");
}

static void test_tone(void) {
  int16_t *samples = calloc(SPIKE_TONE_FRAMES * SPIKE_TONE_CHANNELS, sizeof *samples);
  spike_fill_tone(samples, SPIKE_TONE_FRAMES);
  expect(samples[0] == 0 && samples[1] == 0, "tone starts silent");
  const int last = (SPIKE_TONE_FRAMES - 1) * SPIKE_TONE_CHANNELS;
  expect(abs(samples[last]) < 10, "tone ends near silent");
  int peak = 0;
  int crossings = 0;
  for (int frame = 1; frame < SPIKE_TONE_FRAMES; frame++) {
    const int now = samples[frame * SPIKE_TONE_CHANNELS];
    const int before = samples[(frame - 1) * SPIKE_TONE_CHANNELS];
    if (abs(now) > peak) peak = abs(now);
    if (before < 0 && now >= 0) crossings++;
    expect(now == samples[frame * SPIKE_TONE_CHANNELS + 1], "left equals right");
  }
  expect(peak > 5000 && peak <= 6000, "tone peak about -15 dBFS");
  expect(crossings >= SPIKE_TONE_HZ - 2 && crossings <= SPIKE_TONE_HZ + 1, "tone is 440 Hz");
  free(samples);
}

static void test_rects(void) {
  const struct spike_rect full_hd = spike_scaled_rect(1920, 1080);
  expect(full_hd.factor == 4 && full_hd.width == 1024 && full_hd.height == 960, "1080 layer 4x");
  expect(full_hd.x == 448 && full_hd.y == 60, "1080 layer centred");
  const struct spike_rect hd = spike_scaled_rect(1280, 720);
  expect(hd.factor == 3 && hd.width == 768 && hd.height == 720 && hd.x == 256 && hd.y == 0,
    "720 layer 3x");
  const struct spike_rect tiny = spike_scaled_rect(200, 200);
  expect(tiny.factor == 0 && tiny.width == 0, "too small a layer gives no rect");
}

static void test_pattern(void) {
  expect(spike_pattern_pixel(0, 0, 0) == 0xffffffffU, "border is white");
  expect(spike_pattern_pixel(100, 100, 0) == 0xffff5a5fU, "diagonal is red");
  expect(spike_pattern_pixel(4, 20, 0) == 0xfff5c542U, "bar at frame 0 is yellow");
  expect(spike_pattern_pixel(4, 20, 10) != 0xfff5c542U, "bar moves with the frame");
  expect((spike_pattern_pixel(30, 50, 0) >> 24) == 0xff, "pattern is opaque");
}

int main(void) {
  test_refusals();
  test_over_tv_refusals();
  test_tone();
  test_rects();
  test_pattern();
  if (failures) return 1;
  printf("nexus_spike_plan_test passed\n");
  return 0;
}
