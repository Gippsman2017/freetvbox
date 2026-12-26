#ifndef FREETVBOX_UI_RATINGS_H
#define FREETVBOX_UI_RATINGS_H

#include <stddef.h>

enum ui_rating {
  UI_RATING_NONE,
  UI_RATING_C,
  UI_RATING_G,
  UI_RATING_PG,
  UI_RATING_M,
  UI_RATING_MA15,
  UI_RATING_R18,
  UI_RATING_COUNT,
};

enum ui_advice {
  UI_ADVICE_ADULT_THEMES = 1 << 0,
  UI_ADVICE_DRUGS = 1 << 1,
  UI_ADVICE_HORROR = 1 << 2,
  UI_ADVICE_LANGUAGE = 1 << 3,
  UI_ADVICE_NUDITY = 1 << 4,
  UI_ADVICE_SEX = 1 << 5,
  UI_ADVICE_VIOLENCE = 1 << 6,
};

enum ui_rating ui_rating_from_age(int age);
const char *ui_rating_code(enum ui_rating rating);
enum ui_rating ui_rating_checked(int value);
unsigned ui_advice_take(char *text);
void ui_advice_describe(unsigned advice, char *out, size_t size);

#endif
