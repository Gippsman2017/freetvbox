#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "boot_cause.h"

#define QUICK_BOOT_LIMIT 3
#define PATH_TEXT 256

enum reboot_kind {
  POWER_PULL,
  CLEAN_REBOOT,
  SCRIPT_REBOOT,
};

struct box {
  char directory[PATH_TEXT];
  char update_log[PATH_TEXT];
  char unsettled_boots[PATH_TEXT];
  char verdict[PATH_TEXT];
  struct boot_cause_paths paths;
  int restored;
};

static int failures;

static void expect(int condition, const char *test, const char *what);
static void test_reads_last_clean_reboot(void);
static void test_boot_line_consumes_clean_reboot(void);
static void test_ignores_lookalike_lines(void);
static void test_updates_then_watchdog_reboot(void);
static void test_three_power_pulls_restore(void);
static void test_clean_reboot_between_pulls(void);
static void test_restart_in_same_boot(void);
static void test_unhealthy_boot_keeps_count(void);
static void test_long_log_reads_tail(void);
static void test_old_freetvboxd_reboots(void);
static void test_script_reboot_after_two_pulls(void);
static void open_box(struct box *box);
static void close_box(struct box *box);
static void reboot_box(struct box *box, enum reboot_kind kind, const char *reason);
static void boot_box(struct box *box, int healthy);
static void append(const char *path, const char *text);
static int count_in(const char *path);

int main(void) {
  test_reads_last_clean_reboot();
  test_boot_line_consumes_clean_reboot();
  test_ignores_lookalike_lines();
  test_updates_then_watchdog_reboot();
  test_three_power_pulls_restore();
  test_clean_reboot_between_pulls();
  test_restart_in_same_boot();
  test_unhealthy_boot_keeps_count();
  test_long_log_reads_tail();
  test_old_freetvboxd_reboots();
  test_script_reboot_after_two_pulls();
  if (failures) {
    printf("BOOT CAUSE TEST FAILED %d\n", failures);
    return 1;
  }
  printf("BOOT CAUSE TEST OK\n");
  return 0;
}

static void test_reads_last_clean_reboot(void) {
  const char *test = "last clean reboot";
  char reason[BOOT_CAUSE_REASON_TEXT];
  const char *log =
    "2026-12-11 10:00:00 UPDATE 0.31.6 applied\n"
    "2026-12-11 10:00:00 UPDATE clean reboot: update to 0.31.6\n"
    "2026-12-11 10:00:03 UPDATE TVHeadend stopped after 3s\n"
    "2026-12-11 10:00:40 UPDATE trial boot of 0.31.6\n"
    "rm: cannot remove 'x': No such file\n"
    "2026-12-11 10:01:10 UPDATE 0.31.6 confirmed";
  expect(boot_cause_from_log(log, reason, sizeof reason) == BOOT_CAUSE_PLANNED, test, "planned");
  expect(!strcmp(reason, "update to 0.31.6"), test, "reason");
  expect(boot_cause_from_log("", reason, sizeof reason) == BOOT_CAUSE_UNPLANNED, test, "empty log");
  expect(boot_cause_from_log(NULL, reason, sizeof reason) == BOOT_CAUSE_UNPLANNED, test, "no log");
}

static void test_boot_line_consumes_clean_reboot(void) {
  const char *test = "boot line consumes clean reboot";
  const char *log =
    "2026-12-11 10:00:00 UPDATE clean reboot: watchdog\n"
    "2026-12-11 10:00:40 UPDATE boot: after clean reboot for watchdog\n";
  expect(boot_cause_from_log(log, NULL, 0) == BOOT_CAUSE_UNPLANNED, test, "consumed");
}

static void test_ignores_lookalike_lines(void) {
  const char *test = "lookalike lines";
  const char *log =
    "2026-12-11 10:00:00 UPDATE clean reboot: box-restart\n"
    "2026-12-11 10:00:40 UPDATE boot: after clean reboot for box-restart\n"
    "2026-12-11 10:01:00 XUPDATE clean reboot: junk\n"
    "2026-12-11 10:01:00 UPDATE short-boot count cleared: healthy after a clean reboot\n";
  expect(boot_cause_from_log(log, NULL, 0) == BOOT_CAUSE_UNPLANNED, test, "junk is not a reboot");
  expect(boot_cause_from_log("UPDATE clean reboot: deploy", NULL, 0) == BOOT_CAUSE_PLANNED, test,
    "stderr line without a date");
}

static void test_updates_then_watchdog_reboot(void) {
  const char *test = "six updates then a watchdog reboot";
  struct box box;
  open_box(&box);
  boot_box(&box, 1);
  static const char *const versions[] = {"0.31.1", "0.31.2", "0.31.3", "0.31.4", "0.31.5",
    "0.31.6"};
  char reason[64];
  for (size_t i = 0; i < sizeof versions / sizeof versions[0]; i++) {
    snprintf(reason, sizeof reason, "update to %s", versions[i]);
    reboot_box(&box, CLEAN_REBOOT, reason);
    boot_box(&box, 1);
  }
  reboot_box(&box, CLEAN_REBOOT, "watchdog");
  boot_box(&box, 1);
  expect(!box.restored, test, "no restore");
  expect(count_in(box.unsettled_boots) == 0, test, "count cleared");
  close_box(&box);
}

static void test_three_power_pulls_restore(void) {
  const char *test = "three power pulls";
  struct box box;
  open_box(&box);
  reboot_box(&box, CLEAN_REBOOT, "update to 0.31.6");
  boot_box(&box, 1);
  for (int pull = 0; pull < QUICK_BOOT_LIMIT; pull++) {
    reboot_box(&box, POWER_PULL, NULL);
    boot_box(&box, 1);
  }
  expect(box.restored, test, "restored on the third pull");
  close_box(&box);
}

static void test_clean_reboot_between_pulls(void) {
  const char *test = "clean reboot between pulls";
  struct box box;
  open_box(&box);
  reboot_box(&box, POWER_PULL, NULL);
  boot_box(&box, 1);
  reboot_box(&box, POWER_PULL, NULL);
  boot_box(&box, 1);
  reboot_box(&box, CLEAN_REBOOT, "box-restart");
  boot_box(&box, 1);
  reboot_box(&box, POWER_PULL, NULL);
  boot_box(&box, 1);
  expect(!box.restored, test, "no restore");
  expect(count_in(box.unsettled_boots) == 1, test, "count started again");
  close_box(&box);
}

static void test_restart_in_same_boot(void) {
  const char *test = "restart in the same boot";
  struct box box;
  open_box(&box);
  reboot_box(&box, CLEAN_REBOOT, "watchdog");
  expect(boot_cause_note(&box.paths) == BOOT_CAUSE_PLANNED, test, "first start planned");
  expect(boot_cause_note(&box.paths) == BOOT_CAUSE_PLANNED, test, "restart keeps the verdict");
  boot_cause_clear_count(&box.paths);
  expect(boot_cause_note(&box.paths) == BOOT_CAUSE_UNPLANNED, test, "cleared once only");
  close_box(&box);
}

static void test_unhealthy_boot_keeps_count(void) {
  const char *test = "unhealthy boot keeps count";
  struct box box;
  open_box(&box);
  reboot_box(&box, CLEAN_REBOOT, "update to 0.31.6");
  boot_box(&box, 0);
  expect(count_in(box.unsettled_boots) == 1, test, "counted");
  reboot_box(&box, POWER_PULL, NULL);
  boot_box(&box, 1);
  reboot_box(&box, POWER_PULL, NULL);
  boot_box(&box, 1);
  expect(box.restored, test, "pulls after a planned boot still restore");
  close_box(&box);
}

static void test_long_log_reads_tail(void) {
  const char *test = "long log";
  struct box box;
  open_box(&box);
  for (int i = 0; i < 2000; i++) append(box.update_log, "2026-12-11 09:00:00 UPDATE boot: filler");
  reboot_box(&box, CLEAN_REBOOT, "deploy");
  expect(boot_cause_note(&box.paths) == BOOT_CAUSE_PLANNED, test, "planned from the tail");
  close_box(&box);
}

static void test_old_freetvboxd_reboots(void) {
  const char *test = "reboots that only update.sh logs";
  struct box box;
  open_box(&box);
  for (int update = 0; update < 6; update++) {
    reboot_box(&box, SCRIPT_REBOOT, "update to 0.31.x");
    boot_box(&box, 1);
  }
  reboot_box(&box, SCRIPT_REBOOT, "watchdog");
  boot_box(&box, 1);
  expect(!box.restored, test, "no restore");
  expect(count_in(box.unsettled_boots) == 0, test, "count cleared");
  close_box(&box);
}

static void test_script_reboot_after_two_pulls(void) {
  const char *test = "deploy after two pulls";
  struct box box;
  open_box(&box);
  reboot_box(&box, POWER_PULL, NULL);
  boot_box(&box, 1);
  reboot_box(&box, POWER_PULL, NULL);
  boot_box(&box, 1);
  reboot_box(&box, SCRIPT_REBOOT, "deploy");
  boot_box(&box, 1);
  expect(box.restored, test, "restores until the installer updates update.sh");
  close_box(&box);
}

static void open_box(struct box *box) {
  memset(box, 0, sizeof *box);
  snprintf(box->directory, sizeof box->directory, "build/tests/boot-cause-XXXXXX");
  if (!mkdtemp(box->directory)) {
    perror("mkdtemp");
    exit(1);
  }
  snprintf(box->update_log, sizeof box->update_log, "%s/update.log", box->directory);
  snprintf(box->unsettled_boots, sizeof box->unsettled_boots, "%s/unsettled-boots", box->directory);
  snprintf(box->verdict, sizeof box->verdict, "%s/boot-cause", box->directory);
  box->paths.update_log = box->update_log;
  box->paths.unsettled_boots = box->unsettled_boots;
  box->paths.verdict = box->verdict;
}

static void close_box(struct box *box) {
  unlink(box->update_log);
  unlink(box->unsettled_boots);
  unlink(box->verdict);
  rmdir(box->directory);
}

static void reboot_box(struct box *box, enum reboot_kind kind, const char *reason) {
  if (kind == CLEAN_REBOOT) boot_cause_forget_short_boots(&box->paths);
  if (kind != POWER_PULL) {
    char line[128];
    snprintf(line, sizeof line, "2026-12-11 10:00:00 UPDATE clean reboot: %s", reason);
    append(box->update_log, line);
    append(box->update_log, "2026-12-11 10:00:02 UPDATE TVHeadend stopped after 2s");
  }
  unlink(box->verdict);
}

static void boot_box(struct box *box, int healthy) {
  const int count = count_in(box->unsettled_boots) + 1;
  FILE *file = fopen(box->unsettled_boots, "w");
  fprintf(file, "%d\n", count);
  fclose(file);
  if (count >= QUICK_BOOT_LIMIT) {
    box->restored = 1;
    unlink(box->unsettled_boots);
  }
  const enum boot_cause cause = boot_cause_note(&box->paths);
  if (cause == BOOT_CAUSE_PLANNED && healthy) boot_cause_clear_count(&box->paths);
}

static void append(const char *path, const char *text) {
  FILE *file = fopen(path, "a");
  fprintf(file, "%s\n", text);
  fclose(file);
}

static int count_in(const char *path) {
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  int count = 0;
  if (fscanf(file, "%d", &count) != 1) count = 0;
  fclose(file);
  return count;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
