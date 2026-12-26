#ifndef FREETVBOX_UI_KIDS_HEAD_H
#define FREETVBOX_UI_KIDS_HEAD_H

#include "ui_kids.h"
#include "ui_kids_intro_motion.h"

void ui_kids_head_create(lv_obj_t *layer);
void ui_kids_head_message(const struct ui_kids_state *state);
void ui_kids_head_message_hide(void);
void ui_kids_head_say(const char *text);
int ui_kids_head_said(void);
int ui_kids_head_message_showing(void);
void ui_kids_head_describe(struct ui_kids_ending_head *head);

#endif
