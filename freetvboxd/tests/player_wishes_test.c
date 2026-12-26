#include <stdio.h>
#include "player_wishes.h"

static struct player_wishes wishes;
static int failures;

static void test_two_pauses(void);
static void test_skips_are_used_once(void);
static void test_a_move_ends_a_pause(void);
static void test_a_pause_comes_last(void);
static void test_play_is_kept_before_a_move(void);
static void test_speed_and_place_keep_their_order(void);
static void test_a_pause_ends_a_speed(void);
static void test_a_skip_moves_a_seek(void);
static void test_a_refused_wish_goes_back(void);
static void test_a_newer_wish_stays(void);
static void test_steps_wait_for_a_seek(void);
static void fresh(void);
static void expect(int condition, const char *what);

int main(void) {
  test_two_pauses();
  test_skips_are_used_once();
  test_a_move_ends_a_pause();
  test_a_pause_comes_last();
  test_play_is_kept_before_a_move();
  test_speed_and_place_keep_their_order();
  test_a_pause_ends_a_speed();
  test_a_skip_moves_a_seek();
  test_a_refused_wish_goes_back();
  test_a_newer_wish_stays();
  test_steps_wait_for_a_seek();
  if (failures) return 1;
  printf("player wishes: all passed\n");
  return 0;
}

static void test_two_pauses(void) {
  fresh();
  player_wishes_pause(&wishes, 1);
  expect(wishes.paused, "the first press shows at once");
  player_wishes_pause(&wishes, !wishes.paused);
  expect(player_wishes_take_pause(&wishes) && !wishes.paused, "Pause, Pause ends playing");
  expect(!player_wishes_wait(&wishes), "and nothing waits after it");
}

static void test_skips_are_used_once(void) {
  fresh();
  player_wishes_skip(&wishes, 30000);
  player_wishes_skip(&wishes, 30000);
  const struct player_moves first = player_wishes_take_moves(&wishes);
  expect(first.place == PLAYER_PLACE_BY && first.place_ms == 60000, "two skips add up");
  player_wishes_skip(&wishes, 30000);
  expect(player_wishes_take_moves(&wishes).place_ms == 30000, "a taken skip is gone");
  expect(player_wishes_take_moves(&wishes).place == PLAYER_PLACE_KEPT, "and comes once");
}

static void test_a_move_ends_a_pause(void) {
  fresh();
  player_wishes_pause(&wishes, 1);
  player_wishes_skip(&wishes, 30000);
  expect(!wishes.paused, "Pause, Right wants to play");
  player_wishes_take_moves(&wishes);
  expect(!player_wishes_take_pause(&wishes), "the old pause is gone");
  player_wishes_settle(&wishes, 1, 1);
  player_wishes_speed(&wishes, 2);
  expect(!wishes.paused && wishes.speed == 2, "a speed ends a pause that is real too");
}

static void test_a_pause_comes_last(void) {
  fresh();
  player_wishes_skip(&wishes, -10000);
  player_wishes_pause(&wishes, 1);
  expect(!player_wishes_take_pause(&wishes), "the pause waits for the skip");
  player_wishes_take_moves(&wishes);
  expect(player_wishes_take_pause(&wishes) && wishes.paused, "and comes after it");
}

static void test_play_is_kept_before_a_move(void) {
  fresh();
  player_wishes_settle(&wishes, 1, 1);
  player_wishes_pause(&wishes, 0);
  player_wishes_skip(&wishes, 30000);
  player_wishes_take_moves(&wishes);
  expect(player_wishes_take_pause(&wishes) && !wishes.paused,
    "Play stays when the skip is refused");
}

static void test_speed_and_place_keep_their_order(void) {
  fresh();
  player_wishes_speed(&wishes, 1);
  player_wishes_skip(&wishes, -3000);
  expect(!player_wishes_take_moves(&wishes).speed_after_place, "normal speed, then the skip");
  player_wishes_skip(&wishes, 30000);
  player_wishes_speed(&wishes, 8);
  const struct player_moves moves = player_wishes_take_moves(&wishes);
  expect(moves.speed_after_place && moves.speed == 8, "the skip, then the speed");
}

static void test_a_pause_ends_a_speed(void) {
  fresh();
  player_wishes_settle(&wishes, 0, 4);
  player_wishes_pause(&wishes, 1);
  const struct player_moves moves = player_wishes_take_moves(&wishes);
  expect(moves.speed_wanted && moves.speed == 1 && wishes.speed == 1, "normal speed comes first");
  expect(player_wishes_take_pause(&wishes) && wishes.paused, "then the pause");
}

static void test_a_skip_moves_a_seek(void) {
  fresh();
  player_wishes_skip(&wishes, 30000);
  player_wishes_seek(&wishes, 5000);
  player_wishes_skip(&wishes, 1000);
  struct player_moves moves = player_wishes_take_moves(&wishes);
  expect(moves.place == PLAYER_PLACE_TO && moves.place_ms == 6000, "a skip counts from the seek");
  player_wishes_seek(&wishes, 5000);
  player_wishes_skip(&wishes, -10000);
  moves = player_wishes_take_moves(&wishes);
  expect(moves.place == PLAYER_PLACE_TO && !moves.place_ms, "and stops at the start");
}

static void test_a_refused_wish_goes_back(void) {
  fresh();
  player_wishes_speed(&wishes, 2);
  player_wishes_take_moves(&wishes);
  player_wishes_settle(&wishes, 0, 1);
  expect(wishes.speed == 1, "a refused speed shows the real one");
  player_wishes_pause(&wishes, 1);
  player_wishes_take_pause(&wishes);
  player_wishes_settle(&wishes, 0, 1);
  expect(!wishes.paused, "a refused pause too");
}

static void test_a_newer_wish_stays(void) {
  fresh();
  player_wishes_pause(&wishes, 1);
  player_wishes_take_pause(&wishes);
  player_wishes_pause(&wishes, 0);
  player_wishes_settle(&wishes, 1, 1);
  expect(!wishes.paused, "a press during the work is not lost");
}

static void test_steps_wait_for_a_seek(void) {
  fresh();
  player_wishes_skip(&wishes, -10000);
  player_wishes_speed(&wishes, -2);
  struct player_moves step = player_wishes_take_step(&wishes, 0);
  expect(step.place_ms == -10000 && !step.speed_wanted, "the skip goes first and alone");
  expect(!player_wishes_step_ready(&wishes, 1), "the speed waits until the skip has arrived");
  step = player_wishes_take_step(&wishes, 0);
  expect(step.speed == -2 && step.place == PLAYER_PLACE_KEPT, "then it goes");
  player_wishes_settle(&wishes, 0, 1);
  player_wishes_skip(&wishes, -10000);
  player_wishes_pause(&wishes, 1);
  expect(player_wishes_take_step(&wishes, 1).place_ms == -10000, "a second skip does not wait");
  expect(!player_wishes_step_ready(&wishes, 1), "but the pause does");
}

static void fresh(void) {
  player_wishes_reset(&wishes);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
