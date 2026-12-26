#include "ui_hold_rules.h"

int hold_press(struct hold *hold, int direction, int sends_release) {
  if (direction && direction == hold->direction) {
    hold->quiet_ms = 0;
    return 0;
  }
  hold->direction = sends_release ? direction : 0;
  hold->down_ms = 0;
  hold->quiet_ms = 0;
  return direction;
}

void hold_release(struct hold *hold, int direction) {
  if (direction == hold->direction) hold_end(hold);
}

void hold_end(struct hold *hold) {
  hold->direction = 0;
  hold->down_ms = 0;
  hold->quiet_ms = 0;
}

int hold_run_ms(struct hold *hold, int elapsed_ms) {
  const int direction = hold->direction;
  if (!direction) return 0;
  const int from = hold->down_ms > HOLD_RUN_AFTER_MS ? hold->down_ms : HOLD_RUN_AFTER_MS;
  hold->down_ms += elapsed_ms;
  hold->quiet_ms += elapsed_ms;
  const int to = hold->down_ms < HOLD_LIMIT_MS ? hold->down_ms : HOLD_LIMIT_MS;
  if (hold->down_ms >= HOLD_LIMIT_MS || hold->quiet_ms > HOLD_QUIET_LIMIT_MS) hold_end(hold);
  return to > from ? direction * (to - from) : 0;
}
