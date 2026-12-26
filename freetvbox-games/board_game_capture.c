#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "board_art.h"
#include "board_autopilot.h"
#include "bricks_board.h"
#include "game_art_pack_files.h"
#include "lodepng/lodepng.h"
#include "snake_board.h"
#include "sprite_core.h"

#define REFRESH_MS 20
#define PLAY_FRAMES 600
#define SHOT_EVERY 150
#define CLIP_FRAMES 750
#define CLIP_SEED 21
#define CLIP_STEER_FRAMES 600
#define BURST_FRAMES 60
#define BURST_SHOT_EVERY 4
#define START_SHOTS 3
#define PATH_LIMIT 512
#define NAME_LIMIT 128
#define CHOMP_CLIP_FRAMES 150
#define CHOMP_CLIP_MEAL_FRAMES 60
#define CHOMP_CLIP_FRAME_MS 10
#define ENTRY_CLIP_FRAMES 160
#define ENTRY_FOODS 11
#define TURN_CLIP_FRAMES 240
#define TURN_EVERY_FRAMES 40
#define STEER_EVERY 4
#define SLOW_STEP_MS 5
#define SLOW_BREAK_FRAMES 200
#define SLOW_BREAKS 3
#define BUMP_CLIP_FRAMES 120
#define BUMP_ROW 5
#define RIVAL_CLIP_STEPS 13
#define RIVAL_CLIP_ROW 8

struct capture {
  const char *folder;
  const char *game;
  const char *look;
  struct sprite_frame frame;
  uint32_t times[PLAY_FRAMES + CLIP_FRAMES];
  int ui_height;
};

static const int snake_band_levels[SNAKE_ART_BOARDS] = {1, 8, 15, 25, 40, 60};
static const int start_shot_frames[START_SHOTS] = {6, 14, 30};

static int capture_snake(struct capture *capture, int clip);
static void snake_scenes(struct capture *capture);
static void snake_band(struct capture *capture, int band);
static void snake_burst(struct capture *capture);
static void snake_details(struct capture *capture);
static void snake_clip(struct capture *capture);
static void chomp_frames(struct capture *capture, struct snake_game *game);
static void snake_chomp_clip(struct capture *capture);
static void snake_entry_clip(struct capture *capture);
static void snake_turns_clip(struct capture *capture);
static void snake_bump_clip(struct capture *capture);
static void snake_rival_clip(struct capture *capture);
static void snake_seam_clip(struct capture *capture);
static void save_rival_frames(struct capture *capture, const char *scene, int steps);
static void step_into(struct capture *capture, struct snake_game *game, int bonus,
  const char *place, int after_ms);
static void steer_snake(void);
static uint32_t timed_snake_step(struct capture *capture, int steer);
static int capture_bricks(struct capture *capture, int clip);
static void bricks_scenes(struct capture *capture);
static void bricks_wall(struct capture *capture, int wall);
static void bricks_details(struct capture *capture);
static void bricks_clip(struct capture *capture);
static void bricks_breaks(struct capture *capture);
static void steer_bricks(int frame);
static uint32_t timed_bricks_step(struct capture *capture, int frame);
static void report(const struct capture *capture, const char *place, int frames);
static void save_png(const struct capture *capture, const char *name, int quiet);
static void shot(const struct capture *capture, const char *place);
static uint64_t now_us(void);
static int ascending(const void *a, const void *b);

int main(int argc, char **argv) {
  if (argc < 7) {
    fprintf(stderr,
      "usage: board-game-capture <folder> <snake|bricks> <width> <height> <plain|art> "
      "<scenes|clip|breaks|chomp|entry|turns|bump|rival|seam>\n");
    return 64;
  }
  const int width = atoi(argv[3]);
  const int height = atoi(argv[4]);
  const int plain = !strcmp(argv[5], "plain");
  static struct capture capture;
  capture = (struct capture){argv[1], argv[2], plain ? "plain" : "art",
    {calloc((size_t)width * (size_t)height, sizeof(uint32_t)), width, height, width}, {0},
    width >= 1300 ? 1080 : 720};
  if (!capture.frame.pixels) return 1;
  const char *directory = plain ? NULL : GAME_ART_PACK_HOST_DIRECTORY;
  const int clip = !strcmp(argv[6], "clip") ? 1 : !strcmp(argv[6], "breaks") ? 2
    : !strcmp(argv[6], "chomp") ? 3 : !strcmp(argv[6], "entry") ? 4
    : !strcmp(argv[6], "turns") ? 5 : !strcmp(argv[6], "bump") ? 6
    : !strcmp(argv[6], "rival") ? 7
    : !strcmp(argv[6], "seam") ? 8 : 0;
  const uint64_t load_started = now_us();
  int status = 1;
  if (!strcmp(argv[2], "snake")) {
    struct snake_art_files art;
    const int complete = !board_art_read_snake(directory, &art);
    const int failed = snake_board_start(width, height, complete ? &art : NULL);
    board_art_free_snake(&art);
    printf("BOARD GAME CAPTURE GAME=snake LOAD_US=%llu ART=%d\n",
      (unsigned long long)(now_us() - load_started), snake_board_has_art());
    status = failed || (!plain && !snake_board_has_art()) ? 1 : capture_snake(&capture, clip);
    snake_board_stop();
  } else if (!strcmp(argv[2], "bricks")) {
    struct bricks_art_files art;
    const int complete = !board_art_read_bricks(directory, &art);
    const int failed = bricks_board_start(width, height, complete ? &art : NULL);
    board_art_free_bricks(&art);
    printf("BOARD GAME CAPTURE GAME=bricks LOAD_US=%llu ART=%d\n",
      (unsigned long long)(now_us() - load_started), bricks_board_has_art());
    status = failed || (!plain && !bricks_board_has_art()) ? 1 : capture_bricks(&capture, clip);
    bricks_board_stop();
  }
  free(capture.frame.pixels);
  return status;
}

static int capture_snake(struct capture *capture, int clip) {
  if (clip == 7) snake_rival_clip(capture);
  else if (clip == 8) snake_seam_clip(capture);
  else if (clip == 6) snake_bump_clip(capture);
  else if (clip == 5) snake_turns_clip(capture);
  else if (clip == 4) snake_entry_clip(capture);
  else if (clip == 3) snake_chomp_clip(capture);
  else if (clip) snake_clip(capture);
  else snake_scenes(capture);
  return 0;
}

static void snake_scenes(struct capture *capture) {
  for (int band = 0; band < SNAKE_ART_BOARDS; band++) snake_band(capture, band);
  snake_burst(capture);
  snake_details(capture);
}

static void snake_band(struct capture *capture, int band) {
  snake_board_restart(CLIP_SEED + (uint32_t)band);
  snake_jump_to_level(snake_board_stage(), snake_band_levels[band]);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  char place[NAME_LIMIT];
  int shots = 0;
  for (int i = 0; i < PLAY_FRAMES; i++) {
    snake_board_stage()->lives = SNAKE_START_LIVES;
    capture->times[i] = timed_snake_step(capture, 1);
    const int start_shot = shots < START_SHOTS && i == start_shot_frames[shots];
    if (!start_shot && (i + 1) % SHOT_EVERY) continue;
    snprintf(place, sizeof place, "board%d-%03d", band + 1, i + 1);
    shot(capture, place);
    shots += start_shot;
  }
  snprintf(place, sizeof place, "board%d", band + 1);
  report(capture, place, PLAY_FRAMES);
}

static void snake_burst(struct capture *capture) {
  snake_board_restart(CLIP_SEED);
  snake_jump_to_level(snake_board_stage(), 20);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  for (int i = 0; i < 300; i++) timed_snake_step(capture, 1);
  snake_board_stage()->fence = (struct snake_fence){.sides = SNAKE_SIDES_ALL,
    .gems = SNAKE_CELLS, .gems_left = SNAKE_CELLS};
  int frames = 0;
  char place[NAME_LIMIT];
  for (int i = 0; i < 400 && frames < BURST_FRAMES; i++) {
    const int lost_before = snake_board_game()->lives;
    const uint32_t spent = timed_snake_step(capture, 0);
    if (!frames && snake_board_game()->lives == lost_before) continue;
    capture->times[frames] = spent;
    if (frames % BURST_SHOT_EVERY == 0) {
      snprintf(place, sizeof place, "burst-%02d", frames);
      shot(capture, place);
    }
    frames++;
  }
  report(capture, "burst", frames ? frames : 1);
}

static void snake_details(struct capture *capture) {
  snake_board_restart(CLIP_SEED);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  for (int i = 0; i < 60; i++) timed_snake_step(capture, 0);
  struct snake_game *game = snake_board_stage();
  const struct snake_cell head = game->body[0];
  game->food = (struct snake_cell){(int8_t)(head.x + 2), head.y};
  game->food_kind = SNAKE_FOOD_ORANGE;
  game->bonus_count = 0;
  const struct snake_cell bonus[] = {{2, 2}, {3, 2}, {4, 2}, {5, 2}, {6, 2}};
  for (size_t i = 0; i < sizeof bonus / sizeof bonus[0]; i++) {
    game->bonus[game->bonus_count++] = bonus[i];
  }
  struct snake_rival *rival = &game->rivals[0];
  rival->state = SNAKE_RIVAL_ACTIVE;
  rival->length = 4;
  for (int i = 0; i < rival->length; i++) {
    rival->body[i] = (struct snake_cell){(int8_t)(18 - i), 10};
  }
  game->rivals[1].state = SNAKE_RIVAL_WARNING;
  game->rivals[1].entry = (struct snake_cell){23, 3};
  game->wait_ms = 100000;
  snake_board_advance(REFRESH_MS);
  snake_board_draw(&capture->frame, REFRESH_MS);
  shot(capture, "details-jaws-1");
  game->wait_ms = 0;
  snake_board_advance(game->step_ms);
  game->wait_ms = 100000;
  snake_board_draw(&capture->frame, 0);
  shot(capture, "details-jaws-2");
  step_into(capture, game, 0, "details-eat", 80);
  step_into(capture, game, 1, "details-bonus", game->step_ms + 80);
  chomp_frames(capture, game);
}

static void chomp_frames(struct capture *capture, struct snake_game *game) {
  static const int moments_ms[] = {20, 50, 90, 130, 165, 200, 260, 320, 400};
  const struct snake_cell head = game->body[0];
  game->food = (struct snake_cell){(int8_t)(head.x + 1), head.y};
  game->wait_ms = 0;
  snake_board_advance(game->step_ms);
  int spent = 0;
  char place[NAME_LIMIT];
  for (size_t i = 0; i < sizeof moments_ms / sizeof moments_ms[0]; i++) {
    snake_board_advance(moments_ms[i] - spent);
    spent = moments_ms[i];
    snake_board_draw(&capture->frame, 0);
    snprintf(place, sizeof place, "details-chomp-%03d", moments_ms[i]);
    shot(capture, place);
  }
}

static void step_into(struct capture *capture, struct snake_game *game, int bonus,
  const char *place, int after_ms) {
  const struct snake_cell head = game->body[0];
  const struct snake_cell ahead = {(int8_t)(head.x + 1), head.y};
  if (bonus) game->bonus[0] = ahead;
  else game->food = ahead;
  game->wait_ms = 0;
  snake_board_advance(game->step_ms);
  snake_board_advance(after_ms);
  snake_board_draw(&capture->frame, after_ms);
  game->wait_ms = 100000;
  shot(capture, place);
}

static void snake_chomp_clip(struct capture *capture) {
  snake_board_restart(CLIP_SEED);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  for (int i = 0; i < 60; i++) timed_snake_step(capture, 0);
  struct snake_game *game = snake_board_stage();
  char name[NAME_LIMIT];
  int eats_before_turn = -1;
  for (int i = 0; i < CHOMP_CLIP_FRAMES; i++) {
    if (i == CHOMP_CLIP_MEAL_FRAMES) eats_before_turn = game->foods_eaten;
    if (eats_before_turn >= 0 && game->foods_eaten > eats_before_turn) {
      snake_board_turn(SNAKE_DOWN);
      eats_before_turn = -1;
    }
    if (i % CHOMP_CLIP_MEAL_FRAMES == 0 && i < 2 * CHOMP_CLIP_MEAL_FRAMES) {
      const struct snake_cell head = game->body[0];
      const struct snake_cell neck = game->body[1];
      game->food = (struct snake_cell){(int8_t)(2 * head.x - neck.x),
        (int8_t)(2 * head.y - neck.y)};
    }
    snake_board_advance(CHOMP_CLIP_FRAME_MS);
    snake_board_draw(&capture->frame, CHOMP_CLIP_FRAME_MS);
    snprintf(name, sizeof name, "snake-chomp-%s-%04d", capture->look, i);
    save_png(capture, name, 1);
  }
}

static void snake_entry_clip(struct capture *capture) {
  snake_board_restart(CLIP_SEED);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  for (int i = 0; i < 40; i++) timed_snake_step(capture, 1);
  snake_board_stage()->foods_eaten = ENTRY_FOODS;
  char name[NAME_LIMIT];
  int entered = -1;
  for (int i = 0; i < ENTRY_CLIP_FRAMES; i++) {
    capture->times[i] = timed_snake_step(capture, 1);
    if (entered < 0 && snake_board_game()->rivals[0].state == SNAKE_RIVAL_ACTIVE) entered = i;
    snprintf(name, sizeof name, "snake-entry-%s-%04d", capture->look, i);
    save_png(capture, name, 1);
  }
  printf("SNAKE ENTRY FRAME=%d\n", entered);
  report(capture, "entry", ENTRY_CLIP_FRAMES);
}

static void snake_turns_clip(struct capture *capture) {
  static const enum snake_direction turns[] = {SNAKE_DOWN, SNAKE_RIGHT, SNAKE_UP, SNAKE_RIGHT,
    SNAKE_DOWN, SNAKE_LEFT};
  snake_board_restart(CLIP_SEED);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  for (int i = 0; i < 60; i++) timed_snake_step(capture, 0);
  struct snake_game *game = snake_board_stage();
  game->food = (struct snake_cell){0, 0};
  game->growth = 3;
  char name[NAME_LIMIT];
  for (int i = 0; i < TURN_CLIP_FRAMES; i++) {
    const int turn = i / TURN_EVERY_FRAMES;
    if (i % TURN_EVERY_FRAMES == 0 && turn < (int)(sizeof turns / sizeof turns[0])) {
      snake_board_turn(turns[turn]);
    }
    snake_board_advance(CHOMP_CLIP_FRAME_MS);
    snake_board_draw(&capture->frame, CHOMP_CLIP_FRAME_MS);
    snprintf(name, sizeof name, "snake-turns-%s-%04d", capture->look, i);
    save_png(capture, name, 1);
  }
}

static void snake_bump_clip(struct capture *capture) {
  snake_board_restart(CLIP_SEED);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  for (int i = 0; i < 60; i++) timed_snake_step(capture, 0);
  struct snake_game *game = snake_board_stage();
  for (int i = 0; i < 5; i++) {
    game->body[i] = (struct snake_cell){(int8_t)(SNAKE_COLUMNS - 3 - i), BUMP_ROW};
  }
  game->length = 5;
  game->growth = 0;
  game->heading = SNAKE_RIGHT;
  game->turn_count = 0;
  game->food = (struct snake_cell){3, 10};
  game->bonus_count = 0;
  for (int r = 0; r < SNAKE_RIVALS; r++) game->rivals[r].state = SNAKE_RIVAL_ABSENT;
  game->bumper = (struct snake_cell){14, 9};
  game->bumper_steps = SNAKE_BUMPER_BLINK_STEPS + 2;
  game->wait_ms = 0;
  game->pending_ms = 0;
  game->bump_ms = 0;
  game->step_ms = 200;
  game->fence = (struct snake_fence){.sides = SNAKE_SIDES_ALL, .gems = SNAKE_CELLS,
    .gems_left = SNAKE_CELLS};
  char name[NAME_LIMIT];
  for (int i = 0; i < BUMP_CLIP_FRAMES; i++) {
    snake_board_advance(CHOMP_CLIP_FRAME_MS);
    snake_board_draw(&capture->frame, CHOMP_CLIP_FRAME_MS);
    snprintf(name, sizeof name, "snake-bump-%s-%04d", capture->look, i);
    save_png(capture, name, 1);
    if (game->bump_ms) printf("SNAKE BUMP FRAME=%d HELD_MS=%d\n", i, game->bump_ms);
  }
}

static void snake_rival_clip(struct capture *capture) {
  snake_board_restart(CLIP_SEED);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  for (int i = 0; i < 60; i++) timed_snake_step(capture, 0);
  struct snake_game *game = snake_board_stage();
  for (int i = 0; i < game->length; i++) game->body[i] = (struct snake_cell){(int8_t)(6 - i), 2};
  game->heading = SNAKE_RIGHT;
  game->turn_count = 0;
  game->food = (struct snake_cell){1, RIVAL_CLIP_ROW};
  game->bonus_count = 0;
  game->step_ms = 200;
  game->wait_ms = 0;
  game->pending_ms = 0;
  game->rival_pending_ms = 0;
  struct snake_rival *rival = &game->rivals[0];
  for (int i = 0; i < 5; i++) {
    rival->body[i] = (struct snake_cell){(int8_t)(SNAKE_COLUMNS - 3 + i - 2), RIVAL_CLIP_ROW};
  }
  rival->length = 5;
  rival->growth = 0;
  rival->heading = SNAKE_LEFT;
  rival->state = SNAKE_RIVAL_ACTIVE;
  game->rivals[1].state = SNAKE_RIVAL_ABSENT;
  save_rival_frames(capture, "rival", RIVAL_CLIP_STEPS);
}

static void snake_seam_clip(struct capture *capture) {
  snake_board_restart(CLIP_SEED);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  for (int i = 0; i < 60; i++) timed_snake_step(capture, 0);
  struct snake_game *game = snake_board_stage();
  for (int i = 0; i < game->length; i++) game->body[i] = (struct snake_cell){(int8_t)(6 - i), 6};
  game->heading = SNAKE_RIGHT;
  game->turn_count = 0;
  game->food = (struct snake_cell){SNAKE_COLUMNS - 3, SNAKE_ROWS - 2};
  game->bonus_count = 0;
  game->step_ms = 200;
  game->wait_ms = 0;
  game->pending_ms = 0;
  game->rival_pending_ms = 0;
  struct snake_rival *rival = &game->rivals[0];
  for (int i = 0; i < 6; i++) rival->body[i] = (struct snake_cell){(int8_t)(1 + i), 1};
  rival->length = 6;
  rival->growth = 0;
  rival->heading = SNAKE_LEFT;
  rival->state = SNAKE_RIVAL_ACTIVE;
  rival->mood = SNAKE_RIVAL_CAREFUL;
  rival->alert_steps = SNAKE_CELLS;
  game->rivals[1].state = SNAKE_RIVAL_ABSENT;
  save_rival_frames(capture, "seam", RIVAL_CLIP_STEPS);
}

static void save_rival_frames(struct capture *capture, const char *scene, int steps) {
  const struct snake_game *game = snake_board_game();
  const int frames = steps * snake_rival_step_ms(game) / CHOMP_CLIP_FRAME_MS;
  char name[NAME_LIMIT];
  for (int i = 0; i < frames; i++) {
    const struct snake_cell head = game->rivals[0].body[0];
    snake_board_advance(CHOMP_CLIP_FRAME_MS);
    snake_board_draw(&capture->frame, CHOMP_CLIP_FRAME_MS);
    snprintf(name, sizeof name, "snake-%s-%s-%04d", scene, capture->look, i);
    save_png(capture, name, 1);
    const struct snake_cell now = game->rivals[0].body[0];
    if (now.x != head.x || now.y != head.y) printf("SNAKE RIVAL STEP FRAME=%d\n", i);
  }
}

static void snake_clip(struct capture *capture) {
  snake_board_restart(CLIP_SEED);
  snake_board_draw(&capture->frame, 0);
  snake_board_wait_for_art();
  char name[NAME_LIMIT];
  for (int i = 0; i < CLIP_FRAMES; i++) {
    capture->times[i] = timed_snake_step(capture, i < CLIP_STEER_FRAMES);
    snprintf(name, sizeof name, "snake-clip-%s-%04d", capture->look, i);
    save_png(capture, name, 1);
  }
  report(capture, "clip", CLIP_FRAMES);
}

static void steer_snake(void) {
  const int turn = snake_autopilot_turn(snake_board_game());
  if (turn != AUTOPILOT_NO_TURN) snake_board_turn((enum snake_direction)turn);
}

static uint32_t timed_snake_step(struct capture *capture, int steer) {
  if (steer) steer_snake();
  const uint64_t started = now_us();
  snake_board_advance(REFRESH_MS);
  snake_board_draw(&capture->frame, REFRESH_MS);
  return (uint32_t)(now_us() - started);
}

static int capture_bricks(struct capture *capture, int clip) {
  if (clip == 2) bricks_breaks(capture);
  else if (clip) bricks_clip(capture);
  else bricks_scenes(capture);
  return 0;
}

static void bricks_breaks(struct capture *capture) {
  static const int bricks[SLOW_BREAKS] = {13, 12, 4};
  bricks_board_restart();
  bricks_board_draw(&capture->frame, 0);
  bricks_board_wait_for_art();
  struct bricks_game *game = bricks_board_stage();
  game->wall_ms = 0;
  for (int i = 0; i < 40; i++) bricks_board_draw(&capture->frame, 20);
  char name[NAME_LIMIT];
  int shown = 0;
  for (int b = 0; b < SLOW_BREAKS; b++) {
    const int index = bricks[b];
    if (game->kinds[index] == BRICKS_YELLOW) {
      game->hits_left[index] = 1;
      bricks_board_draw(&capture->frame, SLOW_STEP_MS);
    }
    game->kinds[index] = BRICKS_EMPTY;
    game->hits_left[index] = 0;
    for (int i = 0; i < SLOW_BREAK_FRAMES; i++) {
      const uint64_t started = now_us();
      bricks_board_draw(&capture->frame, SLOW_STEP_MS);
      capture->times[shown] = (uint32_t)(now_us() - started);
      snprintf(name, sizeof name, "bricks-breaks-%s-%04d", capture->look, shown++);
      save_png(capture, name, 1);
    }
  }
  report(capture, "breaks", shown);
}

static void bricks_scenes(struct capture *capture) {
  for (int wall = 0; wall < BRICKS_ART_WALLS; wall++) bricks_wall(capture, wall);
  bricks_details(capture);
}

static void bricks_wall(struct capture *capture, int wall) {
  bricks_board_restart();
  bricks_board_stage()->walls_cleared = wall;
  bricks_board_draw(&capture->frame, 0);
  bricks_board_wait_for_art();
  char place[NAME_LIMIT];
  for (int i = 0; i < PLAY_FRAMES; i++) {
    struct bricks_game *game = bricks_board_stage();
    game->lives = BRICKS_LIVES;
    capture->times[i] = timed_bricks_step(capture, i);
    if (i != 12 && (i + 1) % SHOT_EVERY) continue;
    snprintf(place, sizeof place, "wall%d-%03d", wall + 1, i + 1);
    shot(capture, place);
  }
  snprintf(place, sizeof place, "wall%d", wall + 1);
  report(capture, place, PLAY_FRAMES);
}

static void bricks_details(struct capture *capture) {
  bricks_board_restart();
  bricks_board_draw(&capture->frame, 0);
  bricks_board_wait_for_art();
  for (int i = 0; i < 80; i++) timed_bricks_step(capture, i);
  struct bricks_game *game = bricks_board_stage();
  game->paddle_width = BRICKS_WIDE_PADDLE_WIDTH;
  game->paddle_target = game->paddle_x = (BRICKS_WIDTH - game->paddle_width) / 2;
  bricks_board_draw(&capture->frame, 0);
  shot(capture, "details-wide-paddle");
  game->kinds[0] = BRICKS_YELLOW;
  game->hits_left[0] = 1;
  bricks_board_advance(REFRESH_MS);
  bricks_board_draw(&capture->frame, REFRESH_MS);
  game->kinds[1] = BRICKS_YELLOW;
  game->hits_left[1] = 2;
  bricks_board_draw(&capture->frame, 0);
  game->hits_left[1] = 1;
  game->kinds[0] = BRICKS_EMPTY;
  game->hits_left[0] = 0;
  bricks_board_draw(&capture->frame, 40);
  shot(capture, "details-pop");
  bricks_board_draw(&capture->frame, 120);
  shot(capture, "details-burst");
  game->over = 1;
  game->won = 1;
  bricks_board_next_round();
  for (int i = 0; i < 12; i++) timed_bricks_step(capture, i);
  shot(capture, "details-next-round");
}

static void bricks_clip(struct capture *capture) {
  bricks_board_restart();
  bricks_board_draw(&capture->frame, 0);
  bricks_board_wait_for_art();
  char name[NAME_LIMIT];
  for (int i = 0; i < CLIP_FRAMES; i++) {
    capture->times[i] = timed_bricks_step(capture, i);
    snprintf(name, sizeof name, "bricks-clip-%s-%04d", capture->look, i);
    save_png(capture, name, 1);
  }
  report(capture, "clip", CLIP_FRAMES);
}

static void steer_bricks(int frame) {
  if (frame % STEER_EVERY) return;
  const int direction = bricks_autopilot_direction(bricks_board_game());
  if (direction) bricks_board_press(direction, 0);
}

static uint32_t timed_bricks_step(struct capture *capture, int frame) {
  steer_bricks(frame);
  const uint64_t started = now_us();
  bricks_board_advance(REFRESH_MS);
  bricks_board_draw(&capture->frame, REFRESH_MS);
  return (uint32_t)(now_us() - started);
}

static void report(const struct capture *capture, const char *place, int frames) {
  static uint32_t sorted[PLAY_FRAMES + CLIP_FRAMES];
  memcpy(sorted, capture->times, (size_t)frames * sizeof sorted[0]);
  uint64_t total = 0;
  for (int i = 0; i < frames; i++) total += sorted[i];
  qsort(sorted, (size_t)frames, sizeof sorted[0], ascending);
  printf("BOARD CAPTURE SCENE=game:%s-sprites LOOK=%s WIDTH=%d HEIGHT=%d PLACE=%s FRAMES=%d "
    "RENDER_US_MEAN=%llu RENDER_US_P95=%u RENDER_US_MAX=%u\n", capture->game, capture->look,
    capture->frame.width, capture->frame.height, place, frames,
    (unsigned long long)(total / (uint64_t)frames), sorted[(frames * 95 + 99) / 100 - 1],
    sorted[frames - 1]);
}

static void shot(const struct capture *capture, const char *place) {
  char name[NAME_LIMIT];
  snprintf(name, sizeof name, "%s-sprites-%s-%dp-%s", capture->game, capture->look,
    capture->ui_height, place);
  save_png(capture, name, 0);
}

static void save_png(const struct capture *capture, const char *name, int quiet) {
  const struct sprite_frame *frame = &capture->frame;
  const size_t count = (size_t)frame->width * (size_t)frame->height;
  unsigned char *rgba = malloc(count * 4);
  if (!rgba) return;
  for (size_t i = 0; i < count; i++) {
    const uint32_t pixel = frame->pixels[i];
    rgba[i * 4] = (unsigned char)(pixel >> 16);
    rgba[i * 4 + 1] = (unsigned char)(pixel >> 8);
    rgba[i * 4 + 2] = (unsigned char)pixel;
    rgba[i * 4 + 3] = 0xff;
  }
  char path[PATH_LIMIT];
  snprintf(path, sizeof path, "%s/%s.png", capture->folder, name);
  if (!lodepng_encode32_file(path, rgba, (unsigned)frame->width, (unsigned)frame->height)) {
    if (!quiet) printf("%s\n", path);
  }
  free(rgba);
}

static uint64_t now_us(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * 1000000u + (uint64_t)now.tv_nsec / 1000u;
}

static int ascending(const void *a, const void *b) {
  const uint32_t left = *(const uint32_t *)a;
  const uint32_t right = *(const uint32_t *)b;
  return (left > right) - (left < right);
}
