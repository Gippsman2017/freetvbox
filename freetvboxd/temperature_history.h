#ifndef FREETVBOX_TEMPERATURE_HISTORY_H
#define FREETVBOX_TEMPERATURE_HISTORY_H

#include <stdint.h>
#include "ui.h"

#define TEMPERATURE_HISTORY_FILE "/tmp/sda1/freetvbox/temperature.history"
#define TEMPERATURE_HISTORY_CAPACITY 1200
#define TEMPERATURE_HISTORY_DAYS 7

enum temperature_source {
  TEMPERATURE_DISK = 1,
  TEMPERATURE_BOX = 2,
};

struct temperature_sample {
  uint32_t time;
  uint8_t source;
  int8_t celsius;
  uint16_t unused;
};

int temperature_history_add(const char *path, struct temperature_sample sample);
int temperature_history_read(const char *path, struct temperature_sample *samples, int limit);
void temperature_history_summarise(const struct temperature_sample *samples, int count,
  int64_t now, int64_t today_start, struct ui_temperature_history *history);

#endif
