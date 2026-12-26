#include <stdio.h>
#include "ui_radio_rules.h"

#define MINUTE 60
#define AN_HOUR 3600

static const struct ui_radio_frame frame = {1280, 720, 560, 110, 96, 96, 624};
static const struct ui_radio_timing defaults = {
  UI_RADIO_MOVE_EVERY_MINUTE, UI_RADIO_DIM_2_MINUTES, UI_RADIO_BLACK_15_MINUTES,
};

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static enum ui_radio_look look(struct ui_radio_timing timing, int seconds) {
  return ui_radio_look_after(timing, seconds);
}

static void test_default_looks(void) {
  expect(look(defaults, 0) == UI_RADIO_LOOK_REST, "look: details start bright");
  expect(look(defaults, 2 * MINUTE - 1) == UI_RADIO_LOOK_REST,
    "look: details stay bright until the dim time");
  expect(look(defaults, 2 * MINUTE) == UI_RADIO_LOOK_DIMMED, "look: details dim after 2 minutes");
  expect(look(defaults, 15 * MINUTE - 1) == UI_RADIO_LOOK_DIMMED,
    "look: details stay dimmed until the black time");
  expect(look(defaults, 15 * MINUTE) == UI_RADIO_LOOK_BLACK, "look: black after 15 minutes");
  expect(look(defaults, 4 * AN_HOUR) == UI_RADIO_LOOK_BLACK, "look: black stays until a key");
}

static void test_chosen_looks(void) {
  const struct ui_radio_timing never = {UI_RADIO_MOVE_EVERY_MINUTE, UI_RADIO_DIM_NEVER,
    UI_RADIO_BLACK_NEVER};
  expect(look(never, 10 * AN_HOUR) == UI_RADIO_LOOK_REST, "look: Never keeps the details bright");
  const struct ui_radio_timing slow = {UI_RADIO_MOVE_EVERY_MINUTE, UI_RADIO_DIM_10_MINUTES,
    UI_RADIO_BLACK_60_MINUTES};
  expect(look(slow, 9 * MINUTE) == UI_RADIO_LOOK_REST, "look: 10 minutes waits to dim");
  expect(look(slow, 10 * MINUTE) == UI_RADIO_LOOK_DIMMED, "look: 10 minutes dims on time");
  expect(look(slow, 59 * MINUTE) == UI_RADIO_LOOK_DIMMED, "look: an hour waits to go black");
  expect(look(slow, AN_HOUR) == UI_RADIO_LOOK_BLACK, "look: an hour goes black on time");
  const struct ui_radio_timing at_once = {UI_RADIO_MOVE_EVERY_MINUTE, UI_RADIO_DIM_2_MINUTES,
    UI_RADIO_BLACK_AT_ONCE};
  expect(look(at_once, UI_RADIO_AT_ONCE_SECONDS - 1) == UI_RADIO_LOOK_REST,
    "look: black after 10 seconds shows the station first");
  expect(look(at_once, UI_RADIO_AT_ONCE_SECONDS) == UI_RADIO_LOOK_BLACK,
    "look: black after 10 seconds goes black");
  const struct ui_radio_timing black_first = {UI_RADIO_MOVE_EVERY_MINUTE,
    UI_RADIO_DIM_10_MINUTES, UI_RADIO_BLACK_15_MINUTES};
  expect(look(black_first, 15 * MINUTE) == UI_RADIO_LOOK_BLACK, "look: black wins over dim");
}

static void test_choices(void) {
  expect(ui_radio_move_checked(9) == UI_RADIO_MOVE_EVERY_MINUTE,
    "choice: an unknown move falls back to every minute");
  expect(ui_radio_dim_checked(-1) == UI_RADIO_DIM_2_MINUTES,
    "choice: an unknown dim falls back to 2 minutes");
  expect(ui_radio_black_checked(7) == UI_RADIO_BLACK_15_MINUTES,
    "choice: an unknown black falls back to 15 minutes");
  expect(ui_radio_move_seconds(UI_RADIO_MOVE_EVERY_15_MINUTES) == 15 * MINUTE,
    "choice: every 15 minutes is 900 seconds");
}

static void test_place_loop(void) {
  static const enum ui_radio_place order[] = {UI_RADIO_PLACE_CENTRE, UI_RADIO_PLACE_TOP,
    UI_RADIO_PLACE_BOTTOM, UI_RADIO_PLACE_LEFT, UI_RADIO_PLACE_RIGHT, UI_RADIO_PLACE_CENTRE};
  int in_order = 1;
  for (int step = 0; step < 6; step++) {
    in_order &= ui_radio_place_at(defaults, step * MINUTE) == order[step];
  }
  expect(in_order, "loop: centre, top, bottom, left, right, then centre again");
  expect(ui_radio_place_at(defaults, MINUTE - 1) == UI_RADIO_PLACE_CENTRE,
    "loop: holds a spot until the move time");
  const struct ui_radio_timing slow = {UI_RADIO_MOVE_EVERY_5_MINUTES, UI_RADIO_DIM_2_MINUTES,
    UI_RADIO_BLACK_15_MINUTES};
  expect(ui_radio_place_at(slow, 4 * MINUTE) == UI_RADIO_PLACE_CENTRE,
    "loop: every 5 minutes holds for 5 minutes");
  expect(ui_radio_place_at(slow, 5 * MINUTE) == UI_RADIO_PLACE_TOP,
    "loop: every 5 minutes moves on time");
}

static void test_spots(void) {
  const struct ui_radio_spot centre = ui_radio_spot_of(UI_RADIO_PLACE_CENTRE, frame);
  const struct ui_radio_spot top = ui_radio_spot_of(UI_RADIO_PLACE_TOP, frame);
  const struct ui_radio_spot bottom = ui_radio_spot_of(UI_RADIO_PLACE_BOTTOM, frame);
  const struct ui_radio_spot left = ui_radio_spot_of(UI_RADIO_PLACE_LEFT, frame);
  const struct ui_radio_spot right = ui_radio_spot_of(UI_RADIO_PLACE_RIGHT, frame);
  expect(centre.x == 360 && centre.y == 305, "spot: centre is dead centre");
  expect(top.x == centre.x && top.y == frame.top_inset, "spot: top is centred at the top inset");
  expect(bottom.x == centre.x && bottom.y + frame.block_height == frame.bottom_limit,
    "spot: bottom keeps the same inset as the sides");
  expect(top.y == frame.side_inset &&
    frame.screen_height - frame.bottom_limit == frame.side_inset,
    "spot: every edge spot keeps the same inset");
  expect(left.x == frame.side_inset && left.y == centre.y, "spot: left keeps the side inset");
  expect(right.x + frame.block_width == frame.screen_width - frame.side_inset &&
    right.y == centre.y, "spot: right keeps the side inset");
  struct ui_radio_frame tall = frame;
  tall.block_height = 600;
  const struct ui_radio_spot squeezed = ui_radio_spot_of(UI_RADIO_PLACE_CENTRE, tall);
  expect(squeezed.y + tall.block_height <= tall.bottom_limit,
    "spot: a tall block never passes the bottom inset");
}

static void test_clear_of_window(void) {
  const struct ui_radio_keep_out none = {0, 0, 0, 0};
  const struct ui_radio_keep_out top_right = {812, 36, 432, 264};
  const struct ui_radio_keep_out bottom_right = {812, 420, 432, 264};
  expect(ui_radio_place_clear_of(UI_RADIO_PLACE_TOP, frame, none) == UI_RADIO_PLACE_TOP,
    "window: with no window the wanted spot stays");
  expect(ui_radio_place_clear_of(UI_RADIO_PLACE_TOP, frame, top_right) == UI_RADIO_PLACE_BOTTOM,
    "window: a top-right window moves the top spot on to the bottom");
  expect(ui_radio_place_clear_of(UI_RADIO_PLACE_CENTRE, frame, top_right) ==
    UI_RADIO_PLACE_CENTRE, "window: the centre spot clears a top window");
  expect(ui_radio_place_clear_of(UI_RADIO_PLACE_BOTTOM, frame, bottom_right) ==
    UI_RADIO_PLACE_LEFT, "window: a bottom-right window moves the bottom spot on to the left");
  expect(ui_radio_place_clear_of(UI_RADIO_PLACE_RIGHT, frame, bottom_right) ==
    UI_RADIO_PLACE_RIGHT, "window: the right spot clears a bottom-right window");
}

static void test_listing(void) {
  expect(ui_radio_listed(1, 1), "list: a station shows in the Radio list");
  expect(!ui_radio_listed(1, 0), "list: a station stays out of the Live TV list");
  expect(ui_radio_listed(0, 0), "list: a TV channel shows in the Live TV list");
  expect(!ui_radio_listed(0, 1), "list: a TV channel stays out of the Radio list");
}

int main(void) {
  test_default_looks();
  test_chosen_looks();
  test_choices();
  test_place_loop();
  test_spots();
  test_clear_of_window();
  test_listing();
  if (failures) return 1;
  printf("radio rules: all passed\n");
  return 0;
}
