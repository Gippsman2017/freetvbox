#include <stdlib.h>
#include <string.h>
#include "game_notice.h"

#define OPAQUE 0xff000000U

static struct ui_board_place kept;
static uint32_t *kept_pixels;
static unsigned kept_version;

static int same_place(const struct ui_board_place *one, const struct ui_board_place *other);

void game_notice_take(const struct ui_board_place *notice, const struct ui_board_place *area,
  const uint32_t *pixels) {
  if (!same_place(notice, &kept)) {
    game_notice_forget();
    if (notice->width <= 0 || notice->height <= 0) return;
    kept_pixels = calloc((size_t)notice->width * (size_t)notice->height, sizeof *kept_pixels);
    if (!kept_pixels) return;
    kept = *notice;
  }
  const int left = area->x > kept.x ? area->x : kept.x;
  const int area_right = area->x + area->width;
  const int right = area_right < kept.x + kept.width ? area_right : kept.x + kept.width;
  if (left >= right) return;
  for (int y = 0; y < area->height; y++) {
    const int row = area->y + y - kept.y;
    if (row < 0 || row >= kept.height) continue;
    const uint32_t *from = pixels + (size_t)y * (size_t)area->width + (left - area->x);
    uint32_t *to = kept_pixels + (size_t)row * (size_t)kept.width + (left - kept.x);
    for (int x = 0; x < right - left; x++) to[x] = from[x] | OPAQUE;
    kept_version++;
  }
}

void game_notice_forget(void) {
  free(kept_pixels);
  kept_pixels = NULL;
  kept = (struct ui_board_place){0};
}

const uint32_t *game_notice_pixels(struct ui_board_place *place, unsigned *version) {
  *place = kept;
  *version = kept_version;
  return kept_pixels;
}

void game_notice_paint(uint8_t *layer, uint32_t pitch, int layer_width, int layer_height,
  int corner) {
  const int fits = kept.x >= 0 && kept.y >= 0 && kept.x + kept.width <= layer_width &&
    kept.y + kept.height <= layer_height;
  if (!kept_pixels || !fits) return;
  for (int y = 0; y < kept.height; y++) {
    const int inset = game_notice_corner_inset(y, kept.height, corner);
    if (inset * 2 >= kept.width) continue;
    uint32_t *to = (uint32_t *)(void *)(layer + (size_t)(kept.y + y) * pitch) + kept.x + inset;
    memcpy(to, kept_pixels + (size_t)y * (size_t)kept.width + inset,
      (size_t)(kept.width - inset * 2) * sizeof *to);
  }
}

int game_notice_corner_inset(int row, int height, int corner) {
  const int from_edge = row < height - 1 - row ? row : height - 1 - row;
  if (from_edge >= corner) return 0;
  const int up = corner - from_edge;
  int across = 0;
  while ((across + 1) * (across + 1) + up * up <= corner * corner) across++;
  return corner - across;
}

static int same_place(const struct ui_board_place *one, const struct ui_board_place *other) {
  return one->x == other->x && one->y == other->y && one->width == other->width &&
    one->height == other->height;
}
