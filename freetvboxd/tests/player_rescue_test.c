#include <stdio.h>
#include "player_rescue.h"

#define NOW 1798000000LL
#define MINUTE 60

static int failures;

static struct player_rescue_input stuck_box(void);
static void test_plans(void);
static void test_restarts_have_a_limit(void);
static void test_end_of_the_recordings(void);
static void expect_plan(const struct player_rescue_input *input, enum player_rescue_plan wanted,
  const char *what);
static void expect_recordings(const char *entries, struct player_rescue_recordings wanted,
  const char *what);
static void expect(int condition, const char *what);

int main(void) {
  test_plans();
  test_restarts_have_a_limit();
  test_end_of_the_recordings();
  if (failures) return 1;
  printf("player rescue: all passed\n");
  return 0;
}

static void test_plans(void) {
  struct player_rescue_input input = stuck_box();
  expect_plan(&input, PLAYER_RESCUE_RESTART, "a stuck player with nothing to record restarts");
  input.stopped_for_good = 0;
  expect_plan(&input, PLAYER_RESCUE_NONE, "a slow stop does not");
  input = stuck_box();
  input.recordings.running = 1;
  expect_plan(&input, PLAYER_RESCUE_AFTER_RECORDING, "a recording goes on to its end");
  input = stuck_box();
  input.recordings.planned = 1;
  expect_plan(&input, PLAYER_RESCUE_AFTER_RECORDING, "a recording that starts soon goes first");
  input = stuck_box();
  input.tvheadend_answered = 0;
  expect_plan(&input, PLAYER_RESCUE_AFTER_CHECK, "no answer about recordings means wait");
  input = stuck_box();
  input.scanning = 1;
  expect_plan(&input, PLAYER_RESCUE_AFTER_SCAN, "a channel scan goes on to its end");
  input = stuck_box();
  input.updating = 1;
  expect_plan(&input, PLAYER_RESCUE_AFTER_UPDATE, "an update goes to its end first");
}

static void test_restarts_have_a_limit(void) {
  struct player_rescue_input input = stuck_box();
  struct player_rescue_restarts restarts = {0};
  for (int i = 0; i < PLAYER_RESCUE_LIMIT; i++) {
    input.recent_restarts = player_rescue_recent(&restarts, NOW + i * MINUTE);
    expect_plan(&input, PLAYER_RESCUE_RESTART, "the first three restarts go on");
    player_rescue_note(&restarts, NOW + i * MINUTE);
  }
  input.recent_restarts = player_rescue_recent(&restarts, NOW + 3 * MINUTE);
  expect_plan(&input, PLAYER_RESCUE_BY_HAND, "the fourth in a day needs a person");
  input.recordings.running = 1;
  expect_plan(&input, PLAYER_RESCUE_AFTER_RECORDING, "a recording is named before the limit");
  input = stuck_box();
  input.recent_restarts = player_rescue_recent(&restarts, NOW + PLAYER_RESCUE_LIMIT_SECONDS);
  expect_plan(&input, PLAYER_RESCUE_RESTART, "a day after the first one there is room again");
  expect(!player_rescue_recent(&restarts, NOW - 3 * PLAYER_RESCUE_LIMIT_SECONDS),
    "times of a clock that was far ahead do not count");
  expect(player_rescue_recent(&restarts, NOW - 90 * MINUTE) == PLAYER_RESCUE_LIMIT,
    "a clock that went back does not give more restarts");
  input = stuck_box();
  input.restarts_not_saved = 1;
  expect_plan(&input, PLAYER_RESCUE_BY_HAND, "a count that is not saved cannot hold the limit");
}

static void test_end_of_the_recordings(void) {
  expect_recordings("", (struct player_rescue_recordings){0}, "no recording");
  expect_recordings("{\"sched_status\":\"recording\",\"start\":1797999000,\"stop\":1798003000,"
    "\"stop_real\":1798003600}", (struct player_rescue_recordings){1, 0, NOW + 3600},
    "the end has the extra time in it");
  expect_recordings("{\"sched_status\":\"recording\",\"stop\":1798003600},"
    "{\"sched_status\":\"recordingError\",\"stop\":1798000900}",
    (struct player_rescue_recordings){2, 0, NOW + 3600}, "the last of two ends");
  expect_recordings("{\"sched_status\":\"scheduled\",\"start\":1798007300,\"stop\":1798010000},"
    "{\"sched_status\":\"scheduled\",\"start\":1798003700,\"stop\":1798007200},"
    "{\"sched_status\":\"recording\",\"stop\":1798003600},"
    "{\"sched_status\":\"scheduled\",\"start\":1798010300,\"stop\":1798020000}",
    (struct player_rescue_recordings){1, 2, NOW + 10000},
    "recordings that follow within 5 minutes count, one after 5 minutes does not");
  expect_recordings("{\"sched_status\":\"scheduled\",\"start\":1798000400,"
    "\"start_real\":1798000299,\"stop\":1798003600}",
    (struct player_rescue_recordings){0, 1, NOW + 3600}, "a recording starts in 5 minutes");
  expect_recordings("{\"sched_status\":\"scheduled\",\"start\":1798000300,\"stop\":1798003600}",
    (struct player_rescue_recordings){0}, "a later one leaves time for a restart");
  expect_recordings("{\"sched_status\":\"scheduled\",\"enabled\":false,\"start\":1798000100,"
    "\"stop\":1798003600}", (struct player_rescue_recordings){0}, "one that is off does not count");
  expect_recordings("{\"sched_status\":\"scheduled\",\"start\":1797990000,\"stop\":1797999999}",
    (struct player_rescue_recordings){0}, "one that is over does not count");
  expect_recordings("{\"sched_status\":\"recording\",\"stop\":1797999000}",
    (struct player_rescue_recordings){1, 0, NOW - 1000}, "one that runs late still runs");
}

static struct player_rescue_input stuck_box(void) {
  return (struct player_rescue_input){.stopped_for_good = 1, .tvheadend_answered = 1};
}

static void expect_plan(const struct player_rescue_input *input, enum player_rescue_plan wanted,
  const char *what) {
  expect(player_rescue_decide(input) == wanted, what);
}

static void expect_recordings(const char *entries, struct player_rescue_recordings wanted,
  const char *what) {
  char text[1024];
  snprintf(text, sizeof text, "{\"entries\":[%s]}", entries);
  cJSON *upcoming = cJSON_Parse(text);
  struct player_rescue_recordings found;
  player_rescue_read_upcoming(upcoming, NOW, &found);
  expect(upcoming && found.running == wanted.running && found.planned == wanted.planned &&
    found.ends_at == wanted.ends_at, what);
  cJSON_Delete(upcoming);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
