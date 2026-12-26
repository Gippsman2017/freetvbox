#ifndef FREETVBOX_SENSOR_READINGS_H
#define FREETVBOX_SENSOR_READINGS_H

#include <stddef.h>
#include "cjson/cJSON.h"
#include "ui.h"

struct smart_report {
  int passed;
  long hours;
  long power_cycles;
  long reallocated;
  long pending;
  long link_errors;
  int celsius;
  char model[64];
};

struct recording_rate {
  double gb_per_hour;
  int count;
};

int smart_parse(const char *text, struct smart_report *report);
struct recording_rate recording_rate_of(const cJSON *finished);
double guide_days_ahead(const cJSON *latest_event, double now);
int box_celsius_of(int raw);
void tv_name_of(const char *maker_code, const char *monitor_name, char *out, size_t size);
int picture_lines_of(int height);
void tv_model_of(const char *maker_code, const char *monitor_name, char *out, size_t size);
int picture_hertz_of(int hd_system);
void sensors_json_of(const struct ui_sensors *sensors, char *out, size_t size);

#endif
