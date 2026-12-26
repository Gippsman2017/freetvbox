#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "guide.h"
#include "next_airing.h"
#include "recorded_episodes.h"
#include "tvh.h"

#define FINISHED_PATH "/api/dvr/entry/grid_finished?limit=2000"
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000"
#define EVENTS_PATH "/api/epg/events/grid?limit=1000&sort=start&dir=ASC"
#define ROUTE_PREFIX "/recordings/"
#define ROUTE_SUFFIX "/next-airing "
#define REGEX_SYNTAX ".*+?^${}()|[]\\"
#define PATTERN_TEXT 512
#define PATH_TEXT 2048

static enum next_airing_finding find_in(const cJSON *finished, const char *uuid,
  struct next_airing *out);
static const cJSON *entry_with_uuid(const cJSON *grid, const char *uuid);
static int better(const cJSON *event, const cJSON *best, const char *channel_uuid);
static int will_record(const cJSON *upcoming, const char *key, int64_t start);
static int id_of_entry(const cJSON *entry, char *id, size_t size);
static void escape_pattern(const char *text, char *out, size_t size);
static size_t encode(const char *text, char *out, size_t size);
static char *airing_json(const struct next_airing *airing, int requested);
static int refuse(int status, const char *message, char **json);

enum next_airing_finding next_airing_find(const char *recording_uuid, struct next_airing *out) {
  cJSON *finished = tvh_get_json(FINISHED_PATH);
  if (!finished) return NEXT_AIRING_NO_ANSWER;
  const enum next_airing_finding finding = find_in(finished, recording_uuid, out);
  cJSON_Delete(finished);
  return finding;
}

enum next_airing_finding next_airing_record(const char *recording_uuid, struct next_airing *out) {
  const enum next_airing_finding finding = next_airing_find(recording_uuid, out);
  if (finding != NEXT_AIRING_FOUND || out->scheduled) return finding;
  guide_request(UI_GUIDE_RECORD, out->event_id);
  printf("FREETVBOXD NEXT_AIRING RECORD UUID=%s EVENT=%u START=%lld\n", recording_uuid,
    out->event_id, (long long)out->start);
  return finding;
}

int next_airing_pick(const cJSON *recording, const cJSON *events, const cJSON *upcoming,
  int64_t now, struct next_airing *out) {
  char wanted[RECORDED_EPISODE_ID_SIZE];
  if (!id_of_entry(recording, wanted, sizeof wanted)) return 0;
  const cJSON *best = NULL;
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItem(events, "entries")) {
    char key[RECORDED_EPISODE_ID_SIZE];
    if (tvh_number(event, "start") <= (double)now) continue;
    if (!recorded_episodes_match_id(tvh_string(event, "episodeUri"), tvh_string(event, "title"),
      tvh_string(event, "subtitle"), key, sizeof key)) continue;
    if (strcmp(key, wanted)) continue;
    if (better(event, best, tvh_string(recording, "channel"))) best = event;
  }
  if (!best) return 0;
  memset(out, 0, sizeof *out);
  out->event_id = (uint32_t)tvh_number(best, "eventId");
  out->start = (int64_t)tvh_number(best, "start");
  out->stop = (int64_t)tvh_number(best, "stop");
  snprintf(out->channel, sizeof out->channel, "%s", tvh_string(best, "channelName"));
  snprintf(out->channel_uuid, sizeof out->channel_uuid, "%s", tvh_string(best, "channelUuid"));
  out->scheduled = will_record(upcoming, wanted, out->start);
  return 1;
}

void next_airing_events_path(const char *title, int64_t now, char *out, size_t size) {
  char pattern[PATTERN_TEXT];
  escape_pattern(title, pattern, sizeof pattern);
  char filter[128];
  snprintf(filter, sizeof filter,
    "[{\"field\":\"start\",\"type\":\"numeric\",\"value\":%lld,\"comparison\":\"gt\"}]",
    (long long)now);
  size_t used = (size_t)snprintf(out, size, "%s&filter=", EVENTS_PATH);
  used += encode(filter, out + used, size - used);
  used += (size_t)snprintf(out + used, size - used, "&title=");
  encode(pattern, out + used, size - used);
}

int next_airing_route(const char *path, char uuid[NEXT_AIRING_UUID]) {
  uuid[0] = 0;
  if (strncmp(path, ROUTE_PREFIX, strlen(ROUTE_PREFIX))) return 0;
  const char *rest = path + strlen(ROUTE_PREFIX);
  const size_t digits = strspn(rest, "0123456789abcdef");
  if (digits != NEXT_AIRING_UUID - 1) return 0;
  if (strncmp(rest + digits, ROUTE_SUFFIX, strlen(ROUTE_SUFFIX))) return 0;
  snprintf(uuid, NEXT_AIRING_UUID, "%s", rest);
  return 1;
}

int next_airing_run(const char *method, const char *uuid, char **json) {
  *json = NULL;
  const int record = !strcmp(method, "POST");
  if (!record && strcmp(method, "GET")) {
    return refuse(404, "Use GET or POST /recordings/<uuid>/next-airing", json);
  }
  struct next_airing airing;
  const enum next_airing_finding finding = record
    ? next_airing_record(uuid, &airing) : next_airing_find(uuid, &airing);
  if (finding == NEXT_AIRING_NO_ANSWER) return refuse(503, "No response from the TV service", json);
  if (finding == NEXT_AIRING_NO_RECORDING) return refuse(404, "No recording with that id", json);
  if (finding == NEXT_AIRING_NONE) return refuse(404, "No later airing in the guide", json);
  *json = airing_json(&airing, record && !airing.scheduled);
  return *json ? 200 : 503;
}

static enum next_airing_finding find_in(const cJSON *finished, const char *uuid,
  struct next_airing *out) {
  const cJSON *recording = entry_with_uuid(finished, uuid);
  if (!recording) return NEXT_AIRING_NO_RECORDING;
  const char *title = tvh_string(recording, "disp_title");
  char key[RECORDED_EPISODE_ID_SIZE];
  const int known = id_of_entry(recording, key, sizeof key);
  if (!known || !title[0]) return NEXT_AIRING_NONE;
  const int64_t now = (int64_t)time(NULL);
  char path[PATH_TEXT];
  next_airing_events_path(title, now, path, sizeof path);
  cJSON *events = tvh_get_json(path);
  cJSON *upcoming = events ? tvh_get_json(UPCOMING_PATH) : NULL;
  const int answered = events && upcoming;
  const int found = answered && next_airing_pick(recording, events, upcoming, now, out);
  cJSON_Delete(upcoming);
  cJSON_Delete(events);
  if (!answered) return NEXT_AIRING_NO_ANSWER;
  return found ? NEXT_AIRING_FOUND : NEXT_AIRING_NONE;
}

static const cJSON *entry_with_uuid(const cJSON *grid, const char *uuid) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (!strcmp(tvh_string(entry, "uuid"), uuid)) return entry;
  }
  return NULL;
}

static int better(const cJSON *event, const cJSON *best, const char *channel_uuid) {
  if (!best) return 1;
  const double start = tvh_number(event, "start");
  const double best_start = tvh_number(best, "start");
  if (start != best_start) return start < best_start;
  const int same_channel = !strcmp(tvh_string(event, "channelUuid"), channel_uuid);
  const int best_same_channel = !strcmp(tvh_string(best, "channelUuid"), channel_uuid);
  if (same_channel != best_same_channel) return same_channel;
  return tvh_number(event, "eventId") < tvh_number(best, "eventId");
}

static int will_record(const cJSON *upcoming, const char *key, int64_t start) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    char other[RECORDED_EPISODE_ID_SIZE];
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if ((int64_t)tvh_number(entry, "start") != start) continue;
    if (!id_of_entry(entry, other, sizeof other)) continue;
    if (!strcmp(other, key)) return 1;
  }
  return 0;
}

static int id_of_entry(const cJSON *entry, char *id, size_t size) {
  return recorded_episodes_match_id(tvh_string(entry, "uri"), tvh_string(entry, "disp_title"),
    tvh_string(entry, "disp_subtitle"), id, size);
}

static void escape_pattern(const char *text, char *out, size_t size) {
  size_t used = 0;
  for (const char *at = text; *at && used + 3 < size; at++) {
    if (strchr(REGEX_SYNTAX, *at)) out[used++] = '\\';
    out[used++] = *at;
  }
  out[used] = 0;
}

static size_t encode(const char *text, char *out, size_t size) {
  static const char hex[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used + 4 < size; at++) {
    if (isalnum(*at)) {
      out[used++] = (char)*at;
      continue;
    }
    out[used++] = '%';
    out[used++] = hex[*at >> 4];
    out[used++] = hex[*at & 15];
  }
  out[used] = 0;
  return used;
}

static char *airing_json(const struct next_airing *airing, int requested) {
  cJSON *root = cJSON_CreateObject();
  cJSON_AddNumberToObject(root, "event_id", airing->event_id);
  cJSON_AddNumberToObject(root, "start", (double)airing->start);
  cJSON_AddNumberToObject(root, "stop", (double)airing->stop);
  cJSON_AddStringToObject(root, "channel", airing->channel);
  cJSON_AddStringToObject(root, "channel_uuid", airing->channel_uuid);
  cJSON_AddBoolToObject(root, "scheduled", airing->scheduled);
  cJSON_AddBoolToObject(root, "requested", requested);
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  return text;
}

static int refuse(int status, const char *message, char **json) {
  cJSON *root = cJSON_CreateObject();
  cJSON_AddStringToObject(root, "error", message);
  *json = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  return status;
}
