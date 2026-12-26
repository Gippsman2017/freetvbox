#include <stdio.h>
#include "agent_standby.h"

static int failures;

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL agent standby: %s\n", what);
}

int main(void) {
  struct agent_standby standby = {0};
  struct agent_standby_facts facts = {.now = 10000, .remote_pressed_at = 9000,
    .allowed = 1};
  expect(agent_standby_ask(&standby, &facts, 1) == 0 && !standby.ends_at, "a quiet box, at once");
  facts.plays = 1;
  expect(agent_standby_ask(&standby, &facts, 0) == 60 && !standby.tv_wanted, "a picture plays");
  facts.now += 20;
  expect(agent_standby_ask(&standby, &facts, 1) == 40, "a second call restarts nothing");
  expect(agent_standby_step(&standby, &facts) == AGENT_STANDBY_COUNTS, "it counts");
  facts.now += 39;
  expect(agent_standby_step(&standby, &facts) == AGENT_STANDBY_COUNTS &&
    agent_standby_seconds_left(&standby, facts.now) == 1, "one second left");
  facts.now++;
  expect(agent_standby_step(&standby, &facts) == AGENT_STANDBY_DUE, "due after 60 seconds");
  expect(agent_standby_cancel(&standby) && !agent_standby_cancel(&standby), "a key stops it");
  expect(agent_standby_step(&standby, &facts) == AGENT_STANDBY_NONE, "and it stays stopped");
  facts.plays = 0;
  facts.remote_pressed_at = facts.now - 599;
  expect(agent_standby_ask(&standby, &facts, 1) == 60, "a key within 10 minutes");
  facts.sleep_countdown = 12;
  expect(agent_standby_ask(&standby, &facts, 1) == 12, "the sleep timer counts already");
  expect(agent_standby_step(&standby, &facts) == AGENT_STANDBY_NONE && !standby.ends_at,
    "one countdown at a time");
  facts.sleep_countdown = 0;
  expect(agent_standby_ask(&standby, &facts, 1) == 60, "a new countdown");
  facts.allowed = 0;
  facts.now += 60;
  expect(agent_standby_step(&standby, &facts) == AGENT_STANDBY_NONE && !standby.ends_at,
    "it stops when the switch goes off or the key is removed");
  facts.allowed = 1;
  facts.remote_pressed_at = facts.now - 600;
  expect(agent_standby_ask(&standby, &facts, 1) == 0, "10 quiet minutes");
  if (failures) return 1;
  printf("agent_standby_test: ok\n");
  return 0;
}
