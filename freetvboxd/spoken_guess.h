#ifndef FREETVBOX_SPOKEN_GUESS_H
#define FREETVBOX_SPOKEN_GUESS_H

#define SPOKEN_GUESS_TEXT 160
#define SPOKEN_GUESS_SYMBOLS 36
#define SPOKEN_GUESS_LEAST 60
#define SPOKEN_GUESS_SURE 85

struct spoken_heard {
  char letters[SPOKEN_GUESS_TEXT];
  char sounds[SPOKEN_GUESS_TEXT];
  int letter_count;
  int sound_count;
  unsigned char counts[SPOKEN_GUESS_SYMBOLS];
};

void spoken_guess_prepare(const char *heard, struct spoken_heard *out);
int spoken_guess_match(const struct spoken_heard *heard, const char *name);
int spoken_guess_score(const char *heard, const char *name);
void spoken_guess_sounds(const char *letters, char *out, int size);

#endif
