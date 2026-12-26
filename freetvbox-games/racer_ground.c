#include "racer_ground.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "jpeg_decode.h"
#include "ui_racer_look.h"

#define TILE_LEVELS 6
#define TILE_SIZE 768
#define TILE_SMALLEST 24
#define TILE_PX_PER_HALF 260.0f
#define FADE_SHARE 0.12f
#define WEIGHT_ONE 256
#define SHARE_LEAST 0.001f
#define DOWN_TAPS 4
#define ROW_LEAST 256

enum plane_state { PLANE_EMPTY, PLANE_BUILDING, PLANE_READY };

struct tile {
  int ready;
  int count;
  struct sprite_image levels[TILE_LEVELS];
  uint32_t mean;
};

struct plane {
  enum plane_state state;
  struct racer_ground_key key;
  uint32_t *phases[RACER_GROUND_PHASES];
};

struct row_shape {
  float share;
  float half;
  int period;
  int length;
  size_t offset;
};

struct ground {
  struct racer_ground_view view;
  int top;
  int rows;
  struct row_shape *shapes;
  size_t pixels_a_phase;
  struct tile tiles[RACER_LANDS];
  struct plane planes[RACER_GROUND_SLOTS];
  struct racer_ground_key wanted[RACER_GROUND_SLOTS];
  int wanted_count;
};

static struct ground ground;
static pthread_mutex_t ground_lock = PTHREAD_MUTEX_INITIALIZER;

static int shape_rows(void);
static int make_levels(struct tile *tile, uint32_t *pixels, int width, int height);
static int halve(struct sprite_image *out, const struct sprite_image *from);
static uint32_t mean_of(const struct sprite_image *image);
static int find_plane(struct racer_ground_key key, enum plane_state state);
static int missing_key(struct racer_ground_key *key);
static int is_wanted(struct racer_ground_key key);
static int free_slot(void);
static void free_plane(struct plane *plane);
static int build_phases(struct racer_ground_key key, uint32_t **phases);
static void build_row(const struct tile *tile, struct racer_ground_key key, int row, int phase,
  uint32_t *out);
static uint32_t sample(const struct sprite_image *image, float u, float v);
static uint32_t sample_down(const struct sprite_image *image, float u, float v, float spread,
  int taps);
static uint32_t lerp(uint32_t a, uint32_t b, int weight);
static int wrap(int value, int size);
static uint32_t lit(uint32_t colour, int light);

int racer_ground_start(const struct racer_ground_view *view) {
  racer_ground_stop();
  ground.view = *view;
  return shape_rows();
}

int racer_ground_load_tile(int land, const uint8_t *bytes, size_t size) {
  if (land < 0 || land >= RACER_LANDS || !bytes || !size) return 1;
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(bytes, size, &pixels, &width, &height)) return 1;
  if (width != TILE_SIZE || height != TILE_SIZE) {
    free(pixels);
    return 1;
  }
  struct tile *tile = &ground.tiles[land];
  if (make_levels(tile, pixels, width, height)) return 1;
  tile->mean = mean_of(&tile->levels[tile->count - 1]);
  __atomic_store_n(&tile->ready, 1, __ATOMIC_RELEASE);
  return 0;
}

void racer_ground_want(const struct racer_ground_key *keys, int count) {
  pthread_mutex_lock(&ground_lock);
  ground.wanted_count = count < RACER_GROUND_SLOTS ? count : RACER_GROUND_SLOTS;
  memcpy(ground.wanted, keys, (size_t)ground.wanted_count * sizeof keys[0]);
  pthread_mutex_unlock(&ground_lock);
}

int racer_ground_build_next(void) {
  struct racer_ground_key key;
  pthread_mutex_lock(&ground_lock);
  const int slot = missing_key(&key) ? free_slot() : -1;
  if (slot >= 0) {
    free_plane(&ground.planes[slot]);
    ground.planes[slot] = (struct plane){PLANE_BUILDING, key, {0}};
  }
  pthread_mutex_unlock(&ground_lock);
  if (slot < 0) return 0;
  uint32_t *phases[RACER_GROUND_PHASES] = {0};
  const int failed = build_phases(key, phases);
  pthread_mutex_lock(&ground_lock);
  struct plane *plane = &ground.planes[slot];
  memcpy(plane->phases, phases, sizeof phases);
  plane->state = failed ? PLANE_EMPTY : PLANE_READY;
  if (failed) free_plane(plane);
  pthread_mutex_unlock(&ground_lock);
  return !failed;
}

int racer_ground_pending(void) {
  struct racer_ground_key key;
  pthread_mutex_lock(&ground_lock);
  int pending = missing_key(&key);
  for (int slot = 0; slot < RACER_GROUND_SLOTS && !pending; slot++) {
    pending = ground.planes[slot].state == PLANE_BUILDING;
  }
  pthread_mutex_unlock(&ground_lock);
  return pending;
}

void racer_ground_lock(void) {
  pthread_mutex_lock(&ground_lock);
}

void racer_ground_unlock(void) {
  pthread_mutex_unlock(&ground_lock);
}

int racer_ground_row(struct racer_ground_key key, float travelled, int row,
  struct racer_ground_row *out) {
  const int index = row - ground.top;
  if (index < 0 || index >= ground.rows) return 0;
  const int slot = find_plane(key, PLANE_READY);
  if (slot < 0) return 0;
  const float step = RACER_GROUND_PERIOD_METRES / RACER_GROUND_PHASES;
  const int phase = (int)(fmodf(travelled, RACER_GROUND_PERIOD_METRES) / step) %
    RACER_GROUND_PHASES;
  const struct row_shape *shape = &ground.shapes[index];
  *out = (struct racer_ground_row){ground.planes[slot].phases[phase] + shape->offset,
    shape->length};
  return 1;
}

void racer_ground_put(const struct racer_ground_row *row, uint32_t *line,
  struct racer_ground_span span) {
  int at = wrap(span.from - span.origin, row->length);
  for (int x = span.from; x < span.to;) {
    const int count = row->length - at < span.to - x ? row->length - at : span.to - x;
    memcpy(line + x, row->pixels + at, (size_t)count * sizeof line[0]);
    x += count;
    at = 0;
  }
}

uint32_t racer_ground_mean(struct racer_ground_key key) {
  const struct tile *tile = &ground.tiles[key.land];
  const int ready = __atomic_load_n(&tile->ready, __ATOMIC_ACQUIRE);
  return ready ? lit(tile->mean, key.light) : 0;
}

size_t racer_ground_bytes(void) {
  return ground.pixels_a_phase * RACER_GROUND_PHASES * RACER_GROUND_SLOTS * sizeof(uint32_t);
}

void racer_ground_stop(void) {
  pthread_mutex_lock(&ground_lock);
  for (int slot = 0; slot < RACER_GROUND_SLOTS; slot++) free_plane(&ground.planes[slot]);
  for (int land = 0; land < RACER_LANDS; land++) {
    for (int level = 0; level < TILE_LEVELS; level++) {
      sprite_image_free(&ground.tiles[land].levels[level]);
    }
  }
  free(ground.shapes);
  memset(&ground, 0, sizeof ground);
  pthread_mutex_unlock(&ground_lock);
}

static int shape_rows(void) {
  const struct racer_ground_view *view = &ground.view;
  ground.top = (int)lroundf(view->horizon);
  ground.rows = view->height - ground.top;
  if (ground.rows <= 0) return 1;
  ground.shapes = calloc((size_t)ground.rows, sizeof ground.shapes[0]);
  if (!ground.shapes) return 1;
  size_t offset = 0;
  for (int row = 0; row < ground.rows; row++) {
    const float y = (float)(ground.top + row) + 0.5f;
    const float share = fmaxf(SHARE_LEAST, (y - view->horizon) /
      ((float)view->height - view->horizon));
    const float half = view->road_half * share;
    const int period = (int)fmaxf(1.0f, roundf(half * (float)TILE_SIZE / TILE_PX_PER_HALF));
    const int length = period * ((ROW_LEAST + period - 1) / period);
    ground.shapes[row] = (struct row_shape){share, half, period, length, offset};
    offset += (size_t)length;
  }
  ground.pixels_a_phase = offset;
  return 0;
}

static int make_levels(struct tile *tile, uint32_t *pixels, int width, int height) {
  tile->levels[0] = (struct sprite_image){pixels, width, height, 1, NULL, NULL};
  tile->count = 1;
  while (tile->count < TILE_LEVELS && tile->levels[tile->count - 1].width / 2 >= TILE_SMALLEST) {
    if (halve(&tile->levels[tile->count], &tile->levels[tile->count - 1])) return 1;
    tile->count++;
  }
  return 0;
}

static int halve(struct sprite_image *out, const struct sprite_image *from) {
  if (sprite_image_make(out, from->width / 2, from->height / 2)) return 1;
  for (int y = 0; y < out->height; y++) {
    const uint32_t *upper = from->pixels + (size_t)(2 * y) * (size_t)from->width;
    const uint32_t *lower = upper + from->width;
    for (int x = 0; x < out->width; x++) {
      const uint32_t top = lerp(upper[2 * x], upper[2 * x + 1], WEIGHT_ONE / 2);
      const uint32_t bottom = lerp(lower[2 * x], lower[2 * x + 1], WEIGHT_ONE / 2);
      out->pixels[(size_t)y * (size_t)out->width + (size_t)x] = lerp(top, bottom,
        WEIGHT_ONE / 2) | SPRITE_OPAQUE;
    }
  }
  out->opaque = 1;
  return 0;
}

static uint32_t mean_of(const struct sprite_image *image) {
  uint64_t sums[3] = {0};
  const size_t count = (size_t)image->width * (size_t)image->height;
  for (size_t i = 0; i < count; i++) {
    for (int c = 0; c < 3; c++) sums[c] += image->pixels[i] >> (16 - 8 * c) & 0xffU;
  }
  uint32_t mean = 0;
  for (int c = 0; c < 3; c++) mean |= (uint32_t)(sums[c] / count) << (16 - 8 * c);
  return mean;
}

static int find_plane(struct racer_ground_key key, enum plane_state state) {
  for (int slot = 0; slot < RACER_GROUND_SLOTS; slot++) {
    const struct plane *plane = &ground.planes[slot];
    const int same = plane->key.land == key.land && plane->key.light == key.light;
    if (plane->state == state && same) return slot;
  }
  return -1;
}

static int missing_key(struct racer_ground_key *key) {
  for (int i = 0; i < ground.wanted_count; i++) {
    const struct racer_ground_key wanted = ground.wanted[i];
    const int has = find_plane(wanted, PLANE_READY) >= 0 || find_plane(wanted, PLANE_BUILDING) >= 0;
    if (has || !__atomic_load_n(&ground.tiles[wanted.land].ready, __ATOMIC_ACQUIRE)) continue;
    *key = wanted;
    return 1;
  }
  return 0;
}

static int is_wanted(struct racer_ground_key key) {
  for (int i = 0; i < ground.wanted_count; i++) {
    if (ground.wanted[i].land == key.land && ground.wanted[i].light == key.light) return 1;
  }
  return 0;
}

static int free_slot(void) {
  for (int slot = 0; slot < RACER_GROUND_SLOTS; slot++) {
    if (ground.planes[slot].state == PLANE_EMPTY) return slot;
  }
  for (int slot = 0; slot < RACER_GROUND_SLOTS; slot++) {
    const struct plane *plane = &ground.planes[slot];
    if (plane->state == PLANE_READY && !is_wanted(plane->key)) return slot;
  }
  return -1;
}

static void free_plane(struct plane *plane) {
  for (int phase = 0; phase < RACER_GROUND_PHASES; phase++) free(plane->phases[phase]);
  memset(plane, 0, sizeof *plane);
}

static int build_phases(struct racer_ground_key key, uint32_t **phases) {
  const struct tile *tile = &ground.tiles[key.land];
  for (int phase = 0; phase < RACER_GROUND_PHASES; phase++) {
    phases[phase] = malloc(ground.pixels_a_phase * sizeof phases[0][0]);
    if (!phases[phase]) return 1;
    for (int row = 0; row < ground.rows; row++) {
      build_row(tile, key, row, phase, phases[phase] + ground.shapes[row].offset);
    }
  }
  return 0;
}

static void build_row(const struct tile *tile, struct racer_ground_key key, int row, int phase,
  uint32_t *out) {
  const struct racer_ground_view *view = &ground.view;
  const struct row_shape *shape = &ground.shapes[row];
  const float tile_size = (float)TILE_SIZE;
  const float ahead = (1.0f / shape->share - 1.0f) * RACER_DEPTH_METRES;
  const float along = ahead + RACER_GROUND_PERIOD_METRES * (float)phase / RACER_GROUND_PHASES;
  const float per_metre = tile_size / RACER_GROUND_PERIOD_METRES;
  const float across_step = tile_size / (float)shape->period;
  const float down_step = per_metre * RACER_DEPTH_METRES /
    (((float)view->height - view->horizon) * shape->share * shape->share);
  const int wanted_level = (int)floorf(log2f(fmaxf(1.0f, across_step)));
  const int level = wanted_level < tile->count - 1 ? wanted_level : tile->count - 1;
  const struct sprite_image *image = &tile->levels[level];
  const float scale = (float)(1 << level);
  const float v = along * per_metre / scale;
  const float spread = down_step / scale;
  const int taps = spread <= 1 ? 1 : spread >= DOWN_TAPS ? DOWN_TAPS : (int)ceilf(spread);
  const int fade = (int)lroundf(fminf(1.0f, shape->share / FADE_SHARE) * 255);
  const uint32_t mean = tile->mean;
  for (int x = 0; x < shape->length; x++) {
    const float u = ((float)x + 0.5f) * across_step / scale;
    const uint32_t colour = sprite_mix_colour(mean, sample_down(image, u, v, spread, taps), fade);
    out[x] = lit(colour, key.light) | SPRITE_OPAQUE;
  }
}

static uint32_t sample_down(const struct sprite_image *image, float u, float v, float spread,
  int taps) {
  if (taps == 1) return sample(image, u, v);
  uint32_t sums[3] = {0};
  for (int tap = 0; tap < taps; tap++) {
    const float offset = ((float)tap + 0.5f) / (float)taps - 0.5f;
    const uint32_t pixel = sample(image, u, v + offset * spread);
    for (int c = 0; c < 3; c++) sums[c] += pixel >> (16 - 8 * c) & 0xffU;
  }
  uint32_t mixed = 0;
  for (int c = 0; c < 3; c++) mixed |= sums[c] / (uint32_t)taps << (16 - 8 * c);
  return mixed;
}

static uint32_t sample(const struct sprite_image *image, float u, float v) {
  const float u0 = floorf(u - 0.5f);
  const float v0 = floorf(v - 0.5f);
  const int across = (int)((u - 0.5f - u0) * WEIGHT_ONE);
  const int down = (int)((v - 0.5f - v0) * WEIGHT_ONE);
  const int x0 = wrap((int)u0, image->width);
  const int x1 = wrap((int)u0 + 1, image->width);
  const uint32_t *upper = image->pixels + (size_t)wrap((int)v0, image->height) *
    (size_t)image->width;
  const uint32_t *lower = image->pixels + (size_t)wrap((int)v0 + 1, image->height) *
    (size_t)image->width;
  return lerp(lerp(upper[x0], upper[x1], across), lerp(lower[x0], lower[x1], across), down);
}

static uint32_t lerp(uint32_t a, uint32_t b, int weight) {
  const uint32_t keep = (uint32_t)(WEIGHT_ONE - weight);
  const uint32_t take = (uint32_t)weight;
  const uint32_t red_blue = ((a & 0x00ff00ffU) * keep + (b & 0x00ff00ffU) * take) >> 8;
  const uint32_t green = ((a & 0x0000ff00U) * keep + (b & 0x0000ff00U) * take) >> 8;
  return (red_blue & 0x00ff00ffU) | (green & 0x0000ff00U);
}

static int wrap(int value, int size) {
  const int rest = value % size;
  return rest < 0 ? rest + size : rest;
}

static uint32_t lit(uint32_t colour, int light) {
  return sprite_mix_colour(colour, racer_tints[light], racer_tint_shares[light]);
}
