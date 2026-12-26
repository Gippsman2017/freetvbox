#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "mcp_time.h"

#define EVENING_HOUR 18
#define FIRST_YEAR 2000
#define LAST_YEAR 2100
#define FURTHEST_ZONE_HOURS 14
#define DAY (24 * 60 * 60)

struct written_time {
  struct tm parts;
  int has_zone;
  long zone_seconds;
};

static int comes_twice(time_t when);
static int same_clock(const struct tm *a, const struct tm *b);
static int read_word(const char *text, time_t now, struct mcp_time *out);
static const char *read_day(const char *at, struct tm *parts);
static const char *read_clock(const char *at, struct tm *parts);
static const char *read_zone(const char *at, struct written_time *written);
static const char *read_number(const char *at, int digits, int least, int most, int *out);
static const char *skip_fraction(const char *at);
static int days_in_month(int year, int month);

enum mcp_time_answer mcp_time_read(const char *text, time_t now, struct mcp_time *out) {
  memset(out, 0, sizeof *out);
  if (read_word(text, now, out)) return MCP_TIME_READ;
  struct written_time written;
  memset(&written, 0, sizeof written);
  written.parts.tm_isdst = -1;
  const char *at = read_day(text, &written.parts);
  const int day_only = at && !strpbrk(at, "Tt ");
  if (day_only) out->word = MCP_TIME_DAY;
  if (at && (*at == 'T' || *at == 't' || *at == ' ')) at = read_clock(at + 1, &written.parts);
  if (at && *at) at = read_zone(at, &written);
  if (!at || *at) return MCP_TIME_WRONG;
  if (written.has_zone) {
    out->start = timegm(&written.parts) - written.zone_seconds;
    if (day_only) out->stop = out->start + DAY;
    return MCP_TIME_READ;
  }
  struct tm settled = written.parts;
  out->start = mktime(&settled);
  if (day_only) out->stop = mcp_time_local_hour(out->start, 1, 0);
  if (!same_clock(&settled, &written.parts)) return MCP_TIME_SKIPPED;
  return comes_twice(out->start) ? MCP_TIME_TWICE : MCP_TIME_READ;
}

time_t mcp_time_local_hour(time_t now, int days_ahead, int hour) {
  struct tm parts;
  localtime_r(&now, &parts);
  parts.tm_mday += days_ahead;
  parts.tm_hour = hour;
  parts.tm_min = 0;
  parts.tm_sec = 0;
  parts.tm_isdst = -1;
  return mktime(&parts);
}

void mcp_time_local(time_t when, char *out, size_t size) {
  struct tm parts;
  memset(&parts, 0, sizeof parts);
  localtime_r(&when, &parts);
  const int minutes = abs((int)parts.tm_gmtoff) / 60;
  char clock[24];
  out[0] = 0;
  if (!strftime(clock, sizeof clock, "%Y-%m-%dT%H:%M:%S", &parts)) return;
  snprintf(out, size, "%s%c%02d:%02d", clock, parts.tm_gmtoff < 0 ? '-' : '+', minutes / 60,
    minutes % 60);
}

void mcp_time_words(time_t when, char *out, size_t size) {
  struct tm parts;
  memset(&parts, 0, sizeof parts);
  localtime_r(&when, &parts);
  char day[8];
  char month[8];
  out[0] = 0;
  if (!strftime(day, sizeof day, "%a", &parts)) return;
  if (!strftime(month, sizeof month, "%b", &parts)) return;
  snprintf(out, size, "%s %d %s, %d:%02d%s", day, parts.tm_mday, month,
    parts.tm_hour % 12 ? parts.tm_hour % 12 : 12, parts.tm_min, parts.tm_hour < 12 ? "am" : "pm");
}

cJSON *mcp_time_json(time_t when) {
  char local[MCP_TIME_LOCAL_SIZE];
  char words[MCP_TIME_WORDS_SIZE];
  mcp_time_local(when, local, sizeof local);
  mcp_time_words(when, words, sizeof words);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "local", local);
  cJSON_AddStringToObject(json, "text", words);
  return json;
}

static int comes_twice(time_t when) {
  static const int shifts[] = {-3600, -1800, 1800, 3600};
  struct tm parts;
  localtime_r(&when, &parts);
  for (size_t i = 0; i < sizeof shifts / sizeof shifts[0]; i++) {
    const time_t other = when + shifts[i];
    struct tm shifted;
    localtime_r(&other, &shifted);
    if (same_clock(&parts, &shifted)) return 1;
  }
  return 0;
}

static int same_clock(const struct tm *a, const struct tm *b) {
  return a->tm_hour == b->tm_hour && a->tm_min == b->tm_min;
}

static int read_word(const char *text, time_t now, struct mcp_time *out) {
  if (!strcasecmp(text, "now")) *out = (struct mcp_time){now, 0, MCP_TIME_NOW};
  else if (!strcasecmp(text, "today")) {
    *out = (struct mcp_time){now, mcp_time_local_hour(now, 1, 0), MCP_TIME_TODAY};
  }
  else if (!strcasecmp(text, "tonight")) {
    const time_t evening = mcp_time_local_hour(now, 0, EVENING_HOUR);
    *out = (struct mcp_time){now > evening ? now : evening, mcp_time_local_hour(now, 1, 0),
      MCP_TIME_TONIGHT};
  }
  else if (!strcasecmp(text, "tomorrow")) {
    *out = (struct mcp_time){mcp_time_local_hour(now, 1, 0), mcp_time_local_hour(now, 2, 0),
      MCP_TIME_TOMORROW};
  }
  else return 0;
  return 1;
}

static const char *read_day(const char *at, struct tm *parts) {
  int year = 0;
  int month = 0;
  int day = 0;
  at = read_number(at, 4, FIRST_YEAR, LAST_YEAR, &year);
  at = at && *at == '-' ? read_number(at + 1, 2, 1, 12, &month) : NULL;
  at = at && *at == '-' ? read_number(at + 1, 2, 1, days_in_month(year, month), &day) : NULL;
  parts->tm_year = year - 1900;
  parts->tm_mon = month - 1;
  parts->tm_mday = day;
  return at;
}

static const char *read_clock(const char *at, struct tm *parts) {
  at = read_number(at, 2, 0, 23, &parts->tm_hour);
  at = at && *at == ':' ? read_number(at + 1, 2, 0, 59, &parts->tm_min) : NULL;
  if (!at || *at != ':') return at;
  return skip_fraction(read_number(at + 1, 2, 0, 59, &parts->tm_sec));
}

static const char *read_zone(const char *at, struct written_time *written) {
  written->has_zone = 1;
  if (*at == 'Z' || *at == 'z') return at + 1;
  if (*at != '+' && *at != '-') return NULL;
  const int sign = *at == '-' ? -1 : 1;
  int hours = 0;
  int minutes = 0;
  at = read_number(at + 1, 2, 0, FURTHEST_ZONE_HOURS, &hours);
  if (at && *at == ':') at++;
  if (at && *at) at = read_number(at, 2, 0, 59, &minutes);
  written->zone_seconds = sign * (hours * 3600L + minutes * 60L);
  return at;
}

static const char *read_number(const char *at, int digits, int least, int most, int *out) {
  int value = 0;
  for (int i = 0; i < digits; i++) {
    if (at[i] < '0' || at[i] > '9') return NULL;
    value = value * 10 + at[i] - '0';
  }
  *out = value;
  return value >= least && value <= most ? at + digits : NULL;
}

static const char *skip_fraction(const char *at) {
  if (!at || *at != '.') return at;
  const size_t digits = strspn(at + 1, "0123456789");
  return digits ? at + 1 + digits : NULL;
}

static int days_in_month(int year, int month) {
  static const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const int leap = (year % 4 == 0 && year % 100) || year % 400 == 0;
  return days[month] + (month == 2 && leap);
}
