#ifndef FREETVBOX_SPEED_TEST_RULES_H
#define FREETVBOX_SPEED_TEST_RULES_H

#include <stddef.h>
#include "ui.h"

#define SPEED_TEST_SECONDS 10
#define SPEED_TEST_MEASURE_FORMAT \
  "%{http_code} %{size_download} %{time_starttransfer} %{time_total}\\n"

enum ui_speed_state speed_test_read(const char *measured, double *megabits_per_second);
int speed_test_seconds_left(int64_t started_ms, int64_t now_ms);
void speed_test_json(const struct ui_speed *speed, char *out, size_t size);

#endif
