#ifndef FREETVBOX_GAME_TIMES_H
#define FREETVBOX_GAME_TIMES_H

#include <stdint.h>

int64_t game_added_time(const char *game_path);
int64_t game_last_played_time(const char *game_path, const char *saves);

#endif
