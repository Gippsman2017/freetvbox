#include <stdlib.h>
#include <string.h>
#include "ui_internal.h"
#include "ui_seek_picture.h"
#include "ui_seek_picture_rules.h"

#define PICTURE_WIDTH ui_px(240)
#define PICTURE_HEIGHT ui_px(135)
#define PICTURE_RADIUS ui_px(12)
#define PICTURE_BORDER ui_px(2)
#define PICTURE_EDGE ui_px(1)
#define TIME_INSET (ui_px(8) - PICTURE_BORDER)
#define TIME_HEIGHT ui_px(26)
#define TIME_PAD ui_px(9)
#define TIME_RADIUS ui_px(7)
#define LOADING_POLL_MS 40
#define BOX_POLL_MS 250
#define STEPS_AHEAD 2
#define NOTHING_SHOWN (-1)

static struct ui_seek_picture_source source;
static lv_obj_t *frame;
static lv_obj_t *picture;
static lv_obj_t *time_box;
static lv_obj_t *time_text;
static lv_timer_t *poll;
static lv_image_dsc_t image;
static uint32_t *pixels;
static int pixels_width;
static int pixels_height;
static int64_t shown_ms = NOTHING_SHOWN;
static struct ui_seek_moment moment;
static int active;
static int held_position = NOTHING_SHOWN;
static enum ui_seek_view view;
static uint32_t loading_since;
static int loading;

static void refresh(lv_timer_t *timer);
static enum ui_seek_picture_state read_picture(void);
static void prepare_ahead(void);
static int waited_ms(enum ui_seek_picture_state state);
static void render(enum ui_seek_view next, int picture_changed);
static void show_time(void);
static int make_pixels(void);
static void set_shown(lv_obj_t *object, int shown);

void ui_set_seek_picture_source(const struct ui_seek_picture_source *next) {
  source = *next;
}

void ui_seek_picture_create(lv_obj_t *screen) {
  frame = lv_obj_create(screen);
  lv_obj_remove_style_all(frame);
  lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(frame, PICTURE_WIDTH, PICTURE_HEIGHT);
  lv_obj_set_style_radius(frame, PICTURE_RADIUS, 0);
  lv_obj_set_style_clip_corner(frame, true, 0);
  lv_obj_set_style_bg_color(frame, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(frame, PICTURE_BORDER, 0);
  lv_obj_set_style_border_color(frame, lv_color_hex(COLOUR_TEXT_1), 0);
  lv_obj_set_style_border_post(frame, true, 0);
  lv_obj_set_style_outline_width(frame, PICTURE_EDGE, 0);
  lv_obj_set_style_outline_color(frame, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_outline_opa(frame, LV_OPA_60, 0);
  picture = lv_image_create(frame);
  lv_obj_set_pos(picture, -PICTURE_BORDER, -PICTURE_BORDER);
  time_box = lv_obj_create(frame);
  lv_obj_remove_style_all(time_box);
  lv_obj_remove_flag(time_box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(time_box, LV_SIZE_CONTENT, TIME_HEIGHT);
  lv_obj_set_style_pad_hor(time_box, TIME_PAD, 0);
  lv_obj_set_style_radius(time_box, TIME_RADIUS, 0);
  lv_obj_set_style_bg_color(time_box, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(time_box, LV_OPA_80, 0);
  lv_obj_align(time_box, LV_ALIGN_BOTTOM_LEFT, TIME_INSET, -TIME_INSET);
  time_text = ui_text(time_box, ui_fonts.meta, COLOUR_TEXT_1, "");
  lv_obj_align(time_text, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_add_flag(frame, LV_OBJ_FLAG_HIDDEN);
  poll = lv_timer_create(refresh, LOADING_POLL_MS, NULL);
  lv_timer_pause(poll);
}

void ui_seek_picture_show(const struct ui_seek_moment *next) {
  if (!frame || !source.read) return;
  const int turned = active && (moment.speed > 0) != (next->speed > 0);
  if (!active || turned) held_position = NOTHING_SHOWN;
  if (!active) loading = 0;
  active = 1;
  moment = *next;
  held_position = ui_seek_steady_position(held_position, moment.position, moment.speed);
  refresh(NULL);
}

void ui_seek_picture_hide(void) {
  if (!active) return;
  active = 0;
  loading = 0;
  shown_ms = NOTHING_SHOWN;
  render(UI_SEEK_VIEW_HIDDEN, 0);
  lv_timer_pause(poll);
}

int ui_seek_picture_showing(void) {
  return view != UI_SEEK_VIEW_HIDDEN;
}

static void refresh(lv_timer_t *timer) {
  (void)timer;
  const int64_t before = shown_ms;
  const enum ui_seek_picture_state state = read_picture();
  prepare_ahead();
  const int showed = ui_seek_picture_showing();
  render(ui_seek_view_after(view, state, waited_ms(state)), shown_ms != before);
  if (showed != ui_seek_picture_showing()) ui_seek_picture_changed();
  lv_timer_set_period(poll, state == UI_SEEK_PICTURE_LOADING ? LOADING_POLL_MS : BOX_POLL_MS);
  if (state == UI_SEEK_PICTURE_READY || !active) lv_timer_pause(poll);
  else lv_timer_resume(poll);
}

static enum ui_seek_picture_state read_picture(void) {
  if (make_pixels()) return UI_SEEK_PICTURE_NONE;
  return source.read((int64_t)held_position * 1000, pixels_width, pixels_height, pixels,
    &shown_ms);
}

static void prepare_ahead(void) {
  for (int step = 1; source.prepare && step <= STEPS_AHEAD; step++) {
    const int ahead = ui_seek_ahead_position(held_position, moment.speed, step);
    if (ahead < 0 || ahead > moment.length) return;
    source.prepare((int64_t)ahead * 1000, pixels_width, pixels_height);
  }
}

static int waited_ms(enum ui_seek_picture_state state) {
  if (state != UI_SEEK_PICTURE_LOADING) {
    loading = 0;
    return 0;
  }
  if (!loading) loading_since = lv_tick_get();
  loading = 1;
  return (int)lv_tick_elaps(loading_since);
}

static void render(enum ui_seek_view next, int picture_changed) {
  view = next;
  set_shown(frame, view != UI_SEEK_VIEW_HIDDEN);
  if (view == UI_SEEK_VIEW_HIDDEN) return;
  const int centre = moment.bar_left +
    ui_seek_place(held_position, moment.length, moment.bar_width);
  lv_obj_set_pos(frame, ui_seek_picture_x(centre, PICTURE_WIDTH, SCREEN_PAD, SCREEN_WIDTH),
    moment.bottom - PICTURE_HEIGHT);
  if (view == UI_SEEK_VIEW_PICTURE) {
    if (lv_image_get_src(picture) != &image) lv_image_set_src(picture, &image);
    if (picture_changed) lv_obj_invalidate(picture);
  }
  if (view == UI_SEEK_VIEW_BOX) show_time();
  set_shown(picture, view == UI_SEEK_VIEW_PICTURE);
  set_shown(time_box, view == UI_SEEK_VIEW_BOX);
}

static void show_time(void) {
  if (strcmp(moment.time, lv_label_get_text(time_text))) lv_label_set_text(time_text, moment.time);
}

static int make_pixels(void) {
  if (pixels) return 0;
  pixels_width = PICTURE_WIDTH;
  pixels_height = PICTURE_HEIGHT;
  pixels = calloc((size_t)pixels_width * pixels_height, sizeof *pixels);
  if (!pixels) return 1;
  ui_describe_xrgb(&image, pixels, pixels_width, pixels_height);
  return 0;
}

static void set_shown(lv_obj_t *object, int shown) {
  if (shown == !lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return;
  if (shown) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
