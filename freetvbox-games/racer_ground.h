#ifndef FREETVBOX_RACER_GROUND_H
#define FREETVBOX_RACER_GROUND_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"
#include "ui_racer_rules.h"

#define RACER_GROUND_SLOTS 3
#define RACER_GROUND_PHASES 16
#define RACER_GROUND_PERIOD_METRES 8.0f

struct racer_ground_view {
  int width;
  int height;
  float horizon;
  float road_half;
};

struct racer_ground_key {
  int land;
  int light;
};

struct racer_ground_row {
  const uint32_t *pixels;
  int length;
};

struct racer_ground_span {
  int from;
  int to;
  int origin;
};

int racer_ground_start(const struct racer_ground_view *view);
int racer_ground_load_tile(int land, const uint8_t *bytes, size_t size);
void racer_ground_want(const struct racer_ground_key *keys, int count);
int racer_ground_build_next(void);
int racer_ground_pending(void);
void racer_ground_lock(void);
void racer_ground_unlock(void);
int racer_ground_row(struct racer_ground_key key, float travelled, int row,
  struct racer_ground_row *out);
void racer_ground_put(const struct racer_ground_row *row, uint32_t *line,
  struct racer_ground_span span);
uint32_t racer_ground_mean(struct racer_ground_key key);
size_t racer_ground_bytes(void);
void racer_ground_stop(void);

#endif
