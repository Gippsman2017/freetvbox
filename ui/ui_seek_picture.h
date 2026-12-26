#ifndef FREETVBOX_UI_SEEK_PICTURE_H
#define FREETVBOX_UI_SEEK_PICTURE_H

#include "lvgl.h"

struct ui_seek_moment {
  int position;
  int length;
  int speed;
  int bar_left;
  int bar_width;
  int bottom;
  char time[16];
};

void ui_seek_picture_create(lv_obj_t *screen);
void ui_seek_picture_show(const struct ui_seek_moment *moment);
void ui_seek_picture_hide(void);
int ui_seek_picture_showing(void);

#endif
