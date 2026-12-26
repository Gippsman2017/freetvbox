#ifndef FREETVBOX_RACER_BOARD_H
#define FREETVBOX_RACER_BOARD_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"
#include "ui_racer_rules.h"

struct racer_art_files {
  const uint8_t *skies[RACER_LANDS];
  size_t sky_sizes[RACER_LANDS];
  const uint8_t *road;
  size_t road_size;
  const uint8_t *grounds[RACER_LANDS];
  size_t ground_sizes[RACER_LANDS];
  const uint8_t *props[RACER_LANDS];
  size_t props_sizes[RACER_LANDS];
  const char *cells[RACER_LANDS];
  const uint8_t *objects;
  size_t objects_size;
  const char *object_cells;
  const uint8_t *effects;
  size_t effects_size;
  const char *effect_cells;
  const uint8_t *damage;
  size_t damage_size;
  const char *damage_cells;
};

int racer_board_start(int width, int height, struct racer_art_files *art);
void racer_board_wait_for_art(void);
void racer_board_settle_ground(void);
void racer_board_restart(uint32_t seed);
void racer_board_hints_seen(int shift);
void racer_board_steer(int delta);
void racer_board_press_shift(int key, int sends_release);
void racer_board_release_shift(int key);
void racer_board_pause(void);
unsigned racer_board_advance(int elapsed_ms);
void racer_board_draw(const struct sprite_frame *frame, int elapsed_ms);
const struct racer_game *racer_board_game(void);
struct racer_game *racer_board_stage(void);
int racer_board_has_art(void);
void racer_board_stop(void);

#endif
