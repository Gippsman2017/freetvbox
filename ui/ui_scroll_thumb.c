#include <stdlib.h>
#include "ui_internal.h"

#define TRACK_WIDTH ui_px(4)
#define TRACK_GAP ui_px(8)
#define THUMB_MIN_LENGTH ui_px(32)
#define FADE_IN_MS 150
#define IDLE_MS 1000
#define FADE_OUT_MS 500
#define WATCH_MS 50

static lv_obj_t *track;
static lv_obj_t *thumb;
static lv_obj_t *followed;
static lv_timer_t *watch;
static uint32_t last_motion;
static int fades_animated = 1;
static int hides_when_idle;
static int track_inset = UI_SCROLL_BAR_INSET_DEFAULT;
static struct ui_scroll_span followed_span;

static void attach(lv_obj_t *scroller);
static void refit_followed(void);
static void build_track(lv_obj_t *screen);
static int fit_track(lv_obj_t *scroller, const struct ui_scroll_span *span);
static int thumb_y_at(int position, int travel, const struct ui_scroll_span *span);
static uint32_t scroll_ms(lv_obj_t *scroller);
static void slide(int from, int to, uint32_t ms);
static void fade(lv_opa_t to, uint32_t ms);
static void hide_now(void);
static void watch_tick(lv_timer_t *timer);
static void forget_followed(lv_event_t *event);
static void forget_track(lv_event_t *event);
static void set_thumb_y(void *object, int32_t y);
static void set_track_opa(void *object, int32_t opa);
static void hide_when_clear(lv_anim_t *anim);
static int clamp(int value, int low, int high);

void ui_scroll_thumb_follow(lv_obj_t *scroller, struct ui_scroll_span span, int animated) {
  if (span.view <= 0 || span.total <= span.view) return;
  const int was_shown = ui_scroll_thumb_shown();
  attach(scroller);
  followed_span = span;
  const int travel = fit_track(scroller, &span);
  const int from = was_shown ? lv_obj_get_style_y(thumb, 0) : thumb_y_at(span.from, travel, &span);
  fades_animated = animated;
  slide(from, thumb_y_at(span.to, travel, &span), animated ? scroll_ms(scroller) : 0);
  fade(LV_OPA_COVER, animated && hides_when_idle ? FADE_IN_MS : 0);
  last_motion = lv_tick_get();
  lv_timer_resume(watch);
}

void ui_scroll_thumb_adopt(lv_obj_t *scroller) {
  if (!track || followed || !ui_scroll_thumb_shown()) return;
  attach(scroller);
}

int ui_scroll_thumb_shown(void) {
  if (!track || lv_obj_has_flag(track, LV_OBJ_FLAG_HIDDEN)) return 0;
  return lv_obj_get_style_opa(track, 0) > LV_OPA_TRANSP;
}

lv_obj_t *ui_scroll_thumb_track(void) {
  return track;
}

void ui_scroll_thumb_set_hides(int hides) {
  hides_when_idle = hides != 0;
  if (!watch || !ui_scroll_thumb_shown()) return;
  last_motion = lv_tick_get();
  lv_timer_resume(watch);
}

int ui_scroll_thumb_hides(void) {
  return hides_when_idle;
}

void ui_scroll_thumb_set_inset(int design_px) {
  track_inset = design_px > 0 ? design_px : 0;
  if (followed && ui_scroll_thumb_shown()) refit_followed();
}

void ui_scroll_thumb_hide(void) {
  if (track) hide_now();
}

static void attach(lv_obj_t *scroller) {
  lv_obj_t *screen = lv_obj_get_screen(scroller);
  if (!track) build_track(screen);
  if (lv_obj_get_parent(track) != screen) lv_obj_set_parent(track, screen);
  lv_obj_move_foreground(track);
  if (followed == scroller) return;
  if (followed) lv_obj_remove_event_cb(followed, forget_followed);
  followed = scroller;
  lv_obj_add_event_cb(scroller, forget_followed, LV_EVENT_DELETE, NULL);
}

static void refit_followed(void) {
  lv_anim_delete(thumb, set_thumb_y);
  const int travel = fit_track(followed, &followed_span);
  lv_obj_set_y(thumb, thumb_y_at(followed_span.to, travel, &followed_span));
}

static void build_track(lv_obj_t *screen) {
  track = lv_obj_create(screen);
  lv_obj_remove_style_all(track);
  lv_obj_add_flag(track, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(track, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_radius(track, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(track, lv_color_hex(COLOUR_SURFACE_3), 0);
  lv_obj_set_style_opa(track, LV_OPA_TRANSP, 0);
  lv_obj_add_event_cb(track, forget_track, LV_EVENT_DELETE, NULL);
  thumb = lv_obj_create(track);
  lv_obj_remove_style_all(thumb);
  lv_obj_remove_flag(thumb, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_radius(thumb, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(thumb, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(thumb, lv_color_hex(COLOUR_TEXT_3), 0);
  if (!watch) watch = lv_timer_create(watch_tick, WATCH_MS, NULL);
  lv_timer_pause(watch);
}

static int fit_track(lv_obj_t *scroller, const struct ui_scroll_span *span) {
  lv_obj_update_layout(scroller);
  lv_area_t area;
  lv_obj_get_content_coords(scroller, &area);
  const int inset = clamp(ui_px(track_inset), 0, lv_area_get_height(&area) / 4);
  const int height = lv_area_get_height(&area) - 2 * inset;
  const int x = clamp(area.x2 + TRACK_GAP, 0, SCREEN_WIDTH - TRACK_WIDTH);
  lv_obj_set_pos(track, x, area.y1 + inset);
  lv_obj_set_size(track, TRACK_WIDTH, height);
  const int length = clamp(height * span->view / span->total, THUMB_MIN_LENGTH, height);
  lv_obj_set_size(thumb, TRACK_WIDTH, length);
  return height - length;
}

static int thumb_y_at(int position, int travel, const struct ui_scroll_span *span) {
  const int range = span->total - span->view;
  return travel * clamp(position, 0, range) / range;
}

static uint32_t scroll_ms(lv_obj_t *scroller) {
  lv_anim_t *scroll = lv_anim_get(scroller, NULL);
  if (!scroll) return 0;
  const uint32_t ms = lv_anim_resolve_speed(scroll->duration, scroll->start_value,
    scroll->end_value);
  const int32_t left = (int32_t)ms - (scroll->act_time > 0 ? scroll->act_time : 0);
  return left > 0 ? (uint32_t)left : 0;
}

static void slide(int from, int to, uint32_t ms) {
  lv_anim_delete(thumb, set_thumb_y);
  if (!ms || from == to) {
    lv_obj_set_y(thumb, to);
    return;
  }
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, thumb);
  lv_anim_set_exec_cb(&anim, set_thumb_y);
  lv_anim_set_values(&anim, from, to);
  lv_anim_set_duration(&anim, ms);
  lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
  lv_anim_start(&anim);
}

static void fade(lv_opa_t to, uint32_t ms) {
  lv_anim_delete(track, set_track_opa);
  const lv_opa_t from = lv_obj_get_style_opa(track, 0);
  lv_obj_remove_flag(track, LV_OBJ_FLAG_HIDDEN);
  if (!ms || from == to) {
    set_track_opa(track, to);
    if (to == LV_OPA_TRANSP) lv_obj_add_flag(track, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, track);
  lv_anim_set_exec_cb(&anim, set_track_opa);
  lv_anim_set_values(&anim, from, to);
  lv_anim_set_duration(&anim, ms * (uint32_t)abs(to - from) / LV_OPA_COVER);
  lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
  if (to == LV_OPA_TRANSP) lv_anim_set_completed_cb(&anim, hide_when_clear);
  lv_anim_start(&anim);
}

static void hide_now(void) {
  lv_anim_delete(track, set_track_opa);
  lv_anim_delete(thumb, set_thumb_y);
  set_track_opa(track, LV_OPA_TRANSP);
  lv_obj_add_flag(track, LV_OBJ_FLAG_HIDDEN);
  lv_timer_pause(watch);
}

static void watch_tick(lv_timer_t *timer) {
  if (!track) {
    lv_timer_pause(timer);
    return;
  }
  if (followed && !lv_obj_is_visible(followed)) {
    hide_now();
    return;
  }
  if (followed && !hides_when_idle) return;
  if (followed && lv_tick_elaps(last_motion) < IDLE_MS) return;
  fade(LV_OPA_TRANSP, fades_animated && hides_when_idle ? FADE_OUT_MS : 0);
  lv_timer_pause(timer);
}

static void forget_followed(lv_event_t *event) {
  if (lv_event_get_target(event) == followed) followed = NULL;
}

static void forget_track(lv_event_t *event) {
  (void)event;
  track = NULL;
  thumb = NULL;
  if (followed) lv_obj_remove_event_cb(followed, forget_followed);
  followed = NULL;
  lv_timer_pause(watch);
}

static void set_thumb_y(void *object, int32_t y) {
  lv_obj_set_y(object, y);
}

static void set_track_opa(void *object, int32_t opa) {
  lv_obj_set_style_opa(object, (lv_opa_t)opa, 0);
}

static void hide_when_clear(lv_anim_t *anim) {
  lv_obj_add_flag(anim->var, LV_OBJ_FLAG_HIDDEN);
}

static int clamp(int value, int low, int high) {
  if (value < low) return low;
  return value > high ? high : value;
}
