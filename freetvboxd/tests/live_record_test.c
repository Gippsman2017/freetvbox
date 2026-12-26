#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "live_record.h"

#define EVENING 1800000000

static int failures;

static void test_manual_conf_records_for_the_minutes_asked(void);
static void test_manual_title_names_channel_and_start(void);
static void test_manual_entry_is_found_on_its_channel(void);
static void test_manual_entry_skips_guide_and_other_entries(void);
static void test_by_time_entry_counts_only_while_it_records(void);
static void test_rule_follows_the_entry_link_first(void);
static void test_rule_matches_title_on_the_same_channel(void);
static void test_rule_skips_watchlist_and_other_rules(void);
static void test_rule_ignores_disabled_and_untitled(void);
static void test_stop_comes_before_the_rule_delete(void);
static void test_scheduled_entry_is_cancelled_not_stopped(void);
static void test_missing_parts_drop_their_step(void);
static void test_idle_tuner_is_free(void);
static void test_tvheadend_tuner_on_the_frequency_is_shared(void);
static void test_live_tuner_is_never_shared(void);
static void test_tuner_without_a_recording_gives_way(void);
static void test_start_check_needs_a_running_entry(void);
static void test_running_entry_is_read_fresh(void);
static void test_the_next_look_waits_for_a_booked_start(void);
static void test_skipped_entry_is_found_by_event(void);
static struct tvh_series_rule rule(const char *uuid, const char *name, const char *channel,
  int enabled);
static struct ui_tuner tuner(const char *state, uint32_t frequency_hz);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  setenv("TZ", "UTC", 1);
  tzset();
  test_manual_conf_records_for_the_minutes_asked();
  test_manual_title_names_channel_and_start();
  test_manual_entry_is_found_on_its_channel();
  test_manual_entry_skips_guide_and_other_entries();
  test_by_time_entry_counts_only_while_it_records();
  test_rule_follows_the_entry_link_first();
  test_rule_matches_title_on_the_same_channel();
  test_rule_skips_watchlist_and_other_rules();
  test_rule_ignores_disabled_and_untitled();
  test_stop_comes_before_the_rule_delete();
  test_scheduled_entry_is_cancelled_not_stopped();
  test_missing_parts_drop_their_step();
  test_idle_tuner_is_free();
  test_tvheadend_tuner_on_the_frequency_is_shared();
  test_live_tuner_is_never_shared();
  test_tuner_without_a_recording_gives_way();
  test_start_check_needs_a_running_entry();
  test_running_entry_is_read_fresh();
  test_the_next_look_waits_for_a_booked_start();
  test_skipped_entry_is_found_by_event();
  if (failures) {
    fprintf(stderr, "live_record_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("live_record_test: ok\n");
  return 0;
}

static void test_manual_conf_records_for_the_minutes_asked(void) {
  const struct live_record_manual manual = {"chan-10", "10 HD", "config-1", EVENING, 30, 0};
  cJSON *conf = live_record_manual_conf(&manual);
  const char *test = "manual conf";
  expect(!strcmp(cJSON_GetObjectItem(conf, "channel")->valuestring, "chan-10"), test, "channel");
  expect(cJSON_GetObjectItem(conf, "start")->valuedouble == EVENING, test, "starts now");
  expect(cJSON_GetObjectItem(conf, "stop")->valuedouble == EVENING + 1800, test,
    "stops after 30 minutes");
  expect(cJSON_GetObjectItem(conf, "start_extra")->valuedouble == 0, test, "no early start");
  expect(cJSON_GetObjectItem(conf, "stop_extra")->valuedouble == 0, test, "no late finish");
  const cJSON *title = cJSON_GetObjectItem(cJSON_GetObjectItem(conf, "title"), "eng");
  expect(cJSON_IsString(title) && !strcmp(title->valuestring, "10 HD 8:00am"), test, "title");
  expect(!strcmp(cJSON_GetObjectItem(conf, "config_name")->valuestring, "config-1"), test,
    "recording profile");
  expect(!strcmp(cJSON_GetObjectItem(conf, "comment")->valuestring, "freetvbox: live"), test,
    "live comment");
  cJSON_Delete(conf);
}

static void test_manual_title_names_channel_and_start(void) {
  char title[64];
  live_record_manual_title("SBS", EVENING + 12 * 3600 + 5 * 60, 0, title, sizeof title);
  expect(!strcmp(title, "SBS 8:05pm"), "manual title", "12-hour clock");
  live_record_manual_title("SBS", EVENING + 12 * 3600 + 5 * 60, 1, title, sizeof title);
  expect(!strcmp(title, "SBS 20:05"), "manual title", "24-hour clock");
  live_record_manual_title("SBS", EVENING - 8 * 3600, 0, title, sizeof title);
  expect(!strcmp(title, "SBS 12:00am"), "manual title", "midnight");
}

static void test_manual_entry_is_found_on_its_channel(void) {
  cJSON *grid = cJSON_Parse("{\"entries\":["
    "{\"uuid\":\"old\",\"channel\":\"chan-10\",\"comment\":\"freetvbox: live\","
    "\"sched_status\":\"scheduled\"},"
    "{\"uuid\":\"now\",\"channel\":\"chan-10\",\"comment\":\"freetvbox: live\","
    "\"sched_status\":\"recording\",\"broadcast\":0}]}");
  const cJSON *entry = live_record_manual_entry(grid, "chan-10");
  expect(entry && !strcmp(cJSON_GetObjectItem(entry, "uuid")->valuestring, "now"),
    "manual entry", "the running one wins");
  expect(live_record_manual_entry(grid, "chan-2") == NULL, "manual entry", "other channel");
  entry = live_record_manual_entry(grid, NULL);
  expect(entry && !strcmp(cJSON_GetObjectItem(entry, "uuid")->valuestring, "now"),
    "manual entry", "any channel");
  cJSON_Delete(grid);
}

static void test_manual_entry_skips_guide_and_other_entries(void) {
  cJSON *grid = cJSON_Parse("{\"entries\":["
    "{\"uuid\":\"guide\",\"channel\":\"chan-10\",\"comment\":\"freetvbox: live\","
    "\"broadcast\":9007,\"sched_status\":\"recording\"},"
    "{\"uuid\":\"web\",\"channel\":\"chan-10\",\"comment\":\"\",\"sched_status\":\"recording\"},"
    "{\"uuid\":\"off\",\"channel\":\"chan-10\",\"comment\":\"freetvbox: live\","
    "\"enabled\":false}]}");
  expect(live_record_manual_entry(grid, "chan-10") == NULL, "manual entry",
    "guide, untagged and disabled entries are not manual live recordings");
  cJSON_Delete(grid);
}

static void test_by_time_entry_counts_only_while_it_records(void) {
  cJSON *grid = cJSON_Parse("{\"entries\":["
    "{\"uuid\":\"later\",\"channel\":\"chan-10\",\"comment\":\"freetvbox: by time\","
    "\"sched_status\":\"scheduled\"},"
    "{\"uuid\":\"now\",\"channel\":\"chan-2\",\"comment\":\"freetvbox: by time\","
    "\"sched_status\":\"recording\"},"
    "{\"uuid\":\"live\",\"channel\":\"chan-7\",\"comment\":\"freetvbox: live\","
    "\"sched_status\":\"scheduled\"}]}");
  const char *test = "by time entry";
  expect(live_record_manual_entry(grid, "chan-10") == NULL, test, "a later one is not live");
  const cJSON *entry = live_record_manual_entry(grid, "chan-2");
  expect(entry && !strcmp(cJSON_GetObjectItem(entry, "uuid")->valuestring, "now"), test,
    "a running one is found on its channel");
  entry = live_record_manual_entry(grid, NULL);
  expect(entry && !strcmp(cJSON_GetObjectItem(entry, "uuid")->valuestring, "live"), test,
    "one made in Live TV comes first");
  cJSON_Delete(grid);
}

static void test_rule_follows_the_entry_link_first(void) {
  const struct tvh_series_rule rules[] = {
    rule("by-title", "Bluey", "chan-22", 1), rule("linked", "Bluey (new)", "chan-22", 0),
  };
  const struct live_record_target target = {"Bluey", "chan-22", "linked"};
  const struct tvh_series_rule *found = live_record_find_rule(rules, 2, &target);
  expect(found && !strcmp(found->uuid, "linked"), "rule lookup", "entry link wins");
}

static void test_rule_matches_title_on_the_same_channel(void) {
  const struct tvh_series_rule rules[] = {
    rule("other", "Bluey", "chan-2", 1), rule("here", "bluey", "chan-22", 1),
  };
  const struct live_record_target target = {"Bluey", "chan-22", ""};
  const struct tvh_series_rule *found = live_record_find_rule(rules, 2, &target);
  expect(found && !strcmp(found->uuid, "here"), "rule lookup", "same channel, any case");
  const struct live_record_target elsewhere = {"Bluey", "chan-9", ""};
  expect(live_record_find_rule(rules, 2, &elsewhere) == NULL, "rule lookup",
    "a rule on another channel does not count");
}

static void test_rule_skips_watchlist_and_other_rules(void) {
  struct tvh_series_rule rules[] = {
    rule("anywhere", "Bluey", "", 1), rule("watch", "Bluey", "chan-22", 1),
    rule("freetvarr", "Bluey", "chan-22", 1),
  };
  snprintf(rules[1].comment, sizeof rules[1].comment, "freetvbox watch channels hd");
  snprintf(rules[2].comment, sizeof rules[2].comment, "freetvarr");
  const struct live_record_target target = {"Bluey", "chan-22", ""};
  expect(live_record_find_rule(rules, 3, &target) == NULL, "rule lookup",
    "any-channel, Watchlist and other apps' rules are never matched by title");
  snprintf(rules[2].comment, sizeof rules[2].comment, "freetvbox keep 3");
  const struct tvh_series_rule *found = live_record_find_rule(rules, 3, &target);
  expect(found && !strcmp(found->uuid, "freetvarr"), "rule lookup",
    "a series rule with a keep count matches");
}

static void test_rule_ignores_disabled_and_untitled(void) {
  const struct tvh_series_rule rules[] = {rule("off", "Bluey", "chan-22", 0)};
  const struct live_record_target target = {"Bluey", "chan-22", ""};
  expect(live_record_find_rule(rules, 1, &target) == NULL, "rule lookup", "disabled rule");
  const struct live_record_target untitled = {"", "chan-22", ""};
  expect(live_record_find_rule(rules, 1, &untitled) == NULL, "rule lookup", "no title");
}

static void test_stop_comes_before_the_rule_delete(void) {
  struct live_record_step steps[LIVE_RECORD_STEP_LIMIT];
  const int count = live_record_stop_and_cancel_steps("entry", 1, "rule", steps);
  expect(count == 2, "stop and cancel", "two steps");
  expect(steps[0].kind == LIVE_RECORD_STOP && !strcmp(steps[0].uuid, "entry"),
    "stop and cancel", "stop the recording first");
  expect(steps[1].kind == LIVE_RECORD_DELETE_RULE && !strcmp(steps[1].uuid, "rule"),
    "stop and cancel", "then delete the rule");
}

static void test_scheduled_entry_is_cancelled_not_stopped(void) {
  struct live_record_step steps[LIVE_RECORD_STEP_LIMIT];
  const int count = live_record_stop_and_cancel_steps("entry", 0, "rule", steps);
  expect(count == 2 && steps[0].kind == LIVE_RECORD_DELETE_RULE &&
    steps[1].kind == LIVE_RECORD_CANCEL, "stop and cancel",
    "a show not yet recording is cancelled");
}

static void test_missing_parts_drop_their_step(void) {
  struct live_record_step steps[LIVE_RECORD_STEP_LIMIT];
  expect(live_record_stop_and_cancel_steps("", 1, "rule", steps) == 1 &&
    steps[0].kind == LIVE_RECORD_DELETE_RULE, "stop and cancel", "no entry, rule only");
  expect(live_record_stop_and_cancel_steps("entry", 1, "", steps) == 1 &&
    steps[0].kind == LIVE_RECORD_STOP, "stop and cancel", "no rule, stop only");
}

static void test_idle_tuner_is_free(void) {
  const struct ui_tuner tuners[] = {
    tuner("live", 177500000), tuner("streaming", 191625000), tuner("idle", 0),
    tuner("streaming", 219500000),
  };
  expect(live_record_tuner_free(tuners, NULL, 4, 226500000), "tuner check", "one idle tuner");
}

static void test_tvheadend_tuner_on_the_frequency_is_shared(void) {
  const struct ui_tuner tuners[] = {
    tuner("live", 177500000), tuner("streaming", 191625000), tuner("tuning", 219500000),
    tuner("streaming", 226500000),
  };
  expect(live_record_tuner_free(tuners, NULL, 4, 219500000), "tuner check",
    "a recording on the same frequency shares its tuner");
  expect(!live_record_tuner_free(tuners, NULL, 4, 205000000), "tuner check", "all four busy");
  expect(!live_record_tuner_free(tuners, NULL, 4, 0), "tuner check",
    "unknown frequency shares none");
}

static void test_live_tuner_is_never_shared(void) {
  const struct ui_tuner tuners[] = {
    tuner("live", 177500000), tuner("streaming", 191625000), tuner("closing", 205000000),
    tuner("streaming", 226500000),
  };
  expect(!live_record_tuner_free(tuners, NULL, 4, 177500000), "tuner check",
    "the watched channel needs a second tuner");
  expect(!live_record_tuner_free(tuners, NULL, 4, 205000000), "tuner check",
    "a closing tuner is not shared");
}

static void test_tuner_without_a_recording_gives_way(void) {
  const struct ui_tuner tuners[] = {
    tuner("live", 177500000), tuner("streaming", 191625000), tuner("streaming", 219500000),
    tuner("streaming", 226500000),
  };
  const int all_recording[] = {0, 1, 1, 1};
  const int guide_update_on_one[] = {0, 1, 0, 1};
  expect(!live_record_tuner_free(tuners, all_recording, 4, 205000000), "tuner check",
    "three recordings and live TV fill all four");
  expect(live_record_tuner_free(tuners, guide_update_on_one, 4, 205000000), "tuner check",
    "a guide update or stream gives way to a recording");
}

static void test_start_check_needs_a_running_entry(void) {
  cJSON *grid = cJSON_Parse("{\"entries\":["
    "{\"uuid\":\"running\",\"sched_status\":\"recording\"},"
    "{\"uuid\":\"waiting\",\"sched_status\":\"scheduled\"}]}");
  cJSON *failed = cJSON_Parse("{\"entries\":["
    "{\"uuid\":\"broken\",\"sched_status\":\"completedError\",\"status\":\"File missing\"},"
    "{\"uuid\":\"busy\",\"sched_status\":\"completedError\","
    "\"status\":\"No free adapter\"}]}");
  const char *test = "start check";
  expect(live_record_start_outcome(grid, failed, "running") == LIVE_RECORD_STARTED, test,
    "recording entry started");
  expect(live_record_start_outcome(grid, failed, "waiting") == LIVE_RECORD_NOT_STARTED, test,
    "scheduled entry did not start");
  expect(live_record_start_outcome(grid, failed, "broken") == LIVE_RECORD_NOT_STARTED, test,
    "failed entry did not start");
  expect(live_record_start_outcome(grid, failed, "busy") == LIVE_RECORD_NO_TUNER, test,
    "a tuner fault has its own outcome");
  expect(live_record_start_outcome(grid, failed, "gone") == LIVE_RECORD_GONE, test,
    "a stopped or deleted entry gives no warning");
  cJSON_Delete(failed);
  cJSON_Delete(grid);
}

static void test_the_next_look_waits_for_a_booked_start(void) {
  const char *test = "the next look waits for a booked start";
  cJSON *grid = cJSON_Parse("{\"entries\":["
    "{\"enabled\":true,\"start_real\":1040,\"sched_status\":\"scheduled\"},"
    "{\"enabled\":true,\"start_real\":1000,\"sched_status\":\"recording\"},"
    "{\"enabled\":false,\"start_real\":1010,\"sched_status\":\"scheduled\"}]}");
  expect(live_record_next_look(grid, 900, 60) == 60, test, "a start over a minute away");
  expect(live_record_next_look(grid, 1000, 60) == 42, test, "2 seconds after the start");
  expect(live_record_next_look(grid, 1040, 60) == 2, test, "again when it did not start yet");
  expect(live_record_next_look(grid, 1050, 60) == 2, test, "a start that is 10 seconds late");
  expect(live_record_next_look(grid, 1056, 60) == 60, test, "one that never starts");
  expect(live_record_next_look(NULL, 1000, 60) == 60, test, "no answer");
  cJSON_Delete(grid);
}

static void test_running_entry_is_read_fresh(void) {
  cJSON *grid = cJSON_Parse("{\"entries\":["
    "{\"uuid\":\"on\",\"sched_status\":\"recording\",\"start\":100,\"stop\":200},"
    "{\"uuid\":\"starting\",\"sched_status\":\"scheduled\",\"start\":100,\"stop\":200},"
    "{\"uuid\":\"later\",\"sched_status\":\"scheduled\",\"start\":300,\"stop\":400}]}");
  expect(live_record_entry_running(grid, "on", 150) == 1, "running", "recording");
  expect(live_record_entry_running(grid, "starting", 150) == 1, "running",
    "a just-started entry is stopped, not cancelled");
  expect(live_record_entry_running(grid, "later", 150) == 0, "running", "not yet started");
  expect(live_record_entry_running(grid, "gone", 150) == -1, "running", "missing");
  cJSON_Delete(grid);
}

static void test_skipped_entry_is_found_by_event(void) {
  const char *test = "skipped entry";
  cJSON *upcoming = cJSON_Parse("{\"entries\":["
    "{\"uuid\":\"aa\",\"broadcast\":7,\"enabled\":true},"
    "{\"uuid\":\"bb\",\"broadcast\":8,\"enabled\":false}]}");
  expect(!strcmp(live_record_skipped_entry(upcoming, 8), "bb"), test, "a skipped episode is found");
  expect(!live_record_skipped_entry(upcoming, 7)[0], test, "a set recording stays");
  expect(!live_record_skipped_entry(upcoming, 9)[0], test, "another event has none");
  expect(!live_record_skipped_entry(NULL, 8)[0], test, "no answer has none");
  cJSON_Delete(upcoming);
}

static struct tvh_series_rule rule(const char *uuid, const char *name, const char *channel,
  int enabled) {
  struct tvh_series_rule out = {.enabled = enabled};
  snprintf(out.uuid, sizeof out.uuid, "%s", uuid);
  snprintf(out.name, sizeof out.name, "%s", name);
  snprintf(out.channel, sizeof out.channel, "%s", channel);
  snprintf(out.comment, sizeof out.comment, "freetvbox");
  return out;
}

static struct ui_tuner tuner(const char *state, uint32_t frequency_hz) {
  struct ui_tuner out = {.frequency_hz = frequency_hz};
  snprintf(out.state, sizeof out.state, "%s", state);
  return out;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
}
