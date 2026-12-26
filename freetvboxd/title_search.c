#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "title_search.h"

#define KEY_LIMIT 160
#define WORD_LIMIT 16

static void search_key(const char *text, char *out, size_t size);
static int words_of(char *key, char **words, int limit);
static int starts_word(const char *key, const char *at);
static int has_word_starting(char *const *words, int count, const char *prefix);

int title_search_score(const char *query, const char *title) {
  char wanted[KEY_LIMIT];
  char key[KEY_LIMIT];
  search_key(query, wanted, sizeof wanted);
  search_key(title, key, sizeof key);
  if (!wanted[0] || !key[0]) return 0;
  if (!strncmp(key, wanted, strlen(wanted))) return TITLE_SEARCH_STARTS;
  for (const char *at = strstr(key, wanted); at; at = strstr(at + 1, wanted)) {
    if (starts_word(key, at)) return TITLE_SEARCH_PHRASE;
  }
  char *query_words[WORD_LIMIT];
  char *title_words[WORD_LIMIT];
  const int query_count = words_of(wanted, query_words, WORD_LIMIT);
  const int title_count = words_of(key, title_words, WORD_LIMIT);
  for (int i = 0; i < query_count; i++) {
    if (!has_word_starting(title_words, title_count, query_words[i])) return 0;
  }
  return query_count ? TITLE_SEARCH_WORDS : 0;
}

static void search_key(const char *text, char *out, size_t size) {
  size_t used = 0;
  int gap = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used + 2 < size; at++) {
    if (*at == '\'') continue;
    if (!isalnum(*at) && *at < 0x80) {
      gap = used > 0;
      continue;
    }
    if (gap) out[used++] = ' ';
    gap = 0;
    out[used++] = (char)tolower(*at);
  }
  out[used] = 0;
}

static int words_of(char *key, char **words, int limit) {
  int count = 0;
  char *rest = NULL;
  for (char *word = strtok_r(key, " ", &rest); word && count < limit;
    word = strtok_r(NULL, " ", &rest)) {
    words[count++] = word;
  }
  return count;
}

static int starts_word(const char *key, const char *at) {
  return at == key || at[-1] == ' ';
}

static int has_word_starting(char *const *words, int count, const char *prefix) {
  for (int i = 0; i < count; i++) {
    if (!strncmp(words[i], prefix, strlen(prefix))) return 1;
  }
  return 0;
}
