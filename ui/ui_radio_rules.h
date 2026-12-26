#ifndef FREETVBOX_UI_RADIO_RULES_H
#define FREETVBOX_UI_RADIO_RULES_H

#define UI_RADIO_AT_ONCE_SECONDS 10

enum ui_radio_move {
  UI_RADIO_MOVE_EVERY_MINUTE, UI_RADIO_MOVE_EVERY_5_MINUTES, UI_RADIO_MOVE_EVERY_15_MINUTES,
  UI_RADIO_MOVE_COUNT
};

enum ui_radio_dim {
  UI_RADIO_DIM_2_MINUTES, UI_RADIO_DIM_5_MINUTES, UI_RADIO_DIM_10_MINUTES, UI_RADIO_DIM_NEVER,
  UI_RADIO_DIM_COUNT
};

enum ui_radio_black {
  UI_RADIO_BLACK_AT_ONCE, UI_RADIO_BLACK_15_MINUTES, UI_RADIO_BLACK_30_MINUTES,
  UI_RADIO_BLACK_60_MINUTES, UI_RADIO_BLACK_NEVER, UI_RADIO_BLACK_COUNT
};

enum ui_radio_look { UI_RADIO_LOOK_REST, UI_RADIO_LOOK_DIMMED, UI_RADIO_LOOK_BLACK };

enum ui_radio_place {
  UI_RADIO_PLACE_CENTRE, UI_RADIO_PLACE_TOP, UI_RADIO_PLACE_BOTTOM, UI_RADIO_PLACE_LEFT,
  UI_RADIO_PLACE_RIGHT, UI_RADIO_PLACE_COUNT
};

struct ui_radio_timing {
  enum ui_radio_move move;
  enum ui_radio_dim dim;
  enum ui_radio_black black;
};

struct ui_radio_frame {
  int screen_width;
  int screen_height;
  int block_width;
  int block_height;
  int side_inset;
  int top_inset;
  int bottom_limit;
};

struct ui_radio_spot {
  int x;
  int y;
};

struct ui_radio_keep_out {
  int x;
  int y;
  int width;
  int height;
};

enum ui_radio_move ui_radio_move_checked(int value);
enum ui_radio_dim ui_radio_dim_checked(int value);
enum ui_radio_black ui_radio_black_checked(int value);
int ui_radio_move_seconds(enum ui_radio_move move);
enum ui_radio_look ui_radio_look_after(struct ui_radio_timing timing, int idle_seconds);
enum ui_radio_place ui_radio_place_at(struct ui_radio_timing timing, int seconds);
struct ui_radio_spot ui_radio_spot_of(enum ui_radio_place place, struct ui_radio_frame frame);
enum ui_radio_place ui_radio_place_clear_of(enum ui_radio_place wanted,
  struct ui_radio_frame frame, struct ui_radio_keep_out keep_out);
int ui_radio_listed(int channel_radio, int radio_list);

#endif
