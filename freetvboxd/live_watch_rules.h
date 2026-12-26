#ifndef FREETVBOX_LIVE_WATCH_RULES_H
#define FREETVBOX_LIVE_WATCH_RULES_H

#include <stdint.h>
#include "cjson/cJSON.h"

#define LIVE_WATCH_PEER 64

enum live_watch_kind {
  LIVE_WATCH_NOTHING,
  LIVE_WATCH_HTTP,
  LIVE_WATCH_SATIP,
};

struct live_watch_channel {
  char uuid[40];
  char name[96];
  uint32_t frequency_hz;
  uint16_t video_pid;
  uint16_t audio_pid;
};

typedef int (*live_watch_locked_fn)(const char *channel_uuid);

enum live_watch_kind live_watch_kind_of(const cJSON *subscription);
int live_watch_stops(const cJSON *subscription, const struct live_watch_channel *channels,
  int count, live_watch_locked_fn locked);
int live_watch_connection_of(const cJSON *connection, enum live_watch_kind kind, const char *peer);
int live_watch_lists(const cJSON *subscriptions, const cJSON *subscription);
int live_watch_connection_playing(const cJSON *subscription, const cJSON *connections,
  const cJSON *before, const cJSON *after);

#endif
