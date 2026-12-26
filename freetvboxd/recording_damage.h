#ifndef FREETVBOX_RECORDING_DAMAGE_H
#define FREETVBOX_RECORDING_DAMAGE_H

#include <stdint.h>
#include <string.h>
#include "cjson/cJSON.h"

#define DAMAGED_ERRORS_PER_MINUTE 60
#define DAMAGE_SHORTEST_SECONDS 300
#define FETCH_IMPORT_COMMENT "fetch-import "

static inline int recording_errors_mean_damage(int64_t errors, int64_t seconds) {
  if (errors <= 0 || seconds <= 0) return 0;
  const int64_t counted = seconds < DAMAGE_SHORTEST_SECONDS ? DAMAGE_SHORTEST_SECONDS : seconds;
  return errors * 60 >= counted * DAMAGED_ERRORS_PER_MINUTE;
}

static inline int recording_damaged(const cJSON *entry, int64_t recorded_seconds) {
  const cJSON *errors = cJSON_GetObjectItem(entry, "data_errors");
  const cJSON *status = cJSON_GetObjectItem(entry, "sched_status");
  const cJSON *comment = cJSON_GetObjectItem(entry, "comment");
  if (!cJSON_IsNumber(errors)) return 0;
  if (cJSON_IsString(status) && !strncmp(status->valuestring, "recording", 9)) return 0;
  const int imported = cJSON_IsString(comment) &&
    !strncmp(comment->valuestring, FETCH_IMPORT_COMMENT, strlen(FETCH_IMPORT_COMMENT));
  return !imported && recording_errors_mean_damage(errors->valueint, recorded_seconds);
}

#endif
