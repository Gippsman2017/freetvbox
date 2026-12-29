#include <stdio.h>
#include "channel_scan_fresh.h"
#include "channel_scan_rules.h"
#include "durable_file.h"

static uint32_t fresh[CHANNEL_SCAN_MUX_LIMIT];
static int fresh_count;

static void load(const char *path);
static void save(const char *path);
static void remember(uint32_t frequency_hz);

void channel_scan_fresh_open(const char *path) {
  load(path);
  save(path);
}

void channel_scan_fresh_add(const char *path, uint32_t frequency_hz) {
  remember(frequency_hz);
  save(path);
}

void channel_scan_fresh_close(const char *path) {
  remove(path);
  fresh_count = 0;
}

int channel_scan_fresh_has(uint32_t frequency_hz) {
  for (int i = 0; i < fresh_count; i++) if (fresh[i] == frequency_hz) return 1;
  return 0;
}

static void load(const char *path) {
  fresh_count = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  unsigned frequency = 0;
  while (fscanf(file, "%u", &frequency) == 1) remember(frequency);
  fclose(file);
}

static void save(const char *path) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return;
  for (int i = 0; i < fresh_count; i++) fprintf(file, "%u\n", fresh[i]);
  durable_file_commit(file, temporary, path);
}

static void remember(uint32_t frequency_hz) {
  if (!frequency_hz || channel_scan_fresh_has(frequency_hz)) return;
  if (fresh_count < CHANNEL_SCAN_MUX_LIMIT) fresh[fresh_count++] = frequency_hz;
}
