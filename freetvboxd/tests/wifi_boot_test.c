#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "wifi_boot.h"

#define PATH_TEXT 256

struct box {
  char directory[PATH_TEXT];
  char enabled[PATH_TEXT];
  char attempt[PATH_TEXT];
  char interface[PATH_TEXT];
  char started_this_boot[PATH_TEXT];
  char retried[PATH_TEXT];
  struct wifi_boot_paths paths;
};

static int failures;

static void expect(int condition, const char *test, const char *what);
static void test_off_without_markers(void);
static void test_load_then_finish(void);
static void test_exit_during_load_skips_one_boot_then_retries(void);
static void test_restart_in_same_boot_never_loads_twice(void);
static void test_restart_after_load_keeps_enabled(void);
static void test_stuck_box_recovers(void);
static void test_hang_every_time_alternates(void);
static void test_retry_after_a_skipped_boot(void);
static void test_unfinished_retry_waits_for_a_good_load(void);
static void open_box(struct box *box);
static void close_box(struct box *box);
static void new_boot(struct box *box);
static void make(const char *path);
static int exists(const char *path);

int main(void) {
  test_off_without_markers();
  test_load_then_finish();
  test_exit_during_load_skips_one_boot_then_retries();
  test_restart_in_same_boot_never_loads_twice();
  test_restart_after_load_keeps_enabled();
  test_stuck_box_recovers();
  test_hang_every_time_alternates();
  test_retry_after_a_skipped_boot();
  test_unfinished_retry_waits_for_a_good_load();
  if (failures) {
    printf("WIFI BOOT TEST FAILED %d\n", failures);
    return 1;
  }
  printf("WIFI BOOT TEST OK\n");
  return 0;
}

static void test_off_without_markers(void) {
  const char *test = "off without markers";
  struct box box;
  open_box(&box);
  make(box.interface);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_OFF, test, "off");
  expect(!exists(box.enabled) && !exists(box.attempt), test, "no markers made");
  close_box(&box);
}

static void test_load_then_finish(void) {
  const char *test = "load then finish";
  struct box box;
  open_box(&box);
  make(box.enabled);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_LOAD, test, "loads");
  expect(exists(box.attempt) && !exists(box.enabled), test, "attempt during load");
  wifi_boot_finish(&box.paths);
  expect(exists(box.enabled) && !exists(box.attempt), test, "enabled after load");
  close_box(&box);
}

static void test_exit_during_load_skips_one_boot_then_retries(void) {
  const char *test = "exit during load";
  struct box box;
  open_box(&box);
  make(box.enabled);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_LOAD, test, "first boot loads");
  new_boot(&box);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD, test,
    "next boot skips");
  expect(exists(box.enabled) && !exists(box.attempt), test, "skip leaves enabled for the retry");
  new_boot(&box);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_LOAD, test, "boot after the skip loads");
  close_box(&box);
}

static void test_restart_in_same_boot_never_loads_twice(void) {
  const char *test = "restart in same boot";
  struct box box;
  open_box(&box);
  make(box.enabled);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_LOAD, test, "first start loads");
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_STARTED_EARLIER_THIS_BOOT, test,
    "restart before wlan0 does not load");
  make(box.interface);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_ALREADY_LOADED, test,
    "restart after wlan0 does not load");
  expect(exists(box.enabled) && !exists(box.attempt), test, "wlan0 proves the load finished");
  close_box(&box);
}

static void test_restart_after_load_keeps_enabled(void) {
  const char *test = "restart after a finished load";
  struct box box;
  open_box(&box);
  make(box.enabled);
  make(box.interface);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_ALREADY_LOADED, test, "already loaded");
  expect(exists(box.enabled) && !exists(box.attempt), test, "markers unchanged");
  close_box(&box);
}

static void test_stuck_box_recovers(void) {
  const char *test = "box stuck on 0.59.0";
  struct box box;
  open_box(&box);
  make(box.attempt);
  for (int boot = 0; boot < 3; boot++) {
    const enum wifi_boot_step step = wifi_boot_begin(&box.paths);
    if (step == WIFI_BOOT_LOAD) {
      make(box.interface);
      wifi_boot_finish(&box.paths);
    }
    new_boot(&box);
  }
  expect(exists(box.enabled) && !exists(box.attempt), test, "loaded within two boots");
  close_box(&box);
}

static void test_hang_every_time_alternates(void) {
  const char *test = "load hangs every time";
  struct box box;
  open_box(&box);
  make(box.enabled);
  int loads = 0, skips = 0;
  for (int boot = 0; boot < 6; boot++) {
    const enum wifi_boot_step step = wifi_boot_begin(&box.paths);
    loads += step == WIFI_BOOT_LOAD;
    skips += step == WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD;
    new_boot(&box);
  }
  expect(loads == 3 && skips == 3, test, "every other boot runs without Wi-Fi");
  close_box(&box);
}

static void test_retry_after_a_skipped_boot(void) {
  const char *test = "retry after a skipped boot";
  struct box box;
  open_box(&box);
  make(box.attempt);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD, test, "skipped");
  expect(wifi_boot_retry(&box.paths) == WIFI_BOOT_LOAD, test, "loads in the same boot");
  expect(exists(box.attempt) && exists(box.retried), test, "marked during the load");
  make(box.interface);
  wifi_boot_finish(&box.paths);
  expect(exists(box.enabled) && !exists(box.attempt) && !exists(box.retried), test,
    "marks gone after the load");
  expect(wifi_boot_retry(&box.paths) == WIFI_BOOT_ALREADY_LOADED, test, "loads once");
  close_box(&box);
}

static void test_unfinished_retry_waits_for_a_good_load(void) {
  const char *test = "unfinished retry";
  struct box box;
  open_box(&box);
  make(box.attempt);
  wifi_boot_begin(&box.paths);
  wifi_boot_retry(&box.paths);
  new_boot(&box);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD, test,
    "the next boot skips");
  expect(wifi_boot_retry(&box.paths) == WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD, test,
    "no second retry");
  new_boot(&box);
  expect(wifi_boot_begin(&box.paths) == WIFI_BOOT_LOAD, test, "the boot after loads as usual");
  wifi_boot_finish(&box.paths);
  expect(!exists(box.retried), test, "a finished load allows a retry again");
  close_box(&box);
}

static void open_box(struct box *box) {
  snprintf(box->directory, sizeof box->directory, "/tmp/wifi-boot-test-XXXXXX");
  if (!mkdtemp(box->directory)) {
    perror("mkdtemp");
    exit(1);
  }
  snprintf(box->enabled, sizeof box->enabled, "%s/wifi.enabled", box->directory);
  snprintf(box->attempt, sizeof box->attempt, "%s/wifi.attempt", box->directory);
  snprintf(box->interface, sizeof box->interface, "%s/wlan0", box->directory);
  snprintf(box->started_this_boot, sizeof box->started_this_boot, "%s/started",
    box->directory);
  snprintf(box->retried, sizeof box->retried, "%s/wifi.retried", box->directory);
  box->paths = (struct wifi_boot_paths){.enabled = box->enabled, .attempt = box->attempt,
    .interface = box->interface, .started_this_boot = box->started_this_boot,
    .retried = box->retried};
}

static void close_box(struct box *box) {
  unlink(box->enabled);
  unlink(box->attempt);
  unlink(box->interface);
  unlink(box->started_this_boot);
  unlink(box->retried);
  rmdir(box->directory);
}

static void new_boot(struct box *box) {
  unlink(box->started_this_boot);
  unlink(box->interface);
}

static void make(const char *path) {
  FILE *file = fopen(path, "w");
  if (file) fclose(file);
}

static int exists(const char *path) {
  return access(path, F_OK) == 0;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}
