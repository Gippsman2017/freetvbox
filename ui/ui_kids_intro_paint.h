#ifndef FREETVBOX_UI_KIDS_INTRO_PAINT_H
#define FREETVBOX_UI_KIDS_INTRO_PAINT_H

#include <stdint.h>

struct ui_kids_area {
  int left;
  int top;
  int right;
  int bottom;
};

struct ui_kids_canvas {
  uint32_t *pixels;
  int row_pixels;
  int left;
  int top;
  struct ui_kids_area clip;
};

struct ui_kids_box {
  float x;
  float y;
  float width;
  float height;
  float corner;
  float degrees;
  uint32_t colour;
};

struct ui_kids_mask {
  const uint8_t *shades;
  int row_bytes;
  int width;
  int height;
};

struct ui_kids_photo {
  const uint32_t *pixels;
  int width;
  int height;
};

struct ui_kids_area ui_kids_area_of(const struct ui_kids_box *box);
struct ui_kids_area ui_kids_area_shared(struct ui_kids_area a, struct ui_kids_area b);
int ui_kids_area_empty(struct ui_kids_area area);

void ui_kids_paint_ground(const struct ui_kids_canvas *canvas, uint32_t colour);
void ui_kids_paint_box(const struct ui_kids_canvas *canvas, const struct ui_kids_box *box);
void ui_kids_paint_mask(const struct ui_kids_canvas *canvas, const struct ui_kids_mask *mask,
  int left, int top, uint32_t colour);
void ui_kids_paint_piece(const struct ui_kids_canvas *canvas, const struct ui_kids_photo *photo,
  struct ui_kids_area piece, int shift, int corner);
void ui_kids_paint_zoomed(const struct ui_kids_canvas *canvas, const struct ui_kids_photo *photo,
  const struct ui_kids_box *disc, float scale);

#endif
