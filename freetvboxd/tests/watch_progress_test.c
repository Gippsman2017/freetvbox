#include <stdio.h>
#include "watch_progress.h"

#define MINUTE 60000U

static int failures;

static void expect(int condition, const char *what);

int main(void) {
  expect(watch_progress_of(57 * MINUTE, 60 * MINUTE, 0) == WATCH_PROGRESS_FINISHED,
    "near the end of a finished recording marks it watched");
  expect(watch_progress_of(57 * MINUTE, 60 * MINUTE, 1) == WATCH_PROGRESS_PART,
    "near the end of a growing file while it records is not watched");
  expect(watch_progress_of(10 * MINUTE, 60 * MINUTE, 0) == WATCH_PROGRESS_PART, "part way");
  expect(watch_progress_of(10000, 60 * MINUTE, 0) == WATCH_PROGRESS_START, "under 30 seconds");
  expect(watch_progress_of(10000, 20000, 1) == WATCH_PROGRESS_START,
    "the start of a recording that just began");
  expect(watch_progress_of(118 * MINUTE, 120 * MINUTE, 0) == WATCH_PROGRESS_FINISHED,
    "the tail grows with long recordings");
  expect(watch_progress_of(5 * MINUTE + 15000, 7 * MINUTE, 0) == WATCH_PROGRESS_FINISHED,
    "a quarter before the end of a 7 minute recording marks it watched");
  expect(watch_progress_of(5 * MINUTE, 7 * MINUTE, 0) == WATCH_PROGRESS_PART,
    "2 minutes before the end of a 7 minute recording is part way");
  expect(watch_progress_of(90000, 2 * MINUTE, 0) == WATCH_PROGRESS_FINISHED,
    "a recording under 3 minutes can be watched");
  expect(watch_progress_of(80000, 2 * MINUTE, 0) == WATCH_PROGRESS_PART,
    "a recording under 3 minutes is part way before its last quarter");
  expect(watch_progress_of(9 * MINUTE, 12 * MINUTE, 0) == WATCH_PROGRESS_FINISHED,
    "a 12 minute recording keeps the 3 minute tail");
  expect(watch_progress_of(0, 0, 0) == WATCH_PROGRESS_START, "a recording with no known length");
  expect(watch_progress_of(3 * MINUTE, 0, 0) == WATCH_PROGRESS_PART,
    "a position in a recording with no known length");
  if (failures) {
    fprintf(stderr, "watch_progress_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("watch_progress_test: ok\n");
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "watch_progress_test: %s\n", what);
  failures++;
}
