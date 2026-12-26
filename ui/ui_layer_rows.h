#ifndef FREETVBOX_UI_LAYER_ROWS_H
#define FREETVBOX_UI_LAYER_ROWS_H

#include "lvgl.h"

struct ui_layer {
  uint8_t *memory;
  uint32_t pitch;
};

void ui_layer_copy_rows(const struct ui_layer *layer, const lv_area_t *area, const uint8_t *pixels,
  size_t row_bytes, const lv_area_t *skipped);

#endif
