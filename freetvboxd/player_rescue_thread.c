#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "box_restart.h"
#include "channel_scan.h"
#include "durable_file.h"
#include "monotonic.h"
#include "player_rescue_thread.h"
#include "saved_clock.h"
#include "tvh.h"
#include "update_standby.h"
#include "updates.h"
#include "vendor_call_log.h"
#include "vendor_player.h"

#define POLL_US 500000
#define READ_EVERY_MS 2000
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000"

static pthread_mutex_t view_lock = PTHREAD_MUTEX_INITIALIZER;
static struct player_rescue_view shown;
static const char *restarts_path;
static struct player_rescue_restarts restarts;
static int restarts_not_saved;
static int restart_asked;
static int restart_started;

static void *watch_player(void *argument);
static struct player_rescue_view look(const struct player_rescue_view *before);
static int recording_still_expected(const struct player_rescue_view *before, int64_t now);
static void publish(const struct player_rescue_view *view);
static void log_change(const struct player_rescue_view *before,
  const struct player_rescue_view *now);
static void restart_by_itself(struct player_rescue_view *now);
static int still_wants_restart(const struct player_rescue_restarts *before,
  struct player_rescue_view *now);
static void load_restarts(void);
static int save_restarts(void);

void player_rescue_start(const char *path) {
  restarts_path = path;
  load_restarts();
  pthread_t thread;
  if (!pthread_create(&thread, NULL, watch_player, NULL)) pthread_detach(thread);
}

void player_rescue_copy(struct player_rescue_view *view) {
  pthread_mutex_lock(&view_lock);
  *view = shown;
  pthread_mutex_unlock(&view_lock);
}

void player_rescue_ask_restart(void) {
  __atomic_store_n(&restart_asked, 1, __ATOMIC_RELEASE);
}

void player_rescue_restart_now(void) {
  if (__atomic_exchange_n(&restart_started, 1, __ATOMIC_ACQ_REL)) return;
  printf("FREETVBOXD PLAYER RESCUE RESTART\n");
  update_standby_keep_for_restart();
  box_restart_past_a_scan();
}

static void *watch_player(void *argument) {
  (void)argument;
  struct player_rescue_view now = {0};
  int64_t next_read_ms = 0;
  while (!__atomic_load_n(&restart_started, __ATOMIC_ACQUIRE)) {
    usleep(POLL_US);
    const int asked = __atomic_exchange_n(&restart_asked, 0, __ATOMIC_ACQ_REL);
    const int stopped = vendor_stopped_for_good();
    if (stopped && !asked && now.plan && monotonic_ms() < next_read_ms) continue;
    const struct player_rescue_view before = now;
    now = stopped ? look(&before) : (struct player_rescue_view){0};
    next_read_ms = monotonic_ms() + READ_EVERY_MS;
    log_change(&before, &now);
    publish(&now);
    if (asked && now.plan == PLAYER_RESCUE_RESTART) restart_by_itself(&now);
  }
  return argument;
}

static struct player_rescue_view look(const struct player_rescue_view *before) {
  cJSON *upcoming = tvh_get_json(UPCOMING_PATH);
  const int64_t now = time(NULL);
  if (!upcoming && recording_still_expected(before, now)) return *before;
  struct player_rescue_input input = {.stopped_for_good = vendor_stopped_for_good(),
    .updating = updates_restart_expected(), .tvheadend_answered = upcoming != NULL,
    .scanning = channel_scan_running(),
    .recent_restarts = player_rescue_recent(&restarts, now),
    .restarts_not_saved = restarts_not_saved};
  player_rescue_read_upcoming(upcoming, now, &input.recordings);
  cJSON_Delete(upcoming);
  return (struct player_rescue_view){player_rescue_decide(&input), input.recordings,
    input.recent_restarts, saved_clock_showable()};
}

static int recording_still_expected(const struct player_rescue_view *before, int64_t now) {
  return before->plan == PLAYER_RESCUE_AFTER_RECORDING && before->recordings.ends_at > now &&
    vendor_stopped_for_good();
}

static void publish(const struct player_rescue_view *view) {
  pthread_mutex_lock(&view_lock);
  shown = *view;
  pthread_mutex_unlock(&view_lock);
}

static void log_change(const struct player_rescue_view *before,
  const struct player_rescue_view *now) {
  if (before->plan == now->plan) return;
  static const char *const names[] = {"NONE", "AFTER_UPDATE", "AFTER_CHECK", "AFTER_RECORDING",
    "AFTER_SCAN", "BY_HAND", "RESTART"};
  const char *call;
  const int64_t waited_ms = vendor_call_running_ms(&call);
  printf("FREETVBOXD PLAYER STALLED CALL=%s WAITED_MS=%lld PLAN=%s ENDS_AT=%lld RESTARTS=%d\n",
    call, (long long)waited_ms, names[now->plan], (long long)now->recordings.ends_at,
    now->recent_restarts);
}

static void restart_by_itself(struct player_rescue_view *now) {
  const struct player_rescue_restarts before = restarts;
  player_rescue_note(&restarts, time(NULL));
  restarts_not_saved = save_restarts();
  if (restarts_not_saved) {
    printf("FREETVBOXD PLAYER RESCUE SAVE_FAILED\n");
    return;
  }
  if (still_wants_restart(&before, now)) player_rescue_restart_now();
  else restarts_not_saved = save_restarts();
}

static int still_wants_restart(const struct player_rescue_restarts *before,
  struct player_rescue_view *now) {
  const struct player_rescue_restarts noted = restarts;
  const struct player_rescue_view earlier = *now;
  restarts = *before;
  *now = look(&earlier);
  log_change(&earlier, now);
  publish(now);
  if (now->plan != PLAYER_RESCUE_RESTART) return 0;
  restarts = noted;
  return 1;
}

static void load_restarts(void) {
  FILE *file = fopen(restarts_path, "r");
  if (!file) return;
  long long at = 0;
  for (int i = 0; i < PLAYER_RESCUE_LIMIT && fscanf(file, "%lld", &at) == 1; i++) {
    restarts.at[i] = at;
  }
  fclose(file);
}

static int save_restarts(void) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(restarts_path, temporary, sizeof temporary);
  if (!file) return 1;
  for (int i = 0; i < PLAYER_RESCUE_LIMIT; i++) fprintf(file, "%lld\n", (long long)restarts.at[i]);
  return durable_file_commit(file, temporary, restarts_path) != 0;
}
