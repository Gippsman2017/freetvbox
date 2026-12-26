#include "ui_snake_bumper.h"

#include <math.h>

#define SAMPLES 4
#define GLYPH_SHARE 0.8f
#define CAP_SHARE 0.26f
#define BASE_SHARE 0.14f
#define BASE_INSET 0.08f
#define COIL_SHARE 0.3f
#define COIL_TURNS 5
#define LINE_SHARE 0.12f
#define FULL_ALPHA 255

struct glyph {
  float centre;
  float width;
  float height;
};

static float coverage(struct glyph glyph, int x, int y);
static int inside_glyph(struct glyph glyph, float x, float y);
static int inside_rounded(float x, float y, const float box[4], float radius);
static int near_coil(struct glyph glyph, float x, float y);
static float segment_distance(float x, float y, const float ends[4]);

static const struct snake_bump_frame frames[SNAKE_BUMP_FRAMES] = {
  {0.9f, 1.1f},
  {0.7f, 1.3f},
  {1.25f, 0.8f},
};

static const struct snake_bump_spark sparks[SNAKE_BUMP_FRAMES][SNAKE_BUMP_SPARKS] = {
  {{120.0f, 0.07f, 0.23f}, {145.0f, 0.07f, 0.27f}, {170.0f, 0.07f, 0.23f}},
  {{115.0f, 0.27f, 0.6f}, {140.0f, 0.3f, 0.67f}, {165.0f, 0.27f, 0.6f}},
  {{125.0f, 0.73f, 0.77f}, {145.0f, 0.75f, 0.79f}, {160.0f, 0.77f, 0.8f}},
};

void snake_bumper_glyph(uint32_t *pixels, int width, int height, uint32_t colour) {
  const struct glyph glyph = {(float)width / 2.0f, (float)height * GLYPH_SHARE, (float)height};
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      const int alpha = (int)lroundf(coverage(glyph, x, y) * FULL_ALPHA);
      pixels[y * width + x] = alpha ? (uint32_t)alpha << 24 | (colour & 0xffffffU) : 0;
    }
  }
}

struct snake_bump_frame snake_bump_frame(int frame) {
  return frames[frame];
}

const struct snake_bump_spark *snake_bump_sparks(int frame) {
  return sparks[frame];
}

static float coverage(struct glyph glyph, int x, int y) {
  int hits = 0;
  for (int sy = 0; sy < SAMPLES; sy++) {
    for (int sx = 0; sx < SAMPLES; sx++) {
      const float px = (float)x + ((float)sx + 0.5f) / SAMPLES;
      const float py = (float)y + ((float)sy + 0.5f) / SAMPLES;
      hits += inside_glyph(glyph, px, py);
    }
  }
  return (float)hits / (SAMPLES * SAMPLES);
}

static int inside_glyph(struct glyph glyph, float x, float y) {
  const float half = glyph.width / 2.0f;
  const float cap = glyph.height * CAP_SHARE;
  const float base = glyph.height * BASE_SHARE;
  const float cap_box[4] = {glyph.centre - half, 0.0f, glyph.centre + half, cap};
  const float inset = glyph.width * BASE_INSET;
  const float base_box[4] = {glyph.centre - half + inset, glyph.height - base,
    glyph.centre + half - inset, glyph.height};
  return inside_rounded(x, y, cap_box, cap / 2.0f) ||
    inside_rounded(x, y, base_box, base / 2.0f) || near_coil(glyph, x, y);
}

static int inside_rounded(float x, float y, const float box[4], float radius) {
  if (x < box[0] || x > box[2] || y < box[1] || y > box[3]) return 0;
  const float nearest_x = fminf(fmaxf(x, box[0] + radius), box[2] - radius);
  const float nearest_y = fminf(fmaxf(y, box[1] + radius), box[3] - radius);
  const float dx = x - nearest_x;
  const float dy = y - nearest_y;
  return dx * dx + dy * dy <= radius * radius;
}

static int near_coil(struct glyph glyph, float x, float y) {
  const float top = glyph.height * CAP_SHARE;
  const float bottom = glyph.height * (1.0f - BASE_SHARE);
  const float swing = glyph.width * COIL_SHARE;
  const float reach = glyph.height * LINE_SHARE / 2.0f;
  float from_x = glyph.centre;
  float from_y = top;
  for (int turn = 1; turn <= COIL_TURNS; turn++) {
    const float to_x = turn == COIL_TURNS ? glyph.centre
      : glyph.centre + (turn % 2 ? -swing : swing);
    const float to_y = top + (bottom - top) * (float)turn / COIL_TURNS;
    const float ends[4] = {from_x, from_y, to_x, to_y};
    if (segment_distance(x, y, ends) <= reach) return 1;
    from_x = to_x;
    from_y = to_y;
  }
  return 0;
}

static float segment_distance(float x, float y, const float ends[4]) {
  const float dx = ends[2] - ends[0];
  const float dy = ends[3] - ends[1];
  const float length = dx * dx + dy * dy;
  const float t = length > 0.0f
    ? fminf(fmaxf(((x - ends[0]) * dx + (y - ends[1]) * dy) / length, 0.0f), 1.0f) : 0.0f;
  return hypotf(x - ends[0] - t * dx, y - ends[1] - t * dy);
}
