#include "ui_internal.h"

#define WELCOME_HINT_MS 5000
#define WELCOME_PILL_BOTTOM ui_px(40)
#define WELCOME_PILL_SIDE ui_px(48)
#define WELCOME_PILL_PAD_X ui_px(24)
#define WELCOME_PILL_PAD_Y ui_px(12)

static lv_obj_t *pill;
static lv_obj_t *hint_bar;
static lv_timer_t *hide_timer;

static void build_pill(void);
static void fill_hints(int paused);
static void hide_after_delay(lv_timer_t *timer);
static void cancel_timer(void);

void ui_welcome_show_hint(int paused) {
  if (!pill) build_pill();
  fill_hints(paused);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(pill);
  cancel_timer();
  if (paused) return;
  hide_timer = lv_timer_create(hide_after_delay, WELCOME_HINT_MS, NULL);
  lv_timer_set_repeat_count(hide_timer, 1);
}

void ui_welcome_hide_hint(void) {
  cancel_timer();
  if (pill) lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
}

int ui_welcome_hint_showing(void) {
  return pill && !lv_obj_has_flag(pill, LV_OBJ_FLAG_HIDDEN);
}

static void build_pill(void) {
  pill = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(pill);
  lv_obj_set_size(pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(pill, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_hor(pill, WELCOME_PILL_PAD_X, 0);
  lv_obj_set_style_pad_ver(pill, WELCOME_PILL_PAD_Y, 0);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
  hint_bar = ui_hint_bar(pill, LV_SIZE_CONTENT, 0);
  lv_obj_set_pos(hint_bar, 0, 0);
  lv_obj_align(pill, LV_ALIGN_BOTTOM_RIGHT, -WELCOME_PILL_SIDE, -WELCOME_PILL_BOTTOM);
  lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
}

static void fill_hints(int paused) {
  lv_obj_clean(hint_bar);
  if (paused) ui_glyph_hint(hint_bar, UI_GLYPH_PLAY, UI_GLYPH_PAUSE, "Play");
  ui_key_hint(hint_bar, "Back", "Skip");
  lv_obj_update_layout(pill);
  lv_obj_align(pill, LV_ALIGN_BOTTOM_RIGHT, -WELCOME_PILL_SIDE, -WELCOME_PILL_BOTTOM);
}

static void hide_after_delay(lv_timer_t *timer) {
  (void)timer;
  hide_timer = NULL;
  if (pill) lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
}

static void cancel_timer(void) {
  if (hide_timer) lv_timer_delete(hide_timer);
  hide_timer = NULL;
}
