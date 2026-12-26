#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_kids_intro_paint.h"

#define WIDTH 200
#define HEIGHT 160
#define STRIP 37
#define SOLID 0xff000000U
#define GROUND 0x0b1117
#define COLOUR 0xf2f5f7

static int failures;

static void expect(int condition, const char *test, const char *what);
static void test_boxes_match_their_shape(void);
static void test_strips_match_the_whole(void);
static void test_area_holds_the_box(void);
static void test_piece_moves(void);
static void test_zoom_at_full_size(void);
static struct ui_kids_canvas whole_canvas(uint32_t *pixels);
static float true_share(const struct ui_kids_box *box, float x, float y);
static struct ui_kids_photo sample_photo(void);

int main(void) {
  test_boxes_match_their_shape();
  test_strips_match_the_whole();
  test_area_holds_the_box();
  test_piece_moves();
  test_zoom_at_full_size();
  if (!failures) printf("kids intro paint: all tests passed\n");
  return failures != 0;
}

static void test_boxes_match_their_shape(void) {
  static uint32_t pixels[WIDTH * HEIGHT];
  const struct ui_kids_canvas canvas = whole_canvas(pixels);
  for (int degrees = -720; degrees <= 720; degrees += 7) {
    const struct ui_kids_box box = {100.3f, 80.7f, 90.4f, 41.2f, 11, (float)degrees, COLOUR};
    ui_kids_paint_ground(&canvas, 0);
    ui_kids_paint_box(&canvas, &box);
    int worst = 0;
    for (int i = 0; i < WIDTH * HEIGHT; i++) {
      const int shown = (int)(pixels[i] & 0xff);
      const float share = true_share(&box, (float)(i % WIDTH) + 0.5f, (float)(i / WIDTH) + 0.5f);
      const int off = abs(shown - (int)lroundf(share * (COLOUR & 0xff)));
      if (off > worst) worst = off;
    }
    expect(worst <= 3, "boxes", "each pixel has its share of the box");
  }
}

static void test_strips_match_the_whole(void) {
  static uint32_t whole[WIDTH * HEIGHT];
  static uint32_t strip[WIDTH * STRIP];
  const struct ui_kids_photo photo = sample_photo();
  const struct ui_kids_box boxes[3] = {{60, 50, 120, 70, 11, 17, COLOUR},
    {150, 90, 80, 60, 30, 0, COLOUR}, {100, 150, 230, 9, 4.5f, -31, COLOUR}};
  const struct ui_kids_area piece = {20, 30, 180, 130};
  const struct ui_kids_canvas all = whole_canvas(whole);
  ui_kids_paint_ground(&all, GROUND);
  ui_kids_paint_piece(&all, &photo, piece, 4, 16);
  for (int i = 0; i < 3; i++) ui_kids_paint_box(&all, &boxes[i]);
  ui_kids_paint_zoomed(&all, &photo, &boxes[1], 0.8f);
  int wrong = 0;
  for (int top = 0; top < HEIGHT; top += STRIP) {
    const int bottom = top + STRIP < HEIGHT ? top + STRIP : HEIGHT;
    const struct ui_kids_canvas part = {strip, WIDTH, 0, top, {0, top, WIDTH, bottom}};
    ui_kids_paint_ground(&part, GROUND);
    ui_kids_paint_piece(&part, &photo, piece, 4, 16);
    for (int i = 0; i < 3; i++) ui_kids_paint_box(&part, &boxes[i]);
    ui_kids_paint_zoomed(&part, &photo, &boxes[1], 0.8f);
    wrong += memcmp(strip, whole + top * WIDTH,
      (size_t)((bottom - top) * WIDTH) * sizeof *strip) != 0;
  }
  expect(!wrong, "strips", "a strip has the same pixels as the whole picture");
  for (int i = 0; i < WIDTH * HEIGHT; i++) wrong += whole[i] >> 24 != 0xff;
  expect(!wrong, "strips", "no pixel lets the video through");
}

static void test_area_holds_the_box(void) {
  static uint32_t pixels[WIDTH * HEIGHT];
  const struct ui_kids_canvas canvas = whole_canvas(pixels);
  for (int degrees = 0; degrees < 360; degrees += 11) {
    const struct ui_kids_box box = {99.5f, 79.25f, 100, 50, 0, (float)degrees, COLOUR};
    const struct ui_kids_area area = ui_kids_area_of(&box);
    ui_kids_paint_ground(&canvas, 0);
    ui_kids_paint_box(&canvas, &box);
    int outside = 0;
    for (int i = 0; i < WIDTH * HEIGHT; i++) {
      const int x = i % WIDTH;
      const int y = i / WIDTH;
      const int inside = x >= area.left && x < area.right && y >= area.top && y < area.bottom;
      outside += !inside && pixels[i] != SOLID;
      outside += !inside && true_share(&box, (float)x + 0.5f, (float)y + 0.5f) > 0.01f;
    }
    expect(!outside, "area", "the area to redraw holds the whole box");
  }
}

static void test_piece_moves(void) {
  static uint32_t pixels[WIDTH * HEIGHT];
  const struct ui_kids_photo photo = sample_photo();
  struct ui_kids_canvas canvas = whole_canvas(pixels);
  ui_kids_paint_ground(&canvas, GROUND);
  canvas.clip = (struct ui_kids_area){40, 40, 80, 60};
  ui_kids_paint_piece(&canvas, &photo, (struct ui_kids_area){40, 40, 80, 60}, 7, 0);
  expect(pixels[46 * WIDTH + 50] == (SOLID | GROUND), "piece", "nothing shows above it");
  expect(pixels[47 * WIDTH + 50] == photo.pixels[40 * WIDTH + 50], "piece", "it is 7 px lower");
  expect(pixels[60 * WIDTH + 50] == (SOLID | GROUND), "piece", "nothing shows below its floor");
}

static void test_zoom_at_full_size(void) {
  static uint32_t pixels[WIDTH * HEIGHT];
  const struct ui_kids_photo photo = sample_photo();
  const struct ui_kids_canvas canvas = whole_canvas(pixels);
  const struct ui_kids_box disc = {96, 80, 72, 72, 36, 0, 0};
  ui_kids_paint_zoomed(&canvas, &photo, &disc, 1);
  int wrong = 0;
  for (int y = 60; y < 100; y++) {
    for (int x = 76; x < 116; x++) wrong += pixels[y * WIDTH + x] != photo.pixels[y * WIDTH + x];
  }
  expect(!wrong, "zoom", "an icon at full size is the icon of the menu");
}

static struct ui_kids_canvas whole_canvas(uint32_t *pixels) {
  return (struct ui_kids_canvas){pixels, WIDTH, 0, 0, {0, 0, WIDTH, HEIGHT}};
}

static float true_share(const struct ui_kids_box *box, float x, float y) {
  const float turn = box->degrees * 3.14159265f / 180;
  const float across = (x - box->x) * cosf(turn) + (y - box->y) * sinf(turn);
  const float down = (y - box->y) * cosf(turn) - (x - box->x) * sinf(turn);
  const float out_x = fabsf(across) - box->width / 2 + box->corner;
  const float out_y = fabsf(down) - box->height / 2 + box->corner;
  const float away = hypotf(fmaxf(out_x, 0), fmaxf(out_y, 0)) + fminf(fmaxf(out_x, out_y), 0) -
    box->corner;
  return fminf(fmaxf(0.5f - away, 0), 1);
}

static struct ui_kids_photo sample_photo(void) {
  static uint32_t pixels[WIDTH * HEIGHT];
  for (int i = 0; i < WIDTH * HEIGHT; i++) pixels[i] = SOLID | (uint32_t)i * 2654435u % 0xffffffu;
  return (struct ui_kids_photo){pixels, WIDTH, HEIGHT};
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "%s: %s\n", test, what);
  failures++;
}
