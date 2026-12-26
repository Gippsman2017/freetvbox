#include <stdlib.h>
#include <string.h>
#include "spoken_guess.h"

#define WORD_LIMIT 24
#define SHORTEST_HEARD 4
#define LETTERS_LEAST 50
#define SOUNDS_LEAST 60
#define LEFT_OUT_COST 1
#define LEFT_OUT_MOST 4
#define PERCENT 100

struct words {
  char text[SPOKEN_GUESS_TEXT];
  int count;
  int start[WORD_LIMIT];
  int length[WORD_LIMIT];
};

struct letter_bag {
  int counts[SPOKEN_GUESS_SYMBOLS];
  int difference;
};

struct sound {
  const char *letters;
  const char *code;
  int first_only;
};

static const char *const number_words[][2] = {
  {"zero", "0"}, {"one", "1"}, {"two", "2"}, {"three", "3"}, {"four", "4"}, {"five", "5"},
  {"six", "6"}, {"seven", "7"}, {"eight", "8"}, {"nine", "9"}, {"ten", "10"}, {"eleven", "11"},
  {"twelve", "12"}, {"thirteen", "13"}, {"fourteen", "14"}, {"fifteen", "15"},
  {"sixteen", "16"}, {"seventeen", "17"}, {"eighteen", "18"}, {"nineteen", "19"},
  {"twenty", "20"}, {"thirty", "30"}, {"forty", "40"}, {"fifty", "50"}, {"sixty", "60"},
  {"seventy", "70"}, {"eighty", "80"}, {"ninety", "90"},
};
static const struct sound letter_sounds[] = {
  {"0", "0", 0}, {"1", "1", 0}, {"2", "2", 0}, {"3", "3", 0}, {"4", "4", 0}, {"5", "5", 0},
  {"6", "6", 0}, {"7", "7", 0}, {"8", "8", 0}, {"9", "9", 0}, {"kn", "N", 1}, {"gn", "N", 0},
  {"wr", "R", 1}, {"ps", "S", 1}, {"tch", "X", 0}, {"sch", "SK", 0}, {"sh", "X", 0},
  {"ch", "X", 0}, {"th", "Q", 0}, {"ph", "F", 0}, {"gh", "", 0}, {"ck", "K", 0},
  {"qu", "KW", 0}, {"dg", "J", 0}, {"wh", "W", 0}, {"ce", "S", 0}, {"ci", "S", 0},
  {"cy", "S", 0}, {"b", "P", 0}, {"c", "K", 0}, {"d", "T", 0}, {"f", "F", 0}, {"g", "K", 0},
  {"j", "J", 0}, {"k", "K", 0}, {"l", "L", 0}, {"m", "M", 0}, {"n", "N", 0}, {"p", "P", 0},
  {"q", "K", 0}, {"r", "R", 0}, {"s", "S", 0}, {"t", "T", 0}, {"v", "F", 0}, {"x", "KS", 0},
  {"z", "S", 0},
};

static void split_words(const char *text, struct words *out);
static void use_digits(struct words *words);
static const char *digits_for(const char *word, int length);
static int apostrophe_length(const unsigned char *at);
static char lower_ascii(unsigned char c);
static void drop_leading_the(struct words *words);
static void add_to_bag(const struct spoken_heard *heard, struct letter_bag *bag,
  const char *letters, int length);
static int too_far_apart(const struct spoken_heard *heard, const struct letter_bag *bag,
  int length);
static int symbol_of(char letter);
static int span_score(const struct spoken_heard *heard, const char *span, int length,
  int left_out);
static char first_sound(const char *word);
static int likeness(const char *a, int a_length, const char *b, int b_length, int least);
static int edit_distance(const char *a, int a_length, const char *b, int b_length, int most);
static const char *sound_at(const char *letters, int at, int *used);
static const char *vowel_sound_at(const char *letters, int at);
static int is_vowel(char letter);

void spoken_guess_prepare(const char *heard, struct spoken_heard *out) {
  struct words words;
  split_words(heard, &words);
  drop_leading_the(&words);
  out->letter_count = 0;
  for (int i = 0; i < words.count; i++) {
    memcpy(out->letters + out->letter_count, words.text + words.start[i],
      (size_t)words.length[i]);
    out->letter_count += words.length[i];
  }
  out->letters[out->letter_count] = 0;
  memset(out->counts, 0, sizeof out->counts);
  for (int i = 0; i < out->letter_count; i++) out->counts[symbol_of(out->letters[i])]++;
  spoken_guess_sounds(out->letters, out->sounds, SPOKEN_GUESS_TEXT);
  out->sound_count = (int)strlen(out->sounds);
}

int spoken_guess_match(const struct spoken_heard *heard, const char *name) {
  if (heard->letter_count < SHORTEST_HEARD) return 0;
  struct words words;
  split_words(name, &words);
  int best = 0;
  for (int first = 0; first < words.count; first++) {
    const char *span = words.text + words.start[first];
    if (first_sound(span) != heard->sounds[0]) continue;
    struct letter_bag bag = {.difference = heard->letter_count};
    for (int last = first; last < words.count; last++) {
      add_to_bag(heard, &bag, words.text + words.start[last], words.length[last]);
      const int length = words.start[last] + words.length[last] - words.start[first];
      if (length * 2 < heard->letter_count) continue;
      if (length > heard->letter_count * 2) break;
      if (too_far_apart(heard, &bag, length)) continue;
      const int score = span_score(heard, span, length, words.count - (last - first + 1));
      if (score > best) best = score;
    }
  }
  return best >= SPOKEN_GUESS_LEAST ? best : 0;
}

int spoken_guess_score(const char *heard, const char *name) {
  struct spoken_heard prepared;
  spoken_guess_prepare(heard, &prepared);
  return spoken_guess_match(&prepared, name);
}

void spoken_guess_sounds(const char *letters, char *out, int size) {
  int used = 0;
  int joined = 0;
  const int length = (int)strlen(letters);
  for (int at = 0; at < length;) {
    if (at > 0 && letters[at] == letters[at - 1]) {
      at++;
      continue;
    }
    int consumed = 1;
    const char *code = sound_at(letters, at, &consumed);
    at += consumed;
    if (!code[0]) {
      joined = 0;
      continue;
    }
    if (joined && used && out[used - 1] == code[0]) code++;
    for (; *code && used + 1 < size; code++) out[used++] = *code;
    joined = 1;
  }
  out[used] = 0;
}

static void split_words(const char *text, struct words *out) {
  int used = 0;
  out->count = 0;
  int in_word = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at; at++) {
    const int skipped = apostrophe_length(at);
    if (skipped) {
      at += skipped - 1;
      continue;
    }
    const char letter = lower_ascii(*at);
    if (!letter) {
      in_word = 0;
      continue;
    }
    if (used + 1 >= SPOKEN_GUESS_TEXT) break;
    if (!in_word) {
      if (out->count == WORD_LIMIT) break;
      out->start[out->count] = used;
      out->length[out->count++] = 0;
      in_word = 1;
    }
    out->text[used++] = letter;
    out->length[out->count - 1]++;
  }
  out->text[used] = 0;
  use_digits(out);
}

static void use_digits(struct words *words) {
  char text[SPOKEN_GUESS_TEXT];
  int used = 0;
  for (int i = 0; i < words->count; i++) {
    const char *word = words->text + words->start[i];
    const char *digits = digits_for(word, words->length[i]);
    const int length = digits ? (int)strlen(digits) : words->length[i];
    memcpy(text + used, digits ? digits : word, (size_t)length);
    words->start[i] = used;
    words->length[i] = length;
    used += length;
  }
  memcpy(words->text, text, (size_t)used);
  words->text[used] = 0;
}

static const char *digits_for(const char *word, int length) {
  for (size_t i = 0; i < sizeof number_words / sizeof *number_words; i++) {
    const char *number = number_words[i][0];
    if ((int)strlen(number) == length && !strncmp(word, number, (size_t)length)) {
      return number_words[i][1];
    }
  }
  return NULL;
}

static int apostrophe_length(const unsigned char *at) {
  if (*at == '\'') return 1;
  return at[0] == 0xe2 && at[1] == 0x80 && at[2] == 0x99 ? 3 : 0;
}

static char lower_ascii(unsigned char c) {
  if (c >= 'a' && c <= 'z') return (char)c;
  if (c >= 'A' && c <= 'Z') return (char)(c - 'A' + 'a');
  return c >= '0' && c <= '9' ? (char)c : 0;
}

static void drop_leading_the(struct words *words) {
  const int leading_the = words->count > 1 && words->length[0] == 3 &&
    !strncmp(words->text + words->start[0], "the", 3);
  if (!leading_the) return;
  memmove(words->start, words->start + 1, (size_t)(words->count - 1) * sizeof *words->start);
  memmove(words->length, words->length + 1, (size_t)(words->count - 1) * sizeof *words->length);
  words->count--;
}

static void add_to_bag(const struct spoken_heard *heard, struct letter_bag *bag,
  const char *letters, int length) {
  for (int i = 0; i < length; i++) {
    const int symbol = symbol_of(letters[i]);
    bag->difference += bag->counts[symbol] < heard->counts[symbol] ? -1 : 1;
    bag->counts[symbol]++;
  }
}

static int too_far_apart(const struct spoken_heard *heard, const struct letter_bag *bag,
  int length) {
  const int longer = heard->letter_count > length ? heard->letter_count : length;
  const int most = longer * (PERCENT - LETTERS_LEAST) / PERCENT;
  return (bag->difference + 1) / 2 > most;
}

static int symbol_of(char letter) {
  return letter >= 'a' ? letter - 'a' : letter - '0' + ('z' - 'a' + 1);
}

static int span_score(const struct spoken_heard *heard, const char *span, int length,
  int left_out) {
  const int letters = likeness(heard->letters, heard->letter_count, span, length, LETTERS_LEAST);
  if (letters < LETTERS_LEAST) return 0;
  char spelt[SPOKEN_GUESS_TEXT];
  char sounds[SPOKEN_GUESS_TEXT];
  memcpy(spelt, span, (size_t)length);
  spelt[length] = 0;
  spoken_guess_sounds(spelt, sounds, sizeof sounds);
  const int sound = likeness(heard->sounds, heard->sound_count, sounds, (int)strlen(sounds),
    SOUNDS_LEAST);
  if (sound < SOUNDS_LEAST) return 0;
  const int cost = left_out * LEFT_OUT_COST;
  return (letters + sound) / 2 - (cost < LEFT_OUT_MOST ? cost : LEFT_OUT_MOST);
}

static char first_sound(const char *word) {
  int used;
  return sound_at(word, 0, &used)[0];
}

static int likeness(const char *a, int a_length, const char *b, int b_length, int least) {
  const int longer = a_length > b_length ? a_length : b_length;
  if (!longer) return 0;
  const int most = longer * (PERCENT - least) / PERCENT;
  const int distance = edit_distance(a, a_length, b, b_length, most);
  return PERCENT - distance * PERCENT / longer;
}

static int edit_distance(const char *a, int a_length, const char *b, int b_length, int most) {
  if (abs(a_length - b_length) > most) return most + 1;
  int rows[3][SPOKEN_GUESS_TEXT + 1];
  int *before = rows[0];
  int *previous = rows[1];
  int *current = rows[2];
  for (int j = 0; j <= b_length; j++) previous[j] = j;
  for (int i = 1; i <= a_length; i++) {
    current[0] = i;
    int lowest = i;
    for (int j = 1; j <= b_length; j++) {
      int best = previous[j - 1] + (a[i - 1] != b[j - 1]);
      if (previous[j] + 1 < best) best = previous[j] + 1;
      if (current[j - 1] + 1 < best) best = current[j - 1] + 1;
      const int swapped = i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1];
      if (swapped && before[j - 2] + 1 < best) best = before[j - 2] + 1;
      current[j] = best;
      if (best < lowest) lowest = best;
    }
    if (lowest > most) return most + 1;
    int *spare = before;
    before = previous;
    previous = current;
    current = spare;
  }
  return previous[b_length];
}

static const char *sound_at(const char *letters, int at, int *used) {
  *used = 1;
  const char *vowel = vowel_sound_at(letters, at);
  if (vowel) return vowel;
  for (size_t i = 0; i < sizeof letter_sounds / sizeof *letter_sounds; i++) {
    const struct sound *sound = &letter_sounds[i];
    if (sound->letters[0] != letters[at] || (sound->first_only && at > 0)) continue;
    const size_t length = strlen(sound->letters);
    if (strncmp(letters + at, sound->letters, length)) continue;
    *used = (int)length;
    return sound->code;
  }
  return "";
}

static const char *vowel_sound_at(const char *letters, int at) {
  const char letter = letters[at];
  if (is_vowel(letter)) return at == 0 ? "A" : "";
  if (letter == 'y') return at == 0 ? "Y" : "";
  if (letter == 'w') return is_vowel(letters[at + 1]) ? "W" : "";
  if (letter == 'h') return at == 0 && is_vowel(letters[at + 1]) ? "H" : "";
  return NULL;
}

static int is_vowel(char letter) {
  return letter && strchr("aeiou", letter) != NULL;
}
