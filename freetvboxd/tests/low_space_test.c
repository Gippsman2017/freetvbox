#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "durable_save.h"
#include "low_space.h"

#define GB 1000000000LL
#define RATE (2 * GB)

static int failures;
static char path[256];

static void test_levels(void);
static void test_once_per_level(void);
static void test_rearms_after_room_returns(void);
static void test_saved_across_restart(void);
static void test_unknown(void);
static void test_wording(void);
static int64_t hours(int count);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/low-space-%d.txt", (int)getpid());
  test_levels();
  test_once_per_level();
  test_rearms_after_room_returns();
  test_saved_across_restart();
  test_unknown();
  test_wording();
  durable_save_flush();
  unlink(path);
  if (failures) {
    fprintf(stderr, "low_space_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("low_space_test: ok\n");
  return 0;
}

static void test_levels(void) {
  const char *test = "levels";
  expect(low_space_level(hours(UI_LOW_SPACE_HOURS), RATE) == LOW_SPACE_NONE, test, "at the line");
  expect(low_space_level(hours(UI_LOW_SPACE_HOURS) - 1, RATE) == LOW_SPACE_LOW, test, "below it");
  expect(low_space_level(hours(LOW_SPACE_FULL_HOURS) - 1, RATE) == LOW_SPACE_FULL, test, "full");
}

static void test_once_per_level(void) {
  const char *test = "once";
  durable_save_flush();
  unlink(path);
  low_space_load(path);
  expect(low_space_due(hours(10), RATE) == LOW_SPACE_LOW, test, "first low shows");
  low_space_seen(LOW_SPACE_LOW);
  expect(low_space_due(hours(9), RATE) == LOW_SPACE_NONE, test, "the same level stays quiet");
  expect(low_space_due(hours(1), RATE) == LOW_SPACE_FULL, test, "full shows once more");
  low_space_seen(LOW_SPACE_FULL);
  expect(low_space_due(hours(1), RATE) == LOW_SPACE_NONE, test, "full stays quiet");
  expect(low_space_due(hours(UI_LOW_SPACE_HOURS + 1), RATE) == LOW_SPACE_NONE, test,
    "a little room back stays quiet");
  expect(low_space_last_seen() == LOW_SPACE_FULL, test, "no rearm inside the margin");
}

static void test_rearms_after_room_returns(void) {
  const char *test = "rearm";
  durable_save_flush();
  unlink(path);
  low_space_load(path);
  low_space_seen(LOW_SPACE_LOW);
  expect(low_space_due(hours(LOW_SPACE_CLEAR_HOURS), RATE) == LOW_SPACE_NONE, test, "room back");
  expect(low_space_last_seen() == LOW_SPACE_NONE, test, "forgets the old notice");
  expect(low_space_due(hours(10), RATE) == LOW_SPACE_LOW, test, "a new shortage shows again");
}

static void test_saved_across_restart(void) {
  const char *test = "restart";
  durable_save_flush();
  unlink(path);
  low_space_load(path);
  low_space_seen(LOW_SPACE_LOW);
  durable_save_flush();
  low_space_load(path);
  expect(low_space_last_seen() == LOW_SPACE_LOW, test, "seen level saved off the screen thread");
  expect(low_space_due(hours(10), RATE) == LOW_SPACE_NONE, test, "no repeat after a restart");
  durable_save_flush();
  FILE *file = fopen(path, "w");
  fputs("7\n", file);
  fclose(file);
  low_space_load(path);
  expect(low_space_last_seen() == LOW_SPACE_NONE, test, "a bad file reads as nothing seen");
}

static void test_unknown(void) {
  const char *test = "unknown";
  durable_save_flush();
  unlink(path);
  low_space_load(path);
  expect(low_space_due(-1, RATE) == LOW_SPACE_NONE, test, "unknown room");
  expect(low_space_due(hours(1), 0) == LOW_SPACE_NONE, test, "unknown rate");
}

static void test_wording(void) {
  const char *test = "wording";
  char text[UI_LONG_TEXT];
  low_space_message(LOW_SPACE_LOW, hours(12), RATE, text, sizeof text);
  expect(!strcmp(text, "Recording space is almost full: about 12 hours left"), test, "low");
  low_space_message(LOW_SPACE_FULL, hours(1), RATE, text, sizeof text);
  expect(!strcmp(text, "Recording space is full. Delete recordings to keep recording"), test,
    "full");
}

static int64_t hours(int count) {
  return (int64_t)count * RATE;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "low_space_test %s: %s\n", test, what);
  failures++;
}
