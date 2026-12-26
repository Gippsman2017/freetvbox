#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "board_art.h"
#include "game_art_pack_files.h"
#include "golf_board.h"
#include "lodepng/lodepng.h"
#include "sprite_core.h"
#include "tests/golf_shots.h"

#define REFRESH_MS 20
#define AIM_FRAMES 25
#define ROLL_SHOWN_FRAMES 22
#define HOLED_SHOWN_FRAMES 30
#define CARD_SHOWN_MS 1400
#define TIMED_LIMIT 4096
#define STEP_LIMIT 3000
#define PATH_LIMIT 512
#define NAME_LIMIT 96
#define CLIP_FIRST_HOLE 16
#define PROOF_HOLES 5
#define EFFECT_SHOTS 6
#define SETTLE_MS 2400
#define WATER_AIM_SHARE 0.9f

struct capture {
  const char *folder;
  const char *look;
  struct sprite_frame frame;
  uint32_t times[TIMED_LIMIT];
  int timed;
  uint32_t composites[PROOF_HOLES];
  int ui_height;
  int clip;
  int clip_frames;
  const char *clip_name;
};

enum effect_target { AIM_AT_SAND, AIM_AT_WATER, AIM_PLANNED, AIM_STRAIGHT };

struct effect_shot {
  const char *name;
  int hole;
  enum effect_target target;
  int notch;
};

static const int proof_holes[PROOF_HOLES] = {6, 12, 15, 16, 17};
static const struct effect_shot effect_shots[EFFECT_SHOTS] = {
  {"roll", 6, AIM_STRAIGHT, 22},
  {"sand", 7, AIM_AT_SAND, 17},
  {"sand-far", 4, AIM_AT_SAND, 36},
  {"water", 10, AIM_AT_WATER, 24},
  {"rails", 9, AIM_PLANNED, 0},
  {"holed", 6, AIM_PLANNED, 0},
};

static int play_holes(struct capture *capture);
static int show_every_hole(struct capture *capture);
static void play_hole(struct capture *capture, int hole, int proof);
static int play_clip(struct capture *capture);
static int play_effects(struct capture *capture);
static void play_effect(struct capture *capture, const struct effect_shot *shot);
static int effect_aim(const struct effect_shot *shot);
static int aim_at(struct golf_zone zone);
static void play_shots(struct capture *capture, int hole, const char *prefix);
static void wait_for_notch(struct capture *capture, int notch);
static void step_until_still(struct capture *capture, const char *prefix);
static void step_for(struct capture *capture, int ms);
static uint32_t step(struct capture *capture);
static void print_events(const struct capture *capture, unsigned events);
static void save_named(struct capture *capture, const char *prefix, const char *moment);
static void list_objects(const struct capture *capture, int hole);
static void list_object(const struct capture *capture, int hole, const char *source, float x,
  float y);
static void report(const struct capture *capture, const char *place);
static void save_png(const struct capture *capture, const char *name, int quiet);
static uint64_t now_us(void);
static int ascending(const void *a, const void *b);

int main(int argc, char **argv) {
  if (argc < 6) {
    fprintf(stderr,
      "usage: golf-capture <folder> <width> <height> <plain|art> <holes|every|clip|effects>\n");
    return 64;
  }
  const int width = atoi(argv[2]);
  const int height = atoi(argv[3]);
  const int plain = !strcmp(argv[4], "plain");
  static struct capture capture;
  capture = (struct capture){argv[1], plain ? "plain" : "art",
    {calloc((size_t)width * (size_t)height, sizeof(uint32_t)), width, height, width}, {0}, 0,
    {0}, height * 4 / 3, !strcmp(argv[5], "clip"), 0, "golf-clip"};
  const uint64_t load_started = now_us();
  struct golf_art_files art;
  const int complete = !board_art_read_golf(plain ? NULL : GAME_ART_PACK_HOST_DIRECTORY, &art);
  const int failed = golf_board_start(width, height, complete ? &art : NULL);
  board_art_free_golf(&art);
  if (failed || !capture.frame.pixels) return 1;
  printf("GOLF CAPTURE LOAD_US=%llu ART=%d\n", (unsigned long long)(now_us() - load_started),
    golf_board_has_art());
  if (!plain && !golf_board_has_art()) return 1;
  golf_board_restart();
  const int every = !strcmp(argv[5], "every");
  const int effects = !strcmp(argv[5], "effects");
  const int status = effects ? play_effects(&capture) : capture.clip ? play_clip(&capture)
    : every ? show_every_hole(&capture) : play_holes(&capture);
  golf_board_stop();
  free(capture.frame.pixels);
  return status;
}

static int play_holes(struct capture *capture) {
  for (int i = 0; i < PROOF_HOLES; i++) play_hole(capture, proof_holes[i], i);
  report(capture, "proof-holes");
  uint32_t most = 0;
  for (int i = 0; i < PROOF_HOLES; i++) {
    printf("BOARD CAPTURE SCENE=game:golf-sprites LOOK=%s WIDTH=%d HOLE=%d COMPOSITE_US=%u\n",
      capture->look, capture->frame.width, proof_holes[i] + 1, capture->composites[i]);
    most = capture->composites[i] > most ? capture->composites[i] : most;
  }
  printf("BOARD CAPTURE SCENE=game:golf-sprites LOOK=%s WIDTH=%d COMPOSITE_US_MAX=%u\n",
    capture->look, capture->frame.width, most);
  return 0;
}

static void play_hole(struct capture *capture, int hole, int proof) {
  char prefix[NAME_LIMIT];
  snprintf(prefix, sizeof prefix, "golf-sprites-%s-%dp-hole-%02d", capture->look,
    capture->ui_height, hole + 1);
  golf_board_start_hole(hole);
  golf_board_draw(&capture->frame, 0);
  capture->composites[proof] = golf_board_composite_us();
  for (int i = 0; i < AIM_FRAMES; i++) {
    capture->times[capture->timed++ % TIMED_LIMIT] = step(capture);
  }
  save_named(capture, prefix, "aim");
  list_objects(capture, hole);
  play_shots(capture, hole, prefix);
  step_for(capture, HOLED_SHOWN_FRAMES * REFRESH_MS);
  save_named(capture, prefix, "holed");
  for (int i = 0; i < STEP_LIMIT && golf_board_game()->phase == GOLF_HOLE_DONE; i++) {
    step(capture);
  }
  if (golf_board_game()->phase != GOLF_PROGRESS) return;
  step_for(capture, CARD_SHOWN_MS);
  save_named(capture, prefix, "scorecard");
}

static int show_every_hole(struct capture *capture) {
  char prefix[NAME_LIMIT];
  golf_board_restart();
  golf_board_draw(&capture->frame, 0);
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    snprintf(prefix, sizeof prefix, "golf-sprites-%s-%dp-hole-%02d", capture->look,
      capture->ui_height, hole + 1);
    step_for(capture, AIM_FRAMES * REFRESH_MS);
    save_named(capture, prefix, "aim");
    play_shots(capture, hole, NULL);
    for (int i = 0; i < STEP_LIMIT && golf_board_game()->phase == GOLF_HOLE_DONE; i++) {
      step(capture);
    }
    if (golf_board_game()->phase != GOLF_PROGRESS) break;
    step_for(capture, CARD_SHOWN_MS);
    if (hole == GOLF_HOLES - 2) save_named(capture, prefix, "round-scorecard");
    golf_board_press();
    golf_board_draw(&capture->frame, 0);
  }
  return 0;
}

static int play_clip(struct capture *capture) {
  golf_board_announcer(1);
  golf_board_start_hole(CLIP_FIRST_HOLE);
  golf_board_draw(&capture->frame, 0);
  for (int hole = CLIP_FIRST_HOLE; hole < GOLF_HOLES; hole++) {
    step_for(capture, AIM_FRAMES * REFRESH_MS);
    play_shots(capture, hole, NULL);
    for (int i = 0; i < STEP_LIMIT && golf_board_game()->phase == GOLF_HOLE_DONE; i++) {
      step(capture);
    }
    if (golf_board_game()->phase != GOLF_PROGRESS) break;
    step_for(capture, CARD_SHOWN_MS);
    golf_board_press();
  }
  step_for(capture, CARD_SHOWN_MS);
  report(capture, "clip");
  return 0;
}

static int play_effects(struct capture *capture) {
  for (int i = 0; i < EFFECT_SHOTS; i++) play_effect(capture, &effect_shots[i]);
  report(capture, "effects");
  return 0;
}

static void play_effect(struct capture *capture, const struct effect_shot *shot) {
  char name[NAME_LIMIT];
  snprintf(name, sizeof name, "golf-effects-%s-%dp-%s", capture->look, capture->ui_height,
    shot->name);
  golf_board_start_hole(shot->hole);
  golf_board_draw(&capture->frame, 0);
  step_for(capture, AIM_FRAMES * REFRESH_MS);
  if (shot->target == AIM_PLANNED) {
    capture->clip = 1;
    capture->clip_name = name;
    capture->clip_frames = 0;
    play_shots(capture, shot->hole, NULL);
    step_for(capture, SETTLE_MS);
    capture->clip = 0;
    return;
  }
  golf_board_stage()->aim_degrees = effect_aim(shot);
  wait_for_notch(capture, shot->notch);
  capture->clip = 1;
  capture->clip_name = name;
  capture->clip_frames = 0;
  golf_board_press();
  step_until_still(capture, NULL);
  step_for(capture, SETTLE_MS);
  capture->clip = 0;
}

static int effect_aim(const struct effect_shot *shot) {
  const struct golf_hole *course = golf_board_game()->course;
  if (shot->target == AIM_AT_SAND) return aim_at(course->sand[0]);
  if (shot->target == AIM_AT_WATER) {
    const struct golf_zone pool = course->water[0];
    return aim_at((struct golf_zone){pool.x, pool.y + pool.height * WATER_AIM_SHARE, pool.width,
      0});
  }
  return golf_board_game()->aim_degrees;
}

static int aim_at(struct golf_zone zone) {
  const struct golf_game *game = golf_board_game();
  const float x = zone.x + zone.width / 2 - game->ball_x;
  const float y = zone.y + zone.height / 2 - game->ball_y;
  const int degrees = (int)lroundf(atan2f(y, x) * 180.0f / 3.14159265f);
  return (degrees + 360) % 360;
}

static void play_shots(struct capture *capture, int hole, const char *prefix) {
  for (int shot = 0; shot < GOLF_STROKE_CAP; shot++) {
    if (golf_board_game()->phase != GOLF_AIMING) return;
    const struct golf_shot planned = golf_course_shots[hole][shot];
    if (planned.notch) golf_board_stage()->aim_degrees = planned.aim;
    wait_for_notch(capture, planned.notch ? planned.notch : 1);
    const unsigned events = golf_board_press();
    if (capture->clip) print_events(capture, events);
    step_until_still(capture, shot ? NULL : prefix);
  }
}

static void wait_for_notch(struct capture *capture, int notch) {
  for (int i = 0; i < STEP_LIMIT && golf_power_notch(golf_board_game()) != notch; i++) {
    capture->times[capture->timed++ % TIMED_LIMIT] = step(capture);
  }
}

static void step_until_still(struct capture *capture, const char *prefix) {
  for (int i = 0; i < STEP_LIMIT && golf_board_game()->phase == GOLF_ROLLING; i++) {
    capture->times[capture->timed++ % TIMED_LIMIT] = step(capture);
    if (prefix && i == ROLL_SHOWN_FRAMES) save_named(capture, prefix, "roll");
  }
}

static void step_for(struct capture *capture, int ms) {
  for (int spent = 0; spent < ms; spent += REFRESH_MS) {
    capture->times[capture->timed++ % TIMED_LIMIT] = step(capture);
  }
}

static uint32_t step(struct capture *capture) {
  const uint64_t started = now_us();
  const unsigned events = golf_board_advance(REFRESH_MS);
  golf_board_draw(&capture->frame, REFRESH_MS);
  const uint32_t spent = (uint32_t)(now_us() - started);
  if (!capture->clip) return spent;
  print_events(capture, events);
  char name[NAME_LIMIT];
  if (strcmp(capture->clip_name, "golf-clip")) {
    snprintf(name, sizeof name, "%s-%04d", capture->clip_name, capture->clip_frames++);
    const float scale = (float)capture->frame.width / GOLF_WIDTH;
    printf("GOLF EFFECT FRAME=%s X=%d Y=%d EVENTS=%u\n", name,
      (int)(golf_board_game()->ball_x * scale), (int)(golf_board_game()->ball_y * scale), events);
  } else {
    snprintf(name, sizeof name, "golf-clip-%s-%04d", capture->look, capture->clip_frames++);
  }
  save_png(capture, name, 1);
  return spent;
}

static void print_events(const struct capture *capture, unsigned events) {
  if (!events) return;
  const struct golf_game *game = golf_board_game();
  printf("GOLF CLIP_EVENTS FRAME=%d EVENTS=%u STROKES=%d PAR=%d\n", capture->clip_frames, events,
    game->strokes[game->hole], golf_par(game->hole));
}

static void save_named(struct capture *capture, const char *prefix, const char *moment) {
  char name[NAME_LIMIT];
  snprintf(name, sizeof name, "%s-%s", prefix, moment);
  save_png(capture, name, 0);
}

static void list_objects(const struct capture *capture, int hole) {
  const struct golf_game *game = golf_board_game();
  const struct golf_hole *course = game->course;
  list_object(capture, hole, "g-tee", course->tee.x, course->tee.y - 30);
  list_object(capture, hole, "g-cup + g-flag", course->cup.x, course->cup.y + 24);
  list_object(capture, hole, "tile-felt", course->tee.x + 60, course->tee.y);
  for (int i = 0; i < golf_bumper_count(course); i++) {
    list_object(capture, hole, "g-bumper", course->bumpers[i].x, course->bumpers[i].y);
  }
  for (int i = 0; i < golf_post_count(course); i++) {
    list_object(capture, hole, "g-post", course->posts[i].x, course->posts[i].y);
  }
  for (int i = 0; i < golf_tunnel_count(course); i++) {
    list_object(capture, hole, "g-mouth", course->tunnels[i].mouth.x, course->tunnels[i].mouth.y);
    list_object(capture, hole, "g-exit", course->tunnels[i].exit.x, course->tunnels[i].exit.y);
  }
  for (int i = 0; i < golf_blocker_count(course); i++) {
    const struct golf_wall *wall = &course->blockers[i].wall;
    list_object(capture, hole, "g-gate-v", wall->x1, (wall->y1 + wall->y2) / 2);
  }
  for (int i = 0; i < golf_wall_count(course); i++) {
    const struct golf_wall *wall = &course->walls[i];
    list_object(capture, hole, wall->kind == GOLF_RAIL ? "r15-golf-rail" : "drawn wall",
      (wall->x1 + wall->x2) / 2, (wall->y1 + wall->y2) / 2);
  }
  if (golf_has_windmill(course)) {
    list_object(capture, hole, "g-windmill", course->windmill.pivot.x, course->windmill.pivot.y);
  }
  if (golf_has_coin(course)) list_object(capture, hole, "g-coin", course->coin.x, course->coin.y);
  for (int i = 0; i < golf_slope_count(course); i++) {
    const struct golf_slope *slope = &course->slopes[i];
    const char *source = slope->kind == GOLF_RAMP ? "g-ramp" : slope->kind == GOLF_MOUND
      ? "g-mound" : "g-bowl";
    const float x = slope->kind == GOLF_RAMP ? slope->area.x + slope->area.width / 2
      : slope->centre.x - slope->radius * 0.6f;
    const float y = slope->kind == GOLF_RAMP ? slope->area.y + slope->area.height / 2
      : slope->centre.y + slope->radius * 0.6f;
    list_object(capture, hole, source, x, y);
  }
  for (int i = 0; i < golf_sand_count(course); i++) {
    list_object(capture, hole, "r5-golf-sand", course->sand[i].x + course->sand[i].width / 2,
      course->sand[i].y + course->sand[i].height / 2);
  }
  for (int i = 0; i < golf_water_count(course); i++) {
    list_object(capture, hole, "r5-golf-water", course->water[i].x + course->water[i].width / 2,
      course->water[i].y + course->water[i].height / 2);
  }
}

static void list_object(const struct capture *capture, int hole, const char *source, float x,
  float y) {
  const float scale = (float)capture->frame.width / GOLF_WIDTH;
  printf("GOLF OBJECT LOOK=%s WIDTH=%d HOLE=%d X=%d Y=%d SOURCE=%s\n", capture->look,
    capture->frame.width, hole + 1, (int)(x * scale), (int)(y * scale), source);
}

static void report(const struct capture *capture, const char *place) {
  const int frames = capture->timed < TIMED_LIMIT ? capture->timed : TIMED_LIMIT;
  if (!frames) return;
  static uint32_t sorted[TIMED_LIMIT];
  memcpy(sorted, capture->times, (size_t)frames * sizeof sorted[0]);
  uint64_t total = 0;
  for (int i = 0; i < frames; i++) total += sorted[i];
  qsort(sorted, (size_t)frames, sizeof sorted[0], ascending);
  printf("BOARD CAPTURE SCENE=game:golf-sprites LOOK=%s WIDTH=%d HEIGHT=%d PLACE=%s FRAMES=%d "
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
