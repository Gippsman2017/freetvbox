#include <string.h>
#include "lvgl.h"
#include "ui_banner_motion.h"

#define MOVE_MS 200
#define DETAILS_MOVE_MS 280
#define FADE_MS 130
#define STEPS 1000

enum stage { STAGE_LEAVE, STAGE_MOVE, STAGE_ENTER, STAGE_REST };

static struct ui_banner_motion_handlers handlers;
static struct ui_banner_pose from;
static struct ui_banner_pose now;
static struct ui_banner_pose goal;
static enum stage stage = STAGE_REST;
static unsigned goals_taken;

static void begin(enum stage next);
static void run_stage(int duration);
static void step(void *unused, int32_t amount);
static void finish_stage(lv_anim_t *animation);
static int leaving(void);
static int entering(void);
static int moving(void);
static void place_unseen_hints(void);
static void move_step(int amount);
static void fade_step(int amount);
static int fades(int opa, int wanted);
static int between(int start, int end, int amount);

void ui_banner_motion_start(const struct ui_banner_motion_handlers *wanted) {
  handlers = *wanted;
}

void ui_banner_motion_to(const struct ui_banner_pose *wanted, int at_once) {
  if (!at_once && !memcmp(wanted, &goal, sizeof goal)) {
    handlers.apply(&now);
    return;
  }
  goal = *wanted;
  goals_taken++;
  ui_banner_motion_stop();
  if (at_once) now = goal;
  else begin(STAGE_LEAVE);
  handlers.apply(&now);
}

void ui_banner_motion_stop(void) {
  lv_anim_delete(&now, step);
  stage = STAGE_REST;
}

int ui_banner_motion_running(void) {
  return stage != STAGE_REST;
}

const struct ui_banner_pose *ui_banner_motion_now(void) {
  return &now;
}

const struct ui_banner_pose *ui_banner_motion_goal(void) {
  return &goal;
}

static void begin(enum stage next) {
  stage = next;
  from = now;
  if (stage == STAGE_LEAVE) {
    if (leaving()) run_stage(FADE_MS);
    else begin(STAGE_MOVE);
    return;
  }
  if (stage == STAGE_MOVE) {
    place_unseen_hints();
    from = now;
    if (moving()) run_stage(from.details == goal.details ? MOVE_MS : DETAILS_MOVE_MS);
    else begin(STAGE_ENTER);
    return;
  }
  if (stage == STAGE_ENTER && entering()) run_stage(FADE_MS);
  else stage = STAGE_REST;
}

static void run_stage(int duration) {
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, &now);
  lv_anim_set_values(&animation, 0, STEPS);
  lv_anim_set_duration(&animation, (uint32_t)duration);
  lv_anim_set_path_cb(&animation, stage == STAGE_MOVE ? lv_anim_path_ease_out : lv_anim_path_linear);
  lv_anim_set_exec_cb(&animation, step);
  lv_anim_set_completed_cb(&animation, finish_stage);
  lv_anim_set_early_apply(&animation, false);
  lv_anim_start(&animation);
}

static void step(void *unused, int32_t amount) {
  (void)unused;
  if (stage == STAGE_MOVE) move_step((int)amount);
  else fade_step((int)amount);
  handlers.apply(&now);
}

static void finish_stage(lv_anim_t *animation) {
  (void)animation;
  if (stage == STAGE_REST) return;
  const unsigned finished = goals_taken;
  const int moved = stage == STAGE_MOVE;
  if (moved) handlers.arrived();
  if (finished != goals_taken) return;
  begin(stage + 1);
}

static int leaving(void) {
  for (int i = 0; i < UI_BANNER_HINTS; i++) if (now.hint_opa[i] > goal.hint_opa[i]) return 1;
  return now.bar_opa > goal.bar_opa;
}

static int entering(void) {
  for (int i = 0; i < UI_BANNER_HINTS; i++) if (now.hint_opa[i] < goal.hint_opa[i]) return 1;
  return now.bar_opa < goal.bar_opa;
}

static int moving(void) {
  return now.height != goal.height || now.details != goal.details ||
    now.text_place != goal.text_place ||
    memcmp(now.hint_place, goal.hint_place, sizeof now.hint_place) != 0;
}

static void place_unseen_hints(void) {
  for (int i = 0; i < UI_BANNER_HINTS; i++) {
    if (!now.hint_opa[i]) now.hint_place[i] = goal.hint_place[i];
  }
}

static void move_step(int amount) {
  now.height = between(from.height, goal.height, amount);
  now.details = between(from.details, goal.details, amount);
  now.text_place = between(from.text_place, goal.text_place, amount);
  for (int i = 0; i < UI_BANNER_HINTS; i++) {
    now.hint_place[i] = between(from.hint_place[i], goal.hint_place[i], amount);
  }
}

static void fade_step(int amount) {
  for (int i = 0; i < UI_BANNER_HINTS; i++) {
    if (!fades(from.hint_opa[i], goal.hint_opa[i])) continue;
    now.hint_opa[i] = between(from.hint_opa[i], goal.hint_opa[i], amount);
  }
  if (fades(from.bar_opa, goal.bar_opa)) now.bar_opa = between(from.bar_opa, goal.bar_opa, amount);
}

static int fades(int opa, int wanted) {
  return stage == STAGE_LEAVE ? opa > wanted : opa < wanted;
}

static int between(int start, int end, int amount) {
  return start + (end - start) * amount / STEPS;
}
