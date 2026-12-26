#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "snake_board.h"
#include "ui_snake_look.h"

#define CELL_PX 40
#define WIDTH (SNAKE_COLUMNS * CELL_PX)
#define HEIGHT (SNAKE_ROWS * CELL_PX)
#define STEP_MS 200
#define FRAME_MS 20
#define RIVAL_LENGTH 4
#define RIVAL_ROW 9
#define WATCHED_MS 1600
#define BAND_CELLS 3
#define SEAM_ROW 6
#define SEAM_WATCHED_MS 1000

static int failures;

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL snake board: %s\n", what);
}

static void stage_rival(void) {
  struct snake_game *game = snake_board_stage();
  game->wait_ms = 0;
  game->pending_ms = 0;
  game->rival_pending_ms = 0;
  game->step_ms = STEP_MS;
  game->food = (struct snake_cell){0, RIVAL_ROW};
  game->foods_eaten = 11;
  game->bonus_count = 0;
  for (int i = 0; i < game->length; i++) game->body[i] = (struct snake_cell){(int8_t)(4 - i), 1};
  game->heading = SNAKE_RIGHT;
  struct snake_rival *rival = &game->rivals[0];
  for (int i = 0; i < RIVAL_LENGTH; i++) {
    rival->body[i] = (struct snake_cell){(int8_t)(14 + i), RIVAL_ROW};
  }
  rival->length = RIVAL_LENGTH;
  rival->growth = 0;
  rival->heading = SNAKE_LEFT;
  rival->state = SNAKE_RIVAL_ACTIVE;
}

static size_t rival_row_bytes(void) {
  return (size_t)WIDTH * CELL_PX * BAND_CELLS * sizeof(uint32_t);
}

static const uint32_t *rival_row(const struct sprite_frame *frame) {
  return frame->pixels + (size_t)(RIVAL_ROW - 1) * CELL_PX * (size_t)frame->stride;
}

static void check_rival_glides_every_frame(void) {
  uint32_t *pixels = calloc((size_t)WIDTH * HEIGHT, sizeof *pixels);
  uint32_t *last = calloc((size_t)WIDTH * CELL_PX * BAND_CELLS, sizeof *last);
  const struct sprite_frame frame = {pixels, WIDTH, HEIGHT, WIDTH};
  expect(!snake_board_start(WIDTH, HEIGHT, NULL), "the plain board starts");
  snake_board_restart(7);
  stage_rival();
  const struct snake_game *game = snake_board_game();
  int still_frames = 0;
  int moves = 0;
  int since_move = 0;
  int widest_gap = 0;
  struct snake_cell head = game->rivals[0].body[0];
  for (int spent = 0; spent < WATCHED_MS; spent += FRAME_MS) {
    snake_board_advance(FRAME_MS);
    snake_board_draw(&frame, FRAME_MS);
    since_move += FRAME_MS;
    const struct snake_cell now = game->rivals[0].body[0];
    if (now.x != head.x || now.y != head.y) {
      if (moves && since_move > widest_gap) widest_gap = since_move;
      moves++;
      since_move = 0;
      head = now;
    }
    if (moves > 1 && !memcmp(last, rival_row(&frame), rival_row_bytes())) {
      still_frames++;
    }
    memcpy(last, rival_row(&frame), rival_row_bytes());
  }
  const int rival_step_ms = STEP_MS * SNAKE_RIVAL_PACE_TOP / SNAKE_RIVAL_PACE_BOTTOM;
  expect(moves >= WATCHED_MS / rival_step_ms - 1, "the rival keeps moving");
  expect(widest_gap <= rival_step_ms + FRAME_MS, "the rival never waits a beat between moves");
  expect(still_frames == 0, "the rival glides on every frame, with no pause");
  snake_board_stop();
  free(last);
  free(pixels);
}

static void stage_player(int x, int y, enum snake_direction heading) {
  struct snake_game *game = snake_board_stage();
  game->wait_ms = 0;
  game->pending_ms = 0;
  game->step_ms = STEP_MS;
  game->bonus_count = 0;
  game->food = (struct snake_cell){(int8_t)(SNAKE_COLUMNS / 2), 0};
  for (int r = 0; r < SNAKE_RIVALS; r++) game->rivals[r].state = SNAKE_RIVAL_ABSENT;
  const int back_x = heading == SNAKE_RIGHT ? -1 : 0;
  const int back_y = heading == SNAKE_DOWN ? -1 : 0;
  for (int i = 0; i < game->length; i++) {
    game->body[i] = (struct snake_cell){(int8_t)(x + back_x * i), (int8_t)(y + back_y * i)};
  }
  game->heading = heading;
  game->turn_count = 0;
}

static int is_head(uint32_t pixel) {
  return (pixel & 0xffffffU) == SNAKE_HEAD_COLOUR;
}

static int head_left_edge(const struct sprite_frame *frame, int row, int *both_edges) {
  const size_t middle = (size_t)(row * CELL_PX + CELL_PX / 2);
  const uint32_t *line = frame->pixels + middle * (size_t)frame->stride;
  int near_left = 0;
  int near_right = 0;
  for (int x = 0; x < CELL_PX; x++) near_left |= is_head(line[x]);
  for (int x = WIDTH - CELL_PX; x < WIDTH; x++) near_right |= is_head(line[x]);
  *both_edges = near_left && near_right;
  int leftmost = -1;
  for (int x = 0; x < WIDTH; x++) {
    if (!is_head(line[x])) continue;
    const int unwrapped = *both_edges && x < WIDTH / 2 ? x + WIDTH : x;
    if (leftmost < 0 || unwrapped < leftmost) leftmost = unwrapped;
  }
  return leftmost;
}

static void check_player_glides_across_seam(void) {
  uint32_t *pixels = calloc((size_t)WIDTH * HEIGHT, sizeof *pixels);
  const struct sprite_frame frame = {pixels, WIDTH, HEIGHT, WIDTH};
  expect(!snake_board_start(WIDTH, HEIGHT, NULL), "the plain board starts for the seam check");
  snake_board_restart(7);
  stage_player(SNAKE_COLUMNS - 3, SEAM_ROW, SNAKE_RIGHT);
  int last = -1;
  int widest = 0;
  int backwards = 0;
  int split_frames = 0;
  for (int spent = 0; spent < SEAM_WATCHED_MS; spent += FRAME_MS) {
    snake_board_advance(FRAME_MS);
    snake_board_draw(&frame, FRAME_MS);
    int both = 0;
    int at = head_left_edge(&frame, SEAM_ROW, &both);
    split_frames += both;
    if (at < 0) continue;
    while (last >= 0 && at < last - WIDTH / 2) at += WIDTH;
    if (last >= 0 && at < last) backwards++;
    if (last >= 0 && at - last > widest) widest = at - last;
    last = at;
  }
  expect(split_frames > 0, "the head shows at both edges while it crosses the seam");
  expect(!backwards, "the head never steps back while it wraps");
  expect(widest <= CELL_PX * FRAME_MS / STEP_MS + 2, "the head glides over the seam with no jump");
  snake_board_restart(7);
  struct snake_game *game = snake_board_stage();
  game->fence = (struct snake_fence){.sides = SNAKE_SIDE_RIGHT, .gems = 9, .gems_left = 9};
  stage_player(SNAKE_COLUMNS - 1, 2, SNAKE_DOWN);
  int left_head = 0;
  for (int spent = 0; spent < SEAM_WATCHED_MS; spent += FRAME_MS) {
    snake_board_advance(FRAME_MS);
    snake_board_draw(&frame, FRAME_MS);
    for (int y = 0; y < HEIGHT; y++) {
      for (int x = 0; x < CELL_PX / 2; x++) left_head |= is_head(pixels[y * WIDTH + x]);
    }
  }
  expect(!left_head, "a head running beside a live side shows no copy on the far side");
  snake_board_stop();
  free(pixels);
}

static int shows_colour(const struct sprite_frame *frame, uint32_t colour, int from_x, int row) {
  for (int y = row * CELL_PX; y < (row + 1) * CELL_PX; y++) {
    for (int x = from_x; x < from_x + CELL_PX / 2; x++) {
      if ((frame->pixels[y * frame->stride + x] & 0xffffffU) == colour) return 1;
    }
  }
  return 0;
}

static void check_rival_crosses_seam(void) {
  uint32_t *pixels = calloc((size_t)WIDTH * HEIGHT, sizeof *pixels);
  const struct sprite_frame frame = {pixels, WIDTH, HEIGHT, WIDTH};
  expect(!snake_board_start(WIDTH, HEIGHT, NULL), "the plain board starts for the rival seam");
  snake_board_restart(7);
  stage_rival();
  struct snake_game *game = snake_board_stage();
  struct snake_rival *rival = &game->rivals[0];
  for (int i = 0; i < RIVAL_LENGTH; i++) rival->body[i].x = (int8_t)(1 + i);
  rival->alert_steps = SNAKE_CELLS;
  game->food = (struct snake_cell){SNAKE_COLUMNS - 4, RIVAL_ROW};
  int split_heads = 0;
  int split_bodies = 0;
  for (int spent = 0; spent < WATCHED_MS; spent += FRAME_MS) {
    snake_board_advance(FRAME_MS);
    snake_board_draw(&frame, FRAME_MS);
    split_heads += shows_colour(&frame, SNAKE_RIVAL_HEAD_COLOUR, 0, RIVAL_ROW) &&
      shows_colour(&frame, SNAKE_RIVAL_HEAD_COLOUR, WIDTH - CELL_PX / 2, RIVAL_ROW);
    split_bodies += rival->body[0].x > SNAKE_COLUMNS / 2 &&
      rival->body[rival->length - 1].x < SNAKE_COLUMNS / 2;
  }
  expect(split_bodies > 0, "the rival goes through the open edge");
  expect(split_heads > 0, "a rival head shows at both edges while it crosses the seam");
  snake_board_stop();
  free(pixels);
}

int main(void) {
  check_rival_glides_every_frame();
  check_rival_crosses_seam();
  check_player_glides_across_seam();
  if (failures) return 1;
  printf("snake board tests passed\n");
  return 0;
}
