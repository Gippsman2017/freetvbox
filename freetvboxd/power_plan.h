#ifndef FREETVBOX_POWER_PLAN_H
#define FREETVBOX_POWER_PLAN_H

#include <stdint.h>

#define POWER_START_MS 10000

enum power_wanted {
  POWER_WANTED_ON,
  POWER_WANTED_STANDBY,
};

enum power_step {
  POWER_STAY,
  POWER_WAKE,
  POWER_GO_TO_STANDBY,
};

struct power_plan {
  enum power_step step;
  int switch_tv;
};

struct power_request {
  enum power_wanted wanted;
  int tv_wanted;
};

struct power_plan power_plan_for(int standing_by, const struct power_request *request,
  int tv_control);
int power_key_counts(int standing_by, int64_t since_start_ms);
const char *power_state_name(int standing_by);

#endif
