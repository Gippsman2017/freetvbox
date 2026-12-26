#ifndef FREETVBOX_WATCH_WORDS_H
#define FREETVBOX_WATCH_WORDS_H

#include <stddef.h>
#include <stdint.h>

#define WATCH_WORDS_LIMIT 60
#define WATCH_WORDS_PATTERN_SIZE (2 * WATCH_WORDS_LIMIT + 8)
#define WATCH_WORDS_NAME_SIZE (WATCH_WORDS_LIMIT + 24)
#define WATCH_WORDS_DAYS 7
#define WATCH_WORDS_SIMULCAST_SECONDS 120
#define WATCH_WORDS_MATCH_LIMIT 100
#define WATCH_WORDS_OVER_LIMIT_TEXT "Too many programmes match. Try a longer name."
#define WATCH_WORDS_UNKNOWN_TEXT "The guide is still updating. Try again soon."

struct watch_words_showing {
  const char *title;
  int64_t start;
  int64_t stop;
};

void watch_words_tidy(const char *typed, char *out, size_t size);
int watch_words_match(const char *words, const char *text);
void watch_words_pattern(const char *words, char *out, size_t size);
void watch_words_rule_name(const char *words, int descriptions, char *out, size_t size);
int watch_words_over_limit(int matches);
int watch_words_coming_up(const struct watch_words_showing *showing, int64_t now);
int watch_words_same_showing(const struct watch_words_showing *a,
  const struct watch_words_showing *b);

#endif
