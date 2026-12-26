#include "power_plan.h"

static enum power_step step_for(int standing_by, enum power_wanted wanted);

struct power_plan power_plan_for(int standing_by, const struct power_request *request,
  int tv_control) {
  const enum power_step step = step_for(standing_by, request->wanted);
  const struct power_plan plan = {step, step != POWER_STAY && request->tv_wanted && tv_control};
  return plan;
}

const char *power_state_name(int standing_by) {
  return standing_by ? "standby" : "on";
}

static enum power_step step_for(int standing_by, enum power_wanted wanted) {
  if (wanted == POWER_WANTED_ON) return standing_by ? POWER_WAKE : POWER_STAY;
  return standing_by ? POWER_STAY : POWER_GO_TO_STANDBY;
}
