#ifndef FREETVBOX_BOARD_AUTOPILOT_H
#define FREETVBOX_BOARD_AUTOPILOT_H

#include "ui_bricks_rules.h"
#include "ui_snake_rules.h"

#define AUTOPILOT_NO_TURN (-1)

int snake_autopilot_turn(const struct snake_game *game);
int bricks_autopilot_direction(const struct bricks_game *game);

#endif
