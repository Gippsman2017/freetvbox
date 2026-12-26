#ifndef FREETVBOX_UI_TENNIS_RULES_H
#define FREETVBOX_UI_TENNIS_RULES_H

#include <stdint.h>

#define TENNIS_WIDTH 1000.0f
#define TENNIS_HEIGHT 600.0f
#define TENNIS_PADDLE_HEIGHT 120.0f
#define TENNIS_PADDLE_WIDTH 16.0f
#define TENNIS_PADDLE_INSET 40.0f
#define TENNIS_BALL_SIZE 16.0f
#define TENNIS_STEP 80.0f
#define TENNIS_RUN_SPEED 720.0f
#define TENNIS_WINNING_SCORE 7
#define TENNIS_AWAY_MS 1000
#define TENNIS_SERVE_WAIT_MS 700
#define TENNIS_BALLS_MAX 4
#define TENNIS_SERVE_GAP_MS 1200
#define TENNIS_FASTEST_SPEED 1400.0f
#define TENNIS_SLICE_MOVE_MS 280
#define TENNIS_SLICE_SLOPE_GAIN 1.0f
#define TENNIS_SWING_WINDOW_MS 220
#define TENNIS_SWING_REST_MS 500
#define TENNIS_POWER_GAIN 1.65f
#define TENNIS_SMASHES_PER_POINT 3
#define TENNIS_COURT_EDGE 14.0f
#define TENNIS_ARC_PEAK 80.0f
#define TENNIS_ARC_SERVE_PEAK 56.0f
#define TENNIS_ARC_POWER_PEAK 36.0f
#define TENNIS_ARC_BOUNCE_PEAK 28.0f
#define TENNIS_ARC_POWER_BOUNCE_PEAK 18.0f
#define TENNIS_ARC_REACH_HEIGHT 12.0f
#define TENNIS_ARC_DEPTH 0.6f
#define TENNIS_ARC_SERVE_DEPTH 0.5f
#define TENNIS_ARC_POWER_DEPTH 0.75f
#define TENNIS_ARC_BOUNCE_KEEP 0.45f
#define TENNIS_ARC_TOP_SCALE 1.4f
#define TENNIS_BALL_SIZE_STEPS 5

enum tennis_side { TENNIS_PLAYER, TENNIS_COMPUTER };
enum tennis_event {
  TENNIS_NOTHING, TENNIS_SERVE, TENNIS_HIT, TENNIS_WALL, TENNIS_SMASH, TENNIS_POINT, TENNIS_WON,
};

struct tennis_ball {
  float x;
  float y;
  float speed_x;
  float speed_y;
  int away_ms;
  int serve_wait_ms;
  int rally;
  enum tennis_side serving_to;
  float flat_speed;
  int power;
  int curve_direction;
  int flight_ms;
  float misread;
};

struct tennis_game {
  struct tennis_ball balls[TENNIS_BALLS_MAX];
  int ball_count;
  int match;
  int run_points;
  int points_played;
  int smashes_used;
  float player_y;
  float computer_y;
  float player_target;
  int player_still_ms;
  int player_move_direction;
  int swing_ms;
  int scores[2];
  int since_serve_ms;
  int over;
  enum tennis_side winner;
  enum tennis_side last_point;
  enum tennis_side last_hit;
  uint32_t random;
  int misreads;
};

void tennis_start(struct tennis_game *game);
void tennis_next_match(struct tennis_game *game);
int tennis_match_lost(const struct tennis_game *game);
void tennis_step(struct tennis_game *game, int direction);
void tennis_run(struct tennis_game *game, int run_ms);
int tennis_swing(struct tennis_game *game);
int tennis_swing_resting(const struct tennis_game *game);
int tennis_smashes_left(const struct tennis_game *game);
enum tennis_event tennis_advance(struct tennis_game *game, int elapsed_ms);
float tennis_travel(void);
int tennis_match_balls(int match);
float tennis_speed_scale(int match);
float tennis_top_speed(const struct tennis_game *game);
int tennis_ball_in_play(const struct tennis_ball *ball);
float tennis_computer_skill(const struct tennis_game *game);
float tennis_computer_speed(const struct tennis_game *game);
int tennis_computer_reaction_ms(const struct tennis_game *game);
float tennis_slice_curvature(void);
float tennis_ball_height(const struct tennis_ball *ball);
int tennis_ball_bounces(const struct tennis_ball *ball);
int tennis_ball_size_step(float height);
float tennis_ball_size_scale(int step);

#endif
