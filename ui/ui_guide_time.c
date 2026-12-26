#include <stdio.h>
#include <time.h>
#include "ui_guide_internal.h"

#define DAY_SECONDS 86400

static struct tm local_of(int64_t moment);
static int64_t local_clock_time(int64_t moment, int days, int hour);
static int day_number(int64_t moment);
static const char *meridiem(const struct tm *local);
static int twelve_hour(const struct tm *local);

void ui_guide_format_time(int64_t moment, int clock_24_hour, int compact, char *out, size_t size) {
  const struct tm local = local_of(moment);
  if (clock_24_hour) {
    snprintf(out, size, "%02d:%02d", local.tm_hour, local.tm_min);
    return;
  }
  if (compact && local.tm_min == 0) {
    snprintf(out, size, "%d%s", twelve_hour(&local), meridiem(&local));
    return;
  }
  snprintf(out, size, "%d:%02d%s", twelve_hour(&local), local.tm_min, meridiem(&local));
}

void ui_guide_format_span(int64_t start, int64_t stop, int clock_24_hour, char *out, size_t size) {
  char from[24];
  char to[24];
  ui_guide_format_time(stop, clock_24_hour, 0, to, sizeof to);
  const struct tm start_local = local_of(start);
  const struct tm stop_local = local_of(stop);
  const int same_half = (start_local.tm_hour < 12) == (stop_local.tm_hour < 12);
  if (clock_24_hour || !same_half) {
    ui_guide_format_time(start, clock_24_hour, 0, from, sizeof from);
  } else {
    snprintf(from, sizeof from, "%d:%02d", twelve_hour(&start_local), start_local.tm_min);
  }
  snprintf(out, size, "%s–%s", from, to);
}

void ui_guide_format_day(int64_t moment, int64_t now, int long_form, char *out, size_t size) {
  const int days_ahead = day_number(moment) - day_number(now);
  if (days_ahead == 0) {
    snprintf(out, size, "Today");
    return;
  }
  if (days_ahead == -1) {
    snprintf(out, size, "Yesterday");
    return;
  }
  if (days_ahead == 1) {
    snprintf(out, size, "Tomorrow");
    return;
  }
  const struct tm local = local_of(moment);
  strftime(out, size, long_form ? "%A %-d %B" : "%A %-d", &local);
}

void ui_guide_format_length(int64_t seconds, char *out, size_t size) {
  const int minutes = (int)((seconds + 30) / 60);
  if (minutes >= 60 && minutes % 60) snprintf(out, size, "%dh %d min", minutes / 60, minutes % 60);
  else if (minutes >= 60) snprintf(out, size, "%dh", minutes / 60);
  else snprintf(out, size, "%d min", minutes);
}

int ui_guide_days_between(int64_t from, int64_t to) {
  return day_number(to) - day_number(from);
}

int64_t ui_guide_day_start(int64_t moment, int days) {
  return local_clock_time(moment, days, 0);
}

int64_t ui_guide_today_at(int64_t moment, int hour) {
  return local_clock_time(moment, 0, hour);
}

static struct tm local_of(int64_t moment) {
  const time_t value = (time_t)moment;
  struct tm local;
  localtime_r(&value, &local);
  return local;
}

static int64_t local_clock_time(int64_t moment, int days, int hour) {
  struct tm local = local_of(moment);
  local.tm_mday += days;
  local.tm_hour = hour;
  local.tm_min = 0;
  local.tm_sec = 0;
  local.tm_isdst = -1;
  return (int64_t)mktime(&local);
}

static int day_number(int64_t moment) {
  const struct tm local = local_of(moment);
  return (int)((moment + local.tm_gmtoff) / DAY_SECONDS);
}

static const char *meridiem(const struct tm *local) {
  return local->tm_hour < 12 ? "am" : "pm";
}

static int twelve_hour(const struct tm *local) {
  return local->tm_hour % 12 ? local->tm_hour % 12 : 12;
}
