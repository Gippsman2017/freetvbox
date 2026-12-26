#include <string.h>
#include "ui_internal.h"
#include "ui_kids.h"

#define LOGO_LIMIT 64
#define STREAM_LOGO_LIMIT 32

static const int logo_sizes[UI_LOGO_SIZE_COUNT][2] = {
  {UI_LOGO_GUIDE_WIDTH, UI_LOGO_GUIDE_HEIGHT},
  {UI_LOGO_ROW_WIDTH, UI_LOGO_ROW_HEIGHT},
  {UI_LOGO_SHEET_WIDTH, UI_LOGO_SHEET_HEIGHT},
};

static int numbers[LOGO_LIMIT];
static lv_image_dsc_t images[LOGO_LIMIT][UI_LOGO_SIZE_COUNT];
static int logo_count;
static int stream_numbers[STREAM_LOGO_LIMIT];
static lv_image_dsc_t stream_images[STREAM_LOGO_LIMIT][UI_LOGO_SIZE_COUNT];
static int stream_logo_count;

void ui_describe_xrgb(lv_image_dsc_t *image, const uint32_t *pixels, int width, int height) {
  ui_describe_argb(image, pixels, width, height);
  image->header.cf = LV_COLOR_FORMAT_XRGB8888;
}

static void describe_logo(lv_image_dsc_t images_of_one[UI_LOGO_SIZE_COUNT],
  const struct ui_channel_logo *logo);
static const uint32_t *pixels_of(const struct ui_channel_logo *logo, enum ui_logo_size size);

void ui_set_channel_logos(const struct ui_channel_logo *logos, int count) {
  logo_count = count > LOGO_LIMIT ? LOGO_LIMIT : count;
  for (int i = 0; i < logo_count; i++) {
    numbers[i] = logos[i].number;
    describe_logo(images[i], &logos[i]);
  }
  ui_live_logos_changed();
  ui_guide_logos_changed();
  ui_kids_logos_changed();
}

void ui_set_stream_logos(const struct ui_channel_logo *logos, int count) {
  if (!count && !stream_logo_count) return;
  stream_logo_count = count > STREAM_LOGO_LIMIT ? STREAM_LOGO_LIMIT : count;
  for (int i = 0; i < stream_logo_count; i++) {
    stream_numbers[i] = logos[i].number;
    describe_logo(stream_images[i], &logos[i]);
  }
  if (logo_count) ui_live_logos_changed();
}

const lv_image_dsc_t *ui_logo_of(int number, enum ui_logo_size size) {
  for (int i = 0; i < logo_count; i++) if (numbers[i] == number) return &images[i][size];
  for (int i = 0; logo_count && i < stream_logo_count; i++) {
    if (stream_numbers[i] == number) return &stream_images[i][size];
  }
  return NULL;
}

static void describe_logo(lv_image_dsc_t images_of_one[UI_LOGO_SIZE_COUNT],
  const struct ui_channel_logo *logo) {
  for (int size = 0; size < UI_LOGO_SIZE_COUNT; size++) {
    ui_describe_argb(&images_of_one[size], pixels_of(logo, (enum ui_logo_size)size),
      ui_px(logo_sizes[size][0]), ui_px(logo_sizes[size][1]));
  }
}

int ui_logos_shown(void) {
  return logo_count > 0;
}

void ui_describe_argb(lv_image_dsc_t *image, const uint32_t *pixels, int width, int height) {
  memset(image, 0, sizeof *image);
  image->header.magic = LV_IMAGE_HEADER_MAGIC;
  image->header.cf = LV_COLOR_FORMAT_ARGB8888;
  image->header.w = (uint32_t)width;
  image->header.h = (uint32_t)height;
  image->header.stride = (uint32_t)width * 4;
  image->data_size = (uint32_t)(width * height * 4);
  image->data = (const uint8_t *)pixels;
}

static const uint32_t *pixels_of(const struct ui_channel_logo *logo, enum ui_logo_size size) {
  if (size == UI_LOGO_GUIDE) return logo->guide;
  return size == UI_LOGO_ROW ? logo->row : logo->sheet;
}
