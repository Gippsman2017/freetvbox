#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include "process_health.h"

#define STATUS_TEXT_BYTES 4096

static long field_value(const char *text, const char *name);
static int read_text(const char *path, char *out, size_t size);

int process_health_parse_status(const char *text, struct process_health *health) {
  health->rss_kb = field_value(text, "VmRSS:");
  health->hwm_kb = field_value(text, "VmHWM:");
  health->threads = (int)field_value(text, "Threads:");
  return health->rss_kb < 0 || health->hwm_kb < 0 || health->threads < 0;
}

int process_health_count_fds(const char *directory) {
  DIR *listing = opendir(directory);
  if (!listing) return -1;
  int count = 0;
  const struct dirent *entry;
  while ((entry = readdir(listing))) {
    if (entry->d_name[0] != '.') count++;
  }
  closedir(listing);
  return count - 1;
}

int process_health_read(struct process_health *health) {
  char text[STATUS_TEXT_BYTES];
  if (read_text("/proc/self/status", text, sizeof text)) return 1;
  if (process_health_parse_status(text, health)) return 1;
  health->fds = process_health_count_fds("/proc/self/fd");
  return health->fds < 0;
}

int process_health_format(const struct process_health *health, unsigned long lv_mem_used,
  char *out, size_t size) {
  const int length = snprintf(out, size,
    "FREETVBOXD HEALTH RSS_KB=%ld HWM_KB=%ld FDS=%d THREADS=%d LV_MEM_USED=%lu",
    health->rss_kb, health->hwm_kb, health->fds, health->threads, lv_mem_used);
  return length < 0 || (size_t)length >= size;
}

static long field_value(const char *text, const char *name) {
  const size_t name_length = strlen(name);
  for (const char *line = text; line && *line; line = strchr(line, '\n')) {
    if (*line == '\n') line++;
    if (strncmp(line, name, name_length)) continue;
    long value;
    return sscanf(line + name_length, "%ld", &value) == 1 ? value : -1;
  }
  return -1;
}

static int read_text(const char *path, char *out, size_t size) {
  FILE *file = fopen(path, "r");
  if (!file) return 1;
  const size_t length = fread(out, 1, size - 1, file);
  out[length] = '\0';
  fclose(file);
  return length == 0;
}
