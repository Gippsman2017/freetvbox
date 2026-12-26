#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "record_by_time.h"

#define MINUTE_SECONDS 60
#define DAY_MINUTES (24 * 60)
#define DAY_SECONDS (DAY_MINUTES * MINUTE_SECONDS)
#define LONGEST_CLOCK_CHANGE_SECONDS (3 * 60 * 60)

static int read_day(const char *text, struct record_by_time_day *day);
static int read_minute(const char *text, int *minute);
static int is_uuid(const char *text);
static int chosen_minutes(const struct record_by_time_request *request);
static int64_t first_instant(int64_t wall);
static int64_t last_instant(int64_t wall);
static void find_instants(int64_t wall, int64_t *early, int64_t *late);
static int64_t instant_after_clock_change(int64_t from, int64_t wall);
static int64_t wall_at(int64_t instant);
static int64_t days_from_civil(int year, int month, int day);
static struct record_by_time_day civil_from_days(int64_t days);
static int64_t day_number(const struct record_by_time_day *day);
static size_t character_size(const unsigned char *at);
static int is_space(const unsigned char *at, size_t size);
static const char *text_of(const cJSON *object, const char *name);
static int64_t seconds_of(const cJSON *object, const char *name);

const char *record_by_time_read(const cJSON *body, struct record_by_time_request *request) {
  memset(request, 0, sizeof *request);
  if (!is_uuid(text_of(body, "channel"))) return "Send the uuid of a channel";
  snprintf(request->channel, sizeof request->channel, "%s", text_of(body, "channel"));
  if (!read_day(text_of(body, "day"), &request->day)) return "Send a day as YYYY-MM-DD";
  if (!read_minute(text_of(body, "start"), &request->start_minute) ||
    !read_minute(text_of(body, "end"), &request->end_minute)) {
    return "Send start and end as HH:MM";
  }
  record_by_time_tidy_name(text_of(body, "name"), request->name, sizeof request->name);
  return NULL;
}

struct record_by_time_plan record_by_time_resolve(const struct record_by_time_request *request,
  int64_t now, int clock_known) {
  const int minutes = chosen_minutes(request);
  const int64_t start_day = day_number(&request->day);
  const int next_day = request->end_minute <= request->start_minute;
  struct record_by_time_plan plan = {
    .state = RECORD_BY_TIME_READY, .minutes = minutes, .next_day = next_day,
    .end_day = civil_from_days(start_day + next_day),
  };
  if (!clock_known) plan.state = RECORD_BY_TIME_NO_CLOCK;
  else if (minutes > RECORD_BY_TIME_LONGEST_MINUTES) plan.state = RECORD_BY_TIME_TOO_LONG;
  if (plan.state != RECORD_BY_TIME_READY) return plan;
  plan.start = first_instant(start_day * DAY_SECONDS + request->start_minute * MINUTE_SECONDS);
  plan.stop = last_instant((start_day + next_day) * DAY_SECONDS +
    request->end_minute * MINUTE_SECONDS);
  if (plan.stop <= plan.start) plan.stop = plan.start + minutes * MINUTE_SECONDS;
  if (plan.stop <= now) plan.state = RECORD_BY_TIME_PASSED;
  else if (plan.start <= now) {
    plan.state = RECORD_BY_TIME_STARTED;
    plan.start = now;
  }
  plan.minutes = (int)((plan.stop - plan.start + MINUTE_SECONDS - 1) / MINUTE_SECONDS);
  return plan;
}

int record_by_time_too_far(const struct record_by_time_day *day, int64_t now) {
  return day_number(day) >= wall_at(now) / DAY_SECONDS + RECORD_BY_TIME_DAYS;
}

const char *record_by_time_state_name(enum record_by_time_state state) {
  static const char *const names[] = {
    [RECORD_BY_TIME_READY] = "ready",
    [RECORD_BY_TIME_STARTED] = "started",
    [RECORD_BY_TIME_PASSED] = "passed",
    [RECORD_BY_TIME_TOO_LONG] = "too_long",
    [RECORD_BY_TIME_NO_CLOCK] = "no_clock",
  };
  return names[state];
}

void record_by_time_day_text(const struct record_by_time_day *day, char *out, size_t size) {
  snprintf(out, size, "%04d-%02d-%02d", day->year, day->month, day->day);
}

void record_by_time_default_name(const char *channel_name, int start_minute, int clock_24_hour,
  char *out, size_t size) {
  const int hour = start_minute / 60;
  const int minute = start_minute % 60;
  const char *half = hour < 12 ? "am" : "pm";
  char name[RECORD_BY_TIME_NAME_SIZE];
  if (clock_24_hour) snprintf(name, sizeof name, "%.100s %02d:%02d", channel_name, hour, minute);
  else snprintf(name, sizeof name, "%.100s %d:%02d%s", channel_name, hour % 12 ? hour % 12 : 12,
    minute, half);
  record_by_time_tidy_name(name, out, size);
}

void record_by_time_tidy_name(const char *text, char *out, size_t size) {
  size_t used = 0;
  int space_waiting = 0;
  const unsigned char *at = (const unsigned char *)text;
  while (*at) {
    const size_t length = character_size(at);
    if (!length || is_space(at, length)) {
      space_waiting = used > 0;
      at += length ? length : 1;
      continue;
    }
    if (used + (size_t)space_waiting + length >= size) break;
    if (space_waiting) out[used++] = ' ';
    space_waiting = 0;
    memcpy(out + used, at, length);
    used += length;
    at += length;
  }
  out[used] = 0;
}

cJSON *record_by_time_conf(const struct record_by_time_entry *entry) {
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddStringToObject(conf, "channel", entry->channel_uuid);
  cJSON_AddNumberToObject(conf, "start", (double)entry->start);
  cJSON_AddNumberToObject(conf, "stop", (double)entry->stop);
  cJSON_AddNumberToObject(conf, "start_extra", 0);
  cJSON_AddNumberToObject(conf, "stop_extra", 0);
  cJSON_AddStringToObject(cJSON_AddObjectToObject(conf, "title"), "eng", entry->name);
  cJSON *never_linked_to_a_programme = cJSON_AddObjectToObject(conf, "episode");
  cJSON_AddNumberToObject(never_linked_to_a_programme, "scnt", 1);
  if (entry->age_rating > 0) cJSON_AddNumberToObject(conf, "age_rating", entry->age_rating);
  cJSON_AddStringToObject(conf, "config_name", entry->config_uuid);
  cJSON_AddStringToObject(conf, "comment", RECORD_BY_TIME_COMMENT);
  return conf;
}

int record_by_time_listed(const cJSON *upcoming, const struct record_by_time_entry *entry,
  int started) {
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItem(upcoming, "entries")) {
    if (!record_by_time_is(text_of(item, "comment"))) continue;
    if (strcmp(text_of(item, "channel"), entry->channel_uuid)) continue;
    if (seconds_of(item, "stop") != entry->stop) continue;
    const int64_t start = seconds_of(item, "start");
    if (started ? start <= entry->start : start == entry->start) return 1;
  }
  return 0;
}

const char *record_by_time_refusal(const struct record_by_time_facts *facts, int *status) {
  *status = 409;
  if (facts->state == RECORD_BY_TIME_NO_CLOCK) {
    return "The box clock is not set. Check the internet connection of the box, then try again";
  }
  if (facts->state == RECORD_BY_TIME_TOO_LONG) {
    return "Choose an end time within 12 hours of the start time";
  }
  if (facts->state == RECORD_BY_TIME_PASSED) return "This time has passed. Choose a later time";
  if (facts->disk_full && facts->state == RECORD_BY_TIME_STARTED) {
    return "The recordings disk is full. Delete recordings to make room";
  }
  if (!facts->skips_agreed) return "The clash has changed. Check it, then try again";
  *status = 503;
  return facts->clash_known ? NULL : "The recorder is not ready yet";
}

int record_by_time_names(const cJSON *uuids, const char *uuid) {
  const cJSON *item;
  cJSON_ArrayForEach(item, uuids) {
    if (cJSON_IsString(item) && !strcmp(item->valuestring, uuid)) return 1;
  }
  return 0;
}

int record_by_time_is(const char *comment) {
  return !strcmp(comment, RECORD_BY_TIME_COMMENT);
}

static int read_day(const char *text, struct record_by_time_day *day) {
  int used = 0;
  if (strlen(text) != 10 || strspn(text, "0123456789-") != 10) return 0;
  if (sscanf(text, "%4d-%2d-%2d%n", &day->year, &day->month, &day->day, &used) != 3) return 0;
  if (used != 10 || day->year < 2000 || day->month < 1 || day->day < 1) return 0;
  const struct record_by_time_day same = civil_from_days(day_number(day));
  return same.year == day->year && same.month == day->month && same.day == day->day;
}

static int read_minute(const char *text, int *minute) {
  int hours = 0;
  int minutes = 0;
  int used = 0;
  if (strlen(text) != 5 || strspn(text, "0123456789:") != 5) return 0;
  if (sscanf(text, "%2d:%2d%n", &hours, &minutes, &used) != 2 || used != 5) return 0;
  if (hours > 23 || minutes > 59) return 0;
  *minute = hours * 60 + minutes;
  return 1;
}

static int is_uuid(const char *text) {
  return strlen(text) == 32 && strspn(text, "0123456789abcdef") == 32;
}

static int chosen_minutes(const struct record_by_time_request *request) {
  const int minutes = request->end_minute - request->start_minute;
  return minutes > 0 ? minutes : minutes + DAY_MINUTES;
}

static int64_t first_instant(int64_t wall) {
  int64_t early;
  int64_t late;
  find_instants(wall, &early, &late);
  return early;
}

static int64_t last_instant(int64_t wall) {
  int64_t early;
  int64_t late;
  find_instants(wall, &early, &late);
  return late;
}

static void find_instants(int64_t wall, int64_t *early, int64_t *late) {
  const int64_t near = wall - (wall_at(wall) - wall);
  const int64_t with_offset_before = wall - (wall_at(near - DAY_SECONDS) - (near - DAY_SECONDS));
  const int64_t with_offset_after = wall - (wall_at(near + DAY_SECONDS) - (near + DAY_SECONDS));
  const int before_exists = wall_at(with_offset_before) == wall;
  const int after_exists = wall_at(with_offset_after) == wall;
  if (before_exists || after_exists) {
    *early = before_exists ? with_offset_before : with_offset_after;
    *late = after_exists ? with_offset_after : with_offset_before;
    return;
  }
  *early = instant_after_clock_change(with_offset_after, wall);
  *late = *early;
}

static int64_t instant_after_clock_change(int64_t from, int64_t wall) {
  int64_t instant = from;
  while (wall_at(instant) < wall && instant < from + LONGEST_CLOCK_CHANGE_SECONDS) {
    instant += MINUTE_SECONDS;
  }
  return instant;
}

static int64_t wall_at(int64_t instant) {
  const time_t moment = (time_t)instant;
  struct tm local;
  localtime_r(&moment, &local);
  return days_from_civil(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday) * DAY_SECONDS +
    local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
}

static int64_t days_from_civil(int year, int month, int day) {
  const int64_t years = year - (month <= 2);
  const int64_t era = years / 400;
  const int64_t year_of_era = years - era * 400;
  const int64_t day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const int64_t day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return era * 146097 + day_of_era - 719468;
}

static struct record_by_time_day civil_from_days(int64_t days) {
  const int64_t shifted = days + 719468;
  const int64_t era = shifted / 146097;
  const int64_t day_of_era = shifted - era * 146097;
  const int64_t year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 -
    day_of_era / 146096) / 365;
  const int64_t day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 -
    year_of_era / 100);
  const int64_t month_from_march = (5 * day_of_year + 2) / 153;
  const int month = (int)(month_from_march < 10 ? month_from_march + 3 : month_from_march - 9);
  return (struct record_by_time_day){
    (int)(year_of_era + era * 400 + (month <= 2)), month,
    (int)(day_of_year - (153 * month_from_march + 2) / 5 + 1),
  };
}

static int64_t day_number(const struct record_by_time_day *day) {
  return days_from_civil(day->year, day->month, day->day);
}

static size_t character_size(const unsigned char *at) {
  const size_t size = at[0] < 0x80 ? 1 : at[0] >= 0xc2 && at[0] < 0xe0 ? 2
    : (at[0] & 0xf0) == 0xe0 ? 3 : at[0] >= 0xf0 && at[0] < 0xf5 ? 4 : 0;
  for (size_t i = 1; i < size; i++) if ((at[i] & 0xc0) != 0x80) return 0;
  return size;
}

static int is_space(const unsigned char *at, size_t size) {
  if (size == 1) return at[0] <= ' ' || at[0] == 0x7f;
  if (size == 2) return at[0] == 0xc2 && at[1] <= 0xa0;
  const int joins_emoji = at[2] == 0x8c || at[2] == 0x8d;
  const int marks_or_line_ends = at[0] == 0xe2 && at[1] == 0x80 && !joins_emoji &&
    (at[2] <= 0x8f || (at[2] >= 0xa8 && at[2] <= 0xaf));
  return size == 3 && (marks_or_line_ends || (at[0] == 0xef && at[1] == 0xbb && at[2] == 0xbf));
}

static const char *text_of(const cJSON *object, const char *name) {
  const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(object, name));
  return text ? text : "";
}

static int64_t seconds_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? (int64_t)item->valuedouble : 0;
}
