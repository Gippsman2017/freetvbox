#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ui_internal.h"

#define MARK_GAMES 6
#define MARK_MOST_PX 1024
#define DRAWN_UNLIMITED_COLOUR 0xf2f5f7U
#define DRAWN_UNLIMITED_WIDTH_SHARE 2
#define DRAWN_UNLIMITED_STROKE_SHARE 0.22f
#define DRAWN_UNLIMITED_SAMPLES 4
#define DRAWN_UNLIMITED_STEPS 96
#define FULL_ALPHA 255
#define PI_F 3.14159265f

struct game_mark {
  lv_image_dsc_t image;
  uint32_t *pixels;
};

#define FENCE_MARKS_OF(kind) UI_FENCE_MARK(kind, 0), UI_FENCE_MARK(kind, 1), \
  UI_FENCE_MARK(kind, 2), UI_FENCE_MARK(kind, 3), UI_FENCE_MARK(kind, 4), UI_FENCE_MARK(kind, 5), \
  UI_FENCE_MARK(kind, 6), UI_FENCE_MARK(kind, 7), UI_FENCE_MARK(kind, 8), UI_FENCE_MARK(kind, 9), \
  UI_FENCE_MARK(kind, 10), UI_FENCE_MARK(kind, 11), UI_FENCE_MARK(kind, 12), \
  UI_FENCE_MARK(kind, 13), UI_FENCE_MARK(kind, 14), UI_FENCE_MARK(kind, 15)

static const enum ui_game_mark atlas_marks[MARK_GAMES][UI_MARKS + 1] = {
  {UI_MARK_LIFE, UI_MARK_LIFE_LOST, UI_MARK_CHIP, UI_MARK_BUMPER, UI_MARK_BUMPER_USED,
    FENCE_MARKS_OF(0), FENCE_MARKS_OF(1), FENCE_MARKS_OF(2), UI_MARK_UNLIMITED, UI_MARKS},
  {UI_MARK_LIFE, UI_MARK_LIFE_LOST, UI_MARK_CHIP, UI_MARK_UNLIMITED, UI_MARKS},
  {UI_MARK_LIFE, UI_MARK_LIFE_LOST, UI_MARK_CHIP, UI_MARK_UNLIMITED, UI_MARKS},
  {UI_MARK_SHIELD, UI_MARK_LIFE, UI_MARK_LIFE_LOST, UI_MARK_UNLIMITED, UI_MARKS},
  {UI_MARK_STAR, UI_MARK_STAR_EMPTY, UI_MARK_GAUGE_FRAME, UI_MARK_GAUGE_FILL, UI_MARK_GAUGE_MARKER,
    UI_MARKS},
  {UI_MARK_LIFE, UI_MARK_LIFE_LOST, UI_MARK_SHIELD, UI_MARK_UNLIMITED, UI_MARKS},
};

static const enum ui_game_mark mark_pairs[][2] = {
  {UI_MARK_LIFE, UI_MARK_LIFE_LOST},
  {UI_MARK_STAR, UI_MARK_STAR_EMPTY},
  {UI_MARK_BUMPER, UI_MARK_BUMPER_USED},
  {UI_FENCE_MARK(0, UI_FENCE_HUD), UI_FENCE_MARK(0, UI_FENCE_HUD_WARN)},
  {UI_FENCE_MARK(1, UI_FENCE_HUD), UI_FENCE_MARK(1, UI_FENCE_HUD_WARN)},
  {UI_FENCE_MARK(2, UI_FENCE_HUD), UI_FENCE_MARK(2, UI_FENCE_HUD_WARN)},
  {UI_MARK_GAUGE_FRAME, UI_MARK_GAUGE_FILL},
  {UI_MARK_GAUGE_FILL, UI_MARK_GAUGE_MARKER},
};

static struct game_mark marks[UI_MARKS];
static struct game_mark drawn_unlimited;

static int marks_in_atlas(const enum ui_game_mark *order);
static void keep_mark(enum ui_game_mark mark, const struct ui_cover_picture *picture);
static int picture_fits(const struct ui_cover_picture *picture);
static int picture_shows(const struct ui_cover_picture *picture);
static void drop_unpaired_marks(void);
static int drop_one_unpaired_pair(void);
static void forget_mark(enum ui_game_mark mark);
static void draw_unlimited(int height);
static float unlimited_coverage(int x, int y, int width, int height);
static float distance_to_unlimited(float x, float y, int width, int height);
static float segment_distance(float x, float y, const float ends[4]);

void ui_game_marks_keep(int game, const struct ui_game_cover *sprites) {
  ui_game_marks_forget();
  if (game < 0 || game >= MARK_GAMES) return;
  const enum ui_game_mark *order = atlas_marks[game];
  const int count = marks_in_atlas(order);
  if (sprites->image_count < count) return;
  const int first = sprites->image_count - count;
  for (int i = 0; i < count; i++) keep_mark(order[i], &sprites->images[first + i]);
  drop_unpaired_marks();
}

void ui_game_marks_forget(void) {
  for (int mark = 0; mark < UI_MARKS; mark++) forget_mark((enum ui_game_mark)mark);
}

const lv_image_dsc_t *ui_game_mark(enum ui_game_mark mark) {
  return marks[mark].pixels ? &marks[mark].image : NULL;
}

const lv_image_dsc_t *ui_game_mark_unlimited(int height) {
  const lv_image_dsc_t *painted = ui_game_mark(UI_MARK_UNLIMITED);
  if (painted) return painted;
  if (height <= 0 || height > MARK_MOST_PX / DRAWN_UNLIMITED_WIDTH_SHARE) return NULL;
  if ((int)drawn_unlimited.image.header.h != height) draw_unlimited(height);
  return drawn_unlimited.pixels ? &drawn_unlimited.image : NULL;
}

static int marks_in_atlas(const enum ui_game_mark *order) {
  int count = 0;
  while (order[count] != UI_MARKS) count++;
  return count;
}

static void keep_mark(enum ui_game_mark mark, const struct ui_cover_picture *picture) {
  if (!picture_fits(picture) || !picture_shows(picture)) return;
  const size_t bytes = (size_t)picture->width * (size_t)picture->height * sizeof *picture->pixels;
  uint32_t *pixels = malloc(bytes);
  if (!pixels) return;
  memcpy(pixels, picture->pixels, bytes);
  marks[mark].pixels = pixels;
  ui_describe_argb(&marks[mark].image, pixels, picture->width, picture->height);
}

static int picture_fits(const struct ui_cover_picture *picture) {
  return picture->pixels && picture->width > 0 && picture->height > 0 &&
    picture->width <= MARK_MOST_PX && picture->height <= MARK_MOST_PX;
}

static int picture_shows(const struct ui_cover_picture *picture) {
  const size_t count = (size_t)picture->width * (size_t)picture->height;
  for (size_t i = 0; i < count; i++) {
    if (picture->pixels[i] >> 24) return 1;
  }
  return 0;
}

static void drop_unpaired_marks(void) {
  while (drop_one_unpaired_pair()) {
  }
}

static int drop_one_unpaired_pair(void) {
  for (size_t i = 0; i < sizeof mark_pairs / sizeof *mark_pairs; i++) {
    const enum ui_game_mark first = mark_pairs[i][0];
    const enum ui_game_mark second = mark_pairs[i][1];
    if (!ui_game_mark(first) == !ui_game_mark(second)) continue;
    forget_mark(first);
    forget_mark(second);
    return 1;
  }
  return 0;
}

static void forget_mark(enum ui_game_mark mark) {
  if (!marks[mark].pixels) return;
  lv_image_cache_drop(&marks[mark].image);
  free(marks[mark].pixels);
  memset(&marks[mark], 0, sizeof marks[mark]);
}

static void draw_unlimited(int height) {
  const int width = height * DRAWN_UNLIMITED_WIDTH_SHARE;
  uint32_t *pixels = malloc((size_t)width * (size_t)height * sizeof *pixels);
  if (!pixels) return;
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      const int alpha = (int)lroundf(unlimited_coverage(x, y, width, height) * FULL_ALPHA);
      pixels[y * width + x] = alpha ? (uint32_t)alpha << 24 | DRAWN_UNLIMITED_COLOUR : 0;
    }
  }
  if (drawn_unlimited.pixels) {
    lv_image_cache_drop(&drawn_unlimited.image);
    free(drawn_unlimited.pixels);
  }
  drawn_unlimited.pixels = pixels;
  ui_describe_argb(&drawn_unlimited.image, pixels, width, height);
}

static float unlimited_coverage(int x, int y, int width, int height) {
  const float half_stroke = (float)height * DRAWN_UNLIMITED_STROKE_SHARE / 2.0f;
  int hits = 0;
  for (int sy = 0; sy < DRAWN_UNLIMITED_SAMPLES; sy++) {
    for (int sx = 0; sx < DRAWN_UNLIMITED_SAMPLES; sx++) {
      const float px = (float)x + ((float)sx + 0.5f) / DRAWN_UNLIMITED_SAMPLES;
      const float py = (float)y + ((float)sy + 0.5f) / DRAWN_UNLIMITED_SAMPLES;
      if (distance_to_unlimited(px, py, width, height) <= half_stroke) hits++;
    }
  }
  return (float)hits / (DRAWN_UNLIMITED_SAMPLES * DRAWN_UNLIMITED_SAMPLES);
}

static float distance_to_unlimited(float x, float y, int width, int height) {
  const float half_stroke = (float)height * DRAWN_UNLIMITED_STROKE_SHARE / 2.0f;
  const float centre_x = (float)width / 2.0f;
  const float centre_y = (float)height / 2.0f;
  const float reach_x = centre_x - half_stroke;
  const float reach_y = centre_y - half_stroke;
  float nearest = (float)(width + height);
  for (int step = 0; step < DRAWN_UNLIMITED_STEPS; step++) {
    const float from = 2.0f * PI_F * (float)step / DRAWN_UNLIMITED_STEPS;
    const float to = 2.0f * PI_F * (float)(step + 1) / DRAWN_UNLIMITED_STEPS;
    const float ends[4] = {
      centre_x + reach_x * cosf(from), centre_y + reach_y * sinf(2.0f * from),
      centre_x + reach_x * cosf(to), centre_y + reach_y * sinf(2.0f * to),
    };
    const float distance = segment_distance(x, y, ends);
    if (distance < nearest) nearest = distance;
  }
  return nearest;
}

static float segment_distance(float x, float y, const float ends[4]) {
  const float dx = ends[2] - ends[0];
  const float dy = ends[3] - ends[1];
  const float length = dx * dx + dy * dy;
  const float t = length > 0.0f ? ((x - ends[0]) * dx + (y - ends[1]) * dy) / length : 0.0f;
  const float along = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
  const float nx = ends[0] + along * dx - x;
  const float ny = ends[1] + along * dy - y;
  return sqrtf(nx * nx + ny * ny);
}
