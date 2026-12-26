#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "guide.h"
#include "next_airing.h"
#include "tvh.h"

#define ID "0123456789abcdef0123456789abcdef"
#define EVENT(id, start, channel, uri) "{\"eventId\":" #id ",\"start\":" #start \
  ",\"stop\":4000009999,\"channelName\":\"" channel "\",\"channelUuid\":\"" channel "\"," \
  "\"episodeUri\":\"" uri "\"}"
#define ABC_EVENT(subtitle) "{\"eventId\":9,\"start\":4000000100,\"title\":\"A\"," \
  "\"subtitle\":\"" subtitle "\",\"episodeUri\":\"crid://ZW1S00\"}"
#define GRID(entries) "{\"entries\":[" entries "]}"
#define FINISHED GRID("{\"uuid\":\"" ID "\",\"disp_title\":\"Who? (New)\",\"channel\":\"hd\"," \
  "\"uri\":\"crid://crid://ten/7\"}")
#define LATER EVENT(5, 4000000100, "sd", "crid://ten/7") "," EVENT(6, 4000000100, "hd", "crid://ten/7") \
  "," EVENT(4, 4000000050, "hd", "crid://ten/8") "," EVENT(7, 4000000900, "hd", "crid://ten/7") \
  "," EVENT(3, 1000, "hd", "crid://ten/7")

static int failures;
static const char *finished = FINISHED;
static const char *events = GRID(LATER);
static const char *upcoming = GRID("");
static uint32_t recorded;

static void test_route(void);
static void test_search_path(void);
static void test_find(void);
static void test_record(void);
static void test_answers(void);
static int run(const char *method, const char *wanted);
static void expect(int condition, const char *what);

int main(void) {
  test_route();
  test_search_path();
  test_find();
  test_record();
  test_answers();
  if (failures) return 1;
  printf("next_airing_test: ok\n");
  return 0;
}

static void test_route(void) {
  char uuid[NEXT_AIRING_UUID];
  expect(next_airing_route("/recordings/" ID "/next-airing HTTP/1.1", uuid) && !strcmp(uuid, ID),
    "the route names a recording");
  expect(!next_airing_route("/recordings/deleted/" ID " HTTP/1.1", uuid), "not Deleted");
  expect(!next_airing_route("/recordings/" ID "/next-airings HTTP/1.1", uuid), "not a longer name");
  expect(!next_airing_route("/recordings/abc/next-airing HTTP/1.1", uuid), "not a short id");
}

static void test_search_path(void) {
  char path[2048];
  next_airing_events_path("Who? (New)", 12, path, sizeof path);
  expect(strstr(path, "title=Who%5C%3F%20%5C%28New%5C%29") != NULL, "the title is plain text");
  expect(strstr(path, "%3A12%2C") != NULL, "only later programmes");
}

static void test_find(void) {
  struct next_airing airing;
  expect(next_airing_find(ID, &airing) == NEXT_AIRING_FOUND, "an airing is found");
  expect(airing.event_id == 6 && airing.start == 4000000100LL, "the first one, on the same channel");
  expect(!airing.scheduled, "nothing records it yet");
  upcoming = GRID("{\"uri\":\"crid://ten/7\",\"start\":4000000100,\"enabled\":false}");
  next_airing_find(ID, &airing);
  expect(!airing.scheduled, "a skipped episode does not count");
  upcoming = GRID("{\"uri\":\"crid://ten/7\",\"start\":4000000100,\"enabled\":true}");
  next_airing_find(ID, &airing);
  expect(airing.scheduled, "a series that records it counts, on either channel");
  upcoming = GRID("");
}

static void test_record(void) {
  struct next_airing airing;
  next_airing_find(ID, &airing);
  expect(!recorded, "a search records nothing");
  next_airing_record(ID, &airing);
  expect(recorded == 6, "Record uses the manual path");
  recorded = 0;
  upcoming = GRID("{\"uri\":\"crid://ten/7\",\"start\":4000000100,\"enabled\":true}");
  expect(next_airing_record(ID, &airing) == NEXT_AIRING_FOUND && !recorded, "never twice");
  upcoming = GRID("");
}

static void test_answers(void) {
  recorded = 0;
  expect(run("GET", "\"event_id\":6,") == 200 && !recorded, "GET");
  expect(run("POST", "\"requested\":true") == 200 && recorded == 6, "POST");
  expect(run("DELETE", "error") == 404, "no other method");
  events = GRID(EVENT(9, 4000000100, "hd", "crid://ten/8"));
  expect(run("GET", "No later airing in the guide") == 404, "no later airing");
  finished = GRID("{\"uuid\":\"" ID "\",\"disp_title\":\"A\",\"uri\":\"crid://seven.net.au/\"}");
  events = GRID(EVENT(9, 4000000100, "hd", "crid://seven.net.au/"));
  expect(run("GET", "No later airing in the guide") == 404, "an empty id matches nothing");
  finished = GRID("{\"uuid\":\"" ID "\",\"disp_title\":\"A\",\"disp_subtitle\":\"One\"," \
    "\"uri\":\"crid://ZW1S00\"}");
  events = GRID(ABC_EVENT("Two"));
  expect(run("GET", "No later airing in the guide") == 404, "another episode with its id does not");
  events = GRID(ABC_EVENT("One"));
  expect(run("GET", "\"event_id\":9,") == 200, "an ABC id matches");
  events = NULL;
  expect(run("GET", "No response") == 503, "no guide answer");
  finished = GRID("");
  expect(run("GET", "No recording with that id") == 404, "no recording");
  finished = NULL;
  expect(run("GET", "No response") == 503, "no recorder answer");
}

static int run(const char *method, const char *wanted) {
  char *json = NULL;
  const int status = next_airing_run(method, ID, &json);
  const int matches = json && strstr(json, wanted);
  free(json);
  return matches ? status : -status;
}

cJSON *tvh_get_json(const char *path) {
  const char *body = strstr(path, "grid_finished") ? finished
    : strstr(path, "grid_upcoming") ? upcoming : events;
  return body ? cJSON_Parse(body) : NULL;
}

const char *tvh_string(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

void guide_request(enum ui_guide_action action, uint32_t event_id) {
  recorded = action == UI_GUIDE_RECORD ? event_id : 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL next_airing_test: %s\n", what);
}
