#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "freetvboxd.h"
#include "signal_check.h"
#include "tvh.h"

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static int sensor_checks;
static int failures;

static int tuner_free(void);
static void count_sensor_check(void);
static int checking(void);
static void expect(int condition, const char *what);

int main(void) {
  const struct signal_check_hooks hooks = {tuner_free, count_sensor_check};
  pthread_mutex_lock(&gate);
  expect(!signal_check_open(&hooks), "the check thread starts");
  expect(signal_check_start() && sensor_checks == 1, "a new check reads the sensors");
  expect(signal_check_start() && signal_check_start(), "a request during a check is accepted");
  expect(sensor_checks == 1, "and does not read the sensors again");
  pthread_mutex_unlock(&gate);
  while (checking()) usleep(1000);
  expect(!signal_check_start(), "a check right after the last one is refused");
  expect(sensor_checks == 1, "a refused check does not read the sensors");
  if (failures) return 1;
  printf("signal_check_test: ok\n");
  return 0;
}

cJSON *tvh_get_json(const char *path) {
  (void)path;
  pthread_mutex_lock(&gate);
  pthread_mutex_unlock(&gate);
  return NULL;
}

const char *tvh_string(const cJSON *object, const char *name) {
  (void)object;
  (void)name;
  return "";
}

double tvh_number(const cJSON *object, const char *name) {
  (void)object;
  (void)name;
  return 0;
}

struct freetvboxd_signal freetvboxd_check_signal(uint32_t frequency_hz, uint32_t bandwidth_mhz) {
  (void)frequency_hz;
  (void)bandwidth_mhz;
  return (struct freetvboxd_signal){FREETVBOXD_SIGNAL_NO_TUNER, 0, 0};
}

static int tuner_free(void) {
  return 1;
}

static void count_sensor_check(void) {
  sensor_checks++;
}

static int checking(void) {
  struct ui_signal signal;
  signal_check_copy(&signal);
  return signal.checking;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "signal_check_test: %s\n", what);
  failures++;
}
