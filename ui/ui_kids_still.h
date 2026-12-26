#ifndef FREETVBOX_UI_KIDS_STILL_H
#define FREETVBOX_UI_KIDS_STILL_H

#include "ui_internal.h"

enum ui_kids_still_words { UI_KIDS_STILL_OPENS, UI_KIDS_STILL_SILENT, UI_KIDS_STILL_NOTHING };

void ui_kids_still_create(lv_obj_t *panel);
int ui_kids_still_take(lv_obj_t *screen, int tint_percent);
void ui_kids_still_say(enum ui_kids_still_words words);
void ui_kids_still_forget(void);
int ui_kids_still_held(void);

#endif
