#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "parental_api.h"

#define CHANNEL_A "e2eea9dda2f8a7dbc983e4e82150f676"

static int failures;

static void test_full_patch(void);
static void test_loosening_patch(void);
static void test_hours_patch(void);
static void test_bad_bodies(void);
static void test_gate_lock_on(void);
static void test_gate_lock_off(void);
static void test_pin_is_wiped(void);
static void test_json_shape(void);
static void test_pin_error(void);
static void test_lock_request_bodies(void);
static void test_lock_request_gate(void);
static void test_lock_request_wipe(void);
static void test_old_pin_shares_tries(void);
static int read_lock(const char *body, int needs_new_pin, struct settings_lock_request *request);
static int read(const char *body, struct parental_patch *patch);
static int refused(const char *body);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_full_patch();
  test_loosening_patch();
  test_hours_patch();
  test_bad_bodies();
  test_gate_lock_on();
  test_gate_lock_off();
  test_pin_is_wiped();
  test_json_shape();
  test_pin_error();
  test_lock_request_bodies();
  test_lock_request_gate();
  test_lock_request_wipe();
  test_old_pin_shares_tries();
  if (failures) {
    fprintf(stderr, "parental_api_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("parental_api_test: ok\n");
  return 0;
}

static void test_full_patch(void) {
  const char *test = "full patch";
  struct parental_patch patch;
  const int failed = read("{\"pin\":\"4821\",\"rating_limit\":\"pg\",\"unrated_needs_pin\":true,"
    "\"channel\":{\"uuid\":\"" CHANNEL_A "\",\"blocked\":true}}", &patch);
  expect(!failed, test, "the patch is accepted");
  expect(patch.has_pin && !strcmp(patch.pin, "4821"), test, "the PIN is kept");
  expect(patch.has_limit && patch.limit == UI_LIMIT_PG, test, "pg is the PG limit");
  expect(patch.has_unrated && patch.unrated_needs_pin, test, "unrated needs the PIN");
  expect(patch.has_channel && patch.channel_blocked, test, "the channel is blocked");
  expect(!strcmp(patch.channel_uuid, CHANNEL_A), test, "the channel uuid is kept");
  expect(parental_patch_protects(&patch), test, "the patch adds protection");
}

static void test_loosening_patch(void) {
  const char *test = "loosening patch";
  struct parental_patch patch;
  expect(!read("{\"rating_limit\":\"none\"}", &patch), test, "no limit is accepted");
  expect(!parental_patch_protects(&patch), test, "no limit adds no protection");
  expect(!read("{\"unrated_needs_pin\":false}", &patch), test, "allow unrated is accepted");
  expect(!parental_patch_protects(&patch), test, "allow unrated adds no protection");
  expect(!read("{\"channel\":{\"uuid\":\"" CHANNEL_A "\",\"blocked\":false}}", &patch), test,
    "an unblock is accepted");
  expect(!parental_patch_protects(&patch), test, "an unblock adds no protection");
  expect(!read("{\"rating_limit\":\"m\"}", &patch) && parental_patch_protects(&patch), test,
    "an M limit adds protection");
  expect(!read("{\"rating_limit\":\"g\"}", &patch) && patch.limit == UI_LIMIT_G, test,
    "g is the G limit");
  expect(!read("{\"rating_limit\":\"ma15\"}", &patch) && patch.limit == UI_LIMIT_MA15, test,
    "ma15 is the MA15+ limit");
}

static void test_hours_patch(void) {
  const char *test = "hours patch";
  struct parental_patch patch;
  expect(!read("{\"pin_needed\":\"set_hours\",\"pin_until\":\"07:15\",\"unlock_minutes\":60}",
    &patch), test, "the hours are accepted");
  const struct ui_pin_hours merged = parental_patch_hours(&patch, (struct ui_pin_hours){0, 1260, 1230});
  expect(merged.limited && merged.from == 1260 && merged.until == 435, test,
    "a missing time stays as it is");
  expect(patch.has_unlock && patch.unlock_minutes == 60, test, "an hour of unlock");
  expect(!parental_patch_protects(&patch), test, "hours need no new PIN");
  expect(refused("{\"pin_from\":\"7:15\"}"), test, "one hour digit");
  expect(refused("{\"pin_from\":\"07:10\"}"), test, "a time between the steps");
  expect(refused("{\"pin_from\":\"24:00\"}"), test, "24:00");
  expect(refused("{\"pin_from\":435}"), test, "a number");
  expect(refused("{\"pin_needed\":\"never\"}"), test, "never");
  expect(refused("{\"unlock_minutes\":45}"), test, "45 minutes");
}

static void test_bad_bodies(void) {
  const char *test = "bad bodies";
  expect(refused(NULL), test, "no body");
  expect(refused("[]"), test, "not an object");
  expect(refused("{}"), test, "nothing to change");
  expect(refused("{\"pin\":\"1234\"}"), test, "a PIN alone");
  expect(refused("{\"rating_limit\":\"av15\"}"), test, "an unknown limit");
  expect(refused("{\"rating_limit\":2}"), test, "a number limit");
  expect(refused("{\"unrated_needs_pin\":1}"), test, "a number for unrated");
  expect(refused("{\"rating_limit\":\"g\",\"pin\":\"123\"}"), test, "a short PIN");
  expect(refused("{\"rating_limit\":\"g\",\"pin\":1234}"), test, "a number PIN");
  expect(refused("{\"rating_limit\":\"g\",\"locked\":true}"), test, "an unknown field");
  expect(refused("{\"channel\":{\"uuid\":\"not-hex\",\"blocked\":true}}"), test, "a bad uuid");
  expect(!refused("{\"channel\":{\"uuid\":\"stream-0123456789abcdef\",\"blocked\":true}}"), test,
    "your own stream");
  expect(refused("{\"channel\":{\"uuid\":\"\",\"blocked\":true}}"), test, "an empty uuid");
  expect(refused("{\"channel\":{\"uuid\":\"" CHANNEL_A CHANNEL_A "\",\"blocked\":true}}"), test,
    "a long uuid");
  expect(refused("{\"channel\":{\"uuid\":\"" CHANNEL_A "\"}}"), test, "no blocked flag");
  expect(refused("{\"channel\":\"" CHANNEL_A "\"}"), test, "a channel that is not an object");
}

static void test_gate_lock_on(void) {
  const char *test = "gate with the lock on";
  struct parental_patch patch;
  read("{\"rating_limit\":\"none\"}", &patch);
  expect(parental_patch_gate(&patch, 1) == PARENTAL_GATE_CHECK_PIN, test,
    "loosening needs the PIN");
  read("{\"rating_limit\":\"g\"}", &patch);
  expect(parental_patch_gate(&patch, 1) == PARENTAL_GATE_CHECK_PIN, test,
    "protecting needs the PIN");
}

static void test_gate_lock_off(void) {
  const char *test = "gate with the lock off";
  struct parental_patch patch;
  read("{\"rating_limit\":\"none\",\"unrated_needs_pin\":false}", &patch);
  expect(parental_patch_gate(&patch, 0) == PARENTAL_GATE_OPEN, test, "loosening is open");
  read("{\"rating_limit\":\"none\",\"channel\":{\"uuid\":\"" CHANNEL_A "\",\"blocked\":true}}",
    &patch);
  expect(parental_patch_gate(&patch, 0) == PARENTAL_GATE_NEEDS_LOCK, test,
    "a block needs a lock first");
  read("{\"pin\":\"4821\",\"unrated_needs_pin\":true}", &patch);
  expect(parental_patch_gate(&patch, 0) == PARENTAL_GATE_NEEDS_LOCK, test,
    "a PIN does not set a lock");
}

static void test_pin_is_wiped(void) {
  const char *test = "PIN wipe";
  struct parental_patch patch;
  read("{\"pin\":\"4821\",\"rating_limit\":\"g\"}", &patch);
  parental_patch_wipe(&patch);
  expect(!patch.has_pin && !patch.pin[0] && !patch.pin[1], test, "the PIN is cleared");
  const int failed = read("{\"pin\":\"4821\",\"rating_limit\":\"x\"}", &patch);
  expect(failed && !patch.has_pin && !patch.pin[0], test, "a refused patch keeps no PIN");
}

static void test_json_shape(void) {
  const char *test = "json shape";
  struct parental_state state = {1, 0, UI_LIMIT_PG, 0, 1, {CHANNEL_A}, {1, 360, 1230}, 15};
  char *text = parental_api_json(&state);
  cJSON *json = cJSON_Parse(text);
  free(text);
  expect(cJSON_IsTrue(cJSON_GetObjectItem(json, "lock_on")), test, "the lock is on");
  expect(cJSON_IsTrue(cJSON_GetObjectItem(json, "active")), test, "controls are active");
  expect(cJSON_GetObjectItem(json, "wait_seconds")->valueint == 0, test, "no wait");
  expect(!strcmp(cJSON_GetObjectItem(json, "rating_limit")->valuestring, "pg"), test,
    "the limit is pg");
  expect(cJSON_IsFalse(cJSON_GetObjectItem(json, "unrated_needs_pin")), test, "unrated allowed");
  expect(!strcmp(cJSON_GetObjectItem(json, "pin_needed")->valuestring, "set_hours") &&
    !strcmp(cJSON_GetObjectItem(json, "pin_from")->valuestring, "06:00") &&
    !strcmp(cJSON_GetObjectItem(json, "pin_until")->valuestring, "20:30") &&
    cJSON_GetObjectItem(json, "unlock_minutes")->valueint == 15, test, "the hours and duration");
  const cJSON *blocked = cJSON_GetObjectItem(json, "blocked_channels");
  expect(cJSON_GetArraySize(blocked) == 1, test, "one blocked channel");
  expect(!strcmp(cJSON_GetArrayItem(blocked, 0)->valuestring, CHANNEL_A), test,
    "the blocked uuid");
  cJSON_Delete(json);
  state.lock_on = 0;
  text = parental_api_json(&state);
  json = cJSON_Parse(text);
  free(text);
  expect(cJSON_IsFalse(cJSON_GetObjectItem(json, "active")), test, "no lock means not active");
  cJSON_Delete(json);
  struct parental_state empty = {1, 0, UI_LIMIT_NONE, 0, 0, {{0}}, {0}, 0};
  text = parental_api_json(&empty);
  json = cJSON_Parse(text);
  free(text);
  expect(cJSON_IsFalse(cJSON_GetObjectItem(json, "active")), test, "nothing set is not active");
  expect(!strcmp(cJSON_GetObjectItem(json, "rating_limit")->valuestring, "none"), test,
    "no limit is none");
  cJSON_Delete(json);
}

static void test_pin_error(void) {
  const char *test = "pin error";
  char *text = parental_api_pin_error("Wrong PIN", 60);
  cJSON *json = cJSON_Parse(text);
  free(text);
  expect(!strcmp(cJSON_GetObjectItem(json, "error")->valuestring, "Wrong PIN"), test,
    "the message");
  expect(cJSON_GetObjectItem(json, "wait_seconds")->valueint == 60, test, "the wait");
  cJSON_Delete(json);
}

static void test_lock_request_bodies(void) {
  const char *test = "lock request bodies";
  struct settings_lock_request request;
  expect(!read_lock("{\"pin\":\"4821\"}", 1, &request), test, "a new PIN alone is read");
  expect(request.has_pin && !strcmp(request.pin, "4821"), test, "the new PIN is kept");
  expect(!request.has_old_pin, test, "no old PIN");
  expect(!read_lock("{\"pin\":\"4821\",\"old_pin\":\"1234\"}", 1, &request), test,
    "a new and an old PIN are read");
  expect(request.has_old_pin && !strcmp(request.old_pin, "1234"), test, "the old PIN is kept");
  expect(!read_lock(NULL, 0, &request), test, "a turn-off with no body is read");
  expect(!request.has_old_pin, test, "a turn-off with no body has no old PIN");
  expect(!read_lock("{\"old_pin\":\"1234\"}", 0, &request) && request.has_old_pin, test,
    "a turn-off with the old PIN is read");
  expect(read_lock(NULL, 1, &request), test, "a new PIN is needed to set the lock");
  expect(read_lock("{\"old_pin\":\"1234\"}", 1, &request), test, "an old PIN alone is refused");
  expect(read_lock("{\"pin\":\"482\"}", 1, &request), test, "a short new PIN");
  expect(read_lock("{\"pin\":4821}", 1, &request), test, "a number new PIN");
  expect(read_lock("{\"pin\":\"4821\",\"old_pin\":\"12\"}", 1, &request), test,
    "a short old PIN");
  expect(read_lock("{\"old_pin\":1234}", 0, &request), test, "a number old PIN");
  expect(read_lock("[]", 0, &request), test, "not an object");
}

static void test_lock_request_gate(void) {
  const char *test = "lock request gate";
  struct settings_lock_request request;
  read_lock("{\"pin\":\"4821\"}", 1, &request);
  expect(settings_lock_request_gate(&request, 0) == SETTINGS_LOCK_GATE_OPEN, test,
    "the first PIN needs no old PIN");
  expect(settings_lock_request_gate(&request, 1) == SETTINGS_LOCK_GATE_NEEDS_OLD_PIN, test,
    "a new PIN with the lock on needs the old PIN");
  read_lock(NULL, 0, &request);
  expect(settings_lock_request_gate(&request, 1) == SETTINGS_LOCK_GATE_NEEDS_OLD_PIN, test,
    "turning the lock off needs the old PIN");
  read_lock("{\"old_pin\":\"1234\"}", 0, &request);
  expect(settings_lock_request_gate(&request, 1) == SETTINGS_LOCK_GATE_CHECK_OLD_PIN, test,
    "an old PIN is checked");
}

static void test_lock_request_wipe(void) {
  const char *test = "lock request wipe";
  struct settings_lock_request request;
  read_lock("{\"pin\":\"4821\",\"old_pin\":\"1234\"}", 1, &request);
  settings_lock_request_wipe(&request);
  expect(!request.has_pin && !request.pin[0], test, "the new PIN is cleared");
  expect(!request.has_old_pin && !request.old_pin[0], test, "the old PIN is cleared");
  read_lock("{\"pin\":\"4821\",\"old_pin\":\"12\"}", 1, &request);
  expect(!request.has_pin && !request.pin[0], test, "a refused request keeps no PIN");
}

static void test_old_pin_shares_tries(void) {
  const char *test = "old PIN tries";
  const char *lock_file = "/tmp/parental_api_test.lock";
  remove(lock_file);
  settings_lock_load(lock_file, 1000);
  settings_lock_set("4821");
  struct settings_lock_request request;
  read_lock("{\"old_pin\":\"1111\"}", 0, &request);
  int wait = 0;
  for (int i = 0; i < SETTINGS_LOCK_FREE_TRIES; i++) {
    expect(settings_lock_check(request.old_pin, 1000, &wait) == SETTINGS_LOCK_WRONG, test,
      "a wrong old PIN is wrong");
  }
  expect(wait == SETTINGS_LOCK_FIRST_WAIT_SECONDS, test, "the fifth wrong old PIN starts a wait");
  expect(settings_lock_check("4821", 1001, &wait) == SETTINGS_LOCK_WAIT, test,
    "the TV PIN prompt waits too");
  settings_lock_clear();
  remove(lock_file);
}

static int read_lock(const char *body, int needs_new_pin, struct settings_lock_request *request) {
  char problem[200] = "";
  const int failed = settings_lock_request_read(body, needs_new_pin, request, problem,
    sizeof problem);
  if (failed && !problem[0]) expect(0, "problem text", "a refusal names the problem");
  return failed;
}

static int read(const char *body, struct parental_patch *patch) {
  char problem[200] = "";
  const int failed = parental_patch_read(body, patch, problem, sizeof problem);
  if (failed && !problem[0]) expect(0, "problem text", "a refusal names the problem");
  return failed;
}

static int refused(const char *body) {
  struct parental_patch patch;
  return read(body, &patch);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
}
