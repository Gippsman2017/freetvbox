#ifndef FREETVBOX_UI_KIDS_SCREENS_H
#define FREETVBOX_UI_KIDS_SCREENS_H

#include "ui_kids.h"

enum ui_kids_choice {
  UI_KIDS_CHOICE_NONE,
  UI_KIDS_CHOICE_QUARTER_HOUR,
  UI_KIDS_CHOICE_HALF_HOUR,
  UI_KIDS_CHOICE_HOUR,
  UI_KIDS_CHOICE_FULL_MENU,
};

void ui_kids_closed_create(lv_obj_t *layer);
void ui_kids_closed_show(const struct ui_kids_state *state);
void ui_kids_closed_hide(void);

void ui_kids_warning_show(const struct ui_kids_state *state, int in_the_way);
void ui_kids_warning_hide(void);
int ui_kids_warning_showing(void);
int ui_kids_warning_place(struct ui_board_place *place, int *corner);

void ui_kids_sheet_open(const struct ui_kids_state *state, int time_offered,
  enum ui_kids_opens opens);
void ui_kids_sheet_close(void);
int ui_kids_sheet_showing(void);
enum ui_kids_choice ui_kids_sheet_handle_key(enum ui_key key);

#endif
