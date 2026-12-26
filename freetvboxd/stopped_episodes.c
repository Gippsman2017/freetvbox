#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "durable_file.h"
#include "recorded_episodes.h"
#include "stopped_episodes.h"
#include "tvh.h"

#ifndef DATA_FOLDER
#define DATA_FOLDER "/tmp/sda1/freetvbox"
#endif
#define STOPPED_FILE DATA_FOLDER "/stopped-episodes.txt"
#define ABORTED_FILE DATA_FOLDER "/aborted-recordings.txt"
#ifndef REMOVE_GAP_SECONDS
#define REMOVE_GAP_SECONDS 30
#endif
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000"
#define STOPPED_LIMIT 256
#define ABORTED_LIMIT 64
#define KEEP_SECONDS (2 * 24 * 60 * 60)
#define SAME_ID_SECONDS 600
#define NO_ID_SECONDS 300
#define REMOVE_AFTER_SECONDS 60
#define REMOVE_RETRY_SECONDS (24 * 60 * 60)
#define FIRST_LOOK_SECONDS 45
#define SECOND_LOOK_SECONDS 90
#define UUID_TEXT 40
#define FORM_TEXT 160
#define LINE_SIZE (2 * UUID_TEXT + RECORDED_EPISODE_ID_SIZE + 32)

struct airing {
  char uuid[UUID_TEXT];
  char channel[UUID_TEXT];
  char id[RECORDED_EPISODE_ID_SIZE];
  int64_t start;
};

struct aborted {
  char uuid[UUID_TEXT];
  int64_t after;
};

static struct airing stopped[STOPPED_LIMIT];
static int stopped_count;
static struct aborted aborted[ABORTED_LIMIT];
static int aborted_count;
static int64_t next_removal;
static int64_t last_skip;
static int skipped_once;
static int loaded;
static pthread_mutex_t stopped_lock = PTHREAD_MUTEX_INITIALIZER;

static void load(void);
static void load_stopped(void);
static void load_aborted(void);
static int save_stopped(void);
static int save_aborted(void);
static void read_airing(const cJSON *entry, struct airing *airing);
static int find_entry(const char *uuid, struct airing *airing);
static int stopped_before(const struct airing *airing);
static int same_airing(const struct airing *a, const struct airing *b);
static void remember(const struct airing *airing);
static void remember_aborted(const char *uuid, int64_t after);
static int take_due_removal(char *uuid, size_t size, int *expired);
static void forget_aborted(const char *uuid);
static int64_t monotonic_seconds(void);

int stopped_episodes_note(const char *uuid) {
  struct airing airing;
  if (!find_entry(uuid, &airing)) return 0;
  pthread_mutex_lock(&stopped_lock);
  load();
  remember(&airing);
  last_skip = monotonic_seconds();
  skipped_once = 1;
  const int failed = save_stopped();
  pthread_mutex_unlock(&stopped_lock);
  printf("FREETVBOXD STOPPED_EPISODE CHANNEL=%s START=%lld ID=%s RC=%d\n", airing.channel,
    (long long)airing.start, airing.id, failed);
  return !failed;
}

int stopped_episodes_enforce(const cJSON *upcoming) {
  int changed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (!tvh_string(entry, "autorec")[0]) continue;
    struct airing airing;
    read_airing(entry, &airing);
    pthread_mutex_lock(&stopped_lock);
    load();
    const int match = stopped_before(&airing);
    pthread_mutex_unlock(&stopped_lock);
    if (match) changed += stopped_episodes_turn_off(entry);
  }
  return changed;
}

int stopped_episodes_turn_off(const cJSON *entry) {
  const char *uuid = tvh_string(entry, "uuid");
  const int recording = !strncmp(tvh_string(entry, "sched_status"), "recording", 9);
  if (recording) {
    pthread_mutex_lock(&stopped_lock);
    load();
    remember_aborted(uuid, (int64_t)tvh_number(entry, "stop") + REMOVE_AFTER_SECONDS);
    save_aborted();
    pthread_mutex_unlock(&stopped_lock);
  }
  char form[FORM_TEXT];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22enabled%%22%%3Afalse%%7D", uuid);
  const int failed = tvh_post_form("/api/idnode/save", form);
  printf("FREETVBOXD STOPPED_EPISODE REPEAT UUID=%s RECORDING=%d RC=%d\n", uuid, recording, failed);
  return !failed;
}

int stopped_episodes_next_check(int longest_wait) {
  pthread_mutex_lock(&stopped_lock);
  const int64_t since_skip = skipped_once ? monotonic_seconds() - last_skip : SECOND_LOOK_SECONDS;
  pthread_mutex_unlock(&stopped_lock);
  return stopped_episodes_wait_after(since_skip, longest_wait);
}

int stopped_episodes_wait_after(int64_t since_skip, int longest_wait) {
  if (since_skip >= SECOND_LOOK_SECONDS) return longest_wait;
  const int next_look = since_skip < FIRST_LOOK_SECONDS ? FIRST_LOOK_SECONDS : SECOND_LOOK_SECONDS;
  const int wait = next_look - (int)since_skip;
  return wait < longest_wait ? wait : longest_wait;
}

void stopped_episodes_remove_aborted(void) {
  char uuid[UUID_TEXT] = "";
  int expired = 0;
  if (!take_due_removal(uuid, sizeof uuid, &expired)) return;
  const int failed = tvh_remove_recording(uuid);
  printf("FREETVBOXD STOPPED_EPISODE REMOVED UUID=%s RC=%d\n", uuid, failed);
  if (!failed || expired) forget_aborted(uuid);
}

static int take_due_removal(char *uuid, size_t size, int *expired) {
  const int64_t now = (int64_t)time(NULL);
  pthread_mutex_lock(&stopped_lock);
  load();
  int at = 0;
  while (at < aborted_count && aborted[at].after > now) at++;
  const int due = at < aborted_count && monotonic_seconds() >= next_removal;
  if (due) {
    snprintf(uuid, size, "%s", aborted[at].uuid);
    *expired = now > aborted[at].after + REMOVE_RETRY_SECONDS;
    next_removal = monotonic_seconds() + REMOVE_GAP_SECONDS;
  }
  pthread_mutex_unlock(&stopped_lock);
  return due;
}

static void forget_aborted(const char *uuid) {
  pthread_mutex_lock(&stopped_lock);
  for (int i = 0; i < aborted_count; i++) {
    if (strcmp(aborted[i].uuid, uuid)) continue;
    aborted_count--;
    memmove(&aborted[i], &aborted[i + 1], sizeof aborted[0] * (size_t)(aborted_count - i));
    break;
  }
  save_aborted();
  pthread_mutex_unlock(&stopped_lock);
}

static void read_airing(const cJSON *entry, struct airing *airing) {
  snprintf(airing->uuid, sizeof airing->uuid, "%s", tvh_string(entry, "uuid"));
  snprintf(airing->channel, sizeof airing->channel, "%s", tvh_string(entry, "channel"));
  airing->start = (int64_t)tvh_number(entry, "start");
  recorded_episodes_id(tvh_string(entry, "uri"), airing->id, sizeof airing->id);
}

static int find_entry(const char *uuid, struct airing *airing) {
  cJSON *grid = tvh_get_json(UPCOMING_PATH);
  if (!grid) return 0;
  int found = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(tvh_string(entry, "uuid"), uuid)) continue;
    if (!tvh_string(entry, "autorec")[0]) break;
    read_airing(entry, airing);
    found = airing->channel[0] != 0;
    break;
  }
  cJSON_Delete(grid);
  return found;
}

static int stopped_before(const struct airing *airing) {
  for (int i = 0; i < stopped_count; i++) {
    if (same_airing(&stopped[i], airing)) return strcmp(stopped[i].uuid, airing->uuid) != 0;
  }
  return 0;
}

static int same_airing(const struct airing *a, const struct airing *b) {
  const int same_channel = !strcmp(a->channel, b->channel);
  const int64_t apart = a->start > b->start ? a->start - b->start : b->start - a->start;
  if (same_channel && !apart) return 1;
  if (a->id[0] && b->id[0]) return !strcmp(a->id, b->id) && apart <= SAME_ID_SECONDS;
  return same_channel && apart <= NO_ID_SECONDS;
}

static void remember(const struct airing *airing) {
  for (int i = 0; i < stopped_count; i++) {
    if (stopped[i].start == airing->start && same_airing(&stopped[i], airing)) return;
  }
  if (stopped_count == STOPPED_LIMIT) {
    stopped_count--;
    memmove(stopped, stopped + 1, sizeof stopped[0] * (size_t)stopped_count);
  }
  stopped[stopped_count++] = *airing;
}

static void remember_aborted(const char *uuid, int64_t after) {
  for (int i = 0; i < aborted_count; i++) if (!strcmp(aborted[i].uuid, uuid)) return;
  if (aborted_count == ABORTED_LIMIT) return;
  snprintf(aborted[aborted_count].uuid, UUID_TEXT, "%s", uuid);
  aborted[aborted_count++].after = after;
}

static void load(void) {
  if (loaded) return;
  loaded = 1;
  load_stopped();
  load_aborted();
}

static void load_stopped(void) {
  FILE *file = fopen(STOPPED_FILE, "r");
  if (!file) return;
  const int64_t oldest = (int64_t)time(NULL) - KEEP_SECONDS;
  char line[LINE_SIZE];
  while (fgets(line, sizeof line, file)) {
    struct airing airing = {0};
    long long start = 0;
    const int fields = sscanf(line, "%39s %39s %lld %127[^\n]", airing.uuid, airing.channel, &start,
      airing.id);
    airing.start = start;
    if (fields >= 3 && airing.start >= oldest) remember(&airing);
  }
  fclose(file);
}

static void load_aborted(void) {
  FILE *file = fopen(ABORTED_FILE, "r");
  if (!file) return;
  char uuid[UUID_TEXT];
  long long after = 0;
  while (fscanf(file, "%39s %lld", uuid, &after) == 2) remember_aborted(uuid, after);
  fclose(file);
}

static int save_stopped(void) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(STOPPED_FILE, temporary, sizeof temporary);
  if (!file) return 1;
  const int64_t oldest = (int64_t)time(NULL) - KEEP_SECONDS;
  for (int i = 0; i < stopped_count; i++) {
    if (stopped[i].start < oldest) continue;
    fprintf(file, "%s %s %lld%s%s\n", stopped[i].uuid, stopped[i].channel,
      (long long)stopped[i].start, stopped[i].id[0] ? " " : "", stopped[i].id);
  }
  return durable_file_commit(file, temporary, STOPPED_FILE) != 0;
}

static int save_aborted(void) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(ABORTED_FILE, temporary, sizeof temporary);
  if (!file) return 1;
  for (int i = 0; i < aborted_count; i++) {
    fprintf(file, "%s %lld\n", aborted[i].uuid, (long long)aborted[i].after);
  }
  return durable_file_commit(file, temporary, ABORTED_FILE) != 0;
}

static int64_t monotonic_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec;
}
