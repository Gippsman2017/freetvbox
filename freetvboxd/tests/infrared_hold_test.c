#include <stdio.h>
#include "infrared_hold.h"

#define FRAME_MS 108

static int failures;

static int presses_of(enum ui_key key, int64_t from_ms, int64_t held_ms, int marked);
static int tap(struct infrared_hold *hold, enum ui_key key, int64_t at_ms, int repeated);
static int recorded_presses(enum ui_key key, const int *at_ms, int count, int first_repeat);
static void expect(int condition, const char *what);

int main(void) {
  for (int marked = 0; marked <= 1; marked++) {
    expect(presses_of(UI_KEY_DOWN, 1000, 0, marked) == 1, "a short tap is one press");
    expect(presses_of(UI_KEY_DOWN, 1000, 2 * FRAME_MS, marked) == 1, "a normal press is one press");
    expect(presses_of(UI_KEY_DOWN, 1000, 4 * FRAME_MS, marked) == 1, "a slow press is one press");
    expect(presses_of(UI_KEY_DOWN, 1000, 10 * FRAME_MS, marked) == 7,
      "a held arrow repeats after half a second");
    expect(presses_of(UI_KEY_OK, 1000, 30 * FRAME_MS, marked) == 1, "a held OK is one press");
    expect(presses_of(UI_KEY_POWER, 1000, 40 * FRAME_MS, marked) == 1,
      "a held Power is one press, also after two seconds");
    expect(presses_of(UI_KEY_DIGIT_1, 1000, 10 * FRAME_MS, marked) == 1, "a held digit is one press");
    expect(presses_of(UI_KEY_DOWN, 3000000000LL, 2 * FRAME_MS, marked) == 1,
      "a normal press after weeks of uptime");
  }
  static const int owner_hold[] = {64072, 64785, 64838, 64946, 65054, 65162, 65270, 65378, 65486,
    65594, 65702, 65810, 65918, 66026};
  static const int owner_taps[] = {82654, 82811, 82979};
  static const int paced_taps[] = {82654, 82654 + 713, 82654 + 2 * 713};
  expect(recorded_presses(UI_KEY_OK, owner_hold, 14, 2) == 1,
    "a held OK of the remote with a mic button is one press");
  expect(recorded_presses(UI_KEY_DOWN, owner_hold, 14, 2) == 13,
    "a held arrow of that remote scrolls from its second start");
  expect(recorded_presses(UI_KEY_OK, owner_taps, 3, 3) == 3, "three quick taps are three presses");
  expect(recorded_presses(UI_KEY_OK, paced_taps, 3, 3) == 3,
    "taps with the gap of a second start are all counted");
  struct infrared_hold hold = {0};
  expect(tap(&hold, UI_KEY_OK, 1000, 0), "a first tap");
  expect(tap(&hold, UI_KEY_OK, 1200, 0), "a quick second tap counts");
  expect(hold.held == 0, "and is not a held button");
  expect(tap(&hold, UI_KEY_BACK, 1250, 0), "another button counts at once");
  expect(!tap(&hold, UI_KEY_BACK, 1358, 1), "the first repeat signal does not");
  expect(hold.held == 1, "and is a held button");
  expect(tap(&hold, UI_KEY_BACK, 9000, 1), "a repeat signal much later is a press that was missed");
  expect(tap(&hold, UI_KEY_NONE, 9050, 1), "an unknown button is left to the caller");
  if (failures) return 1;
  printf("infrared hold: all passed\n");
  return 0;
}

static int presses_of(enum ui_key key, int64_t from_ms, int64_t held_ms, int marked) {
  struct infrared_hold hold = {0};
  int presses = 0;
  for (int64_t at = 0; at <= held_ms; at += FRAME_MS) {
    presses += tap(&hold, key, from_ms + at, marked && at > 0);
  }
  return presses;
}

static int recorded_presses(enum ui_key key, const int *at_ms, int count, int first_repeat) {
  struct infrared_hold hold = {0};
  int presses = 0;
  int next = 0;
  for (int64_t now = at_ms[0]; now < at_ms[count - 1] + 500; now++) {
    if (next < count && at_ms[next] == now) {
      presses += tap(&hold, key, now, next >= first_repeat);
      next++;
    }
    presses += infrared_hold_late_press(&hold, now) == key;
  }
  return presses;
}

static int tap(struct infrared_hold *hold, enum ui_key key, int64_t at_ms, int repeated) {
  const struct remote_signal signal = {.infrared = 1, .repeated = repeated, .at_ms = at_ms};
  return infrared_hold_accept(hold, key, &signal);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
