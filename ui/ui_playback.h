#ifndef FREETVBOX_UI_PLAYBACK_H
#define FREETVBOX_UI_PLAYBACK_H

#include "ui_internal.h"

#define UI_SKIP_ROWS 2
#define UI_LIVE_PAUSE_CHOICES 3

int ui_skip_back_seconds(void);
int ui_skip_forward_seconds(void);
const char *ui_skip_help(void);

void ui_skip_length_create(lv_obj_t *page);
void ui_skip_length_refresh(int focused_row);
void ui_skip_length_step(int row);
const char *ui_skip_length_summary(void);

void ui_live_pause_create(lv_obj_t *page);
void ui_live_pause_refresh(int focused_row);
void ui_live_pause_choose(int row);
int ui_live_pause_row(void);
const char *ui_live_pause_summary(void);

#endif
