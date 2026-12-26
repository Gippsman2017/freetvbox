#ifndef FREETVBOX_SPRITE_SHEET_H
#define FREETVBOX_SPRITE_SHEET_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"

#define SPRITE_SHEET_CELLS 192
#define SPRITE_NAME_LIMIT 24

struct sprite_cell {
  char name[SPRITE_NAME_LIMIT];
  int x;
  int y;
  int width;
  int height;
};

struct sprite_layout {
  int alpha_top;
  int count;
  struct sprite_cell cells[SPRITE_SHEET_CELLS];
};

struct sprite_sheet {
  int count;
  char names[SPRITE_SHEET_CELLS][SPRITE_NAME_LIMIT];
  struct sprite_image images[SPRITE_SHEET_CELLS];
};

int sprite_layout_parse(const char *text, struct sprite_layout *layout);
int sprite_sheet_cut(struct sprite_sheet *sheet, const uint32_t *atlas, int atlas_width,
  int atlas_height, const struct sprite_layout *layout, float scale);
const struct sprite_image *sprite_sheet_find(const struct sprite_sheet *sheet, const char *name);
void sprite_sheet_make_opaque(struct sprite_sheet *sheet, const char *name);
void sprite_sheet_free(struct sprite_sheet *sheet);
int sprite_field_fit(struct sprite_image *image, const uint32_t *pixels, int width, int height,
  float scale);

#endif
