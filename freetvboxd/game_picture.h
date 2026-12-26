#ifndef FREETVBOX_GAME_PICTURE_H
#define FREETVBOX_GAME_PICTURE_H

#include <stdint.h>
#include "game_screen.h"
#include "game_session.h"

struct game_picture_target {
  uint32_t layer;
  int width;
  int height;
};

int game_picture_show(const struct game_picture_target *target, const struct game_frame *frame,
  const struct game_rect *shown, int with_backdrop);
void game_picture_release(void);
int game_picture_show_notice(uint32_t layer, const struct ui_board_place *place,
  const uint32_t *pixels, unsigned version, int corner);
void game_picture_drop_notice(void);
void game_picture_repaint_edges(void);

#endif
