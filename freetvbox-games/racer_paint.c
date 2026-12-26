#include "racer_paint.h"

#include <math.h>
#include <stdint.h>

#define WHOLE 256
#define UNPAINTED 2

struct unpainted_part {
  float top;
  float bottom;
  struct sprite_span at_top;
  struct sprite_span at_bottom;
};

struct body_colour {
  uint32_t colour;
  int top_shift;
  int low_shift;
  int ratio_none;
  int ratio_from;
  int ratio_to;
  int ratio_end;
  int grey_end;
  int grey_from;
  uint32_t paints[RACER_PAINTS];
  struct unpainted_part unpainted[UNPAINTED];
};

struct row_part {
  int from;
  int to;
};

struct paint_change {
  const struct body_colour *body;
  int spread;
  int red;
  int green;
  int blue;
};

static const struct body_colour bodies[RACER_PAINTED_CARS] = {
  {.colour = 0x2886e6, .top_shift = 0, .low_shift = 16, .ratio_none = 38, .ratio_from = 72,
    .ratio_to = 190, .ratio_end = 236, .grey_end = 56, .grey_from = 90,
    .paints = {0x2886e6, 0xd8282e, 0xf2c01e, 0x9450dc},
    .unpainted = {{0.065f, 0.346f, {0.216f, 0.786f}, {0.16f, 0.838f}}}},
  {.colour = 0xf86e0e, .top_shift = 16, .low_shift = 0, .ratio_none = 20, .ratio_from = 50,
    .ratio_to = 170, .ratio_end = 196, .grey_end = 97, .grey_from = 128,
    .paints = {0xf86e0e, 0x2a7ce4, 0xcc2436, 0xa2d22c},
    .unpainted = {{0.41f, 0.605f, {0.026f, 0.097f}, {0.026f, 0.097f}},
      {0.41f, 0.605f, {0.903f, 0.974f}, {0.903f, 0.974f}}}},
};

static int channel(uint32_t pixel, int shift);
static uint32_t painted(uint32_t pixel, const struct paint_change *change);
static int body_share(int top, int middle, int low, const struct body_colour *body);
static int ramp(int value, int from, int to);
static int held(int value, int most);
static struct row_part unpainted_on_row(const struct unpainted_part *part, struct sprite_area area,
  int y);

void racer_paint_body(struct sprite_image *image, enum racer_painted_car car, int paint,
  struct sprite_area area) {
  if (paint <= 0 || paint >= RACER_PAINTS || !image->pixels) return;
  const struct body_colour *body = &bodies[car];
  const uint32_t from = body->colour;
  const uint32_t to = body->paints[paint];
  const struct paint_change change = {body,
    channel(from, body->top_shift) - channel(from, body->low_shift),
    channel(to, 16) - channel(from, 16), channel(to, 8) - channel(from, 8),
    channel(to, 0) - channel(from, 0)};
  for (int y = 0; y < image->height; y++) {
    uint32_t *row = image->pixels + (size_t)y * (size_t)image->width;
    struct row_part kept[UNPAINTED];
    for (int i = 0; i < UNPAINTED; i++) kept[i] = unpainted_on_row(&body->unpainted[i], area, y);
    for (int x = 0; x < image->width; x++) {
      if (!row[x] || (x >= kept[0].from && x < kept[0].to) ||
        (x >= kept[1].from && x < kept[1].to)) continue;
      row[x] = painted(row[x], &change);
    }
  }
}

static int channel(uint32_t pixel, int shift) {
  return (int)(pixel >> shift & 0xffU);
}

static uint32_t painted(uint32_t pixel, const struct paint_change *change) {
  const struct body_colour *body = change->body;
  const int top = channel(pixel, body->top_shift);
  const int low = channel(pixel, body->low_shift);
  const int share = body_share(top, channel(pixel, 8), low, body);
  if (!share) return pixel;
  const int amount = (top - low) * share / change->spread;
  const int alpha = (int)(pixel >> 24);
  const int red = held(channel(pixel, 16) + change->red * amount / WHOLE, alpha);
  const int green = held(channel(pixel, 8) + change->green * amount / WHOLE, alpha);
  const int blue = held(channel(pixel, 0) + change->blue * amount / WHOLE, alpha);
  return (pixel & SPRITE_OPAQUE) | (uint32_t)red << 16 | (uint32_t)green << 8 | (uint32_t)blue;
}

static int body_share(int top, int middle, int low, const struct body_colour *body) {
  const int spread = top - low;
  if (spread <= 0 || middle < low || middle > top) return 0;
  const int ratio = (middle - low) * WHOLE / spread;
  if (ratio <= body->ratio_none || ratio >= body->ratio_end) return 0;
  const int hue = ratio < body->ratio_from ? ramp(ratio, body->ratio_none, body->ratio_from)
    : WHOLE - ramp(ratio, body->ratio_to, body->ratio_end);
  return hue * ramp(spread * WHOLE / top, body->grey_end, body->grey_from) / WHOLE;
}

static int ramp(int value, int from, int to) {
  if (value <= from) return 0;
  return value >= to ? WHOLE : (value - from) * WHOLE / (to - from);
}

static int held(int value, int most) {
  return value < 0 ? 0 : value > most ? most : value;
}

static struct row_part unpainted_on_row(const struct unpainted_part *part, struct sprite_area area,
  int y) {
  const float down = ((float)y + 0.5f - area.y) / area.height;
  if (down < part->top || down >= part->bottom) return (struct row_part){0, 0};
  const float share = (down - part->top) / (part->bottom - part->top);
  const float from = part->at_top.from + (part->at_bottom.from - part->at_top.from) * share;
  const float to = part->at_top.to + (part->at_bottom.to - part->at_top.to) * share;
  return (struct row_part){(int)lroundf(area.x + from * area.width),
    (int)lroundf(area.x + to * area.width)};
}
