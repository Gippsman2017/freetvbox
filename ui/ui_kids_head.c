#include <stdio.h>
#include <string.h>
#include "ui_kids_art.h"
#include "ui_kids_head.h"

#define WORD_X 58
#define WORD_Y 32
#define WORD_LETTER_SPACE -1
#define MESSAGE_Y 29
#define MESSAGE_HEIGHT 56
#define MESSAGE_PAD_LEFT 14
#define MESSAGE_PAD_RIGHT 26
#define MESSAGE_GAP 8
#define MOON_WIDTH 46
#define MOON_HEIGHT 48
#define MOON_SIZE 76
#define COLOUR_MOON 0xf7e3a6
#define SECONDS_PER_MINUTE 60
#define MESSAGE_TEXT 48
#define SAID_MS 4000

static lv_obj_t *message;
static lv_obj_t *message_moon;
static lv_obj_t *message_text;
static int shown_last;
static int said;
static uint32_t said_at;

static void build_message(lv_obj_t *layer);
static void say_minutes(int seconds_left);
static void say_seconds(int seconds_left);
static void set_text(const char *text);
static void show_moon(int shown);

void ui_kids_head_create(lv_obj_t *layer) {
  lv_obj_t *word = ui_text(layer, ui_kids_font(UI_KIDS_FONT_HEAD), COLOUR_TEXT_1, "Kids");
  lv_obj_set_style_text_letter_space(word, ui_px(WORD_LETTER_SPACE), 0);
  lv_obj_set_pos(word, ui_px(WORD_X), ui_px(WORD_Y));
  build_message(layer);
}

void ui_kids_head_message(const struct ui_kids_state *state) {
  if (ui_kids_head_said()) return;
  if (state->warning == UI_KIDS_NO_WARNING) {
    ui_kids_head_message_hide();
    return;
  }
  const int last = state->warning == UI_KIDS_LAST_WARNING;
  if (last) say_seconds(state->seconds_left);
  else say_minutes(state->seconds_left);
  shown_last = last;
  show_moon(1);
  lv_obj_remove_flag(message, LV_OBJ_FLAG_HIDDEN);
}

void ui_kids_head_message_hide(void) {
  said = 0;
  lv_obj_add_flag(message, LV_OBJ_FLAG_HIDDEN);
}

void ui_kids_head_say(const char *text) {
  said = 1;
  said_at = lv_tick_get();
  shown_last = 0;
  show_moon(0);
  lv_obj_set_style_min_width(message_text, 0, 0);
  set_text(text);
  lv_obj_remove_flag(message, LV_OBJ_FLAG_HIDDEN);
}

int ui_kids_head_said(void) {
  if (said && lv_tick_elaps(said_at) >= SAID_MS) said = 0;
  return said;
}

int ui_kids_head_message_showing(void) {
  return !lv_obj_has_flag(message, LV_OBJ_FLAG_HIDDEN);
}

void ui_kids_head_describe(struct ui_kids_ending_head *head) {
  *head = (struct ui_kids_ending_head){.left = 60, .right = 132, .top = 37, .floor = 69, .bar = 5,
    .edges = {59, 84, 92, 114, 133}};
}

static void build_message(lv_obj_t *layer) {
  message = lv_obj_create(layer);
  lv_obj_remove_style_all(message);
  lv_obj_set_size(message, LV_SIZE_CONTENT, ui_px(MESSAGE_HEIGHT));
  lv_obj_set_style_radius(message, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(message, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_style_bg_opa(message, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_left(message, ui_px(MESSAGE_PAD_LEFT), 0);
  lv_obj_set_style_pad_right(message, ui_px(MESSAGE_PAD_RIGHT), 0);
  lv_obj_set_style_pad_column(message, ui_px(MESSAGE_GAP), 0);
  lv_obj_set_flex_flow(message, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(message, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t *moon = lv_obj_create(message);
  message_moon = moon;
  lv_obj_remove_style_all(moon);
  lv_obj_set_size(moon, ui_px(MOON_WIDTH), ui_px(MOON_HEIGHT));
  lv_obj_add_flag(moon, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_remove_flag(moon, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_center(ui_kids_icon_create(moon, UI_KIDS_ICON_MOON, ui_px(MOON_SIZE), COLOUR_MOON));
  message_text = ui_text(message, ui_kids_font(UI_KIDS_FONT_MESSAGE), COLOUR_TEXT_1, "");
  lv_obj_align(message, LV_ALIGN_TOP_MID, 0, ui_px(MESSAGE_Y));
  ui_kids_head_message_hide();
}

static void say_minutes(int seconds_left) {
  const int minutes = (seconds_left + SECONDS_PER_MINUTE - 1) / SECONDS_PER_MINUTE;
  char text[MESSAGE_TEXT];
  snprintf(text, sizeof text, "%d minutes until bedtime", minutes);
  lv_obj_set_style_min_width(message_text, 0, 0);
  set_text(text);
}

static void say_seconds(int seconds_left) {
  char text[MESSAGE_TEXT];
  if (!shown_last || !ui_kids_head_message_showing()) {
    lv_point_t widest;
    lv_text_get_size(&widest, "Bedtime in 60 seconds", ui_kids_font(UI_KIDS_FONT_MESSAGE), 0, 0,
      LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_obj_set_style_min_width(message_text, widest.x, 0);
  }
  snprintf(text, sizeof text, "Bedtime in %d second%s", seconds_left, seconds_left == 1 ? "" : "s");
  set_text(text);
}

static void show_moon(int shown) {
  lv_obj_set_flag(message_moon, LV_OBJ_FLAG_HIDDEN, !shown);
  lv_obj_set_style_pad_left(message, ui_px(shown ? MESSAGE_PAD_LEFT : MESSAGE_PAD_RIGHT), 0);
}

static void set_text(const char *text) {
  if (strcmp(lv_label_get_text(message_text), text)) lv_label_set_text(message_text, text);
}
