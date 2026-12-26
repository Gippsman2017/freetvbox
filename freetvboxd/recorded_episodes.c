#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "durable_file.h"
#include "recorded_episodes.h"
#include "recording_damage.h"

#define SCHEME "crid://"
#define FIRST_CAPACITY 64
#define EARLIER_AIRING_SECONDS 300
#define DAMAGED_WORD "damaged "
#define TEXT_MARK_SIZE sizeof "#00000000"
#define HASH_START 2166136261u
#define HASH_STEP 16777619u
#define LINE_SIZE (RECORDED_EPISODE_ID_SIZE + 80)
#define SLACK_SHARE 20
#define SLACK_MIN_SECONDS 30
#define SLACK_MAX_SECONDS 300

static int read_line(char *line, struct recorded_episodes *episodes);
static struct recorded_episode *find(const struct recorded_episodes *episodes, const char *id);
static struct recorded_episode *find_or_add(struct recorded_episodes *episodes, const char *id);
static int settled(const struct recorded_episode *episode);
static int match_id_of(const cJSON *entry, char *id, size_t size);
static uint32_t hash_of(uint32_t hash, const char *text);
static int64_t recorded_seconds(const cJSON *entry, const struct recorded_span *span);
static int make_room(struct recorded_episodes *episodes);
static int printable(const char *text);
static int comes_first(const cJSON *other, const cJSON *entry);
static int will_record(const cJSON *entry);
static int recording_now(const cJSON *entry);
static const char *text_of(const cJSON *object, const char *name);
static int64_t seconds_of(const cJSON *object, const char *name);

int recorded_episodes_id(const char *uri, char *id, size_t size) {
  id[0] = 0;
  const char *at = uri;
  while (!strncmp(at, SCHEME, strlen(SCHEME))) at += strlen(SCHEME);
  const char *slash = strchr(at, '/');
  const int names_an_episode = slash ? slash[1] != 0 : *at && !strchr(at, '.');
  if (at == uri || !names_an_episode) return 0;
  if (strlen(at) >= size || !printable(at)) return 0;
  memcpy(id, at, strlen(at) + 1);
  return 1;
}

int recorded_episodes_match_id(const char *uri, const char *title, const char *subtitle,
  char *id, size_t size) {
  if (!recorded_episodes_id(uri, id, size)) return 0;
  if (strchr(id, '/')) return 1;
  const size_t used = strlen(id);
  const int ambiguous = !title[0] || !subtitle[0] || used + TEXT_MARK_SIZE > size;
  if (ambiguous) {
    id[0] = 0;
    return 0;
  }
  const uint32_t text = hash_of(hash_of(HASH_START, title) * HASH_STEP, subtitle);
  snprintf(id + used, size - used, "#%08x", (unsigned)text);
  return 1;
}

int recorded_episodes_covers(int64_t start, int64_t stop, const struct recorded_span *span) {
  if (stop <= start || span->ended <= span->began) return 0;
  int64_t slack = (stop - start) / SLACK_SHARE;
  if (slack < SLACK_MIN_SECONDS) slack = SLACK_MIN_SECONDS;
  if (slack > SLACK_MAX_SECONDS) slack = SLACK_MAX_SECONDS;
  return span->began <= start + slack && span->ended >= stop - slack;
}

int recorded_episodes_load(const char *path, struct recorded_episodes *episodes) {
  memset(episodes, 0, sizeof *episodes);
  FILE *file = fopen(path, "r");
  if (!file) return errno != ENOENT;
  char line[LINE_SIZE];
  int failed = 0;
  while (!failed && fgets(line, sizeof line, file)) failed = read_line(line, episodes);
  failed |= ferror(file) != 0;
  fclose(file);
  episodes->unsaved = 0;
  if (failed) recorded_episodes_free(episodes);
  return failed;
}

int recorded_episodes_save(const char *path, struct recorded_episodes *episodes) {
  if (!episodes->unsaved) return 0;
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return 1;
  for (int i = 0; i < episodes->count; i++) {
    const struct recorded_episode *episode = &episodes->items[i];
    if (episode->damaged_attempts) {
      fprintf(file, DAMAGED_WORD "%d %lld ", episode->damaged_attempts,
        (long long)episode->damaged_until);
    }
    fprintf(file, "%lld %s\n", (long long)episode->start, episode->id);
  }
  if (durable_file_commit(file, temporary, path)) return 1;
  episodes->unsaved = 0;
  return 0;
}

void recorded_episodes_free(struct recorded_episodes *episodes) {
  free(episodes->items);
  memset(episodes, 0, sizeof *episodes);
}

int recorded_episodes_has(const struct recorded_episodes *episodes, const char *id) {
  const struct recorded_episode *episode = find(episodes, id);
  return episode && settled(episode);
}

int recorded_episodes_has_before(const struct recorded_episodes *episodes, const char *id,
  int64_t start) {
  const struct recorded_episode *episode = find(episodes, id);
  return episode && settled(episode) && episode->start + EARLIER_AIRING_SECONDS < start;
}

int recorded_episodes_add(struct recorded_episodes *episodes, const char *id, int64_t start) {
  if (!id[0] || recorded_episodes_has(episodes, id)) return 0;
  struct recorded_episode *episode = find_or_add(episodes, id);
  if (!episode) return 0;
  episode->start = start;
  episode->damaged_until = 0;
  episode->damaged_attempts = 0;
  episodes->unsaved = 1;
  return 1;
}

int recorded_episodes_add_damaged(struct recorded_episodes *episodes, const char *id,
  int64_t start, int64_t stop) {
  const struct recorded_episode *known = find(episodes, id);
  if (!id[0] || (known && (settled(known) || start < known->damaged_until))) return 0;
  struct recorded_episode *episode = find_or_add(episodes, id);
  if (!episode) return 0;
  episode->start = start;
  episode->damaged_until = stop;
  episode->damaged_attempts++;
  episodes->unsaved = 1;
  return 1;
}

int recorded_episodes_note_finished(struct recorded_episodes *episodes, const cJSON *finished,
  recorded_span_fn span_of) {
  int added = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(finished, "entries")) {
    char id[RECORDED_EPISODE_ID_SIZE];
    struct recorded_span span;
    if (!match_id_of(entry, id, sizeof id)) continue;
    if (recorded_episodes_has(episodes, id)) continue;
    const int measured = span_of(text_of(entry, "filename"), &span);
    const int64_t start = seconds_of(entry, "start");
    const int64_t stop = seconds_of(entry, "stop");
    if (measured && !recorded_episodes_covers(start, stop, &span)) continue;
    if (recording_damaged(entry, recorded_seconds(entry, measured ? &span : NULL))) {
      added += recorded_episodes_add_damaged(episodes, id, start, stop);
    } else if (measured) added += recorded_episodes_add(episodes, id, start);
  }
  return added;
}

int recorded_episodes_is_repeat(const struct recorded_episodes *episodes, const cJSON *upcoming,
  const cJSON *entry) {
  char id[RECORDED_EPISODE_ID_SIZE];
  if (!text_of(entry, "autorec")[0]) return 0;
  if (!match_id_of(entry, id, sizeof id)) return 0;
  const struct recorded_episode *known = find(episodes, id);
  if (known && (settled(known) || seconds_of(entry, "start") < known->damaged_until)) return 1;
  const cJSON *other;
  cJSON_ArrayForEach(other, cJSON_GetObjectItem(upcoming, "entries")) {
    char other_id[RECORDED_EPISODE_ID_SIZE];
    if (other == entry || !will_record(other) || !comes_first(other, entry)) continue;
    if (!match_id_of(other, other_id, sizeof other_id)) continue;
    if (!strcmp(other_id, id)) return 1;
  }
  return 0;
}

int recorded_episodes_is_rerun(const struct recorded_episodes *episodes, const cJSON *entry) {
  char id[RECORDED_EPISODE_ID_SIZE];
  if (!text_of(entry, "autorec")[0]) return 0;
  if (!match_id_of(entry, id, sizeof id)) return 0;
  return recorded_episodes_has_before(episodes, id, seconds_of(entry, "start"));
}

void recorded_episodes_airing_key(const cJSON *entry, char *key, size_t size) {
  snprintf(key, size, "%s-%lld", text_of(entry, "channel"), (long long)seconds_of(entry, "start"));
}

static int read_line(char *line, struct recorded_episodes *episodes) {
  const size_t length = strlen(line);
  if (!length || line[length - 1] != '\n') return 0;
  line[length - 1] = 0;
  int attempts = 0;
  int skipped = 0;
  long long until = 0;
  if (!strncmp(line, DAMAGED_WORD, strlen(DAMAGED_WORD))) {
    if (sscanf(line, DAMAGED_WORD "%d %lld %n", &attempts, &until, &skipped) != 2) return 0;
    if (attempts < 1 || !skipped) return 0;
    line += skipped;
  }
  char *id = NULL;
  const long long start = strtoll(line, &id, 10);
  if (id == line || *id != ' ' || !id[1]) return 0;
  if (strlen(id + 1) >= RECORDED_EPISODE_ID_SIZE || !printable(id + 1)) return 0;
  if (make_room(episodes)) return 1;
  struct recorded_episode *episode = &episodes->items[episodes->count++];
  snprintf(episode->id, sizeof episode->id, "%s", id + 1);
  episode->start = start;
  episode->damaged_until = until;
  episode->damaged_attempts = attempts;
  return 0;
}

static struct recorded_episode *find(const struct recorded_episodes *episodes, const char *id) {
  for (int i = episodes->count - 1; i >= 0; i--) {
    if (!strcmp(episodes->items[i].id, id)) return &episodes->items[i];
  }
  return NULL;
}

static struct recorded_episode *find_or_add(struct recorded_episodes *episodes, const char *id) {
  struct recorded_episode *known = find(episodes, id);
  if (known) return known;
  if (make_room(episodes)) return NULL;
  struct recorded_episode *episode = &episodes->items[episodes->count++];
  memset(episode, 0, sizeof *episode);
  snprintf(episode->id, sizeof episode->id, "%s", id);
  return episode;
}

static int settled(const struct recorded_episode *episode) {
  return !episode->damaged_attempts || episode->damaged_attempts >= DAMAGED_ATTEMPTS_LIMIT;
}

static int match_id_of(const cJSON *entry, char *id, size_t size) {
  return recorded_episodes_match_id(text_of(entry, "uri"), text_of(entry, "disp_title"),
    text_of(entry, "disp_subtitle"), id, size);
}

static uint32_t hash_of(uint32_t hash, const char *text) {
  for (const char *at = text; *at; at++) hash = (hash ^ (unsigned char)*at) * HASH_STEP;
  return hash;
}

static int64_t recorded_seconds(const cJSON *entry, const struct recorded_span *span) {
  const int64_t slot = seconds_of(entry, "stop") - seconds_of(entry, "start");
  const int64_t duration = seconds_of(entry, "duration");
  const int64_t planned = duration > 0 ? duration : slot;
  if (!span) return planned;
  const int64_t written = span->ended - span->began;
  return planned > 0 && planned < written ? planned : written;
}

static int make_room(struct recorded_episodes *episodes) {
  if (episodes->count < episodes->capacity) return 0;
  if (episodes->count >= RECORDED_EPISODES_LIMIT) {
    episodes->count--;
    memmove(episodes->items, episodes->items + 1,
      sizeof episodes->items[0] * (size_t)episodes->count);
    return 0;
  }
  int capacity = episodes->capacity ? episodes->capacity * 2 : FIRST_CAPACITY;
  if (capacity > RECORDED_EPISODES_LIMIT) capacity = RECORDED_EPISODES_LIMIT;
  struct recorded_episode *items = realloc(episodes->items, sizeof *items * (size_t)capacity);
  if (!items) return 1;
  episodes->items = items;
  episodes->capacity = capacity;
  return 0;
}

static int printable(const char *text) {
  for (const char *at = text; *at; at++) if ((unsigned char)*at < ' ') return 0;
  return 1;
}

static int comes_first(const cJSON *other, const cJSON *entry) {
  const int64_t other_start = seconds_of(other, "start");
  const int64_t start = seconds_of(entry, "start");
  if (other_start != start) return other_start < start;
  if (recording_now(other)) return 1;
  if (!text_of(other, "autorec")[0]) return 1;
  return strcmp(text_of(other, "uuid"), text_of(entry, "uuid")) < 0;
}

static int will_record(const cJSON *entry) {
  return recording_now(entry) || !cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
}

static int recording_now(const cJSON *entry) {
  return !strncmp(text_of(entry, "sched_status"), "recording", 9);
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static int64_t seconds_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? (int64_t)item->valuedouble : 0;
}
