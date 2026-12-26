#ifndef FREETVBOX_UI_SNAKE_GEMS_H
#define FREETVBOX_UI_SNAKE_GEMS_H

#include <stdint.h>
#include "ui_snake_rules.h"

#define SNAKE_GEM_COLOURS 6
#define SNAKE_GEM_SHARDS 4
#define SNAKE_GEM_PIECES 16
#define SNAKE_GEM_RING_PX 3
#define SNAKE_GEM_RING_COLOUR 0x0b1117
#define SNAKE_GEM_SALT 0x2545f491u
#define SNAKE_EFFECT_FADE_MS 80

struct snake_gems {
  struct snake_cell food;
  enum snake_food food_kind;
  int food_gem;
  struct snake_cell pellets[SNAKE_BONUS_MOST];
  int pellet_gems[SNAKE_BONUS_MOST];
  int pellet_count;
  int next;
};

struct snake_gem_piece {
  float x;
  float y;
  float across;
  float down;
  int size;
  int age_ms;
  int live;
  int gem;
  int shard;
  float spin;
  int life_ms;
};

struct snake_gem_burst {
  uint32_t random;
  int next_piece;
  struct snake_gem_piece pieces[SNAKE_GEM_PIECES];
};

struct snake_gem_pose {
  int x;
  int y;
  int size;
  float opacity;
  float turn;
};

struct snake_gem_launch {
  int x;
  int y;
  int width;
  int inset;
  float px;
  int gem;
};

extern const uint32_t snake_gem_colours[SNAKE_GEM_COLOURS];
extern const char *const snake_gem_names[SNAKE_GEM_COLOURS];

void snake_gems_start(struct snake_gems *gems, const struct snake_game *game);
void snake_gems_follow(struct snake_gems *gems, const struct snake_game *game, int food_eaten);
int snake_gems_pellet(const struct snake_gems *gems, struct snake_cell cell);
void snake_gem_burst_start(struct snake_gem_burst *burst);
void snake_gem_burst_launch(struct snake_gem_burst *burst, struct snake_gem_launch launch);
void snake_gem_burst_scatter(struct snake_gem_burst *burst, struct snake_gem_launch launch,
  uint32_t seed);
void snake_gem_burst_age(struct snake_gem_burst *burst, int elapsed_ms);
float snake_effect_shown(int age_ms, int life_ms);
struct snake_gem_pose snake_gem_piece_pose(const struct snake_gem_piece *piece);

#endif
