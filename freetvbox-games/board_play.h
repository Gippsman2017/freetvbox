#ifndef FREETVBOX_BOARD_PLAY_H
#define FREETVBOX_BOARD_PLAY_H

#include <signal.h>
#include "game_shared.h"

int board_play(const char *name, const char *art_directory, struct game_shared *shared,
  volatile sig_atomic_t *stop);

#endif
