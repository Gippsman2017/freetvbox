#include <stdint.h>
#include "ui_internal.h"

#define KIND_MASK 0xf
#define LIT_SHIFT 8
#define GRID 5.0f
#define CHIP_INSET 0.08f
#define CHIP_RADIUS 0.045f

enum ink { INK_BLUE, INK_ORANGE, INK_YELLOW, INK_LIGHT, INK_GREY };

struct chip_spec {
  float x;
  float y;
  float width;
  float height;
  enum ink ink;
  float ring;
};

static const struct chip_spec snake_chips[] = {
  {0, 3, 3, 1, INK_BLUE, 0}, {2, 1, 1, 3, INK_BLUE, 0}, {2, 1, 2, 1, INK_BLUE, 0},
  {4, 1, 1, 1, INK_LIGHT, 0}, {4, 3, 1, 1, INK_YELLOW, 0},
};
static const struct chip_spec tennis_chips[] = {
  {0.6f, 0, 2.6f, 3.2f, INK_ORANGE, 0.5f}, {1.6f, 3.1f, 0.6f, 1.9f, INK_LIGHT, 0},
  {3.5f, 0.3f, 1.2f, 1.2f, INK_YELLOW, 0},
};
static const struct chip_spec bricks_chips[] = {
  {0, 0.3f, 2, 1, INK_BLUE, 0}, {2, 0.3f, 2, 1, INK_ORANGE, 0}, {4, 0.3f, 1, 1, INK_YELLOW, 0},
  {0, 1.3f, 1, 1, INK_YELLOW, 0}, {1, 1.3f, 2, 1, INK_BLUE, 0}, {3, 1.3f, 2, 1, INK_ORANGE, 0},
  {2.6f, 2.7f, 0.8f, 0.8f, INK_LIGHT, 0}, {1, 3.9f, 3, 0.7f, INK_LIGHT, 0},
};
static const struct chip_spec runner_chips[] = {
  {0, 4.2f, 2.2f, 0.8f, INK_GREY, 0}, {3, 4.2f, 2, 0.8f, INK_GREY, 0},
  {3.6f, 2.2f, 1, 1, INK_BLUE, 0}, {3.6f, 3.2f, 1, 1, INK_BLUE, 0},
  {0.9f, 1.5f, 1.3f, 1.3f, INK_LIGHT, 0}, {2.5f, 0.5f, 0.7f, 0.7f, INK_YELLOW, 0},
};
static const struct chip_spec racer_chips[] = {
  {1.2f, 0.7f, 2.6f, 1.5f, INK_LIGHT, 0}, {0.4f, 1.7f, 4.2f, 2, INK_ORANGE, 0},
  {0.8f, 2.2f, 0.9f, 0.6f, INK_YELLOW, 0}, {3.3f, 2.2f, 0.9f, 0.6f, INK_YELLOW, 0},
  {0.5f, 3.6f, 1.1f, 1.1f, INK_GREY, 0}, {3.4f, 3.6f, 1.1f, 1.1f, INK_GREY, 0},
};
static const struct chip_spec nes_chips[] = {
  {0, 1, 5, 3, INK_GREY, 0}, {0.55f, 2.15f, 1.7f, 0.7f, INK_LIGHT, 0},
  {1.05f, 1.65f, 0.7f, 1.7f, INK_LIGHT, 0}, {2.95f, 2.35f, 0.8f, 0.8f, INK_ORANGE, 0},
  {3.85f, 1.85f, 0.8f, 0.8f, INK_YELLOW, 0},
};
static const struct chip_spec game_boy_chips[] = {
  {0.9f, 0, 3.2f, 5, INK_GREY, 0}, {1.35f, 0.45f, 2.3f, 1.8f, INK_BLUE, 0},
  {1.3f, 3.15f, 1.2f, 0.5f, INK_LIGHT, 0}, {1.65f, 2.8f, 0.5f, 1.2f, INK_LIGHT, 0},
  {2.75f, 3.45f, 0.6f, 0.6f, INK_ORANGE, 0}, {3.25f, 2.85f, 0.6f, 0.6f, INK_YELLOW, 0},
};
static const struct chip_spec golf_chips[] = {
  {1.1f, 0.2f, 0.55f, 4.0f, INK_LIGHT, 0}, {1.65f, 0.2f, 2.2f, 1.4f, INK_ORANGE, 0},
  {0, 4.2f, 5, 0.8f, INK_BLUE, 0}, {3.3f, 2.75f, 1.3f, 1.3f, INK_LIGHT, 0.65f},
};
static void draw_icon(lv_event_t *event);
static void draw_chips(lv_layer_t *layer, const lv_area_t *box, enum ui_game_icon kind, int lit);
static void draw_chip(lv_layer_t *layer, const lv_area_t *box, const struct chip_spec *chip,
  int lit);
static uint32_t ink_colour(enum ink ink, int lit);

lv_obj_t *ui_game_icon_create(lv_obj_t *parent, int size) {
  lv_obj_t *icon = lv_obj_create(parent);
  lv_obj_remove_style_all(icon);
  lv_obj_set_size(icon, size, size);
  lv_obj_remove_flag(icon, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(icon, draw_icon, LV_EVENT_DRAW_MAIN, NULL);
  return icon;
}

void ui_game_icon_set(lv_obj_t *icon, enum ui_game_icon kind, int lit) {
  const intptr_t packed = kind | (lit != 0) << LIT_SHIFT;
  if ((intptr_t)lv_obj_get_user_data(icon) == packed) return;
  lv_obj_set_user_data(icon, (void *)packed);
  lv_obj_invalidate(icon);
}

static void draw_icon(lv_event_t *event) {
  lv_obj_t *icon = lv_event_get_target_obj(event);
  const intptr_t packed = (intptr_t)lv_obj_get_user_data(icon);
  lv_area_t box;
  lv_obj_get_coords(icon, &box);
  draw_chips(lv_event_get_layer(event), &box, (enum ui_game_icon)(packed & KIND_MASK),
    (int)(packed >> LIT_SHIFT & 1));
}

static void draw_chips(lv_layer_t *layer, const lv_area_t *box, enum ui_game_icon kind, int lit) {
  static const struct {
    const struct chip_spec *chips;
    int count;
  } sets[] = {
    [UI_GAME_ICON_SNAKE] = {snake_chips, sizeof snake_chips / sizeof *snake_chips},
    [UI_GAME_ICON_TENNIS] = {tennis_chips, sizeof tennis_chips / sizeof *tennis_chips},
    [UI_GAME_ICON_BRICKS] = {bricks_chips, sizeof bricks_chips / sizeof *bricks_chips},
    [UI_GAME_ICON_RUNNER] = {runner_chips, sizeof runner_chips / sizeof *runner_chips},
    [UI_GAME_ICON_RACER] = {racer_chips, sizeof racer_chips / sizeof *racer_chips},
    [UI_GAME_ICON_NES] = {nes_chips, sizeof nes_chips / sizeof *nes_chips},
    [UI_GAME_ICON_GAME_BOY] = {game_boy_chips, sizeof game_boy_chips / sizeof *game_boy_chips},
    [UI_GAME_ICON_GOLF] = {golf_chips, sizeof golf_chips / sizeof *golf_chips},
  };
  for (int i = 0; i < sets[kind].count; i++) draw_chip(layer, box, &sets[kind].chips[i], lit);
}

static void draw_chip(lv_layer_t *layer, const lv_area_t *box, const struct chip_spec *chip,
  int lit) {
  const float size = (float)lv_area_get_width(box);
  const float x = (chip->x + CHIP_INSET) / GRID;
  const float y = (chip->y + CHIP_INSET) / GRID;
  const float width = (chip->width - 2 * CHIP_INSET) / GRID;
  const float height = (chip->height - 2 * CHIP_INSET) / GRID;
  const lv_color_t colour = lv_color_hex(ink_colour(chip->ink, lit));
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.radius = (int32_t)(size * (chip->ring ? 1 : CHIP_RADIUS) + 0.5f);
  if (chip->ring) {
    rect.bg_opa = LV_OPA_TRANSP;
    rect.border_color = colour;
    rect.border_width = (int32_t)(size * chip->ring / GRID + 0.5f);
  } else {
    rect.bg_color = colour;
  }
  const lv_area_t area = {box->x1 + (int32_t)(size * x), box->y1 + (int32_t)(size * y),
    box->x1 + (int32_t)(size * (x + width)) - 1, box->y1 + (int32_t)(size * (y + height)) - 1};
  lv_draw_rect(layer, &rect, &area);
}

static uint32_t ink_colour(enum ink ink, int lit) {
  if (ink == INK_LIGHT) return lit ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1;
  if (ink == INK_GREY) return lit ? 0x2f7d6e : COLOUR_TEXT_4;
  return ui_brand_chip_colours[ink];
}
