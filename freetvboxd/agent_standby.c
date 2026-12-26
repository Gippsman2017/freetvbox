#include "agent_standby.h"

int agent_standby_ask(struct agent_standby *standby, const struct agent_standby_facts *facts,
  int tv_wanted) {
  if (facts->sleep_countdown > 0) return facts->sleep_countdown;
  if (standby->ends_at) return agent_standby_seconds_left(standby, facts->now);
  const int in_use = facts->plays ||
    facts->now - facts->remote_pressed_at < AGENT_QUIET_SECONDS;
  if (!in_use) return 0;
  *standby = (struct agent_standby){facts->now + AGENT_STANDBY_SECONDS, tv_wanted};
  return AGENT_STANDBY_SECONDS;
}

enum agent_standby_step agent_standby_step(struct agent_standby *standby,
  const struct agent_standby_facts *facts) {
  if (!standby->ends_at) return AGENT_STANDBY_NONE;
  if (!facts->allowed || facts->sleep_countdown > 0) {
    agent_standby_cancel(standby);
    return AGENT_STANDBY_NONE;
  }
  return facts->now < standby->ends_at ? AGENT_STANDBY_COUNTS : AGENT_STANDBY_DUE;
}

int agent_standby_seconds_left(const struct agent_standby *standby, int64_t now) {
  return standby->ends_at > now ? (int)(standby->ends_at - now) : 0;
}

int agent_standby_cancel(struct agent_standby *standby) {
  const int waited = standby->ends_at != 0;
  *standby = (struct agent_standby){0};
  return waited;
}
