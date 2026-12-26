#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include "disk_flush.h"
#include "wifi_boot.h"

static int exists(const char *path);
static int touch(const char *path);
static void keep_enabled(const struct wifi_boot_paths *paths);

enum wifi_boot_step wifi_boot_begin(const struct wifi_boot_paths *paths) {
  if (!exists(paths->enabled) && !exists(paths->attempt)) return WIFI_BOOT_OFF;
  if (exists(paths->interface)) {
    keep_enabled(paths);
    return WIFI_BOOT_ALREADY_LOADED;
  }
  if (exists(paths->started_this_boot)) return WIFI_BOOT_STARTED_EARLIER_THIS_BOOT;
  if (touch(paths->started_this_boot)) return WIFI_BOOT_OFF;
  if (exists(paths->attempt)) {
    keep_enabled(paths);
    return WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD;
  }
  if (rename(paths->enabled, paths->attempt)) return WIFI_BOOT_OFF;
  disk_flush(paths->attempt);
  return WIFI_BOOT_LOAD;
}

void wifi_boot_finish(const struct wifi_boot_paths *paths) {
  keep_enabled(paths);
}

const char *wifi_boot_step_name(enum wifi_boot_step step) {
  static const char *const names[] = {"OFF", "LOAD", "ALREADY_LOADED", "STARTED_EARLIER_THIS_BOOT",
    "SKIP_AFTER_UNFINISHED_LOAD"};
  return names[step];
}

static void keep_enabled(const struct wifi_boot_paths *paths) {
  if (!exists(paths->attempt)) return;
  rename(paths->attempt, paths->enabled);
  disk_flush(paths->enabled);
}

static int touch(const char *path) {
  const int fd = open(path, O_WRONLY | O_CREAT, 0644);
  if (fd < 0) return -1;
  close(fd);
  return 0;
}

static int exists(const char *path) {
  return access(path, F_OK) == 0;
}
