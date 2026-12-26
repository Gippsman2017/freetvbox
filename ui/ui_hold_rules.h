#ifndef FREETVBOX_UI_HOLD_RULES_H
#define FREETVBOX_UI_HOLD_RULES_H

#define HOLD_RUN_AFTER_MS 180
#define HOLD_LIMIT_MS 30000
#define HOLD_QUIET_LIMIT_MS 1000

struct hold {
  int direction;
  int down_ms;
  int quiet_ms;
};

int hold_press(struct hold *hold, int direction, int sends_release);
void hold_release(struct hold *hold, int direction);
void hold_end(struct hold *hold);
int hold_run_ms(struct hold *hold, int elapsed_ms);

#endif
