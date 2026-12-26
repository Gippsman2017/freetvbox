#ifndef FREETVBOX_UI_PIN_TIMES_H
#define FREETVBOX_UI_PIN_TIMES_H

#include "ui_internal.h"

#define UI_PIN_WHEN_ROWS 2
#define UI_PIN_HOURS_ROWS 2

struct ui_pin_times_pages {
  lv_obj_t *when;
  lv_obj_t *hours;
  lv_obj_t *duration;
};

struct ui_pin_times_focus {
  int when;
  int hours;
  int duration;
};

void ui_pin_times_create(const struct ui_pin_times_pages *pages);
void ui_pin_times_refresh(const struct ui_pin_times_focus *focus);
const char *ui_pin_when_summary(void);
const char *ui_unlock_duration_summary(void);
int ui_pin_when_row(void);
int ui_unlock_duration_row(void);
int ui_pin_when_choose(int row);
void ui_pin_hours_change(int row, int step);
void ui_unlock_duration_choose(int row);

#endif
