#include <stdio.h>
#include <string.h>
#include "late_recordings.h"
#include "record_by_time.h"

#define REMEMBERED_LIMIT 32
#define UUID_TEXT 40

struct remembered_event {
  char recording_uuid[UUID_TEXT];
  int dvb_event_id;
};

static struct remembered_event remembered[REMEMBERED_LIMIT];

static void forget_ended_recordings(const cJSON *entries);
static int still_recorded(const cJSON *entries, const char *uuid);
static struct remembered_event *remembered_event_of(const char *uuid);
static void restore_event_id(cJSON *entry, int dvb_event_id);
static int starts_together(int64_t start, int64_t other);
static int carries_channel(const cJSON *service, const char *channel_uuid);
static int overdue(const cJSON *entry, int follow, int64_t now);
static int extend(const cJSON *entry, int64_t now, const struct late_recordings_steps *steps);
static int extra_minutes_needed(const cJSON *entry, int64_t now);
static int started_in_the_middle(const cJSON *entry);
static int can_be_followed(const cJSON *entry);
static int64_t latest_stop_of(const cJSON *entry);
static int64_t current_stop_of(const cJSON *entry);
static int recording_now(const cJSON *entry);
static int64_t seconds_of(const cJSON *entry, const char *name);
static const char *text_of(const cJSON *entry, const char *name);
static int64_t seconds_until_check(int64_t planned_stop, int64_t now);

enum late_recording_state late_recordings_state(int64_t planned_stop, int recording, int follow,
  int64_t now) {
  const int64_t late = now - planned_stop;
  if (!recording || planned_stop <= 0 || late < LATE_RECORDINGS_GRACE_SECONDS) {
    return LATE_RECORDING_ON_TIME;
  }
  if (!follow || late >= LATE_RECORDINGS_LONGEST_SECONDS) return LATE_RECORDING_OVERDUE;
  return LATE_RECORDING_RUNNING_LATE;
}

int64_t late_recordings_busy_until(int64_t planned_stop, int recording, int64_t now) {
  if (!recording || now < planned_stop) return planned_stop;
  const int64_t next_check = now + 2 * LATE_RECORDINGS_CHECK_SECONDS;
  const int64_t longest = planned_stop + LATE_RECORDINGS_LONGEST_SECONDS;
  return next_check < longest ? next_check : longest;
}

int late_recordings_stop_overdue(const cJSON *upcoming, int follow, int64_t now,
  late_recordings_stop_fn stop) {
  int stopped = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (!overdue(entry, follow, now)) continue;
    const char *uuid = text_of(entry, "uuid");
    const int failed = stop(uuid);
    printf("FREETVBOXD LATE_RECORDING STOP UUID=%s LATE=%lld RC=%d\n", uuid,
      (long long)(now - current_stop_of(entry)), failed);
    stopped += !failed;
  }
  return stopped;
}

void late_recordings_remember_events(cJSON *upcoming) {
  cJSON *entries = cJSON_GetObjectItem(upcoming, "entries");
  if (!cJSON_IsArray(entries)) return;
  forget_ended_recordings(entries);
  cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    const char *uuid = text_of(entry, "uuid");
    if (!recording_now(entry) || !uuid[0]) continue;
    const int dvb_event_id = (int)seconds_of(entry, "dvb_eid");
    struct remembered_event *event = remembered_event_of(uuid);
    if (dvb_event_id <= 0) {
      if (event) restore_event_id(entry, event->dvb_event_id);
      continue;
    }
    if (!event) event = remembered_event_of("");
    if (!event) continue;
    snprintf(event->recording_uuid, sizeof event->recording_uuid, "%s", uuid);
    event->dvb_event_id = dvb_event_id;
  }
}

static void forget_ended_recordings(const cJSON *entries) {
  for (int i = 0; i < REMEMBERED_LIMIT; i++) {
    if (still_recorded(entries, remembered[i].recording_uuid)) continue;
    remembered[i].recording_uuid[0] = 0;
  }
}

static int still_recorded(const cJSON *entries, const char *uuid) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (recording_now(entry) && !strcmp(text_of(entry, "uuid"), uuid)) return 1;
  }
  return 0;
}

static struct remembered_event *remembered_event_of(const char *uuid) {
  for (int i = 0; i < REMEMBERED_LIMIT; i++) {
    if (!strcmp(remembered[i].recording_uuid, uuid)) return &remembered[i];
  }
  return NULL;
}

static void restore_event_id(cJSON *entry, int dvb_event_id) {
  cJSON_DeleteItemFromObject(entry, "dvb_eid");
  cJSON_AddNumberToObject(entry, "dvb_eid", dvb_event_id);
}

int late_recordings_extend(const cJSON *upcoming, int64_t now,
  const struct late_recordings_steps *steps) {
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    const int64_t left = current_stop_of(entry) - now;
    if (left <= 0 || left > LATE_RECORDINGS_LEAD_SECONDS) continue;
    if (can_be_followed(entry)) count += extend(entry, now, steps);
  }
  return count;
}

int late_recordings_still_on(const cJSON *first_listed, struct late_programme programme,
  int64_t now) {
  const cJSON *event = cJSON_GetArrayItem(cJSON_GetObjectItem(first_listed, "entries"), 0);
  if (!event || !programme.event_id) return 0;
  const int64_t start = seconds_of(event, "start");
  const int same_programme = starts_together(start, programme.start) ||
    seconds_of(event, "eventId") == (int64_t)programme.event_id;
  if (same_programme) return start <= now;
  return start > now && start - now <= LATE_RECORDINGS_GUIDE_GAP_SECONDS;
}

int late_recordings_still_broadcast(const cJSON *services, const char *channel_uuid,
  uint16_t dvb_event_id, late_recordings_on_air_fn on_air) {
  if (!dvb_event_id) return 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(services, "entries")) {
    if (!carries_channel(service, channel_uuid)) continue;
    if (on_air((uint16_t)seconds_of(service, "sid"), dvb_event_id)) return 1;
  }
  return 0;
}

static int carries_channel(const cJSON *service, const char *channel_uuid) {
  const cJSON *channel;
  cJSON_ArrayForEach(channel, cJSON_GetObjectItem(service, "channel")) {
    if (cJSON_IsString(channel) && !strcmp(channel->valuestring, channel_uuid)) return 1;
  }
  return 0;
}

static int starts_together(int64_t start, int64_t other) {
  return start - other <= LATE_RECORDINGS_START_SHIFT_SECONDS &&
    other - start <= LATE_RECORDINGS_START_SHIFT_SECONDS;
}

static int overdue(const cJSON *entry, int follow, int64_t now) {
  const int recording = recording_now(entry);
  if (late_recordings_state(current_stop_of(entry), recording, follow, now) ==
    LATE_RECORDING_OVERDUE) return 1;
  return started_in_the_middle(entry) &&
    now >= latest_stop_of(entry) + LATE_RECORDINGS_GRACE_SECONDS;
}

static int extend(const cJSON *entry, int64_t now, const struct late_recordings_steps *steps) {
  const int minutes = extra_minutes_needed(entry, now);
  if (!minutes) return 0;
  const char *uuid = text_of(entry, "uuid");
  const int64_t stop = seconds_of(entry, "stop") + minutes * 60;
  if (!steps->tuner_free_until(uuid, stop)) return 0;
  const struct late_programme programme = {
    .recording_uuid = uuid,
    .event_id = (uint32_t)seconds_of(entry, "broadcast"),
    .dvb_event_id = (uint16_t)seconds_of(entry, "dvb_eid"), .start = seconds_of(entry, "start"),
  };
  if (!steps->still_on(text_of(entry, "channel"), programme, now)) return 0;
  const int failed = steps->save_extra_minutes(uuid, minutes, stop);
  printf("FREETVBOXD LATE_RECORDING EXTEND UUID=%s EXTRA=%d RC=%d\n", uuid, minutes, failed);
  return !failed;
}

static int extra_minutes_needed(const cJSON *entry, int64_t now) {
  const int64_t programme_stop = seconds_of(entry, "stop");
  const int64_t extra = seconds_of(entry, "stop_extra");
  const int64_t current = current_stop_of(entry);
  if (programme_stop + extra * 60 != current) return 0;
  const int64_t minutes = (now + LATE_RECORDINGS_AHEAD_SECONDS - current + 59) / 60;
  return minutes > 0 && current + minutes * 60 <= latest_stop_of(entry)
    ? (int)(extra + minutes)
    : 0;
}

static int started_in_the_middle(const cJSON *entry) {
  return seconds_of(entry, "broadcast") > 0 && can_be_followed(entry);
}

static int can_be_followed(const cJSON *entry) {
  const int has_event = seconds_of(entry, "broadcast") > 0 || seconds_of(entry, "dvb_eid") > 0;
  return recording_now(entry) && has_event &&
    seconds_of(entry, "create") > seconds_of(entry, "start") &&
    strcmp(text_of(entry, "comment"), RECORD_BY_TIME_COMMENT);
}

static int64_t latest_stop_of(const cJSON *entry) {
  const int64_t longest = seconds_of(entry, "stop") + LATE_RECORDINGS_LONGEST_SECONDS;
  const int64_t current = current_stop_of(entry);
  return current > longest ? current : longest;
}

int late_recordings_next_check(const cJSON *upcoming, int follow, int64_t now, int longest_wait) {
  int64_t wait = longest_wait;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (!recording_now(entry)) continue;
    const int64_t until = seconds_until_check(current_stop_of(entry), now);
    if (until < wait) wait = until;
    const int64_t left = current_stop_of(entry) - now;
    if (!follow || left <= 0 || !can_be_followed(entry)) continue;
    const int64_t until_lead = left - LATE_RECORDINGS_LEAD_SECONDS;
    const int64_t lead = until_lead > 0 ? until_lead : LATE_RECORDINGS_LEAD_CHECK_SECONDS;
    if (lead < wait) wait = lead;
  }
  return (int)wait;
}

static int64_t seconds_until_check(int64_t planned_stop, int64_t now) {
  const int64_t until_late = planned_stop + LATE_RECORDINGS_GRACE_SECONDS - now;
  return until_late > 0 ? until_late : LATE_RECORDINGS_CHECK_SECONDS;
}

static int64_t current_stop_of(const cJSON *entry) {
  const int64_t with_extra_time = seconds_of(entry, "stop_real");
  return with_extra_time > 0 ? with_extra_time : seconds_of(entry, "stop");
}

static int recording_now(const cJSON *entry) {
  return !strncmp(text_of(entry, "sched_status"), "recording", 9);
}

static int64_t seconds_of(const cJSON *entry, const char *name) {
  const cJSON *number = cJSON_GetObjectItem(entry, name);
  return cJSON_IsNumber(number) ? (int64_t)number->valuedouble : 0;
}

static const char *text_of(const cJSON *entry, const char *name) {
  const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(entry, name));
  return text ? text : "";
}
