#ifndef FREETVBOX_RECORDED_EPISODES_H
#define FREETVBOX_RECORDED_EPISODES_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"

#define RECORDED_EPISODE_ID_SIZE 128
#define RECORDED_EPISODES_LIMIT 10000
#define DAMAGED_ATTEMPTS_LIMIT 3

struct recorded_episode {
  char id[RECORDED_EPISODE_ID_SIZE];
  int64_t start;
  int64_t damaged_until;
  int damaged_attempts;
};

struct recorded_episodes {
  struct recorded_episode *items;
  int count;
  int capacity;
  int unsaved;
};

struct recorded_span {
  int64_t began;
  int64_t ended;
};

typedef int (*recorded_span_fn)(const char *filename, struct recorded_span *span);

int recorded_episodes_id(const char *uri, char *id, size_t size);
int recorded_episodes_match_id(const char *uri, const char *title, const char *subtitle,
  char *id, size_t size);
int recorded_episodes_covers(int64_t start, int64_t stop, const struct recorded_span *span);
int recorded_episodes_load(const char *path, struct recorded_episodes *episodes);
int recorded_episodes_save(const char *path, struct recorded_episodes *episodes);
void recorded_episodes_free(struct recorded_episodes *episodes);
int recorded_episodes_has(const struct recorded_episodes *episodes, const char *id);
int recorded_episodes_has_before(const struct recorded_episodes *episodes, const char *id,
  int64_t start);
int recorded_episodes_add(struct recorded_episodes *episodes, const char *id, int64_t start);
int recorded_episodes_add_damaged(struct recorded_episodes *episodes, const char *id,
  int64_t start, int64_t stop);
int recorded_episodes_note_finished(struct recorded_episodes *episodes, const cJSON *finished,
  recorded_span_fn span_of);
int recorded_episodes_is_repeat(const struct recorded_episodes *episodes, const cJSON *upcoming,
  const cJSON *entry);
int recorded_episodes_is_rerun(const struct recorded_episodes *episodes, const cJSON *entry);
void recorded_episodes_airing_key(const cJSON *entry, char *key, size_t size);

#endif
