#include <stdio.h>
#include "ui_internal.h"

#define BUILT_IN_QUIET_SECONDS (10 * 60)
#define FILE_QUIET_SECONDS (30 * 60)
#define WAIT_SECONDS (5 * 60)
#define CHECK_MS 250
#define SECOND_MS 1000
#define MINUTE_SECONDS 60
#define ANSWER_HELD_GAP_MS 300
#define TEST_TIMES_LAST_MS (10 * 60 * 1000)
#define NO_BREAK "\xc2\xa0"

static struct ui_still_there_times test_times;
static uint32_t test_times_set_at;
static ui_still_there_fn step_handler;
static int counting;
static uint32_t quiet_since;
static int asked;
static uint32_t checked_at;
static uint32_t waited_ms;
static int shown_left;
static enum ui_game_place shown_place;
static int answer_may_repeat;
static enum ui_key answer_key;
static uint32_t answered_at;

static int covered(void);
static void check(lv_timer_t *timer);
static void end_old_test_times(void);
static void count_quiet(void);
static void count_wait(void);
static void ask(void);
static void show_question(int seconds_left);
static const char *place_sentence(void);
static void answer(enum ui_key key);
static int repeats_answer(enum ui_key key, int repeated);
static void close_game(void);
static void report(enum ui_still_there_step step, int seconds);
static int quiet_seconds(void);
static int wait_seconds(void);

void ui_still_there_create(void) {
  lv_timer_create(check, CHECK_MS, NULL);
}

void ui_set_still_there_handler(ui_still_there_fn handler) {
  step_handler = handler;
}

void ui_still_there_set_test_times(const struct ui_still_there_times *times) {
  test_times = *times;
  test_times_set_at = lv_tick_get();
}

int ui_still_there_asking(void) {
  return asked;
}

int ui_still_there_take_key(enum ui_key key, int repeated) {
  if (repeats_answer(key, repeated)) return 1;
  if (!asked) {
    if (!repeated) quiet_since = lv_tick_get();
    return 0;
  }
  if (ui_notice_holds_keys()) return 0;
  const int consumed = !covered();
  if (!repeated) answer(key);
  return consumed;
}

void ui_still_there_note_use(void) {
  quiet_since = lv_tick_get();
  if (asked && !ui_notice_holds_keys()) answer(UI_KEY_NONE);
}

void ui_still_there_answer(void) {
  if (asked) answer(UI_KEY_NONE);
}

void ui_still_there_drop(void) {
  if (!asked) return;
  asked = 0;
  ui_hide_notice(UI_NOTICE_STILL_THERE);
  ui_game_show_pause_menu(1);
}

void ui_still_there_game_closed(void) {
  ui_still_there_drop();
  counting = 0;
  test_times = (struct ui_still_there_times){0};
}

int ui_still_there_on_top(void) {
  return asked && ui_notice_shown() == UI_NOTICE_STILL_THERE && !ui_page_over_notice();
}

static int covered(void) {
  const enum ui_notice_kind shown = ui_notice_shown();
  return (shown != UI_NOTICE_NONE && shown != UI_NOTICE_STILL_THERE) || ui_page_over_notice();
}

static void check(lv_timer_t *timer) {
  (void)timer;
  end_old_test_times();
  if (asked) count_wait();
  else count_quiet();
}

static void end_old_test_times(void) {
  if (lv_tick_elaps(test_times_set_at) < TEST_TIMES_LAST_MS) return;
  test_times = (struct ui_still_there_times){0};
}

static void count_quiet(void) {
  if (!ui_game_runs_alone()) {
    counting = 0;
    return;
  }
  if (!counting) quiet_since = lv_tick_get();
  counting = 1;
  if (lv_tick_elaps(quiet_since) >= (uint32_t)quiet_seconds() * SECOND_MS) ask();
}

static void count_wait(void) {
  const uint32_t passed_ms = lv_tick_elaps(checked_at);
  checked_at = lv_tick_get();
  if (ui_still_there_on_top()) waited_ms += passed_ms;
  const int left = wait_seconds() - (int)(waited_ms / SECOND_MS);
  if (!ui_notice_holds(UI_NOTICE_STILL_THERE)) {
    shown_left = 0;
    show_question(left);
  }
  if (!ui_still_there_on_top()) return;
  if (left <= 0) close_game();
  else show_question(left);
}

static void ask(void) {
  report(UI_STILL_THERE_SHOWN, (int)(lv_tick_elaps(quiet_since) / SECOND_MS));
  asked = 1;
  counting = 0;
  checked_at = lv_tick_get();
  waited_ms = 0;
  shown_left = 0;
  show_question(wait_seconds());
  ui_game_show_pause_menu(0);
}

static void show_question(int seconds_left) {
  const int in_minutes = seconds_left > MINUTE_SECONDS;
  const int left = in_minutes ? (seconds_left + MINUTE_SECONDS / 2) / MINUTE_SECONDS : seconds_left;
  const int shown = in_minutes ? left * MINUTE_SECONDS : left;
  if (shown == shown_left && ui_game_place() == shown_place) return;
  shown_left = shown;
  shown_place = ui_game_place();
  struct ui_notice notice = {.kind = UI_NOTICE_STILL_THERE, .stays = 1};
  snprintf(notice.title, sizeof notice.title, "Are you still there?");
  snprintf(notice.detail, sizeof notice.detail,
    "Press any button to keep playing.\nThis game closes in" NO_BREAK "%d" NO_BREAK "%s%s.%s",
    left, in_minutes ? "minute" : "second", left == 1 ? "" : "s",
    place_sentence());
  ui_show_notice(&notice);
}

static const char *place_sentence(void) {
  if (!ui_game_is_file()) return "";
  if (shown_place == UI_GAME_PLACE_SAVED) return "\nYour place is saved.";
  return shown_place == UI_GAME_PLACE_LOST ? "\n" UI_PLACE_LOST_TEXT "." : "\n" NO_BREAK;
}

static void answer(enum ui_key key) {
  report(UI_STILL_THERE_ANSWERED, (int)(waited_ms / SECOND_MS));
  answer_may_repeat = 1;
  answer_key = key;
  answered_at = lv_tick_get();
  ui_still_there_drop();
}

static int repeats_answer(enum ui_key key, int repeated) {
  if (!answer_may_repeat || ui_page_over_notice()) return 0;
  const int same = answer_key == UI_KEY_NONE || key == answer_key;
  answer_may_repeat = same && (repeated || lv_tick_elaps(answered_at) < ANSWER_HELD_GAP_MS);
  answer_key = key;
  if (repeated) answered_at = lv_tick_get();
  return answer_may_repeat;
}

static void close_game(void) {
  report(UI_STILL_THERE_CLOSED, (int)(waited_ms / SECOND_MS));
  ui_game_quit();
}

static void report(enum ui_still_there_step step, int seconds) {
  if (step_handler) step_handler(step, ui_game_log_name(), seconds);
}

static int quiet_seconds(void) {
  if (test_times.quiet_seconds > 0) return test_times.quiet_seconds;
  return ui_game_is_file() ? FILE_QUIET_SECONDS : BUILT_IN_QUIET_SECONDS;
}

static int wait_seconds(void) {
  return test_times.wait_seconds > 0 ? test_times.wait_seconds : WAIT_SECONDS;
}
