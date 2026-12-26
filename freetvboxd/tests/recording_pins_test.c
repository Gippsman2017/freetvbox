#include <stdio.h>
#include <string.h>
#include "recording_pins.h"

static struct recording_pins pins;
static int failures;

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  fprintf(stderr, "recording_pins_test: %s\n", what);
}

static void test_set_and_clear(void) {
  recording_pins_set_recording(&pins, "a", 1);
  recording_pins_set_recording(&pins, "a", 1);
  recording_pins_set_series(&pins, "Hard Quiz", 1);
  recording_pins_set_recording(&pins, "", 1);
  expect(pins.count == 2, "each pin is kept once and an empty id is not");
  expect(recording_pins_has_recording(&pins, "a") && !recording_pins_has_recording(&pins, "b"),
    "a recording pin");
  expect(recording_pins_has_series(&pins, "HARD QUIZ"), "a series pin ignores letter case");
  expect(!recording_pins_has_series(&pins, "a"), "a recording pin is not a series pin");
  recording_pins_set_recording(&pins, "a", 0);
  recording_pins_set_recording(&pins, "a", 0);
  expect(pins.count == 1 && recording_pins_has_series(&pins, "Hard Quiz"), "unpin clears one pin");
}

static void test_restart(void) {
  recording_pins_set_recording(&pins, "b", 1);
  FILE *file = tmpfile();
  recording_pins_write(&pins, file);
  fputs("something else\n", file);
  rewind(file);
  recording_pins_read(&pins, file);
  fclose(file);
  expect(pins.count == 2 && recording_pins_has_recording(&pins, "b") &&
    recording_pins_has_series(&pins, "Hard Quiz"), "a restart keeps the pins");
}

static void test_full(void) {
  char uuid[16];
  for (int i = 0; i < RECORDING_PIN_LIMIT + 5; i++) {
    snprintf(uuid, sizeof uuid, "n%d", i);
    recording_pins_set_recording(&pins, uuid, 1);
  }
  expect(pins.count == RECORDING_PIN_LIMIT && recording_pins_has_recording(&pins, uuid),
    "a full list drops its oldest pin for the new one");
  expect(!recording_pins_has_series(&pins, "Hard Quiz"), "and the oldest is gone");
}

int main(void) {
  test_set_and_clear();
  test_restart();
  test_full();
  if (failures) return 1;
  printf("recording_pins_test: ok\n");
  return 0;
}
