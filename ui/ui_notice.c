#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define CARD_WIDTH ui_px(620)
#define CARD_PAD ui_px(32)
#define TEXT_WIDTH (CARD_WIDTH - 2 * CARD_PAD)
#define BUTTON_GAP ui_px(16)
#define LONG_TIME_ROOM ui_px(16)
#define BUTTON_HEIGHT ui_px(56)
#define BUTTON_WIDTH ((TEXT_WIDTH - BUTTON_GAP) / 2)
#define BUTTON_COUNT 2
#define ACCEPT_BUTTON 0
#define DISMISS_BUTTON 1

static lv_obj_t *backdrop;
static lv_obj_t *title;
static lv_obj_t *detail;
static lv_obj_t *button_row;
static lv_obj_t *note;
static lv_obj_t *buttons[BUTTON_COUNT];
static lv_obj_t *button_labels[BUTTON_COUNT];
static struct ui_notice shown;
static struct ui_notice waiting;
static int selected;
static uint32_t shown_at;
static ui_notice_fn answer_handler;

static void present(const struct ui_notice *notice, int keep_selection);
static void finish(enum ui_notice_answer answer);
static int has_buttons(void);
static lv_obj_t *card_text(lv_obj_t *card, const lv_font_t *font, uint32_t colour);
static void build_buttons(lv_obj_t *card);
static void style_buttons(void);

void ui_notice_create(lv_obj_t *screen) {
  backdrop = lv_obj_create(screen);
  lv_obj_remove_style_all(backdrop);
  lv_obj_set_size(backdrop, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(backdrop, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(backdrop, MODAL_TINT_OPA, 0);
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_t *card = ui_card(backdrop, CARD_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, CARD_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(12), 0);
  lv_obj_center(card);
  title = card_text(card, ui_fonts.title, COLOUR_TEXT_1);
  detail = card_text(card, ui_fonts.body, COLOUR_TEXT_2);
  build_buttons(card);
  note = card_text(card, ui_fonts.meta, COLOUR_TEXT_3);
}

void ui_set_notice_handler(ui_notice_fn handler) {
  answer_handler = handler;
}

int ui_show_notice(const struct ui_notice *notice) {
  if (notice->kind == UI_NOTICE_NONE) return 0;
  if (shown.kind == notice->kind) {
    present(notice, 1);
    return 1;
  }
  if (shown.kind > notice->kind) {
    if (waiting.kind <= notice->kind) waiting = *notice;
    return 1;
  }
  if (shown.kind != UI_NOTICE_NONE) waiting = shown;
  ui_screensaver_stop();
  ui_game_interrupt();
  present(notice, 0);
  return 1;
}

void ui_hide_notice(enum ui_notice_kind kind) {
  if (waiting.kind == kind) waiting.kind = UI_NOTICE_NONE;
  if (shown.kind != kind) return;
  shown.kind = UI_NOTICE_NONE;
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  if (waiting.kind == UI_NOTICE_NONE) return;
  const struct ui_notice next = waiting;
  waiting.kind = UI_NOTICE_NONE;
  present(&next, 0);
}

void ui_notice_hide_all(void) {
  waiting.kind = UI_NOTICE_NONE;
  shown.kind = UI_NOTICE_NONE;
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

int ui_notice_holds(enum ui_notice_kind kind) {
  return shown.kind == kind || waiting.kind == kind;
}

enum ui_notice_kind ui_notice_shown(void) {
  return shown.kind;
}

const char *ui_notice_title(void) {
  return shown.kind == UI_NOTICE_NONE ? "" : shown.title;
}

int ui_notice_holds_keys(void) {
  const int by_itself = shown.kind != UI_NOTICE_NONE && shown.kind != UI_NOTICE_CHANNEL_SCAN;
  return by_itself && ui_key_guard_running(shown_at);
}

int ui_player_stopped_take_key(enum ui_key key) {
  return shown.kind == UI_NOTICE_PLAYER_STOPPED && ui_notice_handle_key(key);
}

int ui_notice_handle_key(enum ui_key key) {
  if (shown.kind == UI_NOTICE_NONE) return 0;
  if (shown.stays) return 1;
  if (!has_buttons()) {
    finish(UI_NOTICE_DISMISS);
    return 1;
  }
  if (key == UI_KEY_LEFT) selected = ACCEPT_BUTTON;
  if (key == UI_KEY_RIGHT) selected = DISMISS_BUTTON;
  style_buttons();
  if (key == UI_KEY_OK) finish(selected == ACCEPT_BUTTON ? UI_NOTICE_ACCEPT : UI_NOTICE_DISMISS);
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) finish(UI_NOTICE_DISMISS);
  return 1;
}

static void present(const struct ui_notice *notice, int keep_selection) {
  const int keeps_focus = keep_selection && has_buttons();
  shown = *notice;
  if (!keep_selection) shown_at = lv_tick_get();
  ui_set_wrapped_text(title, shown.title);
  const int long_time_room = shown.kind == UI_NOTICE_PLAYER_STOPPED ? LONG_TIME_ROOM : 0;
  lv_obj_set_width(detail, TEXT_WIDTH + long_time_room);
  ui_set_wrapped_text(detail, shown.detail);
  lv_label_set_text(button_labels[ACCEPT_BUTTON], shown.accept);
  lv_label_set_text(button_labels[DISMISS_BUTTON], shown.dismiss);
  ui_set_wrapped_text(note, shown.note);
  lv_obj_set_flag(button_row, LV_OBJ_FLAG_HIDDEN, !has_buttons());
  lv_obj_set_flag(note, LV_OBJ_FLAG_HIDDEN, !shown.note[0]);
  lv_obj_set_style_pad_bottom(detail, has_buttons() ? ui_px(12) : 0, 0);
  if (!keeps_focus) selected = shown.starts_on_dismiss ? DISMISS_BUTTON : ACCEPT_BUTTON;
  style_buttons();
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(backdrop);
}

static void finish(enum ui_notice_answer answer) {
  const enum ui_notice_kind kind = shown.kind;
  ui_hide_notice(kind);
  if (answer_handler) answer_handler(kind, answer);
}

static int has_buttons(void) {
  return shown.accept[0] && shown.dismiss[0];
}

static lv_obj_t *card_text(lv_obj_t *card, const lv_font_t *font, uint32_t colour) {
  lv_obj_t *label = ui_text(card, font, colour, "");
  lv_obj_set_width(label, TEXT_WIDTH);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  return label;
}

static void build_buttons(lv_obj_t *card) {
  button_row = lv_obj_create(card);
  lv_obj_remove_style_all(button_row);
  lv_obj_set_size(button_row, TEXT_WIDTH, BUTTON_HEIGHT);
  lv_obj_set_flex_flow(button_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(button_row, BUTTON_GAP, 0);
  lv_obj_remove_flag(button_row, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < BUTTON_COUNT; i++) {
    lv_obj_t *button = lv_obj_create(button_row);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, BUTTON_WIDTH, BUTTON_HEIGHT);
    lv_obj_set_style_radius(button, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    button_labels[i] = ui_text(button, ui_fonts.section, COLOUR_TEXT_1, "");
    lv_obj_center(button_labels[i]);
    buttons[i] = button;
  }
}

static void style_buttons(void) {
  for (int i = 0; i < BUTTON_COUNT; i++) {
    const int focused = i == selected;
    const uint32_t resting = i == ACCEPT_BUTTON && shown.accept_warns ? COLOUR_RECORD
      : COLOUR_TEXT_1;
    lv_obj_set_style_bg_color(buttons[i],
      lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_3), 0);
    lv_obj_set_style_text_color(button_labels[i],
      lv_color_hex(focused ? COLOUR_ON_PRIMARY : resting), 0);
  }
}
