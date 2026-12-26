#include <math.h>
#include <stdio.h>
#include "speed_test_rules.h"

#define SMALLEST_SAMPLE_BYTES 20000
#define SHORTEST_SAMPLE_SECONDS 0.05
#define WHOLE_NUMBERS_FROM 10

static double tidy(double megabits);

enum ui_speed_state speed_test_read(const char *measured, double *megabits_per_second) {
  int http = 0;
  double bytes = 0;
  double first_byte = 0;
  double total = 0;
  *megabits_per_second = 0;
  if (sscanf(measured, "%d %lf %lf %lf", &http, &bytes, &first_byte, &total) != 4) {
    return UI_SPEED_NO_INTERNET;
  }
  if (!http) return UI_SPEED_NO_INTERNET;
  if (http != 200) return UI_SPEED_UNAVAILABLE;
  const double seconds = total - first_byte;
  if (bytes < SMALLEST_SAMPLE_BYTES || seconds < SHORTEST_SAMPLE_SECONDS) {
    return UI_SPEED_NO_INTERNET;
  }
  *megabits_per_second = tidy(bytes * 8 / seconds / 1e6);
  return UI_SPEED_DONE;
}

int speed_test_seconds_left(int64_t started_ms, int64_t now_ms) {
  const int64_t left = SPEED_TEST_SECONDS - (now_ms - started_ms) / 1000;
  return left < 1 ? 1 : left > SPEED_TEST_SECONDS ? SPEED_TEST_SECONDS : (int)left;
}

void speed_test_json(const struct ui_speed *speed, char *out, size_t size) {
  if (speed->state == UI_SPEED_TESTING) {
    snprintf(out, size, "{\"state\":\"testing\",\"seconds_left\":%d}\n", speed->seconds_left);
  } else if (speed->state == UI_SPEED_DONE) {
    snprintf(out, size, "{\"state\":\"done\",\"megabits_per_second\":%g,\"tested_at\":%lld}\n",
      speed->megabits_per_second, (long long)speed->tested_at);
  } else {
    snprintf(out, size, "{\"state\":\"%s\"}\n", speed->state == UI_SPEED_NO_INTERNET ? "failed"
      : speed->state == UI_SPEED_UNAVAILABLE ? "unavailable" : "idle");
  }
}

static double tidy(double megabits) {
  if (megabits >= WHOLE_NUMBERS_FROM) return round(megabits);
  const double tenths = round(megabits * 10) / 10;
  return tenths < 0.1 ? 0.1 : tenths;
}
