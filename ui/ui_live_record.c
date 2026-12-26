#include <stdio.h>
#include "ui_internal.h"

#define CARD_WIDTH ui_px(620)
#define CARD_PAD ui_px(28)
#define INNER_WIDTH (CARD_WIDTH - 2 * CARD_PAD)
#define ROW_HEIGHT ui_px(52)
#define FLASH_WIDTH ui_px(420)
#define FLASH_PAD ui_px(22)
#define FLASH_SHOW_MS 5000

static lv_obj_t *tint;
static lv_obj_t *title_label;
static lv_obj_t *detail_label;
static lv_obj_t *note_label;
static lv_obj_t *rows[UI_LIVE_RECORD_ROWS];
static lv_obj_t *row_labels[UI_LIVE_RECORD_ROWS];
static lv_obj_t *row_ends[UI_LIVE_RECORD_ROWS];
static lv_obj_t *back_hint;
static struct ui_live_record_sheet shown;
static int selected;

static lv_obj_t *flash;
static lv_obj_t *flash_state;
static lv_obj_t *flash_title;
static lv_obj_t *flash_hint;
static lv_timer_t *flash_timer;

static lv_obj_t *wrapped_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width);
static void build_row(lv_obj_t *card, int index);
static void style_rows(void);
static void set_optional(lv_obj_t *label, const char *text);
static void build_flash(lv_obj_t *screen);
static void hide_flash(lv_timer_t *timer);

void ui_live_record_create(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  lv_obj_t *card = ui_card(tint, CARD_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, CARD_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(6), 0);
  lv_obj_center(card);
  title_label = wrapped_text(card, ui_fonts.section, COLOUR_TEXT_1, INNER_WIDTH);
  detail_label = wrapped_text(card, ui_fonts.meta, COLOUR_TEXT_2, INNER_WIDTH);
  note_label = wrapped_text(card, ui_fonts.meta, COLOUR_TEXT_2, INNER_WIDTH);
  lv_obj_set_style_pad_bottom(note_label, ui_px(10), 0);
  for (int i = 0; i < UI_LIVE_RECORD_ROWS; i++) build_row(card, i);
  back_hint = ui_hint_bar(card, INNER_WIDTH, 0);
  lv_obj_set_style_margin_top(back_hint, ui_px(8), 0);
  build_flash(screen);
}

void ui_live_record_show(const struct ui_live_record_sheet *sheet) {
  ui_game_interrupt();
  shown = *sheet;
  selected = 0;
  ui_set_wrapped_text(title_label, sheet->title);
  set_optional(detail_label, sheet->detail);
  set_optional(note_label, sheet->note);
  for (int i = 0; i < UI_LIVE_RECORD_ROWS; i++) {
    if (i >= sheet->row_count) {
      lv_obj_add_flag(rows[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(rows[i], LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(row_labels[i], sheet->rows[i]);
    lv_label_set_text(row_ends[i], sheet->ends[i] ? sheet->ends[i] : "");
  }
  lv_obj_clean(back_hint);
  ui_key_hint(back_hint, "Back", sheet->back ? sheet->back : "Cancel");
  style_rows();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(tint);
}

void ui_live_record_hide(void) {
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_live_record_open(void) {
  return tint && !lv_obj_has_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_live_record_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT || key == UI_KEY_LEFT) return UI_LIVE_RECORD_CLOSED;
  if (key == UI_KEY_UP) selected = ui_step_row(selected, shown.row_count, -1);
  if (key == UI_KEY_DOWN) selected = ui_step_row(selected, shown.row_count, 1);
  style_rows();
  return key == UI_KEY_OK ? selected : UI_LIVE_RECORD_PENDING;
}

void ui_live_record_flash(const char *state, const char *title, const char *next) {
  lv_label_set_text(flash_state, state);
  lv_label_set_text(flash_title, title);
  lv_obj_clean(flash_hint);
  if (next) {
    ui_record_hint(flash_hint, next);
    lv_obj_remove_flag(flash_hint, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(flash_hint, LV_OBJ_FLAG_HIDDEN);
  }
  ui_live_record_place();
  lv_obj_remove_flag(flash, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(flash);
  if (flash_timer) lv_timer_delete(flash_timer);
  flash_timer = lv_timer_create(hide_flash, FLASH_SHOW_MS, NULL);
  lv_timer_set_repeat_count(flash_timer, 1);
}

int ui_live_record_flash_area(lv_area_t *area) {
  return ui_object_area(flash, area);
}

void ui_live_record_place(void) {
  if (!flash) return;
  if (ui_pip_side(0) > 0) lv_obj_align(flash, LV_ALIGN_TOP_LEFT, SCREEN_PAD, SCREEN_PAD);
  else lv_obj_align(flash, LV_ALIGN_TOP_RIGHT, -SCREEN_PAD, SCREEN_PAD);
}

static lv_obj_t *wrapped_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_obj_set_width(label, width);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
  return label;
}

static void build_row(lv_obj_t *card, int index) {
  lv_obj_t *row = lv_obj_create(card);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, INNER_WIDTH, ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, ui_px(18), 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  row_labels[index] = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, "");
  lv_label_set_long_mode(row_labels[index], LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(row_labels[index], INNER_WIDTH - ui_px(36) - ui_px(150));
  lv_obj_align(row_labels[index], LV_ALIGN_LEFT_MID, 0, 0);
  row_ends[index] = ui_text(row, ui_fonts.meta, COLOUR_TEXT_3, "");
  lv_obj_align(row_ends[index], LV_ALIGN_RIGHT_MID, 0, 0);
  rows[index] = row;
}

static void style_rows(void) {
  for (int i = 0; i < shown.row_count; i++) {
    const int focused = i == selected;
    const int danger = shown.danger_from > 0 && i >= shown.danger_from;
    const uint32_t resting = danger ? COLOUR_RECORD : COLOUR_TEXT_1;
    lv_obj_set_style_bg_color(rows[i], lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2),
      0);
    lv_obj_set_style_text_color(row_labels[i], lv_color_hex(focused ? COLOUR_ON_PRIMARY : resting),
      0);
    lv_obj_set_style_text_color(row_ends[i],
      lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_3), 0);
  }
}

static void set_optional(lv_obj_t *label, const char *text) {
  const int has_text = text && text[0];
  ui_set_wrapped_text(label, has_text ? text : "");
  if (has_text) lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
}

static void build_flash(lv_obj_t *screen) {
  flash = ui_card(screen, FLASH_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(flash, FLASH_PAD, 0);
  lv_obj_set_flex_flow(flash, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(flash, ui_px(4), 0);
  ui_live_record_place();
  lv_obj_t *state_row = lv_obj_create(flash);
  lv_obj_remove_style_all(state_row);
  lv_obj_set_size(state_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(state_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(state_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(state_row, RECORD_DOT_GAP, 0);
  ui_record_dot(state_row);
  flash_state = ui_text(state_row, ui_fonts.section, COLOUR_TEXT_1, "");
  flash_title = ui_text(flash, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_obj_set_width(flash_title, FLASH_WIDTH - 2 * FLASH_PAD);
  lv_label_set_long_mode(flash_title, LV_LABEL_LONG_MODE_DOTS);
  flash_hint = ui_hint_bar(flash, FLASH_WIDTH - 2 * FLASH_PAD, 0);
  lv_obj_set_style_margin_top(flash_hint, ui_px(6), 0);
  lv_obj_add_flag(flash, LV_OBJ_FLAG_HIDDEN);
}

static void hide_flash(lv_timer_t *timer) {
  (void)timer;
  flash_timer = NULL;
  lv_obj_add_flag(flash, LV_OBJ_FLAG_HIDDEN);
}
