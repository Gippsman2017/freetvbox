#include <math.h>
#include <stdio.h>
#include <time.h>
#include "ui_clock.h"
#include "ui_internal.h"
#include "ui_reset.h"

#define FRAME_MS 20
#define REST_AFTER_MS (30 * MINUTE_MS)
#define SUBSTEPS 2
#define IDLE_CHECK_MS 1000
#define MINUTE_MS 60000
#define DEFAULT_MINUTES 10
#define FADE_MS 300
#define CHIPS_PAUSE_MS 500
#define POP_START_MS (FADE_MS + CHIPS_PAUSE_MS)
#define POP_DONE_MS \
  (POP_START_MS + (BRAND_CHIP_COUNT - 1) * BRAND_CHIP_STAGGER_MS + BRAND_CHIP_POP_MS)
#define WIND_START_MS (POP_DONE_MS + 250)
#define WIND_MS 520
#define WIND_HOLD_MS 160
#define KNOCK_START_MS (WIND_START_MS + WIND_MS + WIND_HOLD_MS)
#define WIND_UNITS 62.0f
#define KNOCK_SPEED_UNITS 1300.0f
#define LAUNCH_SPEED_UNITS 900.0f
#define CRUISE_SPEED_UNITS 75.0f
#define SPEED_SETTLE_SECONDS 0.6f
#define MIN_DIAGONAL 0.34f
#define SPRING_STIFFNESS 800.0f
#define SPRING_DAMPING 11.0f
#define SQUASH_PER_SPEED_UNIT 0.007f
#define SQUASH_LIMIT 0.25f
#define CORNER_UNITS 6.0f
#define AIM_SETTLED_UNITS 0.05f
#define CORNER_GAP_FRAMES 25
#define CATCH_UP_FRAMES 5
#define NO_EDGE_FRAMES 1000
#define SCORE_FADE_MS 1500
#define SCORE_HOLD_MS 1000
#define PI_F 3.14159265f

enum phase { PHASE_POP, PHASE_KNOCK, PHASE_DRIFT };
enum score_phase { SCORE_HIDDEN, SCORE_RISING, SCORE_HOLDING, SCORE_FALLING };

struct chip {
  lv_obj_t *object;
  float x;
  float y;
  float vx;
  float vy;
  float previous_x;
  float previous_y;
  float squash;
  float squash_speed;
  uint32_t corner_frame;
  int32_t shown_radius;
};

struct goal_help {
  float aim_units;
  float aim_seconds;
  float perfect_units;
};

struct easing {
  float x1;
  float y1;
  float x2;
  float y2;
};

static const struct goal_help goal_helps[UI_CORNER_GOALS_COUNT] = {
  [UI_CORNER_GOALS_OFF] = {0, 0, 0},
  [UI_CORNER_GOALS_RARELY] = {0, 0, 3.5f},
  [UI_CORNER_GOALS_SOMETIMES] = {10, 2, 6},
  [UI_CORNER_GOALS_OFTEN] = {27, 3.5f, 6},
};
static const struct easing fade_curve = {0.4f, 0.0f, 0.2f, 1.0f};
static const struct easing wind_curve = {0.2f, 0.8f, 0.2f, 1.0f};

static int (*menu_allowed)(void);
static void (*menu_cover)(int covered);
static int enabled = 1;
static int minutes = DEFAULT_MINUTES;
static enum ui_corner_goals corner_goals = UI_CORNER_GOALS_SOMETIMES;
static int held;
static uint32_t idle_since;
static uint32_t seed;
static int seeded;
static lv_obj_t *overlay;
static lv_timer_t *frame_timer;
static struct chip chips[BRAND_CHIP_COUNT];
static struct ui_brand_chips shape;
static float scale;
static float row_x[BRAND_CHIP_COUNT];
static float row_y;
static uint32_t started_at;
static int64_t rest_at;
static uint32_t last_tick;
static uint32_t pending_ms;
static uint32_t frame_count;
static int sim_ms;
static enum phase phase;
static int menu_covered;
static int corner_bounces;
static int drift_collisions;
static int tv_off;
static int knocked;
static int scores[BRAND_CHIP_COUNT];
static int score_day = -1;
static int goal_chip = -1;
static int celebrating;
static uint32_t goal_ms;
static uint32_t goal_search_since;
static int goals;
static enum score_phase score_phase;
static float score_level;
static uint32_t score_hold_ms;
static uint32_t score_tick;

static void check_idle(lv_timer_t *timer);
static void build_chips(void);
static void advance(lv_timer_t *timer);
static int should_rest(void);
static void rest(void);
static void step(void);
static void place_row(void);
static void knock(void);
static void launch(void);
static void move_chips(float seconds);
static void settle_speed(struct chip *chip, float seconds);
static void bounce_off_edges(struct chip *chip);
static void note_edge(struct chip *chip, int horizontal);
static float edge_gap(float centre, float size, float screen);
static void aim_at_corner(struct chip *chip);
static void start_goal(void);
static void log_goal(void);
static int goals_on(void);
static void show_score(void);
static void advance_score(void);
static void hide_score(void);
static void celebrate(void);
static void finish_goal(void);
static void forget_old_scores(void);
static void collide(struct chip *a, struct chip *b);
static void swing_squash(struct chip *chip, float seconds);
static void kick_squash(struct chip *chip, float speed, int horizontal);
static void draw(void);
static int shown_ms(void);
static void fade_in(void);
static void draw_chip(struct chip *chip, struct ui_chip_pop pop, float between);
static float launch_angle(float low_degrees, float high_degrees);
static uint32_t next_random(void);
static float ease(const struct easing *curve, float progress);
static float clamp(float value, float low, float high);

void ui_screensaver_create(int (*allowed)(void), void (*cover_menu)(int covered)) {
  menu_allowed = allowed;
  menu_cover = cover_menu;
  idle_since = lv_tick_get();
  lv_timer_create(check_idle, IDLE_CHECK_MS, NULL);
}

void ui_set_screensaver(int is_enabled, int start_after_minutes) {
  enabled = is_enabled != 0;
  minutes = start_after_minutes > 0 ? start_after_minutes : DEFAULT_MINUTES;
  idle_since = lv_tick_get();
  if (!enabled) ui_screensaver_stop();
}

void ui_set_screensaver_held(int is_held) {
  held = is_held != 0;
  idle_since = lv_tick_get();
  if (held) ui_screensaver_stop();
}

void ui_set_corner_goals(enum ui_corner_goals choice) {
  const int known = choice >= UI_CORNER_GOALS_OFF && choice < UI_CORNER_GOALS_COUNT;
  corner_goals = known ? choice : UI_CORNER_GOALS_SOMETIMES;
}

enum ui_corner_goals ui_screensaver_corner_goals(void) {
  return corner_goals;
}

int ui_screensaver_count_goals(uint32_t chosen, int seconds) {
  ui_screensaver_seed(chosen);
  ui_screensaver_start();
  lv_timer_pause(frame_timer);
  int counted = 0;
  for (int frame = 0; frame < seconds * (1000 / FRAME_MS); frame++) {
    step();
    if (goal_chip < 0) continue;
    counted++;
    goal_chip = -1;
  }
  ui_screensaver_stop();
  return counted;
}

int ui_screensaver_take_key(enum ui_key key) {
  idle_since = lv_tick_get();
  if (!overlay) return 0;
  if (key == UI_KEY_INFO && frame_timer && !celebrating) {
    show_score();
    return 1;
  }
  ui_screensaver_stop();
  return 1;
}

int ui_screensaver_enabled(void) {
  return enabled;
}

int ui_screensaver_minutes(void) {
  return minutes;
}

int ui_screensaver_showing(void) {
  return overlay != NULL;
}

int ui_screensaver_corner_bounces(void) {
  return corner_bounces;
}

int ui_screensaver_drift_collisions(void) {
  return drift_collisions;
}

int ui_screensaver_goals(void) {
  return goals;
}

int ui_screensaver_celebrating(void) {
  return celebrating;
}

int ui_screensaver_score_showing(void) {
  return score_phase != SCORE_HIDDEN;
}

void ui_screensaver_clear_scores(void) {
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) scores[i] = 0;
}

void ui_screensaver_seed(uint32_t chosen) {
  seed = chosen;
  seeded = 1;
}

void ui_screensaver_start(void) {
  if (overlay) return;
  ui_reset_forget();
  if (!seeded) seed = lv_tick_get() * 2654435761u + 1;
  seeded = 0;
  overlay = lv_obj_create(lv_layer_sys());
  lv_obj_remove_style_all(overlay);
  lv_obj_set_size(overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(overlay, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_TRANSP, 0);
  lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
  build_chips();
  started_at = lv_tick_get();
  rest_at = ui_clock_ms() + REST_AFTER_MS;
  last_tick = started_at;
  goal_search_since = started_at;
  pending_ms = 0;
  frame_count = 0;
  sim_ms = 0;
  phase = PHASE_POP;
  knocked = 0;
  corner_bounces = 0;
  drift_collisions = 0;
  goals = 0;
  goal_chip = -1;
  celebrating = 0;
  score_phase = SCORE_HIDDEN;
  forget_old_scores();
  menu_covered = 0;
  tv_off = 0;
  frame_timer = lv_timer_create(advance, FRAME_MS, NULL);
  draw();
}

void ui_screensaver_stop(void) {
  idle_since = lv_tick_get();
  if (!overlay) return;
  if (frame_timer) lv_timer_delete(frame_timer);
  frame_timer = NULL;
  if (menu_covered && menu_cover) menu_cover(0);
  menu_covered = 0;
  hide_score();
  lv_obj_delete(overlay);
  overlay = NULL;
  if (celebrating) ui_goal_forget();
  celebrating = 0;
}

static void check_idle(lv_timer_t *timer) {
  (void)timer;
  const int allowed = menu_allowed && menu_allowed();
  if (overlay) {
    if (!allowed || held) ui_screensaver_stop();
    return;
  }
  const uint32_t now = lv_tick_get();
  if (!enabled || held || !allowed) {
    idle_since = now;
    return;
  }
  if (lv_tick_diff(now, idle_since) >= (uint32_t)minutes * MINUTE_MS) ui_screensaver_start();
}

static void build_chips(void) {
  shape = ui_intro_chips();
  scale = ui_px(1000) / 1000.0f;
  const float row_width = BRAND_CHIP_COUNT * shape.width + (BRAND_CHIP_COUNT - 1) * shape.gap;
  const float left = (SCREEN_WIDTH - row_width) / 2 + shape.width / 2;
  row_y = SCREEN_HEIGHT / 2.0f;
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    struct chip *chip = &chips[i];
    *chip = (struct chip){0};
    row_x[i] = left + i * (shape.width + shape.gap);
    chip->x = row_x[i];
    chip->y = row_y;
    chip->previous_x = chip->x;
    chip->previous_y = chip->y;
    chip->corner_frame = -NO_EDGE_FRAMES;
    chip->shown_radius = -1;
    chip->object = lv_obj_create(overlay);
    lv_obj_remove_style_all(chip->object);
    lv_obj_set_style_bg_color(chip->object, lv_color_hex(ui_brand_chip_colours[i]), 0);
    lv_obj_set_style_bg_opa(chip->object, LV_OPA_COVER, 0);
    lv_obj_add_flag(chip->object, LV_OBJ_FLAG_HIDDEN);
  }
}

void ui_screensaver_set_tv_off(int is_off) {
  tv_off = is_off != 0;
}

int ui_screensaver_resting(void) {
  return overlay && !frame_timer;
}

static void advance(lv_timer_t *timer) {
  (void)timer;
  if (should_rest()) {
    rest();
    return;
  }
  if (celebrating) {
    celebrate();
    return;
  }
  advance_score();
  pending_ms += lv_tick_elaps(last_tick);
  last_tick = lv_tick_get();
  for (int steps = 0; pending_ms >= FRAME_MS && steps < CATCH_UP_FRAMES; steps++) {
    pending_ms -= FRAME_MS;
    step();
    if (goal_chip >= 0) {
      start_goal();
      return;
    }
  }
  if (pending_ms >= FRAME_MS) pending_ms = 0;
  draw();
}

static void step(void) {
  frame_count++;
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    chips[i].previous_x = chips[i].x;
    chips[i].previous_y = chips[i].y;
  }
  if (phase != PHASE_DRIFT) sim_ms += FRAME_MS;
  if (phase == PHASE_POP && sim_ms >= KNOCK_START_MS) knock();
  if (phase == PHASE_POP) {
    place_row();
    return;
  }
  const float seconds = FRAME_MS / 1000.0f / SUBSTEPS;
  for (int i = 0; i < SUBSTEPS; i++) move_chips(seconds);
}

static void place_row(void) {
  const float wind = sim_ms < WIND_START_MS
    ? 0 : ease(&wind_curve, fminf(1.0f, (float)(sim_ms - WIND_START_MS) / WIND_MS));
  chips[0].x = row_x[0] - WIND_UNITS * scale * wind;
  chips[BRAND_CHIP_COUNT - 1].x = row_x[BRAND_CHIP_COUNT - 1] + WIND_UNITS * scale * wind;
}

static void knock(void) {
  phase = PHASE_KNOCK;
  place_row();
  chips[0].vx = KNOCK_SPEED_UNITS * scale;
  chips[BRAND_CHIP_COUNT - 1].vx = -KNOCK_SPEED_UNITS * scale;
}

static void launch(void) {
  phase = PHASE_DRIFT;
  const float speed = LAUNCH_SPEED_UNITS * scale;
  const float up = next_random() & 1 ? -1.0f : 1.0f;
  const float middle_x = next_random() & 1 ? -1.0f : 1.0f;
  const float angles[BRAND_CHIP_COUNT] = {
    launch_angle(25, 55), launch_angle(58, 72), launch_angle(25, 55),
  };
  const float x_signs[BRAND_CHIP_COUNT] = {-1, middle_x, 1};
  const float y_signs[BRAND_CHIP_COUNT] = {up, middle_x * up, -up};
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    chips[i].vx = x_signs[i] * speed * cosf(angles[i]);
    chips[i].vy = y_signs[i] * speed * sinf(angles[i]);
  }
}

static void move_chips(float seconds) {
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    struct chip *chip = &chips[i];
    if (phase == PHASE_DRIFT) aim_at_corner(chip);
    chip->x += chip->vx * seconds;
    chip->y += chip->vy * seconds;
    if (phase == PHASE_DRIFT) settle_speed(chip, seconds);
    bounce_off_edges(chip);
    swing_squash(chip, seconds);
  }
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    for (int j = i + 1; j < BRAND_CHIP_COUNT; j++) collide(&chips[i], &chips[j]);
  }
  if (phase == PHASE_KNOCK && knocked) launch();
}

static void settle_speed(struct chip *chip, float seconds) {
  const float cruise = CRUISE_SPEED_UNITS * scale;
  const float speed = sqrtf(chip->vx * chip->vx + chip->vy * chip->vy);
  if (speed <= 0) {
    chip->vx = cruise * 0.7f;
    chip->vy = cruise * 0.7f;
    return;
  }
  const float settled = cruise + (speed - cruise) * expf(-seconds / SPEED_SETTLE_SECONDS);
  float dx = chip->vx / speed;
  float dy = chip->vy / speed;
  if (fabsf(dx) < MIN_DIAGONAL) dx = dx < 0 ? -MIN_DIAGONAL : MIN_DIAGONAL;
  if (fabsf(dy) < MIN_DIAGONAL) dy = dy < 0 ? -MIN_DIAGONAL : MIN_DIAGONAL;
  const float length = sqrtf(dx * dx + dy * dy);
  chip->vx = dx / length * settled;
  chip->vy = dy / length * settled;
}

static void bounce_off_edges(struct chip *chip) {
  const float half_width = shape.width / 2;
  const float half_height = shape.height / 2;
  if ((chip->x < half_width && chip->vx < 0) ||
    (chip->x > SCREEN_WIDTH - half_width && chip->vx > 0)) {
    kick_squash(chip, fabsf(chip->vx), 1);
    chip->vx = -chip->vx;
    note_edge(chip, 1);
  }
  if ((chip->y < half_height && chip->vy < 0) ||
    (chip->y > SCREEN_HEIGHT - half_height && chip->vy > 0)) {
    kick_squash(chip, fabsf(chip->vy), 0);
    chip->vy = -chip->vy;
    note_edge(chip, 0);
  }
  chip->x = clamp(chip->x, half_width, SCREEN_WIDTH - half_width);
  chip->y = clamp(chip->y, half_height, SCREEN_HEIGHT - half_height);
}

static void note_edge(struct chip *chip, int horizontal) {
  const float gap = horizontal ? edge_gap(chip->y, shape.height, SCREEN_HEIGHT)
    : edge_gap(chip->x, shape.width, SCREEN_WIDTH);
  const float perfect = goals_on() ? goal_helps[corner_goals].perfect_units : CORNER_UNITS;
  if (gap > perfect * scale || frame_count - chip->corner_frame < CORNER_GAP_FRAMES) return;
  chip->corner_frame = frame_count;
  corner_bounces++;
  if (phase == PHASE_DRIFT && goal_chip < 0 && goals_on()) goal_chip = (int)(chip - chips);
}

static int goals_on(void) {
  return corner_goals != UI_CORNER_GOALS_OFF;
}

static float edge_gap(float centre, float size, float screen) {
  return fminf(centre - size / 2, screen - size / 2 - centre);
}

static void aim_at_corner(struct chip *chip) {
  if (!goals_on() || fabsf(chip->vx) < 1 || fabsf(chip->vy) < 1) return;
  const float to_x = (chip->vx > 0 ? SCREEN_WIDTH - shape.width / 2 : shape.width / 2) - chip->x;
  const float to_y = (chip->vy > 0 ? SCREEN_HEIGHT - shape.height / 2 : shape.height / 2) - chip->y;
  const float time_x = to_x / chip->vx;
  const float time_y = to_y / chip->vy;
  const struct goal_help *help = &goal_helps[corner_goals];
  if (time_x > help->aim_seconds || time_y > help->aim_seconds) return;
  const float miss = time_x < time_y
    ? (time_y - time_x) * fabsf(chip->vy) : (time_x - time_y) * fabsf(chip->vx);
  if (miss > help->aim_units * scale || miss < AIM_SETTLED_UNITS * scale) return;
  const float speed = sqrtf(chip->vx * chip->vx + chip->vy * chip->vy);
  const float distance = sqrtf(to_x * to_x + to_y * to_y);
  if (distance <= 0) return;
  chip->vx = to_x / distance * speed;
  chip->vy = to_y / distance * speed;
}

static void show_score(void) {
  score_tick = lv_tick_get();
  if (score_phase == SCORE_HIDDEN) {
    ui_score_build(overlay, scores);
    score_level = 0;
    score_phase = SCORE_RISING;
  }
  if (score_phase == SCORE_HOLDING) score_hold_ms = 0;
  if (score_phase == SCORE_FALLING) score_phase = SCORE_RISING;
  ui_score_set_opacity(score_level);
}

static void advance_score(void) {
  if (score_phase == SCORE_HIDDEN) return;
  const uint32_t elapsed = lv_tick_elaps(score_tick);
  score_tick = lv_tick_get();
  const float fade_step = (float)elapsed / SCORE_FADE_MS;
  if (score_phase == SCORE_RISING) {
    score_level = clamp(score_level + fade_step, 0, 1);
    if (score_level >= 1) {
      score_phase = SCORE_HOLDING;
      score_hold_ms = 0;
    }
  } else if (score_phase == SCORE_HOLDING) {
    score_hold_ms += elapsed;
    if (score_hold_ms >= SCORE_HOLD_MS) score_phase = SCORE_FALLING;
  } else {
    score_level = clamp(score_level - fade_step, 0, 1);
    if (score_level <= 0) {
      hide_score();
      return;
    }
  }
  ui_score_set_opacity(score_level);
}

static void hide_score(void) {
  ui_score_remove();
  score_phase = SCORE_HIDDEN;
  score_level = 0;
}

static void start_goal(void) {
  log_goal();
  hide_score();
  scores[goal_chip]++;
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    chips[i].previous_x = chips[i].x;
    chips[i].previous_y = chips[i].y;
  }
  pending_ms = 0;
  draw();
  const struct chip *chip = &chips[goal_chip];
  const int corner = (chip->x > SCREEN_WIDTH / 2.0f) | (chip->y > SCREEN_HEIGHT / 2.0f) << 1;
  ui_goal_begin(overlay, goal_chip, corner, scores);
  celebrating = 1;
  goals++;
  goal_ms = 0;
  last_tick = lv_tick_get();
  ui_goal_draw(0);
}

static void log_goal(void) {
  printf("FREETVBOXD SCREENSAVER GOAL CHIP=%d AFTER_SECONDS=%u\n", goal_chip,
    (unsigned)(lv_tick_elaps(goal_search_since) / 1000));
}

static void celebrate(void) {
  goal_ms += lv_tick_elaps(last_tick);
  last_tick = lv_tick_get();
  if (ui_goal_draw((int)goal_ms)) return;
  finish_goal();
}

static void finish_goal(void) {
  ui_goal_end();
  celebrating = 0;
  goal_chip = -1;
  pending_ms = 0;
  last_tick = lv_tick_get();
  goal_search_since = last_tick;
}

static void forget_old_scores(void) {
  const time_t now = time(NULL);
  struct tm local;
  localtime_r(&now, &local);
  const int today = local.tm_year * 400 + local.tm_yday;
  if (today == score_day) return;
  score_day = today;
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) scores[i] = 0;
}

static void collide(struct chip *a, struct chip *b) {
  const float dx = b->x - a->x;
  const float dy = b->y - a->y;
  const float overlap_x = shape.width - fabsf(dx);
  const float overlap_y = shape.height - fabsf(dy);
  if (overlap_x <= 0 || overlap_y <= 0) return;
  const int horizontal = overlap_x / shape.width < overlap_y / shape.height;
  const float normal = horizontal ? (dx < 0 ? -1.0f : 1.0f) : (dy < 0 ? -1.0f : 1.0f);
  float *a_speed = horizontal ? &a->vx : &a->vy;
  float *b_speed = horizontal ? &b->vx : &b->vy;
  const float closing = (*a_speed - *b_speed) * normal;
  const float push = (horizontal ? overlap_x : overlap_y) / 2 * normal;
  if (horizontal) {
    a->x -= push;
    b->x += push;
  } else {
    a->y -= push;
    b->y += push;
  }
  if (closing <= 0) return;
  kick_squash(a, closing, horizontal);
  kick_squash(b, closing, horizontal);
  if (phase == PHASE_KNOCK) {
    knocked = 1;
    return;
  }
  drift_collisions++;
  const float swapped = *a_speed;
  *a_speed = *b_speed;
  *b_speed = swapped;
}

static void swing_squash(struct chip *chip, float seconds) {
  const float pull = -SPRING_STIFFNESS * chip->squash - SPRING_DAMPING * chip->squash_speed;
  chip->squash_speed += pull * seconds;
  chip->squash = clamp(chip->squash + chip->squash_speed * seconds, -SQUASH_LIMIT, SQUASH_LIMIT);
}

static void kick_squash(struct chip *chip, float speed, int horizontal) {
  const float kick = speed / scale * SQUASH_PER_SPEED_UNIT;
  chip->squash_speed += horizontal ? -kick : kick;
}

static void draw(void) {
  if (!menu_covered) fade_in();
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    const int local_ms = shown_ms() - POP_START_MS - i * BRAND_CHIP_STAGGER_MS;
    draw_chip(&chips[i], ui_intro_chip_pop(local_ms), (float)pending_ms / FRAME_MS);
  }
}

static int shown_ms(void) {
  return phase == PHASE_DRIFT ? sim_ms : sim_ms + (int)pending_ms;
}

static void fade_in(void) {
  const float fade = ease(&fade_curve, (float)lv_tick_elaps(started_at) / FADE_MS);
  lv_obj_set_style_bg_opa(overlay, (lv_opa_t)(255 * fade), 0);
  if (fade < 1 || !menu_cover) return;
  menu_cover(1);
  menu_covered = 1;
}

static void draw_chip(struct chip *chip, struct ui_chip_pop pop, float between) {
  if (pop.scale_x <= 0 || pop.scale_y <= 0) {
    lv_obj_add_flag(chip->object, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(chip->object, LV_OBJ_FLAG_HIDDEN);
  const float scale_x = pop.scale_x * (1 + chip->squash);
  const float scale_y = pop.scale_y * (1 - chip->squash);
  const float width = shape.width * scale_x;
  const float height = shape.height * scale_y;
  const int32_t radius = (int32_t)(shape.radius * (scale_x < scale_y ? scale_x : scale_y) + 0.5f);
  lv_obj_set_size(chip->object, (int32_t)(width + 0.5f), (int32_t)(height + 0.5f));
  const float x = chip->previous_x + (chip->x - chip->previous_x) * between;
  const float y = chip->previous_y + (chip->y - chip->previous_y) * between;
  lv_obj_set_pos(chip->object, (int32_t)lroundf(x - width / 2),
    (int32_t)lroundf(y - pop.lift - height / 2));
  if (radius == chip->shown_radius) return;
  chip->shown_radius = radius;
  lv_obj_set_style_radius(chip->object, radius, 0);
}

static float launch_angle(float low_degrees, float high_degrees) {
  const float amount = (next_random() % 1000) / 999.0f;
  return (low_degrees + (high_degrees - low_degrees) * amount) * PI_F / 180;
}

static uint32_t next_random(void) {
  seed = seed * 1664525u + 1013904223u;
  return seed >> 8;
}

static float ease(const struct easing *curve, float progress) {
  const int32_t x = (int32_t)(clamp(progress, 0, 1) * LV_BEZIER_VAL_MAX);
  const int32_t eased = lv_cubic_bezier(x, LV_BEZIER_VAL_FLOAT(curve->x1),
    LV_BEZIER_VAL_FLOAT(curve->y1), LV_BEZIER_VAL_FLOAT(curve->x2), LV_BEZIER_VAL_FLOAT(curve->y2));
  return (float)eased / LV_BEZIER_VAL_MAX;
}

static float clamp(float value, float low, float high) {
  return value < low ? low : value > high ? high : value;
}

static int should_rest(void) {
  if (!menu_covered) return 0;
  return tv_off || ui_clock_ms() >= rest_at;
}

static void rest(void) {
  lv_timer_delete(frame_timer);
  frame_timer = NULL;
  if (celebrating) finish_goal();
  hide_score();
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) lv_obj_add_flag(chips[i].object, LV_OBJ_FLAG_HIDDEN);
}
