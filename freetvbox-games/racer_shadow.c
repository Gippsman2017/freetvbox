#include "racer_shadow.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef RACER_SHADOW_CAST_COVER
#define RACER_SHADOW_CAST_COVER 150.0f
#endif
#ifndef RACER_SHADOW_CONTACT_COVER
#define RACER_SHADOW_CONTACT_COVER 215.0f
#endif
#define FALL_SHARE 0.17f
#define DRIFT_SHARE 0.15f
#define BODY_DEPTH 0.08f
#define CONTACT_DEPTH 0.12f
#define THIN_CONTACT_DEPTH 0.015f
#define CONTACT_BELOW 0.035f
#define CAST_BLUR 0.035f
#define SOLID_SPREAD 2.0f
#define LEAP_BLUR 0.05f
#define CONTACT_BLUR 0.022f
#define FOOT_BAND 0.10f
#define SIDE_SHARE 0.3f
#define WRECK_COLUMN_SHARE 0.05f
#define SOLID_ALPHA 128
#define LEAP_SHRINK 0.3f
#define LEAP_PALE 0.4f
#define LEAP_DRIFT 0.05f
#define BESIDE_PAINTED 0.7f
#define LEVEL_FROM_STEP 1.4f
#define SMOOTH_BELOW_PX 160.0f
#define LINE_MOST 1024
#define FIXED_ONE 65536.0f
#define SHADOW_TONE 0x05080bU
#define CHANNEL_PAIR 0x00ff00ffU
#define EMPTY_STRIDE 16
#define FULL 255U

struct footing {
  int from;
  int to;
  float row;
  float slope;
};

struct softness {
  float across;
  float down;
};

struct canvas {
  float *cover;
  int width;
  int height;
  int margin;
  float top;
};

struct span {
  int from;
  int to;
};

struct row_pair {
  const uint8_t *above;
  const uint8_t *below;
  int width;
  uint32_t above_share;
  uint32_t below_share;
};

struct ground {
  uint8_t *cover;
  int *from;
  int *to;
  int width;
  int height;
  size_t pixels;
};

static struct ground ground;
static uint32_t tones[FULL + 1];

static int make_cast(struct racer_shadow_shape *shape, const struct sprite_image *image,
  const struct racer_shadow_form *form, const struct footing *footing, float lift);
static int make_contact(struct racer_shadow_shape *shape, const struct sprite_image *image,
  const struct footing *footing, float depth);
static int find_footing(const struct sprite_image *image, const struct racer_shadow_form *form,
  struct footing *footing);
static float footing_row(const struct footing *footing, float x);
static float foot_sink(const struct sprite_image *image, const struct racer_shadow_form *form,
  const struct footing *footing);
static int lowest_row(const struct sprite_image *image, int wreck, int x);
static int solid_rows(const struct sprite_image *image, int x);
static int casts(uint32_t pixel, int wreck);
static int canvas_open(struct canvas *canvas, const struct sprite_image *image, float top,
  float bottom, struct softness softness);
static void canvas_fill(struct canvas *canvas, int column, float from, float to);
static int canvas_finish(struct canvas *canvas, struct racer_shadow_shape *shape,
  struct softness softness, float most);
static int blur_radius(float blur);
static void blur_lines(float *cover, int count, int length, int step, int line_step, int radius);
static int make_levels(struct racer_shadow_shape *shape);
static int halve(struct racer_shadow_mask *out, const struct racer_shadow_mask *from);
static int find_spans(struct racer_shadow_mask *mask);
static float thickness(const struct sprite_image *image);
static void free_shape(struct racer_shadow_shape *shape);
static size_t shape_bytes(const struct racer_shadow_shape *shape);
static void stamp(const struct racer_shadow_shape *shape, struct racer_shadow_place place,
  float scale, float drift, int strength);
static void stamp_row(const struct racer_shadow_mask *mask, int row, int y, float left, float step,
  int strength);
static void stamp_smooth_row(const struct racer_shadow_mask *mask, float row, int y, float left,
  float step, int strength);
static struct span joined_span(const struct racer_shadow_mask *mask, int upper, int lower);
static uint32_t column_cover(const struct row_pair *pair, int column);
static const uint8_t *mask_row(const struct racer_shadow_mask *mask, int row);
static void widen_row(int y, int from, int to);
static int floor_of(float value);
static int ceiling_of(float value);
static int is_empty(const uint8_t *cover);
static uint32_t shaded(uint32_t below, uint32_t cover);

int racer_shadow_make(struct racer_shadow *shadow, const struct sprite_image *image,
  const struct racer_shadow_form *form) {
  memset(shadow, 0, sizeof *shadow);
  struct footing footing;
  if (!image || !image->pixels || !find_footing(image, form, &footing)) return 1;
  shadow->image_width = (float)image->width;
  shadow->drift = (float)image->height * DRIFT_SHARE;
  shadow->cast_count = form->leaps ? RACER_SHADOW_SOFT_STEPS : 1;
  int failed = 0;
  for (int step = 0; step < shadow->cast_count && !failed; step++) {
    const float lift = form->leaps ? (float)step / (RACER_SHADOW_SOFT_STEPS - 1) : form->lift;
    failed = make_cast(&shadow->cast[step], image, form, &footing, lift);
  }
  if (!failed && !form->painted_contact) {
    failed = make_contact(&shadow->contact, image, &footing,
      form->body == RACER_SHADOW_THIN ? THIN_CONTACT_DEPTH : CONTACT_DEPTH);
  }
  if (failed) racer_shadow_free(shadow);
  return failed;
}

void racer_shadow_free(struct racer_shadow *shadow) {
  free_shape(&shadow->contact);
  for (int step = 0; step < RACER_SHADOW_SOFT_STEPS; step++) free_shape(&shadow->cast[step]);
  memset(shadow, 0, sizeof *shadow);
}

size_t racer_shadow_bytes(const struct racer_shadow *shadow) {
  size_t bytes = shape_bytes(&shadow->contact);
  for (int step = 0; step < shadow->cast_count; step++) bytes += shape_bytes(&shadow->cast[step]);
  return bytes;
}

int racer_shadow_open(int width, int height) {
  racer_shadow_close();
  if (width <= 0 || height <= 0) return 1;
  ground.cover = calloc((size_t)width * (size_t)height, 1);
  ground.from = malloc((size_t)height * sizeof ground.from[0]);
  ground.to = calloc((size_t)height, sizeof ground.to[0]);
  if (!ground.cover || !ground.from || !ground.to) {
    racer_shadow_close();
    return 1;
  }
  ground.width = width;
  ground.height = height;
  for (int y = 0; y < height; y++) ground.from[y] = width;
  for (uint32_t cover = 0; cover <= FULL; cover++) {
    tones[cover] = sprite_premultiply(cover << 24 | SHADOW_TONE);
  }
  return 0;
}

void racer_shadow_close(void) {
  free(ground.cover);
  free(ground.from);
  free(ground.to);
  memset(&ground, 0, sizeof ground);
}

void racer_shadow_cast(const struct racer_shadow *shadow, const struct racer_shadow_place *place,
  const struct racer_shadow_light *light) {
  if (!shadow->cast_count || place->width < 1.0f) return;
  const float lift = fmaxf(0.0f, fminf(1.0f, place->lift));
  const float shrink = 1.0f - LEAP_SHRINK * lift;
  const float scale = place->width / shadow->image_width * shrink;
  const int step = (int)lroundf(lift * (float)(shadow->cast_count - 1));
  const int strength = (int)lroundf((float)light->strength * (1.0f - LEAP_PALE * lift));
  struct racer_shadow_place under = *place;
  under.width *= shrink;
  under.centre += light->drift * LEAP_DRIFT * lift * place->width;
  stamp(&shadow->cast[step], under, scale, light->drift * shadow->drift * scale, strength);
  if (lift <= 0 && shadow->contact.level_count) {
    stamp(&shadow->contact, under, scale, 0, light->strength);
  }
}

void racer_shadow_cast_bar(struct sprite_rect bar, int radius, int strength) {
  const float middle = (float)bar.height / 2;
  for (int row = 0; row < bar.height; row++) {
    const int y = bar.y + row;
    if (y < 0 || y >= ground.height) continue;
    const float edge = fminf((float)row, (float)(bar.height - 1 - row)) + 0.5f;
    const float round = fminf((float)radius, middle);
    const float into = edge < round ? round - edge : 0.0f;
    const int inset = (int)lroundf(round - sqrtf(fmaxf(0.0f, round * round - into * into)));
    const int from = bar.x + inset < 0 ? 0 : bar.x + inset;
    const int end = bar.x + bar.width - inset;
    const int to = end > ground.width ? ground.width : end;
    if (to <= from) continue;
    uint8_t *line = ground.cover + (size_t)y * (size_t)ground.width;
    for (int x = from; x < to; x++) line[x] = line[x] > strength ? line[x] : (uint8_t)strength;
    widen_row(y, from, to);
  }
}

void racer_shadow_clear_rows(int from, int to) {
  for (int y = from < 0 ? 0 : from; y < to && y < ground.height; y++) {
    if (ground.to[y] <= ground.from[y]) continue;
    memset(ground.cover + (size_t)y * (size_t)ground.width + ground.from[y], 0,
      (size_t)(ground.to[y] - ground.from[y]));
    ground.from[y] = ground.width;
    ground.to[y] = 0;
  }
}

void racer_shadow_lay(const struct sprite_frame *frame) {
  for (int y = 0; y < ground.height && y < frame->height; y++) {
    const uint8_t *cover = ground.cover + (size_t)y * (size_t)ground.width;
    uint32_t *line = frame->pixels + (size_t)y * (size_t)frame->stride;
    const int to = ground.to[y] < frame->width ? ground.to[y] : frame->width;
    int x = ground.from[y];
    while (x < to) {
      if (!cover[x]) {
        x += x + EMPTY_STRIDE <= to && is_empty(cover + x) ? EMPTY_STRIDE : 1;
        continue;
      }
      line[x] = shaded(line[x], cover[x]);
      ground.pixels++;
      x++;
    }
  }
  racer_shadow_clear_rows(0, ground.height);
}

size_t racer_shadow_take_pixel_count(void) {
  const size_t pixels = ground.pixels;
  ground.pixels = 0;
  return pixels;
}

static int make_cast(struct racer_shadow_shape *shape, const struct sprite_image *image,
  const struct racer_shadow_form *form, const struct footing *footing, float lift) {
  const float unit = thickness(image);
  const float blur = unit * (CAST_BLUR + LEAP_BLUR * lift);
  const struct softness softness = {form->body == RACER_SHADOW_SOLID ? blur * SOLID_SPREAD : blur,
    blur};
  const float depth = form->body == RACER_SHADOW_SOLID ? unit * BODY_DEPTH : 0.0f;
  const float sink = foot_sink(image, form, footing);
  const float tilt = fabsf(footing->slope) * (float)image->width / 2;
  struct canvas canvas;
  const float top = footing->row + sink - depth - tilt;
  const float bottom = footing->row + sink + (float)image->height * FALL_SHARE + tilt;
  if (canvas_open(&canvas, image, top, bottom, softness)) return 1;
  const int least = form->wreck ? (int)((float)image->height * WRECK_COLUMN_SHARE) : 0;
  for (int x = 0; x < image->width; x++) {
    const float foot = footing_row(footing, (float)x);
    int count = 0;
    int highest = -1;
    for (int y = 0; y < image->height; y++) {
      const uint32_t pixel = image->pixels[(size_t)y * (size_t)image->width + (size_t)x];
      if (!casts(pixel, form->wreck)) continue;
      count++;
      if (highest < 0) highest = y;
      if (form->body == RACER_SHADOW_SOLID) continue;
      const float down = foot + sink + fmaxf(0.0f, foot - (float)y) * FALL_SHARE;
      canvas_fill(&canvas, x, down - FALL_SHARE, down + FALL_SHARE);
    }
    if (form->body == RACER_SHADOW_THIN || count <= least) continue;
    canvas_fill(&canvas, x, foot + sink - fminf(depth, (float)count),
      foot + sink + fmaxf(0.0f, foot - (float)highest) * FALL_SHARE);
  }
  const float beside = form->painted_contact ? BESIDE_PAINTED : 1.0f;
  const float most = RACER_SHADOW_CAST_COVER * beside * (1.0f - LEAP_PALE * form->lift);
  if (canvas_finish(&canvas, shape, softness, most)) return 1;
  shape->above = (float)image->height - canvas.top;
  shape->left = (float)canvas.margin;
  shape->reach = (float)canvas.margin;
  return 0;
}

static int make_contact(struct racer_shadow_shape *shape, const struct sprite_image *image,
  const struct footing *footing, float depth) {
  const float unit = thickness(image);
  const struct softness softness = {unit * CONTACT_BLUR, unit * CONTACT_BLUR};
  const float tilt = fabsf(footing->slope) * (float)image->width / 2;
  struct canvas canvas;
  if (canvas_open(&canvas, image, footing->row - unit * depth - tilt,
    footing->row + unit * CONTACT_BELOW + tilt, softness)) return 1;
  for (int x = footing->from; x <= footing->to; x++) {
    const float foot = footing_row(footing, (float)x);
    const float raised = fminf(unit * depth, (float)solid_rows(image, x));
    canvas_fill(&canvas, x, foot - raised, foot + unit * CONTACT_BELOW);
  }
  if (canvas_finish(&canvas, shape, softness, RACER_SHADOW_CONTACT_COVER)) return 1;
  shape->above = (float)image->height - canvas.top;
  shape->left = (float)canvas.margin;
  return 0;
}

static int find_footing(const struct sprite_image *image, const struct racer_shadow_form *form,
  struct footing *footing) {
  int bottom = -1;
  for (int x = 0; x < image->width; x++) {
    const int low = lowest_row(image, form->wreck, x);
    if (low > bottom) bottom = low;
  }
  if (bottom < 0) return 0;
  const int near = bottom - (int)lroundf(thickness(image) * FOOT_BAND);
  footing->from = image->width;
  footing->to = -1;
  for (int x = 0; x < image->width; x++) {
    if (lowest_row(image, form->wreck, x) < near) continue;
    if (x < footing->from) footing->from = x;
    footing->to = x;
  }
  const int side = (int)((float)(footing->to - footing->from) * SIDE_SHARE);
  int left_low = 0;
  int right_low = 0;
  for (int i = 0; i <= side; i++) {
    const int left = lowest_row(image, form->wreck, footing->from + i);
    const int right = lowest_row(image, form->wreck, footing->to - i);
    if (left > left_low) left_low = left;
    if (right > right_low) right_low = right;
  }
  const float span = fmaxf(1.0f, (float)(footing->to - footing->from - side));
  const int level = form->wreck || side < 2;
  footing->slope = level ? 0.0f : (float)(right_low - left_low) / span;
  footing->row = level ? (float)(bottom + 1) : (float)(left_low + right_low) / 2 + 1 +
    footing->slope * ((float)image->width / 2 - (float)(footing->from + footing->to) / 2);
  return 1;
}

static float footing_row(const struct footing *footing, float x) {
  return footing->row + footing->slope * (x - (float)(footing->from + footing->to) / 2);
}

static float foot_sink(const struct sprite_image *image, const struct racer_shadow_form *form,
  const struct footing *footing) {
  return form->foot > 0 ? (float)image->height * form->foot - footing->row : 0.0f;
}

static int lowest_row(const struct sprite_image *image, int wreck, int x) {
  for (int y = image->height - 1; y >= 0; y--) {
    if (casts(image->pixels[(size_t)y * (size_t)image->width + (size_t)x], wreck)) return y;
  }
  return -1;
}

static int solid_rows(const struct sprite_image *image, int x) {
  int rows = 0;
  for (int y = 0; y < image->height; y++) {
    rows += casts(image->pixels[(size_t)y * (size_t)image->width + (size_t)x], 0);
  }
  return rows;
}

static int casts(uint32_t pixel, int wreck) {
  if (pixel >> 24 < SOLID_ALPHA) return 0;
  if (!wreck) return 1;
  const int red = (int)(pixel >> 16 & FULL);
  const int green = (int)(pixel >> 8 & FULL);
  const int blue = (int)(pixel & FULL);
  return green > 50 && green > red + 24 && blue > red + 10;
}

static int canvas_open(struct canvas *canvas, const struct sprite_image *image, float top,
  float bottom, struct softness softness) {
  canvas->margin = 2 * blur_radius(fmaxf(softness.across, softness.down)) + 2;
  canvas->top = floorf(top) - (float)canvas->margin;
  canvas->width = image->width + 2 * canvas->margin;
  canvas->height = (int)ceilf(bottom - canvas->top) + canvas->margin;
  canvas->cover = calloc((size_t)canvas->width * (size_t)canvas->height, sizeof(float));
  return !canvas->cover;
}

static void canvas_fill(struct canvas *canvas, int column, float from, float to) {
  const float top = from - canvas->top;
  const float bottom = to - canvas->top;
  for (int y = (int)floorf(top); y < (int)ceilf(bottom); y++) {
    if (y < 0 || y >= canvas->height) continue;
    const float share = fminf((float)y + 1, bottom) - fmaxf((float)y, top);
    float *cover = &canvas->cover[(size_t)y * (size_t)canvas->width +
      (size_t)(column + canvas->margin)];
    *cover = fminf(1.0f, *cover + share);
  }
}

static int blur_radius(float blur) {
  return (int)lroundf(fmaxf(1.0f, blur));
}

static int canvas_finish(struct canvas *canvas, struct racer_shadow_shape *shape,
  struct softness softness, float most) {
  for (int pass = 0; pass < 2; pass++) {
    blur_lines(canvas->cover, canvas->height, canvas->width, 1, canvas->width,
      blur_radius(softness.across));
    blur_lines(canvas->cover, canvas->width, canvas->height, canvas->width, 1,
      blur_radius(softness.down));
  }
  const size_t count = (size_t)canvas->width * (size_t)canvas->height;
  struct racer_shadow_mask *mask = &shape->levels[0];
  *mask = (struct racer_shadow_mask){malloc(count), NULL, canvas->width, canvas->height};
  if (mask->cover) {
    for (size_t i = 0; i < count; i++) {
      mask->cover[i] = (uint8_t)lroundf(most * fmaxf(0.0f, fminf(1.0f, canvas->cover[i])));
    }
  }
  free(canvas->cover);
  shape->level_count = 1;
  return !mask->cover || find_spans(mask) || make_levels(shape);
}

static void blur_lines(float *cover, int count, int length, int step, int line_step, int radius) {
  const float share = 1.0f / (float)(2 * radius + 1);
  float line[LINE_MOST];
  if (length > (int)(sizeof line / sizeof line[0])) return;
  for (int i = 0; i < count; i++) {
    float *first = cover + (size_t)i * (size_t)line_step;
    for (int k = 0; k < length; k++) line[k] = first[(size_t)k * (size_t)step];
    float sum = 0;
    for (int k = 0; k <= radius && k < length; k++) sum += line[k];
    for (int k = 0; k < length; k++) {
      first[(size_t)k * (size_t)step] = sum * share;
      if (k + radius + 1 < length) sum += line[k + radius + 1];
      if (k - radius >= 0) sum -= line[k - radius];
    }
  }
}

static int make_levels(struct racer_shadow_shape *shape) {
  while (shape->level_count < RACER_SHADOW_LEVELS) {
    const struct racer_shadow_mask *last = &shape->levels[shape->level_count - 1];
    if (last->width < 8 || last->height < 4) return 0;
    if (halve(&shape->levels[shape->level_count], last)) return 1;
    shape->level_count++;
  }
  return 0;
}

static int halve(struct racer_shadow_mask *out, const struct racer_shadow_mask *from) {
  out->width = (from->width + 1) / 2;
  out->height = (from->height + 1) / 2;
  out->cover = malloc((size_t)out->width * (size_t)out->height);
  if (!out->cover) return 1;
  for (int y = 0; y < out->height; y++) {
    for (int x = 0; x < out->width; x++) {
      int sum = 2;
      for (int part = 0; part < 4; part++) {
        const int across = 2 * x + part % 2;
        const int down = 2 * y + part / 2;
        if (across < from->width && down < from->height) {
          sum += from->cover[(size_t)down * (size_t)from->width + (size_t)across];
        }
      }
      out->cover[(size_t)y * (size_t)out->width + (size_t)x] = (uint8_t)(sum / 4);
    }
  }
  return find_spans(out);
}

static int find_spans(struct racer_shadow_mask *mask) {
  mask->spans = calloc((size_t)mask->height * 2, sizeof mask->spans[0]);
  if (!mask->spans) return 1;
  for (int y = 0; y < mask->height; y++) {
    const uint8_t *cover = mask->cover + (size_t)y * (size_t)mask->width;
    int from = 0;
    int to = mask->width;
    while (from < to && !cover[from]) from++;
    while (to > from && !cover[to - 1]) to--;
    mask->spans[2 * y] = (uint16_t)from;
    mask->spans[2 * y + 1] = (uint16_t)to;
  }
  return 0;
}

static float thickness(const struct sprite_image *image) {
  return (float)(image->width < image->height ? image->width : image->height);
}

static void free_shape(struct racer_shadow_shape *shape) {
  for (int level = 0; level < RACER_SHADOW_LEVELS; level++) {
    free(shape->levels[level].cover);
    free(shape->levels[level].spans);
  }
  memset(shape, 0, sizeof *shape);
}

static size_t shape_bytes(const struct racer_shadow_shape *shape) {
  size_t bytes = 0;
  for (int level = 0; level < shape->level_count; level++) {
    bytes += (size_t)shape->levels[level].width * (size_t)shape->levels[level].height;
  }
  return bytes;
}

static void stamp(const struct racer_shadow_shape *shape, struct racer_shadow_place place,
  float scale, float drift, int strength) {
  int level = 0;
  float step = 1.0f / scale;
  while (step > LEVEL_FROM_STEP && level + 1 < shape->level_count) {
    step /= 2;
    level++;
  }
  const struct racer_shadow_mask *mask = &shape->levels[level];
  const float top = place.ground - shape->above * scale;
  const float rows = (float)mask->height / step;
  const float across = place.centre - place.width / 2 - shape->left * scale;
  const float edge = shape->reach * scale;
  const float slide = drift / fmaxf(1.0f, rows - 2 * edge);
  for (int y = floor_of(top) - 1; y < ceiling_of(top + rows) + 1; y++) {
    if (y < 0 || y >= ground.height) continue;
    const float down = (float)y + 0.5f - top;
    const float along = fmaxf(0.0f, fminf(rows - 2 * edge, down - edge));
    if (place.width < SMOOTH_BELOW_PX) {
      stamp_smooth_row(mask, down * step - 0.5f, y, across + slide * along, step, strength);
      continue;
    }
    const int row = floor_of(down * step);
    if (row < 0 || row >= mask->height) continue;
    stamp_row(mask, row, y, across + slide * along, step, strength);
  }
}

static void stamp_row(const struct racer_shadow_mask *mask, int row, int y, float left, float step,
  int strength) {
  const uint16_t *span = mask->spans + 2 * row;
  if (span[1] <= span[0]) return;
  const int first = ceiling_of(left + (float)span[0] / step - 0.5f);
  const int last = ceiling_of(left + (float)span[1] / step - 0.5f);
  const int from = first < 0 ? 0 : first;
  const int to = last > ground.width ? ground.width : last;
  if (to <= from) return;
  const uint8_t *source = mask->cover + (size_t)row * (size_t)mask->width;
  uint8_t *line = ground.cover + (size_t)y * (size_t)ground.width;
  const int32_t stride = (int32_t)lroundf(step * FIXED_ONE);
  int32_t place = (int32_t)(((float)from + 0.5f - left) * step * FIXED_ONE);
  const int32_t end = (int32_t)mask->width << 16;
  for (int x = from; x < to && place < end; x++, place += stride) {
    const uint32_t cover = (uint32_t)source[place >> 16] * (uint32_t)strength >> 8;
    if (cover > line[x]) line[x] = (uint8_t)cover;
  }
  widen_row(y, from, to);
}

static void stamp_smooth_row(const struct racer_shadow_mask *mask, float row, int y, float left,
  float step, int strength) {
  const int upper = floor_of(row);
  const struct span span = joined_span(mask, upper, upper + 1);
  if (span.to <= span.from) return;
  const float down = row - (float)upper;
  const struct row_pair pair = {mask_row(mask, upper), mask_row(mask, upper + 1), mask->width,
    (uint32_t)((1.0f - down) * (float)strength), (uint32_t)(down * (float)strength)};
  const int first = floor_of(left + ((float)span.from - 0.5f) / step);
  const int last = ceiling_of(left + ((float)span.to + 0.5f) / step);
  const int from = first < 0 ? 0 : first;
  const int to = last > ground.width ? ground.width : last;
  if (to <= from) return;
  uint8_t *line = ground.cover + (size_t)y * (size_t)ground.width;
  const int32_t stride = (int32_t)lroundf(step * FIXED_ONE);
  int32_t place = floor_of((((float)from + 0.5f - left) * step - 0.5f) * FIXED_ONE);
  for (int x = from; x < to; x++, place += stride) {
    const int column = place >> 16;
    const uint32_t across = (uint32_t)place >> 8 & FULL;
    const uint32_t cover = (column_cover(&pair, column) * (FULL + 1 - across) +
      column_cover(&pair, column + 1) * across) >> 16;
    if (cover > line[x]) line[x] = (uint8_t)cover;
  }
  widen_row(y, from, to);
}

static struct span joined_span(const struct racer_shadow_mask *mask, int upper, int lower) {
  struct span joined = {mask->width, 0};
  for (int row = upper; row <= lower; row++) {
    if (row < 0 || row >= mask->height) continue;
    const uint16_t *span = mask->spans + 2 * row;
    if (span[1] <= span[0]) continue;
    joined.from = span[0] < joined.from ? span[0] : joined.from;
    joined.to = span[1] > joined.to ? span[1] : joined.to;
  }
  return joined;
}

static uint32_t column_cover(const struct row_pair *pair, int column) {
  if (column < 0 || column >= pair->width) return 0;
  return pair->above[column] * pair->above_share + pair->below[column] * pair->below_share;
}

static const uint8_t *mask_row(const struct racer_shadow_mask *mask, int row) {
  static const uint8_t blank[LINE_MOST];
  return row >= 0 && row < mask->height ? mask->cover + (size_t)row * (size_t)mask->width : blank;
}

static void widen_row(int y, int from, int to) {
  if (from < ground.from[y]) ground.from[y] = from;
  if (to > ground.to[y]) ground.to[y] = to;
}

static int floor_of(float value) {
  const int whole = (int)value;
  return whole - ((float)whole > value);
}

static int ceiling_of(float value) {
  return -floor_of(-value);
}

static int is_empty(const uint8_t *cover) {
  uint32_t words[EMPTY_STRIDE / sizeof(uint32_t)];
  memcpy(words, cover, sizeof words);
  return !(words[0] | words[1] | words[2] | words[3]);
}

static uint32_t shaded(uint32_t below, uint32_t cover) {
  const uint32_t keep = FULL + 1 - cover;
  const uint32_t red_blue = (below & CHANNEL_PAIR) * keep >> 8 & CHANNEL_PAIR;
  const uint32_t green = (below >> 8 & FULL) * keep & 0xff00U;
  return (tones[cover] + red_blue + green) | SPRITE_OPAQUE;
}
