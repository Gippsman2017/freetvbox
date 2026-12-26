#include "sprite_sheet.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ALPHA_CLEAR 8
#define ALPHA_SOLID 247
#define LINE_LIMIT 128

static const char *next_line(const char *text, char *line, size_t size);
static int parse_line(const char *line, struct sprite_layout *layout);
static int cell_inside(const struct sprite_cell *cell, int alpha_top, int width, int height);
static int cut_cell(struct sprite_image *image, const uint32_t *atlas, int atlas_width,
  int alpha_top, const struct sprite_cell *cell, float scale);
static void join_alpha(uint32_t *joined, const uint32_t *atlas, int atlas_width, int alpha_top,
  const struct sprite_cell *cell);
static int settle_cell(struct sprite_image *image);
static uint32_t settle_alpha(uint32_t pixel);
static int scaled(int size, float scale);

int sprite_layout_parse(const char *text, struct sprite_layout *layout) {
  memset(layout, 0, sizeof *layout);
  layout->alpha_top = -1;
  char line[LINE_LIMIT];
  while ((text = next_line(text, line, sizeof line))) {
    if (parse_line(line, layout)) return 1;
  }
  return layout->alpha_top < 0 || !layout->count;
}

int sprite_sheet_cut(struct sprite_sheet *sheet, const uint32_t *atlas, int atlas_width,
  int atlas_height, const struct sprite_layout *layout, float scale) {
  memset(sheet, 0, sizeof *sheet);
  for (int i = 0; i < layout->count; i++) {
    const struct sprite_cell *cell = &layout->cells[i];
    if (!cell_inside(cell, layout->alpha_top, atlas_width, atlas_height)) return 1;
    if (cut_cell(&sheet->images[i], atlas, atlas_width, layout->alpha_top, cell, scale)) return 1;
    snprintf(sheet->names[i], sizeof sheet->names[i], "%s", cell->name);
    sheet->count = i + 1;
  }
  return 0;
}

const struct sprite_image *sprite_sheet_find(const struct sprite_sheet *sheet, const char *name) {
  for (int i = 0; i < sheet->count; i++) {
    if (!strcmp(sheet->names[i], name)) return &sheet->images[i];
  }
  return NULL;
}

void sprite_sheet_make_opaque(struct sprite_sheet *sheet, const char *name) {
  struct sprite_image *image = (struct sprite_image *)sprite_sheet_find(sheet, name);
  if (!image) return;
  const size_t count = (size_t)image->width * (size_t)image->height;
  for (size_t i = 0; i < count; i++) image->pixels[i] |= SPRITE_OPAQUE;
  sprite_image_prepare(image);
}

void sprite_sheet_free(struct sprite_sheet *sheet) {
  for (int i = 0; i < sheet->count; i++) sprite_image_free(&sheet->images[i]);
  memset(sheet, 0, sizeof *sheet);
}

int sprite_field_fit(struct sprite_image *image, const uint32_t *pixels, int width, int height,
  float scale) {
  if (sprite_image_make(image, scaled(width, scale), scaled(height, scale))) return 1;
  sprite_scale(pixels, width, height, width, image->pixels, image->width, image->height);
  const size_t count = (size_t)image->width * (size_t)image->height;
  for (size_t i = 0; i < count; i++) image->pixels[i] |= SPRITE_OPAQUE;
  return sprite_image_prepare(image);
}

static const char *next_line(const char *text, char *line, size_t size) {
  if (!text || !*text) return NULL;
  const char *end = strchr(text, '\n');
  const size_t length = end ? (size_t)(end - text) : strlen(text);
  const size_t kept = length < size - 1 ? length : size - 1;
  memcpy(line, text, kept);
  line[kept] = 0;
  return end ? end + 1 : text + length;
}

static int parse_line(const char *line, struct sprite_layout *layout) {
  char name[SPRITE_NAME_LIMIT];
  struct sprite_cell cell = {0};
  if (sscanf(line, "alpha %d", &layout->alpha_top) == 1) return 0;
  const int fields = sscanf(line, "%23s %d %d %d %d", name, &cell.x, &cell.y, &cell.width,
    &cell.height);
  if (fields <= 0) return 0;
  if (fields != 5 || layout->count == SPRITE_SHEET_CELLS) return 1;
  snprintf(cell.name, sizeof cell.name, "%s", name);
  layout->cells[layout->count++] = cell;
  return 0;
}

static int cell_inside(const struct sprite_cell *cell, int alpha_top, int width, int height) {
  return cell->x >= 0 && cell->y >= 0 && cell->width > 0 && cell->height > 0 &&
    cell->x + cell->width <= width && alpha_top + cell->y + cell->height <= height;
}

static int cut_cell(struct sprite_image *image, const uint32_t *atlas, int atlas_width,
  int alpha_top, const struct sprite_cell *cell, float scale) {
  uint32_t *joined = malloc((size_t)cell->width * (size_t)cell->height * sizeof joined[0]);
  if (!joined) return 1;
  join_alpha(joined, atlas, atlas_width, alpha_top, cell);
  const int width = scaled(cell->width, scale);
  const int height = scaled(cell->height, scale);
  if (width == cell->width && height == cell->height) {
    *image = (struct sprite_image){joined, width, height, 0, NULL, NULL};
    return settle_cell(image);
  }
  const int failed = sprite_image_make(image, width, height);
  if (!failed) {
    sprite_scale(joined, cell->width, cell->height, cell->width, image->pixels, image->width,
      image->height);
  }
  free(joined);
  if (failed) return 1;
  return settle_cell(image);
}

static int settle_cell(struct sprite_image *image) {
  const size_t count = (size_t)image->width * (size_t)image->height;
  for (size_t i = 0; i < count; i++) image->pixels[i] = settle_alpha(image->pixels[i]);
  return sprite_image_prepare(image);
}

static void join_alpha(uint32_t *joined, const uint32_t *atlas, int atlas_width, int alpha_top,
  const struct sprite_cell *cell) {
  for (int y = 0; y < cell->height; y++) {
    const uint32_t *colour = atlas + (size_t)(cell->y + y) * (size_t)atlas_width + cell->x;
    const uint32_t *alpha = colour + (size_t)alpha_top * (size_t)atlas_width;
    for (int x = 0; x < cell->width; x++) {
      joined[(size_t)y * (size_t)cell->width + (size_t)x] = (alpha[x] >> 8 & 0xffU) << 24 |
        (colour[x] & 0x00ffffffU);
    }
  }
}

static uint32_t settle_alpha(uint32_t pixel) {
  const uint32_t alpha = pixel >> 24;
  if (alpha < ALPHA_CLEAR) return 0;
  return alpha > ALPHA_SOLID ? pixel | SPRITE_OPAQUE : pixel;
}

static int scaled(int size, float scale) {
  const int length = (int)lroundf((float)size * scale);
  return length > 0 ? length : 1;
}
