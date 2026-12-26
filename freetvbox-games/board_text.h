#ifndef FREETVBOX_BOARD_TEXT_H
#define FREETVBOX_BOARD_TEXT_H

#include <stdint.h>
#include "sprite_core.h"

enum board_font { BOARD_FONT_SEMIBOLD, BOARD_FONT_MEDIUM, BOARD_FONTS };

struct board_ink {
  int middle;
  int shift;
};

int board_text_make(struct sprite_image *image, const char *text, int pixel_size,
  uint32_t colour);
int board_text_make_in(struct sprite_image *image, const char *text, enum board_font face,
  int pixel_size, uint32_t colour);
int board_text_make_spaced(struct sprite_image *image, const char *text, enum board_font face,
  int pixel_size, uint32_t colour, int spacing);
int board_text_ink(enum board_font face, int pixel_size, int code_point, struct board_ink *ink);
float board_text_digit_middle(enum board_font face, int pixel_size);

#endif
