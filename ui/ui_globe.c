#include <math.h>
#include "ui_internal.h"

#define GLOBE_SIZES 6
#define GLOBE_GRID 24.0f
#define GLOBE_CENTRE 12.0f
#define GLOBE_RADIUS 9.5f
#define GLOBE_SIDE 4.2f
#define GLOBE_LINE 1.0f
#define GLOBE_SMALLEST_LINE 0.75f

static uint8_t globe_cover(int x, int y, int size);
static float line_cover(float distance, float half_line, float unit);

const lv_image_dsc_t *ui_globe_mask(int size) {
  static lv_image_dsc_t masks[GLOBE_SIZES];
  static int count;
  for (int i = 0; i < count; i++) if (masks[i].header.w == (uint32_t)size) return &masks[i];
  if (count == GLOBE_SIZES) return NULL;
  const uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)size, LV_COLOR_FORMAT_A8);
  uint8_t *data = lv_malloc(stride * (uint32_t)size);
  if (!data) return NULL;
  lv_memzero(data, stride * (uint32_t)size);
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) data[(uint32_t)y * stride + (uint32_t)x] = globe_cover(x, y, size);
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

static uint8_t globe_cover(int x, int y, int size) {
  const float unit = (float)size / GLOBE_GRID;
  const float half_line = fmaxf(GLOBE_LINE, GLOBE_SMALLEST_LINE / unit);
  const float across = fabsf(((float)x + 0.5f) / unit - GLOBE_CENTRE);
  const float down = fabsf(((float)y + 0.5f) / unit - GLOBE_CENTRE);
  const float out = hypotf(across, down);
  const float bend = (GLOBE_RADIUS * GLOBE_RADIUS + GLOBE_SIDE * GLOBE_SIDE) / (2 * GLOBE_SIDE);
  const float side = fabsf(hypotf(across + bend - GLOBE_SIDE, down) - bend);
  const float inside = out < GLOBE_RADIUS ? 1 : 0;
  const float rim = line_cover(fabsf(out - GLOBE_RADIUS), half_line, unit);
  const float middle = inside * line_cover(down, half_line, unit);
  const float meridian = inside * line_cover(side, half_line, unit);
  return (uint8_t)lroundf(255 * fmaxf(rim, fmaxf(middle, meridian)));
}

static float line_cover(float distance, float half_line, float unit) {
  const float depth = (half_line - distance) * unit;
  return depth < -0.5f ? 0 : depth > 0.5f ? 1 : depth + 0.5f;
}
