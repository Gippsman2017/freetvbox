#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>

static int fake_statvfs(struct statvfs *disk);

#define statvfs(path, disk) fake_statvfs(disk)
#include "record_by_time_api.c"
#undef statvfs

#define CHANNEL "11111111111111111111111111111111"
#define HIDDEN "22222222222222222222222222222222"
#define RADIO "33333333333333333333333333333333"
#define MISSING "44444444444444444444444444444444"
#define SKIPPED "55555555555555555555555555555555"
#define CONFIG "66666666666666666666666666666666"
#define LARGE_BODY 8192

static int failures;
static int recorder_down;
static int create_fails;
static int clash_loaded;
static int clash_skips;
static double free_gb;
static int posts;
static int reads;
static int refreshes;
static int notes;
static cJSON *upcoming;

static void test_records(void);
static void test_clash_changed(void);
static void test_already_scheduled(void);
static void test_channels_left_out(void);
static void test_equal_times(void);
static void test_unreadable_bodies(void);
static void test_long_name(void);
static void test_recorder_not_ready(void);
static void test_full_disk(void);
static void test_check(void);
static void reset(void);
static void body_for(const char *channel, const char *start, const char *end, const char *extra,
  char *out, size_t size);
static void body_from(int64_t start, int minutes, char *out, size_t size);
static void expect_answer(struct record_by_time_answer answer, int status, const char *text,
  const char *what);
static void expect(int condition, const char *what);
static cJSON *decoded_conf(const char *form);
static cJSON *grid_with(const char *entry);

int main(void) {
  setenv("TZ", "AEST-10AEDT,M10.1.0,M4.1.0/3", 1);
  tzset();
  test_records();
  test_clash_changed();
  test_already_scheduled();
  test_channels_left_out();
  test_equal_times();
  test_unreadable_bodies();
  test_long_name();
  test_recorder_not_ready();
  test_full_disk();
  test_check();
  cJSON_Delete(upcoming);
  if (failures) return 1;
  printf("record_by_time_api_test: all passed\n");
  return 0;
}

static void test_records(void) {
  char body[512];
  reset();
  body_for(CHANNEL, "20:30", "22:00", ",\"name\":\"Carols & \\\"more\\\"\"", body, sizeof body);
  expect_answer(record_by_time_create(body), 200, "Recording scheduled", "record: scheduled");
  expect(posts == 1 && refreshes == 1, "record: one entry, then the list is read again");
  expect(notes == 1, "record: the next clash check knows the entry at once");
  const cJSON *entry = cJSON_GetArrayItem(cJSON_GetObjectItem(upcoming, "entries"), 0);
  const cJSON *title = cJSON_GetObjectItem(cJSON_GetObjectItem(entry, "title"), "eng");
  expect(!strcmp(tvh_string(entry, "channel"), CHANNEL), "record: the channel");
  expect(cJSON_IsString(title) && !strcmp(title->valuestring, "Carols & \"more\""),
    "record: the name survives the form");
  expect(tvh_number(entry, "stop") - tvh_number(entry, "start") == 90 * 60, "record: 90 minutes");
  expect(!strcmp(tvh_string(entry, "config_name"), CONFIG), "record: the default profile");
  expect(tvh_number(entry, "age_rating") == 15, "record: the highest rating in that time");
  expect(record_by_time_is(tvh_string(entry, "comment")), "record: marked as by time");
}

static void test_clash_changed(void) {
  char body[512];
  reset();
  clash_skips = 1;
  body_for(CHANNEL, "20:30", "22:00", "", body, sizeof body);
  expect_answer(record_by_time_create(body), 409, "The clash has changed", "clash: not agreed");
  body_for(CHANNEL, "20:30", "22:00", ",\"skips\":[\"" MISSING "\"]", body, sizeof body);
  expect_answer(record_by_time_create(body), 409, "The clash has changed", "clash: another skip");
  expect(!posts, "clash: nothing is scheduled");
  body_for(CHANNEL, "20:30", "22:00", ",\"skips\":[\"" SKIPPED "\"]", body, sizeof body);
  expect_answer(record_by_time_create(body), 200, "Recording scheduled", "clash: agreed");
  reset();
  clash_loaded = 0;
  body_for(CHANNEL, "20:30", "22:00", "", body, sizeof body);
  expect_answer(record_by_time_create(body), 503, "not ready", "clash: not known yet");
  expect(!posts, "clash: nothing is scheduled before it is known");
}

static void test_already_scheduled(void) {
  char body[512];
  reset();
  body_for(CHANNEL, "20:30", "22:00", "", body, sizeof body);
  expect_answer(record_by_time_create(body), 200, "9HD Sydney 8:30pm", "twice: the first");
  expect_answer(record_by_time_create(body), 409, "already scheduled", "twice: the second");
  expect(posts == 1, "twice: one entry");
  body_for(CHANNEL, "20:30", "22:15", "", body, sizeof body);
  expect_answer(record_by_time_create(body), 200, "Recording scheduled", "twice: another end");
}

static void test_channels_left_out(void) {
  char body[512];
  reset();
  body_for(HIDDEN, "20:30", "22:00", "", body, sizeof body);
  expect_answer(record_by_time_create(body), 409, "hidden", "channel: hidden");
  body_for(RADIO, "20:30", "22:00", "", body, sizeof body);
  expect_answer(record_by_time_create(body), 409, "Radio", "channel: radio");
  body_for(MISSING, "20:30", "22:00", "", body, sizeof body);
  expect_answer(record_by_time_create(body), 404, "no longer", "channel: gone");
  expect(!posts, "channel: nothing is scheduled");
  struct record_by_time_answer options = record_by_time_options();
  expect(options.json && strstr(options.json, CHANNEL) && !strstr(options.json, HIDDEN) &&
    !strstr(options.json, RADIO), "channel: the list has only the ones that can record");
  free(options.json);
}

static void test_equal_times(void) {
  char body[512];
  reset();
  body_for(CHANNEL, "20:30", "20:30", "", body, sizeof body);
  expect_answer(record_by_time_check(body), 200, "\"state\":\"too_long\"", "equal times: checked");
  expect_answer(record_by_time_create(body), 409, "within 12 hours", "equal times: refused");
  expect(!posts, "equal times: nothing is scheduled");
}

static void test_unreadable_bodies(void) {
  static const char *const bodies[] = {
    NULL, "", "{", "not json", "[]", "null", "{\"channel\":5}", "{\"channel\":\"" CHANNEL "\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-02-30\",\"start\":\"20:30\",\"end\":\"21:00\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-12-30\",\"start\":\"24:00\",\"end\":\"21:00\"}",
  };
  reset();
  for (size_t i = 0; i < sizeof bodies / sizeof bodies[0]; i++) {
    expect_answer(record_by_time_create(bodies[i]), 400, "Send", "unreadable: create");
    expect_answer(record_by_time_check(bodies[i]), 400, "Send", "unreadable: check");
  }
  char *nested = malloc(LARGE_BODY + 1);
  memset(nested, '[', LARGE_BODY);
  nested[LARGE_BODY] = 0;
  expect_answer(record_by_time_create(nested), 400, "Send", "unreadable: deep nesting");
  free(nested);
  expect(!reads && !posts, "unreadable: the recorder is not asked");
}

static void test_long_name(void) {
  char *name = malloc(LARGE_BODY);
  char *body = malloc(LARGE_BODY * 2);
  const int used = snprintf(name, LARGE_BODY, ",\"name\":\"");
  memset(name + used, 'x', LARGE_BODY - 600);
  snprintf(name + used + LARGE_BODY - 600, 8, "\"");
  reset();
  body_for(CHANNEL, "20:30", "22:00", name, body, LARGE_BODY * 2);
  expect_answer(record_by_time_create(body), 200, "xxx", "long name: scheduled");
  const cJSON *entry = cJSON_GetArrayItem(cJSON_GetObjectItem(upcoming, "entries"), 0);
  const cJSON *title = cJSON_GetObjectItem(cJSON_GetObjectItem(entry, "title"), "eng");
  expect(cJSON_IsString(title) &&
    strlen(title->valuestring) == RECORD_BY_TIME_NAME_SIZE - 1, "long name: cut");
  free(body);
  free(name);
}

static void test_recorder_not_ready(void) {
  char body[512];
  reset();
  body_for(CHANNEL, "20:30", "22:00", "", body, sizeof body);
  recorder_down = 1;
  expect_answer(record_by_time_create(body), 503, "not ready", "recorder: no answer");
  expect_answer(record_by_time_options(), 503, "not ready", "recorder: no channel list");
  recorder_down = 0;
  create_fails = 1;
  expect_answer(record_by_time_create(body), 503, "could not be scheduled", "recorder: refuses");
  expect(!refreshes && !notes, "recorder: the list stays as it is");
}

static void test_full_disk(void) {
  char body[512];
  reset();
  free_gb = 3;
  body_from((int64_t)time(NULL) - 600, 60, body, sizeof body);
  expect_answer(record_by_time_create(body), 409, "disk is full", "full disk: not from now");
  body_for(CHANNEL, "20:30", "22:00", "", body, sizeof body);
  expect_answer(record_by_time_create(body), 200, "Recording scheduled", "full disk: later is fine");
}

static void test_check(void) {
  char body[512];
  reset();
  clash_skips = 1;
  body_for(CHANNEL, "20:30", "22:00", "", body, sizeof body);
  struct record_by_time_answer answer = record_by_time_check(body);
  cJSON *json = cJSON_Parse(answer.json);
  const cJSON *skips = cJSON_GetObjectItem(cJSON_GetObjectItem(json, "clash"), "skips");
  const cJSON *guide = cJSON_GetObjectItem(json, "guide");
  const cJSON *disk = cJSON_GetObjectItem(json, "disk");
  expect(!strcmp(tvh_string(json, "state"), "ready"), "check: ready");
  expect(!strcmp(tvh_string(cJSON_GetArrayItem(skips, 0), "uuid"), SKIPPED), "check: the skip");
  expect(!strcmp(tvh_string(guide, "title"), "First show") && tvh_number(guide, "count") == 2,
    "check: two shows in the guide, none from another channel");
  expect(tvh_number(disk, "needed_gb") == 6 && tvh_number(disk, "free_gb") == 100,
    "check: the space");
  expect(!posts, "check: nothing is scheduled");
  cJSON_Delete(json);
  free(answer.json);
}

static void reset(void) {
  cJSON_Delete(upcoming);
  upcoming = cJSON_CreateObject();
  cJSON_AddArrayToObject(upcoming, "entries");
  recorder_down = 0;
  create_fails = 0;
  clash_loaded = 1;
  clash_skips = 0;
  free_gb = 100;
  posts = 0;
  reads = 0;
  refreshes = 0;
  notes = 0;
}

static void body_for(const char *channel, const char *start, const char *end, const char *extra,
  char *out, size_t size) {
  const time_t later = time(NULL) + 3 * 24 * 3600;
  struct tm local;
  localtime_r(&later, &local);
  char day[RECORD_BY_TIME_DAY_SIZE];
  strftime(day, sizeof day, "%Y-%m-%d", &local);
  snprintf(out, size, "{\"channel\":\"%s\",\"day\":\"%s\",\"start\":\"%s\",\"end\":\"%s\"%s}",
    channel, day, start, end, extra);
}

static void body_from(int64_t start, int minutes, char *out, size_t size) {
  const time_t first = (time_t)start;
  const time_t last = first + minutes * 60;
  struct tm from;
  struct tm to;
  localtime_r(&first, &from);
  localtime_r(&last, &to);
  char day[RECORD_BY_TIME_DAY_SIZE];
  strftime(day, sizeof day, "%Y-%m-%d", &from);
  snprintf(out, size,
    "{\"channel\":\"" CHANNEL "\",\"day\":\"%s\",\"start\":\"%02d:%02d\",\"end\":\"%02d:%02d\"}",
    day, from.tm_hour, from.tm_min, to.tm_hour, to.tm_min);
}

static void expect_answer(struct record_by_time_answer answer, int status, const char *text,
  const char *what) {
  const char *said = answer.problem ? answer.problem : answer.json;
  if (answer.status != status || !said || !strstr(said, text)) {
    printf("FAIL record_by_time_api_test: %s: %d %s\n", what, answer.status, said ? said : "none");
    failures++;
  }
  free(answer.json);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL record_by_time_api_test: %s\n", what);
  failures++;
}

int tvh_read_guide_channels(struct tvh_guide_channel *channels, int limit) {
  static const struct tvh_guide_channel sample[] = {
    {.number = 90, .uuid = CHANNEL, .name = "9HD Sydney"},
    {.number = 91, .uuid = HIDDEN, .name = "Hidden"},
    {.number = 200, .uuid = RADIO, .name = "Double J", .radio = 1},
  };
  const int count = (int)(sizeof sample / sizeof sample[0]);
  reads++;
  if (recorder_down || count > limit) return -1;
  memcpy(channels, sample, sizeof sample);
  return count;
}

cJSON *tvh_get_json(const char *path) {
  reads++;
  if (recorder_down) return NULL;
  if (!strncmp(path, "/api/dvr/entry/grid_upcoming", 28)) return cJSON_Duplicate(upcoming, 1);
  if (!strncmp(path, "/api/dvr/config/grid", 20)) {
    return grid_with("{\"name\":\"Other\",\"uuid\":\"" MISSING "\"},{\"name\":\"\",\"uuid\":\"" CONFIG
      "\"}");
  }
  expect(strstr(path, "channel=" CHANNEL "&filter=%5B%7B") != NULL, "guide: the path");
  return grid_with("{\"channelUuid\":\"" CHANNEL "\",\"title\":\"First show\",\"ageRating\":8},"
    "{\"channelUuid\":\"" CHANNEL "\",\"title\":\"Second show\",\"ageRating\":15},"
    "{\"channelUuid\":\"" MISSING "\",\"title\":\"Elsewhere\",\"ageRating\":18}");
}

cJSON *tvh_post_json(const char *path, const char *form) {
  if (recorder_down || create_fails) return NULL;
  expect(!strcmp(path, "/api/dvr/entry/create"), "record: the create path");
  cJSON_AddItemToArray(cJSON_GetObjectItem(upcoming, "entries"), decoded_conf(form));
  posts++;
  return cJSON_Parse("{\"uuid\":\"77777777777777777777777777777777\"}");
}

static cJSON *decoded_conf(const char *form) {
  expect(!strncmp(form, "conf=", 5), "record: the form field");
  char *text = malloc(strlen(form) + 1);
  char *out = text;
  for (const char *at = form + 5; *at; at++) {
    unsigned value = 0;
    if (*at == '%' && sscanf(at + 1, "%2x", &value) == 1) {
      *out++ = (char)value;
      at += 2;
    }
    else *out++ = *at;
  }
  *out = 0;
  cJSON *conf = cJSON_Parse(text);
  expect(conf != NULL, "record: the form holds JSON");
  free(text);
  return conf;
}

static cJSON *grid_with(const char *entries) {
  char text[1024];
  snprintf(text, sizeof text, "{\"entries\":[%s]}", entries);
  return cJSON_Parse(text);
}

const char *tvh_string(const cJSON *object, const char *name) {
  const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(object, name));
  return text ? text : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

int schedule_check_added(const struct schedule_added *added, struct schedule_added_clash *out) {
  expect(!strcmp(added->channel_uuid, CHANNEL) && added->stop > added->start, "clash: the times");
  memset(out, 0, sizeof *out);
  out->tuners = 4;
  out->skip_count = clash_skips;
  if (clash_skips) snprintf(out->skips[0].uuid, sizeof out->skips[0].uuid, "%s", SKIPPED);
  return clash_loaded;
}

void schedule_note_added(const struct schedule_added *added, const char *uuid) {
  expect(!strcmp(added->channel_uuid, CHANNEL) && added->stop > added->start &&
    !strcmp(uuid, "77777777777777777777777777777777") && notes == refreshes, "note: the new entry");
  notes++;
}

int hidden_channels_describe_json(char *out, size_t size) {
  return snprintf(out, size, "{\"channels\":[\"" HIDDEN "\"]}\n") < (int)size;
}

static int fake_statvfs(struct statvfs *disk) {
  memset(disk, 0, sizeof *disk);
  disk->f_frsize = 1000;
  disk->f_bavail = (fsblkcnt_t)(free_gb * 1e6 + 1);
  return 0;
}

void sensors_copy(struct ui_sensors *sensors) { memset(sensors, 0, sizeof *sensors); }
double ui_hd_gb_per_hour(const struct ui_sensors *sensors) { return sensors ? 4 : 0; }
int settings_clock_24_hour(void) { return 0; }
int saved_clock_showable(void) { return 1; }
void display_refresh_schedule(void) { refreshes++; }
