#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "library.h"
#include "live_watch.h"
#include "monotonic.h"
#include "own_stream_rules.h"
#include "tvh.h"

#define SUBSCRIPTIONS "/api/status/subscriptions"
#define CONNECTIONS "/api/status/connections"
#define CANCEL "/api/connections/cancel"
#define CHECK_SECONDS 10
#define RETURN_CHECK_SECONDS 2
#define RETURN_WATCH_MS 60000
#define ALREADY_GONE -1
#define READ_TRIES 3
#define CANCELLED_LIMIT 16
#define CANCEL_WAIT_MS 5000
#define CHANNELS_FRESH_MS 600000
#define CHANNELS_RETRY_MS 60000

struct cancelled_stream {
  double id;
  int64_t first_ms;
};

static struct live_watch_hooks hooks;
static struct live_watch_channel channels[LIBRARY_LIMIT];
static int channel_count;
static int64_t channels_due_ms;
static struct cancelled_stream cancelled[CANCELLED_LIMIT];
static int cancelled_next;

static void *keep_watching(void *unused);
static int check_streams(void);
static int outside_players(const cJSON *subscriptions);
static void read_channels(void);
static int stop_stream(const cJSON *subscription);
static int can_stop_alone(const cJSON *subscription);
static int find_connection(const cJSON *subscription);
static int stop_every_stream(const cJSON *subscription, enum live_watch_kind kind);
static int cancel(int id);

void live_watch_start(const struct live_watch_hooks *configured) {
  hooks = *configured;
  pthread_t thread;
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
  if (pthread_create(&thread, &attributes, keep_watching, NULL)) {
    printf("FREETVBOXD LIVE_WATCH FAILED to start\n");
  }
  pthread_attr_destroy(&attributes);
}

static void *keep_watching(void *unused) {
  (void)unused;
  int64_t last_stop_ms = -RETURN_WATCH_MS;
  for (;;) {
    const int returning = monotonic_ms() - last_stop_ms < RETURN_WATCH_MS;
    sleep(returning ? RETURN_CHECK_SECONDS : CHECK_SECONDS);
    if (hooks.needed() && check_streams()) last_stop_ms = monotonic_ms();
  }
  return NULL;
}

static int check_streams(void) {
  cJSON *subscriptions = tvh_get_json(SUBSCRIPTIONS);
  int stopped = 0;
  if (outside_players(subscriptions)) {
    read_channels();
    const cJSON *subscription;
    cJSON_ArrayForEach(subscription, cJSON_GetObjectItem(subscriptions, "entries")) {
      if (!live_watch_stops(subscription, channels, channel_count, hooks.locked)) continue;
      stopped |= stop_stream(subscription);
    }
  }
  cJSON_Delete(subscriptions);
  return stopped;
}

static int outside_players(const cJSON *subscriptions) {
  const cJSON *subscription;
  cJSON_ArrayForEach(subscription, cJSON_GetObjectItem(subscriptions, "entries")) {
    if (live_watch_kind_of(subscription) != LIVE_WATCH_NOTHING) return 1;
  }
  return 0;
}

static void read_channels(void) {
  const int64_t now = monotonic_ms();
  if (channel_count && now < channels_due_ms) return;
  struct library_snapshot *library = malloc(sizeof *library);
  if (!library) return;
  library_copy(library);
  int count = 0;
  int missed = 0;
  for (int i = 0; i < library->channel_count; i++) {
    const struct ui_channel *channel = &library->channels[i];
    if (own_stream_is_id(channel->uuid)) continue;
    struct live_watch_channel *kept = &channels[count];
    struct tvh_live_service service;
    snprintf(kept->uuid, sizeof kept->uuid, "%s", channel->uuid);
    snprintf(kept->name, sizeof kept->name, "%s", channel->name);
    const int unread = !channel->service[0] || tvh_read_live_service(channel->service, &service);
    kept->frequency_hz = unread ? 0 : service.frequency_hz;
    kept->video_pid = unread ? 0 : service.video_pid;
    kept->audio_pid = unread ? 0 : service.audio_pid;
    missed |= unread;
    count++;
  }
  free(library);
  channel_count = count;
  channels_due_ms = now + (missed ? CHANNELS_RETRY_MS : CHANNELS_FRESH_MS);
}

static int stop_stream(const cJSON *subscription) {
  const enum live_watch_kind kind = live_watch_kind_of(subscription);
  const int only_one = kind == LIVE_WATCH_HTTP && can_stop_alone(subscription);
  const int id = only_one ? find_connection(subscription) : 0;
  if (id == ALREADY_GONE) return 0;
  const int stopped = id ? !cancel(id) : stop_every_stream(subscription, kind);
  printf("FREETVBOXD LIVE_WATCH PARENTAL_STOP KIND=%s SCOPE=%s%s\n",
    kind == LIVE_WATCH_SATIP ? "SATIP" : "HTTP", id ? "stream" : "device",
    stopped ? "" : " FAILED");
  return stopped;
}

static int can_stop_alone(const cJSON *subscription) {
  const double id = tvh_number(subscription, "id");
  const int64_t now = monotonic_ms();
  if (id <= 0) return 0;
  for (int i = 0; i < CANCELLED_LIMIT; i++) {
    if (cancelled[i].id == id) return now - cancelled[i].first_ms < CANCEL_WAIT_MS;
  }
  cancelled[cancelled_next] = (struct cancelled_stream){id, now};
  cancelled_next = (cancelled_next + 1) % CANCELLED_LIMIT;
  return 1;
}

static int find_connection(const cJSON *subscription) {
  int id = 0;
  for (int i = 0; i < READ_TRIES && !id; i++) {
    cJSON *before = tvh_get_json(SUBSCRIPTIONS);
    cJSON *connections = tvh_get_json(CONNECTIONS);
    cJSON *after = tvh_get_json(SUBSCRIPTIONS);
    id = live_watch_connection_playing(subscription, connections, before, after);
    if (after && !live_watch_lists(after, subscription)) id = ALREADY_GONE;
    cJSON_Delete(before);
    cJSON_Delete(connections);
    cJSON_Delete(after);
  }
  return id;
}

static int stop_every_stream(const cJSON *subscription, enum live_watch_kind kind) {
  const char *peer = tvh_string(subscription, "hostname");
  cJSON *connections = tvh_get_json(CONNECTIONS);
  int stopped = 0;
  const cJSON *connection;
  cJSON_ArrayForEach(connection, cJSON_GetObjectItem(connections, "entries")) {
    const int id = live_watch_connection_of(connection, kind, peer);
    if (id) stopped |= !cancel(id);
  }
  cJSON_Delete(connections);
  return stopped;
}

static int cancel(int id) {
  char form[32];
  snprintf(form, sizeof form, "id=%d", id);
  return tvh_post_form(CANCEL, form);
}
