#ifndef FREETVBOX_RECORD_BY_TIME_H
#define FREETVBOX_RECORD_BY_TIME_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"

#define RECORD_BY_TIME_COMMENT "freetvbox: by time"
#define RECORD_BY_TIME_DAYS 14
#define RECORD_BY_TIME_LONGEST_MINUTES (12 * 60)
#define RECORD_BY_TIME_NAME_SIZE 121
#define RECORD_BY_TIME_DAY_SIZE 16
#define RECORD_BY_TIME_UUID_SIZE 40

enum record_by_time_state {
  RECORD_BY_TIME_READY,
  RECORD_BY_TIME_STARTED,
  RECORD_BY_TIME_PASSED,
  RECORD_BY_TIME_TOO_LONG,
  RECORD_BY_TIME_NO_CLOCK,
};

struct record_by_time_day {
  int year;
  int month;
  int day;
};

struct record_by_time_request {
  char channel[RECORD_BY_TIME_UUID_SIZE];
  char name[RECORD_BY_TIME_NAME_SIZE];
  struct record_by_time_day day;
  int start_minute;
  int end_minute;
};

struct record_by_time_plan {
  enum record_by_time_state state;
  int64_t start;
  int64_t stop;
  int minutes;
  int next_day;
  struct record_by_time_day end_day;
};

struct record_by_time_facts {
  enum record_by_time_state state;
  int disk_full;
  int skips_agreed;
  int clash_known;
};

struct record_by_time_entry {
  const char *channel_uuid;
  const char *config_uuid;
  const char *name;
  int64_t start;
  int64_t stop;
  int age_rating;
};

const char *record_by_time_read(const cJSON *body, struct record_by_time_request *request);
struct record_by_time_plan record_by_time_resolve(const struct record_by_time_request *request,
  int64_t now, int clock_known);
int record_by_time_too_far(const struct record_by_time_day *day, int64_t now);
const char *record_by_time_state_name(enum record_by_time_state state);
void record_by_time_day_text(const struct record_by_time_day *day, char *out, size_t size);
void record_by_time_default_name(const char *channel_name, int start_minute, int clock_24_hour,
  char *out, size_t size);
void record_by_time_tidy_name(const char *text, char *out, size_t size);
cJSON *record_by_time_conf(const struct record_by_time_entry *entry);
int record_by_time_listed(const cJSON *upcoming, const struct record_by_time_entry *entry,
  int started);
const char *record_by_time_refusal(const struct record_by_time_facts *facts, int *status);
int record_by_time_names(const cJSON *uuids, const char *uuid);
int record_by_time_is(const char *comment);

#endif
