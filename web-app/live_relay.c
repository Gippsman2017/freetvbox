#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "../freetvboxd/cjson/cJSON.h"
#include "api.h"
#include "http.h"
#include "live_relay.h"

#define OUTSIDE_PROFILE "freetvbox-outside"
#define TVHEADEND_STREAM "/stream/channel/%s?profile=" OUTSIDE_PROFILE
#define PROFILE_LIST "/api/profile/list"
#define PROFILE_CREATE "/api/profile/create"
#define PROFILE_UNIMPORTANT 5
#define HOLD_PATH "/outside-stream?channel=%s%s"
#define HOLD_FOR_APP "&app=1"
#define TUNE_TIMEOUT_SECONDS 20
#define HOLD_TIMEOUT_SECONDS 2
#define HANDOVER_WAIT_SECONDS 3
#define RELAY_CHUNK 65536
#define POLL_MS 1000
#define GUEST_CHECK_SECONDS 10

struct live_stream {
  int active;
  unsigned id;
  int stop;
  int upstream;
  int hold;
  int in_app;
  char channel[128];
};

static struct upstream tvheadend;
static struct upstream freetvboxd;
static pthread_mutex_t live_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t live_changed = PTHREAD_COND_INITIALIZER;
static struct live_stream live = {0, 0, 0, -1, -1, 0, ""};

static int take_live(const char *channel_name, int in_app, unsigned *id);
static int wait_for_handover(void);
static void attach_sockets(unsigned id, int upstream, int hold);
static void release_live(unsigned id);
static int still_wanted(unsigned id);
static int open_hold(const char *channel_name, int in_app);
static int relay(int client, int upstream, int hold, unsigned id, struct lock_watch *lock,
  const struct live_relay_guest *guest);
static int guest_refused(const struct live_relay_guest *guest, time_t *next_check);
static void stop_sockets(void);
static int ensure_outside_profile(void);
static int outside_profile_listed(void);
static int hold_closed(int hold);

void live_relay_configure(const struct upstream *tvheadend_target,
  const struct upstream *freetvboxd_target) {
  tvheadend = *tvheadend_target;
  freetvboxd = *freetvboxd_target;
}

int live_relay_serve(int client, const char *channel_uuid, const char *channel_name,
  const struct live_relay_guest *guest) {
  unsigned id = 0;
  if (take_live(channel_name, guest != NULL, &id)) {
    const int busy = guest ? 503 : 409;
    http_reply_error(client, busy, "Live TV is already playing on another screen");
    return busy;
  }
  connection_leave_page_pool();
  if (ensure_outside_profile()) {
    release_live(id);
    http_reply_error(client, 502, "No response from the TV service");
    return 502;
  }
  const int hold = open_hold(channel_name, guest != NULL);
  char path[96];
  snprintf(path, sizeof path, TVHEADEND_STREAM, channel_uuid);
  const int upstream = upstream_open_stream(&tvheadend, path, TUNE_TIMEOUT_SECONDS);
  attach_sockets(id, upstream, hold);
  struct lock_watch lock;
  lock_watch_start(&lock, &freetvboxd, "channel", channel_uuid);
  int status = 502;
  if (upstream < 0) http_reply_error(client, 502, "No response from the TV service");
  else status = relay(client, upstream, hold, id, &lock, guest);
  if (guest && upstream >= 0 && status < 0) {
    http_reply_error(client, 503, "No tuner is free");
    status = 503;
  }
  release_live(id);
  if (upstream >= 0) close(upstream);
  if (hold >= 0) close(hold);
  printf("WEB LIVE_END channel=%s status=%d\n", channel_name, status);
  return status;
}

int live_relay_channel(char *out, size_t size) {
  pthread_mutex_lock(&live_lock);
  snprintf(out, size, "%s", live.active ? live.channel : "");
  const int in_app = live.active && live.in_app;
  pthread_mutex_unlock(&live_lock);
  return in_app;
}

static int take_live(const char *channel_name, int in_app, unsigned *id) {
  pthread_mutex_lock(&live_lock);
  if (live.active && !in_app) {
    live.stop = 1;
    stop_sockets();
  }
  const int free_now = !live.active || !wait_for_handover();
  if (free_now) {
    live.active = 1;
    live.id++;
    live.stop = 0;
    live.upstream = -1;
    live.hold = -1;
    live.in_app = in_app;
    snprintf(live.channel, sizeof live.channel, "%s", channel_name);
    *id = live.id;
  }
  pthread_mutex_unlock(&live_lock);
  return free_now ? 0 : -1;
}

static int wait_for_handover(void) {
  struct timespec deadline;
  clock_gettime(CLOCK_REALTIME, &deadline);
  deadline.tv_sec += HANDOVER_WAIT_SECONDS;
  while (live.active) {
    if (pthread_cond_timedwait(&live_changed, &live_lock, &deadline) == ETIMEDOUT) break;
  }
  return live.active;
}

static void attach_sockets(unsigned id, int upstream, int hold) {
  pthread_mutex_lock(&live_lock);
  if (live.id == id) {
    live.upstream = upstream;
    live.hold = hold;
    if (live.stop) stop_sockets();
  }
  pthread_mutex_unlock(&live_lock);
}

static void release_live(unsigned id) {
  pthread_mutex_lock(&live_lock);
  if (live.id == id) {
    live.active = 0;
    live.upstream = -1;
    live.hold = -1;
    live.channel[0] = 0;
    pthread_cond_broadcast(&live_changed);
  }
  pthread_mutex_unlock(&live_lock);
}

static int still_wanted(unsigned id) {
  pthread_mutex_lock(&live_lock);
  const int wanted = live.id == id && !live.stop;
  pthread_mutex_unlock(&live_lock);
  return wanted;
}

static void stop_sockets(void) {
  if (live.upstream >= 0) shutdown(live.upstream, SHUT_RDWR);
  if (live.hold >= 0) shutdown(live.hold, SHUT_RDWR);
}

static int open_hold(const char *channel_name, int in_app) {
  char encoded[400];
  http_percent_encode(channel_name, encoded, sizeof encoded);
  char path[480];
  snprintf(path, sizeof path, HOLD_PATH, encoded, in_app ? HOLD_FOR_APP : "");
  const int fd = upstream_open_stream(&freetvboxd, path, HOLD_TIMEOUT_SECONDS);
  if (fd < 0) return -1;
  char reply[16] = "";
  const ssize_t got = recv(fd, reply, sizeof reply - 1, 0);
  const int accepted = got >= 12 && !strncmp(reply, "HTTP/1.", 7) && !strncmp(reply + 9, "200", 3);
  if (accepted) return fd;
  close(fd);
  return -1;
}

static int relay(int client, int upstream, int hold, unsigned id, struct lock_watch *lock,
  const struct live_relay_guest *guest) {
  char *chunk = malloc(RELAY_CHUNK);
  if (!chunk) return -1;
  struct pollfd watched[2] = {{upstream, POLLIN, 0}, {hold, POLLIN, 0}};
  const nfds_t count = hold >= 0 ? 2 : 1;
  size_t relayed = 0;
  int quiet_seconds = 0;
  time_t next_check = time(NULL) + GUEST_CHECK_SECONDS;
  while (still_wanted(id) && !lock_watch_locked(lock)) {
    if (guest && guest_refused(guest, &next_check)) break;
    const int ready = poll(watched, count, POLL_MS);
    if (ready < 0 && errno == EINTR) continue;
    if (ready < 0) break;
    if (ready == 0 && ++quiet_seconds >= TUNE_TIMEOUT_SECONDS) break;
    if (ready == 0) continue;
    quiet_seconds = 0;
    if (count == 2 && watched[1].revents && hold_closed(hold)) break;
    if (!watched[0].revents) continue;
    const ssize_t got = recv(upstream, chunk, RELAY_CHUNK, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0 || http_send_all(client, chunk, (size_t)got)) break;
    relayed += (size_t)got;
  }
  free(chunk);
  return relayed ? 200 : -1;
}

static int guest_refused(const struct live_relay_guest *guest, time_t *next_check) {
  const time_t now = time(NULL);
  if (now < *next_check && *next_check - now <= GUEST_CHECK_SECONDS) return 0;
  *next_check = now + GUEST_CHECK_SECONDS;
  return !guest->still_allowed(guest->peer);
}

static int hold_closed(int hold) {
  char ignored[256];
  const ssize_t got = recv(hold, ignored, sizeof ignored, MSG_DONTWAIT);
  if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return 0;
  return got <= 0;
}

static int ensure_outside_profile(void) {
  static pthread_mutex_t profile_lock = PTHREAD_MUTEX_INITIALIZER;
  static int ready;
  pthread_mutex_lock(&profile_lock);
  if (!ready && !outside_profile_listed()) {
    char form[256];
    snprintf(form, sizeof form, "class=profile-mpegts&conf=%%7B%%22name%%22%%3A%%22"
      OUTSIDE_PROFILE "%%22%%2C%%22enabled%%22%%3Atrue%%2C%%22priority%%22%%3A%d%%7D",
      PROFILE_UNIMPORTANT);
    struct upstream_response created;
    if (!upstream_post_form(&tvheadend, PROFILE_CREATE, form, &created)) {
      printf("WEB OUTSIDE_PROFILE CREATED status=%d\n", created.status);
      upstream_response_free(&created);
    }
  }
  if (!ready) ready = outside_profile_listed();
  const int failed = !ready;
  pthread_mutex_unlock(&profile_lock);
  return failed ? -1 : 0;
}

static int outside_profile_listed(void) {
  struct upstream_response response;
  if (upstream_get(&tvheadend, PROFILE_LIST, &response)) return 0;
  cJSON *list = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  int listed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(list, "entries")) {
    const cJSON *name = cJSON_GetObjectItem(entry, "val");
    if (cJSON_IsString(name) && !strcmp(name->valuestring, OUTSIDE_PROFILE)) listed = 1;
  }
  cJSON_Delete(list);
  return listed;
}
