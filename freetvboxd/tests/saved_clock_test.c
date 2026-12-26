#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include "saved_clock.h"

static int failures;

static void test_clock_never_restored(void);
static void test_restored_after_power_cut(void);
static void test_restored_after_clean_reboot(void);
static void test_restored_then_synced(void);
static void start_boot(int restored, int synced, int clean_reboot);
static void touch(const char *path);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  mkdir(SAVED_CLOCK_TEST_DIRECTORY, 0755);
  test_clock_never_restored();
  test_restored_after_power_cut();
  test_restored_after_clean_reboot();
  test_restored_then_synced();
  start_boot(0, 0, 0);
  if (failures) {
    printf("saved_clock_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("saved_clock_test: all passed\n");
  return 0;
}

static void test_clock_never_restored(void) {
  start_boot(0, 0, 0);
  expect(saved_clock_confirmed(), "never restored", "confirmed");
  expect(saved_clock_showable(), "never restored", "shown");
}

static void test_restored_after_power_cut(void) {
  start_boot(1, 0, 0);
  expect(!saved_clock_confirmed(), "power cut", "not confirmed");
  expect(!saved_clock_showable(), "power cut", "hidden until synced");
}

static void test_restored_after_clean_reboot(void) {
  start_boot(1, 0, 1);
  expect(!saved_clock_confirmed(), "clean reboot", "not confirmed");
  expect(!saved_clock_synced(), "clean reboot", "not synced");
  expect(saved_clock_showable(), "clean reboot", "shown at once");
}

static void test_restored_then_synced(void) {
  start_boot(1, 1, 0);
  expect(saved_clock_confirmed(), "synced", "confirmed");
  expect(saved_clock_showable(), "synced", "shown");
}

static void start_boot(int restored, int synced, int clean_reboot) {
  unlink(CLOCK_RESTORED_MARKER);
  unlink(CLOCK_SYNCED_MARKER);
  if (restored) touch(CLOCK_RESTORED_MARKER);
  if (synced) touch(CLOCK_SYNCED_MARKER);
  saved_clock_trust_restored(clean_reboot);
}

static void touch(const char *path) {
  FILE *file = fopen(path, "w");
  if (file) fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("saved_clock_test: %s: expected %s\n", test, what);
  failures++;
}
