#include <stdio.h>
#include <string.h>
#include "playback_tempo_rules.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static int clock_is(int percent, unsigned increment, unsigned prescale) {
  const struct playback_clock used = playback_tempo_clock(percent, (struct playback_clock){1, 0});
  return used.increment == increment && used.prescale == prescale;
}

static void test_clock(void) {
  expect(clock_is(100, 1, 0), "normal speed leaves the clock alone");
  expect(clock_is(125, 5, 3), "1.25x is 5 / (3 + 1)");
  expect(clock_is(150, 3, 1), "1.5x is 3 / (1 + 1)");
  expect(clock_is(175, 7, 3), "1.75x is 7 / (3 + 1)");
  expect(clock_is(200, 1, 0), "an unknown speed leaves the clock alone");
  const struct playback_clock asked[] = {{2, 0}, {0, 0}, {1, 1}};
  for (int i = 0; i < 3; i++) {
    const struct playback_clock used = playback_tempo_clock(150, asked[i]);
    expect(used.increment == asked[i].increment && used.prescale == asked[i].prescale,
      "fast-forward, pause and slow keep their own clock");
  }
}

static void test_sound(void) {
  const struct playback_sound normal = {0, 1000, 0, 1, {4, 5}};
  const struct playback_sound faster = playback_tempo_sound(175, &normal);
  expect(faster.rate == 1750 && faster.in_step == 1 && !faster.muted && faster.unknown[1] == 5,
    "the sound follows the speed and keeps the rest of its state");
  expect(playback_tempo_sound(100, &normal).rate == 1000, "normal speed leaves the sound alone");
  const struct playback_sound muted = {0, 1000, 1, 1, {0, 0}};
  expect(playback_tempo_sound(150, &muted).rate == 1000, "muted fast-forward stays as it is");
  const struct playback_sound stopped = {1, 1000, 0, 1, {0, 0}};
  expect(playback_tempo_sound(150, &stopped).rate == 1000, "stopped sound stays as it is");
  const struct playback_sound restored = {0, 1250, 0, 1, {0, 0}};
  expect(playback_tempo_sound(100, &restored).rate == 1000,
    "a stretch saved before the way back is not restored");
  const struct playback_sound resting = {0, 0, 0, 1, {0, 0}};
  expect(playback_tempo_sound(100, &resting).rate == 0, "a paused sound stays paused");
  const struct playback_sound kept = {0, 1250, 0, 1, {0, 0}};
  expect(playback_tempo_sound(150, &kept).rate == 1250, "a restored rate is not changed twice");
}

static void test_sound_restart(void) {
  const struct playback_sound normal = {0, 1000, 0, 1, {0, 0}};
  const struct playback_sound faster = {0, 1250, 0, 1, {0, 0}};
  const struct playback_sound fastest = {0, 1750, 0, 1, {0, 0}};
  const struct playback_sound paused = {0, 0, 0, 1, {0, 0}};
  const struct playback_sound stopped = {1, 1000, 0, 1, {0, 0}};
  expect(playback_tempo_restarts_sound(&normal, &faster), "a stretch starts the sound again");
  expect(playback_tempo_restarts_sound(&paused, &faster), "also after a pause");
  expect(!playback_tempo_restarts_sound(&faster, &fastest), "a new stretch does not");
  expect(!playback_tempo_restarts_sound(&faster, &normal), "nor does normal speed");
  expect(!playback_tempo_restarts_sound(&stopped, &faster), "nor does a stopped decoder");
}

static void test_stuck(void) {
  struct playback_watch watch = {0};
  const struct playback_sight still = {500, 9000, 60000, 600000};
  for (int i = 0; i < 4; i++) {
    expect(!playback_tempo_stuck(&watch, &still), "less than four still seconds are not a freeze");
  }
  expect(playback_tempo_stuck(&watch, &still), "four still seconds are");
  const struct playback_sight moved = {90500, 9000, 62000, 600000};
  expect(!playback_tempo_stuck(&watch, &moved), "a picture that moves clears it");
  const struct playback_sight end = {90500, 9000, 595000, 600000};
  for (int i = 0; i < 4; i++) {
    expect(!playback_tempo_stuck(&watch, &end), "the last picture of a recording may stand still");
  }
  struct playback_watch fresh = {0};
  for (int i = 0; i < 5; i++) {
    const struct playback_sight waiting = {0, i * 1000, 60000, 600000};
    expect(!playback_tempo_stuck(&fresh, &waiting), "no picture yet is not a freeze for 5 seconds");
  }
  const struct playback_sight late = {0, 6000, 60000, 600000};
  for (int i = 0; i < 3; i++) playback_tempo_stuck(&fresh, &late);
  expect(playback_tempo_stuck(&fresh, &late), "after that it is");
}

static void test_seek_position(void) {
  struct playback_seek seek = {1, 304000, 500, 1000};
  unsigned at_ms = 7;
  expect(playback_seek_position(&seek, &(struct playback_reading){1, 0, 0, 1200}, &at_ms) &&
    at_ms == 304000, "before a picture the target counts, not the false 0");
  expect(playback_seek_position(&seek, &(struct playback_reading){0, 0, 0, 1200}, &at_ms) &&
    at_ms == 304000, "also when the vendor gives no position");
  expect(playback_seek_position(&seek, &(struct playback_reading){1, 250000, 900, 1300}, &at_ms) &&
    at_ms == 304000 && seek.waiting, "a picture from before the seek does not count");
  expect(playback_seek_position(&seek, &(struct playback_reading){1, 303400, 901, 2500}, &at_ms) &&
    at_ms == 303400 && !seek.waiting, "the first new picture gives the place");
  expect(playback_seek_position(&seek, &(struct playback_reading){1, 0, 0, 9000}, &at_ms) &&
    at_ms == 0, "with no seek under way the vendor is right");
  expect(!playback_seek_position(&seek, &(struct playback_reading){0, 0, 0, 9000}, &at_ms),
    "and an unknown place stays unknown");
  struct playback_seek sound = {1, 304000, 0, 1000};
  expect(playback_seek_position(&sound, &(struct playback_reading){1, 0, 0, 1200}, &at_ms) &&
    at_ms == 304000, "a recording with no picture keeps the target until it has a place");
  expect(playback_seek_position(&sound, &(struct playback_reading){1, 304500, 0, 1500}, &at_ms) &&
    at_ms == 304500 && !sound.waiting, "then it tells its own place");
  struct playback_seek after_tv = {1, 304000, 500, 1000};
  expect(playback_seek_position(&after_tv, &(struct playback_reading){1, 304500, 500, 1500},
    &at_ms) && after_tv.waiting, "an old picture from TV holds it");
  expect(playback_seek_position(&after_tv, &(struct playback_reading){1, 309000, 500, 6000},
    &at_ms) && at_ms == 309000 && !after_tv.waiting, "for 5 seconds only");
  struct playback_seek old = {1, 60000, 500, 0};
  expect(playback_seek_position(&old, &(struct playback_reading){1, 660000, 900, 600000}, &at_ms) &&
    at_ms == 660000, "a seek from long ago does not hold the place");
}

static void test_limits(void) {
  expect(playback_tempo_fits_picture(1080, 3), "1080i50 fits");
  expect(!playback_tempo_fits_picture(1080, 6), "1080p50 does not");
  expect(!playback_tempo_fits_picture(1088, 0), "nor full HD with an unknown rate");
  expect(playback_tempo_fits_picture(720, 6), "720p50 fits");
  expect(playback_tempo_fits_picture(576, 3), "576i50 fits");
  expect(!playback_tempo_fits_picture(0, 0), "no picture does not");
  expect(playback_tempo_fits_place(&(struct playback_place){0, 3470, 3480}),
    "a finished recording plays faster to its end");
  expect(playback_tempo_fits_place(&(struct playback_place){1, 600, 660}),
    "a running recording with a minute left");
  expect(!playback_tempo_fits_place(&(struct playback_place){1, 601, 660}),
    "a running recording near its end");
}

int main(void) {
  expect(playback_tempo_known(100) && playback_tempo_known(175) && !playback_tempo_known(110),
    "only the offered speeds are known");
  test_clock();
  test_sound();
  test_sound_restart();
  test_stuck();
  test_seek_position();
  test_limits();
  if (failures) return 1;
  printf("playback tempo rules: all passed\n");
  return 0;
}
