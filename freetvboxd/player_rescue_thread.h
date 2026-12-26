#ifndef FREETVBOX_PLAYER_RESCUE_THREAD_H
#define FREETVBOX_PLAYER_RESCUE_THREAD_H

#include <stddef.h>
#include "player_rescue.h"

struct player_rescue_view {
  enum player_rescue_plan plan;
  struct player_rescue_recordings recordings;
  int recent_restarts;
  int clock_known;
};

void player_rescue_start(const char *restarts_path);
void player_rescue_copy(struct player_rescue_view *view);
void player_rescue_ask_restart(void);
void player_rescue_restart_now(void);

#endif
