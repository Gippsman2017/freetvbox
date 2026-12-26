#include <stdlib.h>
#include "four_three_picture.h"
#include "lodepng/lodepng.h"
#include "ui_settings_rows.h"

#define PREVIEW_WIDTH ui_px(320)
#define PREVIEW_HEIGHT ui_px(180)
#define PREVIEW_RADIUS ui_px(8)
#define PREVIEW_OUTLINE ui_px(2)
#define PREVIEW_ROWS_GAP ui_px(16)
#define PREVIEW_TEXT_GAP ui_px(28)
#define PREVIEW_OUTLINE_COLOUR 0x303d4a
#define TEXT_WIDTH ui_px(540)
#define TEXT_GAP ui_px(12)

struct crop {
  int top;
  int rows;
};

static const char *const choice_names[UI_FOUR_THREE_COUNT] = {
  "Black bars at the sides", "Fill the screen", "Stretch",
};
static const char *const captions[UI_FOUR_THREE_COUNT] = {
  "Shows the whole picture. Black bars fill the sides of the screen.",
  "Fills the screen. The top and bottom of the picture are cut off.",
  "Fills the screen. People and shapes look wider.",
};

static lv_obj_t *choice_rows[UI_FOUR_THREE_COUNT];
static lv_obj_t *preview;
static lv_obj_t *caption;
static lv_image_dsc_t previews[UI_FOUR_THREE_COUNT];
static enum ui_four_three chosen = UI_FOUR_THREE_BARS;
static int shown = -1;
static void (*choose_shape)(enum ui_four_three choice);

static void build_preview(lv_obj_t *page, int y);
static void build_text(lv_obj_t *page, int y);
static lv_obj_t *build_text_line(lv_obj_t *column, uint32_t colour);
static void show_choice(int choice);
static void draw_previews(void);
static void draw_preview(int choice, const unsigned char *source, int width, int height);
static uint32_t average(const unsigned char *source, int width, const lv_area_t *area);
static uint32_t rounded(uint32_t pixel, int x, int y);

void ui_four_three_create(lv_obj_t *page) {
  lv_obj_t *list = ui_settings_list(page, UI_FOUR_THREE_COUNT);
  for (int i = 0; i < UI_FOUR_THREE_COUNT; i++) {
    choice_rows[i] = ui_settings_choice_create(list, choice_names[i]);
  }
  const int y = ui_settings_row_y(UI_FOUR_THREE_COUNT) + PREVIEW_ROWS_GAP;
  build_preview(page, y);
  build_text(page, y);
}

void ui_four_three_refresh(int focused_row) {
  for (int i = 0; i < UI_FOUR_THREE_COUNT; i++) {
    ui_settings_row_mark_chosen(choice_rows[i], i == (int)chosen);
    ui_settings_row_focus(choice_rows[i], i == focused_row);
  }
  if (focused_row >= 0) show_choice(focused_row);
}

void ui_four_three_choose(int row) {
  if (row < 0 || row >= UI_FOUR_THREE_COUNT) return;
  chosen = (enum ui_four_three)row;
  if (choose_shape) choose_shape(chosen);
}

int ui_four_three_row(void) {
  return chosen;
}

const char *ui_four_three_summary(void) {
  return choice_names[chosen];
}

void ui_set_four_three(enum ui_four_three choice) {
  chosen = choice < UI_FOUR_THREE_COUNT ? choice : UI_FOUR_THREE_BARS;
  ui_settings_refresh_status();
}

void ui_set_four_three_handler(void (*choose)(enum ui_four_three choice)) {
  choose_shape = choose;
}

static void build_preview(lv_obj_t *page, int y) {
  lv_obj_t *outline = lv_obj_create(page);
  lv_obj_remove_style_all(outline);
  lv_obj_set_pos(outline, ui_px(4) - PREVIEW_OUTLINE, y - PREVIEW_OUTLINE);
  lv_obj_set_size(outline, PREVIEW_WIDTH + 2 * PREVIEW_OUTLINE,
    PREVIEW_HEIGHT + 2 * PREVIEW_OUTLINE);
  lv_obj_set_style_radius(outline, PREVIEW_RADIUS + PREVIEW_OUTLINE, 0);
  lv_obj_set_style_border_width(outline, PREVIEW_OUTLINE, 0);
  lv_obj_set_style_border_color(outline, lv_color_hex(PREVIEW_OUTLINE_COLOUR), 0);
  lv_obj_remove_flag(outline, LV_OBJ_FLAG_SCROLLABLE);
  preview = lv_image_create(outline);
  lv_obj_set_pos(preview, 0, 0);
}

static void build_text(lv_obj_t *page, int y) {
  lv_obj_t *column = lv_obj_create(page);
  lv_obj_remove_style_all(column);
  lv_obj_set_pos(column, ui_px(4) + PREVIEW_WIDTH + PREVIEW_TEXT_GAP, y);
  lv_obj_set_size(column, TEXT_WIDTH, PREVIEW_HEIGHT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(column, TEXT_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  caption = build_text_line(column, COLOUR_TEXT_1);
  ui_set_wrapped_text(build_text_line(column, COLOUR_TEXT_2),
    "For older programmes made for square TVs. Widescreen programmes stay the same.");
}

static lv_obj_t *build_text_line(lv_obj_t *column, uint32_t colour) {
  lv_obj_t *label = ui_text(column, ui_fonts.body, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, TEXT_WIDTH);
  return label;
}

static void show_choice(int choice) {
  if (choice == shown || choice >= UI_FOUR_THREE_COUNT) return;
  shown = choice;
  ui_set_wrapped_text(caption, captions[choice]);
  if (!previews[choice].data) draw_previews();
  if (previews[choice].data) lv_image_set_src(preview, &previews[choice]);
}

static void draw_previews(void) {
  unsigned char *source = NULL;
  unsigned width = 0;
  unsigned height = 0;
  if (!lodepng_decode24(&source, &width, &height, four_three_picture,
      sizeof four_three_picture)) {
    for (int i = 0; i < UI_FOUR_THREE_COUNT; i++) {
      draw_preview(i, source, (int)width, (int)height);
    }
  }
  free(source);
}

static void draw_preview(int choice, const unsigned char *source, int width, int height) {
  const int across = PREVIEW_WIDTH;
  const int down = PREVIEW_HEIGHT;
  uint32_t *pixels = malloc((size_t)across * (size_t)down * sizeof *pixels);
  if (!pixels) return;
  const int filling = choice == UI_FOUR_THREE_FILL;
  const struct crop crop = {filling ? height / 8 : 0, filling ? height * 3 / 4 : height};
  const int picture_width = choice == UI_FOUR_THREE_BARS ? down * 4 / 3 : across;
  const int left = (across - picture_width) / 2;
  for (int y = 0; y < down; y++) {
    lv_area_t area;
    area.y1 = crop.top + y * crop.rows / down;
    area.y2 = LV_MAX(crop.top + (y + 1) * crop.rows / down - 1, area.y1);
    for (int x = 0; x < across; x++) {
      const int column = x - left;
      area.x1 = column * width / picture_width;
      area.x2 = LV_MAX((column + 1) * width / picture_width - 1, area.x1);
      const int inside = column >= 0 && column < picture_width;
      const uint32_t pixel = inside ? average(source, width, &area) : 0xff000000U;
      pixels[y * across + x] = rounded(pixel, x, y);
    }
  }
  previews[choice] = (lv_image_dsc_t){
    .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_ARGB8888,
      .w = (uint32_t)across, .h = (uint32_t)down, .stride = (uint32_t)across * 4},
    .data_size = (uint32_t)across * (uint32_t)down * 4,
    .data = (const uint8_t *)pixels,
  };
}

static uint32_t average(const unsigned char *source, int width, const lv_area_t *area) {
  uint32_t sums[3] = {0};
  for (int y = area->y1; y <= area->y2; y++) {
    const unsigned char *pixel = source + ((size_t)y * (size_t)width + (size_t)area->x1) * 3;
    for (int x = area->x1; x <= area->x2; x++, pixel += 3) {
      for (int i = 0; i < 3; i++) sums[i] += pixel[i];
    }
  }
  const uint32_t count = (uint32_t)lv_area_get_size(area);
  return 0xff000000U | sums[0] / count << 16 | sums[1] / count << 8 | sums[2] / count;
}

static uint32_t rounded(uint32_t pixel, int x, int y) {
  const int radius = PREVIEW_RADIUS;
  const int from_left = LV_MIN(x, PREVIEW_WIDTH - 1 - x);
  const int from_top = LV_MIN(y, PREVIEW_HEIGHT - 1 - y);
  if (from_left >= radius || from_top >= radius) return pixel;
  const int across = 2 * (radius - from_left) - 1;
  const int down = 2 * (radius - from_top) - 1;
  return across * across + down * down > 4 * radius * radius ? 0 : pixel;
}
