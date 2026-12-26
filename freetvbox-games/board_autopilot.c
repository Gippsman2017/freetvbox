#include "board_autopilot.h"

#include <stdlib.h>

#define DIRECTIONS 4
#define BLOCKED_SCORE 100000
#define PADDLE_SLACK 0.25f

static const int steps[DIRECTIONS][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};

static int blocked(const struct snake_game *game, struct snake_cell cell);
static int opposite(int one, int other);

int snake_autopilot_turn(const struct snake_game *game) {
  if (game->over || game->turn_count) return AUTOPILOT_NO_TURN;
  const struct snake_cell head = game->body[0];
  int best = AUTOPILOT_NO_TURN;
  int best_score = BLOCKED_SCORE;
  for (int direction = 0; direction < DIRECTIONS; direction++) {
    if (opposite(direction, (int)game->heading)) continue;
    const struct snake_cell next = {(int8_t)(head.x + steps[direction][0]),
      (int8_t)(head.y + steps[direction][1])};
    if (blocked(game, next)) continue;
    const int score = abs(next.x - game->food.x) + abs(next.y - game->food.y) +
      (direction == (int)game->heading ? 0 : 1);
    if (score < best_score) {
      best = direction;
      best_score = score;
    }
  }
  return best == (int)game->heading ? AUTOPILOT_NO_TURN : best;
}

int bricks_autopilot_direction(const struct bricks_game *game) {
  float lowest = -1.0f;
  float target = -1.0f;
  for (int i = 0; i < game->ball_count; i++) {
    const struct bricks_ball *ball = &game->balls[i];
    if (!ball->live || ball->y < lowest) continue;
    lowest = ball->y;
    target = ball->x + BRICKS_BALL_SIZE / 2;
  }
  if (target < 0) return 0;
  const float centre = game->paddle_target + game->paddle_width / 2;
  const float slack = game->paddle_width * PADDLE_SLACK;
  if (target < centre - slack) return -1;
  return target > centre + slack ? 1 : 0;
}

static int blocked(const struct snake_game *game, struct snake_cell cell) {
  if (cell.x < 0 || cell.y < 0 || cell.x >= SNAKE_COLUMNS || cell.y >= SNAKE_ROWS) return 1;
  return snake_occupied(game, cell) || snake_rival_at(game, cell);
}

static int opposite(int one, int other) {
  return (one == SNAKE_UP && other == SNAKE_DOWN) || (one == SNAKE_DOWN && other == SNAKE_UP) ||
    (one == SNAKE_LEFT && other == SNAKE_RIGHT) || (one == SNAKE_RIGHT && other == SNAKE_LEFT);
}
