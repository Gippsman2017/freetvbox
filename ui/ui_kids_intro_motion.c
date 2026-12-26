#include <math.h>
#include <string.h>
#include "ui_kids_intro_scene.h"

#define COLOUR_BLACK 0x000000
#define COLOUR_MENU 0x0b1117
#define COLOUR_FOCUS 0x5ce1c6
#define BASELINE 408.0f
#define BAR_CENTRE_Y (UI_KIDS_INTRO_LETTER_FLOOR + 8.0f)
#define BAR_HEIGHT 10.0f
#define NAME_HOLD 0.4f
#define BLACK_FROM 0.22f
#define FILM_OVER 0.34f

#define ROW_CHIP_WIDTH 78.0f
#define ROW_CHIP_HEIGHT 58.5f
#define ROW_CHIP_CORNER 9.0f
#define HEAD_CHIP_HEIGHT 54.0f
#define TRIP 0.3f
#define RING_AT 1.52f
#define RING_STILL 0.45f
#define CORNERS_AT 1.82f
#define ENDING_OVER 2.1f
#define CARD_STAGGER 0.05f
#define CARD_WAIT 0.4f
#define CARD_LIFT 0.16f

struct animation {
  const char *name;
  scene_draw scene;
  float words;
  float leaves;
};

static const float menu_places[UI_KIDS_INTRO_CHIPS] = {478, 586, 694, 802};
static const float menu_leaves[UI_KIDS_INTRO_CHIPS] = {0.5f, 0.57f, 0.64f, 0.36f};
static const struct animation animations[] = {
  {"wobbly-tower", scene_wobbly_tower, 2.82f, 3.74f},
  {"leapfrog", scene_leapfrog, 2.66f, 3.58f},
  {"seesaw", scene_seesaw, SCENE_PLAY_WORDS, 3.64f},
  {"ring-a-ring", scene_ring_a_ring, SCENE_PLAY_WORDS, 3.64f},
  {"skipping-rope", scene_skipping_rope, SCENE_PLAY_WORDS, 3.64f},
  {"tug-of-war", scene_tug_of_war, SCENE_PLAY_WORDS, 3.64f},
  {"swing", scene_swing, SCENE_PLAY_WORDS, 3.64f},
  {"kite", scene_kite, SCENE_PLAY_WORDS, 3.64f},
};

static void add_letters(float t, float leaves, const struct ui_kids_word *word,
  struct ui_kids_frame *frame);
static void add_bars(float t, const struct ui_kids_word *word, struct ui_kids_frame *frame);
static int first_shelf(const struct ui_kids_ending *ending);
static void add_card(const struct ui_kids_ending *ending, int shelf, int card, float t,
  struct ui_kids_frame *frame);
static void add_ring(const struct ui_kids_ending *ending, float t, struct ui_kids_frame *frame);
static void add_menu_chip(const struct ui_kids_ending *ending, int chip, float t,
  struct ui_kids_frame *frame);
static void add_leaving_chip(int chip, float t, float grown, struct ui_kids_frame *frame);
static void add_mark(const struct ui_kids_ending *ending, int shelf, float since,
  struct ui_kids_frame *frame);
static void add_head(const struct ui_kids_ending_head *head, float since,
  struct ui_kids_frame *frame);
static void add_corners(const struct ui_kids_ending *ending, float t, struct ui_kids_frame *frame);
static void add_piece(struct ui_kids_frame *frame, struct ui_kids_shape piece);
static float come_to_rest(float value, float rest, float at, float t);
static struct scene_point on_the_way(struct scene_point from, struct scene_point to, float bend,
  float share);

int ui_kids_intro_count(void) {
  return (int)(sizeof animations / sizeof animations[0]);
}

const char *ui_kids_intro_name(int animation) {
  return animations[animation].name;
}

int ui_kids_intro_named(const char *name) {
  for (int i = 0; i < ui_kids_intro_count(); i++) if (!strcmp(animations[i].name, name)) return i;
  return -1;
}

int ui_kids_intro_blank_ms(int animation) {
  return (int)lroundf((animations[animation].leaves + NAME_HOLD + BLACK_FROM) * 1000);
}

int ui_kids_intro_film_ms(int animation) {
  return (int)lroundf((animations[animation].leaves + NAME_HOLD + FILM_OVER) * 1000);
}

int ui_kids_intro_ending_ms(const struct ui_kids_ending *ending) {
  return first_shelf(ending) < 0 ? 0 : (int)lroundf(ENDING_OVER * 1000);
}

void ui_kids_intro_measure(struct ui_kids_word *word) {
  static const char chips[] = "000011222 3333";
  int count = 0;
  int order = 0;
  for (int place = 0; UI_KIDS_INTRO_NAME[place]; place++) {
    if (chips[place] == ' ') continue;
    struct ui_kids_letter *letter = &word->letters[count];
    letter->place = place;
    letter->chip = chips[place] - '0';
    const int starts = !count || letter[-1].chip != letter->chip;
    order = starts ? 0 : order + 1;
    letter->order = order;
    if (starts || letter->left < word->lefts[letter->chip]) {
      word->lefts[letter->chip] = letter->left;
    }
    if (starts || letter->right > word->rights[letter->chip]) {
      word->rights[letter->chip] = letter->right;
    }
    count++;
  }
}

void ui_kids_intro_film(int animation, int at_ms, const struct ui_kids_word *word,
  struct ui_kids_frame *frame) {
  const struct animation *film = &animations[animation];
  const float t = (float)at_ms / 1000;
  frame->background = COLOUR_BLACK;
  frame->count = 0;
  if (at_ms < 0) return;
  if (t < film->words) {
    film->scene(t, frame);
    return;
  }
  add_letters(t - film->words, film->leaves + NAME_HOLD - film->words, word, frame);
  add_bars(t - film->words, word, frame);
}

void ui_kids_intro_ending(const struct ui_kids_ending *ending, int at_ms,
  struct ui_kids_frame *frame) {
  const float t = (float)at_ms / 1000;
  frame->background = COLOUR_MENU;
  frame->count = 0;
  if (first_shelf(ending) < 0) return;
  add_ring(ending, t, frame);
  for (int shelf = 0; shelf < UI_KIDS_INTRO_SHELVES; shelf++) {
    for (int card = 0; card < ending->shelves[shelf].cards && card < UI_KIDS_INTRO_CARDS; card++) {
      add_card(ending, shelf, card, t, frame);
    }
  }
  for (int chip = 0; chip < UI_KIDS_INTRO_CHIPS; chip++) add_menu_chip(ending, chip, t, frame);
  add_corners(ending, t, frame);
}

static void add_letters(float t, float leaves, const struct ui_kids_word *word,
  struct ui_kids_frame *frame) {
  for (int i = 0; i < UI_KIDS_INTRO_LETTERS; i++) {
    const struct ui_kids_letter *letter = &word->letters[i];
    const float at = 0.2f + (float)letter->chip * 0.035f + (float)letter->order * 0.028f;
    if (t <= at) continue;
    const float out = leaves + (float)letter->place * 0.006f;
    const float rise = 128 * (1 - scene_spring(t - at, 3.1f, 0.5f));
    const float sink = 150 * scene_span(t, out, out + 0.13f, scene_ease_in);
    const float y = BASELINE + rise + sink;
    if (y - letter->up >= UI_KIDS_INTRO_LETTER_FLOOR) continue;
    frame->shapes[frame->count++] = (struct ui_kids_shape){.id = ID_LETTER + i,
      .kind = UI_KIDS_SHAPE_LETTER, .letter = i, .x = letter->x, .y = y,
      .colour = scene_colours[letter->chip]};
  }
}

static void add_bars(float t, const struct ui_kids_word *word, struct ui_kids_frame *frame) {
  for (int i = 0; i < UI_KIDS_INTRO_CHIPS; i++) {
    const float local = t - (float)i * 0.035f;
    const float squat = 0.22f * scene_span(local, 0, 0.09f, scene_ease_out) *
      (1 - scene_span(local, 0.09f, 0.14f, scene_linear));
    const float flat = scene_span(local, 0.09f, 0.23f, scene_ease_both);
    const float gone = scene_span(local, 0.52f, 0.66f, scene_ease_in);
    const float full = word->rights[i] - word->lefts[i];
    const float height = scene_mix(CHIP_HEIGHT * (1 - squat), BAR_HEIGHT, flat);
    scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + i,
      .x = scene_mix(scene_row[i], (word->lefts[i] + word->rights[i]) / 2, flat),
      .y = scene_mix(SCENE_CENTRE_Y + CHIP_HEIGHT / 2 - height / 2, BAR_CENTRE_Y, flat),
      .width = scene_mix(CHIP_WIDTH / (1 - squat), full, flat) * (1 - gone), .height = height,
      .corner = CHIP_CORNER, .colour = scene_colours[i]});
  }
}

static int first_shelf(const struct ui_kids_ending *ending) {
  for (int i = 0; i < UI_KIDS_INTRO_SHELVES; i++) if (ending->shelves[i].cards > 0) return i;
  return -1;
}

static void add_ring(const struct ui_kids_ending *ending, float t, struct ui_kids_frame *frame) {
  if (t <= RING_AT || ending->ring_shelf < 0) return;
  const float grown = ending->ring_width * scene_spring(t - RING_AT, 3.4f, 0.42f);
  const float ring = come_to_rest(grown, ending->ring_width, RING_AT + RING_STILL, t);
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_RING,
    .x = ending->ring_x + ending->card_width / 2,
    .y = ending->shelves[ending->ring_shelf].card_y, .width = ending->card_width + 2 * ring,
    .height = ending->card_height + 2 * ring, .corner = ending->card_corner + ring,
    .colour = COLOUR_FOCUS});
}

static void add_card(const struct ui_kids_ending *ending, int shelf, int card, float t,
  struct ui_kids_frame *frame) {
  const float at = menu_leaves[shelf] + TRIP + (float)card * CARD_STAGGER - 0.01f;
  if (t <= at) return;
  const float show = at + CARD_WAIT;
  const float lift = scene_span(t, show, show + CARD_LIFT, scene_ease_both);
  const float calm = scene_span(t, show - 0.1f, show, scene_ease_both);
  const float grown = scene_mix(scene_spring(t - at - 0.1f, 3.5f, 0.68f), 1, calm);
  const float there = scene_mix(scene_spring(t - at, 3.2f, 0.7f), 1, calm);
  const float centre = ending->first_card_x + (float)card * ending->card_pitch +
    ending->card_width / 2;
  const float centre_y = ending->shelves[shelf].card_y;
  const int number = shelf * UI_KIDS_INTRO_CARDS + card;
  if (lift > 0) {
    add_piece(frame, (struct ui_kids_shape){.id = ID_CARD + number, .x = centre, .y = centre_y,
      .width = ending->card_width, .height = ending->card_height,
      .corner = ending->card_corner});
  }
  if (lift >= 1) return;
  const float height = scene_mix(44, ending->card_height, grown);
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_PLATE + number,
    .x = scene_mix(ending->mark_x, centre, there), .y = centre_y - height * lift / 2,
    .width = scene_mix(66, ending->card_width, grown), .height = height * (1 - lift),
    .corner = scene_mix(8, ending->card_corner, scene_clamp(grown)),
    .colour = scene_colours[shelf]});
}

static void add_menu_chip(const struct ui_kids_ending *ending, int chip, float t,
  struct ui_kids_frame *frame) {
  const struct ui_kids_ending_head *head = &ending->head;
  const int white = chip == WHITE_CHIP;
  const float leaves = menu_leaves[chip];
  const float there = leaves + TRIP;
  const float grown = scene_spring(t - 0.02f - (float)chip * 0.03f, 3.8f, 0.45f);
  if (grown < 0.03f) return;
  if (!white && ending->shelves[chip].cards <= 0) {
    add_leaving_chip(chip, t, grown, frame);
    return;
  }
  if (t >= there) {
    if (white) add_head(head, t - there, frame);
    else add_mark(ending, chip, t - there, frame);
    return;
  }
  const float share = scene_span(t, leaves, there, scene_ease_both);
  const struct scene_point goal = white
    ? (struct scene_point){(head->left + head->right) / 2,
      head->floor + head->bar + 1 - HEAD_CHIP_HEIGHT / 2}
    : (struct scene_point){ending->mark_x, ending->shelves[chip].mark_y};
  const struct scene_point now = on_the_way((struct scene_point){menu_places[chip],
    SCENE_CENTRE_Y}, goal, white ? 0.04f : 0.35f, share);
  const float ready = 0.16f *
    scene_arc(scene_span(t, leaves - 0.1f, leaves + 0.02f, scene_linear));
  const float width = grown *
    scene_mix(ROW_CHIP_WIDTH, white ? head->right - head->left : ending->mark_size, share);
  const float height = grown *
    scene_mix(ROW_CHIP_HEIGHT, white ? HEAD_CHIP_HEIGHT : ending->mark_size, share);
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + chip, .x = now.x,
    .y = now.y + height * ready / 2, .width = width / (1 - ready), .height = height * (1 - ready),
    .corner = scene_mix(ROW_CHIP_CORNER, white ? ROW_CHIP_CORNER : ending->mark_size / 2, share),
    .colour = scene_colours[chip]});
}

static void add_leaving_chip(int chip, float t, float grown, struct ui_kids_frame *frame) {
  const float leaves = menu_leaves[chip];
  const float size = grown * (1 - scene_span(t, leaves, leaves + 0.14f, scene_ease_in));
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + chip, .x = menu_places[chip],
    .y = SCENE_CENTRE_Y, .width = ROW_CHIP_WIDTH * size, .height = ROW_CHIP_HEIGHT * size,
    .corner = ROW_CHIP_CORNER, .colour = scene_colours[chip]});
}

static void add_mark(const struct ui_kids_ending *ending, int shelf, float since,
  struct ui_kids_frame *frame) {
  const float shaking = 1 - scene_span(since, 0.6f, 0.7f, scene_linear);
  const float scale = 1 + scene_ringing(since, 0.16f, 3.8f, 0.22f) * shaking;
  const float size = ending->mark_size * scale;
  const float y = ending->shelves[shelf].mark_y;
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + shelf, .x = ending->mark_x, .y = y,
    .width = size, .height = size, .corner = size / 2, .colour = scene_colours[shelf]});
  const float grown = come_to_rest(scene_spring(since, 3.4f, 0.5f), 1, 0.6f, since);
  if (grown <= 0.05f) return;
  frame->shapes[frame->count++] = (struct ui_kids_shape){.id = ID_ICON + shelf,
    .kind = UI_KIDS_SHAPE_ICON, .x = ending->mark_x, .y = y, .width = ending->mark_size,
    .height = ending->mark_size, .scale = scale * grown};
}

static void add_head(const struct ui_kids_ending_head *head, float since,
  struct ui_kids_frame *frame) {
  for (int i = 0; i < UI_KIDS_INTRO_HEAD_LETTERS; i++) {
    const float at = 0.13f + (float)i * 0.035f;
    if (since <= at) continue;
    const float height = head->floor - head->top;
    const float rise = (height + 2) * (1 - scene_spring(since - at, 3.1f, 0.74f));
    const float width = head->edges[i + 1] - head->edges[i];
    add_piece(frame, (struct ui_kids_shape){.id = ID_HEAD + i, .x = head->edges[i] + width / 2,
      .y = head->top + height / 2, .width = width, .height = height,
      .shift = come_to_rest(rise, 0, at + 0.3f, since)});
  }
  const float squat = 0.2f * scene_span(since, 0, 0.06f, scene_ease_out);
  const float flat = scene_span(since, 0.05f, 0.17f, scene_ease_both);
  const float gone = scene_span(since, 0.5f, 0.64f, scene_ease_in);
  const float wide = head->right - head->left;
  const float height = scene_mix(HEAD_CHIP_HEIGHT * (1 - squat), head->bar, flat);
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + WHITE_CHIP,
    .x = (head->left + head->right) / 2, .y = head->floor + head->bar + 1 - height / 2,
    .width = scene_mix(wide, wide + 4, flat) * (1 - gone), .height = height,
    .corner = ROW_CHIP_CORNER, .colour = scene_colours[WHITE_CHIP]});
}

static void add_corners(const struct ui_kids_ending *ending, float t,
  struct ui_kids_frame *frame) {
  if (t < CORNERS_AT) return;
  for (int i = 0; i < UI_KIDS_INTRO_CORNERS; i++) {
    const struct ui_kids_ending_corner *corner = &ending->corners[i];
    if (corner->width <= 0) continue;
    add_piece(frame, (struct ui_kids_shape){.id = ID_CORNER + i,
      .x = corner->x + corner->width / 2, .y = corner->y + corner->height / 2,
      .width = corner->width, .height = corner->height});
  }
}

static void add_piece(struct ui_kids_frame *frame, struct ui_kids_shape piece) {
  piece.kind = UI_KIDS_SHAPE_PIECE;
  frame->shapes[frame->count++] = piece;
}

static float come_to_rest(float value, float rest, float at, float t) {
  return scene_mix(value, rest, scene_span(t, at, at + 0.1f, scene_ease_both));
}

static struct scene_point on_the_way(struct scene_point from, struct scene_point to, float bend,
  float share) {
  const struct scene_point over = {scene_mix(from.x, to.x, bend),
    fminf(SCENE_CENTRE_Y, to.y) - 90};
  const float left = 1 - share;
  return (struct scene_point){
    left * left * from.x + 2 * share * left * over.x + share * share * to.x,
    left * left * from.y + 2 * share * left * over.y + share * share * to.y,
  };
}
