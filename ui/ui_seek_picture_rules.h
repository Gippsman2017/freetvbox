#ifndef FREETVBOX_UI_SEEK_PICTURE_RULES_H
#define FREETVBOX_UI_SEEK_PICTURE_RULES_H

#include "ui.h"

enum ui_seek_view {
  UI_SEEK_VIEW_HIDDEN,
  UI_SEEK_VIEW_BOX,
  UI_SEEK_VIEW_PICTURE,
};

int ui_seek_steady_position(int held, int position, int speed);
int ui_seek_ahead_position(int position, int speed, int step);
int ui_seek_place(int position, int length, int width);
int ui_seek_picture_x(int centre, int width, int margin, int screen_width);
enum ui_seek_view ui_seek_view_after(enum ui_seek_view shown, enum ui_seek_picture_state state,
  int waited_ms);

#endif
