#ifndef FREETVBOX_UI_SNAKE_CHOMP_H
#define FREETVBOX_UI_SNAKE_CHOMP_H

#include <stdint.h>
#include "ui_snake_rules.h"

#define SNAKE_CHOMP_SEGMENTS 4

struct snake_meal {
  struct snake_cell cell;
  int gem;
  int kind;
};

struct snake_chomp {
  int running;
  int ms;
  int approach_ms;
  struct snake_meal meal;
};

struct snake_chomp_gem {
  int shown;
  float ahead;
  float size;
  float stretch;
};

struct snake_stretch {
  float along;
  float across;
};

void snake_chomp_start(struct snake_chomp *chomp, struct snake_meal meal, int approach_ms,
  int elapsed_ms);
int snake_chomp_age(struct snake_chomp *chomp, int elapsed_ms);
int snake_chomp_live(const struct snake_chomp *chomp);
float snake_chomp_open(const struct snake_chomp *chomp);
struct snake_chomp_gem snake_chomp_gem_pose(const struct snake_chomp *chomp);
struct snake_stretch snake_chomp_stretch(const struct snake_chomp *chomp, int index);
struct snake_cell snake_chomp_mouth(struct snake_cell head, enum snake_direction heading);
enum snake_direction snake_chomp_next_heading(const struct snake_game *game);
uint32_t snake_chomp_seed(int eats, int eater);

#endif
