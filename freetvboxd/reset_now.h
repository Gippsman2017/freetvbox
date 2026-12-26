#ifndef FREETVBOX_RESET_NOW_H
#define FREETVBOX_RESET_NOW_H

#include "ui_reset.h"

void reset_now_configure(const char *data_directory, const char *version,
  int (*recordings_now)(void), void (*close_games)(void));
enum ui_reset_answer reset_now(void);
enum ui_reset_answer reset_now_answer(void);
int reset_now_waiting(void);

#endif
