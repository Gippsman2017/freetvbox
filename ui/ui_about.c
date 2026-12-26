#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define ABOUT_X ui_px(4)
#define LINE_GAP ui_px(8)
#define BLOCK_GAP ui_px(28)
#define QR_SIZE ui_px(144)
#define QR_MODULES 29
#define QR_MARGIN ((QR_SIZE - QR_SIZE / QR_MODULES * QR_MODULES) / 2)
#define QR_X (ABOUT_X - QR_MARGIN)
#define QR_TEXT_GAP ui_px(12)
#define CREDITS_X ui_px(480)
#define CREDITS_WIDTH (CONTENT_WIDTH - CREDITS_X - ROW_INSET)
#define CREDIT_ROW_HEIGHT ui_px(48)
#define CREDIT_ROW_GAP ui_px(8)
#define CREDIT_PAD ui_px(20)
#define REPO_ADDRESS "https://github.com/furey/freetvbox"

struct credit {
  const char *name;
  const char *licence;
};

static const struct credit credits[] = {
  {"LVGL", "MIT"},
  {"cJSON", "MIT"},
  {"lodepng", "zlib"},
  {"Figtree font", "SIL OFL"},
  {"TVHeadend", "GPL-3.0"},
  {"Freeview", "Programme data and images"},
  {"Game art", "Made with Google Gemini"},
};

static lv_obj_t *version_label;

static int build_product(lv_obj_t *page, int y);
static int build_repo(lv_obj_t *page, int y);
static void build_code(lv_obj_t *page, int y);
static void build_credits(lv_obj_t *page, int y);
static void build_credit(lv_obj_t *list, const struct credit *credit);
static lv_obj_t *place_text(lv_obj_t *page, const lv_font_t *font, uint32_t colour,
  const char *text, int x, int y);
static int next_line(const lv_font_t *font, int y);

void ui_about_create(lv_obj_t *page, int top) {
  int y = build_product(page, top);
  y = build_repo(page, y + BLOCK_GAP);
  place_text(page, ui_fonts.body, COLOUR_TEXT_2, "Free and open source under GPL-3.0.", ABOUT_X,
    y + BLOCK_GAP);
  build_credits(page, top);
}

void ui_about_set_version(const char *version) {
  lv_label_set_text_fmt(version_label, "Version %s", version);
}

static int build_product(lv_obj_t *page, int y) {
  place_text(page, ui_fonts.section, COLOUR_TEXT_1, "Freetvbox", ABOUT_X, y);
  y = next_line(ui_fonts.section, y);
  version_label = place_text(page, ui_fonts.body, COLOUR_TEXT_2, "", ABOUT_X, y);
  y = next_line(ui_fonts.body, y) + BLOCK_GAP - LINE_GAP;
  place_text(page, ui_fonts.body, COLOUR_TEXT_1, "By James Furey", ABOUT_X, y);
  y = next_line(ui_fonts.body, y);
  place_text(page, ui_fonts.body, COLOUR_TEXT_2, "github.com/furey", ABOUT_X, y);
  y = next_line(ui_fonts.body, y);
  place_text(page, ui_fonts.body, COLOUR_TEXT_2, "about.me/jamesfurey", ABOUT_X, y);
  return next_line(ui_fonts.body, y) - LINE_GAP;
}

static int build_repo(lv_obj_t *page, int y) {
  build_code(page, y);
  const int text_x = QR_X + QR_SIZE + QR_TEXT_GAP;
  const int text_height = next_line(ui_fonts.section, 0) + lv_font_get_line_height(ui_fonts.body);
  const int text_y = y + (QR_SIZE - text_height) / 2;
  place_text(page, ui_fonts.section, COLOUR_TEXT_1, "Freetvbox on GitHub", text_x, text_y);
  place_text(page, ui_fonts.body, COLOUR_TEXT_2, "github.com/furey/freetvbox", text_x,
    next_line(ui_fonts.section, text_y));
  return y + QR_SIZE;
}

static void build_code(lv_obj_t *page, int y) {
  lv_obj_t *code = lv_qrcode_create(page);
  lv_qrcode_set_size(code, QR_SIZE);
  lv_qrcode_set_dark_color(code, lv_color_hex(COLOUR_TEXT_1));
  lv_qrcode_set_light_color(code, lv_color_hex(COLOUR_BG));
  lv_qrcode_update(code, REPO_ADDRESS, (uint32_t)strlen(REPO_ADDRESS));
  lv_obj_set_pos(code, QR_X, y);
}

static void build_credits(lv_obj_t *page, int y) {
  const int label_y = y + lv_font_get_line_height(ui_fonts.section) -
    lv_font_get_line_height(ui_fonts.meta);
  place_text(page, ui_fonts.meta, COLOUR_TEXT_3, "Credits", CREDITS_X + CREDIT_PAD, label_y);
  lv_obj_t *list = lv_obj_create(page);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, CREDITS_X, next_line(ui_fonts.section, y));
  lv_obj_set_size(list, CREDITS_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, CREDIT_ROW_GAP, 0);
  lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  const int count = (int)(sizeof credits / sizeof credits[0]);
  for (int i = 0; i < count; i++) build_credit(list, &credits[i]);
}

static void build_credit(lv_obj_t *list, const struct credit *credit) {
  lv_obj_t *row = lv_obj_create(list);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, CREDITS_WIDTH, CREDIT_ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_color(row, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, CREDIT_PAD, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *name = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, credit->name);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, ui_px(-1));
  lv_obj_t *licence = ui_text(row, ui_fonts.body, COLOUR_TEXT_2, credit->licence);
  lv_obj_align(licence, LV_ALIGN_RIGHT_MID, 0, ui_px(-1));
}

static lv_obj_t *place_text(lv_obj_t *page, const lv_font_t *font, uint32_t colour,
  const char *text, int x, int y) {
  lv_obj_t *label = ui_text(page, font, colour, text);
  lv_obj_set_pos(label, x, y);
  return label;
}

static int next_line(const lv_font_t *font, int y) {
  return y + lv_font_get_line_height(font) + LINE_GAP;
}
