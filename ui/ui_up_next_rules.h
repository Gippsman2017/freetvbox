#ifndef FREETVBOX_UI_UP_NEXT_RULES_H
#define FREETVBOX_UI_UP_NEXT_RULES_H

#include "ui.h"

#define UP_NEXT_COUNTDOWN_SECONDS 10
#define UP_NEXT_END_SECONDS 3
#define UP_NEXT_REARM_SECONDS 15
#define UP_NEXT_SHORTEST_SECONDS 60
#define UP_NEXT_CHAIN_LIMIT 3
#define UP_NEXT_WAIT_SECONDS 60

void ui_episode_numbers(const char *text, int *season, int *episode);
int ui_up_next_pick(const struct ui_recording *recordings, int count, int current,
  int include_watched);
int ui_up_next_first(const struct ui_recording *recordings, int count, int sample,
  int include_watched);
int ui_up_next_at_end(int position_seconds, int length_seconds);
int ui_up_next_ended_near(int position_seconds, int length_seconds);
int ui_up_next_rearmed(int position_seconds, int length_seconds);
int ui_up_next_counts_down(int automatic, int locked, int played_in_row);

#endif
