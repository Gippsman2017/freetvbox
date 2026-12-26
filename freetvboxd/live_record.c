#define TITLE_KEY_BYTES 100
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "live_record.h"
#include "record_by_time.h"
#include "recording_rules.h"

#define TUNER_IDLE "idle"
#define TUNER_LIVE "live"
#define TUNER_CLOSING "closing"

static const char *text_of(const cJSON *object, const char *name);
static double number_of(const cJSON *object, const char *name);
static const cJSON *entry_with_uuid(const cJSON *upcoming, const char *uuid);
static int is_series_comment(const char *comment);
static int names_a_tuner_fault(const char *status);
static double number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

static const cJSON *entry_with_uuid(const cJSON *upcoming, const char *uuid) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (!strcmp(text_of(entry, "uuid"), uuid)) return entry;
  }
  return NULL;
}

static int is_series_comment(const char *comment) {
  const size_t prefix = strlen(RECORDING_RULES_SERIES_COMMENT);
  const int ours = !strncmp(comment, RECORDING_RULES_SERIES_COMMENT, prefix) &&
    (comment[prefix] == 0 || comment[prefix] == ' ');
  return ours && !recording_rules_is_watch(comment);
}

static int names_a_tuner_fault(const char *status) {
  static const char *const faults[] = {"adapter", "tuner", "input source", "tuning"};
  for (size_t i = 0; i < sizeof faults / sizeof faults[0]; i++) {
    if (strcasestr(status, faults[i])) return 1;
  }
  return 0;
}

static int is_manual_entry(const cJSON *entry, const char *channel_uuid, const char *comment);
static const struct tvh_series_rule *rule_with_uuid(const struct tvh_series_rule *rules, int count,
  const char *uuid);
static const struct tvh_series_rule *series_rule_named(const struct tvh_series_rule *rules,
  int count, const char *title, const char *channel);
static int held_by_tvheadend(const struct ui_tuner *tuner);

cJSON *live_record_manual_conf(const struct live_record_manual *manual) {
  char title[UI_LONG_TEXT];
  live_record_manual_title(manual->channel_name, manual->start, manual->clock_24_hour, title,
    sizeof title);
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddStringToObject(conf, "channel", manual->channel_uuid);
  cJSON_AddNumberToObject(conf, "start", (double)manual->start);
  cJSON_AddNumberToObject(conf, "stop", (double)(manual->start + (int64_t)manual->minutes * 60));
  cJSON_AddNumberToObject(conf, "start_extra", 0);
  cJSON_AddNumberToObject(conf, "stop_extra", 0);
  cJSON *titles = cJSON_AddObjectToObject(conf, "title");
  cJSON_AddStringToObject(titles, "eng", title);
  cJSON_AddStringToObject(conf, "config_name", manual->config_uuid);
  cJSON_AddStringToObject(conf, "comment", LIVE_RECORD_COMMENT);
  return conf;
}

void live_record_manual_title(const char *channel_name, int64_t start, int clock_24_hour,
  char *out, size_t size) {
  const time_t moment = (time_t)start;
  struct tm local;
  localtime_r(&moment, &local);
  char clock[16];
  const int hour = local.tm_hour % 12 ? local.tm_hour % 12 : 12;
  const char *half = local.tm_hour < 12 ? "am" : "pm";
  if (clock_24_hour) strftime(clock, sizeof clock, "%H:%M", &local);
  else snprintf(clock, sizeof clock, "%d:%02d%s", hour, local.tm_min, half);
  snprintf(out, size, "%s %s", channel_name, clock);
}

const cJSON *live_record_manual_entry(const cJSON *upcoming, const char *channel_uuid) {
  const cJSON *waiting = NULL;
  const cJSON *by_time = NULL;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    const int recording = !strcmp(text_of(entry, "sched_status"), "recording");
    if (is_manual_entry(entry, channel_uuid, LIVE_RECORD_COMMENT)) {
      if (recording) return entry;
      if (!waiting) waiting = entry;
    }
    const int started_by_time = recording &&
      is_manual_entry(entry, channel_uuid, RECORD_BY_TIME_COMMENT);
    if (started_by_time && !by_time) by_time = entry;
  }
  return waiting ? waiting : by_time;
}

const struct tvh_series_rule *live_record_find_rule(const struct tvh_series_rule *rules, int count,
  const struct live_record_target *target) {
  const struct tvh_series_rule *linked = target->autorec && target->autorec[0]
    ? rule_with_uuid(rules, count, target->autorec) : NULL;
  if (linked) return linked;
  if (!target->title || !target->title[0] || !target->channel || !target->channel[0]) return NULL;
  return series_rule_named(rules, count, target->title, target->channel);
}

int live_record_stop_and_cancel_steps(const char *entry_uuid, int recording, const char *rule_uuid,
  struct live_record_step *steps) {
  const int has_entry = entry_uuid && entry_uuid[0];
  int count = 0;
  if (has_entry && recording) {
    steps[count++] = (struct live_record_step){LIVE_RECORD_STOP, entry_uuid};
  }
  if (rule_uuid && rule_uuid[0]) {
    steps[count++] = (struct live_record_step){LIVE_RECORD_DELETE_RULE, rule_uuid};
  }
  if (has_entry && !recording) {
    steps[count++] = (struct live_record_step){LIVE_RECORD_CANCEL, entry_uuid};
  }
  return count;
}

enum live_record_start live_record_start_outcome(const cJSON *upcoming, const cJSON *failed,
  const char *uuid) {
  const cJSON *waiting = entry_with_uuid(upcoming, uuid);
  const cJSON *entry = waiting ? waiting : entry_with_uuid(failed, uuid);
  if (!entry) return LIVE_RECORD_GONE;
  if (names_a_tuner_fault(text_of(entry, "status"))) return LIVE_RECORD_NO_TUNER;
  const int recording = waiting && !strcmp(text_of(entry, "sched_status"), "recording");
  return recording ? LIVE_RECORD_STARTED : LIVE_RECORD_NOT_STARTED;
}

int live_record_next_look(const cJSON *upcoming, int64_t now, int longest_seconds) {
  int soonest = longest_seconds;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    const int64_t start = (int64_t)number_of(entry, "start_real");
    if (!start || cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (!strcmp(text_of(entry, "sched_status"), "recording")) continue;
    if (start + LIVE_RECORD_LATE_START_SECONDS < now) continue;
    const int64_t wait = (start > now ? start - now : 0) + LIVE_RECORD_LOOK_AFTER_START_SECONDS;
    if (wait < soonest) soonest = (int)wait;
  }
  return soonest;
}

int live_record_entry_running(const cJSON *upcoming, const char *uuid, int64_t now) {
  const cJSON *entry = entry_with_uuid(upcoming, uuid);
  if (!entry) return -1;
  if (!strcmp(text_of(entry, "sched_status"), "recording")) return 1;
  return number_of(entry, "start") <= (double)now && (double)now < number_of(entry, "stop");
}

const char *live_record_skipped_entry(const cJSON *upcoming, uint32_t event_id) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (!cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (!event_id || (uint32_t)number_of(entry, "broadcast") != event_id) continue;
    return text_of(entry, "uuid");
  }
  return "";
}

uint32_t live_record_title_key(const char *title) {
  uint32_t key = 2166136261u;
  for (int i = 0; title[i] && i < TITLE_KEY_BYTES; i++) {
    key = (key ^ (unsigned char)title[i]) * 16777619u;
  }
  return key;
}

uint32_t live_record_same_show(const cJSON *listing, uint32_t title_key, int64_t start,
  int64_t stop) {
  uint32_t found = 0;
  double nearest = 0;
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItem(listing, "entries")) {
    if (live_record_title_key(text_of(event, "title")) != title_key) continue;
    const double event_start = number_of(event, "start");
    if (event_start >= (double)stop || number_of(event, "stop") <= (double)start) continue;
    const double apart = event_start > (double)start ? event_start - (double)start
      : (double)start - event_start;
    if (found && apart >= nearest) continue;
    found = (uint32_t)number_of(event, "eventId");
    nearest = apart;
  }
  return found;
}

int live_record_tuner_free(const struct ui_tuner *tuners, const int *recording, int count,
  uint32_t frequency_hz) {
  for (int i = 0; i < count; i++) {
    if (!strcmp(tuners[i].state, TUNER_IDLE)) return 1;
    if (!held_by_tvheadend(&tuners[i])) continue;
    const int records = !recording || recording[i];
    const int same_frequency = frequency_hz && tuners[i].frequency_hz == frequency_hz;
    if (!records || same_frequency) return 1;
  }
  return 0;
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static int is_manual_entry(const cJSON *entry, const char *channel_uuid, const char *comment) {
  const cJSON *broadcast = cJSON_GetObjectItem(entry, "broadcast");
  const int has_broadcast = cJSON_IsNumber(broadcast) && broadcast->valuedouble > 0;
  return !has_broadcast && !cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled")) &&
    (!channel_uuid || !strcmp(text_of(entry, "channel"), channel_uuid)) &&
    !strcmp(text_of(entry, "comment"), comment);
}

static const struct tvh_series_rule *rule_with_uuid(const struct tvh_series_rule *rules, int count,
  const char *uuid) {
  for (int i = 0; i < count; i++) if (!strcmp(rules[i].uuid, uuid)) return &rules[i];
  return NULL;
}

static const struct tvh_series_rule *series_rule_named(const struct tvh_series_rule *rules,
  int count, const char *title, const char *channel) {
  for (int i = 0; i < count; i++) {
    const struct tvh_series_rule *rule = &rules[i];
    if (!rule->enabled || strcmp(rule->channel, channel)) continue;
    if (!is_series_comment(rule->comment)) continue;
    if (!strcasecmp(rule->name, title)) return rule;
  }
  return NULL;
}

static int held_by_tvheadend(const struct ui_tuner *tuner) {
  return tuner->state[0] && strcmp(tuner->state, TUNER_LIVE) &&
    strcmp(tuner->state, TUNER_CLOSING);
}
