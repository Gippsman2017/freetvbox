#define _GNU_SOURCE
#include <poll.h>
#include "player_connection.h"

#define OPENINGS_OF_A_LOOP 20
#define LOOP_WINDOW_MS 10000

#ifdef POLLRDHUP
#define LEFT_EVENTS (POLLRDHUP | POLLHUP | POLLERR)
#else
#define LEFT_EVENTS (POLLHUP | POLLERR)
#endif

int player_connection_left(int client) {
  struct pollfd seen = {client, LEFT_EVENTS, 0};
  return poll(&seen, 1, 0) > 0 && seen.revents & LEFT_EVENTS;
}

int player_openings_loop(struct player_openings *openings, int64_t now_ms) {
  if (!openings->count || now_ms - openings->began_ms > LOOP_WINDOW_MS) {
    *openings = (struct player_openings){0, now_ms};
  }
  return ++openings->count > OPENINGS_OF_A_LOOP;
}
