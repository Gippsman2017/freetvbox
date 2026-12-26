#ifndef FREETVBOX_WATCH_WORDS_GUIDE_H
#define FREETVBOX_WATCH_WORDS_GUIDE_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"

#define WATCH_WORDS_PATH_SIZE 1536

struct watch_words_channels {
  const void *context;
  int (*records)(const void *context, const char *channel_uuid);
  int count;
};

struct watch_words_matches {
  const cJSON **events;
  int titles;
  int descriptions;
  int cut_short;
};

enum watch_words_verdict {
  WATCH_WORDS_ALLOWED,
  WATCH_WORDS_OVER_LIMIT,
  WATCH_WORDS_UNKNOWN,
};

void watch_words_guide_path(int64_t now, char *out, size_t size);
int watch_words_guide_known(const cJSON *grid, const struct watch_words_channels *channels);
void watch_words_preview_path(const char *words, int64_t now, char *out, size_t size);
void watch_words_scope_path(const char *words, int descriptions, int64_t now, char *out,
  size_t size);
int watch_words_find(const char *words, const cJSON *grid,
  const struct watch_words_channels *channels, struct watch_words_matches *found);
void watch_words_matches_free(struct watch_words_matches *found);
enum watch_words_verdict watch_words_judge(const struct watch_words_matches *found,
  int descriptions);

#endif
