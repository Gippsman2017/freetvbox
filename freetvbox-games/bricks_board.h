#ifndef FREETVBOX_BRICKS_BOARD_H
#define FREETVBOX_BRICKS_BOARD_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"
#include "ui_bricks_rules.h"

#define BRICKS_ART_WALLS 6

struct bricks_art_files {
  const uint8_t *walls[BRICKS_ART_WALLS];
  size_t wall_sizes[BRICKS_ART_WALLS];
  const uint8_t *sprites;
  size_t sprites_size;
  const char *cells;
};

int bricks_board_start(int width, int height, struct bricks_art_files *art);
void bricks_board_wait_for_art(void);
void bricks_board_restart(void);
void bricks_board_next_round(void);
void bricks_board_press(int direction, int sends_release);
void bricks_board_release(int direction);
void bricks_board_end_hold(void);
unsigned bricks_board_advance(int elapsed_ms);
void bricks_board_draw(const struct sprite_frame *frame, int elapsed_ms);
const struct bricks_game *bricks_board_game(void);
struct bricks_game *bricks_board_stage(void);
int bricks_board_has_art(void);
int bricks_board_art_wall(void);
void bricks_board_stop(void);

#endif
