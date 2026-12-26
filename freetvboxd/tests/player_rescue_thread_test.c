#include <stdio.h>
#include "player_rescue_thread.c"

static int stopped;
static int recovers_in_save;
static int records_after_save;
static int scans_after_save;
static int saves;
static int box_restarts;
static int failures;

static void begin(int earlier_restarts);
static void restart_when_due(void);
static void expect(int condition, const char *what);

int main(void) {
  begin(0);
  restart_when_due();
  expect(box_restarts == 1 && saves == 1, "a stopped player restarts the box");
  begin(2);
  restart_when_due();
  expect(box_restarts == 1, "also for the third time in 24 hours");
  begin(0);
  recovers_in_save = 1;
  restart_when_due();
  expect(!box_restarts, "a player that comes back during the save does not");
  expect(shown.plan == PLAYER_RESCUE_NONE, "the message goes");
  expect(saves == 2 && !restarts.at[0], "and no restart is counted");
  begin(0);
  records_after_save = 1;
  restart_when_due();
  expect(!box_restarts && shown.plan == PLAYER_RESCUE_AFTER_RECORDING,
    "a recording that begins during the save stops the restart");
  begin(0);
  scans_after_save = 1;
  restart_when_due();
  expect(!box_restarts && shown.plan == PLAYER_RESCUE_AFTER_SCAN, "and so does a channel scan");
  if (failures) return 1;
  printf("player rescue thread: all passed\n");
  return 0;
}

static void begin(int earlier_restarts) {
  stopped = 1;
  recovers_in_save = 0;
  records_after_save = 0;
  scans_after_save = 0;
  saves = 0;
  box_restarts = 0;
  restart_started = 0;
  restarts_path = "restarts";
  restarts = (struct player_rescue_restarts){0};
  for (int i = 0; i < earlier_restarts; i++) restarts.at[i] = time(NULL) - 60;
}

static void restart_when_due(void) {
  const struct player_rescue_view none = {0};
  struct player_rescue_view now = look(&none);
  expect(now.plan == PLAYER_RESCUE_RESTART, "the plan is a restart");
  restart_by_itself(&now);
}

FILE *durable_file_open(const char *path, char *temporary, size_t size) {
  (void)path;
  snprintf(temporary, size, "temporary");
  return tmpfile();
}

int durable_file_commit(FILE *file, const char *temporary, const char *path) {
  (void)temporary;
  (void)path;
  saves++;
  if (recovers_in_save) stopped = 0;
  return fclose(file);
}

cJSON *tvh_get_json(const char *path) {
  (void)path;
  return cJSON_Parse(records_after_save && saves
    ? "{\"entries\":[{\"sched_status\":\"recording\",\"start\":1,\"stop\":4000000000}]}"
    : "{\"entries\":[]}");
}

int vendor_stopped_for_good(void) {
  return stopped;
}

int64_t vendor_call_running_ms(const char **name) {
  *name = "STOP";
  return 0;
}

int64_t monotonic_ms(void) {
  return 0;
}

int updates_restart_expected(void) {
  return 0;
}

int saved_clock_showable(void) {
  return 1;
}

void update_standby_keep_for_restart(void) {
}

int channel_scan_running(void) {
  return scans_after_save && saves;
}

int box_restart_past_a_scan(void) {
  box_restarts++;
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
