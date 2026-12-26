#include <stdio.h>
#include <string.h>
#include "durable_save.h"
#include "low_space.h"

static const char *seen_path;
static enum low_space_level seen = LOW_SPACE_NONE;

static int room_cleared(int64_t room_bytes, int64_t bytes_per_hour);
static void remember(enum low_space_level level);
static void fill_seen(FILE *file);

void low_space_load(const char *path) {
  seen_path = path;
  seen = LOW_SPACE_NONE;
  FILE *file = fopen(path, "r");
  if (!file) return;
  int level = 0;
  const int read = fscanf(file, "%d", &level);
  fclose(file);
  if (read == 1 && level >= LOW_SPACE_NONE && level <= LOW_SPACE_FULL) {
    seen = (enum low_space_level)level;
  }
}

enum low_space_level low_space_level(int64_t room_bytes, int64_t bytes_per_hour) {
  if (room_bytes < 0 || bytes_per_hour <= 0) return LOW_SPACE_NONE;
  if (room_bytes < LOW_SPACE_FULL_HOURS * bytes_per_hour) return LOW_SPACE_FULL;
  if (room_bytes < UI_LOW_SPACE_HOURS * bytes_per_hour) return LOW_SPACE_LOW;
  return LOW_SPACE_NONE;
}

enum low_space_level low_space_due(int64_t room_bytes, int64_t bytes_per_hour) {
  if (room_bytes < 0 || bytes_per_hour <= 0) return LOW_SPACE_NONE;
  if (seen != LOW_SPACE_NONE && room_cleared(room_bytes, bytes_per_hour)) {
    remember(LOW_SPACE_NONE);
  }
  const enum low_space_level level = low_space_level(room_bytes, bytes_per_hour);
  return level > seen ? level : LOW_SPACE_NONE;
}

void low_space_seen(enum low_space_level level) {
  if (level > seen) remember(level);
}

enum low_space_level low_space_last_seen(void) {
  return seen;
}

void low_space_message(enum low_space_level level, int64_t room_bytes, int64_t bytes_per_hour,
  char *out, size_t size) {
  if (level == LOW_SPACE_FULL) {
    snprintf(out, size, "Recording space is full. Delete recordings to keep recording");
    return;
  }
  const long hours = bytes_per_hour > 0 ? (long)(room_bytes / bytes_per_hour) : 0;
  snprintf(out, size, "Recording space is almost full: about %ld hours left", hours);
}

static int room_cleared(int64_t room_bytes, int64_t bytes_per_hour) {
  return room_bytes >= LOW_SPACE_CLEAR_HOURS * bytes_per_hour;
}

static void remember(enum low_space_level level) {
  seen = level;
  if (seen_path) durable_save_later(seen_path, fill_seen, 0);
}

static void fill_seen(FILE *file) {
  fprintf(file, "%d\n", (int)seen);
}
