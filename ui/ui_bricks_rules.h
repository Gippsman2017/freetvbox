#ifndef FREETVBOX_UI_BRICKS_RULES_H
#define FREETVBOX_UI_BRICKS_RULES_H

#include <stdint.h>

#define BRICKS_WIDTH 1000.0f
#define BRICKS_HEIGHT 600.0f
#define BRICKS_COLUMNS 10
#define BRICKS_ROWS 5
#define BRICKS_COUNT (BRICKS_COLUMNS * BRICKS_ROWS)
#define BRICKS_TOP 60.0f
#define BRICKS_GAP 8.0f
#define BRICKS_BRICK_HEIGHT 28.0f
#define BRICKS_PADDLE_Y 560.0f
#define BRICKS_PADDLE_HEIGHT 14.0f
#define BRICKS_PADDLE_WIDTH 140.0f
#define BRICKS_WIDE_PADDLE_WIDTH 210.0f
#define BRICKS_BALL_SIZE 16.0f
#define BRICKS_STEPS 10
#define BRICKS_RUN_SPEED 1000.0f
#define BRICKS_LIVES 3
#define BRICKS_MOST_LIVES 5
#define BRICKS_LEVELS 3
#define BRICKS_AWAY_MS 1000
#define BRICKS_CLEARED_AWAY_MS 800
#define BRICKS_WALL_MS 600
#define BRICKS_LAUNCH_WAIT_MS 700
#define BRICKS_BALLS_MAX 4
#define BRICKS_LAUNCH_STAGGER_MS 400
#define BRICKS_HARD_GOLD_ROUND 3

enum bricks_kind { BRICKS_EMPTY, BRICKS_BLUE, BRICKS_YELLOW, BRICKS_ORANGE };
enum bricks_event {
  BRICKS_NOTHING, BRICKS_SERVE, BRICKS_BOUNCE, BRICKS_HIT, BRICKS_CRACK, BRICKS_BREAK,
  BRICKS_LOST_BALL, BRICKS_CLEARED, BRICKS_GAME_OVER,
};

struct bricks_ball {
  float x;
  float y;
  float speed_x;
  float speed_y;
  int launch_wait_ms;
  int live;
};

struct bricks_game {
  uint8_t kinds[BRICKS_COUNT];
  uint8_t hits_left[BRICKS_COUNT];
  struct bricks_ball balls[BRICKS_BALLS_MAX];
  int ball_count;
  float paddle_x;
  float paddle_width;
  float paddle_target;
  int lives;
  int level;
  int round;
  int walls_cleared;
  int score;
  int away_ms;
  int next_wall;
  int wall_ms;
  int over;
  int won;
};

void bricks_start(struct bricks_game *game);
void bricks_next_round(struct bricks_game *game);
int bricks_round_balls(int round);
int bricks_start_lives(void);
float bricks_paddle_width(int wide);
int bricks_gold_hits(int round);
void bricks_step(struct bricks_game *game, int direction);
void bricks_run(struct bricks_game *game, int run_ms);
enum bricks_event bricks_advance(struct bricks_game *game, int elapsed_ms);
int bricks_left(const struct bricks_game *game);
float bricks_brick_width(void);
float bricks_brick_x(int column);
float bricks_brick_y(int row);
float bricks_travel(const struct bricks_game *game);

#endif
