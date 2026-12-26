#include <string.h>
#include "ui_internal.h"

#define CRUMB_GAP ui_px(12)
#define SEPARATOR "›"

static lv_obj_t *build_part(lv_obj_t *crumb, uint32_t colour);
static int ink_end(const lv_font_t *font, const char *text);
static int ink_start_offset(const lv_font_t *font, const char *text);
static int text_width(const lv_font_t *font, const char *text);
static int left_bearing(const lv_font_t *font, uint32_t letter);
static int right_bearing(const lv_font_t *font, uint32_t letter);
static uint32_t first_letter(const char *text);
static uint32_t last_letter(const char *text);
static uint32_t decode_at(const char *text, size_t at);

lv_obj_t *ui_breadcrumb_create(lv_obj_t *parent, int width) {
  lv_obj_t *crumb = lv_obj_create(parent);
  lv_obj_remove_style_all(crumb);
  lv_obj_remove_flag(crumb, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(crumb, width, lv_font_get_line_height(ui_fonts.section));
  build_part(crumb, COLOUR_TEXT_3);
  build_part(crumb, COLOUR_TEXT_3);
  lv_obj_t *item = build_part(crumb, COLOUR_TEXT_1);
  lv_label_set_long_mode(item, LV_LABEL_LONG_MODE_DOTS);
  return crumb;
}

void ui_breadcrumb_set(lv_obj_t *crumb, const char *section, const char *item) {
  const lv_font_t *font = ui_fonts.section;
  lv_obj_t *section_label = lv_obj_get_child(crumb, 0);
  lv_obj_t *separator = lv_obj_get_child(crumb, 1);
  lv_obj_t *item_label = lv_obj_get_child(crumb, 2);
  lv_label_set_text(section_label, section);
  lv_label_set_text(separator, SEPARATOR);
  lv_label_set_text(item_label, item);
  const int separator_x = ink_end(font, section) + CRUMB_GAP - ink_start_offset(font, SEPARATOR);
  const int item_x = separator_x + ink_end(font, SEPARATOR) + CRUMB_GAP -
    ink_start_offset(font, item);
  lv_obj_set_x(separator, separator_x);
  lv_obj_set_x(item_label, item_x);
  lv_obj_set_width(item_label, lv_obj_get_style_width(crumb, 0) - item_x);
}

static lv_obj_t *build_part(lv_obj_t *crumb, uint32_t colour) {
  lv_obj_t *label = ui_text(crumb, ui_fonts.section, colour, "");
  lv_obj_set_height(label, lv_font_get_line_height(ui_fonts.section));
  return label;
}

static int ink_end(const lv_font_t *font, const char *text) {
  return text_width(font, text) - right_bearing(font, last_letter(text));
}

static int ink_start_offset(const lv_font_t *font, const char *text) {
  return left_bearing(font, first_letter(text));
}

static int text_width(const lv_font_t *font, const char *text) {
  lv_point_t size;
  lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return size.x;
}

static int left_bearing(const lv_font_t *font, uint32_t letter) {
  lv_font_glyph_dsc_t glyph;
  if (!letter || !lv_font_get_glyph_dsc(font, &glyph, letter, 0)) return 0;
  return glyph.ofs_x;
}

static int right_bearing(const lv_font_t *font, uint32_t letter) {
  lv_font_glyph_dsc_t glyph;
  if (!letter || !lv_font_get_glyph_dsc(font, &glyph, letter, 0)) return 0;
  return glyph.adv_w - glyph.ofs_x - glyph.box_w;
}

static uint32_t first_letter(const char *text) {
  return text[0] ? decode_at(text, 0) : 0;
}

static uint32_t last_letter(const char *text) {
  size_t at = strlen(text);
  if (!at) return 0;
  do at--; while (at > 0 && ((unsigned char)text[at] & 0xc0) == 0x80);
  return decode_at(text, at);
}

static uint32_t decode_at(const char *text, size_t at) {
  const unsigned char *bytes = (const unsigned char *)text + at;
  if (bytes[0] < 0x80) return bytes[0];
  if ((bytes[0] & 0xe0) == 0xc0) return ((bytes[0] & 0x1fu) << 6) | (bytes[1] & 0x3fu);
  if ((bytes[0] & 0xf0) == 0xe0) {
    return ((bytes[0] & 0x0fu) << 12) | ((bytes[1] & 0x3fu) << 6) | (bytes[2] & 0x3fu);
  }
  return ((bytes[0] & 0x07u) << 18) | ((bytes[1] & 0x3fu) << 12) | ((bytes[2] & 0x3fu) << 6) |
    (bytes[3] & 0x3fu);
}
