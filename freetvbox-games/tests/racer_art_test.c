#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_art.h"
#include "game_art_pack_files.h"
#include "jpeg_decode.h"
#include "sprite_sheet.h"

#define HALF_OPAQUE 128

enum side { SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM, SIDES };

struct art_rule {
  const char *prefix;
  int flat_bottom;
  float most_cut;
};

static const char *const side_names[SIDES] = {"left", "right", "top", "bottom"};
static const struct art_rule crash_rule = {"crash-", 0, 0.1f};
static const struct art_rule puff_rule = {"puff-", 1, 0.1f};
static const struct art_rule part_rule = {"part-", 0, 0.4f};
static int failures;

static void check_board(int width);
static void check_sheet(const uint8_t *bytes, size_t size, const char *cells,
  const struct art_rule *rule);
static void check_sprite(const char *name, const struct sprite_image *image,
  const struct art_rule *rule);
static float share_on_edge(const struct sprite_image *image, enum side side);
static int alpha_at(const struct sprite_image *image, int x, int y);

int main(void) {
  check_board(900);
  check_board(1350);
  if (!failures) printf("racer art: no effect is cut off at its edge\n");
  return failures != 0;
}

static void check_board(int width) {
  struct racer_art_files art;
  if (board_art_read_racer(GAME_ART_PACK_HOST_DIRECTORY, width, &art)) {
    printf("FAIL racer art: the pack gives the Racer art at %d\n", width);
    failures++;
    return;
  }
  check_sheet(art.objects, art.objects_size, art.object_cells, &crash_rule);
  check_sheet(art.effects, art.effects_size, art.effect_cells, &puff_rule);
  check_sheet(art.damage, art.damage_size, art.damage_cells, &part_rule);
  board_art_free_racer(&art);
}

static void check_sheet(const uint8_t *bytes, size_t size, const char *cells,
  const struct art_rule *rule) {
  static struct sprite_layout layout;
  struct sprite_sheet sheet = {0};
  uint32_t *atlas = NULL;
  int width = 0;
  int height = 0;
  int checked = 0;
  if (sprite_layout_parse(cells, &layout) || jpeg_decode(bytes, size, &atlas, &width, &height) ||
    sprite_sheet_cut(&sheet, atlas, width, height, &layout, 1.0f)) {
    printf("FAIL racer art: the %s atlas opens\n", rule->prefix);
    failures++;
  }
  for (int i = 0; i < sheet.count; i++) {
    if (strncmp(sheet.names[i], rule->prefix, strlen(rule->prefix))) continue;
    check_sprite(sheet.names[i], &sheet.images[i], rule);
    checked++;
  }
  if (checked < 15) {
    printf("FAIL racer art: %d sprites of %s are in the atlas\n", checked, rule->prefix);
    failures++;
  }
  free(atlas);
  sprite_sheet_free(&sheet);
}

static void check_sprite(const char *name, const struct sprite_image *image,
  const struct art_rule *rule) {
  for (int side = 0; side < SIDES; side++) {
    if (side == SIDE_BOTTOM && rule->flat_bottom) continue;
    const float share = share_on_edge(image, (enum side)side);
    if (share <= rule->most_cut) continue;
    printf("FAIL racer art: %s (%d px wide) is cut off at the %s, %.0f%% of that edge\n", name,
      image->width, side_names[side], (double)(share * 100));
    failures++;
  }
}

static float share_on_edge(const struct sprite_image *image, enum side side) {
  const int upright = side == SIDE_LEFT || side == SIDE_RIGHT;
  const int length = upright ? image->height : image->width;
  int solid = 0;
  for (int i = 0; i < length; i++) {
    const int alpha = side == SIDE_LEFT ? alpha_at(image, 0, i)
      : side == SIDE_RIGHT ? alpha_at(image, image->width - 1, i)
      : side == SIDE_TOP ? alpha_at(image, i, 0) : alpha_at(image, i, image->height - 1);
    solid += alpha >= HALF_OPAQUE;
  }
  return (float)solid / (float)length;
}

static int alpha_at(const struct sprite_image *image, int x, int y) {
  return (int)(image->pixels[(size_t)y * (size_t)image->width + (size_t)x] >> 24);
}
