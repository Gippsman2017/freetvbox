#ifndef FREETVBOX_FAILED_RECORDINGS_H
#define FREETVBOX_FAILED_RECORDINGS_H

#include <stdint.h>
#include "cjson/cJSON.h"

#define FAILED_RECORDING_UUID 40

typedef int (*failed_recording_gone_fn)(const char *uuid);
typedef int64_t (*failed_recording_ended_fn)(const char *filename);

int failed_recordings_next(const cJSON *failed, const char *shown_path,
  failed_recording_gone_fn gone, failed_recording_ended_fn ended_at,
  char uuid[FAILED_RECORDING_UUID]);
int failed_recordings_remember(const char *shown_path, const char *uuid);

#endif
