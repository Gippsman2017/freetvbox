#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>
#include "display.h"
#include "hidden_channels.h"
#include "record_by_time.h"
#include "record_by_time_api.h"
#include "saved_clock.h"
#include "schedule.h"
#include "sensors.h"
#include "settings.h"
#include "tvh.h"

#define DISK_FOLDER "/tmp/sda1/freetvbox"
#define DISK_FLOOR_GB 4.0
#define HIDDEN_JSON_SIZE (HIDDEN_CHANNELS_LIMIT * 48)
#define PROGRAMME_LIMIT 200
#define PATH_TEXT 512
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000"
#define CONFIGS_PATH "/api/dvr/config/grid?limit=100"
#define CREATE_PATH "/api/dvr/entry/create"

struct listed_channel {
  char uuid[RECORD_BY_TIME_UUID_SIZE];
  char name[UI_TEXT];
};

struct guide_programmes {
  char title[UI_LONG_TEXT];
  int count;
  int age_rating;
};

struct disk_use {
  int known;
  double needed_gb;
  double free_gb;
};

struct checked_request {
  cJSON *body;
  struct record_by_time_request request;
  struct listed_channel channel;
  char default_name[RECORD_BY_TIME_NAME_SIZE];
  struct record_by_time_plan plan;
  struct guide_programmes programmes;
  struct disk_use disk;
  struct schedule_added_clash clash;
  int clash_known;
};

static pthread_mutex_t create_lock = PTHREAD_MUTEX_INITIALIZER;

static struct record_by_time_answer check_request(const char *body,
  struct checked_request *checked);
static struct record_by_time_answer create_checked(const struct checked_request *checked);
static struct schedule_added added_of(const struct checked_request *checked);
static struct record_by_time_facts facts_of(const struct checked_request *checked);
static int records(const struct checked_request *checked);
static struct record_by_time_answer find_channel(const char *uuid, struct listed_channel *out);
static cJSON *read_hidden(void);
static struct guide_programmes read_programmes(const char *channel_uuid, int64_t start,
  int64_t stop);
static struct disk_use disk_use_for(int minutes);
static int find_config(char *out, size_t size);
static int post_entry(cJSON *conf, char *uuid, size_t size);
static cJSON *checked_json(const struct checked_request *checked);
static void add_programmes(cJSON *root, const struct guide_programmes *programmes);
static void add_disk(cJSON *root, const struct disk_use *disk);
static void add_clash(cJSON *root, const struct schedule_added_clash *clash);
static void add_box_time(cJSON *root);
static struct record_by_time_answer built(cJSON *json);
static struct record_by_time_answer refused(int status, const char *problem);
static void form_encode(const char *text, char *out);

struct record_by_time_answer record_by_time_options(void) {
  struct tvh_guide_channel *channels = malloc(sizeof *channels * UI_GUIDE_CHANNELS);
  const int count = channels ? tvh_read_guide_channels(channels, UI_GUIDE_CHANNELS) : -1;
  if (count < 0) {
    free(channels);
    return refused(503, "The recorder is not ready yet");
  }
  cJSON *hidden = read_hidden();
  const cJSON *hidden_uuids = cJSON_GetObjectItem(hidden, "channels");
  cJSON *root = cJSON_CreateObject();
  add_box_time(root);
  cJSON_AddNumberToObject(root, "days", RECORD_BY_TIME_DAYS);
  cJSON *list = cJSON_AddArrayToObject(root, "channels");
  for (int i = 0; i < count; i++) {
    if (channels[i].radio || record_by_time_names(hidden_uuids, channels[i].uuid)) continue;
    cJSON *channel = cJSON_CreateObject();
    cJSON_AddStringToObject(channel, "uuid", channels[i].uuid);
    cJSON_AddNumberToObject(channel, "number", channels[i].number);
    cJSON_AddStringToObject(channel, "name", channels[i].name);
    cJSON_AddItemToArray(list, channel);
  }
  cJSON_Delete(hidden);
  free(channels);
  return built(root);
}

struct record_by_time_answer record_by_time_check(const char *body) {
  struct checked_request checked;
  struct record_by_time_answer answer = check_request(body, &checked);
  if (!answer.problem) answer = built(checked_json(&checked));
  cJSON_Delete(checked.body);
  return answer;
}

struct record_by_time_answer record_by_time_create(const char *body) {
  struct checked_request checked;
  pthread_mutex_lock(&create_lock);
  struct record_by_time_answer answer = check_request(body, &checked);
  if (!answer.problem) answer = create_checked(&checked);
  pthread_mutex_unlock(&create_lock);
  printf("FREETVBOXD BY_TIME CHANNEL=%s STATE=%s START=%lld STOP=%lld STATUS=%d\n",
    checked.request.channel, record_by_time_state_name(checked.plan.state),
    (long long)checked.plan.start, (long long)checked.plan.stop, answer.status);
  cJSON_Delete(checked.body);
  return answer;
}

static struct record_by_time_answer check_request(const char *body,
  struct checked_request *checked) {
  memset(checked, 0, sizeof *checked);
  checked->body = body ? cJSON_Parse(body) : NULL;
  const char *problem = record_by_time_read(checked->body, &checked->request);
  if (problem) return refused(400, problem);
  const int64_t now = (int64_t)time(NULL);
  const int clock_known = saved_clock_showable();
  if (clock_known && record_by_time_too_far(&checked->request.day, now)) {
    return refused(400, "Choose a day in the next 14 days");
  }
  const struct record_by_time_answer found = find_channel(checked->request.channel,
    &checked->channel);
  if (found.problem) return found;
  checked->plan = record_by_time_resolve(&checked->request, now, clock_known);
  record_by_time_default_name(checked->channel.name, checked->request.start_minute,
    settings_clock_24_hour(), checked->default_name, sizeof checked->default_name);
  if (!checked->request.name[0]) {
    snprintf(checked->request.name, sizeof checked->request.name, "%s", checked->default_name);
  }
  if (!records(checked)) return refused(0, NULL);
  const struct record_by_time_plan *plan = &checked->plan;
  checked->programmes = read_programmes(checked->channel.uuid, plan->start, plan->stop);
  checked->disk = disk_use_for(plan->minutes);
  const struct schedule_added added = added_of(checked);
  checked->clash_known = schedule_check_added(&added, &checked->clash);
  return refused(0, NULL);
}

static struct record_by_time_answer create_checked(const struct checked_request *checked) {
  int status = 0;
  const struct record_by_time_facts facts = facts_of(checked);
  const char *refusal = record_by_time_refusal(&facts, &status);
  if (refusal) return refused(status, refusal);
  char config_uuid[RECORD_BY_TIME_UUID_SIZE];
  cJSON *upcoming = tvh_get_json(UPCOMING_PATH);
  if (!upcoming || !find_config(config_uuid, sizeof config_uuid)) {
    cJSON_Delete(upcoming);
    return refused(503, "The recorder is not ready yet");
  }
  const struct record_by_time_entry entry = {
    checked->channel.uuid, config_uuid, checked->request.name, checked->plan.start,
    checked->plan.stop, checked->programmes.age_rating,
  };
  const int listed = record_by_time_listed(upcoming, &entry,
    checked->plan.state == RECORD_BY_TIME_STARTED);
  cJSON_Delete(upcoming);
  if (listed) return refused(409, "That recording is already scheduled");
  char uuid[RECORD_BY_TIME_UUID_SIZE] = "";
  if (!post_entry(record_by_time_conf(&entry), uuid, sizeof uuid)) {
    return refused(503, "The recording could not be scheduled");
  }
  const struct schedule_added added = added_of(checked);
  schedule_note_added(&added, uuid);
  display_refresh_schedule();
  cJSON *root = cJSON_CreateObject();
  cJSON_AddStringToObject(root, "result", "Recording scheduled");
  cJSON_AddStringToObject(root, "uuid", uuid);
  cJSON_AddStringToObject(root, "name", checked->request.name);
  return built(root);
}

static struct schedule_added added_of(const struct checked_request *checked) {
  return (struct schedule_added){
    checked->channel.uuid, checked->request.name, checked->plan.start, checked->plan.stop,
    checked->plan.state == RECORD_BY_TIME_STARTED,
  };
}

static struct record_by_time_facts facts_of(const struct checked_request *checked) {
  const cJSON *skips = cJSON_GetObjectItem(checked->body, "skips");
  struct record_by_time_facts facts = {
    .state = checked->plan.state,
    .disk_full = checked->disk.known && checked->disk.free_gb < DISK_FLOOR_GB,
    .skips_agreed = 1, .clash_known = checked->clash_known,
  };
  for (int i = 0; i < checked->clash.skip_count; i++) {
    facts.skips_agreed &= record_by_time_names(skips, checked->clash.skips[i].uuid);
  }
  return facts;
}

static int records(const struct checked_request *checked) {
  return checked->plan.state == RECORD_BY_TIME_READY ||
    checked->plan.state == RECORD_BY_TIME_STARTED;
}

static struct record_by_time_answer find_channel(const char *uuid, struct listed_channel *out) {
  struct tvh_guide_channel *channels = malloc(sizeof *channels * UI_GUIDE_CHANNELS);
  const int count = channels ? tvh_read_guide_channels(channels, UI_GUIDE_CHANNELS) : -1;
  int radio = 0;
  for (int i = 0; i < count; i++) {
    if (strcmp(channels[i].uuid, uuid)) continue;
    snprintf(out->uuid, sizeof out->uuid, "%s", channels[i].uuid);
    snprintf(out->name, sizeof out->name, "%s", channels[i].name);
    radio = channels[i].radio;
  }
  free(channels);
  if (count < 0) return refused(503, "The recorder is not ready yet");
  if (!out->uuid[0]) return refused(404, "That channel is no longer in the list");
  if (radio) return refused(409, "Radio stations can't be recorded");
  cJSON *hidden = read_hidden();
  const int left_out = record_by_time_names(cJSON_GetObjectItem(hidden, "channels"), uuid);
  cJSON_Delete(hidden);
  return left_out ? refused(409, "That channel is hidden") : refused(0, NULL);
}

static cJSON *read_hidden(void) {
  char *text = malloc(HIDDEN_JSON_SIZE);
  cJSON *hidden = text && hidden_channels_describe_json(text, HIDDEN_JSON_SIZE)
    ? cJSON_Parse(text) : NULL;
  free(text);
  return hidden;
}

static struct guide_programmes read_programmes(const char *channel_uuid, int64_t start,
  int64_t stop) {
  char filter[PATH_TEXT / 2];
  snprintf(filter, sizeof filter,
    "[{\"field\":\"stop\",\"type\":\"numeric\",\"value\":%lld,\"comparison\":\"gt\"},"
    "{\"field\":\"start\",\"type\":\"numeric\",\"value\":%lld,\"comparison\":\"lt\"}]",
    (long long)start, (long long)stop);
  char encoded[sizeof filter * 3];
  form_encode(filter, encoded);
  char path[PATH_TEXT * 2];
  snprintf(path, sizeof path, "/api/epg/events/grid?limit=%d&sort=start&dir=ASC&channel=%s&filter=%s",
    PROGRAMME_LIMIT, channel_uuid, encoded);
  struct guide_programmes programmes = {0};
  cJSON *events = tvh_get_json(path);
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItem(events, "entries")) {
    const char *title = tvh_string(event, "title");
    if (strcmp(tvh_string(event, "channelUuid"), channel_uuid) || !title[0]) continue;
    if (!programmes.count++) snprintf(programmes.title, sizeof programmes.title, "%s", title);
    const int age = (int)tvh_number(event, "ageRating");
    if (age > programmes.age_rating) programmes.age_rating = age;
  }
  cJSON_Delete(events);
  return programmes;
}

static struct disk_use disk_use_for(int minutes) {
  struct disk_use use = {0};
  struct statvfs disk;
  if (statvfs(DISK_FOLDER, &disk)) return use;
  struct ui_sensors sensors;
  sensors_copy(&sensors);
  use.known = 1;
  use.free_gb = (double)disk.f_bavail * (double)(disk.f_frsize ? disk.f_frsize : disk.f_bsize) / 1e9;
  use.needed_gb = ui_hd_gb_per_hour(&sensors) * minutes / 60;
  return use;
}

static int find_config(char *out, size_t size) {
  out[0] = 0;
  cJSON *grid = tvh_get_json(CONFIGS_PATH);
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    const int is_default = !tvh_string(entry, "name")[0];
    if (!out[0] || is_default) snprintf(out, size, "%s", tvh_string(entry, "uuid"));
    if (is_default) break;
  }
  cJSON_Delete(grid);
  return out[0] != 0;
}

static int post_entry(cJSON *conf, char *uuid, size_t size) {
  char *json = cJSON_PrintUnformatted(conf);
  cJSON_Delete(conf);
  char *form = json ? malloc(strlen(json) * 3 + sizeof "conf=") : NULL;
  if (form) {
    memcpy(form, "conf=", 5);
    form_encode(json, form + 5);
    cJSON *created = tvh_post_json(CREATE_PATH, form);
    snprintf(uuid, size, "%s", tvh_string(created, "uuid"));
    cJSON_Delete(created);
  }
  free(form);
  free(json);
  return uuid[0] != 0;
}

static cJSON *checked_json(const struct checked_request *checked) {
  const struct record_by_time_plan *plan = &checked->plan;
  char end_day[RECORD_BY_TIME_DAY_SIZE];
  record_by_time_day_text(&plan->end_day, end_day, sizeof end_day);
  cJSON *root = cJSON_CreateObject();
  add_box_time(root);
  cJSON_AddStringToObject(root, "state", record_by_time_state_name(plan->state));
  cJSON_AddNumberToObject(root, "minutes", plan->minutes);
  cJSON_AddBoolToObject(root, "next_day", plan->next_day);
  cJSON_AddStringToObject(root, "end_day", end_day);
  cJSON_AddBoolToObject(root, "ready", records(checked));
  cJSON_AddStringToObject(root, "default_name", checked->default_name);
  if (!records(checked)) return root;
  cJSON_AddNumberToObject(root, "start", (double)plan->start);
  cJSON_AddNumberToObject(root, "stop", (double)plan->stop);
  add_programmes(root, &checked->programmes);
  if (checked->disk.known) add_disk(root, &checked->disk);
  add_clash(root, &checked->clash);
  return root;
}

static void add_programmes(cJSON *root, const struct guide_programmes *programmes) {
  cJSON *guide = cJSON_AddObjectToObject(root, "guide");
  cJSON_AddStringToObject(guide, "title", programmes->title);
  cJSON_AddNumberToObject(guide, "count", programmes->count);
}

static void add_disk(cJSON *root, const struct disk_use *disk) {
  const double needed = round(disk->needed_gb);
  cJSON *space = cJSON_AddObjectToObject(root, "disk");
  cJSON_AddNumberToObject(space, "needed_gb", needed < 1 ? 1 : needed);
  cJSON_AddNumberToObject(space, "free_gb", floor(disk->free_gb));
  cJSON_AddBoolToObject(space, "fits", disk->free_gb - disk->needed_gb >= DISK_FLOOR_GB);
}

static void add_clash(cJSON *root, const struct schedule_added_clash *clash) {
  if (!clash->skip_count) return;
  cJSON *item = cJSON_AddObjectToObject(root, "clash");
  cJSON_AddNumberToObject(item, "networks", clash->networks);
  cJSON_AddNumberToObject(item, "tuners", clash->tuners);
  cJSON *skips = cJSON_AddArrayToObject(item, "skips");
  for (int i = 0; i < clash->skip_count; i++) {
    cJSON *skip = cJSON_CreateObject();
    cJSON_AddStringToObject(skip, "uuid", clash->skips[i].uuid);
    cJSON_AddStringToObject(skip, "title", clash->skips[i].title);
    cJSON_AddStringToObject(skip, "network", clash->skips[i].network);
    cJSON_AddItemToArray(skips, skip);
  }
}

static void add_box_time(cJSON *root) {
  const time_t now = time(NULL);
  struct tm local;
  localtime_r(&now, &local);
  char today[RECORD_BY_TIME_DAY_SIZE];
  char clock[8];
  strftime(today, sizeof today, "%Y-%m-%d", &local);
  strftime(clock, sizeof clock, "%H:%M", &local);
  cJSON_AddNumberToObject(root, "clock", settings_clock_24_hour() ? 24 : 12);
  cJSON_AddBoolToObject(root, "clock_set", saved_clock_showable());
  cJSON_AddStringToObject(root, "today", today);
  cJSON_AddStringToObject(root, "time", clock);
}

static struct record_by_time_answer built(cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  return text ? (struct record_by_time_answer){200, NULL, text} : refused(503, "Out of memory");
}

static struct record_by_time_answer refused(int status, const char *problem) {
  return (struct record_by_time_answer){status, problem, NULL};
}

static void form_encode(const char *text, char *out) {
  static const char hex[] = "0123456789ABCDEF";
  for (const unsigned char *at = (const unsigned char *)text; *at; at++) {
    if (isalnum(*at) || strchr("-_.~", *at)) {
      *out++ = (char)*at;
      continue;
    }
    *out++ = '%';
    *out++ = hex[*at >> 4];
    *out++ = hex[*at & 15];
  }
  *out = 0;
}
