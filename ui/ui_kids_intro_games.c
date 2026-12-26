#include <math.h>
#include "ui_kids_intro_scene.h"

#define TOWER_FLOOR 470.0f
#define TOWER_TIPS 2.0f
#define TOWER_WORDS 2.82f
#define TOWER_LAST_SIZE 0.76f
#define FROG_HEADS (ROW_FLOOR - CHIP_HEIGHT)
#define FROG_SIZE 0.74f
#define FROG_WORDS 2.66f
#define FROG_HOME 2.12f
#define FROG_TURNS 0.8f
#define FROG_SPEED 1750.0f
#define FROG_SLIDE 96.0f
#define FROG_RUN_HOPS 6
#define FROG_BACK_HOPS 6

struct block {
  float x;
  float y;
  float degrees;
  float squash;
};

struct hop {
  float at;
  float x;
  float y;
  float lift;
  float spin;
};

static const float tower_lands[UI_KIDS_INTRO_CHIPS] = {0.3f, 0.56f, 0.82f, 1.2f};
static const float tower_sizes[UI_KIDS_INTRO_CHIPS] = {1, 1, 1, TOWER_LAST_SIZE};
static const float tower_hits[UI_KIDS_INTRO_CHIPS] = {2.24f, 2.33f, 2.42f, 2.52f};
static const float tower_turns[UI_KIDS_INTRO_CHIPS] = {0, 180, 180, 360};
static const float frog_leaps[3] = {1.42f, 1.64f, 1.86f};
static const float frog_stops[3] = {0.9f, 0.81f, 0.72f};
static const struct hop frog_run[FROG_RUN_HOPS] = {
  {0.04f, -70, ROW_FLOOR, 74, 0}, {0.165f, 215, ROW_FLOOR, 74, 0},
  {0.29f, 500, ROW_FLOOR, 74, 0}, {0.415f, 785, ROW_FLOOR, 74, 0},
  {0.54f, 1070, ROW_FLOOR, 74, 0}, {0.665f, 1355, ROW_FLOOR, 74, 0},
};
static const struct hop frog_back[FROG_BACK_HOPS] = {
  {1.02f, -70, ROW_FLOOR, 0, 0}, {1.2f, 150, ROW_FLOOR, 80, 0},
  {1.42f, 380.5f, FROG_HEADS, 96, 0}, {1.64f, 553.5f, FROG_HEADS, 92, 0},
  {1.86f, 726.5f, FROG_HEADS, 104, 0}, {FROG_HOME, 899.5f, ROW_FLOOR, 150, 360},
};

static void stand_tower(float t, struct ui_kids_frame *frame);
static void tumble_tower(float t, struct ui_kids_frame *frame);
static void stack_tower(float t, struct block blocks[UI_KIDS_INTRO_CHIPS]);
static float tower_lean(float t);
static float tower_squash(int block, float t);
static void run_in(int chip, float t, float settle, struct ui_kids_frame *frame);
static void add_frog(float t, float settle, struct ui_kids_frame *frame);
static int hop_along(const struct hop *hops, int count, float t, struct block *out);

void scene_wobbly_tower(float t, struct ui_kids_frame *frame) {
  if (t < TOWER_TIPS) stand_tower(t, frame);
  else tumble_tower(t, frame);
}

static void stand_tower(float t, struct ui_kids_frame *frame) {
  struct block blocks[UI_KIDS_INTRO_CHIPS];
  stack_tower(t, blocks);
  for (int i = 0; i < UI_KIDS_INTRO_CHIPS; i++) {
    const float falling = tower_lands[i] - t;
    const float drop = i == WHITE_CHIP ? 0.3f : 0.22f;
    if (falling > drop) continue;
    const int in_air = falling > 0;
    const float share = falling / drop;
    const float squash = in_air ? -0.13f : blocks[i].squash;
    const float y = in_air
      ? scene_mix(blocks[i].y, -70, scene_ease_out(share) * 0.15f + 0.85f * share) : blocks[i].y;
    const float size = tower_sizes[i];
    scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + i, .x = blocks[i].x, .y = y,
      .width = CHIP_WIDTH * size / (1 - squash), .height = CHIP_HEIGHT * size * (1 - squash),
      .corner = CHIP_CORNER * size, .degrees = in_air ? 0 : blocks[i].degrees,
      .colour = scene_colours[i]});
  }
}

static void tumble_tower(float t, struct ui_kids_frame *frame) {
  struct block blocks[UI_KIDS_INTRO_CHIPS];
  stack_tower(TOWER_TIPS, blocks);
  for (int i = 0; i < UI_KIDS_INTRO_CHIPS; i++) {
    const float from = TOWER_TIPS + (float)(WHITE_CHIP - i) * 0.012f;
    const float hit = tower_hits[i];
    const float size = tower_sizes[i];
    if (t >= hit) {
      const float hop = 30 * scene_arc(scene_clamp((t - hit - 0.03f) / 0.19f));
      const float squash = scene_ringing(t - hit, 0.3f, 5.2f, 0.28f) +
        scene_ringing(t - hit - 0.22f, 0.12f, 5, 0.25f);
      const float settle = scene_settle(t, TOWER_WORDS);
      const float grown = i == WHITE_CHIP
        ? scene_mix(TOWER_LAST_SIZE, 1, scene_spring(t - hit - 0.06f, 3, 0.4f)) : 1;
      scene_add_chip(frame, i, (struct scene_point){scene_row[i], ROW_FLOOR - hop - settle}, grown,
        squash, 0);
      continue;
    }
    const struct scene_point start = {blocks[i].x, blocks[i].y};
    const struct scene_point rest = {scene_row[i], ROW_FLOOR - CHIP_HEIGHT * size / 2};
    const float share = scene_clamp((t - from) / (hit - from));
    const struct scene_point now = scene_thrown(start, rest, 5200, hit - from,
      share * (hit - from));
    scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + i, .x = now.x, .y = now.y,
      .width = CHIP_WIDTH * size, .height = CHIP_HEIGHT * size, .corner = CHIP_CORNER * size,
      .degrees = scene_mix(blocks[i].degrees, tower_turns[i], share), .colour = scene_colours[i]});
  }
}

static void stack_tower(float t, struct block blocks[UI_KIDS_INTRO_CHIPS]) {
  float x = SCENE_CENTRE_X;
  float y = TOWER_FLOOR;
  for (int i = 0; i < UI_KIDS_INTRO_CHIPS; i++) {
    const float degrees = tower_lean(t - (float)i * 0.035f) * (float)i * 0.9f;
    const float turn = degrees * SCENE_PI / 180;
    const float squash = tower_squash(i, t);
    const float height = CHIP_HEIGHT * tower_sizes[i] * (1 - squash);
    blocks[i] = (struct block){x + sinf(turn) * height / 2, y - cosf(turn) * height / 2, degrees,
      squash};
    x += sinf(turn) * height;
    y -= cosf(turn) * height;
  }
}

static float tower_lean(float t) {
  if (t < 1.2f) return 0;
  const float reach = scene_mix(1.6f, 4.4f, scene_span(t, 1.2f, 1.85f, scene_linear));
  const float sway = reach * sinf((t - 1.2f) * 2 * SCENE_PI * 2.1f);
  return sway * (1 - scene_span(t, 1.72f, 1.86f, scene_linear)) -
    5.2f * scene_span(t, 1.72f, 1.92f, scene_ease_both) +
    9 * scene_span(t, 1.92f, TOWER_TIPS + 0.1f, scene_ease_in);
}

static float tower_squash(int block, float t) {
  float sum = 0;
  for (int n = block; n < UI_KIDS_INTRO_CHIPS; n++) {
    const float weight = n == WHITE_CHIP ? 0.6f : 1;
    const float size = n == block ? 0.26f : 0.13f * weight;
    sum += scene_ringing(t - tower_lands[n] - (float)(n - block) * 0.022f, size, 4.4f, 0.22f);
  }
  return sum;
}

void scene_leapfrog(float t, struct ui_kids_frame *frame) {
  const float settle = scene_settle(t, FROG_WORDS);
  for (int chip = 0; chip < WHITE_CHIP; chip++) run_in(chip, t, settle, frame);
  add_frog(t, settle, frame);
}

static void run_in(int chip, float t, float settle, struct ui_kids_frame *frame) {
  const float stop = frog_stops[chip];
  const int running = t < stop;
  const float x = scene_row[chip] - (running ? FROG_SLIDE + FROG_SPEED * (stop - t)
    : FROG_SLIDE * (1 - scene_span(t, stop, stop + 0.2f, scene_ease_out)));
  if (x < -90) return;
  const float steps = (t - stop) / 0.17f;
  const float step = scene_arc(steps - floorf(steps));
  const float nudged = chip < 2 ? 0
    : scene_ringing(t - frog_stops[1] - 0.15f, 16, 4, 0.3f);
  const float nudged_first = !chip ? 0
    : scene_ringing(t - frog_stops[0] - 0.15f, 13, 4, 0.3f);
  const float degrees = running ? 5
    : 5 - 5 * scene_spring(t - stop, 5, 0.6f) - scene_ringing(t - stop, 11, 3.2f, 0.3f);
  const float run_squash = running ? 0.1f * fmaxf(0, 1 - step * 3) - 0.05f : 0;
  const float squash = run_squash + scene_ringing(t - stop - 0.02f, 0.1f, 4, 0.25f) +
    scene_ringing(t - frog_leaps[chip], 0.34f, 3.9f, 0.2f);
  const struct scene_point foot = {x + nudged + nudged_first,
    ROW_FLOOR - (running ? 44 * step : 0) - settle};
  scene_add_chip(frame, chip, foot, 1, squash, degrees);
}

static void add_frog(float t, float settle, struct ui_kids_frame *frame) {
  struct block frog;
  const int moving = t < FROG_TURNS ? hop_along(frog_run, FROG_RUN_HOPS, t, &frog)
    : hop_along(frog_back, FROG_BACK_HOPS, t, &frog);
  if (!moving || frog.x >= UI_KIDS_INTRO_WIDTH + 80) return;
  const float size = scene_mix(FROG_SIZE, 1, scene_spring(t - FROG_HOME - 0.1f, 2.9f, 0.4f));
  float dent = 0;
  for (int i = 0; i < 3; i++) {
    const float since = t - frog_leaps[i];
    const int landing = since >= 0 && since < 0.05f;
    if (landing) dent += CHIP_HEIGHT * scene_ringing(since, 0.34f, 3.9f, 0.2f) / 2;
  }
  scene_add_chip(frame, WHITE_CHIP, (struct scene_point){frog.x, frog.y + dent - settle}, size,
    frog.squash, frog.degrees);
}

static int hop_along(const struct hop *hops, int count, float t, struct block *out) {
  if (t <= hops[0].at) return 0;
  for (int i = 1; i < count; i++) {
    const struct hop *from = &hops[i - 1];
    const struct hop *to = &hops[i];
    if (t >= to->at) continue;
    const float seconds = to->at - from->at;
    const float share = (t - from->at) / seconds;
    const float stretch = 0.16f * fabsf(1 - 2 * share) * (to->lift > 40 ? 1 : 0.5f);
    const float push = 0.3f * fmaxf(0, 1 - share * seconds / 0.035f);
    *out = (struct block){scene_mix(from->x, to->x, share),
      scene_mix(from->y, to->y, share) - to->lift * scene_arc(share),
      to->spin * scene_ease_both(share),
      push - stretch};
    return 1;
  }
  const struct hop *last = &hops[count - 1];
  *out = (struct block){last->x, last->y, 0, scene_ringing(t - last->at, 0.32f, 4.6f, 0.24f)};
  return 1;
}
