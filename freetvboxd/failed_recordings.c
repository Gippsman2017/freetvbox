#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "durable_file.h"
#include "failed_recordings.h"

#define TVHEADEND_DATA_ERROR_LIMIT 10000
#define SHOWN_LIMIT 256

static int failed_only_for_errors(const cJSON *entry);
static int read_shown(const char *path, char shown[][FAILED_RECORDING_UUID]);
static double number_of(const cJSON *entry, const char *name);
static const char *text_of(const cJSON *entry, const char *name);

int failed_recordings_next(const cJSON *failed, const char *shown_path,
  failed_recording_gone_fn gone, failed_recording_ended_fn ended_at,
  char uuid[FAILED_RECORDING_UUID]) {
  char shown[SHOWN_LIMIT][FAILED_RECORDING_UUID];
  const int count = read_shown(shown_path, shown);
  uuid[0] = 0;
  if (count < 0) return 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(failed, "entries")) {
    const char *id = text_of(entry, "uuid");
    if (!id[0] || !failed_only_for_errors(entry) || gone(id)) continue;
    int already = 0;
    for (int i = 0; i < count; i++) already |= !strcmp(shown[i], id);
    if (already || ended_at(text_of(entry, "filename")) < (int64_t)number_of(entry, "stop")) continue;
    snprintf(uuid, FAILED_RECORDING_UUID, "%s", id);
    return 1;
  }
  return 0;
}

int failed_recordings_remember(const char *shown_path, const char *uuid) {
  char shown[SHOWN_LIMIT][FAILED_RECORDING_UUID];
  const int count = read_shown(shown_path, shown);
  if (count < 0) return 1;
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(shown_path, temporary, sizeof temporary);
  if (!file) return 1;
  for (int i = count == SHOWN_LIMIT; i < count; i++) fprintf(file, "%s\n", shown[i]);
  fprintf(file, "%s\n", uuid);
  return durable_file_commit(file, temporary, shown_path) != 0;
}

static int failed_only_for_errors(const cJSON *entry) {
  const cJSON *code = cJSON_GetObjectItem(entry, "errorcode");
  if (!cJSON_IsNumber(code) || code->valuedouble) return 0;
  if (number_of(entry, "data_errors") < TVHEADEND_DATA_ERROR_LIMIT) return 0;
  if (number_of(entry, "filesize") <= 0 || number_of(entry, "fileremoved")) return 0;
  if (number_of(entry, "stop") <= 0 || !text_of(entry, "filename")[0]) return 0;
  return !cJSON_IsTrue(cJSON_GetObjectItem(entry, "norerecord"));
}

static int read_shown(const char *path, char shown[][FAILED_RECORDING_UUID]) {
  FILE *file = fopen(path, "r");
  if (!file) return errno == ENOENT ? 0 : -1;
  int count = 0;
  while (count < SHOWN_LIMIT && fscanf(file, "%39s", shown[count]) == 1) count++;
  const int failed = ferror(file);
  fclose(file);
  return failed ? -1 : count;
}

static double number_of(const cJSON *entry, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(entry, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

static const char *text_of(const cJSON *entry, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(entry, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}
