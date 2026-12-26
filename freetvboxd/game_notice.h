#ifndef FREETVBOX_GAME_NOTICE_H
#define FREETVBOX_GAME_NOTICE_H

#include <stdint.h>
#include "ui.h"

void game_notice_take(const struct ui_board_place *notice, const struct ui_board_place *area,
  const uint32_t *pixels);
void game_notice_forget(void);
const uint32_t *game_notice_pixels(struct ui_board_place *place, unsigned *version);
int game_notice_corner_inset(int row, int height, int corner);
void game_notice_paint(uint8_t *layer, uint32_t pitch, int layer_width, int layer_height,
  int corner);

#endif
