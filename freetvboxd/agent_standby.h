#ifndef FREETVBOX_AGENT_STANDBY_H
#define FREETVBOX_AGENT_STANDBY_H

#include <stdint.h>

#define AGENT_STANDBY_SECONDS 60
#define AGENT_QUIET_SECONDS 600

struct agent_standby {
  int64_t ends_at;
  int tv_wanted;
};

struct agent_standby_facts {
  int64_t now;
  int64_t remote_pressed_at;
  int plays;
  int sleep_countdown;
  int allowed;
};

enum agent_standby_step {
  AGENT_STANDBY_NONE,
  AGENT_STANDBY_COUNTS,
  AGENT_STANDBY_DUE,
};

int agent_standby_ask(struct agent_standby *standby, const struct agent_standby_facts *facts,
  int tv_wanted);
enum agent_standby_step agent_standby_step(struct agent_standby *standby,
  const struct agent_standby_facts *facts);
int agent_standby_seconds_left(const struct agent_standby *standby, int64_t now);
int agent_standby_cancel(struct agent_standby *standby);

#endif
