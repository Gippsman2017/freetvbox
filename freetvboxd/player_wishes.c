#include "player_wishes.h"

static void want_speed(struct player_wishes *wishes, int speed, int after_place);
static void move_ends_pause(struct player_wishes *wishes);

void player_wishes_reset(struct player_wishes *wishes) {
  *wishes = (struct player_wishes){.speed = 1};
}

void player_wishes_pause(struct player_wishes *wishes, int paused) {
  if (paused && wishes->speed != 1) want_speed(wishes, 1, wishes->moves.speed_after_place);
  wishes->paused = paused;
  wishes->pause_waits = 1;
}

void player_wishes_speed(struct player_wishes *wishes, int speed) {
  want_speed(wishes, speed, 1);
  move_ends_pause(wishes);
}

void player_wishes_skip(struct player_wishes *wishes, int by_ms) {
  struct player_moves *moves = &wishes->moves;
  if (moves->place == PLAYER_PLACE_KEPT) moves->place = PLAYER_PLACE_BY;
  moves->place_ms += by_ms;
  if (moves->place == PLAYER_PLACE_TO && moves->place_ms < 0) moves->place_ms = 0;
  moves->speed_after_place = 0;
  move_ends_pause(wishes);
}

void player_wishes_seek(struct player_wishes *wishes, int to_ms) {
  wishes->moves.place = PLAYER_PLACE_TO;
  wishes->moves.place_ms = to_ms;
  wishes->moves.speed_after_place = 0;
  move_ends_pause(wishes);
}

void player_wishes_reopen(struct player_wishes *wishes) {
  move_ends_pause(wishes);
}

int player_wishes_move_waits(const struct player_wishes *wishes) {
  return wishes->moves.speed_wanted || wishes->moves.place != PLAYER_PLACE_KEPT;
}

int player_wishes_wait(const struct player_wishes *wishes) {
  return wishes->pause_waits || player_wishes_move_waits(wishes);
}

struct player_moves player_wishes_take_moves(struct player_wishes *wishes) {
  const struct player_moves taken = wishes->moves;
  wishes->moves = (struct player_moves){0};
  return taken;
}

struct player_moves player_wishes_take_step(struct player_wishes *wishes, int seek_arrives) {
  const struct player_moves waiting = wishes->moves;
  if (!player_wishes_step_ready(wishes, seek_arrives)) return (struct player_moves){0};
  if (!waiting.speed_after_place || waiting.place == PLAYER_PLACE_KEPT) {
    return player_wishes_take_moves(wishes);
  }
  wishes->moves.place = PLAYER_PLACE_KEPT;
  wishes->moves.place_ms = 0;
  return (struct player_moves){.place = waiting.place, .place_ms = waiting.place_ms};
}

int player_wishes_step_ready(const struct player_wishes *wishes, int seek_arrives) {
  if (!seek_arrives) return player_wishes_wait(wishes);
  const struct player_moves *moves = &wishes->moves;
  const int speed_first = moves->speed_wanted && !moves->speed_after_place;
  return moves->place != PLAYER_PLACE_KEPT && !speed_first;
}

int player_wishes_take_pause(struct player_wishes *wishes) {
  if (!wishes->pause_waits || player_wishes_move_waits(wishes)) return 0;
  wishes->pause_waits = 0;
  return 1;
}

void player_wishes_settle(struct player_wishes *wishes, int paused, int speed) {
  if (player_wishes_wait(wishes)) return;
  wishes->paused = paused;
  wishes->speed = speed;
}

static void want_speed(struct player_wishes *wishes, int speed, int after_place) {
  wishes->speed = speed;
  wishes->moves.speed_wanted = 1;
  wishes->moves.speed = speed;
  wishes->moves.speed_after_place = after_place;
}

static void move_ends_pause(struct player_wishes *wishes) {
  if (!wishes->paused) return;
  wishes->paused = 0;
  wishes->pause_waits = 0;
}
