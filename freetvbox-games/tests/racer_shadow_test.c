#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "racer_shadow.h"

#define BOARD_WIDE 900
#define BOARD_TALL 540
#define CAR_WIDE 300
#define CAR_TALL 187
#define TYRE_WIDE 60
#define GROUND 400.0f
#define PAPER 0xffc8c8c8U

static const struct racer_shadow_form car_form = {.body = RACER_SHADOW_SOLID, .leaps = 1};
static const struct racer_shadow_form thin_form = {.body = RACER_SHADOW_THIN};
static const struct racer_shadow_light straight = {0, 255};
static int failures;
static uint32_t pixels[BOARD_WIDE * BOARD_TALL];
static const struct sprite_frame board = {pixels, BOARD_WIDE, BOARD_TALL, BOARD_WIDE};

static void expect(int right, const char *what);
static void check_no_double_dark(void);
static void check_leaning_tyres(void);
static void check_smooth_sizes(void);
static void check_leap(void);
static void check_turned_coin(void);
static void check_light_side(void);
static void check_pit_rows(void);
static void check_board_edges(void);
static struct sprite_image car_image(int raised_right);
static struct sprite_image coin_image(int wide);
static void paper(void);
static float darkness(int from_x, int to_x);
static int dark_at(int x, int y);
static float lay_one(const struct racer_shadow *shadow, struct racer_shadow_place place);
static float middle_of_dark(void);

int main(void) {
  if (racer_shadow_open(BOARD_WIDE, BOARD_TALL)) return 1;
  check_no_double_dark();
  check_leaning_tyres();
  check_smooth_sizes();
  check_leap();
  check_turned_coin();
  check_light_side();
  check_pit_rows();
  check_board_edges();
  racer_shadow_close();
  if (!failures) printf("racer shadow: all checks passed\n");
  return failures ? 1 : 0;
}

static void check_no_double_dark(void) {
  struct sprite_image car = car_image(0);
  struct racer_shadow shadow;
  expect(!racer_shadow_make(&shadow, &car, &car_form), "a car gives a shadow");
  const struct racer_shadow_place place = {450, GROUND, CAR_WIDE, 0};
  const float once = lay_one(&shadow, place);
  paper();
  racer_shadow_cast(&shadow, &place, &straight);
  racer_shadow_cast(&shadow, &place, &straight);
  racer_shadow_lay(&board);
  expect(fabsf(darkness(0, BOARD_WIDE) - once) < 0.5f, "two shadows on one place do not add up");
  racer_shadow_free(&shadow);
  sprite_image_free(&car);
}

static void check_leaning_tyres(void) {
  const int raised = 18;
  struct sprite_image car = car_image(raised);
  struct racer_shadow shadow;
  racer_shadow_make(&shadow, &car, &car_form);
  lay_one(&shadow, (struct racer_shadow_place){450, GROUND, CAR_WIDE, 0});
  const int left = 450 - CAR_WIDE / 2 + TYRE_WIDE / 2;
  const int right = 450 + CAR_WIDE / 2 - TYRE_WIDE / 2;
  const int foot = (int)GROUND;
  expect(dark_at(left, foot - 1) > 90, "the lower tyre of a leaning car touches its shadow");
  expect(dark_at(right, foot - 1 - raised) > 90, "the raised tyre touches its shadow");
  racer_shadow_free(&shadow);
  sprite_image_free(&car);
}

static void check_smooth_sizes(void) {
  struct sprite_image car = car_image(0);
  struct racer_shadow shadow;
  racer_shadow_make(&shadow, &car, &car_form);
  float last = 0;
  float worst = 0;
  float worst_middle = 0;
  for (float width = 24; width <= 420; width *= 1.004f) {
    const float share = lay_one(&shadow, (struct racer_shadow_place){450, GROUND, width, 0}) /
      (width * width);
    worst_middle = fmaxf(worst_middle, fabsf(middle_of_dark() - 450));
    if (last > 0) worst = fmaxf(worst, fabsf(share / last - 1));
    last = share;
  }
  expect(worst < 0.05f, "a shadow grows with no jump between its sizes");
  expect(worst_middle < 0.75f, "a shadow stays under the middle of its car at each size");
  racer_shadow_free(&shadow);
  sprite_image_free(&car);
}

static void check_leap(void) {
  struct sprite_image car = car_image(0);
  struct racer_shadow shadow;
  racer_shadow_make(&shadow, &car, &car_form);
  float last = 1e9f;
  int falls = 1;
  for (int step = 1; step <= 10; step++) {
    const float dark = lay_one(&shadow, (struct racer_shadow_place){450, GROUND, CAR_WIDE,
      (float)step / 10});
    falls = falls && dark < last;
    last = dark;
  }
  expect(falls && last > 0, "a shadow gets lighter as the car goes up, and stays on the road");
  racer_shadow_free(&shadow);
  sprite_image_free(&car);
}

static void check_turned_coin(void) {
  struct sprite_image flat = coin_image(128);
  struct sprite_image edge = coin_image(30);
  struct racer_shadow wide;
  struct racer_shadow narrow;
  racer_shadow_make(&wide, &flat, &thin_form);
  racer_shadow_make(&narrow, &edge, &thin_form);
  const struct racer_shadow_place place = {450, GROUND, 128, 0};
  expect(lay_one(&narrow, place) < lay_one(&wide, place) * 0.45f,
    "the shadow of a coin turns with the coin");
  racer_shadow_free(&wide);
  racer_shadow_free(&narrow);
  sprite_image_free(&flat);
  sprite_image_free(&edge);
}

static void check_light_side(void) {
  struct sprite_image car = car_image(0);
  struct racer_shadow shadow;
  racer_shadow_make(&shadow, &car, &car_form);
  const struct racer_shadow_place place = {450, GROUND, CAR_WIDE, 0};
  const struct racer_shadow_light sides[2] = {{-1, 255}, {1, 255}};
  float middles[2];
  for (int side = 0; side < 2; side++) {
    paper();
    racer_shadow_cast(&shadow, &place, &sides[side]);
    racer_shadow_lay(&board);
    middles[side] = middle_of_dark();
  }
  expect(middles[0] < 445 && middles[1] > 455, "the shadow falls away from the light");
  racer_shadow_free(&shadow);
  sprite_image_free(&car);
}

static void check_pit_rows(void) {
  struct sprite_image car = car_image(0);
  struct racer_shadow shadow;
  racer_shadow_make(&shadow, &car, &car_form);
  paper();
  const struct racer_shadow_place place = {450, GROUND, CAR_WIDE, 0};
  racer_shadow_cast(&shadow, &place, &straight);
  racer_shadow_clear_rows((int)GROUND - 10, (int)GROUND + 4);
  racer_shadow_lay(&board);
  int marked = 0;
  for (int x = 0; x < BOARD_WIDE; x++) marked += dark_at(x, (int)GROUND);
  expect(!marked, "no shadow lies over a pit");
  expect(dark_at(450, (int)GROUND + 8) > 0, "the shadow goes on past the pit");
  racer_shadow_free(&shadow);
  sprite_image_free(&car);
}

static void check_board_edges(void) {
  struct sprite_image car = car_image(0);
  struct racer_shadow shadow;
  racer_shadow_make(&shadow, &car, &car_form);
  const float places[5][2] = {{-40, 300}, {890, 300}, {450, 5}, {450, 538}, {450, 900}};
  for (int i = 0; i < 5; i++) {
    lay_one(&shadow, (struct racer_shadow_place){places[i][0], places[i][1], 500, 0});
  }
  expect(darkness(0, BOARD_WIDE) == 0, "a shadow past the board draws nothing");
  racer_shadow_free(&shadow);
  sprite_image_free(&car);
}

static struct sprite_image car_image(int raised_right) {
  struct sprite_image image;
  if (sprite_image_make(&image, CAR_WIDE, CAR_TALL)) exit(1);
  for (int y = 0; y < CAR_TALL; y++) {
    for (int x = 0; x < CAR_WIDE; x++) {
      const int rise = raised_right * x / CAR_WIDE;
      const int tyre = x < TYRE_WIDE || x >= CAR_WIDE - TYRE_WIDE;
      const int inside = y >= raised_right - rise && y < CAR_TALL - rise - (tyre ? 0 : 25);
      image.pixels[y * CAR_WIDE + x] = inside ? 0xff20a080U : 0;
    }
  }
  sprite_image_prepare(&image);
  return image;
}

static struct sprite_image coin_image(int wide) {
  struct sprite_image image;
  if (sprite_image_make(&image, 128, 128)) exit(1);
  for (int i = 0; i < 128 * 128; i++) {
    const int inside = abs(i % 128 - 64) * 2 <= wide;
    image.pixels[i] = inside ? 0xffe0b020U : 0;
  }
  sprite_image_prepare(&image);
  return image;
}

static void paper(void) {
  for (int i = 0; i < BOARD_WIDE * BOARD_TALL; i++) pixels[i] = PAPER;
}

static float lay_one(const struct racer_shadow *shadow, struct racer_shadow_place place) {
  paper();
  racer_shadow_cast(shadow, &place, &straight);
  racer_shadow_lay(&board);
  return darkness(0, BOARD_WIDE);
}

static float darkness(int from_x, int to_x) {
  float sum = 0;
  for (int y = 0; y < BOARD_TALL; y++) {
    for (int x = from_x; x < to_x; x++) sum += (float)dark_at(x, y);
  }
  return sum;
}

static float middle_of_dark(void) {
  float sum = 0;
  float weighted = 0;
  for (int y = 0; y < BOARD_TALL; y++) {
    for (int x = 0; x < BOARD_WIDE; x++) {
      const float dark = (float)dark_at(x, y);
      sum += dark;
      weighted += dark * ((float)x + 0.5f);
    }
  }
  return sum > 0 ? weighted / sum : 0;
}

static int dark_at(int x, int y) {
  return (int)(PAPER & 0xffU) - (int)(pixels[y * BOARD_WIDE + x] & 0xffU);
}

static void expect(int right, const char *what) {
  if (right) return;
  printf("FAIL %s\n", what);
  failures++;
}
