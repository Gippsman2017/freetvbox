#include "sleep_timer.h"
#include "ui.h"

#define SECONDS_PER_MINUTE 60

void sleep_timer_set(struct sleep_timer *timer, int minutes, int64_t now) {
  const int chosen = sleep_timer_choice(minutes);
  timer->minutes = chosen;
  timer->ends_at = chosen ? now + (int64_t)chosen * SECONDS_PER_MINUTE : 0;
}

void sleep_timer_clear(struct sleep_timer *timer) {
  timer->minutes = 0;
  timer->ends_at = 0;
}

enum sleep_timer_phase sleep_timer_phase(const struct sleep_timer *timer, int64_t now) {
  if (!timer->minutes) return SLEEP_TIMER_OFF;
  const int64_t left = timer->ends_at - now;
  if (left <= 0) return SLEEP_TIMER_DUE;
  return left <= SLEEP_TIMER_WARNING_SECONDS ? SLEEP_TIMER_WARNING : SLEEP_TIMER_RUNNING;
}

int sleep_timer_seconds_left(const struct sleep_timer *timer, int64_t now) {
  if (!timer->minutes || timer->ends_at <= now) return 0;
  return (int)(timer->ends_at - now);
}

int sleep_timer_minutes_left(const struct sleep_timer *timer, int64_t now) {
  const int seconds = sleep_timer_seconds_left(timer, now);
  return (seconds + SECONDS_PER_MINUTE - 1) / SECONDS_PER_MINUTE;
}

int sleep_timer_choice(int minutes) {
  if (minutes <= 0) return 0;
  if (minutes >= UI_SLEEP_LONGEST_MINUTES) return UI_SLEEP_LONGEST_MINUTES;
  const int steps = (minutes + UI_SLEEP_STEP_MINUTES / 2) / UI_SLEEP_STEP_MINUTES;
  return (steps ? steps : 1) * UI_SLEEP_STEP_MINUTES;
}
