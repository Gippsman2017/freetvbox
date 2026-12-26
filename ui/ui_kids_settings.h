#ifndef FREETVBOX_UI_KIDS_SETTINGS_H
#define FREETVBOX_UI_KIDS_SETTINGS_H

#include "ui_kids.h"

#define UI_KIDS_LIST_PAGE_ROWS 5
#define UI_KIDS_BEDTIME_ROWS 4

enum ui_kids_page {
  UI_KIDS_PAGE_SHOW,
  UI_KIDS_PAGE_CHANNELS,
  UI_KIDS_PAGE_RECORDINGS,
  UI_KIDS_PAGE_GAMES,
  UI_KIDS_PAGE_LIMIT,
  UI_KIDS_PAGE_LOCK,
  UI_KIDS_PAGE_BUTTONS,
  UI_KIDS_PAGE_BEDTIME,
  UI_KIDS_PAGE_INTRO,
  UI_KIDS_PAGES,
};

void ui_kids_settings_create(lv_obj_t *const *pages, const char *const *limit_titles);
void ui_kids_settings_refresh(enum ui_kids_page page, int row);
int ui_kids_settings_rows(enum ui_kids_page page);
int ui_kids_settings_first_row(enum ui_kids_page page);
lv_obj_t *ui_kids_settings_list(enum ui_kids_page page);
int ui_kids_settings_choose(enum ui_kids_page page, int row);
int ui_kids_settings_step(int row, int step);
const char *ui_kids_menu_summary(void);
const char *ui_kids_shown_summary(void);
const char *ui_kids_lock_summary(void);
const char *ui_kids_buttons_summary(void);
const char *ui_kids_channels_summary(void);
const char *ui_kids_recordings_summary(void);
const char *ui_kids_games_summary(void);
const char *ui_kids_limit_summary(void);
const char *ui_kids_bedtime_summary(void);
const char *ui_kids_intro_summary(void);

#endif
