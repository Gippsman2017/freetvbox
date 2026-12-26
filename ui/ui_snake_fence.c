#include "ui_snake_fence.h"

#include <math.h>
#include <stdlib.h>

#define TOOTH_SHARE 1.6f
#define DASHES 2
#define DASH_SHARE 0.55f
#define SAMPLES 4
#define FULL_ALPHA 255
#define BOLT_POINTS 7
#define FLICKER_MS 60
#define FLICKER_END_MS 600
#define CHAR_END_MS 700
#define SOOT_POP_SPAN_MS 120
#define SOOT_FRAME_MS 60
#define SHAKE_ACROSS 0.05f
#define SHAKE_DOWN 0.035f
#define SHOCK_EVERY 3
#define FLAME_STEP_MS 40
#define FLAME_SPAN_MS 500
#define FLAME_FRAME_MS 90
#define FLAME_BURN_MS 300
#define FLAME_CHAR_AGE_MS 120
#define FLAME_ASH_AGE_MS 330
#define FLAME_ASH_SLUMP_MS 260
#define STONE_SQUASH_MS 90
#define STONE_PETRIFY_MS 60
#define STONE_PETRIFY_STEP_MS 30
#define STONE_PETRIFY_SPAN_MS 360
#define STONE_CRUMBLE_MS 560
#define STONE_CRUMBLE_STEP_MS 20
#define STONE_CRUMBLE_SPAN_MS 160
#define STONE_DUST_FRAME_MS 80
#define STONE_DEBRIS_MS 240
#define STONE_DUST_EVERY 3
#define STONE_CRACK_MS 560

static const struct snake_fence_style styles[SNAKE_FENCE_KINDS] = {
  {"electric", 0x7cc8ffU, 0x2c3440U, 70, 120, 8, 12, "fence-on", "fence-off", "zap"},
  {"fire", 0xff7a1aU, 0x3a2a24U, 90, 140, 10, 12, "fire-on", "fire-off", "burn"},
  {"stone", 0x9aa0a8U, 0x4a4e55U, 400, 200, 11, 11, "stone-on", "stone-off", "crunch"},
};

static const uint32_t skin_colours[] = {0, 0xdff4ffU, 0x4a3a32U, 0x8a8f96U, 0x6b6560U, 0};
static const uint32_t effect_colours[] = {0, 0x7cc8ffU, 0x4b5058U, 0xff8a1fU, 0xc8bca6U, 0x9aa0a8U};
static const float shock_sizes[SNAKE_KILL_SHOCK_FRAMES] = {0.9f, 1.8f, 1.5f};
static const float soot_sizes[SNAKE_KILL_SOOT_FRAMES] = {1.0f, 1.45f, 1.7f};
static const float flame_sizes[SNAKE_KILL_FLAME_FRAMES] = {1.15f, 1.3f, 1.35f, 1.4f};
static const float dust_sizes[SNAKE_KILL_DUST_FRAMES] = {1.15f, 1.5f, 1.95f};

static const float bolt[BOLT_POINTS][2] = {
  {0.62f, 0.0f}, {0.18f, 0.56f}, {0.46f, 0.56f}, {0.34f, 1.0f}, {0.84f, 0.4f}, {0.55f, 0.4f},
  {0.72f, 0.0f},
};

static int crosses_side(struct snake_cell one, struct snake_cell other, unsigned side);
static int inside_bolt(float x, float y);
static struct snake_kill_part electric_part(int ms, int index, int length);
static struct snake_kill_part fire_part(int ms, int index, int length);
static struct snake_kill_part stone_part(int ms, int index, int length);
static int spread(int index, int length, int step_ms, int span_ms);

enum snake_fence_kind snake_fence_kind(const struct snake_game *game) {
  return (enum snake_fence_kind)(game->fence.finished % SNAKE_FENCE_KINDS);
}

const struct snake_fence_style *snake_fence_style(enum snake_fence_kind kind) {
  return &styles[kind >= 0 && kind < SNAKE_FENCE_KINDS ? kind : SNAKE_FENCE_ELECTRIC];
}

int snake_fence_frame(enum snake_fence_kind kind, enum snake_fence_look look, int ms) {
  const struct snake_fence_style *style = snake_fence_style(kind);
  if (look == SNAKE_FENCE_LIVE) return ms / style->swap_ms % SNAKE_FENCE_LIVE_FRAMES;
  return ms / style->warning_swap_ms % SNAKE_FENCE_WARNING_FRAMES;
}

struct snake_kill_part snake_kill_part(enum snake_fence_kind kind, int ms, int index, int length) {
  if (ms >= SNAKE_KILL_MS) return (struct snake_kill_part){.skin = SNAKE_SKIN_GONE};
  if (kind == SNAKE_FENCE_FIRE) return fire_part(ms, index, length);
  if (kind == SNAKE_FENCE_STONE) return stone_part(ms, index, length);
  return electric_part(ms, index, length);
}

int snake_kill_crack_shown(enum snake_fence_kind kind, int ms) {
  return kind == SNAKE_FENCE_STONE && ms >= 0 && ms < STONE_CRACK_MS;
}

uint32_t snake_kill_skin_colour(enum snake_kill_skin skin) {
  return skin_colours[skin];
}

uint32_t snake_kill_effect_colour(enum snake_kill_effect effect) {
  return effect_colours[effect];
}

float snake_kill_effect_size(enum snake_kill_effect effect, int frame) {
  if (effect == SNAKE_EFFECT_SHOCK) return shock_sizes[frame % SNAKE_KILL_SHOCK_FRAMES];
  if (effect == SNAKE_EFFECT_SOOT) return soot_sizes[frame % SNAKE_KILL_SOOT_FRAMES];
  if (effect == SNAKE_EFFECT_FLAME) return flame_sizes[frame % SNAKE_KILL_FLAME_FRAMES];
  if (effect == SNAKE_EFFECT_DUST) return dust_sizes[frame % SNAKE_KILL_DUST_FRAMES];
  return 1.0f;
}

static struct snake_kill_part electric_part(int ms, int index, int length) {
  struct snake_kill_part part = {.skin = SNAKE_SKIN_NORMAL};
  if (ms < FLICKER_END_MS) {
    const int frame = ms / FLICKER_MS;
    part.skin = frame % 2 ? SNAKE_SKIN_XRAY : SNAKE_SKIN_NORMAL;
    part.shake_x = frame % 2 ? SHAKE_ACROSS : -SHAKE_ACROSS;
    part.shake_y = frame / 2 % 2 ? SHAKE_DOWN : -SHAKE_DOWN;
    if ((index + frame) % SHOCK_EVERY == 0) {
      part.effect = SNAKE_EFFECT_SHOCK;
      part.effect_frame = frame % SNAKE_KILL_SHOCK_FRAMES;
    }
    return part;
  }
  const int pop_at = CHAR_END_MS + spread(index, length, SOOT_POP_SPAN_MS, SOOT_POP_SPAN_MS);
  if (ms < pop_at) {
    part.skin = SNAKE_SKIN_CHARRED;
    return part;
  }
  part.skin = SNAKE_SKIN_GONE;
  const int age = ms - pop_at;
  if (index % 2 == 0 && age < SNAKE_KILL_SOOT_FRAMES * SOOT_FRAME_MS) {
    part.effect = SNAKE_EFFECT_SOOT;
    part.effect_frame = age / SOOT_FRAME_MS;
  }
  return part;
}

static struct snake_kill_part fire_part(int ms, int index, int length) {
  struct snake_kill_part part = {.skin = SNAKE_SKIN_NORMAL};
  const int age = ms - spread(index, length, FLAME_STEP_MS, FLAME_SPAN_MS);
  if (age < 0) return part;
  if (age < FLAME_BURN_MS) {
    part.effect = SNAKE_EFFECT_FLAME;
    part.effect_frame = age < FLAME_FRAME_MS ? 0
      : 1 + (age - FLAME_FRAME_MS) / FLAME_FRAME_MS % (SNAKE_KILL_FLAME_FRAMES - 1);
  }
  if (age < FLAME_CHAR_AGE_MS) return part;
  if (age < FLAME_ASH_AGE_MS) {
    part.skin = SNAKE_SKIN_CHARRED;
    return part;
  }
  part.skin = SNAKE_SKIN_ASH;
  part.ash_frame = age < FLAME_ASH_AGE_MS + FLAME_ASH_SLUMP_MS ? 0 : 1;
  return part;
}

static struct snake_kill_part stone_part(int ms, int index, int length) {
  struct snake_kill_part part = {.skin = SNAKE_SKIN_NORMAL};
  const int petrify_at = STONE_PETRIFY_MS + spread(index, length, STONE_PETRIFY_STEP_MS,
    STONE_PETRIFY_SPAN_MS);
  const int crumble_at = STONE_CRUMBLE_MS + spread(index, length, STONE_CRUMBLE_STEP_MS,
    STONE_CRUMBLE_SPAN_MS);
  if (index == 0 && ms < crumble_at) {
    part.squash = ms < STONE_SQUASH_MS ? (float)ms / STONE_SQUASH_MS : 1.0f;
  }
  if (ms < crumble_at) {
    if (ms >= petrify_at) part.skin = SNAKE_SKIN_STONE;
    if (index == 0 && ms < SNAKE_KILL_DUST_FRAMES * STONE_DUST_FRAME_MS) {
      part.effect = SNAKE_EFFECT_DUST;
      part.effect_frame = ms / STONE_DUST_FRAME_MS;
    }
    return part;
  }
  part.skin = SNAKE_SKIN_GONE;
  const int age = ms - crumble_at;
  if (age >= STONE_DEBRIS_MS) return part;
  if (index % STONE_DUST_EVERY == 0) {
    part.effect = SNAKE_EFFECT_DUST;
    part.effect_frame = age / STONE_DUST_FRAME_MS;
    return part;
  }
  part.effect = SNAKE_EFFECT_ROCKS;
  part.rocks_reach = (float)age / STONE_DEBRIS_MS;
  return part;
}

static int spread(int index, int length, int step_ms, int span_ms) {
  if (length < 2) return 0;
  const int step = span_ms / (length - 1) < step_ms ? span_ms / (length - 1) : step_ms;
  return index * step;
}

struct snake_fence_points snake_fence_zigzag(float length, float thickness, int phase) {
  struct snake_fence_points zigzag = {.count = 0};
  const int pairs = (int)lroundf(length / (2.0f * thickness * TOOTH_SHARE));
  const int halves = 2 * (pairs > 0 ? pairs : 1);
  const int most = halves < SNAKE_FENCE_MOST_POINTS - 1 ? halves : SNAKE_FENCE_MOST_POINTS - 1;
  for (int i = 0; i <= most; i++) {
    const int high = (i % 2 == 0) != (phase != 0);
    zigzag.points[i][0] = length * (float)i / (float)most;
    zigzag.points[i][1] = high ? 0.0f : thickness;
  }
  zigzag.count = most + 1;
  return zigzag;
}

struct snake_fence_points snake_fence_dashes(float length, float thickness, int phase) {
  struct snake_fence_points dashes = {.count = 0};
  const float period = length / DASHES;
  const float dash = period * DASH_SHARE;
  for (float along = phase ? -period / 2.0f : 0.0f; along < length; along += period) {
    const float from = fmaxf(along, 0.0f);
    const float to = fminf(along + dash, length);
    if (to <= from) continue;
    dashes.points[dashes.count][0] = from;
    dashes.points[dashes.count++][1] = thickness / 2.0f;
    dashes.points[dashes.count][0] = to;
    dashes.points[dashes.count++][1] = thickness / 2.0f;
  }
  return dashes;
}

struct snake_fence_points snake_fence_bar(float length, float thickness) {
  return (struct snake_fence_points){{{0.0f, thickness / 2.0f}, {length, thickness / 2.0f}}, 2};
}

int snake_fence_crossing(const struct snake_fence_body *snake, struct snake_cell cell,
  unsigned side) {
  for (int i = 0; i < snake->length; i++) {
    if (snake->cells[i].x != cell.x || snake->cells[i].y != cell.y) continue;
    if (i > 0 && crosses_side(cell, snake->cells[i - 1], side)) return 1;
    const struct snake_cell next = i + 1 < snake->length ? snake->cells[i + 1]
      : snake->tail_from;
    if (crosses_side(cell, next, side)) return 1;
  }
  return 0;
}

struct snake_cell snake_fence_cell(unsigned side, int index) {
  if (side == SNAKE_SIDE_TOP) return (struct snake_cell){(int8_t)index, 0};
  if (side == SNAKE_SIDE_BOTTOM) return (struct snake_cell){(int8_t)index, SNAKE_ROWS - 1};
  if (side == SNAKE_SIDE_LEFT) return (struct snake_cell){0, (int8_t)index};
  return (struct snake_cell){SNAKE_COLUMNS - 1, (int8_t)index};
}

int snake_fence_cells(unsigned side) {
  return side & SNAKE_SIDES_UPRIGHT ? SNAKE_COLUMNS : SNAKE_ROWS;
}

void snake_fence_bolt_glyph(uint32_t *pixels, int width, int height, uint32_t colour) {
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      int hits = 0;
      for (int sample = 0; sample < SAMPLES * SAMPLES; sample++) {
        const float px = ((float)x + ((float)(sample % SAMPLES) + 0.5f) / SAMPLES) / (float)width;
        const float py = ((float)y + ((float)(sample / SAMPLES) + 0.5f) / SAMPLES) / (float)height;
        hits += inside_bolt(px, py);
      }
      const int alpha = hits * FULL_ALPHA / (SAMPLES * SAMPLES);
      pixels[y * width + x] = alpha ? (uint32_t)alpha << 24 | (colour & 0xffffffU) : 0;
    }
  }
}

static int crosses_side(struct snake_cell one, struct snake_cell other, unsigned side) {
  const int across = abs(one.x - other.x) == SNAKE_COLUMNS - 1 && one.y == other.y;
  const int upright = abs(one.y - other.y) == SNAKE_ROWS - 1 && one.x == other.x;
  if (side & SNAKE_SIDES_ACROSS) return across;
  return upright;
}

static int inside_bolt(float x, float y) {
  int inside = 0;
  for (int i = 0, j = BOLT_POINTS - 1; i < BOLT_POINTS; j = i++) {
    const float *a = bolt[i];
    const float *b = bolt[j];
    if ((a[1] > y) != (b[1] > y) && x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]) {
      inside = !inside;
    }
  }
  return inside;
}
