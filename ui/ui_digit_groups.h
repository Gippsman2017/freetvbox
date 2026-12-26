#ifndef FREETVBOX_UI_DIGIT_GROUPS_H
#define FREETVBOX_UI_DIGIT_GROUPS_H

#include <stdio.h>

static inline void ui_group_digits(int value, char *text, size_t size) {
  if (value >= 1000000) {
    snprintf(text, size, "%d,%03d,%03d", value / 1000000, value / 1000 % 1000, value % 1000);
  } else if (value >= 1000) {
    snprintf(text, size, "%d,%03d", value / 1000, value % 1000);
  } else {
    snprintf(text, size, "%d", value);
  }
}

#endif
