#ifndef FREETVBOX_TENNIS_BOARD_H
#define FREETVBOX_TENNIS_BOARD_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"
#include "ui_tennis_look.h"

struct tennis_art_files {
  const uint8_t *court;
  size_t court_size;
  const uint8_t *stand;
  size_t stand_size;
};

int tennis_board_start(int width, int height, const char *art_directory);
void tennis_board_wait_for_art(void);
void tennis_board_restart(void);
void tennis_board_next_match(void);
void tennis_board_move(int direction, int sends_release);
void tennis_board_release(int direction);
void tennis_board_let_go(void);
unsigned tennis_board_swing(void);
unsigned tennis_board_advance(int elapsed_ms);
void tennis_board_draw(const struct sprite_frame *frame, int elapsed_ms);
const struct tennis_board_state *tennis_board_state(void);
struct tennis_game *tennis_board_stage(void);
int tennis_board_has_art(void);
void tennis_board_stop(void);

#endif
