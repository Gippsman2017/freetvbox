#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_art.h"
#include "game_art_pack_files.h"
#include "racer_board.h"
#include "racer_damage.h"
#include "racer_objects.h"
#include "racer_traffic.h"
#include "ui_racer_look.h"

#define STEP_MS 20
#define STEPS_INTO_CRASH 15
#define FAR_AWAY 1e9f
#define DRIVE_STEPS 60000
#define LEAP 20.0f
#define COLOUR_SLACK 12
#define FEWEST_SQUARE_PIXELS 100
#define LEAST_PAINTED_SHARE 0.12f

struct seen_car {
  int kind;
  float ahead;
  int paint;
};

static int failures;

static void expect(int condition, const char *what);
static void check_rules_stay(uint32_t seed);
static void check_colours_stay(uint32_t seed);
static void check_hit(int kind, const char *name, int last_life);
static void check_side_steps(void);
static void drive(struct racer_game *game);
static void clear_road(struct racer_game *game);
static void place(struct racer_game *game, int kind);
static void check_board(int width, int height);
static void check_paint(enum racer_object car, int paint);
static int is_colourless(uint32_t pixel);
static int is_red_lamp(uint32_t pixel);
static int apart(uint32_t a, uint32_t b);
static void check_drawn_hit(const struct sprite_frame *frame, int kind, const char *name);
static void check_shards(const struct sprite_frame *frame);
static int flat_shard_pixels(const struct sprite_frame *frame);

int main(void) {
  check_rules_stay(21);
  check_rules_stay(77);
  check_colours_stay(5);
  for (int last_life = 0; last_life < 2; last_life++) {
    check_hit(RACER_HIT_CAR, "a car", last_life);
    check_hit(RACER_HIT_HAZARD + RACER_LOG, "a log", last_life);
    check_hit(RACER_HIT_HAZARD + RACER_ROAD_WORKS, "road works", last_life);
  }
  check_side_steps();
  check_board(900, 540);
  check_board(1350, 810);
  if (!failures) printf("racer damage: all checks passed\n");
  return failures != 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL racer damage: %s\n", what);
}

static void check_rules_stay(uint32_t seed) {
  static struct racer_game watched;
  static struct racer_game alone;
  racer_start(&watched, seed);
  racer_start(&alone, seed);
  racer_traffic_reset();
  int crashes = 0;
  for (int i = 0; i < DRIVE_STEPS; i++) {
    drive(&alone);
    drive(&watched);
    racer_advance(&alone, STEP_MS);
    const unsigned events = racer_advance(&watched, STEP_MS);
    racer_traffic_follow(&watched, RACER_PAINTS);
    racer_traffic_note(&watched, events);
    crashes += (events & RACER_CRASH) != 0;
  }
  expect(!memcmp(&watched, &alone, sizeof alone), "a fixed seed gives the same game as before");
  expect(alone.stage > 3, "the test game drives through some stages");
  printf("racer damage: seed %u, stage %d, %d m, %d crashes, the same game twice\n", seed,
    alone.stage, alone.distance, crashes);
}

static void check_colours_stay(uint32_t seed) {
  static struct racer_game game;
  static struct seen_car seen[RACER_ITEMS];
  int counts[RACER_ORANGE_CAR + 1][RACER_PAINTS] = {{0}};
  int changed = 0;
  racer_start(&game, seed);
  racer_traffic_reset();
  for (int i = 0; i < DRIVE_STEPS; i++) {
    drive(&game);
    racer_advance(&game, STEP_MS);
    racer_traffic_follow(&game, RACER_PAINTS);
    racer_traffic_follow(&game, RACER_PAINTS);
    for (int slot = 0; slot < RACER_ITEMS; slot++) {
      const struct racer_item *item = &game.items[slot];
      const int car = racer_is_car(item);
      const int paint = car ? racer_traffic_paint(slot) : 0;
      const int same = car && seen[slot].kind == item->kind &&
        item->ahead < seen[slot].ahead + LEAP;
      if (same) changed += seen[slot].paint != paint;
      else if (car) counts[item->kind][paint]++;
      seen[slot] = (struct seen_car){car ? item->kind : RACER_EMPTY, item->ahead, paint};
    }
  }
  expect(!changed, "a car keeps its colour for its whole life");
  for (int paint = 0; paint < RACER_PAINTS; paint++) {
    expect(counts[RACER_BLUE_CAR][paint] > 5 && counts[RACER_ORANGE_CAR][paint] > 5,
      "each colour is on the road for both kinds of car");
  }
}

static void drive(struct racer_game *game) {
  game->lives = RACER_START_LIVES;
  const int due = racer_steer_due(game);
  if (due && game->travelled < 9000) racer_steer(game, due);
}

static void check_hit(int kind, const char *name, int last_life) {
  static struct racer_game game;
  racer_start(&game, 7);
  racer_traffic_reset();
  clear_road(&game);
  place(&game, kind);
  if (last_life) game.lives = 1;
  unsigned events = 0;
  int waited = 0;
  while (!(events & RACER_CRASH) && waited++ < 400) {
    expect(racer_traffic_hit().kind == RACER_HIT_NONE, "nothing is damaged before the crash");
    events = racer_advance(&game, STEP_MS);
    racer_traffic_follow(&game, RACER_PAINTS);
    racer_traffic_note(&game, events);
  }
  const enum racer_hit_kind wanted = kind == RACER_HIT_CAR ? RACER_HIT_CAR : RACER_HIT_HAZARD;
  int damaged = racer_traffic_hit().kind == wanted && racer_traffic_hit().slot == 1;
  int back = 0;
  for (int i = 0; i < 100 && !back; i++) {
    events = racer_advance(&game, STEP_MS);
    racer_traffic_follow(&game, RACER_PAINTS);
    racer_traffic_note(&game, events);
    back = (events & RACER_BACK) != 0;
    if (!back) damaged &= racer_traffic_hit().kind == wanted;
  }
  if (!damaged) printf("FAIL racer damage: %s is damaged and stays so, last life %d\n", name,
    last_life);
  failures += !damaged;
  expect(back != last_life, "the player starts again only with a life left");
  if (last_life) return;
  expect(racer_traffic_hit().kind == RACER_HIT_NONE,
    "the damage ends when the player starts again");
  expect(game.items[1].kind == RACER_EMPTY && !game.hazards[1].kind,
    "the damaged object is gone from the road when the player starts again");
}

static void check_side_steps(void) {
  static struct racer_game game;
  racer_start(&game, 7);
  racer_traffic_reset();
  clear_road(&game);
  game.x = RACER_CRASH_EDGE + 0.05f;
  const unsigned events = racer_advance(&game, STEP_MS);
  racer_traffic_note(&game, events);
  expect((events & RACER_ROADSIDE) != 0 && racer_traffic_hit().kind == RACER_HIT_NONE,
    "a crash beside the road damages nothing");
}

static void clear_road(struct racer_game *game) {
  memset(game->items, 0, sizeof game->items);
  memset(game->hazards, 0, sizeof game->hazards);
  memset(game->jumps, 0, sizeof game->jumps);
  game->traffic_due = FAR_AWAY;
  game->chip_due = FAR_AWAY;
  game->hazard_due = FAR_AWAY;
  game->next_jump_at = FAR_AWAY;
}

static void place(struct racer_game *game, int kind) {
  if (kind == RACER_HIT_CAR) {
    game->items[1] = (struct racer_item){.kind = RACER_ORANGE_CAR, .lane = 1, .to_lane = 1,
      .count = 1, .ahead = 12, .x = racer_lane_x(1)};
    return;
  }
  const int hazard = kind - RACER_HIT_HAZARD;
  game->hazards[1] = (struct racer_hazard){.ahead = 12, .kind = (uint8_t)hazard, .lane = 1,
    .length = hazard == RACER_LOG ? 2 : 24};
}

static void check_board(int width, int height) {
  struct racer_art_files files;
  board_art_read_racer(GAME_ART_PACK_HOST_DIRECTORY, width, &files);
  const struct sprite_frame frame = {calloc((size_t)width * (size_t)height, sizeof(uint32_t)),
    width, height, width};
  if (racer_board_start(width, height, &files) || !frame.pixels) {
    expect(0, "the board starts");
    return;
  }
  racer_board_wait_for_art();
  expect(racer_damage_ready() && racer_objects_paints() == RACER_PAINTS,
    "the damaged pictures and the colours are loaded");
  for (int paint = 1; paint < RACER_PAINTS; paint++) {
    check_paint(RACER_OBJECT_BLUE_CAR, paint);
    check_paint(RACER_OBJECT_ORANGE_CAR, paint);
  }
  check_drawn_hit(&frame, RACER_HIT_CAR, "a car");
  check_drawn_hit(&frame, RACER_HIT_HAZARD + RACER_LOG, "a log");
  check_drawn_hit(&frame, RACER_HIT_HAZARD + RACER_ROAD_WORKS, "road works");
  check_shards(&frame);
  racer_board_stop();
  free(frame.pixels);
}

static void check_paint(enum racer_object car, int paint) {
  const struct sprite_image *day = racer_objects_image(car, 1e6f, RACER_SHADE_NONE);
  struct sprite_image dressed = {0};
  if (!day || racer_objects_dress_car(&dressed, day, car, (struct racer_car_dress){paint, 0})) {
    expect(0, "the colour is made");
    return;
  }
  const int count = day->width * day->height;
  int kept_wrong = 0;
  int changed = 0;
  int shape = 0;
  for (int i = 0; i < count; i++) {
    const int moved = apart(day->pixels[i], dressed.pixels[i]);
    shape += day->pixels[i] >> 24 != dressed.pixels[i] >> 24;
    changed += moved > 40;
    if (is_colourless(day->pixels[i]) || is_red_lamp(day->pixels[i])) {
      kept_wrong += moved > COLOUR_SLACK;
    }
  }
  printf("racer damage: car %d colour %d changes %.0f%% of its picture\n", (int)car, paint,
    100.0 * changed / count);
  expect(!shape, "a colour keeps the outline of the car");
  expect((float)changed > (float)count * LEAST_PAINTED_SHARE, "a colour covers the body");
  expect(!kept_wrong, "lamps, glass, tyres and chrome keep their colours");
  sprite_image_free(&dressed);
}

static int is_colourless(uint32_t pixel) {
  const int red = (int)(pixel >> 16 & 0xffU);
  const int green = (int)(pixel >> 8 & 0xffU);
  const int blue = (int)(pixel & 0xffU);
  const int most = red > green ? (red > blue ? red : blue) : green > blue ? green : blue;
  const int least = red < green ? (red < blue ? red : blue) : green < blue ? green : blue;
  return (most - least) * 5 < most;
}

static int is_red_lamp(uint32_t pixel) {
  const int red = (int)(pixel >> 16 & 0xffU);
  const int green = (int)(pixel >> 8 & 0xffU);
  const int blue = (int)(pixel & 0xffU);
  return red > 170 && green < 70 && abs(green - blue) < 16;
}

static int apart(uint32_t a, uint32_t b) {
  int most = 0;
  for (int shift = 0; shift < 24; shift += 8) {
    const int gap = abs((int)(a >> shift & 0xffU) - (int)(b >> shift & 0xffU));
    most = gap > most ? gap : most;
  }
  return most;
}

static void check_drawn_hit(const struct sprite_frame *frame, int kind, const char *name) {
  racer_board_restart(1);
  struct racer_game *game = racer_board_stage();
  clear_road(game);
  place(game, kind);
  for (int i = 0; i < 400 && !racer_board_game()->crash_ms; i++) {
    racer_board_advance(STEP_MS);
    racer_board_draw(frame, STEP_MS);
  }
  for (int i = 0; i < STEPS_INTO_CRASH; i++) racer_board_advance(STEP_MS);
  const size_t bytes = (size_t)frame->width * (size_t)frame->height * sizeof(uint32_t);
  uint32_t *whole = malloc(bytes);
  if (!whole) return;
  const enum racer_hit_kind hit = racer_traffic_hit().kind;
  racer_board_draw(frame, 0);
  memcpy(whole, frame->pixels, bytes);
  racer_traffic_reset();
  racer_board_draw(frame, 0);
  const int differs = memcmp(whole, frame->pixels, bytes) != 0;
  if (hit == RACER_HIT_NONE || !differs) {
    printf("FAIL racer damage: %s is drawn damaged at %d\n", name, frame->width);
    failures++;
  }
  free(whole);
}

static void check_shards(const struct sprite_frame *frame) {
  for (int look = 0; look < 6; look++) {
    racer_board_restart(1);
    struct racer_game *game = racer_board_stage();
    clear_road(game);
    place(game, RACER_HIT_CAR);
    game->lives = look % 2 ? 1 : RACER_START_LIVES;
    int most = 0;
    for (int i = 0; i < 100; i++) {
      racer_board_advance(STEP_MS);
      racer_board_draw(frame, STEP_MS);
      if (!racer_board_game()->crash_ms && !racer_board_game()->over) continue;
      const int flat = flat_shard_pixels(frame);
      most = flat > most ? flat : most;
    }
    if (most < FEWEST_SQUARE_PIXELS) continue;
    printf("FAIL racer damage: a painted crash at %d has %d flat shard pixels\n", frame->width,
      most);
    failures++;
  }
}

static int flat_shard_pixels(const struct sprite_frame *frame) {
  int pixels = 0;
  for (int i = 0; i < frame->width * frame->height; i++) {
    for (int shard = 0; shard < RACER_SHARD_COUNT; shard++) {
      if ((frame->pixels[i] & 0xffffffU) != racer_shards[shard].colour) continue;
      pixels++;
      break;
    }
  }
  return pixels;
}
