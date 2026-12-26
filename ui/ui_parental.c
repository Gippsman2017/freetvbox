#include <stdio.h>
#include <string.h>
#include <time.h>
#include "fonts.h"
#include "ui_internal.h"
#include "ui_media_internal.h"

#define CHIP_PX 17
#define SMALL_CHIP_PX 14
#define CHIP_HEIGHT ui_px(26)
#define SMALL_CHIP_HEIGHT ui_px(21)
#define CHIP_PAD ui_px(8)
#define SMALL_CHIP_PAD ui_px(6)
#define CHIP_RADIUS ui_px(5)
#define CHIP_TEXT_GAP ui_px(12)
#define LOCK_GLYPH_SIZE ui_px(56)
#define LOCK_COLUMN_GAP ui_px(18)
#define LOCK_PROMPT_MARGIN ui_px(22)
#define LOCK_HINT_BOTTOM ui_px(40)
#define LOCK_TEXT_WIDTH ui_px(1000)

struct chip_look {
  uint32_t background;
  uint32_t text;
};

static const struct chip_look chip_looks[UI_RATING_COUNT] = {
  [UI_RATING_C] = {0x1f9d55, 0xffffff},
  [UI_RATING_G] = {0x1f9d55, 0xffffff},
  [UI_RATING_PG] = {0xf2c230, 0x1a1400},
  [UI_RATING_M] = {0x1f6fd1, 0xffffff},
  [UI_RATING_MA15] = {0xd7263d, 0xffffff},
  [UI_RATING_R18] = {0x111111, 0xffffff},
};

static struct ui_parental parental;
static int64_t ui_clock;
static int clock_known;
static int left_to_kids;
static struct ui_unlocks unlocks;
static lv_font_t *chip_font;
static lv_font_t *small_chip_font;
static lv_obj_t *lock_layer;
static lv_obj_t *lock_title;
static lv_obj_t *lock_chip;
static lv_obj_t *lock_detail;
static lv_obj_t *lock_hint_bar;

static void load_chip_fonts(void);
static lv_obj_t *build_lock_column(lv_obj_t *parent);
static lv_obj_t *build_line(lv_obj_t *parent, int gap);
static void build_prompt(lv_obj_t *column);
static int64_t clock_now(void);
static int minute_now(void);

void ui_set_parental(const struct ui_parental *values) {
  parental = *values;
  ui_settings_refresh_parental();
  ui_parental_changed();
}

const struct ui_parental *ui_parental_current(void) {
  parental.pin_set = ui_settings_lock_on();
  return &parental;
}

void ui_parental_leave_to_kids(int kids) {
  if (left_to_kids == kids) return;
  left_to_kids = kids;
  ui_parental_changed();
}

void ui_parental_relock(void) {
  ui_unlocks_clear(&unlocks);
  ui_parental_changed();
}

enum ui_lock_reason ui_parental_lock_reason(struct ui_watch_subject subject, const char *key) {
  if (left_to_kids) return UI_LOCK_NONE;
  const enum ui_lock_reason reason = ui_parental_reason_at(ui_parental_current(), subject,
    minute_now());
  if (reason == UI_LOCK_NONE) return UI_LOCK_NONE;
  return ui_unlocks_has(&unlocks, key, clock_now()) ? UI_LOCK_NONE : reason;
}

enum ui_lock_reason ui_parental_stream_lock_reason(int blocked, int radio, const char *key) {
  const enum ui_lock_reason reason = ui_parental_stream_reason_at(ui_parental_current(), blocked,
    radio, minute_now());
  return ui_unlocks_has(&unlocks, key, clock_now()) ? UI_LOCK_NONE : reason;
}

int ui_parental_media_allowed(enum ui_media_kind kind, const char *key) {
  return !ui_media_needs_pin(ui_parental_current(), kind, minute_now()) ||
    ui_unlocks_has(&unlocks, key, clock_now());
}

int ui_parental_strict(struct ui_watch_subject subject, int rating_known) {
  const struct ui_parental *rules = ui_parental_current();
  const int limited = rules->limit != UI_LIMIT_NONE || rules->unrated_needs_pin;
  const int unknown = !rating_known && !subject.radio && limited && ui_parental_active(rules) &&
    ui_pin_needed_at(&rules->hours, minute_now());
  return unknown || ui_parental_reason_at(rules, subject, minute_now()) != UI_LOCK_NONE;
}

int ui_parental_strict_stream(int blocked, int radio) {
  return ui_parental_stream_reason_at(ui_parental_current(), blocked, radio, minute_now()) !=
    UI_LOCK_NONE;
}

int ui_parental_strict_media(enum ui_media_kind kind) {
  return ui_media_needs_pin(ui_parental_current(), kind, minute_now());
}

void ui_parental_unlock(const char *key, int64_t programme_stop) {
  const int64_t now = clock_now();
  ui_unlocks_add(&unlocks, key, ui_unlock_until(programme_stop, now,
    ui_parental_current()->unlock_minutes), now);
}

void ui_parental_forget(const char *key) {
  if (!ui_parental_current()->unlock_minutes) ui_unlocks_forget(&unlocks, key);
}

lv_obj_t *ui_rating_chip_create(lv_obj_t *parent, int small) {
  load_chip_fonts();
  lv_obj_t *chip = lv_obj_create(parent);
  lv_obj_remove_style_all(chip);
  lv_obj_set_size(chip, LV_SIZE_CONTENT, small ? SMALL_CHIP_HEIGHT : CHIP_HEIGHT);
  lv_obj_set_style_pad_hor(chip, small ? SMALL_CHIP_PAD : CHIP_PAD, 0);
  lv_obj_set_style_radius(chip, CHIP_RADIUS, 0);
  lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(chip, lv_color_hex(COLOUR_TEXT_3), 0);
  lv_obj_remove_flag(chip, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *code = ui_text(chip, small ? small_chip_font : chip_font, COLOUR_TEXT_1, "");
  lv_obj_center(code);
  lv_obj_add_flag(chip, LV_OBJ_FLAG_HIDDEN);
  return chip;
}

void ui_rating_chip_set(lv_obj_t *chip, enum ui_rating rating) {
  const enum ui_rating shown = ui_rating_checked((int)rating);
  if (shown == UI_RATING_NONE) {
    lv_obj_add_flag(chip, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const struct chip_look *look = &chip_looks[shown];
  lv_obj_set_style_bg_color(chip, lv_color_hex(look->background), 0);
  lv_obj_set_style_border_width(chip, shown == UI_RATING_R18 ? ui_px(1) : 0, 0);
  lv_obj_t *code = lv_obj_get_child(chip, 0);
  lv_label_set_text(code, ui_rating_code(shown));
  lv_obj_set_style_text_color(code, lv_color_hex(look->text), 0);
  lv_obj_remove_flag(chip, LV_OBJ_FLAG_HIDDEN);
}

void ui_parental_build(lv_obj_t *screen) {
  lock_layer = lv_obj_create(screen);
  lv_obj_remove_style_all(lock_layer);
  lv_obj_set_size(lock_layer, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(lock_layer, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(lock_layer, LV_OPA_COVER, 0);
  lv_obj_remove_flag(lock_layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *column = build_lock_column(lock_layer);
  lv_obj_t *glyph = ui_glyph_create(column, LOCK_GLYPH_SIZE);
  ui_glyph_set(glyph, UI_GLYPH_LOCK, 0);
  lock_title = ui_text(column, ui_fonts.title, COLOUR_TEXT_1, "");
  lv_label_set_long_mode(lock_title, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_max_width(lock_title, LOCK_TEXT_WIDTH, 0);
  lv_obj_t *detail_line = build_line(column, CHIP_TEXT_GAP);
  lock_chip = ui_rating_chip_create(detail_line, 0);
  lock_detail = ui_text(detail_line, ui_fonts.body, COLOUR_TEXT_2, "");
  build_prompt(column);
  lock_hint_bar = ui_hint_bar(lock_layer, SCREEN_WIDTH - 2 * SCREEN_PAD, 0);
  lv_obj_align(lock_hint_bar, LV_ALIGN_BOTTOM_LEFT, SCREEN_PAD, -LOCK_HINT_BOTTOM);
  lv_obj_add_flag(lock_layer, LV_OBJ_FLAG_HIDDEN);
}

void ui_lock_screen_show(const struct ui_lock_view *view) {
  lv_label_set_text(lock_title, view->title);
  const int rated = view->reason == UI_LOCK_RATING;
  ui_rating_chip_set(lock_chip, rated ? view->rating : UI_RATING_NONE);
  char detail[UI_LONG_TEXT * 2];
  if (view->reason == UI_LOCK_CHANNEL) {
    snprintf(detail, sizeof detail, "%s%sThis channel is blocked", view->detail,
      view->detail[0] ? " \xc2\xb7 " : "");
  } else if (view->reason == UI_LOCK_UNRATED && !view->file) {
    snprintf(detail, sizeof detail, "%s%sNo rating", view->detail,
      view->detail[0] ? " \xc2\xb7 " : "");
  } else {
    snprintf(detail, sizeof detail, "%s", view->detail);
  }
  lv_label_set_text(lock_detail, detail);
  lv_obj_clean(lock_hint_bar);
  if (view->live) ui_channel_change_hint(lock_hint_bar);
  lv_obj_move_background(lock_layer);
  lv_obj_remove_flag(lock_layer, LV_OBJ_FLAG_HIDDEN);
}

void ui_lock_screen_hide(void) {
  if (lock_layer) lv_obj_add_flag(lock_layer, LV_OBJ_FLAG_HIDDEN);
}

int ui_lock_screen_showing(void) {
  return lock_layer && !lv_obj_has_flag(lock_layer, LV_OBJ_FLAG_HIDDEN);
}

void ui_lock_screen_ask_pin(const struct ui_lock_view *view, ui_pin_done_fn done) {
  char lead[UI_LONG_TEXT * 2];
  if (view->reason == UI_LOCK_RATING) {
    snprintf(lead, sizeof lead, "%s is rated %s. Type the PIN with the number buttons",
      view->title, ui_rating_code(view->rating));
  } else if (view->reason == UI_LOCK_CHANNEL) {
    snprintf(lead, sizeof lead, "This channel is blocked. Type the PIN with the number buttons");
  } else {
    snprintf(lead, sizeof lead, "%s has no rating. Type the PIN with the number buttons",
      view->title);
  }
  ui_pin_set_watch_lead(lead);
  ui_pin_open(UI_PIN_WATCH, done);
}

static void load_chip_fonts(void) {
  if (chip_font) return;
  chip_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, ui_px(CHIP_PX));
  small_chip_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size,
    ui_px(SMALL_CHIP_PX));
}

static lv_obj_t *build_lock_column(lv_obj_t *parent) {
  lv_obj_t *column = lv_obj_create(parent);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, SCREEN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
    LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(column, LOCK_COLUMN_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_center(column);
  return column;
}

static lv_obj_t *build_line(lv_obj_t *parent, int gap) {
  lv_obj_t *line = lv_obj_create(parent);
  lv_obj_remove_style_all(line);
  lv_obj_set_size(line, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(line, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(line, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(line, gap, 0);
  lv_obj_remove_flag(line, LV_OBJ_FLAG_SCROLLABLE);
  return line;
}

static void build_prompt(lv_obj_t *column) {
  lv_obj_t *prompt = build_line(column, ui_px(10));
  lv_obj_set_style_margin_top(prompt, LOCK_PROMPT_MARGIN - LOCK_COLUMN_GAP, 0);
  ui_inline_chip(prompt, "OK");
  ui_text(prompt, ui_fonts.section, COLOUR_TEXT_1, "Enter PIN to watch");
}

void ui_parental_set_clock(int64_t now, int known) {
  const int corrected = known && !clock_known;
  ui_clock = now;
  clock_known = known;
  if (corrected && ui_parental_current()->unlock_minutes) ui_unlocks_clear(&unlocks);
}

int ui_parental_clock_known(void) {
  return clock_known;
}

static int minute_now(void) {
  return clock_known ? ui_minute_of_day(ui_clock) : UI_MINUTE_UNKNOWN;
}

static int64_t clock_now(void) {
  return ui_clock ? ui_clock : (int64_t)time(NULL);
}
