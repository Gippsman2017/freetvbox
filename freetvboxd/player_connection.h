#ifndef FREETVBOX_PLAYER_CONNECTION_H
#define FREETVBOX_PLAYER_CONNECTION_H

#include <stdint.h>

struct player_openings {
  int count;
  int64_t began_ms;
};

int player_connection_left(int client);
int player_openings_loop(struct player_openings *openings, int64_t now_ms);

#endif
