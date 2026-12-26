#include <math.h>
#include "ui_internal.h"

#define STEP_MS 20
#define BOB_REST_MS 300
#define BOB_LIFT_MS (BRAND_CHIP_POP_MS - BRAND_CHIP_GROW_MS)
#define BOB_PERIOD_MS (BOB_REST_MS + BOB_LIFT_MS)
#define ROW_LAG_MS ((BRAND_CHIP_COUNT - 1) * BRAND_CHIP_STAGGER_MS)
#define POP_IN_DONE_MS (ROW_LAG_MS + BRAND_CHIP_POP_MS)
#define POP_OUT_MS (ROW_LAG_MS + BRAND_CHIP_GROW_MS)

static lv_obj_t *cover;
static lv_obj_t *chips[BRAND_CHIP_COUNT];
static lv_timer_t *step_timer;
static struct ui_brand_chips shape;
static int (*load_done)(void);
static void (*cover_ended)(void);
static uint32_t started_at;
static int pop_out_at_ms;

static void step(lv_timer_t *timer);
static int row_at_rest(int elapsed_ms);
static struct ui_chip_pop chip_pose(int chip, int elapsed_ms);
static struct ui_chip_pop bob_pose(int local_ms);
static struct ui_chip_pop pop_out_pose(int chip, int elapsed_ms);
static void draw_chip(int chip, struct ui_chip_pop pose);

void ui_game_load_show(int (*done)(void), void (*ended)(void)) {
  ui_game_load_drop();
  load_done = done;
  cover_ended = ended;
  shape = ui_intro_chips();
  cover = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(cover);
  lv_obj_set_size(cover, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(cover, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
  lv_obj_remove_flag(cover, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    chips[i] = lv_obj_create(cover);
    lv_obj_remove_style_all(chips[i]);
    lv_obj_set_style_bg_color(chips[i], lv_color_hex(ui_brand_chip_colours[i]), 0);
    lv_obj_set_style_bg_opa(chips[i], LV_OPA_COVER, 0);
    draw_chip(i, ui_intro_chip_pop(0));
  }
  started_at = lv_tick_get();
  pop_out_at_ms = -1;
  step_timer = lv_timer_create(step, STEP_MS, NULL);
}

void ui_game_load_drop(void) {
  if (step_timer) lv_timer_delete(step_timer);
  step_timer = NULL;
  if (cover) lv_obj_delete(cover);
  cover = NULL;
  load_done = NULL;
  cover_ended = NULL;
}

int ui_game_load_showing(void) {
  return cover != NULL;
}

int ui_game_load_chips_shown(void) {
  if (!cover) return 0;
  int shown = 0;
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    shown += !lv_obj_has_flag(chips[i], LV_OBJ_FLAG_HIDDEN);
  }
  return shown;
}

static void step(lv_timer_t *timer) {
  (void)timer;
  const int elapsed_ms = (int)lv_tick_elaps(started_at);
  const int popping_out = pop_out_at_ms >= 0;
  if (!popping_out && row_at_rest(elapsed_ms) && load_done && load_done()) {
    pop_out_at_ms = elapsed_ms;
  }
  if (pop_out_at_ms >= 0 && elapsed_ms - pop_out_at_ms >= POP_OUT_MS) {
    void (*ended)(void) = cover_ended;
    ui_game_load_drop();
    if (ended) ended();
    return;
  }
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    draw_chip(i, pop_out_at_ms >= 0 ? pop_out_pose(i, elapsed_ms) : chip_pose(i, elapsed_ms));
  }
}

static int row_at_rest(int elapsed_ms) {
  if (elapsed_ms < POP_IN_DONE_MS) return 0;
  const int first_cycle_ms = (elapsed_ms - BRAND_CHIP_POP_MS) % BOB_PERIOD_MS;
  return first_cycle_ms >= ROW_LAG_MS && first_cycle_ms < BOB_REST_MS;
}

static struct ui_chip_pop chip_pose(int chip, int elapsed_ms) {
  const int local_ms = elapsed_ms - chip * BRAND_CHIP_STAGGER_MS;
  if (local_ms < BRAND_CHIP_POP_MS) return ui_intro_chip_pop(local_ms);
  return bob_pose((local_ms - BRAND_CHIP_POP_MS) % BOB_PERIOD_MS);
}

static struct ui_chip_pop bob_pose(int cycle_ms) {
  if (cycle_ms < BOB_REST_MS) return ui_intro_chip_pop(BRAND_CHIP_POP_MS);
  return ui_intro_chip_pop(BRAND_CHIP_GROW_MS + cycle_ms - BOB_REST_MS);
}

static struct ui_chip_pop pop_out_pose(int chip, int elapsed_ms) {
  const int local_ms = elapsed_ms - pop_out_at_ms - chip * BRAND_CHIP_STAGGER_MS;
  if (local_ms <= 0) return ui_intro_chip_pop(BRAND_CHIP_POP_MS);
  return ui_intro_chip_pop(BRAND_CHIP_GROW_MS - local_ms);
}

static void draw_chip(int chip, struct ui_chip_pop pose) {
  lv_obj_t *object = chips[chip];
  if (pose.scale_x <= 0 || pose.scale_y <= 0) {
    lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  const float width = shape.width * pose.scale_x;
  const float height = shape.height * pose.scale_y;
  const float smaller_scale = pose.scale_x < pose.scale_y ? pose.scale_x : pose.scale_y;
  const float row_width = BRAND_CHIP_COUNT * shape.width + (BRAND_CHIP_COUNT - 1) * shape.gap;
  const float centre_x = (SCREEN_WIDTH - row_width) / 2 + shape.width / 2 +
    chip * (shape.width + shape.gap);
  const float centre_y = SCREEN_HEIGHT / 2.0f - pose.lift;
  lv_obj_set_size(object, (int32_t)lroundf(width), (int32_t)lroundf(height));
  lv_obj_set_pos(object, (int32_t)lroundf(centre_x - width / 2),
    (int32_t)lroundf(centre_y - height / 2));
  lv_obj_set_style_radius(object, (int32_t)lroundf(shape.radius * smaller_scale), 0);
}
