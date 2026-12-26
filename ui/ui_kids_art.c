#include <math.h>
#include <stdlib.h>
#include "fonts.h"
#include "ui_kids_art.h"

#define ICON_GRID 24.0f
#define MOON_GRID 100.0f
#define ICON_STROKE 1.1f
#define CLOCK_STROKE 1.0f
#define TICK_STROKE 1.5f
#define CLOCK_RADIUS 9.5f
#define MASK_LIMIT 24
#define PAD_POINTS 39
#define RING_RADIUS 0.46f
#define RING_STROKE 0.07f
#define RING_FULL 1000
#define COLOUR_RING 0x303d4a
#define SKY_CENTRE_Y 0.28f
#define SKY_REACH 0.62f
#define SKY_LIGHT 0x1c2b45
#define DITHER_SIDE 4

struct mask {
  enum ui_kids_icon icon;
  int size;
  lv_image_dsc_t image;
};

struct font_choice {
  const unsigned char *data;
  const size_t *size;
  int height;
};

static const float pad_outline[PAD_POINTS][2] = {
  {7.00f, 6.50f}, {17.00f, 6.50f}, {18.03f, 6.60f}, {19.01f, 6.92f}, {19.91f, 7.42f},
  {20.68f, 8.10f}, {21.30f, 8.93f}, {21.74f, 9.86f}, {21.98f, 10.87f}, {22.00f, 11.90f},
  {21.60f, 15.90f}, {21.42f, 16.64f}, {21.02f, 17.30f}, {20.46f, 17.81f}, {19.77f, 18.14f},
  {19.01f, 18.25f}, {18.26f, 18.14f}, {17.57f, 17.81f}, {17.00f, 17.30f}, {15.20f, 15.00f},
  {8.80f, 15.00f}, {7.00f, 17.30f}, {6.43f, 17.81f}, {5.74f, 18.14f}, {4.99f, 18.25f},
  {4.23f, 18.14f}, {3.54f, 17.81f}, {2.98f, 17.30f}, {2.58f, 16.64f}, {2.40f, 15.90f},
  {2.00f, 11.90f}, {2.02f, 10.87f}, {2.26f, 9.86f}, {2.70f, 8.93f}, {3.32f, 8.10f},
  {4.09f, 7.42f}, {4.99f, 6.92f}, {5.97f, 6.60f}, {7.00f, 6.50f},
};

static const struct font_choice font_choices[UI_KIDS_FONTS] = {
  [UI_KIDS_FONT_HEADING] = {figtree_extrabold, &figtree_extrabold_size, 72},
  [UI_KIDS_FONT_COUNT_DOWN] = {figtree_extrabold, &figtree_extrabold_size, 40},
  [UI_KIDS_FONT_HEAD] = {figtree_extrabold, &figtree_extrabold_size, 38},
  [UI_KIDS_FONT_MESSAGE] = {figtree_bold, &figtree_bold_size, 28},
  [UI_KIDS_FONT_CARD] = {figtree_extrabold, &figtree_extrabold_size, 33},
  [UI_KIDS_FONT_CARD_30] = {figtree_extrabold, &figtree_extrabold_size, 30},
  [UI_KIDS_FONT_CARD_27] = {figtree_extrabold, &figtree_extrabold_size, 27},
  [UI_KIDS_FONT_CARD_24] = {figtree_extrabold, &figtree_extrabold_size, 24},
  [UI_KIDS_FONT_WARNING] = {figtree_bold, &figtree_bold_size, 30},
  [UI_KIDS_FONT_LINE] = {figtree_medium, &figtree_medium_size, 26},
  [UI_KIDS_FONT_SMALL] = {figtree_medium, &figtree_medium_size, 20},
};

static const lv_image_dsc_t *mask_of(enum ui_kids_icon icon, int size);
static float depth_at(enum ui_kids_icon icon, float x, float y);
static float tv_depth(float x, float y);
static float recording_depth(float x, float y);
static float game_depth(float x, float y);
static float clock_depth(float x, float y);
static float moon_depth(float x, float y);
static float tick_depth(float x, float y);
static float box_line(float x, float y, const float box[4], float radius);
static float line(float x, float y, const float ends[4]);
static float coverage(float depth);
static void draw_ring(lv_event_t *event);
static uint32_t mixed(uint32_t from, uint32_t to, float part, float dither);

lv_obj_t *ui_kids_icon_create(lv_obj_t *parent, enum ui_kids_icon icon, int size,
  uint32_t colour) {
  lv_obj_t *image = lv_image_create(parent);
  const lv_image_dsc_t *mask = mask_of(icon, size);
  if (mask) lv_image_set_src(image, mask);
  lv_obj_set_size(image, size, size);
  lv_obj_set_style_image_recolor(image, lv_color_hex(colour), 0);
  lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
  return image;
}

lv_obj_t *ui_kids_ring_create(lv_obj_t *parent, int size) {
  lv_obj_t *ring = lv_obj_create(parent);
  lv_obj_remove_style_all(ring);
  lv_obj_set_size(ring, size, size);
  lv_obj_remove_flag(ring, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(ring, draw_ring, LV_EVENT_DRAW_MAIN, NULL);
  return ring;
}

void ui_kids_ring_set(lv_obj_t *ring, int share_per_mille) {
  if ((int)(intptr_t)lv_obj_get_user_data(ring) == share_per_mille) return;
  lv_obj_set_user_data(ring, (void *)(intptr_t)share_per_mille);
  lv_obj_invalidate(ring);
}

const lv_font_t *ui_kids_font(enum ui_kids_font font) {
  static lv_font_t *fonts[UI_KIDS_FONTS];
  const struct font_choice *choice = &font_choices[font];
  if (!fonts[font]) {
    fonts[font] = lv_tiny_ttf_create_data(choice->data, *choice->size, ui_px(choice->height));
  }
  return fonts[font];
}

void ui_kids_round_corners(uint32_t *pixels, int width, int height, int radius) {
  for (int y = 0; y < radius; y++) {
    for (int x = 0; x < radius; x++) {
      const float away = hypotf((float)radius - (float)x - 0.5f, (float)radius - (float)y - 0.5f);
      const uint32_t alpha = (uint32_t)lroundf(255 * coverage((float)radius - away));
      const int corners[4] = {y * width + x, y * width + width - 1 - x,
        (height - 1 - y) * width + x, (height - 1 - y) * width + width - 1 - x};
      for (int i = 0; i < 4; i++) {
        pixels[corners[i]] = (pixels[corners[i]] & 0xffffffU) | alpha << 24;
      }
    }
  }
}

uint32_t *ui_kids_night_sky(int width, int height) {
  static const uint8_t order[DITHER_SIDE][DITHER_SIDE] = {
    {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5},
  };
  uint32_t *pixels = malloc((size_t)width * (size_t)height * sizeof *pixels);
  if (!pixels) return NULL;
  const float centre_x = (float)width / 2;
  const float centre_y = (float)height * SKY_CENTRE_Y;
  const float reach = hypotf(centre_x, (float)height - centre_y) * SKY_REACH;
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      const float away = hypotf((float)x + 0.5f - centre_x, (float)y + 0.5f - centre_y) / reach;
      const float dither = ((float)order[y % DITHER_SIDE][x % DITHER_SIDE] + 0.5f) / 16;
      pixels[y * width + x] = mixed(SKY_LIGHT, COLOUR_BG, away > 1 ? 1 : away, dither);
    }
  }
  return pixels;
}

static uint32_t mixed(uint32_t from, uint32_t to, float part, float dither) {
  uint32_t colour = 0xff000000U;
  for (int shift = 0; shift < 24; shift += 8) {
    const float start = (float)(from >> shift & 0xff);
    const float end = (float)(to >> shift & 0xff);
    colour |= (uint32_t)(start + (end - start) * part + dither) << shift;
  }
  return colour;
}

static const lv_image_dsc_t *mask_of(enum ui_kids_icon icon, int size) {
  static struct mask masks[MASK_LIMIT];
  static int count;
  for (int i = 0; i < count; i++) {
    if (masks[i].icon == icon && masks[i].size == size) return &masks[i].image;
  }
  if (count == MASK_LIMIT) return NULL;
  const uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)size, LV_COLOR_FORMAT_A8);
  uint8_t *data = calloc((size_t)size, stride);
  if (!data) return NULL;
  const float grid = icon == UI_KIDS_ICON_MOON ? MOON_GRID : ICON_GRID;
  const float unit = (float)size / grid;
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      const float depth = depth_at(icon, ((float)x + 0.5f) / unit, ((float)y + 0.5f) / unit);
      data[(uint32_t)y * stride + (uint32_t)x] = (uint8_t)lroundf(255 * coverage(depth * unit));
    }
  }
  struct mask *mask = &masks[count++];
  *mask = (struct mask){.icon = icon, .size = size};
  mask->image.header.magic = LV_IMAGE_HEADER_MAGIC;
  mask->image.header.cf = LV_COLOR_FORMAT_A8;
  mask->image.header.w = (uint32_t)size;
  mask->image.header.h = (uint32_t)size;
  mask->image.header.stride = stride;
  mask->image.data = data;
  mask->image.data_size = stride * (uint32_t)size;
  return &mask->image;
}

static float depth_at(enum ui_kids_icon icon, float x, float y) {
  if (icon == UI_KIDS_ICON_TV) return tv_depth(x, y);
  if (icon == UI_KIDS_ICON_RECORDING) return recording_depth(x, y);
  if (icon == UI_KIDS_ICON_GAME) return game_depth(x, y);
  if (icon == UI_KIDS_ICON_TICK) return tick_depth(x, y);
  return icon == UI_KIDS_ICON_CLOCK ? clock_depth(x, y) : moon_depth(x, y);
}

static float tv_depth(float x, float y) {
  const float set = box_line(x, y, (const float[4]){2.5f, 7, 21.5f, 20}, 2.6f);
  const float left = line(x, y, (const float[4]){7.5f, 2.5f, 12, 7});
  const float right = line(x, y, (const float[4]){12, 7, 16.5f, 2.5f});
  return ICON_STROKE - fminf(set, fminf(left, right));
}

static float recording_depth(float x, float y) {
  static const float corners[4][2] = {{10, 8.8f}, {15.2f, 12}, {10, 15.2f}, {10, 8.8f}};
  const float frame = box_line(x, y, (const float[4]){2.5f, 4.5f, 21.5f, 19.5f}, 2.6f);
  float edge = ICON_GRID;
  int inside = 1;
  for (int i = 0; i < 3; i++) {
    const float *from = corners[i];
    const float *to = corners[i + 1];
    edge = fminf(edge, line(x, y, (const float[4]){from[0], from[1], to[0], to[1]}));
    if ((to[0] - from[0]) * (y - from[1]) - (to[1] - from[1]) * (x - from[0]) < 0) inside = 0;
  }
  return ICON_STROKE - fminf(frame, inside ? 0 : edge);
}

static float game_depth(float x, float y) {
  float edge = ICON_GRID;
  for (int i = 0; i + 1 < PAD_POINTS; i++) {
    const float *from = pad_outline[i];
    const float *to = pad_outline[i + 1];
    edge = fminf(edge, line(x, y, (const float[4]){from[0], from[1], to[0], to[1]}));
  }
  edge = fminf(edge, line(x, y, (const float[4]){8, 9.2f, 8, 12.8f}));
  edge = fminf(edge, line(x, y, (const float[4]){6.2f, 11, 9.8f, 11}));
  const float button = hypotf(x - 16.2f, y - 11) - 1;
  return ICON_STROKE - fminf(edge, button);
}

static float clock_depth(float x, float y) {
  const float face = fabsf(hypotf(x - 12, y - 12) - CLOCK_RADIUS);
  const float hour = line(x, y, (const float[4]){12, 6.5f, 12, 12});
  const float minute = line(x, y, (const float[4]){12, 12, 15.6f, 14.4f});
  return CLOCK_STROKE - fminf(face, fminf(hour, minute));
}

static float moon_depth(float x, float y) {
  const float disc = 22 - hypotf(x - 47.465f, y - 48.714f);
  const float shadow = hypotf(x - 58, y - 44.5f) - 18.848f;
  return fminf(disc, shadow);
}

static float tick_depth(float x, float y) {
  const float down = line(x, y, (const float[4]){4.5f, 12.5f, 10, 18});
  const float up = line(x, y, (const float[4]){10, 18, 20, 7});
  return TICK_STROKE - fminf(down, up);
}

static float box_line(float x, float y, const float box[4], float radius) {
  const float half_width = (box[2] - box[0]) / 2 - radius;
  const float half_height = (box[3] - box[1]) / 2 - radius;
  const float out_x = fabsf(x - (box[0] + box[2]) / 2) - half_width;
  const float out_y = fabsf(y - (box[1] + box[3]) / 2) - half_height;
  const float outside = hypotf(fmaxf(out_x, 0), fmaxf(out_y, 0));
  return fabsf(outside + fminf(fmaxf(out_x, out_y), 0) - radius);
}

static float line(float x, float y, const float ends[4]) {
  const float along_x = ends[2] - ends[0];
  const float along_y = ends[3] - ends[1];
  const float part = ((x - ends[0]) * along_x + (y - ends[1]) * along_y) /
    (along_x * along_x + along_y * along_y);
  const float nearest = part < 0 ? 0 : part > 1 ? 1 : part;
  return hypotf(x - ends[0] - nearest * along_x, y - ends[1] - nearest * along_y);
}

static float coverage(float depth) {
  return depth < -0.5f ? 0 : depth > 0.5f ? 1 : depth + 0.5f;
}

static void draw_ring(lv_event_t *event) {
  lv_obj_t *ring = lv_event_get_target_obj(event);
  lv_layer_t *layer = lv_event_get_layer(event);
  const int share = (int)(intptr_t)lv_obj_get_user_data(ring);
  lv_area_t box;
  lv_obj_get_coords(ring, &box);
  const float size = (float)lv_area_get_width(&box);
  const int32_t stroke = lroundf(size * RING_STROKE);
  const int32_t reach = lroundf(size * (RING_RADIUS + RING_STROKE / 2));
  const lv_point_t centre = {box.x1 + lv_area_get_width(&box) / 2,
    box.y1 + lv_area_get_height(&box) / 2};
  const lv_area_t disc = {centre.x - reach, centre.y - reach, centre.x + reach - 1,
    centre.y + reach - 1};
  lv_draw_rect_dsc_t face;
  lv_draw_rect_dsc_init(&face);
  face.radius = LV_RADIUS_CIRCLE;
  face.bg_color = lv_color_hex(COLOUR_BG);
  face.border_color = lv_color_hex(COLOUR_RING);
  face.border_width = stroke;
  lv_draw_rect(layer, &face, &disc);
  if (share <= 0) return;
  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.center = centre;
  arc.radius = (uint16_t)reach;
  arc.width = stroke;
  arc.color = lv_color_hex(COLOUR_BRAND_YELLOW);
  arc.rounded = share < RING_FULL;
  arc.start_angle = 270;
  arc.end_angle = share >= RING_FULL ? 630 : 270 + (lv_value_precise_t)share * 360 / RING_FULL;
  lv_draw_arc(layer, &arc);
}
