#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "durable_save.h"
#include "media_progress.h"
#include "watch_progress.h"

#define SAVE_DELAY_MS 5000
#define PATH_TEXT 160
#define HASH_START 14695981039346656037ULL
#define HASH_STEP 1099511628211ULL
#define NO_REFUSAL "-"

struct entry {
  uint64_t key;
  struct media_progress progress;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct entry entries[MEDIA_PROGRESS_LIMIT];
static int entry_count;
static char store_path[PATH_TEXT];

static uint64_t key_of(int64_t bytes, const char *name);
static int index_of(uint64_t key);
static struct entry *newest_place_for(uint64_t key);
static void fill(FILE *file);

void media_progress_use(const char *path) {
  pthread_mutex_lock(&lock);
  snprintf(store_path, sizeof store_path, "%s", path);
  entry_count = 0;
  FILE *file = fopen(path, "r");
  char line[160];
  while (file && entry_count < MEDIA_PROGRESS_LIMIT && fgets(line, sizeof line, file)) {
    struct entry entry = {0};
    struct media_progress *progress = &entry.progress;
    const int read = sscanf(line, "%" SCNx64 " %d %d %d %23s", &entry.key,
      &progress->position_seconds, &progress->length_seconds, &progress->finished,
      progress->refusal);
    if (read != 5 || progress->position_seconds < 0 || progress->length_seconds < 0) continue;
    if (!strcmp(progress->refusal, NO_REFUSAL)) progress->refusal[0] = 0;
    entries[entry_count++] = entry;
  }
  if (file) fclose(file);
  pthread_mutex_unlock(&lock);
}

int media_progress_find(int64_t bytes, const char *name, struct media_progress *out) {
  memset(out, 0, sizeof *out);
  pthread_mutex_lock(&lock);
  const int index = index_of(key_of(bytes, name));
  if (index >= 0) *out = entries[index].progress;
  pthread_mutex_unlock(&lock);
  return index >= 0;
}

void media_progress_note(int64_t bytes, const char *name, unsigned position_ms,
  unsigned length_ms) {
  const enum watch_progress watched = watch_progress_of(position_ms, length_ms, 0);
  pthread_mutex_lock(&lock);
  const uint64_t key = key_of(bytes, name);
  const int nothing_to_keep = watched == WATCH_PROGRESS_START && index_of(key) < 0;
  if (!nothing_to_keep) {
    struct media_progress *progress = &newest_place_for(key)->progress;
    progress->position_seconds = watched == WATCH_PROGRESS_PART ? (int)(position_ms / 1000) : 0;
    progress->length_seconds = (int)(length_ms / 1000);
    progress->finished = watched == WATCH_PROGRESS_FINISHED;
    progress->refusal[0] = 0;
    durable_save_later(store_path, fill, SAVE_DELAY_MS);
  }
  pthread_mutex_unlock(&lock);
}

void media_progress_note_finished(int64_t bytes, const char *name, unsigned length_ms) {
  pthread_mutex_lock(&lock);
  newest_place_for(key_of(bytes, name))->progress = (struct media_progress){
    .length_seconds = (int)(length_ms / 1000), .finished = 1};
  durable_save_later(store_path, fill, SAVE_DELAY_MS);
  pthread_mutex_unlock(&lock);
}

void media_progress_note_refusal(int64_t bytes, const char *name, const char *refusal) {
  pthread_mutex_lock(&lock);
  struct media_progress *progress = &newest_place_for(key_of(bytes, name))->progress;
  memset(progress, 0, sizeof *progress);
  snprintf(progress->refusal, sizeof progress->refusal, "%s", refusal);
  durable_save_later(store_path, fill, SAVE_DELAY_MS);
  pthread_mutex_unlock(&lock);
}

static uint64_t key_of(int64_t bytes, const char *name) {
  uint64_t hash = HASH_START;
  for (const char *at = name; *at; at++) {
    hash = (hash ^ (unsigned char)*at) * HASH_STEP;
  }
  for (int i = 0; i < 8; i++) hash = (hash ^ ((uint64_t)bytes >> 8 * i & 0xff)) * HASH_STEP;
  return hash;
}

static int index_of(uint64_t key) {
  for (int i = entry_count - 1; i >= 0; i--) if (entries[i].key == key) return i;
  return -1;
}

static struct entry *newest_place_for(uint64_t key) {
  const int found = index_of(key);
  struct entry moved = {.key = key};
  if (found >= 0) moved = entries[found];
  const int dropped = found >= 0 ? found : entry_count == MEDIA_PROGRESS_LIMIT ? 0 : -1;
  if (dropped >= 0) {
    memmove(&entries[dropped], &entries[dropped + 1],
      (size_t)(entry_count - dropped - 1) * sizeof entries[0]);
    entry_count--;
  }
  entries[entry_count] = moved;
  return &entries[entry_count++];
}

static void fill(FILE *file) {
  pthread_mutex_lock(&lock);
  for (int i = 0; i < entry_count; i++) {
    const struct media_progress *progress = &entries[i].progress;
    fprintf(file, "%016" PRIx64 " %d %d %d %s\n", entries[i].key, progress->position_seconds,
      progress->length_seconds, progress->finished,
      progress->refusal[0] ? progress->refusal : NO_REFUSAL);
  }
  pthread_mutex_unlock(&lock);
}
