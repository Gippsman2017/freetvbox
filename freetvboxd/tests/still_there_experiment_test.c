#include <stdio.h>
#include "still_there_experiment.h"

static int failures;

static void test_times(void);
static void test_refused(void);
static void expect(int condition, const char *what);

int main(void) {
  test_times();
  test_refused();
  if (failures) return 1;
  printf("still_there_experiment_test: ok\n");
  return 0;
}

static void test_times(void) {
  struct ui_still_there_times times = {0};
  const char *path = "/experiment/still-there?quiet=20&wait=15 HTTP/1.1";
  expect(!still_there_experiment_read(path, &times) && times.quiet_seconds == 20 &&
    times.wait_seconds == 15, "both times are read");
  path = "/experiment/still-there?quiet=1&wait=240 HTTP/1.1";
  expect(!still_there_experiment_read(path, &times) && times.quiet_seconds == 1 &&
    times.wait_seconds == 240, "the shortest and the longest time");
}

static void test_refused(void) {
  static const char *const paths[] = {
    "/experiment/still-there HTTP/1.1", "/experiment/still-there?quiet=20 HTTP/1.1",
    "/experiment/still-there?wait=15&quiet=20 HTTP/1.1",
    "/experiment/still-there?quiet=0&wait=15 HTTP/1.1",
    "/experiment/still-there?quiet=20&wait=-1 HTTP/1.1",
    "/experiment/still-there?quiet=20&wait=241 HTTP/1.1",
    "/experiment/still-there?quiet=99999&wait=15 HTTP/1.1",
    "/experiment/still-there?quiet=20&wait=15x HTTP/1.1",
    "/experiment/still-there?quiet=20&wait=15&more=1 HTTP/1.1",
  };
  for (size_t i = 0; i < sizeof paths / sizeof paths[0]; i++) {
    struct ui_still_there_times times = {7, 8};
    expect(still_there_experiment_read(paths[i], &times) && times.quiet_seconds == 7 &&
      times.wait_seconds == 8, paths[i]);
  }
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "still_there_experiment_test: %s\n", what);
  failures++;
}
