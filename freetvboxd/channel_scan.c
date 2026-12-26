#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "channel_scan.h"
#include "channel_scan_signal.h"
#include "channel_scan_weak.h"
#include "cjson/cJSON.h"
#include "signal_table.h"
#include "tvh.h"

#define TIMEZONE_FILE "/tmp/sda1/freetvbox/alpine/etc/timezone"
#define RUNNING_FILE "/tmp/sda1/freetvbox/channel-scan.running"
#define WEAK_FILE "/tmp/sda1/freetvbox/weak-channels.txt"
#define RECOVER_WAIT_SECONDS 600
#define RECHECK_EVERY 5
#define POLL_SECONDS 5
#define SCAN_LIMIT_SECONDS CHANNEL_SCAN_SCAN_SECONDS
#define MAP_LIMIT_SECONDS CHANNEL_SCAN_MAP_SECONDS
#define MAP_START_GRACE_SECONDS 15
#define NETWORK_NAME "Freetvbox"
#define MUX_STOP_SECONDS 1
#define BOOKING_LIMIT 256
#define FORM_LIMIT 65536
#define SERVICE_LIMIT 64
#define RADIO_SERVICE 2
#define RADIO_SERVICE_ADVANCED 10

struct group_job {
  uint32_t frequency_hz;
  int add_anyway;
};

static pthread_mutex_t view_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ui_channel_scan_status view;
static int running;
static struct group_job group_job;

static void *scan_thread(void *argument);
static void run_scan(void);
static enum ui_channel_scan_refusal current_refusal(int window_seconds);
static void finish_done(int before, int added_count);
static int refused_for(enum ui_channel_scan_stage stage, int frequencies_left);
static int tidy_leftovers(const char *network, struct channel_scan_mux *muxes);
static void note_running(int scanning);
static void *recover_thread(void *argument);
static void settle_leftovers(void);
static int read_bookings(struct channel_scan_booking *out, int limit);
static int find_network(char *uuid, size_t size);
static int read_muxes(const char *network, struct channel_scan_mux *out, int limit);
static void read_zone(char *out, size_t size);
static int read_plan(struct channel_scan_tuning *plan);
static enum ui_channel_scan_refusal start_group_job(uint32_t frequency_hz, int add_anyway);
static void *group_thread(void *argument);
static enum ui_weak_outcome run_group_job(const struct ui_weak_group *group, int *added);
static void note_no_services(const struct ui_weak_group *group);
static enum ui_weak_outcome refused_group_outcome(void);
static enum ui_weak_outcome check_group_signal(uint32_t frequency_hz);
static enum ui_weak_outcome add_group(uint32_t frequency_hz, int *added);
static int already_added(const char *network, uint32_t frequency_hz);
static int scan_group(const char *network, uint32_t frequency_hz, struct channel_scan_mux *out);
static int find_mux(const struct channel_scan_mux *muxes, int count, uint32_t frequency_hz);
static void finish_group_job(const struct ui_channel_scan_status *before,
  const struct ui_weak_group *group, enum ui_weak_outcome outcome, int added);
static const char *outcome_name(enum ui_weak_outcome outcome);
static void add_weak_json(cJSON *json, const struct ui_channel_scan_status *status);
static int check_frequencies(const char *network, const struct channel_scan_mux *muxes,
  int mux_count, uint32_t *added);
static enum channel_scan_finding frequency_finding(const struct channel_scan_tuning *tuning);
static int bandwidth_of(uint32_t frequency_hz);
static int add_mux(const char *network, uint32_t frequency_hz);
static int scan_every_frequency(const char *network, struct channel_scan_mux *muxes,
  const uint32_t *added, int added_count);
static int rescan_failed_new_muxes(const char *network, const struct channel_scan_mux *muxes,
  int count);
static void rescan_mux(const char *uuid);
static int set_mux_field(const char *uuid, const char *name, int value);
static int wait_for_scan(const char *network, uint32_t only_hz, int limit_seconds);
static int count_pending(const cJSON *grid, const char *network, uint32_t only_hz, int *total);
static void mark_added(struct channel_scan_mux *muxes, int count, const uint32_t *added,
  int added_count);
static void remove_duplicates(const struct channel_scan_mux *muxes, int count);
static int delete_mux(const struct channel_scan_mux *mux);
static void mark_weak(struct channel_scan_mux *muxes, int count);
static void set_weak_aside(const struct channel_scan_mux *muxes, int count);
static void name_weak_group(const struct channel_scan_mux *mux);
static int read_service_names(const char *mux_uuid, uint32_t frequency_hz,
  struct signal_channel *out, int limit);
static int map_new_services(const struct channel_scan_mux *muxes, int count);
static int unmapped_service(const cJSON *service, const struct channel_scan_mux *muxes,
  int count);
static int wait_for_mapper(void);
static int count_channels(void);
static int post_node(const char *path, const char *field, const cJSON *node);
static void percent_encode(const char *text, char *out, size_t size);
static void set_stage(enum ui_channel_scan_stage stage);
static void fail(const char *problem);
static void finish(void);
static const char *stage_name(enum ui_channel_scan_stage stage);
static const char *refusal_name(enum ui_channel_scan_refusal answer);

enum ui_channel_scan_refusal channel_scan_start(void) {
  pthread_mutex_lock(&view_lock);
  if (running) {
    pthread_mutex_unlock(&view_lock);
    return UI_CHANNEL_SCAN_ALREADY_RUNNING;
  }
  running = 1;
  const struct ui_weak_result last_result = view.weak_result;
  memset(&view, 0, sizeof view);
  view.weak_result = last_result;
  view.stage = UI_CHANNEL_SCAN_CHECKING_FREQUENCIES;
  pthread_mutex_unlock(&view_lock);
  pthread_t thread;
  if (pthread_create(&thread, NULL, scan_thread, NULL)) {
    fail("The scan could not start");
    finish();
    return UI_CHANNEL_SCAN_ALLOWED;
  }
  pthread_detach(thread);
  return UI_CHANNEL_SCAN_ALLOWED;
}

enum ui_channel_scan_refusal channel_scan_check_again(uint32_t frequency_hz) {
  return start_group_job(frequency_hz, 0);
}

enum ui_channel_scan_refusal channel_scan_add_anyway(uint32_t frequency_hz) {
  return start_group_job(frequency_hz, 1);
}

void channel_scan_recover(void) {
  weak_groups_load(WEAK_FILE);
  if (access(RUNNING_FILE, F_OK)) return;
  pthread_mutex_lock(&view_lock);
  const int busy = running;
  running = 1;
  if (!busy) view.stage = UI_CHANNEL_SCAN_ADDING_CHANNELS;
  pthread_mutex_unlock(&view_lock);
  if (busy) return;
  pthread_t thread;
  if (pthread_create(&thread, NULL, recover_thread, NULL)) {
    finish();
    return;
  }
  pthread_detach(thread);
}

int channel_scan_running(void) {
  pthread_mutex_lock(&view_lock);
  const enum ui_channel_scan_stage stage = view.stage;
  pthread_mutex_unlock(&view_lock);
  return stage == UI_CHANNEL_SCAN_CHECKING_FREQUENCIES || stage == UI_CHANNEL_SCAN_SCANNING ||
    stage == UI_CHANNEL_SCAN_ADDING_CHANNELS;
}

void channel_scan_copy(struct ui_channel_scan_status *out) {
  pthread_mutex_lock(&view_lock);
  *out = view;
  pthread_mutex_unlock(&view_lock);
  out->weak_count = weak_groups_copy(out->weak, UI_WEAK_GROUPS);
}

char *channel_scan_describe_json(void) {
  struct ui_channel_scan_status copy;
  channel_scan_copy(&copy);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "stage", stage_name(copy.stage));
  cJSON_AddStringToObject(json, "refusal", refusal_name(copy.refusal));
  cJSON_AddNumberToObject(json, "frequencies_checked", copy.frequencies_checked);
  cJSON_AddNumberToObject(json, "frequencies_total", copy.frequencies_total);
  cJSON_AddNumberToObject(json, "frequencies_found", copy.frequencies_found);
  cJSON_AddNumberToObject(json, "muxes_scanned", copy.muxes_scanned);
  cJSON_AddNumberToObject(json, "muxes_total", copy.muxes_total);
  cJSON_AddNumberToObject(json, "channels_before", copy.channels_before);
  cJSON_AddNumberToObject(json, "channels_after", copy.channels_after);
  cJSON_AddStringToObject(json, "problem", copy.problem);
  add_weak_json(json, &copy);
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  return text;
}

static void add_weak_json(cJSON *json, const struct ui_channel_scan_status *status) {
  cJSON *weak = cJSON_AddArrayToObject(json, "weak");
  for (int i = 0; i < status->weak_count; i++) {
    const struct ui_weak_group *group = &status->weak[i];
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "frequency", group->frequency_hz);
    cJSON_AddStringToObject(item, "names", group->names);
    cJSON_AddNumberToObject(item, "channels", group->channels);
    cJSON_AddNumberToObject(item, "strength", group->strength_percent);
    cJSON_AddNumberToObject(item, "errors", group->errors);
    cJSON_AddNumberToObject(item, "checked_at", (double)group->checked_at);
    cJSON_AddItemToArray(weak, item);
  }
  cJSON_AddNumberToObject(json, "weak_checking", status->weak_checking_hz);
  cJSON *result = cJSON_AddObjectToObject(json, "weak_result");
  cJSON_AddNumberToObject(result, "number", status->weak_result.number);
  cJSON_AddStringToObject(result, "outcome", outcome_name(status->weak_result.outcome));
  cJSON_AddStringToObject(result, "name", status->weak_result.name);
  cJSON_AddNumberToObject(result, "channels_added", status->weak_result.channels_added);
}

static void *scan_thread(void *argument) {
  (void)argument;
  run_scan();
  if (access(RUNNING_FILE, F_OK) == 0) settle_leftovers();
  finish();
  return NULL;
}

static void run_scan(void) {
  if (refused_for(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, CHANNEL_SCAN_PLAN_LIMIT)) return;
  char network[40];
  if (find_network(network, sizeof network)) {
    fail("TVHeadend has no Freetvbox network");
    return;
  }
  note_running(1);
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  int mux_count = tidy_leftovers(network, muxes);
  if (mux_count < 0) {
    fail("TVHeadend did not list the frequencies");
    return;
  }
  const int before = count_channels();
  pthread_mutex_lock(&view_lock);
  view.channels_before = before;
  pthread_mutex_unlock(&view_lock);
  uint32_t added[CHANNEL_SCAN_PLAN_LIMIT];
  const int added_count = check_frequencies(network, muxes, mux_count, added);
  if (added_count < 0 || refused_for(UI_CHANNEL_SCAN_SCANNING, 0)) return;
  set_stage(UI_CHANNEL_SCAN_SCANNING);
  mux_count = scan_every_frequency(network, muxes, added, added_count);
  if (mux_count < 0 || refused_for(UI_CHANNEL_SCAN_ADDING_CHANNELS, 0)) return;
  remove_duplicates(muxes, mux_count);
  set_weak_aside(muxes, mux_count);
  set_stage(UI_CHANNEL_SCAN_ADDING_CHANNELS);
  if (map_new_services(muxes, mux_count)) {
    fail("Adding channels did not finish");
    return;
  }
  note_running(0);
  finish_done(before, added_count);
}

static void finish_done(int before, int added_count) {
  const int after = count_channels();
  pthread_mutex_lock(&view_lock);
  view.channels_after = after;
  view.stage = UI_CHANNEL_SCAN_DONE;
  pthread_mutex_unlock(&view_lock);
  printf("FREETVBOXD CHANNEL SCAN DONE BEFORE=%d AFTER=%d NEW_FREQUENCIES=%d\n", before, after,
    added_count);
}

static int refused_for(enum ui_channel_scan_stage stage, int frequencies_left) {
  const int window = channel_scan_worst_case_seconds(stage, frequencies_left);
  const enum ui_channel_scan_refusal answer = current_refusal(window);
  if (answer == UI_CHANNEL_SCAN_ALLOWED) return 0;
  pthread_mutex_lock(&view_lock);
  view.refusal = answer;
  pthread_mutex_unlock(&view_lock);
  fail(answer == UI_CHANNEL_SCAN_RECORDING_NOW
    ? "A recording is in progress"
    : "A recording starts before the scan could finish");
  return 1;
}

static int tidy_leftovers(const char *network, struct channel_scan_mux *muxes) {
  const int count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  if (count <= 0) return count;
  remove_duplicates(muxes, count);
  set_weak_aside(muxes, count);
  return read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
}

static void note_running(int scanning) {
  if (!scanning) {
    remove(RUNNING_FILE);
    return;
  }
  FILE *file = fopen(RUNNING_FILE, "w");
  if (file) fclose(file);
}

static enum ui_channel_scan_refusal start_group_job(uint32_t frequency_hz, int add_anyway) {
  pthread_mutex_lock(&view_lock);
  const int busy = running;
  const int known = weak_groups_find(frequency_hz, NULL);
  if (!busy && known) {
    running = 1;
    group_job = (struct group_job){frequency_hz, add_anyway};
    view.weak_checking_hz = frequency_hz;
  }
  pthread_mutex_unlock(&view_lock);
  if (busy) return UI_CHANNEL_SCAN_ALREADY_RUNNING;
  if (!known) return UI_CHANNEL_SCAN_NOT_WEAK;
  pthread_t thread;
  if (!pthread_create(&thread, NULL, group_thread, NULL)) {
    pthread_detach(thread);
    return UI_CHANNEL_SCAN_ALLOWED;
  }
  pthread_mutex_lock(&view_lock);
  view.weak_checking_hz = 0;
  pthread_mutex_unlock(&view_lock);
  finish();
  return UI_CHANNEL_SCAN_ALREADY_RUNNING;
}

static void *group_thread(void *argument) {
  (void)argument;
  pthread_mutex_lock(&view_lock);
  const struct ui_channel_scan_status before = view;
  view.stage = UI_CHANNEL_SCAN_CHECKING_FREQUENCIES;
  view.frequencies_checked = 0;
  view.frequencies_total = 1;
  pthread_mutex_unlock(&view_lock);
  struct ui_weak_group group = {0};
  weak_groups_find(group_job.frequency_hz, &group);
  int added = 0;
  const enum ui_weak_outcome outcome = run_group_job(&group, &added);
  if (access(RUNNING_FILE, F_OK) == 0) settle_leftovers();
  finish_group_job(&before, &group, outcome, added);
  finish();
  return NULL;
}

static enum ui_weak_outcome run_group_job(const struct ui_weak_group *group, int *added) {
  const enum ui_weak_outcome refused = refused_group_outcome();
  if (refused != UI_WEAK_NOTHING) return refused;
  if (!group_job.add_anyway) {
    const enum ui_weak_outcome signal = check_group_signal(group->frequency_hz);
    if (signal != UI_WEAK_STRONG_NOW) return signal;
  }
  const enum ui_weak_outcome outcome = add_group(group->frequency_hz, added);
  if (outcome == UI_WEAK_STILL_WEAK) note_no_services(group);
  return outcome;
}

static void note_no_services(const struct ui_weak_group *group) {
  const struct channel_scan_reading reading = {
    .strength_percent = group->strength_percent, .errors = group->errors,
  };
  weak_groups_note(group->frequency_hz, &reading, 1, (int64_t)time(NULL));
}

static enum ui_weak_outcome refused_group_outcome(void) {
  const enum ui_channel_scan_refusal answer = current_refusal(CHANNEL_SCAN_GROUP_SECONDS);
  if (answer == UI_CHANNEL_SCAN_RECORDING_NOW) return UI_WEAK_RECORDING_NOW;
  return answer == UI_CHANNEL_SCAN_RECORDING_SOON ? UI_WEAK_RECORDING_SOON : UI_WEAK_NOTHING;
}

static enum ui_weak_outcome check_group_signal(uint32_t frequency_hz) {
  const struct channel_scan_tuning tuning = {frequency_hz, bandwidth_of(frequency_hz)};
  const struct channel_scan_reading reading = channel_scan_read_signal(&tuning);
  if (!reading.tuner_found) return UI_WEAK_TUNERS_BUSY;
  if (reading.locked && !channel_scan_weak(&reading)) return UI_WEAK_STRONG_NOW;
  weak_groups_note(frequency_hz, &reading, 1, (int64_t)time(NULL));
  return UI_WEAK_STILL_WEAK;
}

static int bandwidth_of(uint32_t frequency_hz) {
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  const int count = read_plan(plan);
  for (int i = 0; i < count; i++) {
    if (plan[i].frequency_hz == frequency_hz) return plan[i].bandwidth_mhz;
  }
  return plan[0].bandwidth_mhz;
}

static enum ui_weak_outcome add_group(uint32_t frequency_hz, int *added) {
  char network[40];
  if (find_network(network, sizeof network)) return UI_WEAK_FAILED;
  if (already_added(network, frequency_hz)) return UI_WEAK_STRONG_NOW;
  const int before = count_channels();
  note_running(1);
  set_stage(UI_CHANNEL_SCAN_SCANNING);
  if (add_mux(network, frequency_hz)) return UI_WEAK_FAILED;
  struct channel_scan_mux mux;
  if (scan_group(network, frequency_hz, &mux)) return UI_WEAK_FAILED;
  if (!mux.scanned_ok || !mux.services) {
    if (!delete_mux(&mux)) note_running(0);
    return UI_WEAK_STILL_WEAK;
  }
  mux.weak = 0;
  set_stage(UI_CHANNEL_SCAN_ADDING_CHANNELS);
  if (refused_group_outcome() == UI_WEAK_RECORDING_NOW) return UI_WEAK_RECORDING_NOW;
  if (map_new_services(&mux, 1)) return UI_WEAK_FAILED;
  weak_groups_remove(frequency_hz);
  note_running(0);
  const int after = count_channels();
  *added = before >= 0 && after > before ? after - before : 0;
  return group_job.add_anyway ? UI_WEAK_ADDED_ANYWAY : UI_WEAK_STRONG_NOW;
}

static int already_added(const char *network, uint32_t frequency_hz) {
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  const int count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  return count > 0 && !weak_groups_find(frequency_hz, NULL);
}

static int scan_group(const char *network, uint32_t frequency_hz, struct channel_scan_mux *out) {
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  for (int attempt = 0; attempt < 2; attempt++) {
    if (wait_for_scan(network, frequency_hz, CHANNEL_SCAN_GROUP_SECONDS / 2)) return 1;
    const int count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
    const int at = find_mux(muxes, count, frequency_hz);
    if (at < 0) return 1;
    *out = muxes[at];
    if (out->scanned_ok) return 0;
    if (!attempt) rescan_mux(out->uuid);
  }
  return 0;
}

static int find_mux(const struct channel_scan_mux *muxes, int count, uint32_t frequency_hz) {
  for (int i = 0; i < count; i++) if (muxes[i].frequency_hz == frequency_hz) return i;
  return -1;
}

static void finish_group_job(const struct ui_channel_scan_status *before,
  const struct ui_weak_group *group, enum ui_weak_outcome outcome, int added) {
  pthread_mutex_lock(&view_lock);
  view = *before;
  view.weak_checking_hz = 0;
  view.weak_result.number++;
  view.weak_result.outcome = outcome;
  view.weak_result.channels_added = added;
  snprintf(view.weak_result.name, sizeof view.weak_result.name, "%s", group->name);
  pthread_mutex_unlock(&view_lock);
  printf("FREETVBOXD CHANNEL SCAN WEAK FREQUENCY=%u OUTCOME=%s ADDED=%d\n", group->frequency_hz,
    outcome_name(outcome), added);
}

static void *recover_thread(void *argument) {
  (void)argument;
  int waited = 0;
  while (!tvh_answering() && waited < RECOVER_WAIT_SECONDS) {
    sleep(POLL_SECONDS);
    waited += POLL_SECONDS;
  }
  settle_leftovers();
  set_stage(UI_CHANNEL_SCAN_IDLE);
  finish();
  return NULL;
}

static void settle_leftovers(void) {
  char network[40];
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  const int count = find_network(network, sizeof network) ? -1 : tidy_leftovers(network, muxes);
  const int failed = count < 0 || map_new_services(muxes, count);
  printf("FREETVBOXD CHANNEL SCAN SETTLED MUXES=%d RC=%d\n", count, failed);
  if (!failed) note_running(0);
}

static enum ui_channel_scan_refusal current_refusal(int window_seconds) {
  static struct channel_scan_booking bookings[BOOKING_LIMIT];
  const int count = read_bookings(bookings, BOOKING_LIMIT);
  if (count < 0) return UI_CHANNEL_SCAN_RECORDING_SOON;
  return channel_scan_refusal(bookings, count, (int64_t)time(NULL), window_seconds);
}

static int read_bookings(struct channel_scan_booking *out, int limit) {
  cJSON *grid = tvh_get_json("/api/dvr/entry/grid_upcoming?limit=1000");
  if (!grid) return -1;
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    const double real_start = tvh_number(entry, "start_real");
    const double real_stop = tvh_number(entry, "stop_real");
    struct channel_scan_booking *booking = &out[count++];
    booking->start = (int64_t)(real_start > 0 ? real_start : tvh_number(entry, "start"));
    booking->stop = (int64_t)(real_stop > 0 ? real_stop : tvh_number(entry, "stop"));
    booking->recording_now = !strncmp(tvh_string(entry, "sched_status"), "recording", 9);
  }
  cJSON_Delete(grid);
  return count;
}

static int find_network(char *uuid, size_t size) {
  cJSON *grid = tvh_get_json("/api/mpegts/network/grid?limit=100");
  if (!grid) return 1;
  int missing = 1;
  const cJSON *network;
  cJSON_ArrayForEach(network, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(tvh_string(network, "networkname"), NETWORK_NAME)) continue;
    snprintf(uuid, size, "%s", tvh_string(network, "uuid"));
    missing = 0;
    break;
  }
  cJSON_Delete(grid);
  return missing;
}

static int read_muxes(const char *network, struct channel_scan_mux *out, int limit) {
  cJSON *grid = tvh_get_json("/api/mpegts/mux/grid?limit=500");
  if (!grid) return -1;
  int count = 0;
  const cJSON *mux;
  cJSON_ArrayForEach(mux, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (strcmp(tvh_string(mux, "network_uuid"), network)) continue;
    struct channel_scan_mux *entry = &out[count++];
    memset(entry, 0, sizeof *entry);
    snprintf(entry->uuid, sizeof entry->uuid, "%s", tvh_string(mux, "uuid"));
    entry->frequency_hz = channel_scan_mux_frequency(tvh_string(mux, "iptv_url"));
    entry->scanned_ok = (int)tvh_number(mux, "scan_result") == 1;
    entry->services = (int)tvh_number(mux, "num_svc");
    entry->onid = (int)tvh_number(mux, "onid");
    entry->tsid = (int)tvh_number(mux, "tsid");
    entry->channels = (int)tvh_number(mux, "num_chn");
  }
  cJSON_Delete(grid);
  mark_weak(out, count);
  return count;
}

static void read_zone(char *out, size_t size) {
  out[0] = 0;
  FILE *file = fopen(TIMEZONE_FILE, "r");
  if (!file) return;
  if (!fgets(out, (int)size, file)) out[0] = 0;
  fclose(file);
  out[strcspn(out, "\r\n")] = 0;
}

static int check_frequencies(const char *network, const struct channel_scan_mux *muxes,
  int mux_count, uint32_t *added) {
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  struct channel_scan_tuning unknown[CHANNEL_SCAN_PLAN_LIMIT];
  const int plan_count = read_plan(plan);
  const int unknown_count = channel_scan_unknown(plan, plan_count, muxes, mux_count, unknown);
  pthread_mutex_lock(&view_lock);
  view.frequencies_total = unknown_count;
  pthread_mutex_unlock(&view_lock);
  int found = 0;
  for (int i = 0; i < unknown_count; i++) {
    const int recheck = i > 0 && i % RECHECK_EVERY == 0;
    if (recheck && refused_for(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, unknown_count - i)) return -1;
    const enum channel_scan_finding finding = frequency_finding(&unknown[i]);
    if (finding == CHANNEL_SCAN_UNCHECKED) {
      if (!refused_for(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, unknown_count - i)) {
        fail("All tuners stayed busy");
      }
      return -1;
    }
    const int locked = finding == CHANNEL_SCAN_SIGNAL;
    const uint32_t frequency = unknown[i].frequency_hz;
    if (locked && !add_mux(network, frequency)) added[found++] = frequency;
    printf("FREETVBOXD CHANNEL SCAN FREQUENCY=%u LOCKED=%d\n", unknown[i].frequency_hz, locked);
    pthread_mutex_lock(&view_lock);
    view.frequencies_checked = i + 1;
    view.frequencies_found = found;
    pthread_mutex_unlock(&view_lock);
  }
  return found;
}

static int read_plan(struct channel_scan_tuning *plan) {
  char zone[64];
  read_zone(zone, sizeof zone);
  return channel_scan_plan(zone, plan, CHANNEL_SCAN_PLAN_LIMIT);
}

static enum channel_scan_finding frequency_finding(const struct channel_scan_tuning *tuning) {
  const struct channel_scan_reading reading = channel_scan_read_signal(tuning);
  const enum channel_scan_finding finding = channel_scan_finding(&reading);
  if (finding == CHANNEL_SCAN_UNCHECKED) return finding;
  const uint32_t frequency = tuning->frequency_hz;
  if (!channel_scan_weak(&reading)) weak_groups_remove(frequency);
  else weak_groups_note(frequency, &reading, 0, (int64_t)time(NULL));
  if (reading.locked) {
    printf("FREETVBOXD CHANNEL SCAN SIGNAL FREQUENCY=%u STRENGTH=%d ERRORS=%d WEAK=%d\n",
      frequency, reading.strength_percent, reading.errors, channel_scan_weak(&reading));
  }
  return finding;
}

static int add_mux(const char *network, uint32_t frequency_hz) {
  cJSON *conf = cJSON_CreateObject();
  char url[96];
  char name[32];
  snprintf(url, sizeof url, "%s%u", CHANNEL_SCAN_MUX_URL, frequency_hz);
  snprintf(name, sizeof name, "%.3f MHz", frequency_hz / 1e6);
  cJSON_AddStringToObject(conf, "iptv_url", url);
  cJSON_AddStringToObject(conf, "iptv_muxname", name);
  cJSON_AddNumberToObject(conf, "enabled", 1);
  cJSON_AddNumberToObject(conf, "scan_state", 1);
  char field[80];
  snprintf(field, sizeof field, "uuid=%s&conf", network);
  const int failed = post_node("/api/mpegts/network/mux_create", field, conf);
  cJSON_Delete(conf);
  return failed;
}

static int scan_every_frequency(const char *network, struct channel_scan_mux *muxes,
  const uint32_t *added, int added_count) {
  char form[64];
  snprintf(form, sizeof form, "uuid=%s", network);
  const int started = !tvh_post_form("/api/mpegts/network/scan", form);
  int count = started && !wait_for_scan(network, 0, SCAN_LIMIT_SECONDS)
    ? read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT)
    : -1;
  if (count >= 0) mark_added(muxes, count, added, added_count);
  if (count >= 0 && rescan_failed_new_muxes(network, muxes, count)) {
    count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
    if (count >= 0) mark_added(muxes, count, added, added_count);
  }
  if (count < 0) fail("The scan did not finish");
  return count;
}

static int rescan_failed_new_muxes(const char *network, const struct channel_scan_mux *muxes,
  int count) {
  int retried = 0;
  for (int i = 0; i < count; i++) {
    if (!muxes[i].added_now || muxes[i].scanned_ok) continue;
    rescan_mux(muxes[i].uuid);
    retried++;
  }
  return retried && !wait_for_scan(network, 0, SCAN_LIMIT_SECONDS);
}

static void rescan_mux(const char *uuid) {
  set_mux_field(uuid, "scan_state", 1);
}

static int set_mux_field(const char *uuid, const char *name, int value) {
  char form[160];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22%s%%22%%3A%d%%7D", uuid, name, value);
  return tvh_post_form("/api/idnode/save", form);
}

static int wait_for_scan(const char *network, uint32_t only_hz, int limit_seconds) {
  const time_t started = time(NULL);
  time_t progressed = started;
  int previous = -1;
  for (;;) {
    sleep(POLL_SECONDS);
    cJSON *grid = tvh_get_json("/api/mpegts/mux/grid?limit=500");
    int total = 0;
    const int pending = count_pending(grid, network, only_hz, &total);
    cJSON_Delete(grid);
    pthread_mutex_lock(&view_lock);
    view.muxes_total = total;
    view.muxes_scanned = total - pending;
    pthread_mutex_unlock(&view_lock);
    if (total && !pending) return 0;
    const time_t now = time(NULL);
    if (pending != previous) progressed = now;
    previous = pending;
    const int stalled = now - progressed >= CHANNEL_SCAN_STALL_SECONDS;
    if (stalled || now - started >= limit_seconds) return total - pending <= 0;
  }
}

static int count_pending(const cJSON *grid, const char *network, uint32_t only_hz, int *total) {
  int pending = 0;
  const cJSON *mux;
  cJSON_ArrayForEach(mux, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(tvh_string(mux, "network_uuid"), network)) continue;
    const uint32_t frequency_hz = channel_scan_mux_frequency(tvh_string(mux, "iptv_url"));
    if (only_hz && frequency_hz != only_hz) continue;
    (*total)++;
    if ((int)tvh_number(mux, "scan_state") != 0) pending++;
  }
  return pending;
}

static void mark_added(struct channel_scan_mux *muxes, int count, const uint32_t *added,
  int added_count) {
  for (int i = 0; i < count; i++) {
    for (int j = 0; j < added_count; j++) {
      if (muxes[i].frequency_hz == added[j]) muxes[i].added_now = 1;
    }
  }
}

static void remove_duplicates(const struct channel_scan_mux *muxes, int count) {
  int doomed[CHANNEL_SCAN_MUX_LIMIT];
  const int found = channel_scan_duplicates(muxes, count, doomed);
  for (int i = 0; i < found; i++) {
    const int failed = delete_mux(&muxes[doomed[i]]);
    if (!failed) weak_groups_remove(muxes[doomed[i]].frequency_hz);
  }
}

static int delete_mux(const struct channel_scan_mux *mux) {
  set_mux_field(mux->uuid, "enabled", 0);
  sleep(MUX_STOP_SECONDS);
  char form[64];
  snprintf(form, sizeof form, "uuid=%s", mux->uuid);
  const int failed = tvh_post_form("/api/idnode/delete", form);
  printf("FREETVBOXD CHANNEL SCAN DROP FREQUENCY=%u RC=%d\n", mux->frequency_hz, failed);
  return failed;
}

static void mark_weak(struct channel_scan_mux *muxes, int count) {
  for (int i = 0; i < count; i++) {
    if (!weak_groups_find(muxes[i].frequency_hz, NULL)) continue;
    if (muxes[i].channels) weak_groups_remove(muxes[i].frequency_hz);
    else muxes[i].weak = 1;
  }
}

static void set_weak_aside(const struct channel_scan_mux *muxes, int count) {
  int aside[CHANNEL_SCAN_MUX_LIMIT];
  const int found = channel_scan_set_aside(muxes, count, aside);
  for (int i = 0; i < found; i++) {
    name_weak_group(&muxes[aside[i]]);
    delete_mux(&muxes[aside[i]]);
  }
}

static void name_weak_group(const struct channel_scan_mux *mux) {
  static struct signal_channel channels[SERVICE_LIMIT];
  struct ui_signal_group group;
  const int count = read_service_names(mux->uuid, mux->frequency_hz, channels, SERVICE_LIMIT);
  if (count <= 0 || !signal_groups_of(channels, count, &group, 1)) return;
  weak_groups_name(mux->frequency_hz, group.name, group.names, group.channels);
}

static int read_service_names(const char *mux_uuid, uint32_t frequency_hz,
  struct signal_channel *out, int limit) {
  cJSON *grid = tvh_get_json("/api/mpegts/service/grid?limit=2000");
  if (!grid) return -1;
  int count = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (strcmp(tvh_string(service, "multiplex_uuid"), mux_uuid)) continue;
    if (cJSON_IsFalse(cJSON_GetObjectItem(service, "enabled"))) continue;
    if (cJSON_IsTrue(cJSON_GetObjectItem(service, "encrypted"))) continue;
    if (!tvh_string(service, "svcname")[0]) continue;
    const int kind = (int)tvh_number(service, "dvb_servicetype");
    struct signal_channel *channel = &out[count++];
    memset(channel, 0, sizeof *channel);
    channel->frequency_hz = frequency_hz;
    const int number = (int)tvh_number(service, "lcn");
    channel->number = number ? number : (int)tvh_number(service, "sid");
    channel->radio = kind == RADIO_SERVICE || kind == RADIO_SERVICE_ADVANCED;
    snprintf(channel->name, sizeof channel->name, "%s", tvh_string(service, "svcname"));
  }
  cJSON_Delete(grid);
  return count;
}

static int map_new_services(const struct channel_scan_mux *muxes, int count) {
  cJSON *grid = tvh_get_json("/api/mpegts/service/grid?limit=2000");
  if (!grid) return 1;
  cJSON *node = cJSON_CreateObject();
  cJSON *services = cJSON_AddArrayToObject(node, "services");
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(grid, "entries")) {
    if (!unmapped_service(service, muxes, count)) continue;
    cJSON_AddItemToArray(services, cJSON_CreateString(tvh_string(service, "uuid")));
  }
  cJSON_Delete(grid);
  const int pending = cJSON_GetArraySize(services);
  cJSON_AddBoolToObject(node, "encrypted", 0);
  cJSON_AddBoolToObject(node, "merge_same_name", 1);
  cJSON_AddBoolToObject(node, "check_availability", 0);
  cJSON_AddBoolToObject(node, "type_tags", 1);
  cJSON_AddBoolToObject(node, "provider_tags", 0);
  cJSON_AddBoolToObject(node, "network_tags", 0);
  printf("FREETVBOXD CHANNEL SCAN MAP SERVICES=%d\n", pending);
  const int failed = pending ? post_node("/api/service/mapper/save", "node", node) : 0;
  cJSON_Delete(node);
  if (failed) return 1;
  return pending ? wait_for_mapper() : 0;
}

static int unmapped_service(const cJSON *service, const struct channel_scan_mux *muxes,
  int count) {
  if (cJSON_IsFalse(cJSON_GetObjectItem(service, "enabled"))) return 0;
  if (cJSON_GetArraySize(cJSON_GetObjectItem(service, "channel")) > 0) return 0;
  const char *mux = tvh_string(service, "multiplex_uuid");
  for (int i = 0; i < count; i++) {
    if (!strcmp(muxes[i].uuid, mux)) return channel_scan_mapped(&muxes[i]);
  }
  return 0;
}

static int wait_for_mapper(void) {
  const time_t started = time(NULL);
  for (;;) {
    sleep(POLL_SECONDS);
    cJSON *status = tvh_get_json("/api/service/mapper/status");
    const int total = (int)tvh_number(status, "total");
    const int settled = (int)(tvh_number(status, "ok") + tvh_number(status, "fail") +
      tvh_number(status, "ignore"));
    const int active = (int)tvh_number(status, "active");
    cJSON_Delete(status);
    const int waited = (int)(time(NULL) - started);
    const int started_mapping = total > 0 || active;
    if (!started_mapping && waited < MAP_START_GRACE_SECONDS) continue;
    if (status && !active && settled >= total) return 0;
    if (waited >= MAP_LIMIT_SECONDS) return 1;
  }
}

static int count_channels(void) {
  cJSON *grid = tvh_get_json("/api/channel/grid?limit=1");
  const int total = grid ? (int)tvh_number(grid, "total") : -1;
  cJSON_Delete(grid);
  return total;
}

static int post_node(const char *path, const char *field, const cJSON *node) {
  char *json = cJSON_PrintUnformatted(node);
  if (!json) return 1;
  char *form = malloc(FORM_LIMIT);
  if (!form) {
    free(json);
    return 1;
  }
  const int written = snprintf(form, FORM_LIMIT, "%s=", field);
  percent_encode(json, form + written, FORM_LIMIT - (size_t)written);
  free(json);
  const int failed = tvh_post_form(path, form);
  free(form);
  return failed;
}

static void percent_encode(const char *text, char *out, size_t size) {
  static const char hex[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used + 4 < size; at++) {
    const int plain = (*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') ||
      (*at >= '0' && *at <= '9') || *at == '-' || *at == '_' || *at == '.';
    if (plain) {
      out[used++] = (char)*at;
      continue;
    }
    out[used++] = '%';
    out[used++] = hex[*at >> 4];
    out[used++] = hex[*at & 15];
  }
  out[used] = 0;
}

static void set_stage(enum ui_channel_scan_stage stage) {
  pthread_mutex_lock(&view_lock);
  view.stage = stage;
  pthread_mutex_unlock(&view_lock);
}

static void fail(const char *problem) {
  pthread_mutex_lock(&view_lock);
  view.stage = UI_CHANNEL_SCAN_FAILED;
  snprintf(view.problem, sizeof view.problem, "%s", problem);
  pthread_mutex_unlock(&view_lock);
  printf("FREETVBOXD CHANNEL SCAN FAILED PROBLEM=%s\n", problem);
}

static void finish(void) {
  pthread_mutex_lock(&view_lock);
  running = 0;
  pthread_mutex_unlock(&view_lock);
}

static const char *stage_name(enum ui_channel_scan_stage stage) {
  static const char *const names[] = {
    "idle", "checking_frequencies", "scanning", "adding_channels", "done", "failed",
  };
  return names[stage];
}

static const char *refusal_name(enum ui_channel_scan_refusal answer) {
  static const char *const names[] = {
    "none", "recording_now", "recording_soon", "running", "not_weak",
  };
  return names[answer];
}

static const char *outcome_name(enum ui_weak_outcome outcome) {
  static const char *const names[] = {
    "none", "strong", "added_anyway", "still_weak", "recording_now", "recording_soon",
    "tuners_busy", "failed",
  };
  return names[outcome];
}
