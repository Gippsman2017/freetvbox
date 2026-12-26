#include <stdio.h>
#include "recording_rules.h"
#include "ui_internal.h"

#define CARD_WIDTH ui_px(620)
#define CARD_PAD ui_px(28)
#define INNER_WIDTH (CARD_WIDTH - 2 * CARD_PAD)
#define ROW_HEIGHT ui_px(52)
#define VALUE_WIDTH ui_px(250)
#define BUTTON_HEIGHT ui_px(52)
#define ROW_COUNT 2
#define START_ROW 0
#define FINISH_ROW 1
#define BUTTON_FOCUS ROW_COUNT

static const char *const row_names[ROW_COUNT] = {"Start early", "Finish late"};

static lv_obj_t *tint;
static lv_obj_t *detail;
static lv_obj_t *rows[ROW_COUNT];
static lv_obj_t *values[ROW_COUNT];
static lv_obj_t *button;
static lv_obj_t *button_label;
static struct ui_extra_time_request shown;
static int focus;

static lv_obj_t *build_row(lv_obj_t *card, int index);
static lv_obj_t *build_button(lv_obj_t *card);
static void build_hints(lv_obj_t *card);
static void move_focus(int step);
static void change_value(int step);
static void finish(int confirmed);
static int first_focus(void);
static void render(void);
static void style_row(int index);
static void style_button(void);

void ui_extra_time_create(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  lv_obj_t *card = ui_card(tint, CARD_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, CARD_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(8), 0);
  lv_obj_center(card);
  ui_text(card, ui_fonts.section, COLOUR_TEXT_1, "Extra time");
  detail = ui_text(card, ui_fonts.meta, COLOUR_TEXT_2, "");
  lv_obj_set_size(detail, INNER_WIDTH, lv_font_get_line_height(ui_fonts.meta));
  lv_label_set_long_mode(detail, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_margin_bottom(detail, ui_px(10), 0);
  for (int i = 0; i < ROW_COUNT; i++) rows[i] = build_row(card, i);
  button = build_button(card);
  build_hints(card);
}

void ui_extra_time_open(const struct ui_extra_time_request *request) {
  shown = *request;
  focus = BUTTON_FOCUS;
  lv_label_set_text(detail, shown.detail);
  lv_label_set_text(button_label, shown.confirm);
  render();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(tint);
}

int ui_extra_time_showing(void) {
  return tint && !lv_obj_has_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

void ui_extra_time_close_for(ui_extra_time_fn done) {
  if (ui_extra_time_showing() && shown.done == done) lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_extra_time_handle_key(enum ui_key key) {
  if (!ui_extra_time_showing()) return 0;
  if (key == UI_KEY_UP) move_focus(-1);
  if (key == UI_KEY_DOWN) move_focus(1);
  if (key == UI_KEY_RIGHT) change_value(1);
  if (key == UI_KEY_LEFT) change_value(-1);
  if (key == UI_KEY_OK || key == UI_KEY_RECORD) finish(1);
  else if (key == UI_KEY_BACK || key == UI_KEY_EXIT || key == UI_KEY_MENU) finish(0);
  else render();
  return 1;
}

static lv_obj_t *build_row(lv_obj_t *card, int index) {
  lv_obj_t *row = lv_obj_create(card);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, INNER_WIDTH, ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, ui_px(18), 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *label = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, row_names[index]);
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
  values[index] = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, "");
  lv_obj_set_width(values[index], VALUE_WIDTH);
  lv_obj_set_style_text_align(values[index], LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(values[index], LV_ALIGN_RIGHT_MID, 0, 0);
  return row;
}

static lv_obj_t *build_button(lv_obj_t *card) {
  lv_obj_t *pill = lv_obj_create(card);
  lv_obj_remove_style_all(pill);
  lv_obj_set_size(pill, INNER_WIDTH, BUTTON_HEIGHT);
  lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
  lv_obj_set_style_margin_top(pill, ui_px(10), 0);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
  button_label = ui_text(pill, ui_fonts.section, COLOUR_TEXT_1, "");
  lv_obj_center(button_label);
  return pill;
}

static void build_hints(lv_obj_t *card) {
  lv_obj_t *hints = ui_hint_bar(card, INNER_WIDTH, 0);
  lv_obj_set_style_margin_top(hints, ui_px(6), 0);
  ui_key_hint(hints, "\xe2\x80\xb9 \xe2\x80\xba", "Change");
  ui_key_hint(hints, "Back", "Cancel");
}

static void move_focus(int step) {
  const int first = first_focus();
  focus = first + ui_step_row(focus - first, BUTTON_FOCUS - first + 1, step);
}

static void change_value(int step) {
  if (focus == START_ROW) {
    shown.values.start_early = recording_rules_step(RECORDING_RULE_START_EARLY,
      shown.values.start_early, step);
  }
  if (focus == FINISH_ROW) {
    shown.values.finish_late = recording_rules_step(RECORDING_RULE_FINISH_LATE,
      shown.values.finish_late, step);
  }
}

static void finish(int confirmed) {
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  if (!confirmed || !shown.done) return;
  struct ui_recording_rules chosen = shown.values;
  if (shown.started) chosen.start_early = 0;
  shown.done(&chosen);
}

static int first_focus(void) {
  return shown.started ? FINISH_ROW : START_ROW;
}

static void render(void) {
  if (shown.started) lv_obj_add_flag(rows[START_ROW], LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(rows[START_ROW], LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < ROW_COUNT; i++) style_row(i);
  style_button();
}

static void style_row(int index) {
  const int minutes = index == START_ROW ? shown.values.start_early : shown.values.finish_late;
  char text[UI_TEXT];
  char value[UI_TEXT + 16];
  ui_minutes_text(minutes, text, sizeof text);
  snprintf(value, sizeof value, "\xe2\x80\xb9  %s  \xe2\x80\xba", text);
  lv_label_set_text(values[index], value);
  const int focused = focus == index;
  lv_obj_set_style_bg_color(rows[index],
    lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_3), 0);
  const uint32_t colour = focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1;
  lv_obj_set_style_text_color(lv_obj_get_child(rows[index], 0), lv_color_hex(colour), 0);
  lv_obj_set_style_text_color(values[index], lv_color_hex(colour), 0);
}

static void style_button(void) {
  const int focused = focus == BUTTON_FOCUS;
  lv_obj_set_style_bg_color(button, lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_3), 0);
  lv_obj_set_style_text_color(button_label,
    lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1), 0);
}
