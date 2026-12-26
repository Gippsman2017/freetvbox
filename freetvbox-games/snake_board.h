#ifndef FREETVBOX_SNAKE_BOARD_H
#define FREETVBOX_SNAKE_BOARD_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"
#include "ui_snake_rules.h"

#define SNAKE_ART_BOARDS 6

struct snake_art_files {
  const uint8_t *boards[SNAKE_ART_BOARDS];
  size_t board_sizes[SNAKE_ART_BOARDS];
  const uint8_t *sprites;
  size_t sprites_size;
  const char *cells;
};

int snake_board_start(int width, int height, struct snake_art_files *art);
void snake_board_wait_for_art(void);
void snake_board_restart(uint32_t seed);
int snake_board_turn(enum snake_direction direction);
void snake_board_skip_burst(void);
unsigned snake_board_advance(int elapsed_ms);
void snake_board_draw(const struct sprite_frame *frame, int elapsed_ms);
const struct snake_game *snake_board_game(void);
struct snake_game *snake_board_stage(void);
int snake_board_has_art(void);
int snake_board_art_board(void);
void snake_board_stop(void);

#endif
