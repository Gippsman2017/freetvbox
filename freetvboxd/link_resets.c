#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "durable_file.h"
#include "link_resets.h"

#define RESET_TEXT ": hard resetting link"
#define DISK_PORT_PREFIX "ata"
#define RECORD_SIZE 8192
#define READ_LIMIT 100000
#define KERNEL_FACILITY 0
#define FACILITY_SHIFT 3

int link_resets_note(struct link_resets *resets, const char *record) {
  char *rest = NULL;
  const long priority = strtol(record, &rest, 10);
  if (rest == record || *rest != ',') return 0;
  const char *number = rest + 1;
  const int64_t sequence = strtoll(number, &rest, 10);
  const char *text = strchr(record, ';');
  if (rest == number || !text || sequence < resets->next_record) return 0;
  resets->next_record = sequence + 1;
  if (priority >> FACILITY_SHIFT != KERNEL_FACILITY) return 0;
  if (strncmp(text + 1, DISK_PORT_PREFIX, strlen(DISK_PORT_PREFIX))) return 0;
  const char *line_end = strchr(text, '\n');
  const char *found = strstr(text, RESET_TEXT);
  if (!found || (line_end && found > line_end)) return 0;
  resets->count++;
  return 1;
}

int link_resets_read(struct link_resets *resets, int kernel_log) {
  char record[RECORD_SIZE];
  int added = 0;
  for (int i = 0; i < READ_LIMIT; i++) {
    const ssize_t got = read(kernel_log, record, sizeof record - 1);
    if (got < 0 && (errno == EPIPE || errno == EINTR)) continue;
    if (got <= 0) break;
    record[got] = 0;
    added += link_resets_note(resets, record);
  }
  return added;
}

void link_resets_load(struct link_resets *resets, const char *path) {
  memset(resets, 0, sizeof *resets);
  FILE *file = fopen(path, "r");
  if (!file) return;
  long count = 0;
  long long next_record = 0;
  const int whole = fscanf(file, "%ld %lld", &count, &next_record) == 2;
  fclose(file);
  if (whole && count >= 0 && next_record >= 0) *resets = (struct link_resets){count, next_record};
}

int link_resets_save(const struct link_resets *resets, const char *path) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return 1;
  fprintf(file, "%ld %lld\n", resets->count, (long long)resets->next_record);
  return durable_file_commit(file, temporary, path) != 0;
}
