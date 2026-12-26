#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "watch_words.h"

#define REGEX_SYNTAX ".*+?^${}()|[]\\"
#define WORD_EDGE "\\b"
#define OPEN_QUOTE "\xe2\x80\x9c"
#define CLOSE_QUOTE "\xe2\x80\x9d"
#define DAY_SECONDS 86400

static size_t letter_start(const char *text, size_t end);
static size_t matched_length(const char *words, const char *text);
static uint32_t letter_at(const char *text, size_t *length);
static uint32_t letter_before(const char *text, size_t at);
static uint32_t lower_case(uint32_t letter);
static int in_word(uint32_t letter);
static int between(uint32_t letter, uint32_t first, uint32_t last);

void watch_words_tidy(const char *typed, char *out, size_t size) {
  size_t used = 0;
  int gap = 0;
  for (const char *at = typed; *at; at++) {
    if (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\r') {
      gap = used > 0;
      continue;
    }
    if (used + (size_t)gap + 1 >= size) {
      if (((unsigned char)*at & 0xc0) == 0x80) used = letter_start(out, used);
      break;
    }
    if (gap) out[used++] = ' ';
    gap = 0;
    out[used++] = *at;
  }
  out[used] = 0;
}

int watch_words_match(const char *words, const char *text) {
  size_t unused = 0;
  if (!words[0]) return 0;
  const int edge_first = in_word(letter_at(words, &unused));
  const int edge_last = in_word(letter_before(words, strlen(words)));
  size_t at = 0;
  while (text[at]) {
    size_t step = 0;
    letter_at(text + at, &step);
    const size_t length = matched_length(words, text + at);
    const int starts = !edge_first || !in_word(letter_before(text, at));
    const int ends = !edge_last || !in_word(letter_at(text + at + length, &unused));
    if (length && starts && ends) return 1;
    at += step;
  }
  return 0;
}

void watch_words_pattern(const char *words, char *out, size_t size) {
  size_t length = 0;
  const char *first_edge = in_word(letter_at(words, &length)) ? WORD_EDGE : "";
  const char *last_edge = in_word(letter_before(words, strlen(words))) ? WORD_EDGE : "";
  size_t used = (size_t)snprintf(out, size, "%s", first_edge);
  for (const char *at = words; *at && used + 5 < size; at++) {
    if (strchr(REGEX_SYNTAX, *at)) out[used++] = '\\';
    out[used++] = *at;
  }
  snprintf(out + used, size - used, "%s", last_edge);
}

void watch_words_rule_name(const char *words, int descriptions, char *out, size_t size) {
  snprintf(out, size, "%s " OPEN_QUOTE "%s" CLOSE_QUOTE, descriptions ? "Mentions" : "Title has",
    words);
}

int watch_words_over_limit(int matches) {
  return matches > WATCH_WORDS_MATCH_LIMIT;
}

int watch_words_coming_up(const struct watch_words_showing *showing, int64_t now) {
  return showing->stop > now && showing->start < now + WATCH_WORDS_DAYS * DAY_SECONDS;
}

int watch_words_same_showing(const struct watch_words_showing *a,
  const struct watch_words_showing *b) {
  const int64_t apart = a->start > b->start ? a->start - b->start : b->start - a->start;
  return apart <= WATCH_WORDS_SIMULCAST_SECONDS && !strcasecmp(a->title, b->title);
}

static size_t letter_start(const char *text, size_t end) {
  size_t start = end;
  while (start && ((unsigned char)text[start - 1] & 0xc0) == 0x80) start--;
  return start ? start - 1 : 0;
}

static size_t matched_length(const char *words, const char *text) {
  size_t used = 0;
  size_t at = 0;
  while (words[at]) {
    size_t wanted_length = 0;
    size_t length = 0;
    const uint32_t wanted = lower_case(letter_at(words + at, &wanted_length));
    if (!text[used] || lower_case(letter_at(text + used, &length)) != wanted) return 0;
    at += wanted_length;
    used += length;
  }
  return used;
}

static uint32_t letter_at(const char *text, size_t *length) {
  const unsigned char *bytes = (const unsigned char *)text;
  *length = bytes[0] ? 1 : 0;
  const int more = bytes[0] >= 0xf0 ? 3 : bytes[0] >= 0xe0 ? 2 : bytes[0] >= 0xc0 ? 1 : 0;
  uint32_t letter = more == 3 ? bytes[0] & 7 : more == 2 ? bytes[0] & 15
    : more == 1 ? bytes[0] & 31 : bytes[0];
  for (int i = 1; i <= more; i++) {
    if ((bytes[i] & 0xc0) != 0x80) return bytes[0];
    letter = letter << 6 | (bytes[i] & 63);
  }
  *length += (size_t)more;
  return letter;
}

static uint32_t letter_before(const char *text, size_t at) {
  size_t unused = 0;
  if (!at) return 0;
  size_t start = at - 1;
  while (start && at - start < 4 && ((unsigned char)text[start] & 0xc0) == 0x80) start--;
  return letter_at(text + start, &unused);
}

static uint32_t lower_case(uint32_t letter) {
  if (between(letter, 'A', 'Z')) return letter + 32;
  if (between(letter, 0xc0, 0xde) && letter != 0xd7) return letter + 32;
  if (between(letter, 0x100, 0x137) || between(letter, 0x14a, 0x177)) return letter | 1;
  if (between(letter, 0x139, 0x148) || between(letter, 0x179, 0x17e)) return letter + (letter & 1);
  return letter;
}

static int in_word(uint32_t letter) {
  if (between(letter, '0', '9') || between(lower_case(letter), 'a', 'z') || letter == '_') return 1;
  if (letter == 0xaa || letter == 0xb5 || letter == 0xba) return 1;
  if (letter == 0xd7 || letter == 0xf7) return 0;
  return between(letter, 0xc0, 0x1fff) || between(letter, 0x3040, 0xffef);
}

static int between(uint32_t letter, uint32_t first, uint32_t last) {
  return letter >= first && letter <= last;
}
