#include <math.h>
#include "ui_kids_intro_scene.h"

#define DRAWN_FROM 1.5f

const uint32_t scene_colours[UI_KIDS_INTRO_CHIPS] = {0x3ba4ff, 0xf28c28, 0xf5c542, 0xf2f5f7};
const float scene_row[UI_KIDS_INTRO_CHIPS] = {380.5f, 553.5f, 726.5f, 899.5f};

void scene_add_box(struct ui_kids_frame *frame, struct ui_kids_shape box) {
  if (box.width <= DRAWN_FROM || box.height <= DRAWN_FROM) return;
  box.kind = UI_KIDS_SHAPE_BOX;
  box.corner = fminf(box.corner, fminf(box.width, box.height) / 2);
  frame->shapes[frame->count++] = box;
}

void scene_add_chip(struct ui_kids_frame *frame, int chip, struct scene_point foot, float size,
  float squash, float degrees) {
  scene_add_box(frame, scene_chip(chip, foot, size, squash, degrees));
}

struct ui_kids_shape scene_chip(int chip, struct scene_point foot, float size, float squash,
  float degrees) {
  const float height = CHIP_HEIGHT * size * (1 - squash);
  return (struct ui_kids_shape){.id = ID_CHIP + chip, .x = foot.x, .y = foot.y - height / 2,
    .width = CHIP_WIDTH * size / (1 - squash), .height = height, .corner = CHIP_CORNER * size,
    .degrees = degrees, .colour = scene_colours[chip]};
}

struct ui_kids_shape scene_standing(int chip, struct scene_point foot, float width, float height,
  float size, float squash, float degrees) {
  const float lean = scene_sine(degrees);
  const float wide = width * size / (1 - squash);
  const float tall = height * size * (1 - squash);
  const float half = (tall * fabsf(scene_cosine(degrees)) + wide * fabsf(lean)) / 2;
  return (struct ui_kids_shape){.id = ID_CHIP + chip, .x = foot.x + lean * tall / 2,
    .y = foot.y - half, .width = wide, .height = tall, .corner = CHIP_CORNER * size,
    .degrees = degrees, .colour = scene_colours[chip]};
}

struct ui_kids_shape scene_line(int id, struct scene_point from, struct scene_point to,
  float thick, uint32_t colour, float share) {
  const float across = (to.x - from.x) * share;
  const float down = (to.y - from.y) * share;
  return (struct ui_kids_shape){.id = id, .x = from.x + across / 2, .y = from.y + down / 2,
    .width = hypotf(across, down) + thick, .height = thick, .corner = thick / 2,
    .degrees = atan2f(down, across) * 180 / SCENE_PI, .colour = colour};
}

struct ui_kids_shape scene_on_the_way_home(int chip, float t, const struct ui_kids_shape *from,
  const struct scene_way *way) {
  if (t >= way->arrives) {
    const struct scene_point foot = {scene_row[chip],
      ROW_FLOOR - scene_settle(t, SCENE_PLAY_WORDS)};
    return scene_chip(chip, foot, 1, scene_ringing(t - way->arrives, 0.2f, 4.6f, 0.24f), 0);
  }
  const float share = scene_span(t, way->leaves, way->arrives, scene_linear);
  return (struct ui_kids_shape){.id = ID_CHIP + chip,
    .x = scene_mix(from->x, scene_row[chip], share),
    .y = scene_mix(from->y, ROW_FLOOR - CHIP_HEIGHT / 2, share) - way->lift * scene_arc(share),
    .width = scene_mix(from->width, CHIP_WIDTH, share),
    .height = scene_mix(from->height, CHIP_HEIGHT, share), .corner = CHIP_CORNER,
    .degrees = scene_mix(from->degrees, way->spin, share), .colour = scene_colours[chip]};
}

float scene_pop(float t, float at) {
  return fmaxf(0, scene_spring(t - at, 3.4f, 0.45f));
}

float scene_track(float t, const struct scene_move *moves, int count, float hertz,
  float damping) {
  float place = 0;
  float from = 0;
  for (int i = 0; i < count; i++) {
    place += (moves[i].to - from) * scene_spring(t - moves[i].at, hertz, damping);
    from = moves[i].to;
  }
  return place;
}

float scene_sine(float degrees) {
  return sinf(degrees * SCENE_PI / 180);
}

float scene_cosine(float degrees) {
  return cosf(degrees * SCENE_PI / 180);
}

float scene_clamp(float value) {
  return value < 0 ? 0 : value > 1 ? 1 : value;
}

float scene_mix(float from, float to, float share) {
  return from + (to - from) * share;
}

float scene_linear(float share) {
  return share;
}

float scene_ease_in(float share) {
  return share * share;
}

float scene_ease_out(float share) {
  return 1 - (1 - share) * (1 - share);
}

float scene_ease_both(float share) {
  const float left = 2 - 2 * share;
  return share < 0.5f ? 4 * share * share * share : 1 - left * left * left / 2;
}

float scene_ease_settle(float share) {
  const float left = 1 - share;
  return 1 - left * left * left;
}

float scene_span(float t, float from, float to, scene_ease ease) {
  return ease(scene_clamp((t - from) / (to - from)));
}

float scene_spring(float t, float hertz, float damping) {
  if (t <= 0) return 0;
  const float speed = 2 * SCENE_PI * hertz;
  const float swing = speed * sqrtf(1 - damping * damping);
  return 1 - expf(-damping * speed * t) *
    (cosf(swing * t) + damping * speed / swing * sinf(swing * t));
}

float scene_ringing(float t, float size, float hertz, float damping) {
  if (t <= 0) return 0;
  const float speed = 2 * SCENE_PI * hertz;
  return size * expf(-damping * speed * t) * sinf(speed * t);
}

float scene_arc(float share) {
  return 4 * share * (1 - share);
}

float scene_settle(float t, float words) {
  return ROW_SETTLE * scene_span(t, words - 0.1f, words, scene_ease_both);
}

struct scene_point scene_thrown(struct scene_point from, struct scene_point to, float gravity,
  float seconds, float since) {
  const float speed = (to.y - from.y - gravity * seconds * seconds / 2) / seconds;
  return (struct scene_point){scene_mix(from.x, to.x, since / seconds),
    from.y + speed * since + gravity * since * since / 2};
}
