#include <string.h>
#include "ui_ad_marks.h"
#include "ui_internal.h"
#include "ui_seek_picture_rules.h"

#define COLOUR_MARK_BEHIND 0xa8f0df
#define COLOUR_MARK_AHEAD COLOUR_TEXT_2
#define LEAST_MARK_WIDTH ui_px(2)

static struct ui_ad_mark marks[UI_AD_MARK_LIMIT];
static int mark_count;
static int position_shown;
static int length_shown;
static lv_obj_t *bar;

static void draw_marks(lv_event_t *event);
static void draw_span(lv_layer_t *layer, int from, int to, uint32_t colour);

void ui_ad_marks_create(lv_obj_t *progress_bar) {
  bar = progress_bar;
  lv_obj_add_event_cb(bar, draw_marks, LV_EVENT_DRAW_MAIN_END, NULL);
}

void ui_player_set_ad_marks(const struct ui_ad_mark *next, int count) {
  mark_count = count > UI_AD_MARK_LIMIT ? UI_AD_MARK_LIMIT : count;
  if (mark_count) memcpy(marks, next, (size_t)mark_count * sizeof marks[0]);
  if (bar) lv_obj_invalidate(bar);
}

void ui_ad_marks_place(int position, int length) {
  const int changed = mark_count && (position != position_shown || length != length_shown);
  position_shown = position;
  length_shown = length;
  if (changed) lv_obj_invalidate(bar);
}

static void draw_marks(lv_event_t *event) {
  if (length_shown <= 0) return;
  lv_layer_t *layer = lv_event_get_layer(event);
  const int width = lv_obj_get_width(bar);
  const int inset = lv_obj_get_height(bar) / 2;
  const int here = ui_seek_place(position_shown, length_shown, width);
  for (int i = 0; i < mark_count; i++) {
    int from = ui_seek_place(marks[i].start_seconds, length_shown, width);
    int to = ui_seek_place(marks[i].end_seconds, length_shown, width);
    if (to - from < LEAST_MARK_WIDTH) to = from + LEAST_MARK_WIDTH;
    if (from < inset) from = inset;
    if (to > width - inset) to = width - inset;
    const int split = here < from ? from : here > to ? to : here;
    draw_span(layer, from, split, COLOUR_MARK_BEHIND);
    draw_span(layer, split, to, COLOUR_MARK_AHEAD);
  }
}

static void draw_span(lv_layer_t *layer, int from, int to, uint32_t colour) {
  if (to <= from) return;
  lv_draw_rect_dsc_t style;
  lv_draw_rect_dsc_init(&style);
  style.bg_color = lv_color_hex(colour);
  lv_area_t area;
  lv_obj_get_coords(bar, &area);
  area.x2 = area.x1 + to - 1;
  area.x1 += from;
  lv_draw_rect(layer, &style, &area);
}
