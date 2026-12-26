#ifndef FREETVBOX_UI_KIDS_ART_H
#define FREETVBOX_UI_KIDS_ART_H

#include "ui_internal.h"

enum ui_kids_icon {
  UI_KIDS_ICON_TV,
  UI_KIDS_ICON_RECORDING,
  UI_KIDS_ICON_GAME,
  UI_KIDS_ICON_CLOCK,
  UI_KIDS_ICON_MOON,
  UI_KIDS_ICON_TICK,
};

enum ui_kids_font {
  UI_KIDS_FONT_HEADING,
  UI_KIDS_FONT_COUNT_DOWN,
  UI_KIDS_FONT_HEAD,
  UI_KIDS_FONT_MESSAGE,
  UI_KIDS_FONT_CARD,
  UI_KIDS_FONT_CARD_30,
  UI_KIDS_FONT_CARD_27,
  UI_KIDS_FONT_CARD_24,
  UI_KIDS_FONT_WARNING,
  UI_KIDS_FONT_LINE,
  UI_KIDS_FONT_SMALL,
  UI_KIDS_FONTS,
};

lv_obj_t *ui_kids_icon_create(lv_obj_t *parent, enum ui_kids_icon icon, int size,
  uint32_t colour);
lv_obj_t *ui_kids_ring_create(lv_obj_t *parent, int size);
void ui_kids_ring_set(lv_obj_t *ring, int share_per_mille);
const lv_font_t *ui_kids_font(enum ui_kids_font font);
void ui_kids_round_corners(uint32_t *pixels, int width, int height, int radius);
uint32_t *ui_kids_night_sky(int width, int height);

#endif
