#ifndef FREETVBOX_RACER_TRAFFIC_H
#define FREETVBOX_RACER_TRAFFIC_H

#include "ui_racer_rules.h"

enum racer_hit_kind { RACER_HIT_NONE, RACER_HIT_CAR, RACER_HIT_HAZARD };

struct racer_hit {
  enum racer_hit_kind kind;
  int slot;
};

void racer_traffic_reset(void);
void racer_traffic_follow(const struct racer_game *game, int paints);
int racer_traffic_paint(int slot);
void racer_traffic_note(const struct racer_game *game, unsigned events);
struct racer_hit racer_traffic_hit(void);

#endif
