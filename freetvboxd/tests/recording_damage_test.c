#include <stdio.h>
#include "recording_damage.h"

#define HOUR 3600

static int failures;

static void test_rate(void);
static void test_entries(void);
static int damaged(const char *json, int64_t seconds);
static void expect(int condition, const char *what);

int main(void) {
  test_rate();
  test_entries();
  if (failures) return 1;
  printf("recording_damage_test: ok\n");
  return 0;
}

static void test_rate(void) {
  expect(!recording_errors_mean_damage(0, HOUR), "no errors");
  expect(!recording_errors_mean_damage(4, 75 * 60), "4 errors in 75 minutes are normal");
  expect(!recording_errors_mean_damage(563, HOUR), "563 errors in an hour are watchable");
  expect(recording_errors_mean_damage(563, 301), "563 errors in five minutes are damage");
  expect(!recording_errors_mean_damage(3599, HOUR), "just under one a second");
  expect(recording_errors_mean_damage(3600, HOUR), "one a second");
  expect(!recording_errors_mean_damage(299, 10), "a short recording needs 300 errors");
  expect(recording_errors_mean_damage(300, 10), "and is damaged from there");
  expect(!recording_errors_mean_damage(5000, 0), "an unknown length is never damaged");
  expect(!recording_errors_mean_damage(5000, -1), "nor a negative one");
  expect(recording_errors_mean_damage(4294967295LL, 24 * HOUR), "the largest count fits");
}

static void test_entries(void) {
  expect(damaged("{\"data_errors\":9000,\"sched_status\":\"completed\"}", HOUR), "finished");
  expect(!damaged("{\"data_errors\":9000,\"sched_status\":\"recording\"}", HOUR), "still recording");
  expect(!damaged("{\"data_errors\":9000,\"sched_status\":\"recordingError\"}", HOUR),
    "still recording with an error");
  expect(!damaged("{\"data_errors\":9000,\"comment\":\"fetch-import 12 record97\"}", HOUR),
    "imported from Fetch");
  expect(damaged("{\"data_errors\":9000,\"comment\":\"Auto recording: freetvbox fetch-import 1\"}",
    HOUR), "recorded by an imported series");
  expect(!damaged("{}", HOUR), "no count");
  expect(damaged("{\"data_errors\":1e300}", HOUR), "a count above every number");
  expect(!damaged("{\"data_errors\":-1e300}", HOUR), "a count below every number");
}

static int damaged(const char *json, int64_t seconds) {
  cJSON *entry = cJSON_Parse(json);
  const int result = recording_damaged(entry, seconds);
  cJSON_Delete(entry);
  return result;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL recording_damage_test: %s\n", what);
}
