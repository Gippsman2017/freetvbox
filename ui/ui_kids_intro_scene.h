#ifndef FREETVBOX_UI_KIDS_INTRO_SCENE_H
#define FREETVBOX_UI_KIDS_INTRO_SCENE_H

#include "ui_kids_intro_motion.h"

#define SCENE_PI 3.14159265f
#define SCENE_CENTRE_X 640.0f
#define SCENE_CENTRE_Y 360.0f
#define CHIP_WIDTH 130.0f
#define CHIP_HEIGHT 98.0f
#define CHIP_CORNER 11.0f
#define ROW_FLOOR (SCENE_CENTRE_Y + CHIP_HEIGHT / 2 + 40)
#define ROW_SETTLE 40.0f
#define SCENE_PLAY_WORDS 2.72f
#define BLUE_CHIP 0
#define ORANGE_CHIP 1
#define YELLOW_CHIP 2
#define WHITE_CHIP 3

enum ui_kids_shape_id {
  ID_CHIP,
  ID_LETTER = ID_CHIP + UI_KIDS_INTRO_CHIPS,
  ID_ICON = ID_LETTER + UI_KIDS_INTRO_LETTERS,
  ID_PLATE = ID_ICON + UI_KIDS_INTRO_SHELVES,
  ID_CARD = ID_PLATE + UI_KIDS_INTRO_SHELVES * UI_KIDS_INTRO_CARDS,
  ID_RING = ID_CARD + UI_KIDS_INTRO_SHELVES * UI_KIDS_INTRO_CARDS,
  ID_HEAD,
  ID_CORNER = ID_HEAD + UI_KIDS_INTRO_HEAD_LETTERS,
  ID_EXTRA = ID_CORNER + UI_KIDS_INTRO_CORNERS,
};

typedef float (*scene_ease)(float share);
typedef void (*scene_draw)(float t, struct ui_kids_frame *frame);

struct scene_point {
  float x;
  float y;
};

struct scene_move {
  float at;
  float to;
};

struct scene_way {
  float leaves;
  float arrives;
  float lift;
  float spin;
};

extern const uint32_t scene_colours[UI_KIDS_INTRO_CHIPS];
extern const float scene_row[UI_KIDS_INTRO_CHIPS];

void scene_wobbly_tower(float t, struct ui_kids_frame *frame);
void scene_leapfrog(float t, struct ui_kids_frame *frame);
void scene_seesaw(float t, struct ui_kids_frame *frame);
void scene_ring_a_ring(float t, struct ui_kids_frame *frame);
void scene_skipping_rope(float t, struct ui_kids_frame *frame);
void scene_tug_of_war(float t, struct ui_kids_frame *frame);
void scene_swing(float t, struct ui_kids_frame *frame);
void scene_kite(float t, struct ui_kids_frame *frame);

void scene_add_box(struct ui_kids_frame *frame, struct ui_kids_shape box);
void scene_add_chip(struct ui_kids_frame *frame, int chip, struct scene_point foot, float size,
  float squash, float degrees);
struct ui_kids_shape scene_chip(int chip, struct scene_point foot, float size, float squash,
  float degrees);
struct ui_kids_shape scene_standing(int chip, struct scene_point foot, float width, float height,
  float size, float squash, float degrees);
struct ui_kids_shape scene_line(int id, struct scene_point from, struct scene_point to,
  float thick, uint32_t colour, float share);
struct ui_kids_shape scene_on_the_way_home(int chip, float t, const struct ui_kids_shape *from,
  const struct scene_way *way);
float scene_pop(float t, float at);
float scene_track(float t, const struct scene_move *moves, int count, float hertz,
  float damping);
float scene_sine(float degrees);
float scene_cosine(float degrees);
float scene_settle(float t, float words);
float scene_clamp(float value);
float scene_mix(float from, float to, float share);
float scene_linear(float share);
float scene_ease_in(float share);
float scene_ease_out(float share);
float scene_ease_both(float share);
float scene_ease_settle(float share);
float scene_span(float t, float from, float to, scene_ease ease);
float scene_spring(float t, float hertz, float damping);
float scene_ringing(float t, float size, float hertz, float damping);
float scene_arc(float share);
struct scene_point scene_thrown(struct scene_point from, struct scene_point to, float gravity,
  float seconds, float since);

#endif
