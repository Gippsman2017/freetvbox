#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui_kids_intro_motion.h"

#define STEP_MS 5
#define NAME_STANDS_MS 640
#define CLOSE 0.6f

static int failures;
static struct ui_kids_word word;

static void expect(int condition, const char *test, const char *what);
static void test_names(void);
static void test_starts_and_ends_black(void);
static void test_same_time_same_frame(void);
static void test_every_frame_is_sound(void);
static void test_chips_end_under_their_letters(void);
static void test_name_stands_still(void);
static void test_all_on_screen_before_the_name(void);
static void test_ending_starts_empty(void);
static void test_ending_rests_on_the_menu(void);
static void test_ending_with_nothing_chosen(void);
static void test_ending_follows_the_places(void);
static void test_ring_follows_the_focus(void);
static int under_the_name(const struct ui_kids_frame *frame);
static void expect_sound(const struct ui_kids_frame *frame, const char *test);
static void expect_rest(const struct ui_kids_ending *ending, const char *test);
static const struct ui_kids_shape *shape_of(const struct ui_kids_frame *frame,
  enum ui_kids_shape_kind kind, int nth);
static int count_of(const struct ui_kids_frame *frame, enum ui_kids_shape_kind kind);
static int near(float a, float b);
static struct ui_kids_ending menu_with(const int cards[UI_KIDS_INTRO_SHELVES]);
static void sample_word(void);

int main(void) {
  sample_word();
  test_names();
  test_starts_and_ends_black();
  test_same_time_same_frame();
  test_every_frame_is_sound();
  test_chips_end_under_their_letters();
  test_name_stands_still();
  test_all_on_screen_before_the_name();
  test_ending_starts_empty();
  test_ending_rests_on_the_menu();
  test_ending_with_nothing_chosen();
  test_ending_follows_the_places();
  test_ring_follows_the_focus();
  if (!failures) printf("kids intro motion: all tests passed\n");
  return failures != 0;
}

static void test_names(void) {
  expect(ui_kids_intro_count() == 8, "names", "there are eight animations");
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    expect(ui_kids_intro_named(ui_kids_intro_name(i)) == i, "names", "a name finds its animation");
  }
  expect(ui_kids_intro_named("peekaboo") == -1, "names", "an unknown name finds none");
}

static void test_starts_and_ends_black(void) {
  const char *test = "black";
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    struct ui_kids_frame frame;
    ui_kids_intro_film(i, -20, &word, &frame);
    expect(!frame.count && frame.background == 0, test, "nothing shows before the start");
    ui_kids_intro_film(i, 0, &word, &frame);
    expect(!frame.count && frame.background == 0, test, "the first frame is black");
    expect(ui_kids_intro_blank_ms(i) < ui_kids_intro_film_ms(i), test, "it is black at the end");
    for (int at = ui_kids_intro_blank_ms(i); at <= ui_kids_intro_film_ms(i) + 500; at++) {
      ui_kids_intro_film(i, at, &word, &frame);
      expect(!frame.count, test, "nothing shows after the name has left");
    }
  }
}

static void test_same_time_same_frame(void) {
  const char *test = "clock";
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    struct ui_kids_frame alone;
    struct ui_kids_frame after_others;
    ui_kids_intro_film(i, 1730, &word, &alone);
    for (int at = 3000; at >= 1730; at -= 13) ui_kids_intro_film(i, at, &word, &after_others);
    ui_kids_intro_film(i, 1730, &word, &after_others);
    expect(alone.count == after_others.count, test, "the same time has the same shapes");
    for (int n = 0; n < alone.count; n++) {
      const struct ui_kids_shape *a = &alone.shapes[n];
      const struct ui_kids_shape *b = &after_others.shapes[n];
      expect(a->id == b->id && a->x == b->x && a->y == b->y && a->width == b->width &&
        a->degrees == b->degrees, test, "the same time has the same places");
    }
  }
}

static void test_every_frame_is_sound(void) {
  static const int cards[][UI_KIDS_INTRO_SHELVES] = {{2, 4, 4}, {1, 0, 0}, {0, 1, 0}, {0, 0, 4},
    {2, 0, 3}, {0, 4, 4}, {9, 9, 9}};
  struct ui_kids_frame frame;
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    for (int at = 0; at <= ui_kids_intro_film_ms(i); at += STEP_MS) {
      ui_kids_intro_film(i, at, &word, &frame);
      expect_sound(&frame, ui_kids_intro_name(i));
    }
  }
  for (size_t i = 0; i < sizeof cards / sizeof cards[0]; i++) {
    const struct ui_kids_ending ending = menu_with(cards[i]);
    for (int at = 0; at <= ui_kids_intro_ending_ms(&ending); at += STEP_MS) {
      ui_kids_intro_ending(&ending, at, &frame);
      expect_sound(&frame, "ending");
    }
  }
}

static void test_chips_end_under_their_letters(void) {
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    int matched = 0;
    for (int at = 0; at <= ui_kids_intro_film_ms(i); at += STEP_MS) {
      struct ui_kids_frame frame;
      ui_kids_intro_film(i, at, &word, &frame);
      matched |= under_the_name(&frame);
    }
    expect(matched, ui_kids_intro_name(i),
      "each chip becomes the bar under its own part of the name");
  }
}

static int under_the_name(const struct ui_kids_frame *frame) {
  if (count_of(frame, UI_KIDS_SHAPE_BOX) != UI_KIDS_INTRO_CHIPS) return 0;
  for (int chip = 0; chip < UI_KIDS_INTRO_CHIPS; chip++) {
    const struct ui_kids_shape *bar = shape_of(frame, UI_KIDS_SHAPE_BOX, chip);
    if (!near(bar->x - bar->width / 2, word.lefts[chip])) return 0;
    if (!near(bar->x + bar->width / 2, word.rights[chip])) return 0;
    if (bar->y <= UI_KIDS_INTRO_LETTER_FLOOR) return 0;
  }
  return 1;
}

static void test_name_stands_still(void) {
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    const int leaves = ui_kids_intro_blank_ms(i) - 220;
    for (int at = leaves - NAME_STANDS_MS; at <= leaves; at += STEP_MS) {
      struct ui_kids_frame frame;
      ui_kids_intro_film(i, at, &word, &frame);
      expect(count_of(&frame, UI_KIDS_SHAPE_LETTER) == UI_KIDS_INTRO_LETTERS,
        ui_kids_intro_name(i), "the whole name shows");
      expect(at < leaves - NAME_STANDS_MS / 2 || frame.count == UI_KIDS_INTRO_LETTERS,
        ui_kids_intro_name(i), "the name stands alone before it leaves");
      for (int n = 0; n < frame.count && at > leaves - 400; n++) {
        expect(frame.shapes[n].kind != UI_KIDS_SHAPE_LETTER || fabsf(frame.shapes[n].y - 408) < 2,
          ui_kids_intro_name(i), "the letters are on their line");
      }
    }
  }
}

static void test_all_on_screen_before_the_name(void) {
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    int name_at = 0;
    struct ui_kids_frame frame = {0};
    while (!count_of(&frame, UI_KIDS_SHAPE_LETTER)) {
      ui_kids_intro_film(i, name_at += STEP_MS, &word, &frame);
    }
    for (int at = name_at - 300; at <= ui_kids_intro_film_ms(i); at += STEP_MS) {
      ui_kids_intro_film(i, at, &word, &frame);
      for (int n = 0; n < frame.count; n++) {
        const struct ui_kids_shape *shape = &frame.shapes[n];
        if (shape->kind != UI_KIDS_SHAPE_BOX) continue;
        expect(shape->x - shape->width / 2 >= 0 && shape->y - shape->height / 2 >= 0 &&
          shape->x + shape->width / 2 <= UI_KIDS_INTRO_WIDTH &&
          shape->y + shape->height / 2 <= UI_KIDS_INTRO_HEIGHT, ui_kids_intro_name(i),
          "the chips are whole on the screen when they become the name");
      }
    }
  }
}

static void test_ending_starts_empty(void) {
  const struct ui_kids_ending full = menu_with((const int[]){2, 4, 4});
  struct ui_kids_frame frame;
  ui_kids_intro_ending(&full, 0, &frame);
  expect(!frame.count && frame.background != 0, "ending", "it starts with the empty menu colour");
}

static void test_ending_rests_on_the_menu(void) {
  static const int cards[][UI_KIDS_INTRO_SHELVES] = {{2, 4, 4}, {1, 0, 0}, {0, 1, 0}, {0, 0, 4},
    {2, 0, 3}, {0, 4, 4}, {1, 1, 1}, {9, 9, 9}};
  for (size_t i = 0; i < sizeof cards / sizeof cards[0]; i++) {
    const struct ui_kids_ending ending = menu_with(cards[i]);
    expect_rest(&ending, i ? "fewer shelves" : "three shelves");
  }
}

static void test_ending_with_nothing_chosen(void) {
  const struct ui_kids_ending nothing = menu_with((const int[]){0, 0, 0});
  struct ui_kids_frame frame;
  expect(ui_kids_intro_ending_ms(&nothing) == 0, "nothing chosen", "there is no ending");
  ui_kids_intro_ending(&nothing, 600, &frame);
  expect(!frame.count, "nothing chosen", "no chip looks for a place");
}

static void test_ending_follows_the_places(void) {
  struct ui_kids_ending moved = menu_with((const int[]){2, 4, 4});
  moved.head.left = 600;
  moved.head.right = 680;
  struct ui_kids_frame frame;
  ui_kids_intro_ending(&moved, 665, &frame);
  const struct ui_kids_shape *white = shape_of(&frame, UI_KIDS_SHAPE_BOX,
    count_of(&frame, UI_KIDS_SHAPE_BOX) - 1);
  expect(near(white->x, 640), "places", "the white chip goes to the place of the word Kids");
}

static void test_ring_follows_the_focus(void) {
  struct ui_kids_ending ending = menu_with((const int[]){2, 4, 4});
  ending.ring_shelf = 2;
  ending.ring_x = ending.first_card_x + 2 * ending.card_pitch;
  struct ui_kids_frame frame;
  ui_kids_intro_ending(&ending, ui_kids_intro_ending_ms(&ending), &frame);
  const struct ui_kids_shape *focus = shape_of(&frame, UI_KIDS_SHAPE_BOX, 0);
  expect(near(focus->x, 954.5f) && near(focus->y, ending.shelves[2].card_y) &&
    near(focus->width, 311) && focus->colour == 0x5ce1c6, "ring",
    "the ring ends on the card with the focus");
  ending.ring_shelf = -1;
  ui_kids_intro_ending(&ending, ui_kids_intro_ending_ms(&ending), &frame);
  expect(count_of(&frame, UI_KIDS_SHAPE_BOX) == UI_KIDS_INTRO_SHELVES, "ring",
    "no ring shows with no focus");
}

static void expect_sound(const struct ui_kids_frame *frame, const char *test) {
  int seen[UI_KIDS_INTRO_SHAPES] = {0};
  expect(frame->count >= 0 && frame->count <= UI_KIDS_INTRO_SHAPES, test, "the shapes fit");
  for (int i = 0; i < frame->count; i++) {
    const struct ui_kids_shape *shape = &frame->shapes[i];
    expect(shape->id >= 0 && shape->id < UI_KIDS_INTRO_SHAPES && !seen[shape->id]++, test,
      "each shape has its own number");
    expect(isfinite(shape->x) && isfinite(shape->y) && isfinite(shape->width) &&
      isfinite(shape->height) && isfinite(shape->corner) && isfinite(shape->degrees) &&
      isfinite(shape->scale) && isfinite(shape->shift), test, "each value is a number");
    if (shape->kind == UI_KIDS_SHAPE_LETTER) continue;
    expect(shape->width > 0 && shape->height > 0 && shape->corner >= 0 &&
      shape->width < UI_KIDS_INTRO_WIDTH && shape->height < UI_KIDS_INTRO_HEIGHT, test,
      "each size is usable");
  }
}

static void expect_rest(const struct ui_kids_ending *ending, const char *test) {
  struct ui_kids_frame frame;
  ui_kids_intro_ending(ending, ui_kids_intro_ending_ms(ending), &frame);
  int cards = 0;
  int marks = 0;
  float first_y = 0;
  for (int i = UI_KIDS_INTRO_SHELVES - 1; i >= 0; i--) {
    const int shown = ending->shelves[i].cards;
    cards += shown > UI_KIDS_INTRO_CARDS ? UI_KIDS_INTRO_CARDS : shown;
    marks += shown > 0;
    if (shown) first_y = ending->shelves[i].card_y;
  }
  expect(count_of(&frame, UI_KIDS_SHAPE_PIECE) == cards + UI_KIDS_INTRO_HEAD_LETTERS +
    UI_KIDS_INTRO_CORNERS, test, "every card, the word Kids and the corners show at the end");
  expect(count_of(&frame, UI_KIDS_SHAPE_ICON) == marks, test, "every icon shows at the end");
  expect(count_of(&frame, UI_KIDS_SHAPE_BOX) == marks + 1, test,
    "only the icons and the focus are left of the chips");
  const struct ui_kids_shape *focus = shape_of(&frame, UI_KIDS_SHAPE_BOX, 0);
  expect(near(focus->x, 316.5f) && near(focus->y, first_y) && near(focus->width, 311) &&
    focus->colour == 0x5ce1c6, test, "the first card has the focus");
  for (int i = 0; i < frame.count; i++) {
    const struct ui_kids_shape *shape = &frame.shapes[i];
    expect(shape->shift == 0, test, "each piece is on its place");
    expect(shape->kind != UI_KIDS_SHAPE_ICON || shape->scale == 1, test, "each icon is full size");
  }
}

static const struct ui_kids_shape *shape_of(const struct ui_kids_frame *frame,
  enum ui_kids_shape_kind kind, int nth) {
  static const struct ui_kids_shape none;
  for (int i = 0; i < frame->count; i++) {
    if (frame->shapes[i].kind == kind && !nth--) return &frame->shapes[i];
  }
  return &none;
}

static int count_of(const struct ui_kids_frame *frame, enum ui_kids_shape_kind kind) {
  int count = 0;
  for (int i = 0; i < frame->count; i++) count += frame->shapes[i].kind == kind;
  return count;
}

static int near(float a, float b) {
  return fabsf(a - b) < CLOSE;
}

static struct ui_kids_ending menu_with(const int cards[UI_KIDS_INTRO_SHELVES]) {
  struct ui_kids_ending ending = {.head = {60, 132, 37, 69, 5, {59, 84, 92, 114, 133}},
    .corners = {{1010, 36, 230, 63}, {56, 660, 180, 32}}, .mark_x = 96, .mark_size = 72,
    .first_card_x = 168, .card_pitch = 319, .card_width = 297, .card_height = 167,
    .card_corner = 16, .ring_width = 7};
  int shown = 0;
  for (int i = 0; i < UI_KIDS_INTRO_SHELVES; i++) shown += cards[i] > 0;
  float y = 193 + (float)(UI_KIDS_INTRO_SHELVES - shown) * 91;
  for (int i = 0; i < UI_KIDS_INTRO_SHELVES; i++) {
    ending.shelves[i] = (struct ui_kids_ending_shelf){cards[i], y + 0.5f, y};
    if (cards[i]) y += 182;
  }
  ending.ring_shelf = -1;
  for (int i = UI_KIDS_INTRO_SHELVES - 1; i >= 0; i--) if (cards[i]) ending.ring_shelf = i;
  ending.ring_x = ending.first_card_x;
  return ending;
}

static void sample_word(void) {
  for (int i = 0; i < UI_KIDS_INTRO_LETTERS; i++) {
    const float x = 136 + (float)i * 75 + (i >= 9 ? 40 : 0);
    word.letters[i] = (struct ui_kids_letter){.x = x, .left = x + 5, .right = x + 70, .up = 108,
      .down = 2};
  }
  ui_kids_intro_measure(&word);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "%s: %s\n", test, what);
  failures++;
}
