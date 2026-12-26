#include "ui_internal.h"

#define ICON_WIDTH ui_px(28)
#define ICON_HEIGHT ui_px(25)
#define STROKE ui_px(2)
#define ANTENNA_POINTS 2
#define BODY_TOP ui_px(7)
#define BODY_HEIGHT ui_px(18)

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int width, int height);
static lv_obj_t *ring(lv_obj_t *parent, int x, int y, int size);
static void colour_part(lv_obj_t *part, uint32_t colour);

static lv_point_precise_t antenna[ANTENNA_POINTS];

lv_obj_t *ui_radio_icon_create(lv_obj_t *parent) {
  lv_obj_t *icon = lv_obj_create(parent);
  lv_obj_remove_style_all(icon);
  lv_obj_set_size(icon, ICON_WIDTH, ICON_HEIGHT);
  lv_obj_remove_flag(icon, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *aerial = lv_line_create(icon);
  lv_obj_remove_style_all(aerial);
  antenna[0] = (lv_point_precise_t){ui_px(8), ui_px(7)};
  antenna[1] = (lv_point_precise_t){ui_px(21), ui_px(1)};
  lv_line_set_points(aerial, antenna, ANTENNA_POINTS);
  lv_obj_set_style_line_width(aerial, STROKE, 0);
  lv_obj_set_style_line_rounded(aerial, true, 0);
  lv_obj_t *body = box(icon, 0, BODY_TOP, ICON_WIDTH, BODY_HEIGHT);
  lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(body, STROKE, 0);
  lv_obj_set_style_radius(body, ui_px(4), 0);
  ring(icon, ui_px(4), ui_px(11), ui_px(10));
  box(icon, ui_px(17), ui_px(12), ui_px(7), ui_px(2));
  box(icon, ui_px(17), ui_px(15), ui_px(7), ui_px(2));
  box(icon, ui_px(17), ui_px(18), ui_px(7), ui_px(2));
  return icon;
}

int ui_radio_icon_body_offset(void) {
  return BODY_TOP + BODY_HEIGHT / 2 - ICON_HEIGHT / 2;
}

void ui_radio_icon_colour(lv_obj_t *icon, uint32_t colour) {
  const uint32_t count = lv_obj_get_child_count(icon);
  for (uint32_t i = 0; i < count; i++) colour_part(lv_obj_get_child(icon, (int32_t)i), colour);
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int width, int height) {
  lv_obj_t *part = lv_obj_create(parent);
  lv_obj_remove_style_all(part);
  lv_obj_set_pos(part, x, y);
  lv_obj_set_size(part, width, height);
  lv_obj_set_style_bg_opa(part, LV_OPA_COVER, 0);
  lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE);
  return part;
}

static lv_obj_t *ring(lv_obj_t *parent, int x, int y, int size) {
  lv_obj_t *part = box(parent, x, y, size, size);
  lv_obj_set_style_bg_opa(part, LV_OPA_TRANSP, 0);
  lv_obj_set_style_radius(part, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(part, STROKE, 0);
  return part;
}

static void colour_part(lv_obj_t *part, uint32_t colour) {
  const lv_color_t shade = lv_color_hex(colour);
  lv_obj_set_style_bg_color(part, shade, 0);
  lv_obj_set_style_border_color(part, shade, 0);
  lv_obj_set_style_line_color(part, shade, 0);
}
