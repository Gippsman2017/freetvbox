#ifndef FREETVBOX_SLEEP_TIMER_H
#define FREETVBOX_SLEEP_TIMER_H

#include <stdint.h>

#define SLEEP_TIMER_WARNING_SECONDS 60

enum sleep_timer_phase {
  SLEEP_TIMER_OFF,
  SLEEP_TIMER_RUNNING,
  SLEEP_TIMER_WARNING,
  SLEEP_TIMER_DUE,
};

struct sleep_timer {
  int minutes;
  int64_t ends_at;
};

void sleep_timer_set(struct sleep_timer *timer, int minutes, int64_t now);
void sleep_timer_clear(struct sleep_timer *timer);
enum sleep_timer_phase sleep_timer_phase(const struct sleep_timer *timer, int64_t now);
int sleep_timer_seconds_left(const struct sleep_timer *timer, int64_t now);
int sleep_timer_minutes_left(const struct sleep_timer *timer, int64_t now);
int sleep_timer_choice(int minutes);

#endif
