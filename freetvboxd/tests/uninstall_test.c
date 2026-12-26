#include <stdio.h>
#include <string.h>
#include "disk_screen.h"
#include "uninstall.h"

static int failures;

static void expect(int condition, const char *test, const char *what);
static void test_summary(void);
static void test_summary_missing(void);
static void test_refusal(void);
static void test_blocked(void);
static void test_boot_files(void);
static void test_screen_fits(void);
static void test_screen_program_name(void);
static void test_expiry_pause(void);
static void test_level(void);
static void test_script_version(void);

int main(void) {
  test_summary();
  test_summary_missing();
  test_refusal();
  test_blocked();
  test_boot_files();
  test_screen_fits();
  test_screen_program_name();
  test_expiry_pause();
  test_level();
  test_script_version();
  if (failures) {
    printf("uninstall_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("uninstall_test: all passed\n");
  return 0;
}

static void test_summary(void) {
  struct uninstall_summary summary;
  const char text[] = "fetch_recordings=32\nfetch_bytes=84710251848\nset_aside=2\n"
    "set_aside_bytes=10\nfreetvbox_recordings=5\nfreetvbox_bytes=473725032\nkept_recordings=3\n";
  expect(uninstall_parse_summary(text, &summary) == 0, "summary", "parses");
  expect(summary.fetch_recordings == 32, "summary", "Fetch recordings");
  expect(summary.set_aside == 2, "summary", "set aside");
  expect(summary.kept_recordings == 3, "summary", "kept recordings");
  expect(summary.freetvbox_recordings == 5, "summary", "Freetvbox recordings");
  expect(summary.freetvbox_bytes > 473725031 && summary.freetvbox_bytes < 473725033, "summary",
    "bytes past 2 GB");
}

static void test_summary_missing(void) {
  struct uninstall_summary summary;
  expect(uninstall_parse_summary("set_aside=1\n", &summary) == -1, "summary missing", "refused");
  expect(uninstall_parse_summary(NULL, &summary) == -1, "summary missing", "no text");
  expect(uninstall_parse_summary("xfetch_recordings=3\nfreetvbox_recordings=1\n", &summary) == -1,
    "summary missing", "key must start a line");
}

static void test_refusal(void) {
  char message[64];
  expect(uninstall_parse_refusal("REFUSED A recording is in progress.\nmore\n", message,
    sizeof message), "refusal", "found");
  expect(!strcmp(message, "A recording is in progress."), "refusal", "first line only");
  expect(!uninstall_parse_refusal("fetch_recordings=1\n", message, sizeof message), "refusal",
    "none in a summary");
  expect(message[0] == 0, "refusal", "message cleared");
  char small[8];
  uninstall_parse_refusal("REFUSED A long reason\n", small, sizeof small);
  expect(strlen(small) == 7, "refusal", "cut to fit");
}

static void test_blocked(void) {
  char message[96];
  expect(uninstall_parse_refusal("blocked=An update is being checked.\n", message, sizeof message),
    "blocked", "found");
  expect(!strcmp(message, "An update is being checked."), "blocked", "text");
}

static void test_boot_files(void) {
  const char ready[] = "uninstall_requested && uninstall_boot\n";
  const char old[] = "update_step boot\n";
  expect(uninstall_boot_files_ready(ready, ready, 1), "boot files", "both ready");
  expect(!uninstall_boot_files_ready(ready, old, 1), "boot files", "old good copy");
  expect(!uninstall_boot_files_ready(old, ready, 1), "boot files", "old boot.sh");
  expect(!uninstall_boot_files_ready(ready, ready, 0), "boot files", "no uninstall.sh");
  expect(!uninstall_boot_files_ready(NULL, ready, 1), "boot files", "missing boot.sh");
}

static void test_expiry_pause(void) {
  expect(uninstall_expiry_paused(UNINSTALL_RESTARTING, 1000, 1119), "expiry pause", "restarting");
  expect(!uninstall_expiry_paused(UNINSTALL_RESTARTING, 1000, 1120), "expiry pause",
    "restarting for 2 minutes");
  expect(uninstall_expiry_paused(UNINSTALL_REQUESTING, 1000, 1001), "expiry pause", "requesting");
  expect(!uninstall_expiry_paused(UNINSTALL_CLOSED, 1000, 1001), "expiry pause", "closed");
}

static void test_screen_program_name(void) {
  expect(disk_screen_started_as(UNINSTALL_SCREEN_COPY), "screen name", "the uninstall copy");
  expect(disk_screen_started_as("/root/freetvbox/disk-screen"), "screen name", "the disk screen");
  expect(!disk_screen_started_as("/tmp/sda1/freetvbox/freetvboxd"), "screen name", "freetvboxd");
}

static void test_screen_fits(void) {
  expect(uninstall_screen_fits(2 * 3e6 + 65536, 3e6), "screen fits", "exactly twice plus 64 KB");
  expect(!uninstall_screen_fits(2 * 3e6 + 65535, 3e6), "screen fits", "one byte short");
  expect(!uninstall_screen_fits(1e9, 0), "screen fits", "unknown size");
}

static void test_level(void) {
  expect(!strcmp(uninstall_level(1), "a"), "level", "yes keeps recordings and settings");
  expect(!strcmp(uninstall_level(0), "b"), "level", "no deletes them");
}

static void test_script_version(void) {
  expect(uninstall_script_current("#!/bin/sh\nuninstall_script_version=2\nroot=\n"), "script version",
    "the current script");
  expect(!uninstall_script_current("#!/bin/sh\nroot=${UNINSTALL_ROOT:-}\n"), "script version",
    "0.63.4 script with no version");
  expect(!uninstall_script_current("#!/bin/sh\nuninstall_script_version=1\n"), "script version",
    "an older version");
  expect(!uninstall_script_current(NULL), "script version", "no script");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
