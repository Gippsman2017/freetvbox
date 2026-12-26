#include <math.h>
#include <stdint.h>
#include "ui_media_internal.h"

#define GRID 24
#define HALF_STROKE 0.9f
#define MASK_LIMIT 16
#define PART_LIMIT 12

enum part_kind { PART_NONE, PART_LINE, PART_BOX, PART_CIRCLE, PART_CORNER, PART_TRIANGLE };

struct part {
  enum part_kind kind;
  float at[6];
};

struct mask {
  enum ui_media_icon icon;
  lv_image_dsc_t image;
};

static const struct part icon_parts[UI_MEDIA_ICON_COUNT][PART_LIMIT] = {
  [UI_MEDIA_ICON_FOLDER] = {
    {PART_CORNER, {5, 7.5f, 2, -1, -1}}, {PART_LINE, {5, 5.5f, 9, 5.5f}},
    {PART_LINE, {9, 5.5f, 11, 8}}, {PART_LINE, {11, 8, 19, 8}},
    {PART_CORNER, {19, 10, 2, 1, -1}}, {PART_LINE, {21, 10, 21, 17.5f}},
    {PART_CORNER, {19, 17.5f, 2, 1, 1}}, {PART_LINE, {19, 19.5f, 5, 19.5f}},
    {PART_CORNER, {5, 17.5f, 2, -1, 1}}, {PART_LINE, {3, 17.5f, 3, 7.5f}},
  },
  [UI_MEDIA_ICON_VIDEO] = {
    {PART_BOX, {3, 5, 18, 14, 2.5f}}, {PART_TRIANGLE, {10, 9.2f, 14.8f, 12, 10, 14.8f}},
  },
  [UI_MEDIA_ICON_MUSIC] = {
    {PART_LINE, {9, 17.5f, 9, 6}}, {PART_LINE, {9, 6, 19, 4}}, {PART_LINE, {19, 4, 19, 15.5f}},
    {PART_CIRCLE, {6.5f, 17.5f, 2.5f}}, {PART_CIRCLE, {16.5f, 15.5f, 2.5f}},
  },
  [UI_MEDIA_ICON_PHOTO] = {
    {PART_BOX, {3, 5, 18, 14, 2.5f}}, {PART_CIRCLE, {8.5f, 10, 1.5f}},
    {PART_LINE, {4, 17, 9, 13}}, {PART_LINE, {9, 13, 12, 15.5f}},
    {PART_LINE, {12, 15.5f, 16, 11.5f}}, {PART_LINE, {16, 11.5f, 21, 16}},
  },
  [UI_MEDIA_ICON_STICK] = {
    {PART_BOX, {7, 9, 10, 12, 2}}, {PART_LINE, {9, 9, 9, 3}}, {PART_LINE, {9, 3, 15, 3}},
    {PART_LINE, {15, 3, 15, 9}}, {PART_LINE, {11, 5.6f, 11, 6.4f}},
    {PART_LINE, {13, 5.6f, 13, 6.4f}},
  },
  [UI_MEDIA_ICON_COMPUTER] = {
    {PART_BOX, {3, 4, 18, 12, 2}}, {PART_LINE, {8.5f, 20, 15.5f, 20}},
    {PART_LINE, {12, 16, 12, 20}},
  },
  [UI_MEDIA_ICON_DRIVE] = {
    {PART_BOX, {3, 4, 18, 7, 2}}, {PART_BOX, {3, 13, 18, 7, 2}},
    {PART_LINE, {7, 7.5f, 7, 7.51f}}, {PART_LINE, {7, 16.5f, 7, 16.51f}},
  },
};

static void draw_icon(lv_event_t *event);
static const lv_image_dsc_t *mask_of(enum ui_media_icon icon, int size);
static uint8_t cover_at(const struct part *parts, float x, float y, float unit);
static float part_depth(const struct part *part, float x, float y);
static float line_distance(const float *line, float x, float y);
static float box_distance(const float *box, float x, float y);
static float corner_distance(const float *corner, float x, float y);
static float triangle_depth(const float *points, float x, float y);

lv_obj_t *ui_media_icon_create(lv_obj_t *parent, int size, uint32_t colour) {
  lv_obj_t *icon = lv_obj_create(parent);
  lv_obj_remove_style_all(icon);
  lv_obj_set_size(icon, size, size);
  lv_obj_set_style_text_color(icon, lv_color_hex(colour), 0);
  lv_obj_remove_flag(icon, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(icon, draw_icon, LV_EVENT_DRAW_MAIN, NULL);
  return icon;
}

void ui_media_icon_set(lv_obj_t *icon, enum ui_media_icon kind) {
  if ((intptr_t)lv_obj_get_user_data(icon) == (intptr_t)kind) return;
  lv_obj_set_user_data(icon, (void *)(intptr_t)kind);
  lv_obj_invalidate(icon);
}

static void draw_icon(lv_event_t *event) {
  lv_obj_t *icon = lv_event_get_target_obj(event);
  lv_area_t box;
  lv_obj_get_coords(icon, &box);
  const lv_image_dsc_t *mask = mask_of((enum ui_media_icon)(intptr_t)lv_obj_get_user_data(icon),
    lv_area_get_width(&box));
  if (!mask) return;
  lv_draw_image_dsc_t image;
  lv_draw_image_dsc_init(&image);
  image.src = mask;
  image.recolor = lv_obj_get_style_text_color(icon, 0);
  image.recolor_opa = LV_OPA_COVER;
  lv_draw_image(lv_event_get_layer(event), &image, &box);
}

static const lv_image_dsc_t *mask_of(enum ui_media_icon icon, int size) {
  static struct mask masks[MASK_LIMIT];
  static int count;
  for (int i = 0; i < count; i++) {
    if (masks[i].icon == icon && masks[i].image.header.w == (uint32_t)size) return &masks[i].image;
  }
  if (count == MASK_LIMIT) return NULL;
  const uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)size, LV_COLOR_FORMAT_A8);
  uint8_t *data = lv_malloc_zeroed(stride * (uint32_t)size);
  if (!data) return NULL;
  const float unit = (float)size / GRID;
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      data[(uint32_t)y * stride + (uint32_t)x] = cover_at(icon_parts[icon],
        ((float)x + 0.5f) / unit, ((float)y + 0.5f) / unit, unit);
    }
  }
  struct mask *mask = &masks[count++];
  mask->icon = icon;
  mask->image.header.magic = LV_IMAGE_HEADER_MAGIC;
  mask->image.header.cf = LV_COLOR_FORMAT_A8;
  mask->image.header.w = (uint32_t)size;
  mask->image.header.h = (uint32_t)size;
  mask->image.header.stride = stride;
  mask->image.data = data;
  mask->image.data_size = stride * (uint32_t)size;
  return &mask->image;
}

static uint8_t cover_at(const struct part *parts, float x, float y, float unit) {
  float depth = -GRID;
  for (int i = 0; i < PART_LIMIT && parts[i].kind != PART_NONE; i++) {
    depth = fmaxf(depth, part_depth(&parts[i], x, y));
  }
  const float cover = depth * unit + 0.5f;
  return (uint8_t)lroundf(255 * (cover < 0 ? 0 : cover > 1 ? 1 : cover));
}

static float part_depth(const struct part *part, float x, float y) {
  const float *at = part->at;
  if (part->kind == PART_LINE) return HALF_STROKE - line_distance(at, x, y);
  if (part->kind == PART_BOX) return HALF_STROKE - fabsf(box_distance(at, x, y));
  if (part->kind == PART_CIRCLE) {
    return HALF_STROKE - fabsf(hypotf(x - at[0], y - at[1]) - at[2]);
  }
  if (part->kind == PART_CORNER) return HALF_STROKE - corner_distance(at, x, y);
  return HALF_STROKE + triangle_depth(at, x, y);
}

static float line_distance(const float *line, float x, float y) {
  const float along_x = line[2] - line[0];
  const float along_y = line[3] - line[1];
  const float part = ((x - line[0]) * along_x + (y - line[1]) * along_y) /
    (along_x * along_x + along_y * along_y);
  const float nearest = part < 0 ? 0 : part > 1 ? 1 : part;
  return hypotf(x - line[0] - nearest * along_x, y - line[1] - nearest * along_y);
}

static float box_distance(const float *box, float x, float y) {
  const float radius = box[4];
  const float beyond_x = fabsf(x - box[0] - box[2] / 2) - box[2] / 2 + radius;
  const float beyond_y = fabsf(y - box[1] - box[3] / 2) - box[3] / 2 + radius;
  const float outside = hypotf(fmaxf(beyond_x, 0), fmaxf(beyond_y, 0));
  return outside + fminf(fmaxf(beyond_x, beyond_y), 0) - radius;
}

static float corner_distance(const float *corner, float x, float y) {
  const float from_x = (x - corner[0]) * corner[3];
  const float from_y = (y - corner[1]) * corner[4];
  if (from_x >= 0 && from_y >= 0) return fabsf(hypotf(from_x, from_y) - corner[2]);
  return fminf(hypotf(from_x - corner[2], from_y), hypotf(from_x, from_y - corner[2]));
}

static float triangle_depth(const float *points, float x, float y) {
  float edge = GRID;
  int inside = 1;
  for (int i = 0; i < 3; i++) {
    const float *from = &points[2 * i];
    const float *to = &points[2 * ((i + 1) % 3)];
    edge = fminf(edge, line_distance((const float[4]){from[0], from[1], to[0], to[1]}, x, y));
    if ((to[0] - from[0]) * (y - from[1]) - (to[1] - from[1]) * (x - from[0]) < 0) inside = 0;
  }
  return inside ? edge : -edge;
}
