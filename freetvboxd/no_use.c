#include "no_use.h"

#define SECONDS_PER_MINUTE 60
#define NOT_HELD -1

static const int choices[] = NO_USE_CHOICES;
#define CHOICE_COUNT (int)(sizeof choices / sizeof choices[0])

static int64_t counted_until(const struct no_use *clock, int64_t now);

void no_use_start(struct no_use *clock, int minutes, int64_t now) {
  clock->minutes = no_use_choice(minutes);
  clock->last_use = now;
  clock->held_since = NOT_HELD;
}

void no_use_note(struct no_use *clock, int64_t now) {
  clock->last_use = now;
  if (clock->held_since != NOT_HELD) clock->held_since = now;
}

void no_use_hold(struct no_use *clock, int held, int64_t now) {
  const int holding = clock->held_since != NOT_HELD;
  if (held && !holding) clock->held_since = now;
  if (held || !holding) return;
  clock->last_use += now - clock->held_since;
  clock->held_since = NOT_HELD;
}

enum no_use_phase no_use_phase(const struct no_use *clock, int64_t now) {
  if (!clock->minutes) return NO_USE_OFF;
  const int left = no_use_seconds_left(clock, now);
  if (left <= 0) return NO_USE_DUE;
  return left <= NO_USE_WARNING_SECONDS ? NO_USE_WARNING : NO_USE_RUNNING;
}

int no_use_seconds_left(const struct no_use *clock, int64_t now) {
  if (!clock->minutes) return 0;
  const int64_t ends_at = clock->last_use + (int64_t)clock->minutes * SECONDS_PER_MINUTE;
  const int64_t left = ends_at - counted_until(clock, now);
  return left > 0 ? (int)left : 0;
}

int no_use_choice(int minutes) {
  for (int i = 0; i < CHOICE_COUNT; i++) {
    if (choices[i] == minutes) return minutes;
  }
  return minutes <= 0 ? 0 : NO_USE_DEFAULT_MINUTES;
}

static int64_t counted_until(const struct no_use *clock, int64_t now) {
  return clock->held_since == NOT_HELD ? now : clock->held_since;
}
