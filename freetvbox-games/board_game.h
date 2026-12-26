#ifndef FREETVBOX_BOARD_GAME_H
#define FREETVBOX_BOARD_GAME_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"

struct board_start {
  int width;
  int height;
  uint32_t hints_seen;
  const char *art_directory;
};

struct board_game {
  const char *name;
  const char *scene;
  size_t state_size;
  int (*start)(const struct board_start *start);
  void (*restart)(uint32_t seed, int best);
  unsigned (*key)(uint32_t key);
  void (*pause)(void);
  unsigned (*advance)(int elapsed_ms);
  void (*draw)(const struct sprite_frame *frame, int elapsed_ms);
  const void *(*state)(void);
  int (*has_art)(void);
  void (*stop)(void);
  void (*next_stage)(void);
};

const struct board_game *board_game_named(const char *name);

#endif
