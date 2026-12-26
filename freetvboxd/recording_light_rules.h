#ifndef FREETVBOX_RECORDING_LIGHT_RULES_H
#define FREETVBOX_RECORDING_LIGHT_RULES_H

#define RECORDING_LIGHT_MOST_STEPS 2

enum recording_light {
  RECORDING_LIGHT_OFF,
  RECORDING_LIGHT_NET_ON,
  RECORDING_LIGHT_NET_OFF,
  RECORDING_LIGHT_IR,
  RECORDING_LIGHT_COUNT,
};

struct recording_light_view {
  enum recording_light light;
  int recording;
  int standing_by;
};

struct recording_light_step {
  enum recording_light light;
  int on;
};

int recording_light_steps(const struct recording_light_view *shown,
  const struct recording_light_view *wanted, struct recording_light_step *steps);
const char *recording_light_name(enum recording_light light);

#endif
