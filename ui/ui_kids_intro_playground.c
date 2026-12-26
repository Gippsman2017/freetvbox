#include <math.h>
#include "ui_kids_intro_scene.h"

#define SEESAW_FLOOR 520.0f
#define PLANK_THICK 26.0f
#define PLANK_REACH 262.0f
#define PLANK_TIP 17.0f
#define SEESAW_WHITE 0.72f
#define PLANK_SET 0.3f
#define BLUE_DROPS 0.36f
#define BLUE_ON 0.62f
#define WHITE_DROPS 0.58f
#define WHITE_ON 0.84f
#define BLUE_JUMPS 1.5f
#define BLUE_SLAMS 1.85f
#define WHITE_FLIES (BLUE_SLAMS + 0.05f)
#define SEESAW_PACKS 2.16f
#define WHITE_BACK 2.44f

#define RING_BRAKES 1.48f
#define RING_STANDS 1.66f
#define RING_LETS_GO 1.86f
#define RING_FALL 0.24f
#define RING_GOES 0.28f
#define RING_POWER 1.5f
#define RING_SPEED 640.0f
#define RING_CENTRE_Y 424.0f
#define ARMS (2 * UI_KIDS_INTRO_CHIPS)

struct seesaw {
  struct scene_point hinge;
  float degrees;
  float load;
  float packed;
};

struct layered {
  float depth;
  struct ui_kids_shape shape;
};

static const float seesaw_bumps[UI_KIDS_INTRO_CHIPS] = {10, 18, 30, 0};
static const float ring_seats[UI_KIDS_INTRO_CHIPS] = {202, 112, 292, 22};
static const float ring_topples[UI_KIDS_INTRO_CHIPS] = {-90, -90, 90, 90};
static const float ring_drops[UI_KIDS_INTRO_CHIPS] = {0.09f, 0, 0.13f, 0.04f};
static const float ring_grows[UI_KIDS_INTRO_CHIPS] = {0.12f, 0.04f, 0.08f, 0};
static const int ring_partners[UI_KIDS_INTRO_CHIPS] = {2, 0, 3, 1};

static float seesaw_tilt(float t);
static struct scene_point on_the_plank(const struct seesaw *seesaw, float side, float height);
static float seesaw_bump(int chip, float t);
static void put_on(struct ui_kids_frame *frame, int chip, struct scene_point centre, float size,
  float degrees, float squash);
static void add_hinge(const struct seesaw *seesaw, float t, struct ui_kids_frame *frame);
static void add_plank(const struct seesaw *seesaw, float t, struct ui_kids_frame *frame);
static void add_blue_rider(const struct seesaw *seesaw, float t, struct ui_kids_frame *frame);
static void add_white_rider(const struct seesaw *seesaw, float t, struct ui_kids_frame *frame);
static float ring_angle(float t);
static int add_dancer(int chip, float t, struct layered *dancer);
static struct ui_kids_shape toppling(int chip, struct scene_point from, float depth, float since);
static int add_arms(const struct layered dancers[UI_KIDS_INTRO_CHIPS],
  const int here[UI_KIDS_INTRO_CHIPS], float t, struct layered *arms);
static struct ui_kids_shape arm_to(const struct ui_kids_shape *dancer, struct scene_point hands,
  float held, float size);
static void add_by_depth(struct layered *shapes, int count, struct ui_kids_frame *frame);

void scene_seesaw(float t, struct ui_kids_frame *frame) {
  struct seesaw seesaw = {
    .degrees = seesaw_tilt(t),
    .load = scene_ringing(t - PLANK_SET, 0.2f, 4.6f, 0.24f) +
      scene_ringing(t - BLUE_SLAMS, 0.16f, 4.6f, 0.24f) +
      scene_ringing(t - SEESAW_PACKS - 0.22f, 0.2f, 4.6f, 0.26f),
    .packed = scene_span(t, SEESAW_PACKS, SEESAW_PACKS + 0.22f, scene_ease_both),
  };
  const float height = CHIP_HEIGHT * (1 - (t < SEESAW_PACKS ? seesaw.load : 0));
  seesaw.hinge = (struct scene_point){SCENE_CENTRE_X, SEESAW_FLOOR - height - PLANK_THICK / 2};
  add_hinge(&seesaw, t, frame);
  add_plank(&seesaw, t, frame);
  add_blue_rider(&seesaw, t, frame);
  add_white_rider(&seesaw, t, frame);
}

static float seesaw_tilt(float t) {
  if (t < BLUE_ON) return scene_ringing(t - PLANK_SET - 0.1f, 2, 5, 0.2f);
  if (t < WHITE_ON) return -PLANK_TIP * scene_spring(t - BLUE_ON, 2.6f, 0.55f);
  if (t < BLUE_JUMPS) {
    return -PLANK_TIP * cosf((t - WHITE_ON) / (BLUE_JUMPS - WHITE_ON) * 3 * SCENE_PI);
  }
  if (t < BLUE_SLAMS) return PLANK_TIP + scene_ringing(t - BLUE_JUMPS, 2.5f, 5, 0.3f);
  return PLANK_TIP - 2 * PLANK_TIP * scene_span(t, BLUE_SLAMS, WHITE_FLIES, scene_linear) +
    scene_ringing(t - WHITE_FLIES, 5, 4.2f, 0.2f);
}

static struct scene_point on_the_plank(const struct seesaw *seesaw, float side, float height) {
  const float across = side * PLANK_REACH;
  const float up = PLANK_THICK / 2 + height / 2;
  const float lean = scene_sine(seesaw->degrees);
  const float level = scene_cosine(seesaw->degrees);
  return (struct scene_point){seesaw->hinge.x + across * level + up * lean,
    seesaw->hinge.y + across * lean - up * level};
}

static float seesaw_bump(int chip, float t) {
  const float since = t - WHITE_BACK - 0.05f + (float)chip * 0.015f;
  return seesaw_bumps[chip] * scene_arc(scene_clamp(since / 0.15f));
}

static void put_on(struct ui_kids_frame *frame, int chip, struct scene_point centre, float size,
  float degrees, float squash) {
  const float height = CHIP_HEIGHT * size;
  const float sunk = height * squash / 2;
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + chip,
    .x = centre.x - scene_sine(degrees) * sunk, .y = centre.y + scene_cosine(degrees) * sunk,
    .width = CHIP_WIDTH * size / (1 - squash), .height = height * (1 - squash),
    .corner = CHIP_CORNER * size, .degrees = degrees, .colour = scene_colours[chip]});
}

static void add_hinge(const struct seesaw *seesaw, float t, struct ui_kids_frame *frame) {
  const float born = scene_spring(t - 0.03f, 3.4f, 0.45f);
  if (born <= 0.03f) return;
  const float packed = seesaw->packed;
  const struct scene_point foot = {scene_mix(seesaw->hinge.x, scene_row[ORANGE_CHIP], packed),
    scene_mix(SEESAW_FLOOR, ROW_FLOOR, packed) - 26 * scene_arc(packed) -
      scene_settle(t, SCENE_PLAY_WORDS) - seesaw_bump(ORANGE_CHIP, t)};
  scene_add_chip(frame, ORANGE_CHIP, foot, born, seesaw->load, 0);
}

static void add_plank(const struct seesaw *seesaw, float t, struct ui_kids_frame *frame) {
  if (t <= 0.1f) return;
  const float packed = seesaw->packed;
  const float drop = scene_span(t, 0.1f, PLANK_SET, scene_ease_in);
  const float wide = scene_spring(t - PLANK_SET, 3, 0.5f) *
    (1 - scene_span(t, SEESAW_PACKS, SEESAW_PACKS + 0.16f, scene_ease_both));
  const float width = scene_mix(CHIP_WIDTH, PLANK_REACH * 2 + 110, wide);
  const float height = scene_mix(CHIP_HEIGHT, PLANK_THICK, scene_clamp(wide));
  const float lying = scene_mix(-60, seesaw->hinge.y + PLANK_THICK / 2, drop) - height / 2;
  const float standing = ROW_FLOOR - CHIP_HEIGHT / 2 - scene_settle(t, SCENE_PLAY_WORDS) -
    seesaw_bump(YELLOW_CHIP, t);
  const float squash = scene_ringing(t - SEESAW_PACKS - 0.22f, 0.22f, 4.6f, 0.26f);
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + YELLOW_CHIP,
    .x = scene_mix(seesaw->hinge.x, scene_row[YELLOW_CHIP], packed),
    .y = scene_mix(lying, standing, packed) - 40 * scene_arc(packed) + height * squash / 2,
    .width = width / (1 - squash), .height = height * (1 - squash),
    .corner = fminf(CHIP_CORNER, height / 2), .degrees = seesaw->degrees * (1 - packed),
    .colour = scene_colours[YELLOW_CHIP]});
}

static void add_blue_rider(const struct seesaw *seesaw, float t, struct ui_kids_frame *frame) {
  if (t <= BLUE_DROPS) return;
  const struct scene_point seat = on_the_plank(seesaw, -1, CHIP_HEIGHT);
  if (t < BLUE_ON) {
    const struct scene_point end = {seesaw->hinge.x - PLANK_REACH,
      seesaw->hinge.y - PLANK_THICK / 2 - CHIP_HEIGHT / 2};
    put_on(frame, BLUE_CHIP, scene_thrown((struct scene_point){150, -70}, end, 3000,
      BLUE_ON - BLUE_DROPS, t - BLUE_DROPS), 1, 0, -0.1f);
    return;
  }
  if (t < BLUE_JUMPS) {
    const float ready = 0.24f * scene_span(t, BLUE_JUMPS - 0.13f, BLUE_JUMPS, scene_ease_out);
    put_on(frame, BLUE_CHIP, seat, 1, seesaw->degrees,
      scene_ringing(t - BLUE_ON, 0.24f, 4.6f, 0.3f) + ready);
    return;
  }
  if (t < BLUE_SLAMS) {
    const float share = (t - BLUE_JUMPS) / (BLUE_SLAMS - BLUE_JUMPS);
    const float off = scene_span(share, 0, 0.15f, scene_linear);
    const float squash = 0.24f * (1 - off) - 0.16f * fabsf(1 - 2 * share) * off;
    put_on(frame, BLUE_CHIP, (struct scene_point){seat.x, seat.y - 190 * scene_arc(share)}, 1,
      seesaw->degrees * (1 - scene_span(share, 0, 0.3f, scene_linear)), squash);
    return;
  }
  const float packed = seesaw->packed;
  const float goal = ROW_FLOOR - CHIP_HEIGHT / 2 - scene_settle(t, SCENE_PLAY_WORDS) -
    seesaw_bump(BLUE_CHIP, t);
  const struct scene_point centre = {scene_mix(seat.x, scene_row[BLUE_CHIP], packed),
    scene_mix(seat.y, goal, packed) - 46 * scene_arc(packed)};
  put_on(frame, BLUE_CHIP, centre, 1, seesaw->degrees * (1 - packed),
    scene_ringing(t - BLUE_SLAMS, 0.42f, 4.2f, 0.22f) * (1 - packed) +
      scene_ringing(t - SEESAW_PACKS - 0.22f, 0.24f, 4.6f, 0.26f));
}

static void add_white_rider(const struct seesaw *seesaw, float t, struct ui_kids_frame *frame) {
  if (t <= WHITE_DROPS) return;
  const float height = CHIP_HEIGHT * SEESAW_WHITE;
  const float high_end = seesaw->hinge.y - PLANK_REACH * scene_sine(PLANK_TIP) -
    (PLANK_THICK + height) / 2;
  if (t < WHITE_ON) {
    const struct scene_point end = {seesaw->hinge.x + PLANK_REACH * 0.97f, high_end};
    put_on(frame, WHITE_CHIP, scene_thrown((struct scene_point){1130, -70}, end, 3000,
      WHITE_ON - WHITE_DROPS, t - WHITE_DROPS), SEESAW_WHITE, 0, -0.1f);
    return;
  }
  if (t < WHITE_FLIES) {
    put_on(frame, WHITE_CHIP, on_the_plank(seesaw, 1, height), SEESAW_WHITE, seesaw->degrees,
      scene_ringing(t - WHITE_ON, 0.24f, 4.6f, 0.3f));
    return;
  }
  if (t < WHITE_BACK) {
    const float flown = t - WHITE_FLIES;
    const int rising = flown < 0.3f;
    const float y = rising ? high_end - 3300 * flown
      : ROW_FLOOR - height / 2 - 3600 * (WHITE_BACK - t);
    if (y <= -90) return;
    const float x = scene_mix(seesaw->hinge.x + PLANK_REACH, scene_row[WHITE_CHIP],
      scene_clamp(flown / 0.2f));
    put_on(frame, WHITE_CHIP, (struct scene_point){x, y}, SEESAW_WHITE,
      rising ? -PLANK_TIP - 900 * flown : 0, -0.22f * scene_clamp(flown / 0.04f));
    return;
  }
  const float grown = scene_mix(SEESAW_WHITE, 1, scene_spring(t - WHITE_BACK - 0.05f, 3.2f, 0.45f));
  const float size = scene_mix(grown, 1,
    scene_span(t, SCENE_PLAY_WORDS - 0.1f, SCENE_PLAY_WORDS, scene_linear));
  scene_add_chip(frame, WHITE_CHIP, (struct scene_point){scene_row[WHITE_CHIP],
    ROW_FLOOR - scene_settle(t, SCENE_PLAY_WORDS)}, size,
    scene_ringing(t - WHITE_BACK, 0.3f, 4.6f, 0.24f), 0);
}

void scene_ring_a_ring(float t, struct ui_kids_frame *frame) {
  struct layered dancers[UI_KIDS_INTRO_CHIPS];
  struct layered shapes[UI_KIDS_INTRO_CHIPS + ARMS];
  int here[UI_KIDS_INTRO_CHIPS];
  int count = 0;
  for (int i = 0; i < UI_KIDS_INTRO_CHIPS; i++) {
    here[i] = add_dancer(i, t, &dancers[i]);
    if (here[i]) shapes[count++] = dancers[i];
  }
  count += add_arms(dancers, here, t, &shapes[count]);
  add_by_depth(shapes, count, frame);
}

static float ring_angle(float t) {
  const float slowing = RING_SPEED * (RING_STANDS - RING_BRAKES) / 2;
  if (t < RING_BRAKES) {
    const float before = RING_SPEED * (RING_BRAKES - RING_GOES) / RING_POWER;
    const float share = scene_span(t, RING_GOES, RING_BRAKES, scene_linear);
    return -before * (1 - powf(share, RING_POWER)) - slowing;
  }
  const float left = 1 - scene_span(t, RING_BRAKES, RING_STANDS, scene_linear);
  return -slowing * left * left + scene_ringing(t - RING_STANDS, 7, 2.4f, 0.2f);
}

static int add_dancer(int chip, float t, struct layered *dancer) {
  const float grown = scene_spring(t - 0.03f - ring_grows[chip], 3.6f, 0.45f);
  if (grown < 0.03f) return 0;
  const float around = ring_seats[chip] + ring_angle(t);
  const float x = scene_cosine(around);
  const float y = scene_sine(around);
  const float depth = 0.94f + 0.2f * y;
  const float falls = RING_LETS_GO + ring_drops[chip];
  const struct scene_point feet = {SCENE_CENTRE_X + 215 * x, RING_CENTRE_Y + 88 * y};
  dancer->depth = y;
  if (t >= falls + RING_FALL) {
    const float since = t - falls - RING_FALL;
    const float hop = 16 * scene_arc(scene_clamp((since - 0.06f) / 0.15f));
    dancer->shape = scene_chip(chip, (struct scene_point){scene_row[chip],
      ROW_FLOOR - scene_settle(t, SCENE_PLAY_WORDS) - hop}, 1,
      scene_ringing(since, 0.3f, 4.3f, 0.2f), 0);
    return 1;
  }
  if (t >= falls) {
    dancer->shape = toppling(chip, feet, depth, t - falls);
    return 1;
  }
  const float run = scene_span(t, RING_GOES, RING_BRAKES, scene_linear);
  const float pace = t < RING_BRAKES ? powf(run, RING_POWER - 1)
    : 1 - scene_span(t, RING_BRAKES, RING_STANDS, scene_linear);
  const float skips = scene_span(t, RING_GOES, RING_GOES + 0.1f, scene_linear) *
    (1 - scene_span(t, RING_STANDS - 0.16f, RING_STANDS, scene_linear));
  const float half_beat = chip % 3 ? 0.5f : 0;
  const float beat = fabsf(sinf(SCENE_PI * ((t - RING_GOES) / 0.23f + half_beat))) * skips;
  const float dizzy = 11 * sinf((t - RING_STANDS) * 2 * SCENE_PI * 2.5f + (float)chip * 1.5f) *
    scene_span(t, RING_BRAKES + 0.1f, RING_STANDS + 0.12f, scene_linear) *
    (1 - scene_span(t, falls - 0.1f, falls, scene_linear));
  const float squash = 0.18f * fmaxf(0, 1 - beat * 3) * skips - 0.05f * beat +
    0.24f * scene_span(t, falls - 0.1f, falls, scene_ease_out);
  dancer->shape = scene_standing(chip, (struct scene_point){feet.x, feet.y - 46 * beat * depth},
    CHIP_HEIGHT, CHIP_WIDTH, depth * grown, squash, 15 * x * pace + dizzy);
  return 1;
}

static struct ui_kids_shape toppling(int chip, struct scene_point from, float depth, float since) {
  const float share = since / RING_FALL;
  const float squash = 0.24f * (1 - scene_span(since, 0, 0.08f, scene_ease_out)) -
    0.1f * scene_arc(scene_clamp(since / 0.2f));
  const float degrees = ring_topples[chip] * scene_span(since, 0.05f, RING_FALL, scene_ease_in);
  const float size = scene_mix(depth, 1, share);
  const float width = CHIP_HEIGHT * size / (1 - squash);
  const float height = CHIP_WIDTH * size * (1 - squash);
  const float half = (height * fabsf(scene_cosine(degrees)) +
    width * fabsf(scene_sine(degrees))) / 2;
  return (struct ui_kids_shape){.id = ID_CHIP + chip,
    .x = scene_mix(from.x, scene_row[chip], share),
    .y = scene_mix(from.y, ROW_FLOOR, share) - 40 * scene_arc(share) - half, .width = width,
    .height = height, .corner = CHIP_CORNER * size, .degrees = degrees,
    .colour = scene_colours[chip]};
}

static int add_arms(const struct layered dancers[UI_KIDS_INTRO_CHIPS],
  const int here[UI_KIDS_INTRO_CHIPS], float t, struct layered *arms) {
  const float held = scene_span(t, 0.26f, 0.36f, scene_ease_out) *
    (1 - scene_span(t, RING_LETS_GO - 0.02f, RING_LETS_GO + 0.07f, scene_linear));
  int count = 0;
  for (int i = 0; i < UI_KIDS_INTRO_CHIPS && held > 0.05f; i++) {
    const int partner = ring_partners[i];
    if (!here[i] || !here[partner]) continue;
    const struct layered *pair[2] = {&dancers[i], &dancers[partner]};
    const struct ui_kids_shape *a = &pair[0]->shape;
    const struct ui_kids_shape *b = &pair[1]->shape;
    const float size = (a->width + b->width) / 2 / CHIP_HEIGHT;
    const struct scene_point hands = {(a->x + b->x) / 2, (a->y + b->y) / 2 + 34 * size +
      scene_ringing(t - RING_STANDS, 16, 2.4f, 0.2f)};
    for (int side = 0; side < 2; side++) {
      arms[count].depth = fminf(pair[0]->depth, pair[1]->depth) - 0.01f;
      arms[count].shape = arm_to(&pair[side]->shape, hands, held, size);
      arms[count].shape.id = ID_EXTRA + i * 2 + side;
      count++;
    }
  }
  return count;
}

static struct ui_kids_shape arm_to(const struct ui_kids_shape *dancer, struct scene_point hands,
  float held, float size) {
  const float across = (hands.x - dancer->x) * held;
  const float down = (hands.y - dancer->y) * held;
  return (struct ui_kids_shape){.x = dancer->x + across / 2, .y = dancer->y + down / 2,
    .width = hypotf(across, down) + 20 * held, .height = 26 * size, .corner = 13 * size,
    .degrees = atan2f(down, across) * 180 / SCENE_PI, .colour = dancer->colour};
}

static void add_by_depth(struct layered *shapes, int count, struct ui_kids_frame *frame) {
  for (int i = 1; i < count; i++) {
    const struct layered moved = shapes[i];
    int place = i;
    for (; place > 0 && shapes[place - 1].depth > moved.depth; place--) {
      shapes[place] = shapes[place - 1];
    }
    shapes[place] = moved;
  }
  for (int i = 0; i < count; i++) scene_add_box(frame, shapes[i].shape);
}
