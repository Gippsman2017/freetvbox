#ifndef FREETVBOX_UI_SNAKE_RULES_H
#define FREETVBOX_UI_SNAKE_RULES_H

#include <stdint.h>

#define SNAKE_COLUMNS 24
#define SNAKE_ROWS 13
#define SNAKE_CELLS (SNAKE_COLUMNS * SNAKE_ROWS)
#define SNAKE_START_LENGTH 3
#define SNAKE_TURN_QUEUE 2
#define SNAKE_START_WAIT_MS 600
#define SNAKE_RIVALS 2
#define SNAKE_RIVAL_LONGEST 8
#define SNAKE_RIVAL_START_LENGTH 3
#define SNAKE_BONUS_MOST (SNAKE_RIVALS * SNAKE_RIVAL_LONGEST)
#define SNAKE_RIVAL_WARNING_MS 1200
#define SNAKE_RIVAL_RETURN_MS 5000
#define SNAKE_RIVAL_PACE_TOP 4
#define SNAKE_RIVAL_PACE_BOTTOM 3
#define SNAKE_START_LIVES 3
#define SNAKE_MOST_LIVES 5
#define SNAKE_BONUS_LIFE_LEVEL 50
#define SNAKE_RESPAWN_MS 1000
#define SNAKE_CLEAR_AHEAD 6
#define SNAKE_START_BUMPERS 3
#define SNAKE_MOST_BUMPERS 5
#define SNAKE_BUMPER_EVERY 10
#define SNAKE_BUMPER_STEPS 40
#define SNAKE_BUMPER_BLINK_STEPS 10
#define SNAKE_BUMPER_ROOM 3
#define SNAKE_BUMP_MS 60
#define SNAKE_FENCE_WARNING_MS 3000
#define SNAKE_FENCE_TICKS 3
#define SNAKE_FENCE_FIRST_LEVEL 7
#define SNAKE_FENCE_GEM_LEVEL 52

enum snake_direction { SNAKE_UP, SNAKE_DOWN, SNAKE_LEFT, SNAKE_RIGHT };
enum snake_food { SNAKE_FOOD_YELLOW, SNAKE_FOOD_ORANGE };
enum snake_event { SNAKE_MOVED, SNAKE_ATE, SNAKE_CRASHED, SNAKE_FILLED, SNAKE_LIFE_LOST };
enum snake_rival_state {
  SNAKE_RIVAL_ABSENT, SNAKE_RIVAL_WARNING, SNAKE_RIVAL_ACTIVE, SNAKE_RIVAL_RESTING,
};
enum snake_extra {
  SNAKE_RIVAL_WARNED = 1 << 0,
  SNAKE_RIVAL_ENTERED = 1 << 1,
  SNAKE_RIVAL_ATE = 1 << 2,
  SNAKE_RIVAL_BROKE = 1 << 3,
  SNAKE_BONUS_EATEN = 1 << 4,
  SNAKE_LIFE_GAINED = 1 << 5,
  SNAKE_BUMPED = 1 << 6,
  SNAKE_BUMPER_TAKEN = 1 << 7,
  SNAKE_FENCE_WARNED = 1 << 8,
  SNAKE_FENCE_TICKED = 1 << 9,
  SNAKE_FENCE_ON = 1 << 10,
  SNAKE_FENCE_OFF = 1 << 11,
  SNAKE_CROSSED = 1 << 12,
  SNAKE_ZAPPED = 1 << 13,
};
enum snake_side {
  SNAKE_SIDE_TOP = 1 << 0,
  SNAKE_SIDE_BOTTOM = 1 << 1,
  SNAKE_SIDE_LEFT = 1 << 2,
  SNAKE_SIDE_RIGHT = 1 << 3,
};
#define SNAKE_SIDES_ACROSS (SNAKE_SIDE_LEFT | SNAKE_SIDE_RIGHT)
#define SNAKE_SIDES_UPRIGHT (SNAKE_SIDE_TOP | SNAKE_SIDE_BOTTOM)
#define SNAKE_SIDES_ALL (SNAKE_SIDES_ACROSS | SNAKE_SIDES_UPRIGHT)
enum snake_fence_look { SNAKE_FENCE_OPEN, SNAKE_FENCE_WARNING, SNAKE_FENCE_LIVE };

enum snake_rival_mood {
  SNAKE_RIVAL_CAREFUL, SNAKE_RIVAL_DREAMING, SNAKE_RIVAL_GREEDY, SNAKE_RIVAL_DOUBLING_BACK,
};

struct snake_cell {
  int8_t x;
  int8_t y;
};

struct snake_rival {
  struct snake_cell body[SNAKE_RIVAL_LONGEST];
  int length;
  int growth;
  enum snake_direction heading;
  enum snake_rival_state state;
  int wait_ms;
  struct snake_cell entry;
  enum snake_rival_mood mood;
  int mood_steps;
  int alert_steps;
  enum snake_direction turning;
};

struct snake_fence_run {
  unsigned sides;
  int gems;
  int fence_gems;
};

struct snake_fence {
  unsigned sides;
  int warning_steps;
  int warning_length;
  int grace;
  int gems;
  int gems_left;
  int fence_gems;
  int clean;
  int finished;
};

struct snake_game {
  struct snake_cell body[SNAKE_CELLS];
  int length;
  int growth;
  enum snake_direction heading;
  enum snake_direction turns[SNAKE_TURN_QUEUE];
  int turn_count;
  struct snake_cell food;
  enum snake_food food_kind;
  int foods_eaten;
  int step_ms;
  int wait_ms;
  int pending_ms;
  int over;
  int lives;
  int next_bonus;
  int longest;
  uint32_t random;
  uint32_t rival_random;
  int rival_slips;
  struct snake_rival rivals[SNAKE_RIVALS];
  struct snake_cell bonus[SNAKE_BONUS_MOST];
  int bonus_count;
  int rival_pending_ms;
  unsigned extras;
  int bumpers;
  struct snake_cell bumper;
  int bumper_steps;
  int bump_ms;
  enum snake_direction bumped_heading;
  enum snake_direction last_press;
  int pressed;
  struct snake_fence fence;
};

#define SNAKE_BURST_POOL 40
#define SNAKE_BURST_MOST_PIECES 4
#define SNAKE_PIECE_LIFE_MS 360
#define SNAKE_BURST_HOLD_MS 160

struct snake_burst_plan {
  int pop_ms;
  int pieces;
  int stride;
  int span_ms;
};

struct snake_burst_plan snake_burst_plan(int length);
int snake_burst_bursts(const struct snake_burst_plan *plan, int segment);
void snake_start(struct snake_game *game, uint32_t seed);
int snake_turn(struct snake_game *game, enum snake_direction direction);
void snake_pass_time(struct snake_game *game, int elapsed_ms);
int snake_step_due(struct snake_game *game);
enum snake_event snake_step(struct snake_game *game);
int snake_rival_step_ms(const struct snake_game *game);
int snake_rival_step_due(struct snake_game *game);
void snake_rival_step(struct snake_game *game);
int snake_bump_ahead(const struct snake_game *game, enum snake_direction *toward);
int snake_occupied(const struct snake_game *game, struct snake_cell cell);
int snake_rivals_due(int foods_eaten);
int snake_start_lives(void);
int snake_start_bumpers(void);
int snake_rival_at(const struct snake_game *game, struct snake_cell cell);
int snake_bonus_at(const struct snake_game *game, struct snake_cell cell);
int snake_bumper_at(const struct snake_game *game, struct snake_cell cell);
int snake_bumper_lit(const struct snake_game *game);
int snake_level(const struct snake_game *game);
struct snake_fence_run snake_fence_run(int level);
unsigned snake_fence_solid(const struct snake_game *game);
enum snake_fence_look snake_fence_look(const struct snake_game *game, unsigned side);
int snake_fence_counting(const struct snake_game *game);
int snake_fence_met(const struct snake_game *game);
int snake_turn_crosses(const struct snake_game *game);
unsigned snake_side_of(struct snake_cell cell);
struct snake_cell snake_wrapped(struct snake_cell cell);
void snake_jump_to_level(struct snake_game *game, int level);

#endif
