#ifndef FREETVBOX_NEXT_AIRING_H
#define FREETVBOX_NEXT_AIRING_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"

#define NEXT_AIRING_UUID 33

enum next_airing_finding {
  NEXT_AIRING_NO_ANSWER,
  NEXT_AIRING_NO_RECORDING,
  NEXT_AIRING_NONE,
  NEXT_AIRING_FOUND,
};

struct next_airing {
  uint32_t event_id;
  int64_t start;
  int64_t stop;
  char channel[96];
  char channel_uuid[40];
  int scheduled;
};

enum next_airing_finding next_airing_find(const char *recording_uuid, struct next_airing *out);
enum next_airing_finding next_airing_record(const char *recording_uuid, struct next_airing *out);
int next_airing_pick(const cJSON *recording, const cJSON *events, const cJSON *upcoming,
  int64_t now, struct next_airing *out);
void next_airing_events_path(const char *title, int64_t now, char *out, size_t size);
int next_airing_route(const char *path, char uuid[NEXT_AIRING_UUID]);
int next_airing_run(const char *method, const char *uuid, char **json);

#endif
