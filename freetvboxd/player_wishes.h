#ifndef FREETVBOX_PLAYER_WISHES_H
#define FREETVBOX_PLAYER_WISHES_H

enum player_place_wish {
  PLAYER_PLACE_KEPT,
  PLAYER_PLACE_BY,
  PLAYER_PLACE_TO,
};

struct player_moves {
  int speed_wanted;
  int speed;
  int speed_after_place;
  enum player_place_wish place;
  int place_ms;
};

struct player_wishes {
  int paused;
  int pause_waits;
  int speed;
  struct player_moves moves;
};

void player_wishes_reset(struct player_wishes *wishes);
void player_wishes_pause(struct player_wishes *wishes, int paused);
void player_wishes_speed(struct player_wishes *wishes, int speed);
void player_wishes_skip(struct player_wishes *wishes, int by_ms);
void player_wishes_seek(struct player_wishes *wishes, int to_ms);
void player_wishes_reopen(struct player_wishes *wishes);
int player_wishes_move_waits(const struct player_wishes *wishes);
int player_wishes_wait(const struct player_wishes *wishes);
struct player_moves player_wishes_take_moves(struct player_wishes *wishes);
struct player_moves player_wishes_take_step(struct player_wishes *wishes, int seek_arrives);
int player_wishes_step_ready(const struct player_wishes *wishes, int seek_arrives);
int player_wishes_take_pause(struct player_wishes *wishes);
void player_wishes_settle(struct player_wishes *wishes, int paused, int speed);

#endif
