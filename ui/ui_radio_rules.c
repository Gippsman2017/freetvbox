#include "ui_radio_rules.h"

#define MINUTE 60
#define NEVER -1

static const int move_seconds[UI_RADIO_MOVE_COUNT] = {MINUTE, 5 * MINUTE, 15 * MINUTE};
static const int dim_seconds[UI_RADIO_DIM_COUNT] = {2 * MINUTE, 5 * MINUTE, 10 * MINUTE, NEVER};
static const int black_seconds[UI_RADIO_BLACK_COUNT] = {
  UI_RADIO_AT_ONCE_SECONDS, 15 * MINUTE, 30 * MINUTE, 60 * MINUTE, NEVER,
};

static int checked(int value, int count, int fallback);
static int reached(int limit, int seconds);
static int centred(int outer, int inner);
static int at_most(int value, int limit);
static int overlaps(struct ui_radio_spot spot, struct ui_radio_frame frame,
  struct ui_radio_keep_out keep_out);

enum ui_radio_move ui_radio_move_checked(int value) {
  return (enum ui_radio_move)checked(value, UI_RADIO_MOVE_COUNT, UI_RADIO_MOVE_EVERY_MINUTE);
}

enum ui_radio_dim ui_radio_dim_checked(int value) {
  return (enum ui_radio_dim)checked(value, UI_RADIO_DIM_COUNT, UI_RADIO_DIM_2_MINUTES);
}

enum ui_radio_black ui_radio_black_checked(int value) {
  return (enum ui_radio_black)checked(value, UI_RADIO_BLACK_COUNT, UI_RADIO_BLACK_15_MINUTES);
}

int ui_radio_move_seconds(enum ui_radio_move move) {
  return move_seconds[ui_radio_move_checked((int)move)];
}

enum ui_radio_look ui_radio_look_after(struct ui_radio_timing timing, int idle_seconds) {
  if (reached(black_seconds[ui_radio_black_checked((int)timing.black)], idle_seconds)) {
    return UI_RADIO_LOOK_BLACK;
  }
  const int dims = reached(dim_seconds[ui_radio_dim_checked((int)timing.dim)], idle_seconds);
  return dims ? UI_RADIO_LOOK_DIMMED : UI_RADIO_LOOK_REST;
}

enum ui_radio_place ui_radio_place_at(struct ui_radio_timing timing, int seconds) {
  if (seconds < 0) seconds = 0;
  const int moves = seconds / ui_radio_move_seconds(timing.move);
  return (enum ui_radio_place)(moves % UI_RADIO_PLACE_COUNT);
}

struct ui_radio_spot ui_radio_spot_of(enum ui_radio_place place, struct ui_radio_frame frame) {
  const int middle_x = centred(frame.screen_width, frame.block_width);
  const int middle_y = at_most(centred(frame.screen_height, frame.block_height),
    frame.bottom_limit - frame.block_height);
  const int right_x = frame.screen_width - frame.side_inset - frame.block_width;
  const int bottom_y = frame.bottom_limit - frame.block_height;
  if (place == UI_RADIO_PLACE_TOP) return (struct ui_radio_spot){middle_x, frame.top_inset};
  if (place == UI_RADIO_PLACE_RIGHT) return (struct ui_radio_spot){right_x, middle_y};
  if (place == UI_RADIO_PLACE_BOTTOM) return (struct ui_radio_spot){middle_x, bottom_y};
  if (place == UI_RADIO_PLACE_LEFT) return (struct ui_radio_spot){frame.side_inset, middle_y};
  return (struct ui_radio_spot){middle_x, middle_y};
}

enum ui_radio_place ui_radio_place_clear_of(enum ui_radio_place wanted,
  struct ui_radio_frame frame, struct ui_radio_keep_out keep_out) {
  for (int step = 0; step < UI_RADIO_PLACE_COUNT; step++) {
    const enum ui_radio_place place = (enum ui_radio_place)((wanted + step) % UI_RADIO_PLACE_COUNT);
    if (!overlaps(ui_radio_spot_of(place, frame), frame, keep_out)) return place;
  }
  return wanted;
}

int ui_radio_listed(int channel_radio, int radio_list) {
  return (channel_radio != 0) == (radio_list != 0);
}

static int overlaps(struct ui_radio_spot spot, struct ui_radio_frame frame,
  struct ui_radio_keep_out keep_out) {
  if (keep_out.width <= 0 || keep_out.height <= 0) return 0;
  return spot.x < keep_out.x + keep_out.width && keep_out.x < spot.x + frame.block_width &&
    spot.y < keep_out.y + keep_out.height && keep_out.y < spot.y + frame.block_height;
}

static int checked(int value, int count, int fallback) {
  return value >= 0 && value < count ? value : fallback;
}

static int reached(int limit, int seconds) {
  return limit != NEVER && seconds >= limit;
}

static int centred(int outer, int inner) {
  return (outer - inner) / 2;
}

static int at_most(int value, int limit) {
  return value < limit ? value : limit;
}
