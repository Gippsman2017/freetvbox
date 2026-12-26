#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "live_watch_rules.h"

#define SATIP_TITLE "SAT>IP"
#define HTTP_TITLE "HTTP"
#define LOOPBACK "127."
#define MAPPED_LOOPBACK "::ffff:127."
#define EVERY_PID 65535
#define FIRST_PROGRAMME_PID 32
#define TABLE_PIDS_ALLOWED 1

static int http_stops(const cJSON *subscription, const struct live_watch_channel *channels,
  int count, live_watch_locked_fn locked);
static int satip_stops(const cJSON *subscription, const struct live_watch_channel *channels,
  int count, live_watch_locked_fn locked);
static int same_http_streams(const cJSON *before, const cJSON *after, const char *peer);
static int http_stream_of(const cJSON *subscription, const char *peer);
static double id_of(const cJSON *object);
static uint32_t frequency_of(const char *service);
static int has_pid(const cJSON *pids, int wanted);
static int programme_pids(const cJSON *pids);
static const char *text_of(const cJSON *object, const char *name);

enum live_watch_kind live_watch_kind_of(const cJSON *subscription) {
  const char *title = text_of(subscription, "title");
  const char *peer = text_of(subscription, "hostname");
  if (!peer[0]) return LIVE_WATCH_NOTHING;
  if (!strncmp(title, SATIP_TITLE, strlen(SATIP_TITLE))) return LIVE_WATCH_SATIP;
  const int from_box = !strncmp(peer, LOOPBACK, strlen(LOOPBACK)) ||
    !strncmp(peer, MAPPED_LOOPBACK, strlen(MAPPED_LOOPBACK));
  const int signed_in = text_of(subscription, "username")[0] != 0;
  return strcmp(title, HTTP_TITLE) || from_box || signed_in ? LIVE_WATCH_NOTHING
    : LIVE_WATCH_HTTP;
}

int live_watch_stops(const cJSON *subscription, const struct live_watch_channel *channels,
  int count, live_watch_locked_fn locked) {
  const enum live_watch_kind kind = live_watch_kind_of(subscription);
  if (kind == LIVE_WATCH_HTTP) return http_stops(subscription, channels, count, locked);
  if (kind == LIVE_WATCH_SATIP) return satip_stops(subscription, channels, count, locked);
  return 0;
}

int live_watch_connection_of(const cJSON *connection, enum live_watch_kind kind,
  const char *peer) {
  const char *type = kind == LIVE_WATCH_SATIP ? SATIP_TITLE : HTTP_TITLE;
  if (strcmp(text_of(connection, "type"), type) || strcmp(text_of(connection, "peer"), peer)) {
    return 0;
  }
  const cJSON *id = cJSON_GetObjectItem(connection, "id");
  return cJSON_IsNumber(id) && id->valueint > 0 ? id->valueint : 0;
}

int live_watch_lists(const cJSON *subscriptions, const cJSON *subscription) {
  const cJSON *listed;
  cJSON_ArrayForEach(listed, cJSON_GetObjectItem(subscriptions, "entries")) {
    if (id_of(listed) > 0 && id_of(listed) == id_of(subscription)) return 1;
  }
  return 0;
}

int live_watch_connection_playing(const cJSON *subscription, const cJSON *connections,
  const cJSON *before, const cJSON *after) {
  const char *peer = text_of(subscription, "hostname");
  if (!live_watch_lists(before, subscription)) return 0;
  if (!same_http_streams(before, after, peer)) return 0;
  int streams = 0;
  int newer = 0;
  const cJSON *stream;
  cJSON_ArrayForEach(stream, cJSON_GetObjectItem(before, "entries")) {
    if (!http_stream_of(stream, peer)) continue;
    streams++;
    newer += id_of(stream) > id_of(subscription);
  }
  int found = 0;
  int newest_first = 0;
  const cJSON *connection;
  cJSON_ArrayForEach(connection, cJSON_GetObjectItem(connections, "entries")) {
    const int id = live_watch_connection_of(connection, LIVE_WATCH_HTTP, peer);
    if (!id) continue;
    const int same_user = !strcmp(text_of(connection, "user"), text_of(subscription, "username"));
    if (newest_first++ == newer && same_user) found = id;
  }
  return newest_first == streams ? found : 0;
}

static int same_http_streams(const cJSON *before, const cJSON *after, const char *peer) {
  int difference = 0;
  const cJSON *stream;
  cJSON_ArrayForEach(stream, cJSON_GetObjectItem(before, "entries")) {
    if (!http_stream_of(stream, peer)) continue;
    if (!live_watch_lists(after, stream)) return 0;
    difference++;
  }
  cJSON_ArrayForEach(stream, cJSON_GetObjectItem(after, "entries")) {
    difference -= http_stream_of(stream, peer);
  }
  return !difference;
}

static int http_stream_of(const cJSON *subscription, const char *peer) {
  return !strcmp(text_of(subscription, "title"), HTTP_TITLE) &&
    !strcmp(text_of(subscription, "hostname"), peer);
}

static double id_of(const cJSON *object) {
  const cJSON *id = cJSON_GetObjectItem(object, "id");
  return cJSON_IsNumber(id) ? id->valuedouble : 0;
}

static int http_stops(const cJSON *subscription, const struct live_watch_channel *channels,
  int count, live_watch_locked_fn locked) {
  const char *name = text_of(subscription, "channel");
  int known = 0;
  for (int i = 0; name[0] && i < count; i++) {
    if (strcmp(channels[i].name, name)) continue;
    known = 1;
    if (locked(channels[i].uuid) > 0) return 1;
  }
  return name[0] && !known;
}

static int satip_stops(const cJSON *subscription, const struct live_watch_channel *channels,
  int count, live_watch_locked_fn locked) {
  const uint32_t frequency = frequency_of(text_of(subscription, "service"));
  const cJSON *pids = cJSON_GetObjectItem(subscription, "pids");
  const int every = has_pid(pids, EVERY_PID);
  int known = 0;
  for (int i = 0; i < count; i++) {
    const struct live_watch_channel *channel = &channels[i];
    if (channel->frequency_hz != frequency) continue;
    const int main_pid = channel->video_pid ? channel->video_pid : channel->audio_pid;
    if (!main_pid || !(every || has_pid(pids, main_pid))) continue;
    known = 1;
    if (locked(channel->uuid) > 0) return 1;
  }
  return !known && (every || programme_pids(pids) > TABLE_PIDS_ALLOWED);
}

static uint32_t frequency_of(const char *service) {
  for (const char *part = service; part; part = strchr(part, '/')) {
    if (*part == '/') part++;
    char *end = NULL;
    const double megahertz = strtod(part, &end);
    if (end != part && !strncmp(end, " MHz", 4)) return (uint32_t)lround(megahertz * 1e6);
  }
  return 0;
}

static int has_pid(const cJSON *pids, int wanted) {
  const cJSON *pid;
  cJSON_ArrayForEach(pid, pids) {
    if (cJSON_IsNumber(pid) && pid->valueint == wanted) return 1;
  }
  return 0;
}

static int programme_pids(const cJSON *pids) {
  int count = 0;
  const cJSON *pid;
  cJSON_ArrayForEach(pid, pids) count += cJSON_IsNumber(pid) && pid->valueint >= FIRST_PROGRAMME_PID;
  return count;
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}
