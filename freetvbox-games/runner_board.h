#ifndef FREETVBOX_RUNNER_BOARD_H
#define FREETVBOX_RUNNER_BOARD_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"
#include "ui_runner_rules.h"

struct runner_art_files {
  const uint8_t *field;
  size_t field_size;
  const uint8_t *sprites;
  size_t sprites_size;
  const char *cells;
};

int runner_board_start(int width, int height, const struct runner_art_files *art);
void runner_board_restart(uint32_t seed, int best_metres);
void runner_board_jump_to(int metres);
unsigned runner_board_press(void);
unsigned runner_board_advance(int elapsed_ms);
void runner_board_draw(const struct sprite_frame *frame, int elapsed_ms);
const struct runner_game *runner_board_game(void);
struct runner_game *runner_board_stage(void);
int runner_board_has_art(void);
void runner_board_stop(void);

#endif
