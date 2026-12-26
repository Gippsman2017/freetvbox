#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_art.h"
#include "game_art_pack_files.h"
#include "racer_board.h"
#include "racer_objects.h"
#include "sprite_core.h"
#include "ui_game_difficulty.h"
#include "ui_racer_look.h"

#define DARK_FACE 60
#define BRIGHT_DIGIT 200
#define MOST_OFF 0.5f
#define YELLOW_TEXT 120
#define DARK_DIGIT 90
#define PLAIN_PIECE 0x26323eU
#define TOP_GEAR RACER_GEARS
#define STAGE_SHOWN_MS 2000
#define FRAME_MS 200
#define NO_LIMIT 1e9f
#define EMPTY_FACE 6
#define MOST_EMPTY_IN_A_ROW 8
#define NEAR_ROAD_SHARE 0.6f

struct rows {
  int first;
  int last;
};

static int failures;

static void check_board(int width, int height, int painted);
static void check_speed(const struct sprite_frame *frame, float throttle, int painted);
static void check_others(const struct sprite_frame *frame, int painted);
static void check_off(const char *what, const struct sprite_frame *frame, struct sprite_rect box,
  struct rows rows, int painted);
static void check_gate(const struct sprite_frame *frame, int painted);
static void draw_in_gear(const struct sprite_frame *frame, int gear);
static uint32_t *copy_of(const struct sprite_frame *frame, struct sprite_rect box);
static void check_copy(const char *what, int same, const uint32_t *first, const uint32_t *now,
  struct sprite_rect box);
static struct sprite_rect box_at(const struct sprite_frame *frame, float x, float y, float width,
  float height);
static struct sprite_rect plain_piece_in(const struct sprite_frame *frame, struct sprite_rect box);
static struct rows text_rows(const struct sprite_frame *frame, struct sprite_rect box, int limit,
  int dark);
static int text_edge(const struct sprite_frame *frame, struct sprite_rect box, int limit,
  int from_right);
static struct rows face_rows(int plate_height);
static struct rows digit_rows(const struct sprite_frame *frame, struct sprite_rect plate,
  struct rows face);
static int brightness(uint32_t pixel);
static float middle_of(struct rows rows);
static void quiet_road(void);
static void check_near_road(const struct sprite_frame *frame, int painted);
static int longest_empty_run(const struct sprite_frame *frame);

int main(void) {
  for (int painted = 0; painted < 2; painted++) {
    check_board(900, 540, painted);
    check_board(1350, 810, painted);
  }
  game_difficulty_set(GAME_DIFFICULTY_EASY);
  check_board(900, 540, 1);
  check_board(1350, 810, 1);
  if (!failures) printf("racer hud: all checks passed\n");
  return failures != 0;
}

static void check_board(int width, int height, int painted) {
  struct racer_art_files art;
  board_art_read_racer(painted ? GAME_ART_PACK_HOST_DIRECTORY : NULL, width, &art);
  const int failed = racer_board_start(width, height, &art);
  board_art_free_racer(&art);
  const struct sprite_frame frame = {calloc((size_t)width * (size_t)height, sizeof(uint32_t)),
    width, height, width};
  if (failed || !frame.pixels) {
    printf("FAIL racer hud: the board starts at %d\n", width);
    failures++;
    return;
  }
  racer_board_wait_for_art();
  static const float throttles[] = {0.06f, 0.4f, 1.2f};
  for (int i = 0; i < 3; i++) check_speed(&frame, throttles[i], painted);
  check_others(&frame, painted);
  check_gate(&frame, painted);
  check_near_road(&frame, painted);
  racer_board_stop();
  free(frame.pixels);
}

static void check_speed(const struct sprite_frame *frame, float throttle, int painted) {
  racer_board_restart(1);
  quiet_road();
  racer_board_stage()->throttle = throttle;
  const int kmh = racer_kmh(racer_board_game());
  racer_board_draw(frame, FRAME_MS);
  const float scale = (float)frame->width / RACER_MOCK_WIDTH;
  const struct sprite_rect plate = {(int)lroundf(racer_cap_left() * scale),
    (int)lroundf(RACER_SPEED_TOP * scale), (int)lroundf(RACER_SPEED_WIDTH * scale),
    (int)lroundf(RACER_SPEED_HEIGHT * scale)};
  const struct rows face = painted ? face_rows(plate.height) : (struct rows){0, plate.height - 1};
  const struct rows digits = digit_rows(frame, plate, face);
  const float off = middle_of(digits) - middle_of(face);
  printf("racer hud: %s %d, %d km/h, face rows %d-%d, digit rows %d-%d, off %+.1f px\n",
    painted ? "detailed" : "simple", frame->width, kmh, face.first, face.last, digits.first,
    digits.last, (double)off);
  if (digits.last >= digits.first && fabsf(off) <= MOST_OFF) return;
  printf("FAIL racer hud: the speed is in the middle of its piece\n");
  failures++;
}

static void check_others(const struct sprite_frame *frame, int painted) {
  const float scale = (float)frame->width / RACER_MOCK_WIDTH;
  racer_board_restart(1);
  quiet_road();
  racer_board_hints_seen(1);
  struct racer_game *game = racer_board_stage();
  game->gear = TOP_GEAR;
  game->last_gear = TOP_GEAR;
  game->throttle = racer_gear_share(TOP_GEAR);
  racer_board_draw(frame, FRAME_MS);
  const float size = RACER_GEAR_CURRENT;
  const struct sprite_rect key = box_at(frame, racer_cap_left() + size * 0.3f, RACER_GATE_TOP,
    size * 0.4f, size);
  check_off("gear key", frame, key, text_rows(frame, key, DARK_DIGIT, 1), painted);
  struct sprite_rect rate = plain_piece_in(frame, box_at(frame, racer_rate_left(), RACER_GATE_TOP,
    size * 3, size));
  const int digit_right = text_edge(frame, rate, YELLOW_TEXT, 1);
  const int digit_width = (int)lroundf(12 * scale);
  rate.x = digit_right - digit_width;
  rate.width = digit_width;
  check_off("bonus", frame, rate, text_rows(frame, rate, YELLOW_TEXT, 0), painted);
  game->stage_shown_ms = STAGE_SHOWN_MS;
  racer_board_draw(frame, FRAME_MS);
  struct sprite_rect pill = plain_piece_in(frame, box_at(frame, RACER_MOCK_WIDTH / 2 - 250,
    RACER_PILL_Y, 500, RACER_PILL_HEIGHT));
  pill.x = text_edge(frame, pill, BRIGHT_DIGIT, 0);
  pill.width = (int)lroundf(14 * scale);
  check_off("stage", frame, pill, text_rows(frame, pill, BRIGHT_DIGIT, 0), painted);
}

static void check_gate(const struct sprite_frame *frame, int painted) {
  const float inset = 14;
  const float wide = RACER_GATE_WIDTH - 2 * inset;
  const float tall = RACER_GATE_HEIGHT * 0.28f - inset;
  const struct sprite_rect boxes[] = {
    box_at(frame, RACER_GATE_X + inset, RACER_GATE_TOP + inset, wide, tall),
    box_at(frame, RACER_GATE_X + inset, RACER_GATE_TOP + RACER_GATE_HEIGHT * 0.72f, wide, tall),
    box_at(frame, RACER_GATE_X + inset, RACER_GATE_TOP + RACER_GATE_HEIGHT * 0.3f, wide,
      RACER_GATE_HEIGHT * 0.4f),
    box_at(frame, racer_cap_left() + inset, RACER_GATE_TOP + inset,
      RACER_GEAR_CURRENT - 2 * inset, RACER_GEAR_CURRENT - 2 * inset)};
  static const char *const names[] = {"the upper gear numbers stay the same",
    "the lower gear numbers stay the same", "the knob moves", "the key shows the gear"};
  uint32_t *first[4];
  draw_in_gear(frame, 1);
  for (int i = 0; i < 4; i++) first[i] = copy_of(frame, boxes[i]);
  for (int gear = 2; gear <= RACER_GEARS; gear++) {
    draw_in_gear(frame, gear);
    for (int i = 0; i < 4; i++) {
      uint32_t *now = copy_of(frame, boxes[i]);
      check_copy(names[i], i < 2, first[i], now, boxes[i]);
      free(now);
    }
  }
  for (int i = 0; i < 4; i++) free(first[i]);
  printf("racer hud: %s %d, gate and key checked in every gear\n",
    painted ? "detailed" : "simple", frame->width);
}

static void draw_in_gear(const struct sprite_frame *frame, int gear) {
  racer_board_restart(1);
  quiet_road();
  struct racer_game *game = racer_board_stage();
  game->gear = gear;
  game->last_gear = gear;
  game->throttle = racer_gear_share(gear);
  racer_board_draw(frame, FRAME_MS);
}

static uint32_t *copy_of(const struct sprite_frame *frame, struct sprite_rect box) {
  uint32_t *copy = calloc((size_t)box.width * (size_t)box.height, sizeof *copy);
  for (int y = 0; copy && y < box.height; y++) {
    memcpy(copy + y * box.width, frame->pixels + (box.y + y) * frame->stride + box.x,
      (size_t)box.width * sizeof *copy);
  }
  return copy;
}

static void check_copy(const char *what, int same, const uint32_t *first, const uint32_t *now,
  struct sprite_rect box) {
  const size_t size = (size_t)box.width * (size_t)box.height * sizeof *now;
  if (first && now && (memcmp(first, now, size) == 0) == same) return;
  printf("FAIL racer hud: %s\n", what);
  failures++;
}

static void check_off(const char *what, const struct sprite_frame *frame, struct sprite_rect box,
  struct rows rows, int painted) {
  const float off = middle_of(rows) - (float)box.height / 2;
  printf("racer hud: %s %d, %s, digit rows %d-%d of %d, off %+.1f px\n",
    painted ? "detailed" : "simple", frame->width, what, rows.first, rows.last, box.height,
    (double)off);
  if (rows.last >= rows.first && fabsf(off) <= MOST_OFF) return;
  printf("FAIL racer hud: the %s text is in the middle of its piece\n", what);
  failures++;
}

static struct sprite_rect box_at(const struct sprite_frame *frame, float x, float y, float width,
  float height) {
  const float scale = (float)frame->width / RACER_MOCK_WIDTH;
  return (struct sprite_rect){(int)lroundf(x * scale), (int)lroundf(y * scale),
    (int)lroundf(width * scale), (int)lroundf(height * scale)};
}

static struct sprite_rect plain_piece_in(const struct sprite_frame *frame, struct sprite_rect box) {
  const uint32_t *row = frame->pixels + (box.y + box.height / 2) * frame->stride;
  int first = box.x + box.width;
  int last = box.x;
  for (int x = box.x; x < box.x + box.width; x++) {
    if ((row[x] & 0xffffffU) != PLAIN_PIECE) continue;
    if (x < first) first = x;
    last = x;
  }
  const int round_end = box.height / 4;
  return (struct sprite_rect){first + round_end, box.y, last - first + 1 - 2 * round_end,
    box.height};
}

static struct rows text_rows(const struct sprite_frame *frame, struct sprite_rect box, int limit,
  int dark) {
  struct rows rows = {box.height, -1};
  const int margin = box.height / 6;
  for (int y = margin; y < box.height - margin; y++) {
    const uint32_t *row = frame->pixels + (box.y + y) * frame->stride + box.x;
    for (int x = 0; x < box.width; x++) {
      if (dark ? brightness(row[x]) >= limit : brightness(row[x]) < limit) continue;
      if (y < rows.first) rows.first = y;
      rows.last = y;
    }
  }
  return rows;
}

static int text_edge(const struct sprite_frame *frame, struct sprite_rect box, int limit,
  int from_right) {
  const int margin = box.height / 4;
  for (int step = 0; step < box.width; step++) {
    const int x = from_right ? box.x + box.width - 1 - step : box.x + step;
    for (int y = box.y + margin; y < box.y + box.height - margin; y++) {
      if (brightness(frame->pixels[y * frame->stride + x]) >= limit) return x + from_right;
    }
  }
  return box.x;
}

static struct rows face_rows(int plate_height) {
  const struct sprite_image *piece = racer_objects_speed_frame(0);
  if (!piece) return (struct rows){0, -1};
  const int column = piece->width / 2;
  const int lift = (plate_height - piece->height) / 2;
  int first = piece->height / 2;
  int last = first;
  while (first > 0 &&
    brightness(piece->pixels[(first - 1) * piece->width + column]) < DARK_FACE) first--;
  while (last + 1 < piece->height &&
    brightness(piece->pixels[(last + 1) * piece->width + column]) < DARK_FACE) last++;
  return (struct rows){first + lift, last + lift};
}

static struct rows digit_rows(const struct sprite_frame *frame, struct sprite_rect plate,
  struct rows face) {
  struct rows rows = {plate.height, -1};
  for (int y = face.first; y <= face.last; y++) {
    const uint32_t *row = frame->pixels + (plate.y + y) * frame->stride + plate.x;
    for (int x = plate.height; x < plate.width / 2; x++) {
      if (brightness(row[x]) < BRIGHT_DIGIT) continue;
      if (y < rows.first) rows.first = y;
      rows.last = y;
    }
  }
  return rows;
}

static int brightness(uint32_t pixel) {
  return (int)(((pixel >> 16 & 0xff) * 3 + (pixel >> 8 & 0xff) * 6 + (pixel & 0xff)) / 10);
}

static float middle_of(struct rows rows) {
  return (float)(rows.first + rows.last + 1) / 2;
}

static void quiet_road(void) {
  struct racer_game *game = racer_board_stage();
  game->stage_shown_ms = 0;
  game->traffic_due = NO_LIMIT;
  game->hazard_due = NO_LIMIT;
}

static void check_near_road(const struct sprite_frame *frame, int painted) {
  racer_board_restart(1);
  quiet_road();
  racer_board_draw(frame, FRAME_MS);
  const int empty = longest_empty_run(frame);
  printf("racer road: %s %d, %s, longest empty run %d px\n", painted ? "detailed" : "simple",
    frame->width, game_difficulty_easy() ? "easy" : "normal", empty);
  if (empty <= MOST_EMPTY_IN_A_ROW) return;
  printf("FAIL racer road: the road picture fills the whole road\n");
  failures++;
}

static int longest_empty_run(const struct sprite_frame *frame) {
  int longest = 0;
  for (int y = (int)((float)frame->height * NEAR_ROAD_SHARE); y < frame->height; y++) {
    const uint32_t *row = frame->pixels + y * frame->stride;
    int run = 0;
    for (int x = 0; x < frame->width; x++) {
      run = brightness(row[x]) < EMPTY_FACE ? run + 1 : 0;
      if (run > longest) longest = run;
    }
  }
  return longest;
}
