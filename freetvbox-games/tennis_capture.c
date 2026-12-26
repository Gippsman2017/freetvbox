#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "game_art_pack_files.h"
#include "lodepng/lodepng.h"
#include "sprite_core.h"
#include "tennis_board.h"

#define REFRESH_MS 20
#define WARM_FRAMES 100
#define TIMED_FRAMES 250
#define CLIP_FRAMES 750
#define PATH_LIMIT 512
#define NAME_LIMIT 96
#define SMASH_EVERY 3
#define SWING_LEAD 70.0f
#define NO_RALLY (-1)
#define OBJECT_FRAMES 6000
#define OBJECT_LAG_FRAMES 6
#define OBJECTS 4
#define SHOT_SCENES 5
#define SHOT_FRAMES 80
#define SHOT_FAR_PADDLE 470.0f

struct shot_scene {
  const char *name;
  struct tennis_ball ball;
};

struct capture {
  const char *folder;
  const char *look;
  struct sprite_frame frame;
  uint32_t times[CLIP_FRAMES];
  int ui_height;
  int last_rally;
  unsigned events;
};

static int play_matches(struct capture *capture);
static void play_match(struct capture *capture, int match);
static int play_clip(struct capture *capture);
static void print_events(int frame, unsigned events);
static int play_objects(struct capture *capture);
static int play_shots(struct capture *capture);
static void play_shot(struct capture *capture, const struct shot_scene *scene);
static int object_seen(unsigned events, int point_before, const struct tennis_game *game,
  int object);
static uint32_t timed_step(struct capture *capture, int keep_playing);
static void steer(struct capture *capture);
static const struct tennis_ball *incoming_ball(const struct tennis_game *game);
static void keep_match_going(void);
static void report(const struct capture *capture, const char *place, int frames);
static void save_png(const struct capture *capture, const char *name, int quiet);
static uint64_t now_us(void);
static int ascending(const void *a, const void *b);

int main(int argc, char **argv) {
  if (argc < 6) {
    fprintf(stderr, "usage: tennis-capture <folder> <width> <height> <plain|art> <matches|clip>\n");
    return 64;
  }
  const int width = atoi(argv[2]);
  const int height = atoi(argv[3]);
  const int plain = !strcmp(argv[4], "plain");
  static struct capture capture;
  capture = (struct capture){argv[1], plain ? "plain" : "art",
    {calloc((size_t)width * (size_t)height, sizeof(uint32_t)), width, height, width}, {0},
    height * 4 / 3, NO_RALLY, 0};
  const uint64_t load_started = now_us();
  const int failed = tennis_board_start(width, height, plain ? NULL : GAME_ART_PACK_HOST_DIRECTORY);
  if (failed || !capture.frame.pixels) return 1;
  printf("TENNIS CAPTURE LOAD_US=%llu ART=%d\n", (unsigned long long)(now_us() - load_started),
    tennis_board_has_art());
  if (!plain && !tennis_board_has_art()) return 1;
  const int status = !strcmp(argv[5], "clip") ? play_clip(&capture)
    : !strcmp(argv[5], "objects") ? play_objects(&capture)
    : !strcmp(argv[5], "shots") ? play_shots(&capture) : play_matches(&capture);
  tennis_board_stop();
  free(capture.frame.pixels);
  return status;
}

static int play_matches(struct capture *capture) {
  for (int match = 1; match <= TENNIS_COURTS; match++) play_match(capture, match);
  return 0;
}

static void play_match(struct capture *capture, int match) {
  tennis_board_restart();
  tennis_board_wait_for_art();
  capture->last_rally = NO_RALLY;
  uint64_t ground_us = 0;
  for (int stage = 1; stage < match; stage++) {
    const uint64_t started = now_us();
    tennis_board_next_match();
    tennis_board_wait_for_art();
    ground_us = now_us() - started;
  }
  printf("TENNIS CAPTURE MATCH=%d GROUND_US=%llu\n", match, (unsigned long long)ground_us);
  for (int i = 0; i < WARM_FRAMES; i++) timed_step(capture, 1);
  for (int i = 0; i < TIMED_FRAMES; i++) capture->times[i] = timed_step(capture, 1);
  char name[NAME_LIMIT];
  snprintf(name, sizeof name, "tennis-sprites-%s-%dp-match-%d", capture->look, capture->ui_height,
    match);
  save_png(capture, name, 0);
  char place[NAME_LIMIT];
  snprintf(place, sizeof place, "match-%d", match);
  report(capture, place, TIMED_FRAMES);
}

static void print_events(int frame, unsigned events) {
  const struct tennis_game *game = tennis_board_stage();
  printf("TENNIS CLIP_EVENTS FRAME=%d EVENTS=%u PLAYER=%d COMPUTER=%d LAST_POINT=%d LAST_HIT=%d "
    "WINNER=%d\n", frame, events, game->scores[TENNIS_PLAYER], game->scores[TENNIS_COMPUTER],
    game->last_point, game->last_hit, game->winner);
}

static int play_clip(struct capture *capture) {
  tennis_board_restart();
  capture->last_rally = NO_RALLY;
  char name[NAME_LIMIT];
  for (int i = 0; i < CLIP_FRAMES; i++) {
    capture->times[i] = timed_step(capture, 0);
    if (capture->events) print_events(i, capture->events);
    snprintf(name, sizeof name, "tennis-clip-%s-%04d", capture->look, i);
    save_png(capture, name, 1);
  }
  report(capture, "clip", CLIP_FRAMES);
  return 0;
}

static int play_objects(struct capture *capture) {
  static const char *const names[OBJECTS] = {"smash", "slice", "point", "dust"};
  int due[OBJECTS] = {-1, -1, -1, -1};
  int saved = 0;
  tennis_board_restart();
  capture->last_rally = NO_RALLY;
  for (int i = 0; i < OBJECT_FRAMES && saved < OBJECTS; i++) {
    struct tennis_game *game = tennis_board_stage();
    game->over = 0;
    const int point_before = game->scores[TENNIS_PLAYER];
    steer(capture);
    const unsigned events = tennis_board_advance(REFRESH_MS);
    tennis_board_draw(&capture->frame, REFRESH_MS);
    for (int object = 0; object < OBJECTS; object++) {
      if (due[object] < 0 && object_seen(events, point_before, game, object)) {
        due[object] = i + OBJECT_LAG_FRAMES;
      }
      if (due[object] != i) continue;
      char name[NAME_LIMIT];
      snprintf(name, sizeof name, "tennis-objects-%s-%dp-%s", capture->look, capture->ui_height,
        names[object]);
      save_png(capture, name, 0);
      saved++;
    }
    if (game->scores[TENNIS_PLAYER] >= TENNIS_WINNING_SCORE - 1) game->scores[TENNIS_PLAYER] = 0;
    if (game->scores[TENNIS_COMPUTER] >= TENNIS_WINNING_SCORE - 1) {
      game->scores[TENNIS_COMPUTER] = 0;
    }
  }
  return saved != OBJECTS;
}

static int play_shots(struct capture *capture) {
  static const struct shot_scene scenes[SHOT_SCENES] = {
    {"slice", {.x = 60, .y = 430, .speed_x = 640, .speed_y = -40, .curve_direction = -1}},
    {"smash", {.x = 60, .y = 120, .speed_x = 1250, .speed_y = 260, .power = 1}},
    {"point", {.x = 640, .y = 140, .speed_x = 700, .speed_y = 150}},
    {"slow", {.x = 60, .y = 300, .speed_x = 380, .speed_y = -20, .curve_direction = 1}},
    {"curved-smash", {.x = 60, .y = 470, .speed_x = 1050, .speed_y = -380, .power = 1,
      .curve_direction = -1}},
  };
  for (int i = 0; i < SHOT_SCENES; i++) play_shot(capture, &scenes[i]);
  return 0;
}

static void play_shot(struct capture *capture, const struct shot_scene *scene) {
  tennis_board_restart();
  struct tennis_game *game = tennis_board_stage();
  game->ball_count = 1;
  game->balls[0] = scene->ball;
  game->balls[0].flat_speed = hypotf(scene->ball.speed_x, scene->ball.speed_y);
  game->balls[0].flight_ms = 0;
  char name[NAME_LIMIT];
  for (int i = 0; i < SHOT_FRAMES; i++) {
    game->computer_y = scene->ball.y > TENNIS_HEIGHT / 2 ? 0 : SHOT_FAR_PADDLE;
    game->player_y = scene->ball.y > TENNIS_HEIGHT / 2 ? SHOT_FAR_PADDLE : 0;
    game->scores[TENNIS_PLAYER] = 0;
    game->scores[TENNIS_COMPUTER] = 0;
    game->over = 0;
    capture->times[i] = timed_step(capture, 0);
    snprintf(name, sizeof name, "tennis-shots-%s-%dp-%s-%03d", capture->look, capture->ui_height,
      scene->name, i);
    save_png(capture, name, 1);
    printf("TENNIS SHOT PLACE=%s FRAME=%d X=%.1f Y=%.1f\n", scene->name, i, game->balls[0].x,
      game->balls[0].y);
  }
  report(capture, scene->name, SHOT_FRAMES);
}

static int object_seen(unsigned events, int point_before, const struct tennis_game *game,
  int object) {
  if (object == 0) return (events & TENNIS_BOARD_EVENT(TENNIS_SMASH)) != 0;
  if (object == 2) return game->scores[TENNIS_PLAYER] > point_before;
  if (object == 3) return (events & TENNIS_BOARD_EVENT(TENNIS_SERVE)) != 0;
  for (int i = 0; i < game->ball_count; i++) {
    const struct tennis_ball *ball = &game->balls[i];
    const int curving = ball->curve_direction && tennis_ball_in_play(ball);
    if (!ball->power && curving && ball->x > TENNIS_WIDTH / 3) return 1;
  }
  return 0;
}

static uint32_t timed_step(struct capture *capture, int keep_playing) {
  if (keep_playing) keep_match_going();
  steer(capture);
  const uint64_t started = now_us();
  capture->events = tennis_board_advance(REFRESH_MS);
  tennis_board_draw(&capture->frame, REFRESH_MS);
  return (uint32_t)(now_us() - started);
}

static void steer(struct capture *capture) {
  struct tennis_game *game = tennis_board_stage();
  const struct tennis_ball *ball = incoming_ball(game);
  if (!ball) return;
  const float offset = ball->rally / 2 % 2 ? 24.0f : -30.0f;
  const float wanted = ball->y + TENNIS_BALL_SIZE / 2 - TENNIS_PADDLE_HEIGHT / 2 + offset;
  game->player_target = fminf(fmaxf(wanted, 0), tennis_travel());
  const float face = TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH;
  const int smash_turn = ball->rally % SMASH_EVERY == 1;
  if (!smash_turn || ball->rally == capture->last_rally || ball->x - face > SWING_LEAD) return;
  tennis_board_swing();
  capture->last_rally = ball->rally;
}

static const struct tennis_ball *incoming_ball(const struct tennis_game *game) {
  const struct tennis_ball *nearest = NULL;
  for (int i = 0; i < game->ball_count; i++) {
    const struct tennis_ball *ball = &game->balls[i];
    if (!tennis_ball_in_play(ball) || ball->speed_x >= 0) continue;
    if (!nearest || ball->x < nearest->x) nearest = ball;
  }
  return nearest;
}

static void keep_match_going(void) {
  struct tennis_game *game = tennis_board_stage();
  game->scores[TENNIS_PLAYER] = 0;
  game->scores[TENNIS_COMPUTER] = 0;
  game->over = 0;
}

static void report(const struct capture *capture, const char *place, int frames) {
  static uint32_t sorted[CLIP_FRAMES];
  memcpy(sorted, capture->times, (size_t)frames * sizeof sorted[0]);
  uint64_t total = 0;
  for (int i = 0; i < frames; i++) total += sorted[i];
  qsort(sorted, (size_t)frames, sizeof sorted[0], ascending);
  printf("BOARD CAPTURE SCENE=game:tennis-sprites LOOK=%s WIDTH=%d HEIGHT=%d PLACE=%s FRAMES=%d "
    "RENDER_US_MEAN=%llu RENDER_US_P95=%u RENDER_US_MAX=%u\n", capture->look, capture->frame.width,
    capture->frame.height, place, frames, (unsigned long long)(total / (uint64_t)frames),
    sorted[(frames * 95 + 99) / 100 - 1], sorted[frames - 1]);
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
