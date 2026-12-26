#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "ui_internal.h"
#include "fonts.h"

#define NUMBER_SHIFT 8
#define KIND_MASK 0xff
#define NUMBER_FONT_RATIO 0.38f
#define RING_WIDTH_RATIO 0.09f
#define RING_GAP_DEGREES 60
#define HEAD_RATIO 0.2f
#define TOP_DEGREES 270
#define STROKE_RATIO 0.09f
#define CHEVRON_STROKE_RATIO 0.14f
#define WARNING_SIZES 4
#define WARNING_GRID 18
#define WARNING_CORNER 2.3f
#define WARNING_STEM 0.95f
#define WARNING_DOT 1.1f
#define STAR_CORNERS 10
#define STAR_OUTER_RATIO 0.5f
#define STAR_INNER_RATIO 0.21f

static void draw_glyph(lv_event_t *event);
static void draw_play(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_pause(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_double(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, int forward);
static void draw_skip(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, int forward,
  int number);
static void draw_live(lv_layer_t *layer, const lv_area_t *box);
static void draw_tick(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_warning(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_mask(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour,
  const lv_image_dsc_t *mask);
static const lv_image_dsc_t *warning_mask(int size);
static uint8_t warning_cover(int x, int y, int size);
static float segment_distance(const float at[2], const float from[2], const float to[2]);
static float pixel_cover(float depth);
static void draw_danger(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_star(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_grip(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_mic(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_lock(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_sound(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, int on);
static void draw_pip(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void draw_pin(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour);
static void ring_part(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour,
  const float circle[3], const int degrees[2]);
static void stroke_of(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, float ratio,
  const float from[2], const float to[2]);
static void draw_chevron(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, float tip_y,
  float base_y);
static void disc(lv_layer_t *layer, lv_color_t colour, const lv_area_t *box);
static void stroke(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, const float from[2],
  const float to[2]);
static void triangle(lv_layer_t *layer, lv_color_t colour, const float points[6]);
static void rounded_box(lv_layer_t *layer, lv_color_t colour, float x, float y, float width,
  float height);
static const lv_font_t *number_font(int size);

lv_obj_t *ui_glyph_create(lv_obj_t *parent, int size) {
  lv_obj_t *glyph = lv_obj_create(parent);
  lv_obj_remove_style_all(glyph);
  lv_obj_set_size(glyph, size, size);
  lv_obj_set_style_text_color(glyph, lv_color_hex(COLOUR_TEXT_1), 0);
  lv_obj_remove_flag(glyph, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(glyph, draw_glyph, LV_EVENT_DRAW_MAIN, NULL);
  ui_glyph_set(glyph, UI_GLYPH_NONE, 0);
  return glyph;
}

void ui_glyph_set(lv_obj_t *glyph, enum ui_glyph kind, int number) {
  lv_obj_set_user_data(glyph, (void *)(intptr_t)(kind | number << NUMBER_SHIFT));
  if (kind == UI_GLYPH_NONE) lv_obj_add_flag(glyph, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(glyph, LV_OBJ_FLAG_HIDDEN);
  lv_obj_invalidate(glyph);
}

static void draw_glyph(lv_event_t *event) {
  lv_obj_t *glyph = lv_event_get_target_obj(event);
  lv_layer_t *layer = lv_event_get_layer(event);
  const intptr_t packed = (intptr_t)lv_obj_get_user_data(glyph);
  const enum ui_glyph kind = (enum ui_glyph)(packed & KIND_MASK);
  const int number = (int)(packed >> NUMBER_SHIFT);
  const lv_color_t colour = lv_obj_get_style_text_color(glyph, 0);
  lv_area_t box;
  lv_obj_get_coords(glyph, &box);
  if (kind == UI_GLYPH_PLAY) draw_play(layer, &box, colour);
  if (kind == UI_GLYPH_PAUSE) draw_pause(layer, &box, colour);
  if (kind == UI_GLYPH_REWIND) draw_double(layer, &box, colour, 0);
  if (kind == UI_GLYPH_FAST_FORWARD) draw_double(layer, &box, colour, 1);
  if (kind == UI_GLYPH_SKIP_BACK) draw_skip(layer, &box, colour, 0, number);
  if (kind == UI_GLYPH_SKIP_FORWARD) draw_skip(layer, &box, colour, 1, number);
  if (kind == UI_GLYPH_LIVE) draw_live(layer, &box);
  if (kind == UI_GLYPH_TICK) draw_tick(layer, &box, colour);
  if (kind == UI_GLYPH_WARNING) draw_warning(layer, &box, colour);
  if (kind == UI_GLYPH_DANGER) draw_danger(layer, &box, colour);
  if (kind == UI_GLYPH_STAR) draw_star(layer, &box, colour);
  if (kind == UI_GLYPH_UP) draw_chevron(layer, &box, colour, 0.32f, 0.64f);
  if (kind == UI_GLYPH_DOWN) draw_chevron(layer, &box, colour, 0.68f, 0.36f);
  if (kind == UI_GLYPH_GRIP) draw_grip(layer, &box, colour);
  if (kind == UI_GLYPH_MIC) draw_mic(layer, &box, colour);
  if (kind == UI_GLYPH_LOCK) draw_lock(layer, &box, colour);
  if (kind == UI_GLYPH_SOUND) draw_sound(layer, &box, colour, 1);
  if (kind == UI_GLYPH_SOUND_OFF) draw_sound(layer, &box, colour, 0);
  if (kind == UI_GLYPH_PIP) draw_pip(layer, &box, colour);
  if (kind == UI_GLYPH_PIN) draw_pin(layer, &box, colour);
  if (kind == UI_GLYPH_GLOBE) {
    draw_mask(layer, &box, colour, ui_globe_mask(lv_area_get_width(&box)));
  }
}

static void draw_pin(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  static const float bars[][3] = {{5, 1, 2.6f}, {6, 1, 10.5f}, {3.5f, 8.8f, 10.5f}, {7.2f, 1, 15.6f}};
  static const float flare[3] = {3.5f, 6.4f, 9.2f};
  const float size = (float)lv_area_get_width(box);
  const float unit = size / 16;
  const float x = (float)box->x1;
  const float y = (float)box->y1;
  lv_draw_rect_dsc_t fill;
  lv_draw_rect_dsc_init(&fill);
  fill.bg_color = colour;
  for (size_t i = 0; i < sizeof bars / sizeof bars[0]; i++) {
    const int32_t inset = lroundf(bars[i][0] * unit);
    const lv_area_t bar = {box->x1 + inset, box->y1 + lroundf(bars[i][1] * unit),
      box->x2 - inset, box->y1 + lroundf(bars[i][2] * unit) - 1};
    lv_draw_rect(layer, &fill, &bar);
  }
  for (int side = 0; side < 2; side++) {
    const float outer = side ? size - flare[0] * unit : flare[0] * unit;
    const float points[6] = {x + outer, y + flare[2] * unit, x + size / 2, y + flare[1] * unit,
      x + size / 2, y + flare[2] * unit};
    triangle(layer, colour, points);
  }
}

static void draw_sound(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, int on) {
  const float size = (float)lv_area_get_width(box);
  const float x = (float)box->x1;
  const float y = (float)box->y1;
  const float cone[6] = {x + size * 0.14f, y + size * 0.5f, x + size * 0.5f, y + size * 0.16f,
    x + size * 0.5f, y + size * 0.84f};
  triangle(layer, colour, cone);
  rounded_box(layer, colour, x + size * 0.12f, y + size * 0.37f, size * 0.18f, size * 0.26f);
  if (on) {
    ring_part(layer, box, colour, (const float[3]){0.5f, 0.5f, 0.14f}, (const int[2]){315, 45});
    ring_part(layer, box, colour, (const float[3]){0.5f, 0.5f, 0.28f}, (const int[2]){315, 45});
    return;
  }
  stroke(layer, box, colour, (const float[2]){0.62f, 0.38f}, (const float[2]){0.86f, 0.62f});
  stroke(layer, box, colour, (const float[2]){0.62f, 0.62f}, (const float[2]){0.86f, 0.38f});
}

static void draw_pip(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  const int32_t size = lv_area_get_width(box);
  const int32_t line = size >= 32 ? size / 14 : 2;
  const int32_t width = size * 7 / 8;
  const int32_t height = size * 11 / 16;
  const int32_t left = box->x1 + (size - width) / 2;
  const int32_t top = box->y1 + (size - height) / 2;
  const lv_area_t outer = {left, top, left + width - 1, top + height - 1};
  lv_draw_rect_dsc_t edge;
  lv_draw_rect_dsc_init(&edge);
  edge.bg_opa = LV_OPA_TRANSP;
  edge.border_color = colour;
  edge.border_width = line;
  edge.radius = line;
  lv_draw_rect(layer, &edge, &outer);
  const int32_t gap = line * 2;
  const lv_area_t inner = {outer.x2 - gap - width * 9 / 20, outer.y2 - gap - height * 9 / 20,
    outer.x2 - gap, outer.y2 - gap};
  lv_draw_rect_dsc_t fill;
  lv_draw_rect_dsc_init(&fill);
  fill.bg_color = colour;
  fill.radius = line / 2;
  lv_draw_rect(layer, &fill, &inner);
}

static void draw_lock(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  const int32_t size = lv_area_get_width(box);
  const int32_t stroke = size >= 40 ? size / 9 : size >= 24 ? 3 : 2;
  const int32_t inset = size / 8;
  const lv_area_t body = {box->x1 + inset, box->y1 + size * 9 / 20, box->x2 - inset, box->y2};
  const lv_area_t shackle = {body.x1 + stroke, box->y1, body.x2 - stroke, body.y1 + stroke};
  lv_draw_rect_dsc_t ring;
  lv_draw_rect_dsc_init(&ring);
  ring.bg_opa = LV_OPA_TRANSP;
  ring.border_color = colour;
  ring.border_width = stroke;
  ring.radius = lv_area_get_width(&shackle) / 2;
  lv_draw_rect(layer, &ring, &shackle);
  lv_draw_rect_dsc_t fill;
  lv_draw_rect_dsc_init(&fill);
  fill.bg_color = colour;
  fill.radius = stroke;
  lv_draw_rect(layer, &fill, &body);
}

static void draw_mic(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  const float size = (float)lv_area_get_width(box);
  lv_draw_rect_dsc_t capsule;
  lv_draw_rect_dsc_init(&capsule);
  capsule.bg_color = colour;
  capsule.radius = LV_RADIUS_CIRCLE;
  const lv_area_t body = {box->x1 + (int32_t)(size * 0.36f), box->y1 + (int32_t)(size * 0.06f),
    box->x1 + (int32_t)(size * 0.64f) - 1, box->y1 + (int32_t)(size * 0.6f) - 1};
  lv_draw_rect(layer, &capsule, &body);
  ring_part(layer, box, colour, (const float[3]){0.5f, 0.4f, 0.26f}, (const int[2]){0, 180});
  stroke(layer, box, colour, (const float[2]){0.5f, 0.7f}, (const float[2]){0.5f, 0.88f});
  stroke(layer, box, colour, (const float[2]){0.32f, 0.9f}, (const float[2]){0.68f, 0.9f});
}

static void ring_part(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour,
  const float circle[3], const int degrees[2]) {
  const float size = (float)lv_area_get_width(box);
  const int width = (int)(size * STROKE_RATIO + 0.5f);
  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.color = colour;
  arc.width = width < 2 ? 2 : width;
  arc.center.x = box->x1 + (int32_t)(size * circle[0]);
  arc.center.y = box->y1 + (int32_t)(size * circle[1]);
  arc.radius = (uint16_t)(size * circle[2] + (float)arc.width / 2);
  arc.start_angle = degrees[0];
  arc.end_angle = degrees[1];
  arc.rounded = 1;
  lv_draw_arc(layer, &arc);
}

static void draw_grip(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  for (int line = 0; line < 3; line++) {
    const float y = 0.3f + 0.2f * (float)line;
    stroke(layer, box, colour, (const float[2]){0.2f, y}, (const float[2]){0.8f, y});
  }
}

static void draw_chevron(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, float tip_y,
  float base_y) {
  const float tip[2] = {0.5f, tip_y};
  stroke_of(layer, box, colour, CHEVRON_STROKE_RATIO, (const float[2]){0.24f, base_y}, tip);
  stroke_of(layer, box, colour, CHEVRON_STROKE_RATIO, tip, (const float[2]){0.76f, base_y});
}

static void draw_play(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  const float size = (float)lv_area_get_width(box);
  const float x = (float)box->x1;
  const float y = (float)box->y1;
  const float points[6] = {x + size * 0.22f, y + size * 0.12f, x + size * 0.22f,
    y + size * 0.88f, x + size * 0.9f, y + size * 0.5f};
  triangle(layer, colour, points);
}

static void draw_pause(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  const float size = (float)lv_area_get_width(box);
  const float bar = size * 0.26f;
  const float top = (float)box->y1 + size * 0.12f;
  const float height = size * 0.76f;
  rounded_box(layer, colour, (float)box->x1 + size * 0.17f, top, bar, height);
  rounded_box(layer, colour, (float)box->x1 + size * 0.57f, top, bar, height);
}

static void draw_double(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, int forward) {
  const float size = (float)lv_area_get_width(box);
  const float y = (float)box->y1;
  const float half = size * 0.46f;
  for (int i = 0; i < 2; i++) {
    const float start = (float)box->x1 + size * 0.04f + half * (float)i;
    const float back = forward ? start : start + half;
    const float tip = forward ? start + half : start;
    const float points[6] = {back, y + size * 0.18f, back, y + size * 0.82f, tip, y + size * 0.5f};
    triangle(layer, colour, points);
  }
}

static void draw_skip(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, int forward,
  int number) {
  const int size = lv_area_get_width(box);
  const int width = (int)((float)size * RING_WIDTH_RATIO + 0.5f);
  lv_draw_arc_dsc_t ring;
  lv_draw_arc_dsc_init(&ring);
  ring.color = colour;
  ring.width = width < 2 ? 2 : width;
  ring.center.x = box->x1 + size / 2;
  ring.center.y = box->y1 + size / 2;
  ring.radius = (uint16_t)(size / 2 - 1);
  ring.start_angle = forward ? TOP_DEGREES + RING_GAP_DEGREES : TOP_DEGREES;
  ring.end_angle = forward ? TOP_DEGREES + 360 : TOP_DEGREES - RING_GAP_DEGREES + 360;
  ring.rounded = 1;
  lv_draw_arc(layer, &ring);
  const float head = (float)size * HEAD_RATIO;
  const float base_x = (float)ring.center.x;
  const float base_y = (float)(box->y1 + 1) + (float)ring.width / 2;
  const float tip_x = forward ? base_x + head * 1.2f : base_x - head * 1.2f;
  const float arrow[6] = {base_x, base_y - head, base_x, base_y + head, tip_x, base_y};
  triangle(layer, colour, arrow);
  if (!number) return;
  char text[8];
  snprintf(text, sizeof text, "%d", number);
  lv_draw_label_dsc_t label;
  lv_draw_label_dsc_init(&label);
  label.color = colour;
  label.font = number_font(size);
  label.text = text;
  label.text_local = 1;
  label.align = LV_TEXT_ALIGN_CENTER;
  const int line = lv_font_get_line_height(label.font);
  const lv_area_t area = {box->x1, box->y1 + (size - line) / 2 + 1, box->x2,
    box->y1 + (size + line) / 2 + 1};
  lv_draw_label(layer, &label, &area);
}

static void draw_live(lv_layer_t *layer, const lv_area_t *box) {
  const float size = (float)lv_area_get_width(box);
  const float dot = (float)RECORD_DOT_SIZE;
  const float offset = (size - dot) / 2;
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = lv_color_hex(COLOUR_PRIMARY);
  rect.radius = LV_RADIUS_CIRCLE;
  const int32_t x = box->x1 + (int32_t)offset;
  const int32_t y = box->y1 + (int32_t)offset;
  const lv_area_t area = {x, y, x + (int32_t)dot - 1, y + (int32_t)dot - 1};
  lv_draw_rect(layer, &rect, &area);
}

static void draw_tick(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  disc(layer, colour, box);
  const lv_color_t mark = lv_color_hex(COLOUR_BG);
  const float corner[2] = {0.44f, 0.66f};
  stroke(layer, box, mark, (const float[2]){0.28f, 0.5f}, corner);
  stroke(layer, box, mark, corner, (const float[2]){0.72f, 0.34f});
}

static void draw_star(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  const float size = (float)lv_area_get_width(box);
  const float centre_x = (float)box->x1 + size * 0.5f;
  const float centre_y = (float)box->y1 + size * 0.54f;
  float corners[STAR_CORNERS * 2];
  for (int i = 0; i < STAR_CORNERS; i++) {
    const float reach = size * (i % 2 ? STAR_INNER_RATIO : STAR_OUTER_RATIO);
    const float angle = (TOP_DEGREES + i * 36) * 3.14159265f / 180;
    corners[i * 2] = centre_x + reach * cosf(angle);
    corners[i * 2 + 1] = centre_y + reach * sinf(angle);
  }
  for (int i = 0; i < STAR_CORNERS; i++) {
    const int next = (i + 1) % STAR_CORNERS;
    const float points[6] = {centre_x, centre_y, corners[i * 2], corners[i * 2 + 1],
      corners[next * 2], corners[next * 2 + 1]};
    triangle(layer, colour, points);
  }
}

static void draw_warning(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  draw_mask(layer, box, colour, warning_mask(lv_area_get_width(box)));
}

static void draw_mask(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour,
  const lv_image_dsc_t *mask) {
  if (!mask) return;
  lv_draw_image_dsc_t image;
  lv_draw_image_dsc_init(&image);
  image.src = mask;
  image.recolor = colour;
  image.recolor_opa = LV_OPA_COVER;
  lv_draw_image(layer, &image, box);
}

static const lv_image_dsc_t *warning_mask(int size) {
  static lv_image_dsc_t masks[WARNING_SIZES];
  static int count;
  for (int i = 0; i < count; i++) if (masks[i].header.w == (uint32_t)size) return &masks[i];
  if (count == WARNING_SIZES) return NULL;
  const uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)size, LV_COLOR_FORMAT_A8);
  uint8_t *data = lv_malloc(stride * (uint32_t)size);
  if (!data) return NULL;
  lv_memzero(data, stride * (uint32_t)size);
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) data[(uint32_t)y * stride + (uint32_t)x] = warning_cover(x, y, size);
  }
  lv_image_dsc_t *mask = &masks[count++];
  mask->header.magic = LV_IMAGE_HEADER_MAGIC;
  mask->header.cf = LV_COLOR_FORMAT_A8;
  mask->header.w = (uint32_t)size;
  mask->header.h = (uint32_t)size;
  mask->header.stride = stride;
  mask->data = data;
  mask->data_size = stride * (uint32_t)size;
  return mask;
}

static uint8_t warning_cover(int x, int y, int size) {
  static const float corners[3][2] = {{9, 3.745f}, {14.645f, 13.6f}, {3.355f, 13.6f}};
  const float unit = (float)size / WARNING_GRID;
  const float at[2] = {((float)x + 0.5f) / unit, ((float)y + 0.5f) / unit};
  float edge = WARNING_GRID;
  int inside = 1;
  for (int i = 0; i < 3; i++) {
    const float *from = corners[i];
    const float *to = corners[(i + 1) % 3];
    edge = fminf(edge, segment_distance(at, from, to));
    const float side = (to[0] - from[0]) * (at[1] - from[1]) - (to[1] - from[1]) * (at[0] - from[0]);
    if (side < 0) inside = 0;
  }
  const float stem = segment_distance(at, (const float[2]){9, 6.6f}, (const float[2]){9, 10.6f});
  const float dot = hypotf(at[0] - 9, at[1] - 13.3f);
  const float solid = inside ? 1 : pixel_cover((WARNING_CORNER - edge) * unit);
  const float mark = fmaxf(pixel_cover((WARNING_STEM - stem) * unit),
    pixel_cover((WARNING_DOT - dot) * unit));
  return (uint8_t)lroundf(255 * solid * (1 - mark));
}

static float segment_distance(const float at[2], const float from[2], const float to[2]) {
  const float along_x = to[0] - from[0];
  const float along_y = to[1] - from[1];
  const float part = ((at[0] - from[0]) * along_x + (at[1] - from[1]) * along_y) /
    (along_x * along_x + along_y * along_y);
  const float nearest = part < 0 ? 0 : part > 1 ? 1 : part;
  return hypotf(at[0] - from[0] - nearest * along_x, at[1] - from[1] - nearest * along_y);
}

static float pixel_cover(float depth) {
  return depth < -0.5f ? 0 : depth > 0.5f ? 1 : depth + 0.5f;
}

static void draw_danger(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour) {
  disc(layer, colour, box);
  const lv_color_t mark = lv_color_hex(COLOUR_BG);
  stroke(layer, box, mark, (const float[2]){0.34f, 0.34f}, (const float[2]){0.66f, 0.66f});
  stroke(layer, box, mark, (const float[2]){0.66f, 0.34f}, (const float[2]){0.34f, 0.66f});
}

static void disc(lv_layer_t *layer, lv_color_t colour, const lv_area_t *box) {
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = colour;
  rect.radius = LV_RADIUS_CIRCLE;
  lv_draw_rect(layer, &rect, box);
}

static void stroke(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, const float from[2],
  const float to[2]) {
  stroke_of(layer, box, colour, STROKE_RATIO, from, to);
}

static void stroke_of(lv_layer_t *layer, const lv_area_t *box, lv_color_t colour, float ratio,
  const float from[2], const float to[2]) {
  const float size = (float)lv_area_get_width(box);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = colour;
  line.width = (int32_t)(size * ratio + 0.5f);
  line.round_start = 1;
  line.round_end = 1;
  line.p1.x = (float)box->x1 + size * from[0];
  line.p1.y = (float)box->y1 + size * from[1];
  line.p2.x = (float)box->x1 + size * to[0];
  line.p2.y = (float)box->y1 + size * to[1];
  lv_draw_line(layer, &line);
}

static void triangle(lv_layer_t *layer, lv_color_t colour, const float points[6]) {
  lv_draw_triangle_dsc_t shape;
  lv_draw_triangle_dsc_init(&shape);
  shape.color = colour;
  shape.opa = LV_OPA_COVER;
  for (int i = 0; i < 3; i++) {
    shape.p[i].x = points[i * 2];
    shape.p[i].y = points[i * 2 + 1];
  }
  lv_draw_triangle(layer, &shape);
}

static void rounded_box(lv_layer_t *layer, lv_color_t colour, float x, float y, float width,
  float height) {
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = colour;
  rect.radius = (int32_t)(width / 3);
  const lv_area_t area = {(int32_t)x, (int32_t)y, (int32_t)(x + width) - 1,
    (int32_t)(y + height) - 1};
  lv_draw_rect(layer, &rect, &area);
}

static const lv_font_t *number_font(int size) {
  static lv_font_t *font;
  static int font_size;
  const int wanted = (int)((float)size * NUMBER_FONT_RATIO + 0.5f);
  if (font && font_size == wanted) return font;
  if (font) lv_tiny_ttf_destroy(font);
  font = lv_tiny_ttf_create_data(figtree_bold, figtree_bold_size, wanted);
  font_size = wanted;
  return font;
}
