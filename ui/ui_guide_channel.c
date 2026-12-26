#include <stdio.h>
#include <string.h>
#include "ui_guide_internal.h"

#define VISIBLE_ROWS RECORDINGS_ROWS
#define ROW_SLOTS (VISIBLE_ROWS + UI_ROW_POOL_SPARE)
#define ROW_HEIGHT RECORDINGS_ROW_HEIGHT
#define ROW_WIDTH (CONTENT_WIDTH - ui_px(8))
#define ROW_PAD ui_px(20)
#define TEXT_X ui_px(24)
#define LINE_WIDTH (CONTENT_WIDTH - ui_px(60) - TEXT_X)
#define END_WIDTH (LINE_WIDTH * 2 / 5)
#define DETAIL_WIDTH (LINE_WIDTH - END_WIDTH - ui_px(24))
#define BAR_HEIGHT ui_px(3)
#define HEADING_Y ui_px(14)
#define DAY_WIDTH ui_px(300)
#define DAY_Y ui_top_on_baseline(ui_fonts.meta, ui_fonts.section, HEADING_Y)
#define PROGRESS_RANGE 1000

struct row_widgets {
  lv_obj_t *box;
  lv_obj_t *dot;
  lv_obj_t *title;
  lv_obj_t *detail;
  lv_obj_t *end;
  lv_obj_t *progress;
};

static lv_obj_t *page;
static lv_obj_t *heading;
static lv_obj_t *day_label;
static lv_obj_t *empty_label;
static struct row_widgets rows[ROW_SLOTS];
static struct ui_row_pool row_pool;
static int top;

static void build_rows(void);
static lv_obj_t *build_line(lv_obj_t *box, const lv_font_t *font, uint32_t colour, int width);
static lv_obj_t *build_progress(lv_obj_t *box);
static void build_hints(void);
static void keep_selected_visible(int selected, int count);
static void render_heading(const struct ui_guide_channel_view *view);
static void render_row(struct row_widgets *row, const struct ui_guide_channel_view *view, int at);
static void describe_when(const struct ui_guide_event *event, const struct ui_guide_channel_view *view,
  char *out, size_t size);
static void describe_end(const struct ui_guide_event *event, const struct ui_guide_mark *mark,
  int64_t now, char *out, size_t size);
static void render_progress(lv_obj_t *bar, const struct ui_guide_event *event, int recording,
  int64_t now);
static const char *text_of(const struct ui_guide *guide, uint32_t offset);
static void show(lv_obj_t *object, int visible);

void ui_guide_channel_create(lv_obj_t *parent) {
  page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_pos(page, 0, -RECORDINGS_RAISE);
  lv_obj_set_size(page, CONTENT_WIDTH, RECORDINGS_PANEL_HEIGHT);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  heading = ui_breadcrumb_create(page, CONTENT_WIDTH - DAY_WIDTH - ui_px(16));
  lv_obj_align(heading, LV_ALIGN_TOP_LEFT, ROW_INSET, HEADING_Y);
  day_label = build_line(page, ui_fonts.meta, COLOUR_TEXT_3, DAY_WIDTH);
  lv_obj_set_style_text_align(day_label, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(day_label, LV_ALIGN_TOP_RIGHT, -ROW_INSET, DAY_Y);
  build_rows();
  empty_label = ui_text(page, ui_fonts.body, COLOUR_TEXT_3, "No programme information");
  lv_obj_align(empty_label, LV_ALIGN_TOP_LEFT, ui_px(12), RECORDINGS_LIST_Y + ui_px(12));
  build_hints();
  show(page, 0);
}

void ui_guide_channel_show(const struct ui_guide_channel_view *view) {
  show(page, 1);
  keep_selected_visible(view->selected - view->first, view->count);
  render_heading(view);
  ui_row_pool_show_list(&row_pool, top, view->count);
  for (int i = 0; i < ROW_SLOTS; i++) {
    const int at = ui_row_pool_index(&row_pool, i);
    const int filled = at >= 0 && at < view->count;
    show(rows[i].box, filled);
    if (filled) render_row(&rows[i], view, view->first + at);
  }
  show(empty_label, view->count == 0);
}

void ui_guide_channel_hide(void) {
  show(page, 0);
}

void ui_guide_channel_glide(void) {
  ui_row_pool_glide(&row_pool);
}

void ui_guide_channel_scroll_to(int row) {
  top = row;
}

static void build_rows(void) {
  ui_row_pool_create(&row_pool, page, VISIBLE_ROWS, ROW_HEIGHT, RECORDINGS_ROW_GAP);
  ui_row_pool_place(&row_pool, 0, RECORDINGS_LIST_Y, CONTENT_WIDTH, VISIBLE_ROWS);
  for (int i = 0; i < ROW_SLOTS; i++) {
    struct row_widgets *row = &rows[i];
    row->box = lv_obj_create(row_pool.holder);
    lv_obj_remove_style_all(row->box);
    lv_obj_set_size(row->box, ROW_WIDTH, ROW_HEIGHT);
    lv_obj_set_pos(row->box, ROW_INSET, ui_row_pool_slot_y(&row_pool, i));
    lv_obj_set_style_radius(row->box, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(row->box, ROW_PAD, 0);
    lv_obj_remove_flag(row->box, LV_OBJ_FLAG_SCROLLABLE);
    row->dot = ui_record_dot(row->box);
    lv_obj_align(row->dot, LV_ALIGN_LEFT_MID, 0, 0);
    row->title = build_line(row->box, ui_fonts.section, COLOUR_TEXT_1, LINE_WIDTH);
    lv_obj_align(row->title, LV_ALIGN_TOP_LEFT, TEXT_X, RECORDINGS_NAME_TOP);
    row->detail = build_line(row->box, ui_fonts.meta, COLOUR_TEXT_2, DETAIL_WIDTH);
    lv_obj_align(row->detail, LV_ALIGN_TOP_LEFT, TEXT_X, RECORDINGS_NOW_TOP);
    row->end = build_line(row->box, ui_fonts.meta, COLOUR_TEXT_3, END_WIDTH);
    lv_obj_set_style_text_align(row->end, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(row->end, LV_ALIGN_TOP_LEFT, TEXT_X + LINE_WIDTH - END_WIDTH, RECORDINGS_NOW_TOP);
    row->progress = build_progress(row->box);
  }
}

static lv_obj_t *build_line(lv_obj_t *box, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *label = ui_text(box, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(label, width, lv_font_get_line_height(font));
  return label;
}

static lv_obj_t *build_progress(lv_obj_t *box) {
  lv_obj_t *bar = lv_bar_create(box);
  lv_obj_set_size(bar, DETAIL_WIDTH, BAR_HEIGHT);
  lv_obj_align(bar, LV_ALIGN_TOP_LEFT, TEXT_X, RECORDINGS_BAR_TOP);
  lv_bar_set_range(bar, 0, PROGRESS_RANGE);
  lv_obj_set_style_bg_opa(bar, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_ON_PRIMARY), LV_PART_MAIN | LV_STATE_USER_1);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  return bar;
}

static void build_hints(void) {
  lv_obj_t *hints = ui_hint_bar(page, CONTENT_WIDTH - ui_px(16), RECORDINGS_FOOTER_Y);
  ui_key_hint(hints, "OK", "Details");
  ui_record_hint(hints, "Record");
  ui_glyph_hint(hints, UI_GLYPH_REWIND, UI_GLYPH_FAST_FORWARD, "Day");
  lv_label_set_text(lv_obj_get_child(ui_channel_change_hint(hints), -1), "Channel");
  ui_key_hint(hints, "Back", "Guide");
}

static void keep_selected_visible(int selected, int count) {
  if (selected < top) top = selected;
  if (selected >= top + VISIBLE_ROWS) top = selected - VISIBLE_ROWS + 1;
  if (top > count - VISIBLE_ROWS) top = count - VISIBLE_ROWS;
  if (top < 0) top = 0;
}

static void render_heading(const struct ui_guide_channel_view *view) {
  const struct ui_guide_channel *channel = &view->guide->channels[view->channel];
  char name[UI_TEXT * 2];
  snprintf(name, sizeof name, "%d  %s", channel->number, channel->name);
  ui_breadcrumb_set(heading, "Guide", name);
  char day[UI_TEXT] = "";
  if (view->count) {
    const int64_t start = view->guide->events[view->first + top].start;
    ui_guide_format_day(start > view->now ? start : view->now, view->now, 1, day, sizeof day);
  }
  lv_label_set_text(day_label, day);
}

static void render_row(struct row_widgets *row, const struct ui_guide_channel_view *view, int at) {
  const struct ui_guide_event *event = &view->guide->events[at];
  const struct ui_guide_mark *mark = ui_guide_mark_for(event->id);
  char text[UI_LONG_TEXT];
  lv_label_set_text(row->title, text_of(view->guide, event->title));
  describe_when(event, view, text, sizeof text);
  lv_label_set_text(row->detail, text);
  describe_end(event, mark, view->now, text, sizeof text);
  lv_label_set_text(row->end, text);
  lv_obj_set_style_text_color(row->end, lv_color_hex(mark ? COLOUR_RECORD : COLOUR_TEXT_3), 0);
  show(row->dot, mark != NULL);
  render_progress(row->progress, event, mark && mark->state == UI_GUIDE_RECORDING, view->now);
  ui_style_row(row->box, view->focused && at == view->selected);
}

static void describe_when(const struct ui_guide_event *event, const struct ui_guide_channel_view *view,
  char *out, size_t size) {
  char span[UI_TEXT];
  char day[UI_TEXT];
  ui_guide_format_span(event->start, event->stop, view->clock_24_hour, span, sizeof span);
  if (event->start <= view->now || !ui_guide_days_between(view->now, event->start)) {
    snprintf(out, size, "%s", span);
    return;
  }
  ui_guide_format_day(event->start, view->now, 1, day, sizeof day);
  snprintf(out, size, "%s %s", day, span);
}

static void describe_end(const struct ui_guide_event *event, const struct ui_guide_mark *mark,
  int64_t now, char *out, size_t size) {
  if (mark) {
    snprintf(out, size, "%s", mark->state == UI_GUIDE_RECORDING ? "Recording"
      : "Recording scheduled");
    return;
  }
  if (event->start <= now) {
    char left[UI_TEXT];
    ui_guide_format_length((event->stop - now + 59) / 60 * 60, left, sizeof left);
    snprintf(out, size, "%s left", left);
    return;
  }
  ui_guide_format_length(event->stop - event->start, out, size);
}

static void render_progress(lv_obj_t *bar, const struct ui_guide_event *event, int recording,
  int64_t now) {
  const int64_t length = event->stop - event->start;
  const int airing = event->start <= now && now < event->stop;
  show(bar, airing);
  if (!airing) return;
  const uint32_t fill = recording ? COLOUR_RECORD : COLOUR_PRIMARY;
  lv_obj_set_style_bg_color(bar, lv_color_hex(fill), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(bar, lv_color_hex(recording ? COLOUR_RECORD : COLOUR_ON_PRIMARY),
    LV_PART_INDICATOR | LV_STATE_USER_1);
  lv_bar_set_value(bar, (int32_t)((now - event->start) * PROGRESS_RANGE / length), LV_ANIM_OFF);
}

static const char *text_of(const struct ui_guide *guide, uint32_t offset) {
  return offset && offset < guide->text_size ? guide->text + offset : "";
}

static void show(lv_obj_t *object, int visible) {
  if (visible == !lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return;
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
