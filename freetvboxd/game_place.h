#ifndef FREETVBOX_GAME_PLACE_H
#define FREETVBOX_GAME_PLACE_H

#include "game_shared.h"

enum game_place { GAME_PLACE_UNKNOWN, GAME_PLACE_SAVED, GAME_PLACE_LOST };

void game_place_note(struct game_shared *shared, int failed);
enum game_place game_place_now(const struct game_shared *shared);
enum game_place game_place_after_close(const struct game_shared *shared, int was_paused);

#endif
