#ifndef FREETVBOX_UI_SNAKE_FENCE_H
#define FREETVBOX_UI_SNAKE_FENCE_H

#include <stdint.h>
#include "ui_snake_rules.h"

#ifndef SNAKE_FENCE_OUTSIDE
#define SNAKE_FENCE_OUTSIDE 1
#endif

#define SNAKE_FENCE_BAND_SHARE 0.125f
#define SNAKE_FENCE_LIVE_FRAMES 4
#define SNAKE_FENCE_WARNING_FRAMES 2
#define SNAKE_FENCE_LINE_SHARE 0.4f
#define SNAKE_FENCE_MOST_POINTS 64
#define SNAKE_KILL_MS SNAKE_RESPAWN_MS
#define SNAKE_KILL_SHOCK_FRAMES 3
#define SNAKE_KILL_SOOT_FRAMES 3
#define SNAKE_KILL_FLAME_FRAMES 4
#define SNAKE_KILL_ASH_FRAMES 2
#define SNAKE_KILL_DUST_FRAMES 3
#define SNAKE_KILL_ROCKS 4

struct snake_fence_body {
  const struct snake_cell *cells;
  int length;
  struct snake_cell tail_from;
};

enum snake_fence_kind {
  SNAKE_FENCE_ELECTRIC,
  SNAKE_FENCE_FIRE,
  SNAKE_FENCE_STONE,
  SNAKE_FENCE_KINDS,
};

struct snake_fence_style {
  const char *name;
  uint32_t colour;
  uint32_t dark_colour;
  int swap_ms;
  int warning_swap_ms;
  int band_px;
  int post_px;
  const char *on_sound;
  const char *off_sound;
  const char *kill_sound;
};

enum snake_kill_skin {
  SNAKE_SKIN_NORMAL,
  SNAKE_SKIN_XRAY,
  SNAKE_SKIN_CHARRED,
  SNAKE_SKIN_STONE,
  SNAKE_SKIN_ASH,
  SNAKE_SKIN_GONE,
};

enum snake_kill_effect {
  SNAKE_EFFECT_NONE,
  SNAKE_EFFECT_SHOCK,
  SNAKE_EFFECT_SOOT,
  SNAKE_EFFECT_FLAME,
  SNAKE_EFFECT_DUST,
  SNAKE_EFFECT_ROCKS,
};

struct snake_kill_part {
  enum snake_kill_skin skin;
  int ash_frame;
  enum snake_kill_effect effect;
  int effect_frame;
  float rocks_reach;
  float shake_x;
  float shake_y;
  float squash;
};

struct snake_fence_points {
  float points[SNAKE_FENCE_MOST_POINTS][2];
  int count;
};

enum snake_fence_kind snake_fence_kind(const struct snake_game *game);
const struct snake_fence_style *snake_fence_style(enum snake_fence_kind kind);
int snake_fence_frame(enum snake_fence_kind kind, enum snake_fence_look look, int ms);
struct snake_kill_part snake_kill_part(enum snake_fence_kind kind, int ms, int index, int length);
int snake_kill_crack_shown(enum snake_fence_kind kind, int ms);
uint32_t snake_kill_skin_colour(enum snake_kill_skin skin);
uint32_t snake_kill_effect_colour(enum snake_kill_effect effect);
float snake_kill_effect_size(enum snake_kill_effect effect, int frame);
struct snake_fence_points snake_fence_zigzag(float length, float thickness, int phase);
struct snake_fence_points snake_fence_dashes(float length, float thickness, int phase);
struct snake_fence_points snake_fence_bar(float length, float thickness);
int snake_fence_crossing(const struct snake_fence_body *snake, struct snake_cell cell,
  unsigned side);
struct snake_cell snake_fence_cell(unsigned side, int index);
int snake_fence_cells(unsigned side);
void snake_fence_bolt_glyph(uint32_t *pixels, int width, int height, uint32_t colour);

#endif
