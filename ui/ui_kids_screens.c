#include <stdio.h>
#include <stdlib.h>
#include "ui_kids_art.h"
#include "ui_kids_screens.h"

#define MOON_RING ui_px(220)
#define MOON_TOP ui_px(92)
#define CLOCK_SIZE ui_px(160)
#define CLOCK_TOP ui_px(128)
#define HEADING_LINE 84
#define LINE_LINE 34
#define MOON_HEADING_TOP 342
#define MOON_LINE_TOP 436
#define CLOCK_HEADING_TOP 322
#define CLOCK_LINE_TOP 416
#define LINE_WIDTH ui_px(800)
#define COLOUR_MOON 0xf7e3a6
#define COLOUR_LINE 0xdfe7ee
#define COLOUR_EDGE 0x303d4a
#define WARNING_RING ui_px(104)
#define WARNING_TOP ui_px(40)
#define WARNING_GAP ui_px(20)
#define WARNING_CORNER ui_px(28)
#define WARNING_SHOW_MS 10000
#define WARNING_OPA 245
#define SECONDS_PER_MINUTE 60
#define SHARE_FULL 1000
#define SHEET_WIDTH ui_px(560)
#define SHEET_PAD ui_px(24)
#define SHEET_INNER (SHEET_WIDTH - 2 * SHEET_PAD)
#define SHEET_ROW_HEIGHT ui_px(52)
#define SHEET_ROW_PAD ui_px(18)
#define SHEET_IDLE_MS 15000
#define SHEET_ROWS 4
#define TIME_TEXT 32

static const char *const sheet_titles[SHEET_ROWS] = {
  "15 more minutes", "30 more minutes", "1 more hour", "Open the full menu",
};
static const int sheet_minutes[SHEET_ROWS] = {15, 30, 60, 0};
static const char clock_text[] = "The kids menu opens when the clock is set. The time comes from "
  "the TV signal or the internet.";

static lv_obj_t *closed_page;
static enum ui_kids_phase shown_phase;
static int64_t shown_opens_at;
static lv_obj_t *sky;
static uint32_t *sky_pixels;
static lv_image_dsc_t sky_image;
static lv_obj_t *moon;
static lv_obj_t *clock_icon;
static lv_obj_t *heading;
static lv_obj_t *line;
static lv_obj_t *warning;
static lv_obj_t *warning_ring;
static lv_obj_t *warning_moon;
static lv_obj_t *warning_count;
static lv_obj_t *warning_title;
static lv_obj_t *warning_detail;
static int first_warning_begun;
static int first_warning_over;
static uint32_t first_warning_since;
static lv_obj_t *sheet_tint;
static lv_obj_t *sheet;
static lv_obj_t *sheet_lead;
static lv_obj_t *sheet_rows[SHEET_ROWS];
static lv_obj_t *sheet_values[SHEET_ROWS];
static lv_timer_t *sheet_timer;
static uint32_t sheet_used_at;
static int sheet_first;
static int sheet_focus;

static int closed_shows(const struct ui_kids_state *state);
static void show_sky(void);
static void place_lines(int heading_top, int line_top);
static void build_warning(void);
static void place_warning(void);
static void show_warning_text(const struct ui_kids_state *state);
static void build_sheet(void);
static void build_sheet_row(int index);
static void render_sheet(void);
static void close_when_idle(lv_timer_t *timer);
static void set_shown(lv_obj_t *object, int shown);
static void time_of(int64_t moment, char *out, size_t size);

void ui_kids_closed_create(lv_obj_t *layer) {
  closed_page = lv_obj_create(layer);
  lv_obj_remove_style_all(closed_page);
  lv_obj_set_size(closed_page, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(closed_page, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(closed_page, LV_OPA_COVER, 0);
  lv_obj_remove_flag(closed_page, LV_OBJ_FLAG_SCROLLABLE);
  sky = lv_image_create(closed_page);
  moon = ui_kids_ring_create(closed_page, MOON_RING);
  lv_obj_align(moon, LV_ALIGN_TOP_MID, 0, MOON_TOP);
  lv_obj_center(ui_kids_icon_create(moon, UI_KIDS_ICON_MOON, MOON_RING, COLOUR_MOON));
  clock_icon = ui_kids_icon_create(closed_page, UI_KIDS_ICON_CLOCK, CLOCK_SIZE, COLOUR_TEXT_1);
  lv_obj_align(clock_icon, LV_ALIGN_TOP_MID, 0, CLOCK_TOP);
  heading = ui_text(closed_page, ui_kids_font(UI_KIDS_FONT_HEADING), COLOUR_TEXT_1, "");
  line = ui_text(closed_page, ui_kids_font(UI_KIDS_FONT_LINE), COLOUR_LINE, "");
  lv_obj_set_style_text_align(line, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_line_space(line,
    ui_px(LINE_LINE) - lv_font_get_line_height(ui_kids_font(UI_KIDS_FONT_LINE)), 0);
  set_shown(closed_page, 0);
}

void ui_kids_closed_show(const struct ui_kids_state *state) {
  if (closed_shows(state)) return;
  shown_phase = state->phase;
  shown_opens_at = state->opens_at;
  const int no_clock = state->phase == UI_KIDS_NO_CLOCK;
  char text[UI_LONG_TEXT * 2];
  char opens[TIME_TEXT] = "";
  if (state->opens_at) time_of(state->opens_at, opens, sizeof opens);
  if (no_clock) snprintf(text, sizeof text, "%s", clock_text);
  else snprintf(text, sizeof text, "The kids menu opens again at %s", opens);
  show_sky();
  set_shown(moon, !no_clock);
  set_shown(clock_icon, no_clock);
  lv_label_set_text(heading, no_clock ? "The clock is not set" : "Bedtime");
  ui_set_balanced_text(line, text, LINE_WIDTH);
  place_lines(no_clock ? CLOCK_HEADING_TOP : MOON_HEADING_TOP,
    no_clock ? CLOCK_LINE_TOP : MOON_LINE_TOP);
  set_shown(closed_page, 1);
}

void ui_kids_closed_hide(void) {
  if (lv_obj_has_flag(closed_page, LV_OBJ_FLAG_HIDDEN)) return;
  set_shown(closed_page, 0);
  if (!sky_pixels) return;
  lv_image_set_src(sky, NULL);
  lv_image_cache_drop(&sky_image);
  free(sky_pixels);
  sky_pixels = NULL;
}

void ui_kids_warning_show(const struct ui_kids_state *state, int in_the_way) {
  if (state->warning == UI_KIDS_NO_WARNING) {
    first_warning_over = 0;
    first_warning_begun = 0;
    ui_kids_warning_hide();
    return;
  }
  if (!warning) build_warning();
  const int last = state->warning == UI_KIDS_LAST_WARNING;
  if (!last && !first_warning_begun) first_warning_since = lv_tick_get();
  first_warning_begun = 1;
  if (!last && lv_tick_elaps(first_warning_since) >= WARNING_SHOW_MS) first_warning_over = 1;
  if (in_the_way || (!last && first_warning_over)) {
    ui_kids_warning_hide();
    return;
  }
  show_warning_text(state);
  set_shown(warning, 1);
  place_warning();
}

void ui_kids_warning_hide(void) {
  if (warning) set_shown(warning, 0);
}

int ui_kids_warning_showing(void) {
  return warning && !lv_obj_has_flag(warning, LV_OBJ_FLAG_HIDDEN);
}

int ui_kids_warning_place(struct ui_board_place *place, int *corner) {
  if (!ui_kids_warning_showing()) return 0;
  lv_area_t area;
  lv_obj_get_coords(warning, &area);
  *place = (struct ui_board_place){area.x1, area.y1, lv_area_get_width(&area),
    lv_area_get_height(&area)};
  *corner = WARNING_CORNER;
  return 1;
}

void ui_kids_sheet_open(const struct ui_kids_state *state, int time_offered,
  enum ui_kids_opens opens) {
  if (!sheet_tint) build_sheet();
  ui_game_interrupt();
  sheet_first = time_offered ? 0 : SHEET_ROWS - 1;
  sheet_focus = sheet_first;
  const char *full_menu = opens == UI_KIDS_AT_POWER_ON ? "Until standby" : "Until Kids opens again";
  const int64_t from = state->phase == UI_KIDS_OPEN ? state->stops_at : ui_guide_now();
  for (int i = 0; i < SHEET_ROWS; i++) {
    char at[TIME_TEXT] = "";
    char until[TIME_TEXT + 8] = "";
    if (from && state->phase != UI_KIDS_NO_CLOCK) {
      time_of(from + (int64_t)sheet_minutes[i] * SECONDS_PER_MINUTE, at, sizeof at);
      snprintf(until, sizeof until, "Until %s", at);
    }
    lv_label_set_text(sheet_values[i], sheet_minutes[i] ? until : full_menu);
    set_shown(sheet_rows[i], i >= sheet_first);
  }
  set_shown(sheet_lead, time_offered);
  render_sheet();
  set_shown(sheet_tint, 1);
  lv_obj_move_foreground(sheet_tint);
  sheet_used_at = lv_tick_get();
  if (!sheet_timer) sheet_timer = lv_timer_create(close_when_idle, 500, NULL);
}

void ui_kids_sheet_close(void) {
  if (!ui_kids_sheet_showing()) return;
  set_shown(sheet_tint, 0);
  if (sheet_timer) lv_timer_delete(sheet_timer);
  sheet_timer = NULL;
}

int ui_kids_sheet_showing(void) {
  return sheet_tint && !lv_obj_has_flag(sheet_tint, LV_OBJ_FLAG_HIDDEN);
}

enum ui_kids_choice ui_kids_sheet_handle_key(enum ui_key key) {
  sheet_used_at = lv_tick_get();
  const int step = (key == UI_KEY_DOWN) - (key == UI_KEY_UP);
  const int next = sheet_focus + step;
  if (step && next >= sheet_first && next < SHEET_ROWS) {
    sheet_focus = next;
    ui_play_menu_sound("focus");
    render_sheet();
  }
  if (key == UI_KEY_BACK) ui_kids_sheet_close();
  if (key != UI_KEY_OK) return UI_KIDS_CHOICE_NONE;
  ui_play_menu_sound("select");
  ui_kids_sheet_close();
  return (enum ui_kids_choice)(UI_KIDS_CHOICE_QUARTER_HOUR + sheet_focus);
}

static int closed_shows(const struct ui_kids_state *state) {
  return !lv_obj_has_flag(closed_page, LV_OBJ_FLAG_HIDDEN) && shown_phase == state->phase &&
    shown_opens_at == state->opens_at;
}

static void show_sky(void) {
  if (sky_pixels) return;
  sky_pixels = ui_kids_night_sky(SCREEN_WIDTH, SCREEN_HEIGHT);
  if (!sky_pixels) return;
  ui_describe_xrgb(&sky_image, sky_pixels, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_image_set_src(sky, &sky_image);
}

static void place_lines(int heading_top, int line_top) {
  const int heading_height = lv_font_get_line_height(ui_kids_font(UI_KIDS_FONT_HEADING));
  const int line_height = lv_font_get_line_height(ui_kids_font(UI_KIDS_FONT_LINE));
  lv_obj_align(heading, LV_ALIGN_TOP_MID, 0,
    ui_px(heading_top) + (ui_px(HEADING_LINE) - heading_height) / 2);
  lv_obj_align(line, LV_ALIGN_TOP_MID, 0,
    ui_px(line_top) + (ui_px(LINE_LINE) - line_height) / 2);
}

static void build_warning(void) {
  warning = ui_card(lv_layer_top(), LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(warning, WARNING_OPA, 0);
  lv_obj_set_style_border_color(warning, lv_color_hex(COLOUR_EDGE), 0);
  lv_obj_set_style_radius(warning, WARNING_CORNER, 0);
  lv_obj_set_style_pad_ver(warning, ui_px(16), 0);
  lv_obj_set_style_pad_left(warning, ui_px(18), 0);
  lv_obj_set_style_pad_right(warning, ui_px(30), 0);
  lv_obj_set_flex_flow(warning, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(warning, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(warning, WARNING_GAP, 0);
  warning_ring = ui_kids_ring_create(warning, WARNING_RING);
  warning_moon = ui_kids_icon_create(warning_ring, UI_KIDS_ICON_MOON, WARNING_RING, COLOUR_MOON);
  lv_obj_center(warning_moon);
  warning_count = ui_text(warning_ring, ui_kids_font(UI_KIDS_FONT_COUNT_DOWN), 0xffffff, "");
  lv_obj_center(warning_count);
  lv_obj_t *column = lv_obj_create(warning);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  warning_title = ui_text(column, ui_kids_font(UI_KIDS_FONT_WARNING), COLOUR_TEXT_1, "");
  warning_detail = ui_text(column, ui_kids_font(UI_KIDS_FONT_SMALL), COLOUR_TEXT_2, "");
  set_shown(warning, 0);
}

static void place_warning(void) {
  lv_obj_align(warning, LV_ALIGN_TOP_RIGHT, -SCREEN_PAD, WARNING_TOP);
}

static void show_warning_text(const struct ui_kids_state *state) {
  const int last = state->warning == UI_KIDS_LAST_WARNING;
  const int minutes = (state->seconds_left + SECONDS_PER_MINUTE - 1) / SECONDS_PER_MINUTE;
  if (last) lv_label_set_text(warning_title, "Bedtime in 1 minute");
  else if (!ui_kids_warning_showing()) {
    lv_label_set_text_fmt(warning_title, "%d minutes until bedtime", minutes);
  }
  lv_label_set_text_fmt(warning_count, "%d", state->seconds_left);
  set_shown(warning_count, last);
  set_shown(warning_moon, !last);
  ui_kids_ring_set(warning_ring,
    last ? state->seconds_left * SHARE_FULL / SECONDS_PER_MINUTE : SHARE_FULL);
  char closes[TIME_TEXT] = "";
  if (state->stops_at) time_of(state->stops_at, closes, sizeof closes);
  lv_label_set_text_fmt(warning_detail, "The kids menu closes at %s", closes);
  set_shown(warning_detail, closes[0] != 0);
}

static void build_sheet(void) {
  sheet_tint = ui_modal_tint(lv_layer_top());
  sheet = ui_card(sheet_tint, SHEET_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(sheet, SHEET_PAD, 0);
  lv_obj_set_style_bg_color(sheet, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(sheet, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(sheet, ui_px(6), 0);
  lv_obj_center(sheet);
  ui_text(sheet, ui_fonts.section, COLOUR_TEXT_1, "Parents");
  sheet_lead = ui_text(sheet, ui_fonts.meta, COLOUR_TEXT_2, "Extra time is for tonight only.");
  lv_obj_set_style_pad_bottom(sheet_lead, ui_px(4), 0);
  for (int i = 0; i < SHEET_ROWS; i++) build_sheet_row(i);
  lv_obj_t *hints = ui_hint_bar(sheet, SHEET_INNER, 0);
  lv_obj_set_style_margin_top(hints, ui_px(10), 0);
  ui_key_hint(hints, "Back", "Cancel");
}

static void build_sheet_row(int index) {
  lv_obj_t *row = lv_obj_create(sheet);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, SHEET_INNER, SHEET_ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, SHEET_ROW_PAD, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(ui_text(row, ui_fonts.body, COLOUR_TEXT_1, sheet_titles[index]),
    LV_ALIGN_LEFT_MID, 0, 0);
  sheet_values[index] = ui_text(row, ui_kids_font(UI_KIDS_FONT_SMALL), COLOUR_TEXT_2, "");
  lv_obj_align(sheet_values[index], LV_ALIGN_RIGHT_MID, 0, 0);
  sheet_rows[index] = row;
}

static void render_sheet(void) {
  for (int i = 0; i < SHEET_ROWS; i++) {
    const int focused = i == sheet_focus;
    lv_obj_set_style_bg_color(sheet_rows[i],
      lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(sheet_rows[i], 0),
      lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1), 0);
    lv_obj_set_style_text_color(sheet_values[i],
      lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_2), 0);
  }
}

static void close_when_idle(lv_timer_t *timer) {
  (void)timer;
  if (lv_tick_elaps(sheet_used_at) >= SHEET_IDLE_MS) ui_kids_sheet_close();
}

static void set_shown(lv_obj_t *object, int shown) {
  if (shown) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static void time_of(int64_t moment, char *out, size_t size) {
  ui_guide_format_time(moment, ui_guide_clock_24_hour(), 0, out, size);
}
