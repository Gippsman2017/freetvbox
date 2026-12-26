#ifndef FREETVBOX_UI_DISK_SCREEN_H
#define FREETVBOX_UI_DISK_SCREEN_H

#include "lvgl.h"

void ui_disk_screen_create(lv_obj_t *screen, int height);
void ui_disk_screen_set_text(const char *title, const char *body);

#endif
