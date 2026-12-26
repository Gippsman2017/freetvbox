#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "ui_ratings.h"

struct age_step {
  int highest_age;
  enum ui_rating rating;
};

struct advice_word {
  const char *start;
  unsigned bit;
  const char *description;
};

static const struct age_step age_steps[] = {
  {7, UI_RATING_C},
  {9, UI_RATING_G},
  {11, UI_RATING_PG},
  {13, UI_RATING_M},
  {15, UI_RATING_MA15},
};

static const char *const rating_codes[UI_RATING_COUNT] = {
  [UI_RATING_NONE] = "",
  [UI_RATING_C] = "C",
  [UI_RATING_G] = "G",
  [UI_RATING_PG] = "PG",
  [UI_RATING_M] = "M",
  [UI_RATING_MA15] = "MA15+",
  [UI_RATING_R18] = "R18+",
};

static const struct advice_word advice_words[] = {
  {"a", UI_ADVICE_ADULT_THEMES, "adult themes"},
  {"d", UI_ADVICE_DRUGS, "drug references"},
  {"h", UI_ADVICE_HORROR, "horror"},
  {"l", UI_ADVICE_LANGUAGE, "language"},
  {"n", UI_ADVICE_NUDITY, "nudity"},
  {"s", UI_ADVICE_SEX, "sex references"},
  {"v", UI_ADVICE_VIOLENCE, "violence"},
};

static const char advice_label[] = "consumer advice";

static const char *find_label(const char *text);
static unsigned advice_in(const char *list, size_t length);
static unsigned advice_of_word(const char *word, size_t length);
static void tidy_spaces(char *text);

enum ui_rating ui_rating_from_age(int age) {
  if (age <= 0) return UI_RATING_NONE;
  const size_t steps = sizeof age_steps / sizeof age_steps[0];
  for (size_t i = 0; i < steps; i++) {
    if (age <= age_steps[i].highest_age) return age_steps[i].rating;
  }
  return UI_RATING_R18;
}

const char *ui_rating_code(enum ui_rating rating) {
  return rating > UI_RATING_NONE && rating < UI_RATING_COUNT ? rating_codes[rating] : "";
}

enum ui_rating ui_rating_checked(int value) {
  return value > UI_RATING_NONE && value < UI_RATING_COUNT ? (enum ui_rating)value : UI_RATING_NONE;
}

unsigned ui_advice_take(char *text) {
  if (!text) return 0;
  const char *label = find_label(text);
  if (!label) return 0;
  const char *colon = label + strlen(advice_label);
  while (*colon == ' ') colon++;
  if (*colon != ':') return 0;
  const char *list = colon + 1;
  const char *stop = strchr(list, '.');
  const size_t length = stop ? (size_t)(stop - list) : strlen(list);
  const unsigned advice = advice_in(list, length);
  const char *after = stop ? stop + 1 : list + length;
  char *cut = text + (label - text);
  memmove(cut, after, strlen(after) + 1);
  tidy_spaces(text);
  return advice;
}

void ui_advice_describe(unsigned advice, char *out, size_t size) {
  if (!size) return;
  out[0] = 0;
  size_t used = 0;
  const size_t words = sizeof advice_words / sizeof advice_words[0];
  for (size_t i = 0; i < words; i++) {
    if (!(advice & advice_words[i].bit)) continue;
    const int wrote = snprintf(out + used, size - used, "%s%s", used ? ", " : "",
      advice_words[i].description);
    if (wrote < 0 || (size_t)wrote >= size - used) break;
    used += (size_t)wrote;
  }
  if (out[0]) out[0] = (char)toupper((unsigned char)out[0]);
}

static const char *find_label(const char *text) {
  const size_t label_length = strlen(advice_label);
  for (const char *at = text; *at; at++) {
    if (!strncasecmp(at, advice_label, label_length)) return at;
  }
  return NULL;
}

static unsigned advice_in(const char *list, size_t length) {
  unsigned advice = 0;
  size_t at = 0;
  while (at < length) {
    while (at < length && !isalpha((unsigned char)list[at])) at++;
    const size_t start = at;
    while (at < length && isalpha((unsigned char)list[at])) at++;
    if (at > start) advice |= advice_of_word(list + start, at - start);
  }
  return advice;
}

static unsigned advice_of_word(const char *word, size_t length) {
  const size_t words = sizeof advice_words / sizeof advice_words[0];
  for (size_t i = 0; i < words; i++) {
    const struct advice_word *entry = &advice_words[i];
    const int letter = length == 1 && tolower((unsigned char)word[0]) == entry->start[0];
    const size_t described = strcspn(entry->description, " ");
    const int named = length >= 3 && length <= described &&
      !strncasecmp(word, entry->description, length);
    if (letter || named) return entry->bit;
  }
  return 0;
}

static void tidy_spaces(char *text) {
  char *write = text;
  int space = 1;
  for (const char *read = text; *read; read++) {
    const int blank = *read == ' ';
    if (blank && space) continue;
    *write++ = *read;
    space = blank;
  }
  while (write > text && write[-1] == ' ') write--;
  *write = 0;
}
