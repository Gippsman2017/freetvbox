#ifndef FREETVBOX_PLAYER_STOPPED_MESSAGE_H
#define FREETVBOX_PLAYER_STOPPED_MESSAGE_H

#include <stddef.h>
#include <stdint.h>
#include "player_rescue_thread.h"
#include "ui.h"

#define PLAYER_STOPPED_COUNT_SECONDS 10
#define PLAYER_STOPPED_SOON (-1)

struct player_stopped_state {
  enum player_rescue_plan plan;
  int put_away;
  int restarting;
  int counting;
  int64_t counting_since_ms;
};

struct player_stopped_facts {
  enum player_rescue_plan plan;
  int64_t now_ms;
  int standing_by;
  int can_show;
  int game_open;
  int plays;
};

struct player_stopped_step {
  int show;
  int leave_player;
  int restart;
  int seconds_left;
};

struct player_stopped_words {
  struct player_rescue_view view;
  int64_t now;
  int clock_24_hour;
  int child;
  int restarting;
  int seconds_left;
};

struct player_stopped_step player_stopped_step(struct player_stopped_state *state,
  const struct player_stopped_facts *facts);
void player_stopped_describe(const struct player_stopped_words *words, struct ui_notice *notice);
void player_stopped_describe_json(const struct player_stopped_words *words, char *out,
  size_t size);

#endif
