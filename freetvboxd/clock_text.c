#include <stdio.h>
#include <time.h>
#include "clock_text.h"

void clock_text(int64_t at, int clock_24_hour, char *out, size_t size) {
  const time_t moment = (time_t)at;
  struct tm local;
  localtime_r(&moment, &local);
  if (clock_24_hour) {
    strftime(out, size, "%H:%M", &local);
    return;
  }
  const int hour = local.tm_hour % 12 ? local.tm_hour % 12 : 12;
  snprintf(out, size, "%d:%02d%s", hour, local.tm_min, local.tm_hour < 12 ? "am" : "pm");
}
