#include <math.h>
#include <string.h>
#include "ui_bricks_rules.h"
#include "ui_game_difficulty.h"

#define FIRST_SPEED 360.0f
#define LEVEL_SPEED_STEP 50.0f
#define TOP_SPEED 760.0f
#define HIT_SPEED_GAIN 1.01f
#define EASY_FIRST_SPEED 250.0f
#define EASY_LEVEL_SPEED_STEP 30.0f
#define EASY_TOP_SPEED 520.0f
#define EASY_HIT_SPEED_GAIN 1.005f
#define EASY_PADDLE_WIDTH 180.0f
#define EASY_WIDE_PADDLE_WIDTH 260.0f
#define EASY_LIVES 5
#define HARD_FIRST_SPEED 420.0f
#define HARD_LEVEL_SPEED_STEP 60.0f
#define HARD_TOP_SPEED 860.0f
#define HARD_HIT_SPEED_GAIN 1.012f
#define HARD_PADDLE_WIDTH 120.0f
#define HARD_WIDE_PADDLE_WIDTH 180.0f
#define GLIDE_SECONDS 0.03f
#define GLIDE_LEAST_SPEED 150.0f
#define STEEPEST_SLOPE 1.2f
#define LAUNCH_SLOPE 0.8f
#define STEP_MS 4
#define BLUE_POINTS 10
#define YELLOW_POINTS 25
#define ORANGE_POINTS 15
#define WAITING_BALL_GAP 8.0f

static void load_level(struct bricks_game *game);
static void build_wall(struct bricks_game *game);
static enum bricks_kind level_kind(int level, int column, int row);
static void launch_all(struct bricks_game *game);
static void launch(struct bricks_game *game, int index);
static enum bricks_event advance_step(struct bricks_game *game, float seconds);
static enum bricks_event advance_ball(struct bricks_game *game, int index, float seconds);
static enum bricks_event wait_out(struct bricks_game *game, int ms);
static void rest_all_on_paddle(struct bricks_game *game);
static void rest_on_paddle(struct bricks_game *game, int index);
static enum bricks_event bounce_walls(struct bricks_ball *ball);
static enum bricks_event hit_paddle(struct bricks_game *game, struct bricks_ball *ball);
static enum bricks_event hit_bricks(struct bricks_game *game, struct bricks_ball *ball);
static enum bricks_event strike(struct bricks_game *game, int index);
static enum bricks_event lose_ball(struct bricks_game *game, int index);
static int other_balls_live(const struct bricks_game *game, int index);
static float level_speed(const struct bricks_game *game);
static float top_speed(void);
static float clampf(float value, float low, float high);
static float glide(float now, float target, float seconds);

void bricks_start(struct bricks_game *game) {
  memset(game, 0, sizeof *game);
  game->lives = bricks_start_lives();
  game->round = 1;
  game->ball_count = bricks_round_balls(game->round);
  game->paddle_width = bricks_paddle_width(0);
  game->paddle_target = bricks_travel(game) / 2;
  game->paddle_x = game->paddle_target;
  build_wall(game);
}

void bricks_next_round(struct bricks_game *game) {
  game->round++;
  game->level = 0;
  game->ball_count = bricks_round_balls(game->round);
  game->lives = game->lives < bricks_start_lives() ? game->lives + 1 : bricks_start_lives();
  game->paddle_width = bricks_paddle_width(0);
  game->away_ms = 0;
  game->next_wall = 0;
  game->over = 0;
  game->won = 0;
  build_wall(game);
}

int bricks_round_balls(int round) {
  if (round < 1) return 1;
  return round < BRICKS_BALLS_MAX ? round : BRICKS_BALLS_MAX;
}

int bricks_start_lives(void) {
  return game_difficulty_easy() ? EASY_LIVES : BRICKS_LIVES;
}

float bricks_paddle_width(int wide) {
  if (wide) {
    return game_difficulty_pick(EASY_WIDE_PADDLE_WIDTH, BRICKS_WIDE_PADDLE_WIDTH,
      HARD_WIDE_PADDLE_WIDTH);
  }
  return game_difficulty_pick(EASY_PADDLE_WIDTH, BRICKS_PADDLE_WIDTH, HARD_PADDLE_WIDTH);
}

int bricks_gold_hits(int round) {
  return round >= BRICKS_HARD_GOLD_ROUND ? 3 : 2;
}

void bricks_step(struct bricks_game *game, int direction) {
  const float step = bricks_travel(game) / BRICKS_STEPS;
  const float target = game->paddle_target + (float)direction * step;
  game->paddle_target = clampf(target, 0, bricks_travel(game));
}

void bricks_run(struct bricks_game *game, int run_ms) {
  const float distance = BRICKS_RUN_SPEED * (float)run_ms / 1000.0f;
  game->paddle_target = clampf(game->paddle_target + distance, 0, bricks_travel(game));
}

enum bricks_event bricks_advance(struct bricks_game *game, int elapsed_ms) {
  enum bricks_event loudest = BRICKS_NOTHING;
  for (int spent = 0; spent < elapsed_ms && !game->over; spent += STEP_MS) {
    const int step = elapsed_ms - spent < STEP_MS ? elapsed_ms - spent : STEP_MS;
    const enum bricks_event event = advance_step(game, (float)step / 1000.0f);
    if (event > loudest) loudest = event;
  }
  return loudest;
}

int bricks_left(const struct bricks_game *game) {
  int left = 0;
  for (int i = 0; i < BRICKS_COUNT; i++) left += game->kinds[i] != BRICKS_EMPTY;
  return left;
}

float bricks_brick_width(void) {
  return (BRICKS_WIDTH - BRICKS_GAP * (BRICKS_COLUMNS + 1)) / BRICKS_COLUMNS;
}

float bricks_brick_x(int column) {
  return BRICKS_GAP + (float)column * (bricks_brick_width() + BRICKS_GAP);
}

float bricks_brick_y(int row) {
  return BRICKS_TOP + (float)row * (BRICKS_BRICK_HEIGHT + BRICKS_GAP);
}

float bricks_travel(const struct bricks_game *game) {
  return BRICKS_WIDTH - game->paddle_width;
}

static void load_level(struct bricks_game *game) {
  const int gold_hits = bricks_gold_hits(game->round);
  for (int row = 0; row < BRICKS_ROWS; row++) {
    for (int column = 0; column < BRICKS_COLUMNS; column++) {
      const int index = row * BRICKS_COLUMNS + column;
      const enum bricks_kind kind = level_kind(game->level, column, row);
      game->kinds[index] = (uint8_t)kind;
      game->hits_left[index] = (uint8_t)(kind == BRICKS_YELLOW ? gold_hits
        : kind == BRICKS_EMPTY ? 0 : 1);
    }
  }
}

static void build_wall(struct bricks_game *game) {
  load_level(game);
  game->wall_ms = BRICKS_WALL_MS;
  for (int i = 0; i < BRICKS_BALLS_MAX; i++) game->balls[i].live = 0;
  rest_all_on_paddle(game);
}

static enum bricks_kind level_kind(int level, int column, int row) {
  const int mirrored = column < BRICKS_COLUMNS / 2 ? column : BRICKS_COLUMNS - 1 - column;
  if (level == 0) {
    if (row == 1 && (column == 2 || column == 7)) return BRICKS_ORANGE;
    return row == 0 ? BRICKS_YELLOW : BRICKS_BLUE;
  }
  if (level == 1) {
    if ((column + row) % 2) return BRICKS_EMPTY;
    if (row == 2 && mirrored == 4) return BRICKS_ORANGE;
    return row % 2 ? BRICKS_YELLOW : BRICKS_BLUE;
  }
  if (mirrored < row) return BRICKS_EMPTY;
  if (row == BRICKS_ROWS - 1 && mirrored == 4) return BRICKS_ORANGE;
  return mirrored == row ? BRICKS_YELLOW : BRICKS_BLUE;
}

static void launch_all(struct bricks_game *game) {
  for (int i = 0; i < BRICKS_BALLS_MAX; i++) game->balls[i].live = 0;
  for (int i = 0; i < game->ball_count; i++) launch(game, i);
}

static void launch(struct bricks_game *game, int index) {
  struct bricks_ball *ball = &game->balls[index];
  rest_on_paddle(game, index);
  const float speed = level_speed(game);
  const float across = speed / sqrtf(1.0f + 1.0f / (LAUNCH_SLOPE * LAUNCH_SLOPE));
  ball->speed_x = ((game->lives + index) % 2 ? 1.0f : -1.0f) * across;
  ball->speed_y = -across / LAUNCH_SLOPE;
  ball->launch_wait_ms = BRICKS_LAUNCH_WAIT_MS + index * BRICKS_LAUNCH_STAGGER_MS;
  ball->live = 1;
}

static void rest_all_on_paddle(struct bricks_game *game) {
  for (int i = 0; i < game->ball_count; i++) rest_on_paddle(game, i);
}

static void rest_on_paddle(struct bricks_game *game, int index) {
  struct bricks_ball *ball = &game->balls[index];
  const float spread = (float)index - (float)(game->ball_count - 1) / 2.0f;
  const float centre = game->paddle_x + (game->paddle_width - BRICKS_BALL_SIZE) / 2;
  ball->x = centre + spread * (BRICKS_BALL_SIZE + WAITING_BALL_GAP);
  ball->y = BRICKS_PADDLE_Y - BRICKS_BALL_SIZE - 2;
}

static enum bricks_event advance_step(struct bricks_game *game, float seconds) {
  game->paddle_target = clampf(game->paddle_target, 0, bricks_travel(game));
  game->paddle_x = glide(game->paddle_x, game->paddle_target, seconds);
  const int ms = (int)lroundf(seconds * 1000.0f);
  if (game->away_ms > 0 && !game->next_wall) {
    for (int i = 0; i < game->ball_count; i++) {
      struct bricks_ball *ball = &game->balls[i];
      if (!ball->live) continue;
      ball->x += ball->speed_x * seconds;
      ball->y += ball->speed_y * seconds;
    }
  }
  if (game->away_ms > 0 || game->wall_ms > 0) return wait_out(game, ms);
  enum bricks_event loudest = BRICKS_NOTHING;
  for (int i = 0; i < game->ball_count; i++) {
    if (!game->balls[i].live) continue;
    const enum bricks_event event = advance_ball(game, i, seconds);
    if (event > loudest) loudest = event;
    if (game->over || game->away_ms > 0) break;
  }
  return loudest;
}

static enum bricks_event advance_ball(struct bricks_game *game, int index, float seconds) {
  struct bricks_ball *ball = &game->balls[index];
  if (ball->launch_wait_ms > 0) {
    ball->launch_wait_ms -= (int)lroundf(seconds * 1000.0f);
    rest_on_paddle(game, index);
    return BRICKS_NOTHING;
  }
  ball->x += ball->speed_x * seconds;
  ball->y += ball->speed_y * seconds;
  if (ball->y > BRICKS_HEIGHT) return lose_ball(game, index);
  enum bricks_event event = bounce_walls(ball);
  const enum bricks_event paddle = hit_paddle(game, ball);
  if (paddle > event) event = paddle;
  const enum bricks_event brick = hit_bricks(game, ball);
  return brick > event ? brick : event;
}

static enum bricks_event wait_out(struct bricks_game *game, int ms) {
  if (game->away_ms > 0) {
    game->away_ms -= ms;
    if (game->away_ms > 0) return BRICKS_NOTHING;
    if (!game->next_wall) {
      launch_all(game);
      return BRICKS_SERVE;
    }
    game->next_wall = 0;
    build_wall(game);
    return BRICKS_NOTHING;
  }
  rest_all_on_paddle(game);
  game->wall_ms -= ms;
  if (game->wall_ms > 0) return BRICKS_NOTHING;
  launch_all(game);
  return BRICKS_SERVE;
}

static enum bricks_event bounce_walls(struct bricks_ball *ball) {
  enum bricks_event event = BRICKS_NOTHING;
  if (ball->x < 0 || ball->x > BRICKS_WIDTH - BRICKS_BALL_SIZE) {
    ball->x = clampf(ball->x, 0, BRICKS_WIDTH - BRICKS_BALL_SIZE);
    ball->speed_x = -ball->speed_x;
    event = BRICKS_BOUNCE;
  }
  if (ball->y < 0) {
    ball->y = 0;
    ball->speed_y = -ball->speed_y;
    event = BRICKS_BOUNCE;
  }
  return event;
}

static enum bricks_event hit_paddle(struct bricks_game *game, struct bricks_ball *ball) {
  const int falling = ball->speed_y > 0;
  const float bottom = ball->y + BRICKS_BALL_SIZE;
  const int level_with = bottom >= BRICKS_PADDLE_Y &&
    ball->y < BRICKS_PADDLE_Y + BRICKS_PADDLE_HEIGHT;
  const int across = ball->x + BRICKS_BALL_SIZE >= game->paddle_x &&
    ball->x <= game->paddle_x + game->paddle_width;
  if (!falling || !level_with || !across) return BRICKS_NOTHING;
  const float gain = game_difficulty_pick(EASY_HIT_SPEED_GAIN, HIT_SPEED_GAIN, HARD_HIT_SPEED_GAIN);
  const float speed = fminf(hypotf(ball->speed_x, ball->speed_y) * gain, top_speed());
  const float centre = game->paddle_x + game->paddle_width / 2;
  const float offset = (ball->x + BRICKS_BALL_SIZE / 2 - centre) / (game->paddle_width / 2);
  const float slope = STEEPEST_SLOPE * clampf(offset, -1.0f, 1.0f);
  const float up = speed / sqrtf(1.0f + slope * slope);
  ball->speed_x = slope * up;
  ball->speed_y = -up;
  ball->y = BRICKS_PADDLE_Y - BRICKS_BALL_SIZE;
  return BRICKS_HIT;
}

static enum bricks_event hit_bricks(struct bricks_game *game, struct bricks_ball *ball) {
  const float width = bricks_brick_width();
  for (int index = 0; index < BRICKS_COUNT; index++) {
    if (game->kinds[index] == BRICKS_EMPTY) continue;
    const float left = bricks_brick_x(index % BRICKS_COLUMNS);
    const float top = bricks_brick_y(index / BRICKS_COLUMNS);
    const float overlap_x = fminf(ball->x + BRICKS_BALL_SIZE, left + width) - fmaxf(ball->x, left);
    const float overlap_y = fminf(ball->y + BRICKS_BALL_SIZE, top + BRICKS_BRICK_HEIGHT) -
      fmaxf(ball->y, top);
    if (overlap_x <= 0 || overlap_y <= 0) continue;
    if (overlap_x < overlap_y) {
      ball->speed_x = -ball->speed_x;
      ball->x += ball->speed_x > 0 ? overlap_x : -overlap_x;
    } else {
      ball->speed_y = -ball->speed_y;
      ball->y += ball->speed_y > 0 ? overlap_y : -overlap_y;
    }
    return strike(game, index);
  }
  return BRICKS_NOTHING;
}

static enum bricks_event strike(struct bricks_game *game, int index) {
  const enum bricks_kind kind = (enum bricks_kind)game->kinds[index];
  if (--game->hits_left[index] > 0) return BRICKS_CRACK;
  game->kinds[index] = BRICKS_EMPTY;
  const int points = kind == BRICKS_YELLOW ? YELLOW_POINTS : kind == BRICKS_ORANGE ? ORANGE_POINTS
    : BLUE_POINTS;
  game->score += points * game->round;
  if (kind == BRICKS_ORANGE) game->paddle_width = bricks_paddle_width(1);
  if (bricks_left(game)) return BRICKS_BREAK;
  game->level++;
  game->walls_cleared++;
  if (game->level >= BRICKS_LEVELS) {
    game->over = 1;
    game->won = 1;
    return BRICKS_GAME_OVER;
  }
  game->paddle_width = bricks_paddle_width(0);
  game->away_ms = BRICKS_CLEARED_AWAY_MS;
  game->next_wall = 1;
  return BRICKS_CLEARED;
}

static enum bricks_event lose_ball(struct bricks_game *game, int index) {
  if (other_balls_live(game, index)) {
    game->balls[index].live = 0;
    return BRICKS_NOTHING;
  }
  if (!game_difficulty_free_play()) game->lives--;
  game->paddle_width = bricks_paddle_width(0);
  if (game->lives <= 0) {
    game->over = 1;
    return BRICKS_GAME_OVER;
  }
  game->away_ms = BRICKS_AWAY_MS;
  return BRICKS_LOST_BALL;
}

static int other_balls_live(const struct bricks_game *game, int index) {
  for (int i = 0; i < game->ball_count; i++) {
    if (i != index && game->balls[i].live) return 1;
  }
  return 0;
}

static float level_speed(const struct bricks_game *game) {
  const float first = game_difficulty_pick(EASY_FIRST_SPEED, FIRST_SPEED, HARD_FIRST_SPEED);
  const float step = game_difficulty_pick(EASY_LEVEL_SPEED_STEP, LEVEL_SPEED_STEP,
    HARD_LEVEL_SPEED_STEP);
  return fminf(first + step * (float)game->walls_cleared, top_speed());
}

static float top_speed(void) {
  return game_difficulty_pick(EASY_TOP_SPEED, TOP_SPEED, HARD_TOP_SPEED);
}

static float clampf(float value, float low, float high) {
  return value < low ? low : value > high ? high : value;
}

static float glide(float now, float target, float seconds) {
  const float eased = fabsf(target - now) * (1.0f - expf(-seconds / GLIDE_SECONDS));
  const float most = fmaxf(eased, GLIDE_LEAST_SPEED * seconds);
  return clampf(target, now - most, now + most);
}
