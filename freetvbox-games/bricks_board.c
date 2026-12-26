#include "bricks_board.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_field.h"
#include "jpeg_decode.h"
#include "ui_bricks_break.h"
#include "sprite_sheet.h"
#include "ui_bricks_look.h"
#include "ui_game_look.h"
#include "ui_hold_rules.h"

#define DESIGN_WIDTH 900.0f
#define ART_WIDTH 1350.0f
#define SURFACE_1 0x141c24U
#define TEXT_1 0xf2f5f7U
#define PRIMARY 0x5ce1c6U
#define BRAND_BLUE 0x3ba4ffU
#define BRAND_ORANGE 0xf28c28U
#define BRAND_YELLOW 0xf5c542U
#define HIDDEN_BRICK 0
#define FULL_TURN 6.2831853f
#define SKINS 5
#define BREAK_LOOKS 3
#define FLASH_MS 90
#define FLASH_OPA 210
#define WHITE 0xffffffU
#define FRAGMENT_COLUMNS 4
#define FRAGMENT_ROWS 2
#define FRAGMENT_PIECES (FRAGMENT_COLUMNS * FRAGMENT_ROWS)
#define FRAGMENT_TURNS 8
#define FRAGMENT_POOL 64
#define FRAGMENTS_LEAST 4
#define FRAGMENTS_MOST 8
#define FRAGMENT_SLOWEST 220.0f
#define FRAGMENT_FASTEST 520.0f
#define FRAGMENT_SPREAD 1.9f
#define FRAGMENT_GRAVITY 1500.0f
#define FRAGMENT_MOST_SPIN 2.2f
#define FRAGMENT_SHORTEST_MS 450
#define FRAGMENT_LONGEST_MS 750
#define FRAGMENT_WAIT_MS (BRICKS_BREAK_MS / 2)
#define HALF_TURN 3.14159265f
#define RING_MS 260
#define RING_START 0.5f
#define RING_END 1.2f

enum skin { SKIN_BLUE, SKIN_ORANGE, SKIN_GOLD, SKIN_GOLD_CRACKED, SKIN_GOLD_BROKEN };

struct fragment {
  float x;
  float y;
  float across;
  float down;
  float turn;
  float spin;
  int age_ms;
  int life_ms;
  uint8_t skin;
  uint8_t piece;
  uint8_t live;
};

struct brick_view {
  int break_ms;
  int break_look;
  uint32_t break_colour;
  int ring_ms;
  int flash_ms;
  uint32_t shown_colour;
  uint32_t colour;
  int hidden;
  struct sprite_rect rect;
};

struct wall_view {
  struct brick_view bricks[BRICKS_COUNT];
  int settled;
  int shown_age;
  int squash_ms;
  int art_wall;
  int breaks;
  int next_fragment;
  struct fragment fragments[FRAGMENT_POOL];
};

struct bricks_art {
  int ready;
  struct bricks_art_files files;
  struct sprite_sheet sheet;
  struct board_field_shelf walls;
  const struct sprite_image *paddle;
  const struct sprite_image *wide_paddle;
  const struct sprite_image *ball;
  const struct sprite_image *skins[SKINS];
  const struct sprite_image *breaks[BREAK_LOOKS][BRICKS_BREAK_ART_FRAMES];
  const struct sprite_image *ring;
  struct sprite_image fragments[SKINS][FRAGMENT_PIECES][FRAGMENT_TURNS];
};

static const char *const skin_names[SKINS] = {"brick-blue", "brick-orange", "brick-gold",
  "brick-gold-cracked", "brick-gold-broken"};
static const char *const break_names[BREAK_LOOKS] = {"break-blue", "break-orange", "break-gold"};
static const int break_looks[SKINS] = {0, 1, 2, 2, 2};

static struct bricks_game game;
static struct bricks_art art;
static struct wall_view view;
static struct hold hold;
static const struct sprite_frame *target;
static int board_px;
static int board_tall;

static int load_art(void);
static int load_sprites(void);
static void free_art(void);
static void free_files(struct bricks_art_files *files);
static void build_view(void);
static void update_wall(int elapsed_ms);
static void spring_wall(void);
static void place_brick(int index, float across, float down);
static uint32_t brick_colour(int index);
static void draw_field(void);
static void draw_wall(void);
static void draw_breaks(void);
static void draw_break(const struct brick_view *brick, int index);
static void draw_drawn_break(const struct brick_view *brick, struct sprite_rect cell);
static void draw_brick_effects(void);
static void draw_brick_effect(const struct sprite_image *image, struct sprite_rect cell,
  float scale, int opacity);
static int skin_of(uint32_t colour);
static int find_cells(void);
static int cut_fragments(void);
static void break_brick(int index, int skin);
static void launch_fragment(int index, int skin, int piece, int salt);
static void move_fragments(int elapsed_ms);
static void draw_fragments(void);
static void draw_flash(const struct brick_view *brick);
static struct sprite_rect brick_cell(int index);
static float scatter(int index, int salt);
static float between(float low, float high, float share);
static void draw_paddle(void);
static void draw_balls(void);
static int ball_shown(int index);
static float ball_scale(const struct bricks_ball *ball);
static struct sprite_rect stretched(struct sprite_rect cell, float across, float down);
static int field_px(float units);
static int ui_px(float design_px);
static float progress(int elapsed_ms, int duration_ms);
static float ease_back(float t);
static float ease_spring(float t);
static int count_down(int *timer, int elapsed_ms);

int bricks_board_start(int width, int height, struct bricks_art_files *files) {
  bricks_board_stop();
  if (width <= 0 || height <= 0) return 1;
  board_px = width;
  board_tall = height;
  if (files) {
    art.files = *files;
    *files = (struct bricks_art_files){0};
  }
  art.ready = !load_art();
  if (!art.ready) free_art();
  return 0;
}

void bricks_board_wait_for_art(void) {
  if (art.ready) board_field_wait(&art.walls);
}

void bricks_board_restart(void) {
  bricks_start(&game);
  hold_end(&hold);
  build_view();
}

void bricks_board_next_round(void) {
  bricks_next_round(&game);
  hold_end(&hold);
  view.settled = 0;
  view.shown_age = -1;
}

void bricks_board_press(int direction, int sends_release) {
  const int step = hold_press(&hold, direction, sends_release);
  if (step) bricks_step(&game, step);
}

void bricks_board_release(int direction) {
  hold_release(&hold, direction);
}

void bricks_board_end_hold(void) {
  hold_end(&hold);
}

unsigned bricks_board_advance(int elapsed_ms) {
  bricks_run(&game, hold_run_ms(&hold, elapsed_ms));
  const enum bricks_event event = bricks_advance(&game, elapsed_ms);
  if (event == BRICKS_HIT) view.squash_ms = SQUASH_MS;
  return event == BRICKS_NOTHING ? 0 : BRICKS_BOARD_EVENT(event);
}

void bricks_board_draw(const struct sprite_frame *frame, int elapsed_ms) {
  target = frame;
  update_wall(elapsed_ms);
  draw_field();
  draw_wall();
  draw_breaks();
  if (art.ready) draw_brick_effects();
  draw_paddle();
  count_down(&view.squash_ms, elapsed_ms);
  draw_balls();
}

const struct bricks_game *bricks_board_game(void) {
  return &game;
}

struct bricks_game *bricks_board_stage(void) {
  return &game;
}

int bricks_board_has_art(void) {
  return art.ready;
}

int bricks_board_art_wall(void) {
  return view.art_wall;
}

void bricks_board_stop(void) {
  free_art();
}

static int load_art(void) {
  const struct bricks_art_files *files = &art.files;
  if (!files->sprites_size || !files->cells || load_sprites()) return 1;
  art.paddle = sprite_sheet_find(&art.sheet, "paddle");
  art.wide_paddle = sprite_sheet_find(&art.sheet, "paddle-wide");
  art.ball = sprite_sheet_find(&art.sheet, "ball");
  if (!art.paddle || !art.wide_paddle || !art.ball || find_cells()) return 1;
  for (int i = 0; i < BRICKS_ART_WALLS; i++) {
    if (!files->walls[i]) return 1;
  }
  if (board_field_start(&art.walls, files->walls, files->wall_sizes, BRICKS_ART_WALLS, board_px,
    board_tall, 1)) return 1;
  for (int i = 0; i < BRICKS_ART_WALLS; i++) art.files.walls[i] = NULL;
  return 0;
}

static int load_sprites(void) {
  static struct sprite_layout layout;
  if (sprite_layout_parse(art.files.cells, &layout)) return 1;
  uint32_t *atlas = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(art.files.sprites, art.files.sprites_size, &atlas, &width, &height)) return 1;
  const int failed = sprite_sheet_cut(&art.sheet, atlas, width, height, &layout,
    (float)board_px / ART_WIDTH);
  free(atlas);
  return failed;
}

static int find_cells(void) {
  for (int skin = 0; skin < SKINS; skin++) {
    art.skins[skin] = sprite_sheet_find(&art.sheet, skin_names[skin]);
    if (!art.skins[skin]) return 1;
  }
  for (int look = 0; look < BREAK_LOOKS; look++) {
    for (int frame = 0; frame < BRICKS_BREAK_ART_FRAMES; frame++) {
      char name[SPRITE_NAME_LIMIT];
      snprintf(name, sizeof name, "%s-%d", break_names[look], frame + 1);
      art.breaks[look][frame] = sprite_sheet_find(&art.sheet, name);
      if (!art.breaks[look][frame]) return 1;
    }
  }
  art.ring = sprite_sheet_find(&art.sheet, "hit-ring");
  return !art.ring || cut_fragments();
}

static int cut_fragments(void) {
  for (int skin = 0; skin < SKINS; skin++) {
    const struct sprite_image *image = art.skins[skin];
    const int width = image->width / FRAGMENT_COLUMNS;
    const int height = image->height / FRAGMENT_ROWS;
    for (int piece = 0; piece < FRAGMENT_PIECES; piece++) {
      struct sprite_image cut;
      const struct sprite_rect area = {piece % FRAGMENT_COLUMNS * width,
        piece / FRAGMENT_COLUMNS * height, width, height};
      if (sprite_image_crop(&cut, image, area)) return 1;
      int failed = 0;
      for (int turn = 0; turn < FRAGMENT_TURNS && !failed; turn++) {
        failed = sprite_image_rotate(&art.fragments[skin][piece][turn], &cut,
          (float)turn / FRAGMENT_TURNS);
      }
      sprite_image_free(&cut);
      if (failed) return 1;
    }
  }
  return 0;
}

static void free_art(void) {
  for (int skin = 0; skin < SKINS; skin++) {
    for (int piece = 0; piece < FRAGMENT_PIECES; piece++) {
      for (int turn = 0; turn < FRAGMENT_TURNS; turn++) {
        sprite_image_free(&art.fragments[skin][piece][turn]);
      }
    }
  }
  board_field_stop(&art.walls);
  sprite_sheet_free(&art.sheet);
  free_files(&art.files);
  memset(&art, 0, sizeof art);
}

static void free_files(struct bricks_art_files *files) {
  for (int i = 0; i < BRICKS_ART_WALLS; i++) free((void *)files->walls[i]);
  free((void *)files->sprites);
}

static void build_view(void) {
  memset(&view, 0, sizeof view);
  view.shown_age = -1;
  for (int i = 0; i < BRICKS_COUNT; i++) {
    struct brick_view *brick = &view.bricks[i];
    brick->shown_colour = brick_colour(i);
    brick->colour = brick->shown_colour;
    place_brick(i, 1.0f, 1.0f);
  }
}

static void update_wall(int elapsed_ms) {
  for (int i = 0; i < BRICKS_COUNT; i++) {
    struct brick_view *brick = &view.bricks[i];
    const int empty = game.kinds[i] == BRICKS_EMPTY;
    const uint32_t colour = empty ? HIDDEN_BRICK : brick_colour(i);
    if (colour == brick->shown_colour) continue;
    const int breaking = empty && brick->shown_colour != HIDDEN_BRICK;
    const int cracked = !empty && brick->shown_colour != HIDDEN_BRICK;
    if (breaking) break_brick(i, skin_of(brick->shown_colour));
    if (breaking || cracked) brick->ring_ms = RING_MS;
    if (cracked) brick->flash_ms = FLASH_MS;
    brick->shown_colour = colour;
    brick->hidden = empty;
    if (empty) continue;
    brick->colour = colour;
  }
  if (game.wall_ms > 0 && view.settled) {
    view.settled = 0;
    view.shown_age = -1;
  }
  if (game.wall_ms > 0) view.art_wall = game.walls_cleared % BRICKS_ART_WALLS;
  spring_wall();
  for (int i = 0; i < BRICKS_COUNT; i++) {
    count_down(&view.bricks[i].break_ms, elapsed_ms);
    count_down(&view.bricks[i].ring_ms, elapsed_ms);
    count_down(&view.bricks[i].flash_ms, elapsed_ms);
  }
  move_fragments(elapsed_ms);
}

static void spring_wall(void) {
  if (view.settled) return;
  const int age = BRICKS_WALL_MS - game.wall_ms;
  for (int i = 0; i < BRICKS_COUNT; i++) {
    const int column = i % BRICKS_COLUMNS;
    const int row = i / BRICKS_COLUMNS;
    const int from_middle = abs(2 * column - (BRICKS_COLUMNS - 1)) / 2;
    const int delay = from_middle * BRICKS_COLUMN_DELAY_MS + row * BRICKS_ROW_DELAY_MS;
    const float t = progress(age - delay, BRICKS_SPRING_MS);
    const int still = view.shown_age >= 0 &&
      t == progress(view.shown_age - delay, BRICKS_SPRING_MS);
    if (still) continue;
    const float spring = ease_back(t);
    place_brick(i, fminf(spring, 1.0f), spring);
  }
  view.shown_age = age;
  view.settled = game.wall_ms <= 0;
}

static void place_brick(int index, float across, float down) {
  const int column = index % BRICKS_COLUMNS;
  const int row = index / BRICKS_COLUMNS;
  const struct sprite_rect cell = {field_px(bricks_brick_x(column)),
    field_px(bricks_brick_y(row)), field_px(bricks_brick_width()), field_px(BRICKS_BRICK_HEIGHT)};
  view.bricks[index].rect = stretched(cell, across, down);
}

static uint32_t brick_colour(int index) {
  if (game.kinds[index] == BRICKS_ORANGE) return BRAND_ORANGE;
  if (game.kinds[index] == BRICKS_BLUE) return BRAND_BLUE;
  if (game.hits_left[index] >= bricks_gold_hits(game.round)) return BRAND_YELLOW;
  return game.hits_left[index] > 1 ? BRICKS_HALF_HIT_GOLD : BRICKS_DIM_GOLD;
}

static void draw_field(void) {
  const struct sprite_image *wall = art.ready ? board_field_show(&art.walls, view.art_wall) : NULL;
  if (wall) sprite_copy(target, wall, 0, 0);
  else sprite_fill(target, (struct sprite_rect){0, 0, board_px, board_tall}, SURFACE_1);
}

static void draw_wall(void) {
  for (int i = 0; i < BRICKS_COUNT; i++) {
    const struct brick_view *brick = &view.bricks[i];
    const struct sprite_rect rect = brick->rect;
    if (brick->hidden || rect.width <= 0 || rect.height <= 0) continue;
    if (art.ready) {
      sprite_draw_fitted(target, art.skins[skin_of(brick->colour)], rect, SPRITE_FULL_OPACITY);
      continue;
    }
    sprite_fill_rounded(target, rect, ui_px(BRICKS_CHIP_RADIUS_PX), brick->colour);
  }
}

static void break_brick(int index, int skin) {
  struct brick_view *brick = &view.bricks[index];
  view.breaks++;
  brick->break_look = break_looks[skin];
  brick->break_colour = brick->shown_colour;
  brick->break_ms = BRICKS_BREAK_MS;
  const int count = FRAGMENTS_LEAST + (int)(scatter(index, 6) *
    (FRAGMENTS_MOST - FRAGMENTS_LEAST + 1) * 0.999f);
  const int first = (int)(scatter(index, 7) * FRAGMENT_PIECES * 0.999f);
  for (int k = 0; k < count; k++) {
    launch_fragment(index, skin, (first + k * 3) % FRAGMENT_PIECES, 10 + k * 7);
  }
}

static void launch_fragment(int index, int skin, int piece, int salt) {
  struct fragment *fragment = &view.fragments[view.next_fragment];
  view.next_fragment = (view.next_fragment + 1) % FRAGMENT_POOL;
  const struct sprite_rect cell = brick_cell(index);
  const float px = (float)board_px / BRICKS_WIDTH;
  const float x = (float)cell.x + ((float)(piece % FRAGMENT_COLUMNS) + 0.5f) * (float)cell.width /
    FRAGMENT_COLUMNS;
  const float y = (float)cell.y + ((float)(piece / FRAGMENT_COLUMNS) + 0.5f) *
    (float)cell.height / FRAGMENT_ROWS;
  const float outward = (x - ((float)cell.x + (float)cell.width / 2)) / (float)cell.width;
  const float heading = -HALF_TURN / 2 + outward * HALF_TURN / 2 +
    between(-FRAGMENT_SPREAD, FRAGMENT_SPREAD, scatter(index, salt)) * 0.5f;
  const float speed = between(FRAGMENT_SLOWEST, FRAGMENT_FASTEST, scatter(index, salt + 1)) * px;
  *fragment = (struct fragment){x, y, cosf(heading) * speed, sinf(heading) * speed,
    scatter(index, salt + 2), between(-FRAGMENT_MOST_SPIN, FRAGMENT_MOST_SPIN,
    scatter(index, salt + 3)), -FRAGMENT_WAIT_MS,
    (int)lroundf(between(FRAGMENT_SHORTEST_MS, FRAGMENT_LONGEST_MS, scatter(index, salt + 4))),
    (uint8_t)skin, (uint8_t)piece, 1};
}

static void move_fragments(int elapsed_ms) {
  const float seconds = (float)elapsed_ms / 1000.0f;
  const float gravity = FRAGMENT_GRAVITY * (float)board_px / BRICKS_WIDTH;
  for (int i = 0; i < FRAGMENT_POOL; i++) {
    struct fragment *fragment = &view.fragments[i];
    if (!fragment->live) continue;
    fragment->age_ms += elapsed_ms;
    if (fragment->age_ms < 0) continue;
    if (fragment->age_ms >= fragment->life_ms) {
      fragment->live = 0;
      continue;
    }
    fragment->x += fragment->across * seconds;
    fragment->y += fragment->down * seconds + gravity * seconds * seconds / 2;
    fragment->down += gravity * seconds;
    fragment->turn += fragment->spin * seconds;
  }
}

static void draw_fragments(void) {
  for (int i = 0; i < FRAGMENT_POOL; i++) {
    const struct fragment *fragment = &view.fragments[i];
    if (!fragment->live || fragment->age_ms < 0) continue;
    const float whole = fragment->turn - floorf(fragment->turn);
    const int turn = (int)lroundf(whole * FRAGMENT_TURNS) % FRAGMENT_TURNS;
    const struct sprite_image *image = &art.fragments[fragment->skin][fragment->piece][turn];
    sprite_draw(target, image, (int)lroundf(fragment->x - (float)image->width / 2),
      (int)lroundf(fragment->y - (float)image->height / 2), SPRITE_FULL_OPACITY);
  }
}

static void draw_flash(const struct brick_view *brick) {
  if (!brick->flash_ms || brick->rect.width <= 0 || brick->rect.height <= 0) return;
  sprite_fill_rounded_blend(target, brick->rect, ui_px(BRICKS_CHIP_RADIUS_PX), WHITE, FLASH_OPA);
}

static struct sprite_rect brick_cell(int index) {
  return (struct sprite_rect){field_px(bricks_brick_x(index % BRICKS_COLUMNS)),
    field_px(bricks_brick_y(index / BRICKS_COLUMNS)), field_px(bricks_brick_width()),
    field_px(BRICKS_BRICK_HEIGHT)};
}

static float scatter(int index, int salt) {
  uint32_t value = (uint32_t)index * 7919u + (uint32_t)salt * 104729u +
    (uint32_t)view.breaks * 15485863u;
  value ^= value >> 16;
  value *= 0x7feb352du;
  value ^= value >> 15;
  value *= 0x846ca68bu;
  value ^= value >> 16;
  return (float)(value & 0xffff) / 65535.0f;
}

static float between(float low, float high, float share) {
  return low + (high - low) * share;
}

static void draw_breaks(void) {
  for (int i = 0; i < BRICKS_COUNT; i++) draw_break(&view.bricks[i], i);
}

static void draw_break(const struct brick_view *brick, int index) {
  if (!brick->break_ms) return;
  const struct sprite_rect cell = brick_cell(index);
  if (!art.ready) {
    draw_drawn_break(brick, cell);
    return;
  }
  const int frame = bricks_break_frame(brick->break_ms, BRICKS_BREAK_ART_FRAMES);
  sprite_draw_fitted(target, art.breaks[brick->break_look][frame],
    stretched(cell, BRICKS_BREAK_ACROSS, BRICKS_BREAK_DOWN), SPRITE_FULL_OPACITY);
}

static void draw_drawn_break(const struct brick_view *brick, struct sprite_rect cell) {
  const int frame = bricks_break_frame(brick->break_ms, BRICKS_BREAK_DRAWN_FRAMES);
  const uint32_t colour = frame ? brick->break_colour
    : sprite_mix_colour(brick->break_colour, WHITE, BRICKS_BREAK_FLASH_SHARE);
  for (int i = 0; i < BRICKS_BREAK_PIECES; i++) {
    const struct bricks_break_piece *piece = &bricks_break_pieces[frame][i];
    const struct sprite_rect rect = {cell.x + (int)lroundf(piece->x * (float)cell.width),
      cell.y + (int)lroundf(piece->y * (float)cell.height),
      (int)lroundf(piece->width * (float)cell.width),
      (int)lroundf(piece->height * (float)cell.height)};
    if (rect.width <= 0 || rect.height <= 0) continue;
    sprite_fill_rounded(target, rect, ui_px(BRICKS_CHIP_RADIUS_PX), colour);
  }
}

static void draw_brick_effects(void) {
  for (int i = 0; i < BRICKS_COUNT; i++) {
    const struct brick_view *brick = &view.bricks[i];
    struct sprite_rect cell = brick_cell(i);
    draw_flash(brick);
    if (brick->ring_ms) {
      const float t = 1.0f - (float)brick->ring_ms / RING_MS;
      draw_brick_effect(art.ring, cell, RING_START + (RING_END - RING_START) * t,
        SPRITE_FULL_OPACITY);
    }
  }
  draw_fragments();
}

static void draw_brick_effect(const struct sprite_image *image, struct sprite_rect cell,
  float scale, int opacity) {
  const int width = (int)lroundf((float)image->width * scale);
  const int height = (int)lroundf((float)image->height * scale);
  if (width <= 0 || height <= 0 || opacity <= 0) return;
  const struct sprite_rect rect = {cell.x + (cell.width - width) / 2,
    cell.y + (cell.height - height) / 2, width, height};
  sprite_draw_fitted(target, image, rect, opacity);
}

static int skin_of(uint32_t colour) {
  if (colour == BRAND_BLUE) return SKIN_BLUE;
  if (colour == BRAND_ORANGE) return SKIN_ORANGE;
  if (colour == BRAND_YELLOW) return SKIN_GOLD;
  return colour == BRICKS_HALF_HIT_GOLD ? SKIN_GOLD_CRACKED : SKIN_GOLD_BROKEN;
}

static void draw_paddle(void) {
  const float push = (float)view.squash_ms / SQUASH_MS;
  const float squash = push * push;
  const float height = BRICKS_PADDLE_HEIGHT * (1.0f - SQUASH_DEPTH * squash);
  const float width = game.paddle_width * (1.0f + SQUASH_SPREAD * squash);
  const float left = game.paddle_x - (width - game.paddle_width) / 2;
  const struct sprite_rect drawn = {field_px(left),
    field_px(BRICKS_PADDLE_Y + BRICKS_PADDLE_HEIGHT - height), field_px(width), field_px(height)};
  if (!art.ready) {
    if (drawn.width > 0 && drawn.height > 0) {
      sprite_fill_rounded(target, drawn, ui_px(BRICKS_PADDLE_RADIUS_PX), TEXT_1);
    }
    return;
  }
  const int wide = game.paddle_width > bricks_paddle_width(0);
  sprite_draw_fitted(target, wide ? art.wide_paddle : art.paddle, drawn, SPRITE_FULL_OPACITY);
}

static void draw_balls(void) {
  for (int i = 0; i < BRICKS_BALLS_MAX; i++) {
    if (!ball_shown(i)) continue;
    const struct bricks_ball *ball = &game.balls[i];
    const float scale = ball_scale(ball);
    const int size = field_px(BRICKS_BALL_SIZE);
    const struct sprite_rect drawn = stretched((struct sprite_rect){field_px(ball->x),
      field_px(ball->y), size, size}, scale, scale);
    if (art.ready) {
      sprite_draw_fitted(target, art.ball, drawn, SPRITE_FULL_OPACITY);
      continue;
    }
    if (drawn.width <= 0 || drawn.height <= 0) continue;
    sprite_fill_rounded(target, drawn, ui_px(BRICKS_BALL_RADIUS_PX), PRIMARY);
  }
}

static int ball_shown(int index) {
  if (index >= game.ball_count) return 0;
  return game.balls[index].live || game.wall_ms > 0;
}

static float ball_scale(const struct bricks_ball *ball) {
  if (game.over) return 1.0f;
  if (game.wall_ms > 0) return 0.0f;
  if (game.away_ms > 0 && game.next_wall) {
    return 1.0f - progress(BRICKS_CLEARED_AWAY_MS - game.away_ms, POP_MS);
  }
  if (game.away_ms > 0 || ball->launch_wait_ms <= 0) return 1.0f;
  return ease_spring(progress(BRICKS_LAUNCH_WAIT_MS - ball->launch_wait_ms, BALL_SPRING_MS));
}

static struct sprite_rect stretched(struct sprite_rect cell, float across, float down) {
  const int width = (int)lroundf((float)cell.width * across);
  const int height = (int)lroundf((float)cell.height * down);
  return (struct sprite_rect){cell.x + (cell.width - width) / 2,
    cell.y + (cell.height - height) / 2, width, height};
}

static int field_px(float units) {
  return (int)lroundf(units * (float)board_px / BRICKS_WIDTH);
}

static int ui_px(float design_px) {
  return (int)lroundf(design_px * (float)board_px / DESIGN_WIDTH);
}

static float progress(int elapsed_ms, int duration_ms) {
  if (elapsed_ms <= 0) return 0.0f;
  return elapsed_ms >= duration_ms ? 1.0f : (float)elapsed_ms / (float)duration_ms;
}

static float ease_back(float t) {
  const float u = t - 1.0f;
  return 1.0f + (BACK_OVERSHOOT + 1.0f) * u * u * u + BACK_OVERSHOOT * u * u;
}

static float ease_spring(float t) {
  if (t >= 1.0f) return 1.0f;
  return 1.0f - expf(-SPRING_DAMPING * t) * cosf(FULL_TURN * SPRING_TURNS * t);
}

static int count_down(int *timer, int elapsed_ms) {
  *timer = *timer > elapsed_ms ? *timer - elapsed_ms : 0;
  return *timer;
}
