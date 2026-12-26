#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void sync_of_all_disks(void);
#define sync sync_of_all_disks
#include "disk_flush.c"
#undef sync

static int failures;
static volatile int syncs;
static volatile int stuck;

static void sync_of_all_disks(void) {
  syncs++;
  while (stuck) usleep(10000);
}

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void test_one_disk(void) {
  char folder[] = "/tmp/disk-flush-XXXXXX";
  char path[128];
  if (!mkdtemp(folder)) {
    expect(0, "a folder");
    return;
  }
  snprintf(path, sizeof path, "%s/saved.txt", folder);
  FILE *file = fopen(path, "w");
  if (file) fclose(file);
  stuck = 1;
  const int64_t began = monotonic_ms();
  expect(!disk_flush(path), "a file that was written");
  unlink(path);
  expect(!disk_flush(path), "a file that was deleted");
  snprintf(path, sizeof path, "%s/gone/deeper/saved.txt", folder);
  expect(!disk_flush(path), "a folder that was deleted");
  expect(!disk_flush("saved-here.txt") && !disk_flush("/saved-at-the-top.txt"), "short paths");
  expect(!syncs && monotonic_ms() - began < 2000, "one disk never waits for the others");
  stuck = 0;
  rmdir(folder);
}

static void test_before_restart(void) {
  int64_t began = monotonic_ms();
  expect(!disk_flush_all_before_restart() && syncs == 1 && monotonic_ms() - began < 2000,
    "all disks that answer");
  stuck = 1;
  began = monotonic_ms();
  const int late = disk_flush_all_before_restart();
  const int64_t took = monotonic_ms() - began;
  expect(late && took >= RESTART_LIMIT_MS && took < RESTART_LIMIT_MS + 5000,
    "a disk that does not answer ends at the limit");
  stuck = 0;
  while (finished_count() < 2) usleep(10000);
  expect(!disk_flush_all_before_restart(), "and the next one counts its own flush");
}

int main(void) {
  test_one_disk();
  test_before_restart();
  if (!failures) printf("disk flush tests passed\n");
  return failures != 0;
}
