#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "disk_notice.h"

static int failures;
static char path[256];

static void test_old_disk(void);
static void test_young_disk(void);
static void test_worn_sectors_rise(void);
static void test_failing(void);
static void test_unread_disk(void);
static void test_new_disk_rearms(void);
static void test_bad_file(void);
static void test_wording(void);
static struct ui_sensors old_disk(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/disk-notice-%d.txt", (int)getpid());
  test_old_disk();
  test_young_disk();
  test_worn_sectors_rise();
  test_failing();
  test_unread_disk();
  test_new_disk_rearms();
  test_bad_file();
  test_wording();
  unlink(path);
  if (failures) {
    fprintf(stderr, "disk_notice_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("disk_notice_test: ok\n");
  return 0;
}

static void test_old_disk(void) {
  const char *test = "old disk";
  unlink(path);
  disk_notice_load(path);
  const struct ui_sensors sensors = old_disk();
  expect(ui_disk_concern(&sensors) == UI_DISK_CONCERN_OLD, test, "old, not worn");
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_NONE, test, "old age alone shows no message");
  struct ui_sensors older = sensors;
  older.disk_hours += 8766;
  older.disk_new_link_errors = 40;
  older.disk_celsius = 61;
  expect(disk_notice_due(&older) == UI_DISK_CONCERN_NONE, test,
    "more hours, link errors and heat stay quiet");
}

static void test_young_disk(void) {
  const char *test = "young disk";
  unlink(path);
  disk_notice_load(path);
  struct ui_sensors sensors = old_disk();
  sensors.disk_hours = UI_OLD_DISK_HOURS - 1;
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_NONE, test, "no notice");
}

static void test_worn_sectors_rise(void) {
  const char *test = "worn rise";
  unlink(path);
  disk_notice_load(path);
  struct ui_sensors sensors = old_disk();
  disk_notice_seen(&sensors);
  sensors.disk_worn_sectors = 8;
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_WORN, test, "first worn areas");
  disk_notice_seen(&sensors);
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_NONE, test, "same count stays quiet");
  sensors.disk_worn_sectors = 6;
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_NONE, test, "a drop stays quiet");
  sensors.disk_worn_sectors = 20;
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_WORN, test, "a rise shows again");
  disk_notice_seen(&sensors);
  disk_notice_load(path);
  expect(disk_notice_last_seen().worn_sectors == 20, test, "highest count saved");
}

static void test_failing(void) {
  const char *test = "failing";
  unlink(path);
  disk_notice_load(path);
  struct ui_sensors sensors = old_disk();
  sensors.disk_worn_sectors = 8;
  disk_notice_seen(&sensors);
  sensors.disk_passed = 0;
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_FAILING, test, "fail beats worn");
}

static void test_unread_disk(void) {
  const char *test = "unread";
  unlink(path);
  disk_notice_load(path);
  struct ui_sensors sensors = {0};
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_NONE, test, "not read yet");
  sensors.disk_checked = -1;
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_NONE, test, "smartctl unavailable");
}

static void test_new_disk_rearms(void) {
  const char *test = "rearm";
  unlink(path);
  disk_notice_load(path);
  struct ui_sensors sensors = old_disk();
  sensors.disk_worn_sectors = 8;
  disk_notice_seen(&sensors);
  sensors.disk_worn_sectors = 0;
  sensors.disk_hours = 100;
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_NONE, test, "healthy now");
  expect(disk_notice_last_seen().concern == UI_DISK_CONCERN_NONE, test, "lower grade saved");
  sensors.disk_worn_sectors = 1;
  expect(disk_notice_due(&sensors) == UI_DISK_CONCERN_WORN, test, "warns again later");
}

static void test_bad_file(void) {
  const char *test = "bad file";
  FILE *file = fopen(path, "w");
  if (file) {
    fputs("9 -4\n", file);
    fclose(file);
  }
  disk_notice_load(path);
  expect(disk_notice_last_seen().concern == UI_DISK_CONCERN_NONE, test, "ignored");
}

static void test_wording(void) {
  const char *test = "wording";
  struct ui_notice notice;
  struct ui_sensors sensors = old_disk();
  sensors.disk_worn_sectors = 3;
  disk_notice_describe(&sensors, &notice);
  expect(notice.kind == UI_NOTICE_DISK && !strcmp(notice.accept, "Disk health"), test, "buttons");
  expect(!strcmp(notice.title, "The disk is wearing out"), test, "worn title");
  expect(strstr(notice.detail, "Copy recordings you want to keep.") != NULL, test, "advice");
  sensors.disk_passed = 0;
  disk_notice_describe(&sensors, &notice);
  expect(!strcmp(notice.title, "The disk is failing"), test, "failing title");
}

static struct ui_sensors old_disk(void) {
  struct ui_sensors sensors;
  memset(&sensors, 0, sizeof sensors);
  sensors.disk_checked = 1;
  sensors.disk_passed = 1;
  sensors.disk_hours = 74484;
  sensors.disk_starts = 1445;
  sensors.disk_worn_sectors = 0;
  sensors.disk_new_link_errors = 0;
  sensors.disk_celsius = 53;
  return sensors;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "disk_notice_test %s: %s\n", test, what);
  failures++;
}
