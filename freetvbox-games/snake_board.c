#include "snake_board.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_field.h"
#include "jpeg_decode.h"
#include "sprite_sheet.h"
#include "ui_game_look.h"
#include "ui_snake_bumper.h"
#include "ui_snake_chomp.h"
#include "ui_snake_fence.h"
#include "ui_snake_gems.h"
#include "ui_snake_look.h"

#define DESIGN_WIDTH (SNAKE_COLUMNS * SNAKE_CELL_PX)
#define ART_WIDTH 1440.0f
#define SURFACE_1 0x141c24U
#define PRIMARY 0x5ce1c6U
#define BRAND_BLUE 0x3ba4ffU
#define SNAKES 2
#define JAW_OPENINGS 3
#define JAW_LAYERS 2
#define DIRECTIONS 4
#define SHARDS 4
#define HEAD_AHEAD 0.075f
#define SPARK_START 0.5f
#define RIVAL_PIECES (SNAKE_RIVALS * SNAKE_RIVAL_LONGEST * 2)
#define RIVAL_BURST_SALT 0x51ed270bu
#define NAME_LIMIT 32
#define PICKUP_MS 320
#define PLAIN_GEM_SIZE 0.86f
#define SHARD_TURNS 8
#define PICKUP_START 0.4f
#ifndef SHADOW_SHARE
#define SHADOW_SHARE 210
#endif
#ifndef SHADOW_ACROSS
#define SHADOW_ACROSS 0.1f
#endif
#ifndef SHADOW_DOWN
#define SHADOW_DOWN 0.14f
#endif
#ifndef SHADOW_BLUR
#define SHADOW_BLUR 0.09f
#endif
#define CHANNEL_MASK 0xffU
#define PORTAL_FRAMES 4
#define WARP_FRAMES 3
#define ARCS 2
#define PORTAL_OPEN_MS 600
#define PORTAL_CLOSE_MS 240
#define ARC_SWAP_MS 80
#define ARC_REACH 0.55f
#define PLAIN_PORTAL 0.42f
#define PLAIN_WARP_FROM 0.3f
#define PLAIN_WARP_TO 1.6f
#define HEAD_TURN_SHARE 0.5f
#define BEND_STEPS 13
#define BEND_STEP_DEGREES 7.5f
#define QUARTER_TURN 90.0f
#define DEGREES_PER_RADIAN 57.29578f
#define GRID_COLOUR 0x1b2530U
#define PLAIN_TAIL_SHADE 130
#define CORNER_POINTS 5
#define CHIP_POINTS (4 * CORNER_POINTS)
#define WHITE 0xffffffU
#define PLAIN_BUMPER_TALL 0.7f
#define PLAIN_BUMPER_WIDE 0.6f
#define BUMP_SPARK_SPREAD 0.37f
#define BUMP_SPARK_TILT 40.0f
#define PLAIN_SPARK_SPREAD 0.53f
#define PLAIN_SPARK_INSET 0.07f
#define PLAIN_SPARK_WIDTH 0.07f
#define PLAIN_SPARK_DOT 0.05f
#define PLAIN_SPARK_SHORTEST 0.1f
#define BUMPER_LOOKS 2
#define PLAIN_POST_SHARE 0.8f
#define KILL_SKINS 3
#define VERTEBRA_TURNS 2
#define KILL_SQUASH_ALONG 0.45f
#define KILL_SQUASH_ACROSS 0.3f
#define KILL_EFFECT_RADIUS 0.32f
#define KILL_SHOCK_WIDTH 0.08f
#define KILL_ROCK_NEAR 0.15f
#define KILL_ROCK_FAR 0.55f
#define KILL_ROCK_DROP 0.2f
#define KILL_ROCK_SIZE 0.16f
#define KILL_ASH_WIDE 0.7f
#define KILL_ASH_TALL 0.45f
#define KILL_CRACK_REACH 0.4f
#define KILL_CRACK_WIDTH 0.05f
#define CHARRED_EMBER_LIGHT 0.8f
#define CHARRED_EMBER_COLOUR 0xff7a2aU
#define XRAY_DARK 0x123a7aU
#define XRAY_LIGHT 0xe8f8ffU
#define CHARRED_DARK 0x0e0b0aU
#define CHARRED_LIGHT 0x4a3f38U
#define STONE_DARK 0x3c4047U
#define STONE_LIGHT 0xb4b8bcU
#define XRAY_GAMMA 0.7f
#define CRACK_COLOUR 0x1c1d20U

enum snake_kind { PLAYER, RIVAL };
enum facing { FACING_UP, FACING_RIGHT, FACING_DOWN, FACING_LEFT };
enum jaw_layer { JAW_UNDER, JAW_OVER };
enum portal_stage { PORTAL_SHUT, PORTAL_OPENING, PORTAL_ENTERED, PORTAL_CLOSING };

struct piece {
  float x;
  float y;
  float across;
  float down;
  int size;
  int age_ms;
  int live;
  uint8_t shard;
  uint8_t kind;
  uint32_t colour;
};

struct burst {
  int active;
  int owns_body;
  struct snake_cell body[SNAKE_CELLS];
  int length;
  struct snake_burst_plan plan;
  uint32_t random;
  int ms;
  int popped;
  int spark_ms;
  int next_piece;
  struct piece pieces[SNAKE_BURST_POOL];
};

struct rival_burst {
  uint32_t random;
  int next_piece;
  struct piece pieces[RIVAL_PIECES];
};

struct shadow {
  uint8_t *alpha;
  int width;
  int height;
  int pad;
};

struct kill_art {
  int ready;
  struct sprite_image heads[KILL_SKINS][DIRECTIONS];
  struct sprite_image blocks[KILL_SKINS];
  struct sprite_image tails[KILL_SKINS][DIRECTIONS];
  struct sprite_image bent[KILL_SKINS][BEND_STEPS];
  struct sprite_image skull_turns[DIRECTIONS - 1];
  struct sprite_image tailbone_turns[DIRECTIONS - 1];
  struct sprite_image vertebra_turn;
  const struct sprite_image *skulls[DIRECTIONS];
  const struct sprite_image *tailbones[DIRECTIONS];
  const struct sprite_image *vertebrae[VERTEBRA_TURNS];
  const struct sprite_image *shocks[SNAKE_KILL_SHOCK_FRAMES];
  const struct sprite_image *soot[SNAKE_KILL_SOOT_FRAMES];
  const struct sprite_image *flames[SNAKE_KILL_FLAME_FRAMES];
  const struct sprite_image *ash[SNAKE_KILL_ASH_FRAMES];
  const struct sprite_image *dust[SNAKE_KILL_DUST_FRAMES];
  const struct sprite_image *rocks[SNAKE_KILL_ROCKS];
  const struct sprite_image *crack;
};

struct snake_art {
  int ready;
  struct snake_art_files files;
  struct sprite_sheet sheet;
  struct board_field_shelf boards;
  const struct sprite_image *heads[SNAKES][DIRECTIONS];
  const struct sprite_image *jaws[SNAKES][JAW_OPENINGS][JAW_LAYERS][DIRECTIONS];
  const struct sprite_image *blocks[SNAKES];
  const struct sprite_image *tails[SNAKES][DIRECTIONS];
  const struct sprite_image *gems[SNAKE_GEM_COLOURS][2];
  const struct sprite_image *pellets[SNAKE_GEM_COLOURS];
  const struct sprite_image *gem_shards[SNAKE_GEM_COLOURS][SNAKE_GEM_SHARDS];
  struct sprite_image gem_shard_turns[SNAKE_GEM_COLOURS][SNAKE_GEM_SHARDS][SHARD_TURNS];
  const struct sprite_image *shards[SNAKES][SHARDS];
  const struct sprite_image *spark;
  const struct sprite_image *bonus_star;
  const struct sprite_image *portals[PORTAL_FRAMES];
  const struct sprite_image *warps[WARP_FRAMES];
  const struct sprite_image *arcs[ARCS];
  const struct sprite_image *bumpers[BUMPER_LOOKS];
  const struct sprite_image *bump_sparks[SNAKE_BUMP_FRAMES];
  struct kill_art kill;
  struct shadow shadows[SPRITE_SHEET_CELLS];
  struct sprite_image bent_blocks[SNAKES][BEND_STEPS];
  struct shadow bent_shadows[SNAKES][BEND_STEPS];
};

struct pickup {
  struct snake_cell cell;
  int ms;
};

struct pellet_reach {
  struct snake_cell cell;
  int gem;
  int ms;
};

struct track {
  const struct snake_cell *to;
  const struct snake_cell *from;
  int length;
  int from_length;
  float share;
  enum facing alone;
  struct snake_cell behind;
};

struct pose {
  float x;
  float y;
  enum facing facing;
  float degrees;
};

struct spot {
  float x;
  float y;
};

struct portal {
  enum portal_stage stage;
  struct snake_cell cell;
  int ms;
  int stage_ms;
};

struct kill {
  int active;
  int ms;
  enum snake_fence_kind kind;
  struct snake_cell body[SNAKE_CELLS];
  int length;
  struct spot hit;
};

struct kill_look {
  enum snake_kill_skin skin;
  struct spot shake;
  float squash;
};

struct bump_look {
  int frame;
  enum snake_direction wall;
  float reach;
  int active;
};

struct view {
  struct portal portals[SNAKE_RIVALS];
  struct pickup bonus;
  struct pellet_reach pellet;
  struct snake_chomp chomp;
  struct snake_chomp rival_chomps[SNAKE_RIVALS];
  int steps;
  int food_age_ms;
  int bumper_age_ms;
  int settled;
  int lost_ms;
  int fence_ms;
  struct kill kill;
};

struct body_copy {
  struct snake_cell body[SNAKE_CELLS];
  int length;
  struct snake_cell behind;
  struct snake_rival rivals[SNAKE_RIVALS];
  struct snake_cell rivals_behind[SNAKE_RIVALS];
};

static const char *const snake_names[SNAKES] = {"player", "rival"};
static const char *const facing_names[DIRECTIONS] = {"up", "right", "down", "left"};
static const char *const jaw_layer_names[JAW_LAYERS] = {"under", "over"};
static const int board_first_levels[SNAKE_ART_BOARDS] = {1, 6, 12, 20, 30, 50};
static const int warp_ends_ms[WARP_FRAMES] = {60, 130, 220};

static struct snake_game game;
static struct snake_art art;
static struct view view;
static struct burst burst;
static struct rival_burst rival_burst;
static struct snake_gems gems;
static struct snake_gem_burst gem_burst;
static struct chip_mask {
  uint8_t *alpha;
  int side;
} plain_chips[BEND_STEPS];
static struct body_copy before;
static struct sprite_image plain_bumpers[BUMPER_LOOKS];
static struct bump_look bump = {-1, SNAKE_RIGHT, 0.0f, 0};
static struct kill_look drawing;
static const struct sprite_frame *target;
static const struct sprite_image *floor_image;
static int casting;
static int board_px;
static int board_tall;

static int load_art(void);
static int load_sprites(void);
static int cast_shadows(void);
static int bend_blocks(void);
static const struct sprite_image *bent_block(enum snake_kind kind, float degrees);
static int cast_shadow(struct shadow *shadow, const struct sprite_image *image, int pad);
static void blur(uint8_t *alpha, uint8_t *scratch, int width, int height, int radius);
static void blur_line(const uint8_t *from, uint8_t *to, int count, int step, int radius);
static void free_shadows(void);
static void draw_shadows(void);
static const struct shadow *shadow_of(const struct sprite_image *image);
static void draw_shadow(const struct sprite_image *image, struct sprite_rect rect);
static void draw_shadow_turned(const struct sprite_image *image, struct sprite_turn turn);
static void draw_sprite_turned_at(const struct sprite_image *image, float centre_x,
  float centre_y, float scale, float degrees);
static void draw_plain_grid(void);
static uint32_t plain_body_colour(enum snake_kind kind, int index, int length);
static uint32_t darker(uint32_t pixel, uint32_t floor, int dark);
static int find_sprites(void);
static const struct sprite_image *find(const char *name);
static void free_art(void);
static void free_files(struct snake_art_files *files);
static unsigned step(void);
static unsigned rival_step(void);
static void keep_before(void);
static void keep_rivals_before(void);
static float rival_glide_share(void);
static void advance_respawn(int elapsed_ms);
static void start_burst(const struct snake_cell *body, int length);
static void advance_burst(int elapsed_ms);
static void pop_segment(int index);
static void launch_piece(struct sprite_rect segment, int quarter, uint32_t colour, int shard);
static float burst_between(uint32_t *random, float low, float high);
static void age_pieces(struct piece *pieces, int count, int elapsed_ms);
static void end_burst(void);
static void break_rivals(void);
static void launch_rival_piece(struct sprite_rect segment, int quarter);
static void follow_gems(enum snake_event event);
static void burst_gem(struct snake_cell cell, float scale, int gem);
static void draw_gem_pieces(void);
static void draw_plain_gem(struct snake_cell cell, float scale, int gem, int ringed);
static int find_gems(void);
static int find_jaws(int kind);
static int turn_gem_shards(void);
static void scatter_gem(struct snake_cell head, enum snake_direction heading, int gem,
  uint32_t seed);
static void draw_field(void);
static int board_of_level(int level);
static void draw_body(void);
static void draw_snake_cells(const struct track *track, int first, int springing,
  enum snake_kind kind, const struct snake_chomp *chomp);
static float cell_scale(int springing, int index);
static void draw_cell(const struct track *track, int index, float scale, enum snake_kind kind,
  const struct snake_chomp *chomp);
static void draw_head(const struct track *track, float scale, enum snake_kind kind,
  const struct snake_chomp *chomp);
static void draw_swallowed_gem(enum facing facing, const struct snake_chomp *chomp);
static void draw_plain_cell(struct spot spot, uint32_t colour, float scale,
  struct snake_stretch stretch, enum facing facing);
static void draw_plain_piece(struct pose pose, uint32_t colour, float scale,
  struct snake_stretch stretch);
static void draw_plain_turned(struct pose pose, uint32_t colour, float scale);
static int cut_plain_chips(void);
static void chip_points(float (*points)[2], float centre_x, float centre_y, float scale,
  float degrees);
static void free_plain_chips(void);
static struct track player_track(void);
static struct track rival_track(int r);
static struct track still_track(const struct snake_cell *body, int length);
static struct snake_cell track_from(const struct track *track, int index);
static struct pose track_pose(const struct track *track, int index);
static struct pose still_pose(const struct track *track, int index);
static struct pose head_pose(const struct track *track);
static struct pose bend_pose(struct snake_cell behind, struct snake_cell cell,
  struct snake_cell ahead, float along);
static struct snake_cell cell_behind(const struct track *track, int index);
static int adjacent(struct snake_cell one, struct snake_cell other);
static struct snake_cell beside(struct snake_cell anchor, struct snake_cell cell);
static int seam_copies(struct spot spot, struct spot *copies);
static void draw_part(const struct track *track, int index, struct pose pose, float scale,
  enum snake_kind kind, const struct snake_chomp *chomp);
static void draw_head_at(struct pose pose, int length, float scale, enum snake_kind kind,
  const struct snake_chomp *chomp);
static enum facing track_facing(const struct track *track, int index);
static struct spot pose_spot(struct pose pose);
static void ahead_of(struct pose pose, float reach, float *x, float *y);
static int moving(const struct track *track, int index);
static float glide_share(void);
static enum facing heading_facing(enum snake_direction heading);
static struct spot cell_spot(struct snake_cell cell);
static void start_chomps(enum snake_event event, struct snake_meal meal);
static void age_chomps(int elapsed_ms);
static void reach_pellet(int elapsed_ms);
static void draw_reaching_pellet(void);
static void draw_pellet(struct snake_cell cell, int gem);
static struct snake_stretch turned_stretch(struct snake_stretch stretch, enum facing facing);
static void draw_food(void);
static void draw_rivals(void);
static int find_portal_sprites(void);
static void follow_portals(void);
static void age_portals(int elapsed_ms);
static int rival_covers(const struct snake_rival *rival, struct snake_cell cell);
static int portal_frame(const struct portal *portal);
static void draw_portals(void);
static void draw_portal(const struct portal *portal);
static void draw_plain_portal(const struct portal *portal);
static void draw_portal_flourish(void);
static void draw_warp(const struct portal *portal);
static void draw_bonus(void);
static void draw_pieces(const struct piece *pieces, int count);
static void draw_piece(const struct piece *piece);
static void draw_spark(void);
static void draw_pickup(const struct pickup *pickup, const struct sprite_image *image);
static enum facing facing_of(struct snake_cell from, struct snake_cell to);
static struct sprite_rect cell_box(struct snake_cell cell, float scale);
static struct sprite_rect spot_box(struct spot spot, float scale);
static void fill_box(struct sprite_rect box, uint32_t colour, int radius, int opacity);
static void draw_sprite_at(const struct sprite_image *image, float centre_x, float centre_y,
  float scale, int opacity);
static void draw_sprite_stretched(const struct sprite_image *image, float centre_x,
  float centre_y, float across, float down);
static float cell_px(void);
static int ui_px(float design_px);
static float progress(int elapsed_ms, int duration_ms);
static float ease_back(float t);
static int count_down(int *timer, int elapsed_ms);
static int make_plain_bumpers(void);
static void free_plain_bumpers(void);
static int find_bumper_sprites(void);
static void draw_bumper(void);
static struct bump_look look_for_bump(void);
static struct pose bumped_pose(struct pose pose, enum snake_kind kind);
static float snout_room(struct bump_look look);
static struct snake_stretch bumped_stretch(struct snake_stretch stretch, enum snake_kind kind);
static void draw_bump_sparks(void);
static void draw_painted_sparks(int frame, struct spot wall, struct spot inward,
  struct spot along);
static void draw_plain_sparks(int frame, struct spot wall, struct spot inward, struct spot along);
static struct spot heading_vector(enum snake_direction heading);
static int make_kill_art(void);
static int skin_body(int slot, enum snake_kill_skin skin);
static int find_kill_sprites(void);
static int find_frames(const struct sprite_image **images, const char *stem, int count);
static int turn_from(struct sprite_image *turns, const struct sprite_image **looks,
  const struct sprite_image *base, int first);
static int recolour(struct sprite_image *out, const struct sprite_image *from,
  enum snake_kill_skin skin);
static uint32_t skin_tone(enum snake_kill_skin skin, float light);
static uint32_t blend_colour(uint32_t dark, uint32_t light, float share);
static void free_kill_art(void);
static int kill_slot(enum snake_kind kind);
static const struct sprite_image *kill_base(const struct sprite_image *image);
static const struct sprite_image *kill_bent_block(int slot, float degrees);
static void start_kill(const struct snake_cell *body, int length, enum snake_direction heading);
static void age_kill(int elapsed_ms);
static void draw_kill_body(void);
static void draw_kill_effects(void);
static struct spot kill_spot(const struct track *track, int index, struct snake_kill_part part);
static void draw_bone(int index, int length, enum facing facing, struct spot at);
static void draw_ash(int frame, struct spot at);
static void draw_kill_effect(struct snake_kill_part part, struct spot at, int index);
static void draw_plain_kill_effect(struct snake_kill_part part, struct spot at);
static void draw_rocks(float reach, struct spot at, int index);
static void draw_crack(struct spot at);
static void draw_cross(struct spot at, float reach, float width, uint32_t colour, int slanted);
static void draw_fence(void);
static int fence_gap(struct snake_cell cell, unsigned side);
static int track_crosses(const struct track *track, struct snake_cell cell, unsigned side);
static struct sprite_rect fence_piece_box(unsigned side, int index);
static void draw_fence_piece(unsigned side, int index, enum snake_fence_look look);
static void draw_plain_fence_piece(unsigned side, struct sprite_rect box,
  enum snake_fence_look look);
static void draw_fence_posts(void);

int snake_board_start(int width, int height, struct snake_art_files *files) {
  snake_board_stop();
  if (width <= 0 || height <= 0) return 1;
  board_px = width;
  board_tall = height;
  if (cut_plain_chips() || make_plain_bumpers()) return 1;
  if (files) {
    art.files = *files;
    *files = (struct snake_art_files){0};
  }
  art.ready = !load_art();
  if (!art.ready) free_art();
  return 0;
}

void snake_board_wait_for_art(void) {
  if (art.ready) board_field_wait(&art.boards);
}

void snake_board_restart(uint32_t seed) {
  snake_start(&game, seed | 1);
  keep_before();
  keep_rivals_before();
  view = (struct view){0};
  memset(&burst, 0, sizeof burst);
  burst.spark_ms = -1;
  memset(&rival_burst, 0, sizeof rival_burst);
  rival_burst.random = SNAKE_BURST_SEED ^ RIVAL_BURST_SALT;
  snake_gems_start(&gems, &game);
  snake_gem_burst_start(&gem_burst);
}

int snake_board_turn(enum snake_direction direction) {
  return snake_turn(&game, direction);
}

void snake_board_skip_burst(void) {
  if (!game.over) return;
  if (view.kill.active) view.kill.ms = SNAKE_KILL_MS;
  view.kill.active = 0;
  if (burst.active) end_burst();
}

unsigned snake_board_advance(int elapsed_ms) {
  unsigned events = 0;
  view.food_age_ms += elapsed_ms;
  view.bumper_age_ms += elapsed_ms;
  view.fence_ms += elapsed_ms;
  age_kill(elapsed_ms);
  snake_gem_burst_age(&gem_burst, elapsed_ms);
  snake_pass_time(&game, elapsed_ms);
  advance_respawn(elapsed_ms);
  age_chomps(elapsed_ms);
  reach_pellet(elapsed_ms);
  age_portals(elapsed_ms);
  while (!game.over && snake_step_due(&game)) events |= step();
  while (!game.over && snake_rival_step_due(&game)) events |= rival_step();
  if (!view.settled && !view.lost_ms) view.settled = game.wait_ms == 0;
  count_down(&view.bonus.ms, elapsed_ms);
  if (game.over && burst.active) advance_burst(elapsed_ms);
  age_pieces(rival_burst.pieces, RIVAL_PIECES, elapsed_ms);
  return events;
}

void snake_board_draw(const struct sprite_frame *frame, int elapsed_ms) {
  (void)elapsed_ms;
  target = frame;
  snake_gems_follow(&gems, &game, 0);
  bump = look_for_bump();
  draw_field();
  draw_shadows();
  draw_portals();
  draw_bump_sparks();
  draw_body();
  draw_food();
  draw_bumper();
  draw_rivals();
  draw_portal_flourish();
  draw_bonus();
  draw_reaching_pellet();
  draw_pieces(burst.pieces, SNAKE_BURST_POOL);
  draw_spark();
  if (art.ready) draw_pickup(&view.bonus, art.bonus_star);
  if (art.ready) draw_pieces(rival_burst.pieces, RIVAL_PIECES);
  draw_gem_pieces();
  draw_kill_effects();
  draw_fence();
}

const struct snake_game *snake_board_game(void) {
  return &game;
}

struct snake_game *snake_board_stage(void) {
  return &game;
}

int snake_board_has_art(void) {
  return art.ready;
}

int snake_board_art_board(void) {
  return board_of_level(snake_level(&game));
}

void snake_board_stop(void) {
  free_plain_chips();
  free_plain_bumpers();
  free_art();
}

static int load_art(void) {
  const struct snake_art_files *files = &art.files;
  if (!files->sprites_size || !files->cells) return 1;
  if (load_sprites() || find_sprites() || turn_gem_shards() || cast_shadows() ||
    bend_blocks()) return 1;
  art.kill.ready = !make_kill_art();
  const uint8_t *boards[SNAKE_ART_BOARDS];
  for (int i = 0; i < SNAKE_ART_BOARDS; i++) {
    boards[i] = files->boards[i];
    if (!boards[i]) return 1;
  }
  if (board_field_start(&art.boards, boards, files->board_sizes, SNAKE_ART_BOARDS, board_px,
    board_tall, 0)) return 1;
  for (int i = 0; i < SNAKE_ART_BOARDS; i++) art.files.boards[i] = NULL;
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

static int find_sprites(void) {
  char name[NAME_LIMIT];
  for (int kind = 0; kind < SNAKES; kind++) {
    const char *snake = snake_names[kind];
    for (int facing = 0; facing < DIRECTIONS; facing++) {
      snprintf(name, sizeof name, "%s-head-0-%s", snake, facing_names[facing]);
      if (!(art.heads[kind][facing] = find(name))) return 1;
    }
    if (find_jaws(kind)) return 1;
    snprintf(name, sizeof name, "%s-block", snake);
    if (!(art.blocks[kind] = find(name))) return 1;
    for (int facing = 0; facing < DIRECTIONS; facing++) {
      snprintf(name, sizeof name, "%s-tail-%s", snake, facing_names[facing]);
      if (!(art.tails[kind][facing] = find(name))) return 1;
    }
    for (int shard = 0; shard < SHARDS; shard++) {
      snprintf(name, sizeof name, "%s-shard-%d", snake, shard + 1);
      if (!(art.shards[kind][shard] = find(name))) return 1;
    }
  }
  art.spark = find("spark");
  art.bonus_star = find("bonus-star");
  return find_gems() || find_portal_sprites() || find_bumper_sprites() || !art.spark ||
    !art.bonus_star;
}

static int find_portal_sprites(void) {
  char name[NAME_LIMIT];
  for (int frame = 0; frame < PORTAL_FRAMES; frame++) {
    snprintf(name, sizeof name, "portal-%d", frame + 1);
    if (!(art.portals[frame] = find(name))) return 1;
  }
  for (int frame = 0; frame < WARP_FRAMES; frame++) {
    snprintf(name, sizeof name, "warp-%d", frame + 1);
    if (!(art.warps[frame] = find(name))) return 1;
  }
  for (int arc = 0; arc < ARCS; arc++) {
    snprintf(name, sizeof name, "arc-%d", arc + 1);
    if (!(art.arcs[arc] = find(name))) return 1;
  }
  return 0;
}

static int cast_shadows(void) {
  const int pad = (int)lroundf(cell_px() * SHADOW_BLUR);
  for (int i = 0; i < art.sheet.count; i++) {
    if (cast_shadow(&art.shadows[i], &art.sheet.images[i], pad)) return 1;
  }
  return 0;
}

static int cast_shadow(struct shadow *shadow, const struct sprite_image *image, int pad) {
  const int width = image->width + 2 * pad;
  const int height = image->height + 2 * pad;
  uint8_t *alpha = calloc((size_t)width * (size_t)height, 1);
  uint8_t *scratch = malloc((size_t)width * (size_t)height);
  if (!alpha || !scratch) {
    free(alpha);
    free(scratch);
    return 1;
  }
  for (int y = 0; y < image->height; y++) {
    const uint32_t *row = image->pixels + (size_t)y * (size_t)image->width;
    uint8_t *out = alpha + (size_t)(y + pad) * (size_t)width + pad;
    for (int x = 0; x < image->width; x++) out[x] = (uint8_t)(row[x] >> 24);
  }
  blur(alpha, scratch, width, height, (pad + 1) / 2);
  blur(alpha, scratch, width, height, pad / 2);
  free(scratch);
  *shadow = (struct shadow){alpha, width, height, pad};
  return 0;
}

static void blur(uint8_t *alpha, uint8_t *scratch, int width, int height, int radius) {
  if (radius <= 0) return;
  for (int y = 0; y < height; y++) {
    blur_line(alpha + (size_t)y * (size_t)width, scratch + (size_t)y * (size_t)width, width, 1,
      radius);
  }
  for (int x = 0; x < width; x++) blur_line(scratch + x, alpha + x, height, width, radius);
}

static void blur_line(const uint8_t *from, uint8_t *to, int count, int step, int radius) {
  const int span = 2 * radius + 1;
  int sum = 0;
  for (int i = 0; i <= radius && i < count; i++) sum += from[i * step];
  for (int i = 0; i < count; i++) {
    to[i * step] = (uint8_t)(sum / span);
    const int entering = i + radius + 1;
    const int leaving = i - radius;
    if (entering < count) sum += from[entering * step];
    if (leaving >= 0) sum -= from[leaving * step];
  }
}

static int bend_blocks(void) {
  const int pad = (int)lroundf(cell_px() * SHADOW_BLUR);
  for (int kind = 0; kind < SNAKES; kind++) {
    for (int step = 0; step < BEND_STEPS; step++) {
      const float degrees = (float)(step - BEND_STEPS / 2) * BEND_STEP_DEGREES;
      struct sprite_image *bent = &art.bent_blocks[kind][step];
      if (sprite_image_rotate(bent, art.blocks[kind], degrees / 360.0f)) return 1;
      if (cast_shadow(&art.bent_shadows[kind][step], bent, pad)) return 1;
    }
  }
  return 0;
}

static const struct sprite_image *bent_block(enum snake_kind kind, float degrees) {
  const int step = (int)lroundf(degrees / BEND_STEP_DEGREES) + BEND_STEPS / 2;
  const int kept = step < 0 ? 0 : step >= BEND_STEPS ? BEND_STEPS - 1 : step;
  return &art.bent_blocks[kind][kept];
}

static void free_shadows(void) {
  for (int i = 0; i < SPRITE_SHEET_CELLS; i++) free(art.shadows[i].alpha);
  for (int kind = 0; kind < SNAKES; kind++) {
    for (int step = 0; step < BEND_STEPS; step++) {
      free(art.bent_shadows[kind][step].alpha);
      sprite_image_free(&art.bent_blocks[kind][step]);
    }
  }
}

static int turn_gem_shards(void) {
  for (int gem = 0; gem < SNAKE_GEM_COLOURS; gem++) {
    for (int shard = 0; shard < SNAKE_GEM_SHARDS; shard++) {
      for (int turn = 0; turn < SHARD_TURNS; turn++) {
        if (sprite_image_rotate(&art.gem_shard_turns[gem][shard][turn],
          art.gem_shards[gem][shard], (float)turn / SHARD_TURNS)) return 1;
      }
    }
  }
  return 0;
}

static int find_jaws(int kind) {
  char name[NAME_LIMIT];
  for (int opening = 0; opening < JAW_OPENINGS; opening++) {
    for (int layer = 0; layer < JAW_LAYERS; layer++) {
      for (int facing = 0; facing < DIRECTIONS; facing++) {
        snprintf(name, sizeof name, "%s-jaw%d-%s-%s", snake_names[kind], opening + 1,
          jaw_layer_names[layer], facing_names[facing]);
        if (!(art.jaws[kind][opening][layer][facing] = find(name))) return 1;
      }
    }
  }
  return 0;
}

static int find_gems(void) {
  char name[NAME_LIMIT];
  for (int gem = 0; gem < SNAKE_GEM_COLOURS; gem++) {
    const char *colour = snake_gem_names[gem];
    snprintf(name, sizeof name, "gem-%s", colour);
    if (!(art.gems[gem][SNAKE_FOOD_YELLOW] = find(name))) return 1;
    snprintf(name, sizeof name, "gem-bonus-%s", colour);
    if (!(art.gems[gem][SNAKE_FOOD_ORANGE] = find(name))) return 1;
    snprintf(name, sizeof name, "pellet-%s", colour);
    if (!(art.pellets[gem] = find(name))) return 1;
    for (int shard = 0; shard < SNAKE_GEM_SHARDS; shard++) {
      snprintf(name, sizeof name, "shard-%s-%d", colour, shard + 1);
      if (!(art.gem_shards[gem][shard] = find(name))) return 1;
    }
  }
  return 0;
}

static const struct sprite_image *find(const char *name) {
  return sprite_sheet_find(&art.sheet, name);
}

static void free_art(void) {
  for (int gem = 0; gem < SNAKE_GEM_COLOURS; gem++) {
    for (int shard = 0; shard < SNAKE_GEM_SHARDS; shard++) {
      for (int turn = 0; turn < SHARD_TURNS; turn++) {
        sprite_image_free(&art.gem_shard_turns[gem][shard][turn]);
      }
    }
  }
  free_shadows();
  free_kill_art();
  board_field_stop(&art.boards);
  sprite_sheet_free(&art.sheet);
  free_files(&art.files);
  memset(&art, 0, sizeof art);
}

static void free_files(struct snake_art_files *files) {
  for (int i = 0; i < SNAKE_ART_BOARDS; i++) free((void *)files->boards[i]);
  free((void *)files->sprites);
}

static unsigned step(void) {
  view.steps++;
  keep_before();
  snake_gems_follow(&gems, &game, 0);
  const struct snake_meal meal = {game.food, gems.food_gem, game.food_kind};
  const enum snake_direction heading = game.turn_count ? game.turns[0] : game.heading;
  const enum snake_event event = snake_step(&game);
  const int zapped = (game.extras & SNAKE_ZAPPED) != 0;
  follow_gems(event);
  start_chomps(event, meal);
  const unsigned events = SNAKE_BOARD_EVENT(event) | game.extras << SNAKE_BOARD_EXTRAS_SHIFT;
  if (event == SNAKE_LIFE_LOST || event == SNAKE_CRASHED) {
    if (zapped) start_kill(before.body, before.length, heading);
    else start_burst(before.body, before.length);
  }
  if (event == SNAKE_LIFE_LOST) {
    view.lost_ms = SNAKE_RESPAWN_MS;
    keep_before();
    return events;
  }
  if (event == SNAKE_CRASHED) return events;
  if (event == SNAKE_FILLED) return events;
  if (game.bumper_steps == SNAKE_BUMPER_STEPS) view.bumper_age_ms = 0;
  if (event == SNAKE_ATE) view.food_age_ms = game.pending_ms - game.step_ms;
  return events;
}

static unsigned rival_step(void) {
  keep_rivals_before();
  snake_gems_follow(&gems, &game, 0);
  const struct snake_meal meal = {game.food, gems.food_gem, game.food_kind};
  snake_rival_step(&game);
  follow_gems(SNAKE_MOVED);
  follow_portals();
  start_chomps(SNAKE_MOVED, meal);
  if (game.extras & SNAKE_RIVAL_ATE) {
    view.food_age_ms = game.rival_pending_ms - snake_rival_step_ms(&game);
  }
  if (game.extras & SNAKE_RIVAL_BROKE) break_rivals();
  return game.extras << SNAKE_BOARD_EXTRAS_SHIFT;
}

static void keep_before(void) {
  if (before.length) before.behind = before.body[before.length - 1];
  before.length = game.length;
  memcpy(before.body, game.body, (size_t)game.length * sizeof game.body[0]);
}

static void keep_rivals_before(void) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *was = &before.rivals[r];
    if (was->length) before.rivals_behind[r] = was->body[was->length - 1];
  }
  memcpy(before.rivals, game.rivals, sizeof before.rivals);
}

static void advance_respawn(int elapsed_ms) {
  if (!view.lost_ms) return;
  advance_burst(elapsed_ms);
  if (count_down(&view.lost_ms, elapsed_ms)) return;
  view.kill.active = 0;
  end_burst();
  burst.owns_body = 0;
  view.settled = 0;
}

static void start_burst(const struct snake_cell *body, int length) {
  burst.length = length < SNAKE_CELLS ? length : SNAKE_CELLS;
  memcpy(burst.body, body, (size_t)burst.length * sizeof body[0]);
  burst.plan = snake_burst_plan(burst.length);
  burst.random = SNAKE_BURST_SEED ^ (uint32_t)burst.length;
  burst.ms = 0;
  burst.popped = 0;
  burst.spark_ms = -1;
  burst.active = 1;
  burst.owns_body = 1;
}

static void advance_burst(int elapsed_ms) {
  if (!burst.active) return;
  burst.ms += elapsed_ms;
  if (burst.spark_ms >= 0) burst.spark_ms += elapsed_ms;
  age_pieces(burst.pieces, SNAKE_BURST_POOL, elapsed_ms);
  while (burst.popped < burst.length && burst.ms >= burst.popped * burst.plan.pop_ms) {
    pop_segment(burst.popped++);
  }
}

static void pop_segment(int index) {
  if (!index) burst.spark_ms = 0;
  if (!snake_burst_bursts(&burst.plan, index)) return;
  const struct sprite_rect segment = cell_box(burst.body[index], 1.0f);
  const uint32_t colour = index ? PRIMARY : SNAKE_HEAD_COLOUR;
  for (int piece = 0; piece < burst.plan.pieces; piece++) {
    const int quarter = (piece * SNAKE_BURST_MOST_PIECES / burst.plan.pieces + index) %
      SNAKE_BURST_MOST_PIECES;
    launch_piece(segment, quarter, colour, quarter);
  }
}

static void launch_piece(struct sprite_rect segment, int quarter, uint32_t colour, int shard) {
  struct piece *piece = &burst.pieces[burst.next_piece];
  burst.next_piece = (burst.next_piece + 1) % SNAKE_BURST_POOL;
  const int half = segment.width / 2;
  const int column = quarter % 2;
  const int row = quarter / 2;
  const float px = (float)ui_px(1000) / 1000.0f;
  const float corner = atan2f(row ? 1.0f : -1.0f, column ? 1.0f : -1.0f);
  const float heading = corner + burst_between(&burst.random, -SNAKE_PIECE_TURN,
    SNAKE_PIECE_TURN);
  const float speed = SNAKE_PIECE_SPEED * px * burst_between(&burst.random, SNAKE_PIECE_SLOWEST,
    SNAKE_PIECE_FASTEST);
  *piece = (struct piece){(float)(segment.x + column * half), (float)(segment.y + row * half),
    cosf(heading) * speed, sinf(heading) * speed, 0, 0, 1, (uint8_t)shard, PLAYER, colour};
  piece->size = (int)lroundf((float)(half - ui_px(SNAKE_PIECE_INSET_PX)) *
    burst_between(&burst.random, 1.0f - SNAKE_PIECE_SIZE_SPREAD, 1.0f + SNAKE_PIECE_SIZE_SPREAD));
}

static float burst_between(uint32_t *random, float low, float high) {
  *random ^= *random << 13;
  *random ^= *random >> 17;
  *random ^= *random << 5;
  return low + (high - low) * (float)(*random >> 8) / (float)(1u << 24);
}

static void age_pieces(struct piece *pieces, int count, int elapsed_ms) {
  for (int i = 0; i < count; i++) {
    if (!pieces[i].live) continue;
    pieces[i].age_ms += elapsed_ms;
    if (pieces[i].age_ms >= SNAKE_PIECE_LIFE_MS) pieces[i].live = 0;
  }
}

static void end_burst(void) {
  burst.active = 0;
  burst.spark_ms = -1;
  for (int i = 0; i < SNAKE_BURST_POOL; i++) burst.pieces[i].live = 0;
}

static void break_rivals(void) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *was = &before.rivals[r];
    if (was->state != SNAKE_RIVAL_ACTIVE || game.rivals[r].state == SNAKE_RIVAL_ACTIVE) continue;
    for (int i = 0; i < was->length; i++) {
      const struct sprite_rect segment = cell_box(was->body[i], 1.0f);
      launch_rival_piece(segment, i % SNAKE_BURST_MOST_PIECES);
      launch_rival_piece(segment, (i + 2) % SNAKE_BURST_MOST_PIECES);
    }
  }
}

static void launch_rival_piece(struct sprite_rect segment, int quarter) {
  struct piece *piece = &rival_burst.pieces[rival_burst.next_piece];
  rival_burst.next_piece = (rival_burst.next_piece + 1) % RIVAL_PIECES;
  const int half = segment.width / 2;
  const int column = quarter % 2;
  const int row = quarter / 2;
  const float px = (float)ui_px(1000) / 1000.0f;
  const float corner = atan2f(row ? 1.0f : -1.0f, column ? 1.0f : -1.0f);
  uint32_t *random = &rival_burst.random;
  const float heading = corner + burst_between(random, -SNAKE_PIECE_TURN, SNAKE_PIECE_TURN);
  const float speed = SNAKE_PIECE_SPEED * px * burst_between(random, SNAKE_PIECE_SLOWEST,
    SNAKE_PIECE_FASTEST);
  *piece = (struct piece){(float)(segment.x + column * half), (float)(segment.y + row * half),
    cosf(heading) * speed, sinf(heading) * speed, 0, 0, 1, (uint8_t)quarter, RIVAL, BRAND_BLUE};
  piece->size = (int)lroundf((float)(half - ui_px(SNAKE_PIECE_INSET_PX)) *
    burst_between(random, 1.0f - SNAKE_PIECE_SIZE_SPREAD, 1.0f + SNAKE_PIECE_SIZE_SPREAD));
}

static void draw_field(void) {
  const struct sprite_image *field = art.ready
    ? board_field_show(&art.boards, board_of_level(snake_level(&game))) : NULL;
  floor_image = field;
  if (field) {
    sprite_copy(target, field, 0, 0);
    return;
  }
  sprite_fill(target, (struct sprite_rect){0, 0, board_px, board_tall}, SURFACE_1);
  draw_plain_grid();
}

static uint32_t plain_body_colour(enum snake_kind kind, int index, int length) {
  const uint32_t colour = kind == PLAYER ? PRIMARY : BRAND_BLUE;
  if (length < 3) return colour;
  return sprite_mix_colour(colour, SURFACE_1, PLAIN_TAIL_SHADE * (index - 1) / (length - 2));
}

static void draw_plain_grid(void) {
  const int size = (int)lroundf(cell_px());
  const int line = ui_px(1) > 1 ? ui_px(1) : 1;
  for (int column = 1; column < SNAKE_COLUMNS; column++) {
    sprite_fill(target, (struct sprite_rect){column * size - line / 2, 0, line, board_tall},
      GRID_COLOUR);
  }
  for (int row = 1; row < SNAKE_ROWS; row++) {
    sprite_fill(target, (struct sprite_rect){0, row * size - line / 2, board_px, line},
      GRID_COLOUR);
  }
}

static void draw_shadows(void) {
  if (!floor_image) return;
  casting = 1;
  draw_body();
  draw_food();
  draw_bumper();
  draw_rivals();
  draw_bonus();
  draw_reaching_pellet();
  casting = 0;
}

static const struct shadow *shadow_of(const struct sprite_image *image) {
  const char *spot = (const char *)image;
  if (spot >= (const char *)&art.kill && spot < (const char *)(&art.kill + 1)) {
    const struct sprite_image *base = kill_base(image);
    return base ? shadow_of(base) : NULL;
  }
  const ptrdiff_t bent = image - &art.bent_blocks[0][0];
  if (bent >= 0 && bent < SNAKES * BEND_STEPS) {
    const struct shadow *shadow = &art.bent_shadows[bent / BEND_STEPS][bent % BEND_STEPS];
    return shadow->alpha ? shadow : NULL;
  }
  const ptrdiff_t index = image - art.sheet.images;
  if (index < 0 || index >= art.sheet.count) return NULL;
  return art.shadows[index].alpha ? &art.shadows[index] : NULL;
}

static void draw_shadow(const struct sprite_image *image, struct sprite_rect rect) {
  const struct shadow *shadow = shadow_of(image);
  if (!shadow) return;
  const float size = cell_px();
  const int pad_x = shadow->pad * rect.width / image->width;
  const int pad_y = shadow->pad * rect.height / image->height;
  const struct sprite_rect place = {rect.x - pad_x + (int)lroundf(size * SHADOW_ACROSS),
    rect.y - pad_y + (int)lroundf(size * SHADOW_DOWN), rect.width + 2 * pad_x,
    rect.height + 2 * pad_y};
  const int left = place.x > 0 ? place.x : 0;
  const int right = place.x + place.width < target->width ? place.x + place.width : target->width;
  const int top = place.y > 0 ? place.y : 0;
  const int bottom = place.y + place.height < target->height ? place.y + place.height
    : target->height;
  for (int y = top; y < bottom; y++) {
    const int source_y = (y - place.y) * shadow->height / place.height;
    const uint8_t *mask = shadow->alpha + (size_t)source_y * (size_t)shadow->width;
    uint32_t *row = target->pixels + (size_t)y * (size_t)target->stride;
    const uint32_t *floor = floor_image->pixels + (size_t)y * (size_t)floor_image->width;
    for (int x = left; x < right; x++) {
      const int alpha = mask[(x - place.x) * shadow->width / place.width];
      if (alpha) row[x] = darker(row[x], floor[x], alpha * SHADOW_SHARE / SPRITE_FULL_OPACITY);
    }
  }
}

static void draw_shadow_turned(const struct sprite_image *image, struct sprite_turn turn) {
  const struct shadow *shadow = shadow_of(image);
  if (!shadow || turn.scale <= 0.0f) return;
  const float size = cell_px();
  const float centre_x = turn.x + size * SHADOW_ACROSS;
  const float centre_y = turn.y + size * SHADOW_DOWN;
  const float angle = turn.degrees / DEGREES_PER_RADIAN;
  const float c = cosf(angle);
  const float s = sinf(angle);
  const float reach = hypotf((float)shadow->width, (float)shadow->height) * turn.scale / 2 + 1;
  const int left = (int)fmaxf(0.0f, floorf(centre_x - reach));
  const int right = (int)fminf((float)target->width, ceilf(centre_x + reach));
  const int top = (int)fmaxf(0.0f, floorf(centre_y - reach));
  const int bottom = (int)fminf((float)target->height, ceilf(centre_y + reach));
  for (int y = top; y < bottom; y++) {
    const float dy = (float)y + 0.5f - centre_y;
    uint32_t *row = target->pixels + (size_t)y * (size_t)target->stride;
    const uint32_t *floor = floor_image->pixels + (size_t)y * (size_t)floor_image->width;
    for (int x = left; x < right; x++) {
      const float dx = (float)x + 0.5f - centre_x;
      const int source_x = (int)floorf((c * dx + s * dy) / turn.scale + (float)shadow->width / 2);
      const int source_y = (int)floorf((c * dy - s * dx) / turn.scale + (float)shadow->height / 2);
      if (source_x < 0 || source_y < 0 || source_x >= shadow->width) continue;
      if (source_y >= shadow->height) continue;
      const int alpha = shadow->alpha[(size_t)source_y * (size_t)shadow->width + source_x];
      if (alpha) row[x] = darker(row[x], floor[x], alpha * SHADOW_SHARE / SPRITE_FULL_OPACITY);
    }
  }
}

static uint32_t darker(uint32_t pixel, uint32_t floor, int dark) {
  const uint32_t keep = (uint32_t)(SPRITE_FULL_OPACITY - dark);
  uint32_t out = pixel & SPRITE_OPAQUE;
  for (int shift = 0; shift < 24; shift += 8) {
    const uint32_t shaded = ((floor >> shift) & CHANNEL_MASK) * keep / SPRITE_FULL_OPACITY;
    const uint32_t now = (pixel >> shift) & CHANNEL_MASK;
    out |= (shaded < now ? shaded : now) << shift;
  }
  return out;
}

static int board_of_level(int level) {
  int board = 0;
  while (board + 1 < SNAKE_ART_BOARDS && level >= board_first_levels[board + 1]) board++;
  return board;
}

static void draw_body(void) {
  if (view.kill.active) {
    draw_kill_body();
    return;
  }
  if (burst.owns_body) {
    const struct track still = still_track(burst.body, burst.length);
    draw_snake_cells(&still, burst.popped, 0, PLAYER, NULL);
    return;
  }
  if (game.over && view.kill.ms >= SNAKE_KILL_MS) return;
  const struct track track = player_track();
  draw_snake_cells(&track, 0, !view.settled, PLAYER, &view.chomp);
}

static void draw_snake_cells(const struct track *track, int first, int springing,
  enum snake_kind kind, const struct snake_chomp *chomp) {
  const int last = track->length - 1;
  const int tail_late = !first && last > 0 && track->share > 0.0f && moving(track, 0) &&
    !moving(track, last);
  for (int i = last; i >= first; i--) {
    if (i == last && tail_late) continue;
    if (i == 0 && tail_late) draw_cell(track, last, cell_scale(springing, last), kind, chomp);
    const float grow = tail_late && i == last - 1 && i > 0 ? track->share : 1.0f;
    draw_cell(track, i, cell_scale(springing, i) * grow, kind, chomp);
  }
}

static float cell_scale(int springing, int index) {
  if (!springing) return 1.0f;
  const int age = SNAKE_START_WAIT_MS - game.wait_ms;
  return ease_back(progress(age - index * SNAKE_CELL_DELAY_MS, CHIP_SPRING_MS));
}

static void draw_cell(const struct track *track, int index, float scale, enum snake_kind kind,
  const struct snake_chomp *chomp) {
  if (index == 0) {
    draw_head(track, scale, kind, chomp);
    return;
  }
  const struct pose pose = track_pose(track, index);
  struct spot copies[DIRECTIONS];
  const int count = seam_copies(pose_spot(pose), copies);
  for (int i = 0; i < count; i++) {
    const struct pose copy = {pose.x + copies[i].x, pose.y + copies[i].y, pose.facing,
      pose.degrees};
    draw_part(track, index, copy, scale, kind, chomp);
  }
}

static void draw_part(const struct track *track, int index, struct pose pose, float scale,
  enum snake_kind kind, const struct snake_chomp *chomp) {
  pose.x += drawing.shake.x;
  pose.y += drawing.shake.y;
  const struct spot spot = pose_spot(pose);
  const enum facing facing = pose.facing;
  const struct snake_stretch stretch = chomp ? snake_chomp_stretch(chomp, index)
    : (struct snake_stretch){1.0f, 1.0f};
  if (!art.ready) {
    const uint32_t colour = drawing.skin != SNAKE_SKIN_NORMAL
      ? snake_kill_skin_colour(drawing.skin) : plain_body_colour(kind, index, track->length);
    draw_plain_piece(pose, colour, scale, stretch);
    return;
  }
  const float size = cell_px();
  const int tail = index == track->length - 1;
  const int slot = kill_slot(kind);
  const int tail_facing = (facing + DIRECTIONS / 2) % DIRECTIONS;
  const struct sprite_image *image = tail
    ? slot >= 0 ? &art.kill.tails[slot][tail_facing] : art.tails[kind][tail_facing]
    : slot >= 0 ? &art.kill.blocks[slot] : art.blocks[kind];
  const float x = (spot.x + 0.5f) * size;
  const float y = (spot.y + 0.5f) * size;
  if (pose.degrees != 0.0f && !tail) {
    const struct sprite_image *bent = slot >= 0 ? kill_bent_block(slot, pose.degrees)
      : bent_block(kind, pose.degrees);
    draw_sprite_at(bent, x, y, scale, SPRITE_FULL_OPACITY);
    return;
  }
  if (pose.degrees != 0.0f) {
    draw_sprite_turned_at(image, x, y, scale, pose.degrees);
    return;
  }
  const struct snake_stretch turned = turned_stretch(stretch, facing);
  draw_sprite_stretched(image, x, y, scale * turned.across, scale * turned.along);
}

static void draw_head(const struct track *track, float scale, enum snake_kind kind,
  const struct snake_chomp *chomp) {
  const struct pose pose = bumped_pose(track_pose(track, 0), kind);
  struct spot copies[DIRECTIONS];
  const int count = seam_copies(pose_spot(pose), copies);
  for (int i = 0; i < count; i++) {
    const struct pose copy = {pose.x + copies[i].x, pose.y + copies[i].y, pose.facing,
      pose.degrees};
    draw_head_at(copy, track->length, scale, kind, chomp);
  }
}

static void draw_head_at(struct pose pose, int length, float scale, enum snake_kind kind,
  const struct snake_chomp *chomp) {
  pose.x += drawing.shake.x;
  pose.y += drawing.shake.y;
  const struct spot spot = pose_spot(pose);
  const enum facing facing = pose.facing;
  const struct snake_stretch squashed = {1.0f - KILL_SQUASH_ALONG * drawing.squash,
    1.0f + KILL_SQUASH_ACROSS * drawing.squash};
  const struct snake_stretch stretch = bumped_stretch(chomp ? snake_chomp_stretch(chomp, 0)
    : squashed, kind);
  const float open = chomp && art.ready ? snake_chomp_open(chomp) : 0.0f;
  const int opening = (int)lroundf(open * JAW_OPENINGS);
  if (chomp && opening <= 0) draw_swallowed_gem(facing, chomp);
  if (!art.ready) {
    const uint32_t colour = drawing.skin != SNAKE_SKIN_NORMAL
      ? snake_kill_skin_colour(drawing.skin)
      : kind == PLAYER ? SNAKE_HEAD_COLOUR : SNAKE_RIVAL_HEAD_COLOUR;
    draw_plain_piece(pose, colour, scale, stretch);
    return;
  }
  const float size = cell_px();
  float centre_x = (spot.x + 0.5f) * size;
  float centre_y = (spot.y + 0.5f) * size;
  if (length > 1) ahead_of(pose, size * HEAD_AHEAD, &centre_x, &centre_y);
  const int slot = kill_slot(kind);
  const struct sprite_image *head = slot >= 0 ? &art.kill.heads[slot][facing]
    : art.heads[kind][facing];
  const struct sprite_image *under = opening > 0
    ? art.jaws[kind][opening - 1][JAW_UNDER][facing] : NULL;
  const struct sprite_image *over = opening > 0
    ? art.jaws[kind][opening - 1][JAW_OVER][facing] : NULL;
  if (pose.degrees != 0.0f) {
    draw_sprite_turned_at(under ? under : head, centre_x, centre_y, scale, pose.degrees);
    if (!under) return;
    draw_swallowed_gem(facing, chomp);
    draw_sprite_turned_at(over, centre_x, centre_y, scale, pose.degrees);
    return;
  }
  const struct snake_stretch turned = turned_stretch(stretch, facing);
  const float across = scale * turned.across;
  const float down = scale * turned.along;
  draw_sprite_stretched(under ? under : head, centre_x, centre_y, across, down);
  if (!under) return;
  draw_swallowed_gem(facing, chomp);
  draw_sprite_stretched(over, centre_x, centre_y, across, down);
}

static void draw_swallowed_gem(enum facing facing, const struct snake_chomp *chomp) {
  const struct snake_chomp_gem pose = snake_chomp_gem_pose(chomp);
  const struct snake_meal *meal = &chomp->meal;
  if (!pose.shown || meal->gem < 0) return;
  const float size = cell_px();
  const float x = ((float)meal->cell.x + 0.5f) * size;
  const float y = ((float)meal->cell.y + 0.5f) * size;
  const struct snake_stretch turned = turned_stretch((struct snake_stretch){
    pose.size * pose.stretch, pose.size / sqrtf(pose.stretch)}, facing);
  if (art.ready) {
    const int kind = meal->kind == SNAKE_FOOD_ORANGE ? SNAKE_FOOD_ORANGE : SNAKE_FOOD_YELLOW;
    draw_sprite_stretched(art.gems[meal->gem][kind], x, y, turned.across, turned.along);
    return;
  }
  const float width = (float)cell_box(meal->cell, 1.0f).width * PLAIN_GEM_SIZE;
  const int across = (int)lroundf(width * turned.across);
  const int along = (int)lroundf(width * turned.along);
  fill_box((struct sprite_rect){(int)lroundf(x - (float)across / 2),
    (int)lroundf(y - (float)along / 2), across, along}, snake_gem_colours[meal->gem],
    (across < along ? across : along) / 2, SPRITE_FULL_OPACITY);
}

static void draw_plain_piece(struct pose pose, uint32_t colour, float scale,
  struct snake_stretch stretch) {
  if (pose.degrees != 0.0f) {
    draw_plain_turned(pose, colour, scale);
    return;
  }
  draw_plain_cell(pose_spot(pose), colour, scale, stretch, pose.facing);
}

static void draw_plain_turned(struct pose pose, uint32_t colour, float scale) {
  const float size = cell_px();
  const float centre_x = pose.x * size;
  const float centre_y = pose.y * size;
  const int step = (int)lroundf(pose.degrees / BEND_STEP_DEGREES) + BEND_STEPS / 2;
  const struct chip_mask *chip = step >= 0 && step < BEND_STEPS ? &plain_chips[step] : NULL;
  if (scale != 1.0f || !chip || !chip->alpha) {
    float points[CHIP_POINTS][2];
    chip_points(points, centre_x, centre_y, scale, pose.degrees);
    sprite_polygon(target, (const float (*)[2])points, CHIP_POINTS, colour, SPRITE_FULL_OPACITY);
    return;
  }
  const int left = (int)lroundf(centre_x) - chip->side / 2;
  const int top = (int)lroundf(centre_y) - chip->side / 2;
  for (int y = 0; y < chip->side; y++) {
    if (top + y < 0 || top + y >= target->height) continue;
    uint32_t *row = target->pixels + (size_t)(top + y) * (size_t)target->stride;
    const uint8_t *mask = chip->alpha + (size_t)y * (size_t)chip->side;
    for (int x = 0; x < chip->side; x++) {
      if (!mask[x] || left + x < 0 || left + x >= target->width) continue;
      row[left + x] = sprite_mix_colour(row[left + x], colour, mask[x]) | SPRITE_OPAQUE;
    }
  }
}

static int cut_plain_chips(void) {
  const int side = (int)ceilf((float)cell_box((struct snake_cell){0, 0}, 1.0f).width * 1.5f) + 2;
  uint32_t *canvas = malloc((size_t)side * (size_t)side * sizeof canvas[0]);
  if (!canvas) return 1;
  const struct sprite_frame frame = {canvas, side, side, side};
  for (int step = 0; step < BEND_STEPS; step++) {
    memset(canvas, 0, (size_t)side * (size_t)side * sizeof canvas[0]);
    const float degrees = (float)(step - BEND_STEPS / 2) * BEND_STEP_DEGREES;
    float points[CHIP_POINTS][2];
    chip_points(points, (float)side / 2.0f, (float)side / 2.0f, 1.0f, degrees);
    sprite_polygon(&frame, (const float (*)[2])points, CHIP_POINTS, 0xffffffU,
      SPRITE_FULL_OPACITY);
    uint8_t *alpha = malloc((size_t)side * (size_t)side);
    if (!alpha) {
      free(canvas);
      return 1;
    }
    for (int i = 0; i < side * side; i++) alpha[i] = (uint8_t)(canvas[i] >> 16);
    plain_chips[step] = (struct chip_mask){alpha, side};
  }
  free(canvas);
  return 0;
}

static void free_plain_chips(void) {
  for (int step = 0; step < BEND_STEPS; step++) free(plain_chips[step].alpha);
  memset(plain_chips, 0, sizeof plain_chips);
}

static void chip_points(float (*points)[2], float centre_x, float centre_y, float scale,
  float degrees) {
  const float half = (float)cell_box((struct snake_cell){0, 0}, scale).width / 2.0f;
  const float radius = fminf((float)ui_px(SNAKE_CHIP_RADIUS_PX), half);
  const float angle = degrees / DEGREES_PER_RADIAN;
  const float c = cosf(angle);
  const float s = sinf(angle);
  for (int corner = 0; corner < 4; corner++) {
    const float across = corner == 0 || corner == 3 ? half - radius : radius - half;
    const float down = corner < 2 ? half - radius : radius - half;
    for (int i = 0; i < CORNER_POINTS; i++) {
      const float sweep = ((float)corner + (float)i / (CORNER_POINTS - 1)) * QUARTER_TURN /
        DEGREES_PER_RADIAN;
      const float x = across + radius * cosf(sweep);
      const float y = down + radius * sinf(sweep);
      points[corner * CORNER_POINTS + i][0] = centre_x + c * x - s * y;
      points[corner * CORNER_POINTS + i][1] = centre_y + s * x + c * y;
    }
  }
}

static void draw_plain_cell(struct spot spot, uint32_t colour, float scale,
  struct snake_stretch stretch, enum facing facing) {
  const struct sprite_rect box = spot_box(spot, scale);
  const struct snake_stretch turned = turned_stretch(stretch, facing);
  const int width = (int)lroundf((float)box.width * turned.across);
  const int height = (int)lroundf((float)box.height * turned.along);
  fill_box((struct sprite_rect){box.x + (box.width - width) / 2, box.y + (box.height - height) / 2,
    width, height}, colour, ui_px(SNAKE_CHIP_RADIUS_PX), SPRITE_FULL_OPACITY);
}

static struct snake_stretch turned_stretch(struct snake_stretch stretch, enum facing facing) {
  if (facing == FACING_UP || facing == FACING_DOWN) {
    return (struct snake_stretch){stretch.along, stretch.across};
  }
  return (struct snake_stretch){stretch.across, stretch.along};
}

static void start_chomps(enum snake_event event, struct snake_meal meal) {
  if (event == SNAKE_ATE) snake_chomp_start(&view.chomp, meal, game.step_ms, game.pending_ms);
  if (!(game.extras & SNAKE_RIVAL_ATE)) return;
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game.rivals[r];
    if (rival->state != SNAKE_RIVAL_ACTIVE || !rival->length) continue;
    if (rival->body[0].x == meal.cell.x && rival->body[0].y == meal.cell.y) {
      snake_chomp_start(&view.rival_chomps[r], meal, snake_rival_step_ms(&game),
        game.rival_pending_ms);
    }
  }
}

static void age_chomps(int elapsed_ms) {
  if (snake_chomp_age(&view.chomp, elapsed_ms) && game.length) {
    scatter_gem(game.body[0], snake_chomp_next_heading(&game), view.chomp.meal.gem,
      snake_chomp_seed(game.foods_eaten, 0));
  }
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game.rivals[r];
    if (!snake_chomp_age(&view.rival_chomps[r], elapsed_ms) || !rival->length) continue;
    scatter_gem(rival->body[0], rival->heading, view.rival_chomps[r].meal.gem,
      snake_chomp_seed(game.foods_eaten, r + 1));
  }
}

static void scatter_gem(struct snake_cell head, enum snake_direction heading, int gem,
  uint32_t seed) {
  const struct sprite_rect box = cell_box(snake_chomp_mouth(head, heading), 1.0f);
  snake_gem_burst_scatter(&gem_burst, (struct snake_gem_launch){box.x, box.y, box.width,
    ui_px(SNAKE_PIECE_INSET_PX), (float)ui_px(1000) / 1000.0f, gem}, seed);
}

static void draw_food(void) {
  const float scale = ease_back(progress(view.food_age_ms, CHIP_SPRING_MS));
  const int kind = game.food_kind == SNAKE_FOOD_ORANGE ? SNAKE_FOOD_ORANGE : SNAKE_FOOD_YELLOW;
  if (!art.ready) {
    draw_plain_gem(game.food, scale, gems.food_gem, kind == SNAKE_FOOD_ORANGE);
    return;
  }
  const float size = cell_px();
  draw_sprite_at(art.gems[gems.food_gem][kind], ((float)game.food.x + 0.5f) * size,
    ((float)game.food.y + 0.5f) * size, scale, SPRITE_FULL_OPACITY);
}

static void draw_rivals(void) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    if (game.rivals[r].state != SNAKE_RIVAL_ACTIVE) continue;
    const struct track track = rival_track(r);
    draw_snake_cells(&track, 0, 0, RIVAL, &view.rival_chomps[r]);
  }
}

static void follow_portals(void) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game.rivals[r];
    const enum snake_rival_state was = before.rivals[r].state;
    struct portal *portal = &view.portals[r];
    if (rival->state == SNAKE_RIVAL_WARNING && was != SNAKE_RIVAL_WARNING) {
      *portal = (struct portal){PORTAL_OPENING, rival->entry, 0, 0};
    } else if (rival->state == SNAKE_RIVAL_WARNING) {
      portal->cell = rival->entry;
    } else if (rival->state == SNAKE_RIVAL_ACTIVE && was == SNAKE_RIVAL_WARNING) {
      portal->stage = PORTAL_ENTERED;
      portal->cell = rival->body[0];
      portal->stage_ms = 0;
    } else if (portal->stage == PORTAL_OPENING) {
      portal->stage = PORTAL_CLOSING;
      portal->stage_ms = 0;
    }
  }
}

static void age_portals(int elapsed_ms) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    struct portal *portal = &view.portals[r];
    if (portal->stage == PORTAL_SHUT) continue;
    portal->ms += elapsed_ms;
    portal->stage_ms += elapsed_ms;
    const struct snake_rival *rival = &game.rivals[r];
    const int warped = portal->stage_ms >= warp_ends_ms[WARP_FRAMES - 1];
    const int left = rival->state != SNAKE_RIVAL_ACTIVE || !rival_covers(rival, portal->cell);
    if (portal->stage == PORTAL_ENTERED && warped && left) {
      portal->stage = PORTAL_CLOSING;
      portal->stage_ms = 0;
    }
    if (portal->stage == PORTAL_CLOSING && portal->stage_ms >= PORTAL_CLOSE_MS) {
      portal->stage = PORTAL_SHUT;
    }
  }
}

static int rival_covers(const struct snake_rival *rival, struct snake_cell cell) {
  for (int i = 0; i < rival->length; i++) {
    if (rival->body[i].x == cell.x && rival->body[i].y == cell.y) return 1;
  }
  return 0;
}

static int portal_frame(const struct portal *portal) {
  const int last = PORTAL_FRAMES - 1;
  if (portal->stage == PORTAL_ENTERED) return last;
  if (portal->stage == PORTAL_CLOSING) {
    return last - portal->stage_ms * PORTAL_FRAMES / PORTAL_CLOSE_MS;
  }
  const int frame = portal->ms * PORTAL_FRAMES / PORTAL_OPEN_MS;
  return frame < last ? frame : last;
}

static void draw_portals(void) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct portal *portal = &view.portals[r];
    if (portal->stage == PORTAL_SHUT || portal_frame(portal) < 0) continue;
    if (art.ready) draw_portal(portal);
    else draw_plain_portal(portal);
  }
}

static void draw_portal(const struct portal *portal) {
  const int frame = portal_frame(portal);
  const float size = cell_px();
  const float x = ((float)portal->cell.x + 0.5f) * size;
  const float y = ((float)portal->cell.y + 0.5f) * size;
  const struct sprite_image *hatch = art.portals[frame];
  draw_sprite_at(hatch, x, y, size / (float)hatch->width, SPRITE_FULL_OPACITY);
  if (frame < PORTAL_FRAMES - 1 || portal->stage == PORTAL_CLOSING) return;
  const int swap = portal->ms / ARC_SWAP_MS % ARCS;
  const float reach = (swap ? ARC_REACH : -ARC_REACH) * size;
  draw_sprite_at(art.arcs[swap], x + reach, y + reach, 1.0f, SPRITE_FULL_OPACITY);
}

static void draw_plain_portal(const struct portal *portal) {
  const float size = cell_px();
  const float x = ((float)portal->cell.x + 0.5f) * size;
  const float y = ((float)portal->cell.y + 0.5f) * size;
  const float open = (float)(portal_frame(portal) + 1) / PORTAL_FRAMES;
  sprite_disc(target, x, y, PLAIN_PORTAL * size * open, BRAND_BLUE, SPRITE_FULL_OPACITY);
  sprite_ring(target, x, y, PLAIN_PORTAL * size, (float)ui_px(SNAKE_ENTRY_BORDER_PX), BRAND_BLUE,
    SPRITE_FULL_OPACITY);
}

static void draw_portal_flourish(void) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct portal *portal = &view.portals[r];
    if (portal->stage == PORTAL_ENTERED) draw_warp(portal);
  }
}

static void draw_warp(const struct portal *portal) {
  int frame = 0;
  while (frame < WARP_FRAMES && portal->stage_ms >= warp_ends_ms[frame]) frame++;
  if (frame >= WARP_FRAMES) return;
  const float size = cell_px();
  const float x = ((float)portal->cell.x + 0.5f) * size;
  const float y = ((float)portal->cell.y + 0.5f) * size;
  if (art.ready) {
    draw_sprite_at(art.warps[frame], x, y, 1.0f, SPRITE_FULL_OPACITY);
    return;
  }
  const float t = progress(portal->stage_ms, warp_ends_ms[WARP_FRAMES - 1]);
  const float outer = (PLAIN_WARP_FROM + (PLAIN_WARP_TO - PLAIN_WARP_FROM) * t) * size;
  sprite_ring(target, x, y, outer, (float)ui_px(SNAKE_ENTRY_BORDER_PX) * 2.0f, BRAND_BLUE,
    SPRITE_FULL_OPACITY);
  if (!frame) sprite_disc(target, x, y, PLAIN_PORTAL * size, WHITE, SPRITE_FULL_OPACITY);
}

static void draw_bonus(void) {
  for (int i = 0; i < game.bonus_count; i++) {
    draw_pellet(game.bonus[i], snake_gems_pellet(&gems, game.bonus[i]));
  }
}

static void draw_reaching_pellet(void) {
  if (view.pellet.ms > 0) draw_pellet(view.pellet.cell, view.pellet.gem);
}

static void draw_pellet(struct snake_cell cell, int gem) {
  if (!art.ready) {
    draw_plain_gem(cell, SNAKE_BONUS_SCALE, gem, 0);
    return;
  }
  const float size = cell_px();
  draw_sprite_at(art.pellets[gem], ((float)cell.x + 0.5f) * size, ((float)cell.y + 0.5f) * size,
    1.0f, SPRITE_FULL_OPACITY);
}

static void reach_pellet(int elapsed_ms) {
  if (view.pellet.ms <= 0 || count_down(&view.pellet.ms, elapsed_ms)) return;
  burst_gem(view.pellet.cell, SNAKE_BONUS_SCALE, view.pellet.gem);
  view.bonus = (struct pickup){view.pellet.cell, PICKUP_MS};
}

static void draw_plain_gem(struct snake_cell cell, float scale, int gem, int ringed) {
  const struct sprite_rect box = cell_box(cell, scale);
  if (box.width <= 0) return;
  fill_box(box, snake_gem_colours[gem], box.width / 2, SPRITE_FULL_OPACITY);
  if (ringed) {
    sprite_fill_rounded_ring(target, box, box.width / 2, ui_px(SNAKE_GEM_RING_PX),
      SNAKE_GEM_RING_COLOUR);
  }
}

static void follow_gems(enum snake_event event) {
  const int food_eaten = event == SNAKE_ATE || (game.extras & SNAKE_RIVAL_ATE);
  if (game.extras & SNAKE_BONUS_EATEN) {
    const int gem = snake_gems_pellet(&gems, game.body[0]);
    if (gem >= 0) {
      view.pellet = (struct pellet_reach){game.body[0], gem, game.step_ms - game.pending_ms};
    }
  }
  snake_gems_follow(&gems, &game, food_eaten);
}

static void burst_gem(struct snake_cell cell, float scale, int gem) {
  const struct sprite_rect box = cell_box(cell, scale);
  snake_gem_burst_launch(&gem_burst, (struct snake_gem_launch){box.x, box.y, box.width,
    (int)lroundf((float)ui_px(SNAKE_PIECE_INSET_PX) * scale), (float)ui_px(1000) / 1000.0f, gem});
}

static void draw_gem_pieces(void) {
  for (int i = 0; i < SNAKE_GEM_PIECES; i++) {
    const struct snake_gem_piece *piece = &gem_burst.pieces[i];
    if (!piece->live) continue;
    const struct snake_gem_pose pose = snake_gem_piece_pose(piece);
    const int opacity = (int)lroundf(SPRITE_FULL_OPACITY * pose.opacity);
    if (!art.ready) {
      fill_box((struct sprite_rect){pose.x, pose.y, pose.size, pose.size},
        snake_gem_colours[piece->gem], ui_px(SNAKE_PIECE_RADIUS_PX), opacity);
      continue;
    }
    const float base = (float)((int)(cell_box((struct snake_cell){0, 0}, 1.0f).width / 2) -
      ui_px(SNAKE_PIECE_INSET_PX));
    const struct sprite_image *image = art.gem_shards[piece->gem][piece->shard];
    if (piece->spin != 0.0f) {
      const float turns = pose.turn - floorf(pose.turn);
      const int turn = (int)(turns * SHARD_TURNS) % SHARD_TURNS;
      image = &art.gem_shard_turns[piece->gem][piece->shard][turn];
    }
    draw_sprite_at(image, (float)pose.x + (float)pose.size / 2,
      (float)pose.y + (float)pose.size / 2, (float)pose.size / base, opacity);
  }
}

static void draw_pieces(const struct piece *pieces, int count) {
  for (int i = 0; i < count; i++) {
    if (pieces[i].live) draw_piece(&pieces[i]);
  }
}

static void draw_piece(const struct piece *piece) {
  const float t = progress(piece->age_ms, SNAKE_PIECE_LIFE_MS);
  const float travelled = (float)SNAKE_PIECE_LIFE_MS / 1000.0f * (t - t * t / 2);
  const int size = (int)lroundf((float)piece->size * (1.0f - SNAKE_PIECE_SHRINK * t));
  const int inset = (piece->size - size) / 2;
  const int x = (int)lroundf(piece->x + piece->across * travelled) + inset;
  const int y = (int)lroundf(piece->y + piece->down * travelled) + inset;
  const int opacity = (int)lroundf(SPRITE_FULL_OPACITY *
    snake_effect_shown(piece->age_ms, SNAKE_PIECE_LIFE_MS));
  if (!art.ready) {
    fill_box((struct sprite_rect){x, y, size, size}, piece->colour, ui_px(SNAKE_PIECE_RADIUS_PX),
      opacity);
    return;
  }
  const struct sprite_image *shard = art.shards[piece->kind][piece->shard];
  const float base = (float)((int)(cell_box((struct snake_cell){0, 0}, 1.0f).width / 2) -
    ui_px(SNAKE_PIECE_INSET_PX));
  const float scale = (float)size / base;
  draw_sprite_at(shard, (float)x + (float)size / 2, (float)y + (float)size / 2, scale, opacity);
}

static void draw_spark(void) {
  if (!art.ready || burst.spark_ms < 0 || burst.spark_ms >= SNAKE_PIECE_LIFE_MS) return;
  const float t = progress(burst.spark_ms, SNAKE_PIECE_LIFE_MS);
  const float size = cell_px();
  const struct snake_cell head = burst.body[0];
  draw_sprite_at(art.spark, ((float)head.x + 0.5f) * size, ((float)head.y + 0.5f) * size,
    SPARK_START + (1.0f - SPARK_START) * t,
    (int)lroundf(SPRITE_FULL_OPACITY * snake_effect_shown(burst.spark_ms, SNAKE_PIECE_LIFE_MS)));
}

static void draw_pickup(const struct pickup *pickup, const struct sprite_image *image) {
  if (!pickup->ms) return;
  const float t = 1.0f - (float)pickup->ms / PICKUP_MS;
  const float size = cell_px();
  const float x = ((float)pickup->cell.x + 0.5f) * size;
  draw_sprite_at(image, x, ((float)pickup->cell.y + 0.5f) * size,
    PICKUP_START + (1.0f - PICKUP_START) * t,
    (int)lroundf(SPRITE_FULL_OPACITY * snake_effect_shown(PICKUP_MS - pickup->ms, PICKUP_MS)));
}

static struct track player_track(void) {
  return (struct track){game.body, before.body, game.length, before.length, glide_share(),
    heading_facing(game.heading), before.behind};
}

static struct track rival_track(int r) {
  const struct snake_rival *rival = &game.rivals[r];
  const struct snake_rival *was = &before.rivals[r];
  const int was_length = was->state == SNAKE_RIVAL_ACTIVE ? was->length : 0;
  return (struct track){rival->body, was->body, rival->length, was_length, rival_glide_share(),
    heading_facing(rival->heading), before.rivals_behind[r]};
}

static struct track still_track(const struct snake_cell *body, int length) {
  return (struct track){body, body, length, length, 0.0f, FACING_RIGHT, body[0]};
}

static struct snake_cell track_from(const struct track *track, int index) {
  if (index >= track->from_length) return track->to[index];
  const struct snake_cell to = track->to[index];
  const struct snake_cell from = beside(to, track->from[index]);
  return abs(to.x - from.x) + abs(to.y - from.y) == 1 ? from : to;
}

static int moving(const struct track *track, int index) {
  const struct snake_cell from = track_from(track, index);
  const struct snake_cell to = track->to[index];
  return from.x != to.x || from.y != to.y;
}

static struct pose track_pose(const struct track *track, int index) {
  if (!moving(track, index)) return still_pose(track, index);
  if (index == 0) return head_pose(track);
  const struct snake_cell from = track_from(track, index);
  const struct snake_cell to = track->to[index];
  const float share = track->share;
  if (share < 0.5f) return bend_pose(cell_behind(track, index), from, to, share + 0.5f);
  return bend_pose(from, to, track->to[index - 1], share - 0.5f);
}

static struct pose still_pose(const struct track *track, int index) {
  const struct snake_cell cell = track->to[index];
  const enum facing facing = index || track->length > 1 ? track_facing(track, index)
    : track->alone;
  return (struct pose){(float)cell.x + 0.5f, (float)cell.y + 0.5f, facing, 0.0f};
}

static struct pose head_pose(const struct track *track) {
  const struct snake_cell from = track_from(track, 0);
  const struct snake_cell to = track->to[0];
  const float share = track->share;
  const struct pose straight = {(float)from.x + 0.5f + (float)(to.x - from.x) * share,
    (float)from.y + 0.5f + (float)(to.y - from.y) * share, facing_of(from, to), 0.0f};
  if (track->length < 2) return straight;
  const struct snake_cell behind = cell_behind(track, 0);
  const int turn = (from.x - behind.x) * (to.y - from.y) - (from.y - behind.y) * (to.x - from.x);
  if (!turn) return straight;
  const float part = share < HEAD_TURN_SHARE ? share / HEAD_TURN_SHARE : 1.0f;
  const float done = part * (2.0f - part);
  return (struct pose){straight.x, straight.y, straight.facing,
    (float)turn * QUARTER_TURN * (done - 1.0f)};
}

static struct pose bend_pose(struct snake_cell behind_cell, struct snake_cell cell,
  struct snake_cell ahead_cell, float along) {
  const struct snake_cell behind = beside(cell, behind_cell);
  const struct snake_cell ahead = beside(cell, ahead_cell);
  const int in_x = cell.x - behind.x;
  const int in_y = cell.y - behind.y;
  const int out_x = ahead.x - cell.x;
  const int out_y = ahead.y - cell.y;
  const int turn = in_x * out_y - in_y * out_x;
  if (!turn) {
    return (struct pose){(float)cell.x + 0.5f + (float)in_x * (along - 0.5f),
      (float)cell.y + 0.5f + (float)in_y * (along - 0.5f), facing_of(behind, cell), 0.0f};
  }
  const float corner_x = (float)cell.x + 0.5f + 0.5f * (float)(out_x - in_x);
  const float corner_y = (float)cell.y + 0.5f + 0.5f * (float)(out_y - in_y);
  const float angle = along * QUARTER_TURN / DEGREES_PER_RADIAN;
  const float x = corner_x + 0.5f * (cosf(angle) * (float)-out_x + sinf(angle) * (float)in_x);
  const float y = corner_y + 0.5f * (cosf(angle) * (float)-out_y + sinf(angle) * (float)in_y);
  if (along < 0.5f) {
    return (struct pose){x, y, facing_of(behind, cell), (float)turn * QUARTER_TURN * along};
  }
  return (struct pose){x, y, facing_of(cell, ahead), (float)turn * QUARTER_TURN * (along - 1.0f)};
}

static struct snake_cell cell_behind(const struct track *track, int index) {
  const struct snake_cell from = track_from(track, index);
  const struct snake_cell to = track->to[index];
  const struct snake_cell candidate = index + 1 < track->from_length
    ? track->from[index + 1] : track->behind;
  if (adjacent(candidate, from)) return beside(from, candidate);
  return (struct snake_cell){(int8_t)(2 * from.x - to.x), (int8_t)(2 * from.y - to.y)};
}

static int adjacent(struct snake_cell one, struct snake_cell other) {
  const struct snake_cell near = beside(one, other);
  return abs(one.x - near.x) + abs(one.y - near.y) == 1;
}

static struct snake_cell beside(struct snake_cell anchor, struct snake_cell cell) {
  int x = cell.x;
  int y = cell.y;
  if (x - anchor.x > SNAKE_COLUMNS / 2) x -= SNAKE_COLUMNS;
  if (anchor.x - x > SNAKE_COLUMNS / 2) x += SNAKE_COLUMNS;
  if (y - anchor.y > SNAKE_ROWS / 2) y -= SNAKE_ROWS;
  if (anchor.y - y > SNAKE_ROWS / 2) y += SNAKE_ROWS;
  return (struct snake_cell){(int8_t)x, (int8_t)y};
}

static int seam_copies(struct spot spot, struct spot *copies) {
  int count = 0;
  copies[count++] = (struct spot){0.0f, 0.0f};
  const float across = spot.x < 0.0f ? (float)SNAKE_COLUMNS
    : spot.x > (float)(SNAKE_COLUMNS - 1) ? -(float)SNAKE_COLUMNS : 0.0f;
  const float down = spot.y < 0.0f ? (float)SNAKE_ROWS
    : spot.y > (float)(SNAKE_ROWS - 1) ? -(float)SNAKE_ROWS : 0.0f;
  if (across != 0.0f) copies[count++] = (struct spot){across, 0.0f};
  if (down != 0.0f) copies[count++] = (struct spot){0.0f, down};
  if (across != 0.0f && down != 0.0f) copies[count++] = (struct spot){across, down};
  return count;
}

static struct spot pose_spot(struct pose pose) {
  return (struct spot){pose.x - 0.5f, pose.y - 0.5f};
}

static void ahead_of(struct pose pose, float reach, float *x, float *y) {
  const float base_x = pose.facing == FACING_RIGHT ? 1.0f : pose.facing == FACING_LEFT ? -1.0f
    : 0.0f;
  const float base_y = pose.facing == FACING_DOWN ? 1.0f : pose.facing == FACING_UP ? -1.0f
    : 0.0f;
  const float angle = pose.degrees / DEGREES_PER_RADIAN;
  *x += reach * (cosf(angle) * base_x - sinf(angle) * base_y);
  *y += reach * (sinf(angle) * base_x + cosf(angle) * base_y);
}

static enum facing track_facing(const struct track *track, int index) {
  if (moving(track, index)) return facing_of(track_from(track, index), track->to[index]);
  if (index > 0) return facing_of(track->to[index], track->to[index - 1]);
  return facing_of(track->to[1], track->to[0]);
}

static float rival_glide_share(void) {
  const int step_ms = snake_rival_step_ms(&game);
  if (step_ms <= 0 || game.over) return 1.0f;
  const float share = (float)game.rival_pending_ms / (float)step_ms;
  return share < 1.0f ? share : 1.0f;
}

static float glide_share(void) {
  if (game.step_ms <= 0 || game.over) return 1.0f;
  const float share = (float)game.pending_ms / (float)game.step_ms;
  return share < 1.0f ? share : 1.0f;
}

static enum facing heading_facing(enum snake_direction heading) {
  if (heading == SNAKE_UP) return FACING_UP;
  if (heading == SNAKE_DOWN) return FACING_DOWN;
  return heading == SNAKE_LEFT ? FACING_LEFT : FACING_RIGHT;
}

static struct spot cell_spot(struct snake_cell cell) {
  return (struct spot){(float)cell.x, (float)cell.y};
}

static enum facing facing_of(struct snake_cell from, struct snake_cell to_cell) {
  const struct snake_cell to = beside(from, to_cell);
  if (to.x != from.x) return to.x > from.x ? FACING_RIGHT : FACING_LEFT;
  return to.y > from.y ? FACING_DOWN : FACING_UP;
}

static struct sprite_rect cell_box(struct snake_cell cell, float scale) {
  return spot_box(cell_spot(cell), scale);
}

static struct sprite_rect spot_box(struct spot spot, float scale) {
  const int size = (int)lroundf(cell_px());
  const int inset = ui_px(SNAKE_CHIP_INSET_PX);
  const int width = size - 2 * inset;
  const int scaled = (int)lroundf((float)width * scale);
  return (struct sprite_rect){(int)lroundf(spot.x * (float)size) + inset + (width - scaled) / 2,
    (int)lroundf(spot.y * (float)size) + inset + (width - scaled) / 2, scaled, scaled};
}

static void fill_box(struct sprite_rect box, uint32_t colour, int radius, int opacity) {
  if (box.width <= 0 || box.height <= 0 || opacity <= 0) return;
  sprite_fill_rounded_blend(target, box, radius, colour, opacity);
}

static void draw_sprite_at(const struct sprite_image *image, float centre_x, float centre_y,
  float scale, int opacity) {
  const int width = (int)lroundf((float)image->width * scale);
  const int height = (int)lroundf((float)image->height * scale);
  if (width <= 0 || height <= 0) return;
  const struct sprite_rect rect = {(int)lroundf(centre_x - (float)width / 2),
    (int)lroundf(centre_y - (float)height / 2), width, height};
  if (casting) {
    draw_shadow(image, rect);
    return;
  }
  sprite_draw_fitted(target, image, rect, opacity);
}

static void draw_sprite_turned_at(const struct sprite_image *image, float centre_x,
  float centre_y, float scale, float degrees) {
  const struct sprite_turn turn = {centre_x, centre_y, scale, degrees};
  if (casting) {
    draw_shadow_turned(image, turn);
    return;
  }
  sprite_draw_turned(target, image, turn, SPRITE_FULL_OPACITY);
}

static void draw_sprite_stretched(const struct sprite_image *image, float centre_x,
  float centre_y, float across, float down) {
  const int width = (int)lroundf((float)image->width * across);
  const int height = (int)lroundf((float)image->height * down);
  if (width <= 0 || height <= 0) return;
  const struct sprite_rect rect = {(int)lroundf(centre_x - (float)width / 2),
    (int)lroundf(centre_y - (float)height / 2), width, height};
  if (casting) {
    draw_shadow(image, rect);
    return;
  }
  sprite_draw_fitted(target, image, rect, SPRITE_FULL_OPACITY);
}

static float cell_px(void) {
  return (float)board_px / SNAKE_COLUMNS;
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

static int count_down(int *timer, int elapsed_ms) {
  *timer = *timer > elapsed_ms ? *timer - elapsed_ms : 0;
  return *timer;
}

static int make_plain_bumpers(void) {
  const uint32_t colours[BUMPER_LOOKS] = {SNAKE_BUMPER_COLOUR, SNAKE_BUMPER_LIT_COLOUR};
  const int tall = (int)lroundf(cell_px() * PLAIN_BUMPER_TALL);
  const int wide = (int)lroundf(cell_px() * PLAIN_BUMPER_WIDE);
  for (int look = 0; look < BUMPER_LOOKS; look++) {
    struct sprite_image *image = &plain_bumpers[look];
    if (sprite_image_make(image, wide, tall)) return 1;
    snake_bumper_glyph(image->pixels, wide, tall, colours[look]);
    if (sprite_image_prepare(image)) return 1;
  }
  return 0;
}

static void free_plain_bumpers(void) {
  for (int look = 0; look < BUMPER_LOOKS; look++) sprite_image_free(&plain_bumpers[look]);
}

static int find_bumper_sprites(void) {
  char name[NAME_LIMIT];
  art.bumpers[0] = find("bumper");
  art.bumpers[1] = find("bumper-lit");
  for (int frame = 0; frame < SNAKE_BUMP_FRAMES; frame++) {
    snprintf(name, sizeof name, "bump-spark-%d", frame + 1);
    if (!(art.bump_sparks[frame] = find(name))) return 1;
  }
  return !art.bumpers[0] || !art.bumpers[1];
}

static void draw_bumper(void) {
  if (game.bumper_steps <= 0) return;
  const int lit = snake_bumper_lit(&game);
  const struct sprite_image *image = art.ready ? art.bumpers[lit] : &plain_bumpers[lit];
  if (!image->pixels) return;
  const float size = cell_px();
  const float scale = ease_back(progress(view.bumper_age_ms, CHIP_SPRING_MS));
  draw_sprite_at(image, ((float)game.bumper.x + 0.5f) * size, ((float)game.bumper.y + 0.5f) * size,
    scale, SPRITE_FULL_OPACITY);
}

static struct bump_look look_for_bump(void) {
  const struct bump_look none = {-1, SNAKE_RIGHT, 0.0f, 0};
  if (game.over || burst.owns_body || view.kill.active || game.length < 1) return none;
  struct bump_look look = none;
  if (game.bump_ms > 0) {
    look.frame = SNAKE_BUMP_STRETCH;
    look.wall = game.bumped_heading;
  } else {
    enum snake_direction toward;
    if (game.wait_ms > 0 || !snake_bump_ahead(&game, &toward)) return none;
    const int left_ms = game.step_ms - game.pending_ms;
    look.wall = toward;
    if (left_ms <= 2 * SNAKE_BUMP_TOUCH_MS) {
      look.frame = left_ms > SNAKE_BUMP_TOUCH_MS ? SNAKE_BUMP_TOUCH : SNAKE_BUMP_SQUASH;
    }
  }
  look.active = 1;
  look.reach = fminf(0.0f, snout_room(look));
  return look;
}

static struct pose bumped_pose(struct pose pose, enum snake_kind kind) {
  if (kind != PLAYER || !bump.active) return pose;
  const struct spot push = heading_vector(bump.wall);
  pose.x += push.x * bump.reach;
  pose.y += push.y * bump.reach;
  return pose;
}

static float snout_room(struct bump_look look) {
  const struct track track = player_track();
  const struct pose head = track_pose(&track, 0);
  const struct spot out = heading_vector(look.wall);
  const float to_edge = out.x > 0.0f ? (float)SNAKE_COLUMNS - head.x : out.x < 0.0f ? head.x
    : out.y > 0.0f ? (float)SNAKE_ROWS - head.y : head.y;
  const float along = look.frame >= 0 ? snake_bump_frame(look.frame).along : 1.0f;
  if (!art.ready) {
    const float half = (float)cell_box((struct snake_cell){0, 0}, 1.0f).width / 2.0f / cell_px();
    return to_edge - half * along;
  }
  const struct sprite_image *image = art.heads[PLAYER][FACING_RIGHT];
  const float half = (float)image->width / 2.0f / cell_px();
  return to_edge - half * along - HEAD_AHEAD;
}

static struct snake_stretch bumped_stretch(struct snake_stretch stretch, enum snake_kind kind) {
  if (kind != PLAYER || bump.frame < 0) return stretch;
  const struct snake_bump_frame squash = snake_bump_frame(bump.frame);
  return (struct snake_stretch){stretch.along * squash.along, stretch.across * squash.across};
}

static void draw_bump_sparks(void) {
  const int frame = bump.frame;
  if (frame < 0 || casting) return;
  const struct spot inward = heading_vector(bump.wall);
  const struct spot head = {(float)game.body[0].x + 0.5f, (float)game.body[0].y + 0.5f};
  const struct spot wall = {head.x + inward.x * 0.5f, head.y + inward.y * 0.5f};
  const struct spot along = {-inward.y, inward.x};
  const struct spot back = {-inward.x, -inward.y};
  if (art.ready) draw_painted_sparks(frame, wall, back, along);
  else draw_plain_sparks(frame, wall, back, along);
}

static void draw_painted_sparks(int frame, struct spot wall, struct spot inward,
  struct spot along) {
  const struct sprite_image *spray = art.bump_sparks[frame];
  const float size = cell_px();
  const float tilt = BUMP_SPARK_TILT / DEGREES_PER_RADIAN;
  for (int side = -1; side <= 1; side += 2) {
    const float way_x = inward.x * cosf(tilt) + along.x * (float)side * sinf(tilt);
    const float way_y = inward.y * cosf(tilt) + along.y * (float)side * sinf(tilt);
    const float origin_x = (wall.x + along.x * (float)side * BUMP_SPARK_SPREAD) * size;
    const float origin_y = (wall.y + along.y * (float)side * BUMP_SPARK_SPREAD) * size;
    const float reach = (float)spray->height / 2.0f;
    const struct sprite_turn turn = {origin_x + way_x * reach, origin_y + way_y * reach, 1.0f,
      atan2f(way_x, -way_y) * DEGREES_PER_RADIAN};
    sprite_draw_turned(target, spray, turn, SPRITE_FULL_OPACITY);
  }
}

static void draw_plain_sparks(int frame, struct spot wall, struct spot inward, struct spot along) {
  const struct snake_bump_spark *marks = snake_bump_sparks(frame);
  const float size = cell_px();
  for (int side = -1; side <= 1; side += 2) {
    const float origin_x = wall.x + along.x * (float)side * PLAIN_SPARK_SPREAD +
      inward.x * PLAIN_SPARK_INSET;
    const float origin_y = wall.y + along.y * (float)side * PLAIN_SPARK_SPREAD +
      inward.y * PLAIN_SPARK_INSET;
    for (int i = 0; i < SNAKE_BUMP_SPARKS; i++) {
      const float angle = (180.0f - marks[i].degrees) / DEGREES_PER_RADIAN;
      const float way_x = inward.x * cosf(angle) + along.x * (float)side * sinf(angle);
      const float way_y = inward.y * cosf(angle) + along.y * (float)side * sinf(angle);
      const float ends[4] = {(origin_x + way_x * marks[i].near) * size,
        (origin_y + way_y * marks[i].near) * size, (origin_x + way_x * marks[i].far) * size,
        (origin_y + way_y * marks[i].far) * size};
      if (marks[i].far - marks[i].near < PLAIN_SPARK_SHORTEST) {
        sprite_disc(target, ends[2], ends[3], PLAIN_SPARK_DOT * size, SNAKE_BUMP_SPARK_COLOUR,
          SPRITE_FULL_OPACITY);
        continue;
      }
      sprite_segment(target, ends, PLAIN_SPARK_WIDTH * size, 1, SNAKE_BUMP_SPARK_COLOUR,
        SPRITE_FULL_OPACITY);
    }
  }
}

static struct spot heading_vector(enum snake_direction heading) {
  if (heading == SNAKE_UP) return (struct spot){0.0f, -1.0f};
  if (heading == SNAKE_DOWN) return (struct spot){0.0f, 1.0f};
  return heading == SNAKE_LEFT ? (struct spot){-1.0f, 0.0f} : (struct spot){1.0f, 0.0f};
}

static int make_kill_art(void) {
  for (int slot = 0; slot < KILL_SKINS; slot++) {
    if (skin_body(slot, (enum snake_kill_skin)(SNAKE_SKIN_XRAY + slot))) return 1;
  }
  return find_kill_sprites();
}

static int skin_body(int slot, enum snake_kill_skin skin) {
  struct kill_art *kill = &art.kill;
  for (int facing = 0; facing < DIRECTIONS; facing++) {
    if (recolour(&kill->heads[slot][facing], art.heads[PLAYER][facing], skin) ||
      recolour(&kill->tails[slot][facing], art.tails[PLAYER][facing], skin)) return 1;
  }
  if (recolour(&kill->blocks[slot], art.blocks[PLAYER], skin)) return 1;
  for (int step = 0; step < BEND_STEPS; step++) {
    if (recolour(&kill->bent[slot][step], &art.bent_blocks[PLAYER][step], skin)) return 1;
  }
  return 0;
}

static int find_kill_sprites(void) {
  struct kill_art *kill = &art.kill;
  const struct sprite_image *skull = find("electric-skull");
  const struct sprite_image *tailbone = find("electric-tailbone");
  kill->vertebrae[0] = find("electric-vertebra");
  kill->crack = find("stone-crack");
  if (!skull || !tailbone || !kill->vertebrae[0] || !kill->crack) return 1;
  if (sprite_image_quarter_turn(&kill->vertebra_turn, kill->vertebrae[0])) return 1;
  kill->vertebrae[1] = &kill->vertebra_turn;
  if (turn_from(kill->skull_turns, kill->skulls, skull, FACING_UP) ||
    turn_from(kill->tailbone_turns, kill->tailbones, tailbone, FACING_DOWN)) return 1;
  return find_frames(kill->shocks, "electric-shock", SNAKE_KILL_SHOCK_FRAMES) ||
    find_frames(kill->soot, "electric-soot", SNAKE_KILL_SOOT_FRAMES) ||
    find_frames(kill->flames, "fire-flame", SNAKE_KILL_FLAME_FRAMES) ||
    find_frames(kill->ash, "fire-ash", SNAKE_KILL_ASH_FRAMES) ||
    find_frames(kill->dust, "stone-dust", SNAKE_KILL_DUST_FRAMES) ||
    find_frames(kill->rocks, "stone-rock", SNAKE_KILL_ROCKS);
}

static int find_frames(const struct sprite_image **images, const char *stem, int count) {
  char name[NAME_LIMIT];
  for (int frame = 0; frame < count; frame++) {
    snprintf(name, sizeof name, "%s-%d", stem, frame + 1);
    if (!(images[frame] = find(name))) return 1;
  }
  return 0;
}

static int turn_from(struct sprite_image *turns, const struct sprite_image **looks,
  const struct sprite_image *base, int first) {
  looks[first] = base;
  for (int turn = 0; turn < DIRECTIONS - 1; turn++) {
    if (sprite_image_quarter_turn(&turns[turn], looks[(first + turn) % DIRECTIONS])) return 1;
    looks[(first + turn + 1) % DIRECTIONS] = &turns[turn];
  }
  return 0;
}

static int recolour(struct sprite_image *out, const struct sprite_image *from,
  enum snake_kill_skin skin) {
  if (sprite_image_make(out, from->width, from->height)) return 1;
  const size_t count = (size_t)from->width * (size_t)from->height;
  for (size_t i = 0; i < count; i++) {
    const uint32_t pixel = from->pixels[i];
    const uint32_t alpha = pixel >> 24;
    if (!alpha) {
      out->pixels[i] = 0;
      continue;
    }
    const float light = (0.299f * (float)(pixel >> 16 & 0xff) +
      0.587f * (float)(pixel >> 8 & 0xff) + 0.114f * (float)(pixel & 0xff)) / (float)alpha;
    out->pixels[i] = alpha << 24 | skin_tone(skin, fminf(light, 1.0f));
  }
  return sprite_image_prepare(out);
}

static uint32_t skin_tone(enum snake_kill_skin skin, float light) {
  if (skin == SNAKE_SKIN_XRAY) return blend_colour(XRAY_DARK, XRAY_LIGHT, powf(light, XRAY_GAMMA));
  if (skin == SNAKE_SKIN_STONE) return blend_colour(STONE_DARK, STONE_LIGHT, light);
  if (light > CHARRED_EMBER_LIGHT) return CHARRED_EMBER_COLOUR;
  return blend_colour(CHARRED_DARK, CHARRED_LIGHT, light);
}

static uint32_t blend_colour(uint32_t dark, uint32_t light, float share) {
  return sprite_mix_colour(dark, light, (int)lroundf(share * SPRITE_FULL_OPACITY));
}

static void free_kill_art(void) {
  struct kill_art *kill = &art.kill;
  for (int slot = 0; slot < KILL_SKINS; slot++) {
    for (int facing = 0; facing < DIRECTIONS; facing++) {
      sprite_image_free(&kill->heads[slot][facing]);
      sprite_image_free(&kill->tails[slot][facing]);
    }
    sprite_image_free(&kill->blocks[slot]);
    for (int step = 0; step < BEND_STEPS; step++) sprite_image_free(&kill->bent[slot][step]);
  }
  for (int turn = 0; turn < DIRECTIONS - 1; turn++) {
    sprite_image_free(&kill->skull_turns[turn]);
    sprite_image_free(&kill->tailbone_turns[turn]);
  }
  sprite_image_free(&kill->vertebra_turn);
}

static int kill_slot(enum snake_kind kind) {
  if (kind != PLAYER || !art.kill.ready) return -1;
  if (drawing.skin < SNAKE_SKIN_XRAY || drawing.skin > SNAKE_SKIN_STONE) return -1;
  return drawing.skin - SNAKE_SKIN_XRAY;
}

static const struct sprite_image *kill_base(const struct sprite_image *image) {
  const struct kill_art *kill = &art.kill;
  for (int slot = 0; slot < KILL_SKINS; slot++) {
    if (image == &kill->blocks[slot]) return art.blocks[PLAYER];
    for (int facing = 0; facing < DIRECTIONS; facing++) {
      if (image == &kill->heads[slot][facing]) return art.heads[PLAYER][facing];
      if (image == &kill->tails[slot][facing]) return art.tails[PLAYER][facing];
    }
    for (int step = 0; step < BEND_STEPS; step++) {
      if (image == &kill->bent[slot][step]) return &art.bent_blocks[PLAYER][step];
    }
  }
  return NULL;
}

static const struct sprite_image *kill_bent_block(int slot, float degrees) {
  const int step = (int)lroundf(degrees / BEND_STEP_DEGREES) + BEND_STEPS / 2;
  const int kept = step < 0 ? 0 : step >= BEND_STEPS ? BEND_STEPS - 1 : step;
  return &art.kill.bent[slot][kept];
}

static void start_kill(const struct snake_cell *body, int length, enum snake_direction heading) {
  struct kill *kill = &view.kill;
  kill->length = length < SNAKE_CELLS ? length : SNAKE_CELLS;
  memcpy(kill->body, body, (size_t)kill->length * sizeof body[0]);
  kill->kind = snake_fence_kind(&game);
  const struct spot out = heading_vector(heading);
  kill->hit = (struct spot){(float)body[0].x + 0.5f + out.x * 0.5f,
    (float)body[0].y + 0.5f + out.y * 0.5f};
  kill->ms = 0;
  kill->active = 1;
}

static void age_kill(int elapsed_ms) {
  if (!view.kill.active) return;
  view.kill.ms += elapsed_ms;
  if (view.kill.ms >= SNAKE_KILL_MS) view.kill.active = 0;
}

static void draw_kill_body(void) {
  const struct kill *kill = &view.kill;
  const struct track still = still_track(kill->body, kill->length);
  if (!casting && snake_kill_crack_shown(kill->kind, kill->ms)) draw_crack(kill->hit);
  for (int i = kill->length - 1; i >= 0; i--) {
    const struct snake_kill_part part = snake_kill_part(kill->kind, kill->ms, i, kill->length);
    if (part.skin == SNAKE_SKIN_GONE || part.skin == SNAKE_SKIN_ASH) continue;
    drawing = (struct kill_look){part.skin, {part.shake_x, part.shake_y}, i ? 0.0f : part.squash};
    draw_cell(&still, i, 1.0f, PLAYER, NULL);
  }
  drawing = (struct kill_look){SNAKE_SKIN_NORMAL, {0.0f, 0.0f}, 0.0f};
}

static void draw_kill_effects(void) {
  const struct kill *kill = &view.kill;
  if (!kill->active || casting) return;
  const struct track still = still_track(kill->body, kill->length);
  for (int i = kill->length - 1; i >= 0; i--) {
    const struct snake_kill_part part = snake_kill_part(kill->kind, kill->ms, i, kill->length);
    const struct spot at = kill_spot(&still, i, part);
    if (art.ready && art.kill.ready && part.skin == SNAKE_SKIN_XRAY) {
      draw_bone(i, kill->length, track_pose(&still, i).facing, at);
    }
    if (part.skin == SNAKE_SKIN_ASH) draw_ash(part.ash_frame, at);
  }
  for (int i = kill->length - 1; i >= 0; i--) {
    const struct snake_kill_part part = snake_kill_part(kill->kind, kill->ms, i, kill->length);
    if (part.effect != SNAKE_EFFECT_NONE) draw_kill_effect(part, kill_spot(&still, i, part), i);
  }
}

static struct spot kill_spot(const struct track *track, int index, struct snake_kill_part part) {
  const struct pose pose = track_pose(track, index);
  const float size = cell_px();
  float x = (pose.x + part.shake_x) * size;
  float y = (pose.y + part.shake_y) * size;
  if (index == 0 && track->length > 1 && art.ready) ahead_of(pose, size * HEAD_AHEAD, &x, &y);
  return (struct spot){x, y};
}

static void draw_bone(int index, int length, enum facing facing, struct spot at) {
  const struct kill_art *kill = &art.kill;
  const int upright = facing == FACING_UP || facing == FACING_DOWN;
  const struct sprite_image *bone = index == 0 ? kill->skulls[facing]
    : index == length - 1 ? kill->tailbones[(facing + DIRECTIONS / 2) % DIRECTIONS]
    : kill->vertebrae[upright ? 0 : 1];
  draw_sprite_at(bone, at.x, at.y, 1.0f, SPRITE_FULL_OPACITY);
}

static void draw_ash(int frame, struct spot at) {
  if (art.ready && art.kill.ready) {
    draw_sprite_at(art.kill.ash[frame], at.x, at.y, 1.0f, SPRITE_FULL_OPACITY);
    return;
  }
  const float size = cell_px();
  const int wide = (int)lroundf(size * KILL_ASH_WIDE * (frame ? 1.15f : 1.0f));
  const int tall = (int)lroundf(size * KILL_ASH_TALL * (frame ? 0.8f : 1.0f));
  fill_box((struct sprite_rect){(int)lroundf(at.x) - wide / 2, (int)lroundf(at.y) - tall / 2,
    wide, tall}, snake_kill_skin_colour(SNAKE_SKIN_ASH), tall / 2, SPRITE_FULL_OPACITY);
}

static void draw_kill_effect(struct snake_kill_part part, struct spot at, int index) {
  if (part.effect == SNAKE_EFFECT_ROCKS) {
    draw_rocks(part.rocks_reach, at, index);
    return;
  }
  if (!art.ready || !art.kill.ready) {
    draw_plain_kill_effect(part, at);
    return;
  }
  const struct kill_art *kill = &art.kill;
  const struct sprite_image *image = part.effect == SNAKE_EFFECT_SHOCK
    ? kill->shocks[part.effect_frame] : part.effect == SNAKE_EFFECT_SOOT
    ? kill->soot[part.effect_frame] : part.effect == SNAKE_EFFECT_FLAME
    ? kill->flames[part.effect_frame] : kill->dust[part.effect_frame];
  draw_sprite_at(image, at.x, at.y, 1.0f, SPRITE_FULL_OPACITY);
}

static void draw_plain_kill_effect(struct snake_kill_part part, struct spot at) {
  const float size = cell_px();
  const float scale = snake_kill_effect_size(part.effect, part.effect_frame);
  const uint32_t colour = snake_kill_effect_colour(part.effect);
  if (part.effect == SNAKE_EFFECT_SHOCK) {
    draw_cross(at, size * KILL_EFFECT_RADIUS * scale, size * KILL_SHOCK_WIDTH, colour,
      part.effect_frame % 2);
    return;
  }
  sprite_disc(target, at.x, at.y, size * KILL_EFFECT_RADIUS * scale, colour, SPRITE_FULL_OPACITY);
}

static void draw_rocks(float reach, struct spot at, int index) {
  static const float corners[SNAKE_KILL_ROCKS][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f},
    {-1.0f, 1.0f}, {1.0f, 1.0f}};
  const float size = cell_px();
  const float out = size * (KILL_ROCK_NEAR + (KILL_ROCK_FAR - KILL_ROCK_NEAR) * reach);
  const float drop = size * KILL_ROCK_DROP * reach * reach;
  for (int rock = 0; rock < SNAKE_KILL_ROCKS; rock++) {
    const float x = at.x + corners[rock][0] * out * 0.7f;
    const float y = at.y + corners[rock][1] * out * 0.7f + drop;
    if (art.ready && art.kill.ready) {
      draw_sprite_at(art.kill.rocks[(rock + index) % SNAKE_KILL_ROCKS], x, y, 1.0f,
        SPRITE_FULL_OPACITY);
      continue;
    }
    const int side = (int)lroundf(size * KILL_ROCK_SIZE);
    fill_box((struct sprite_rect){(int)lroundf(x) - side / 2, (int)lroundf(y) - side / 2, side,
      side}, snake_kill_effect_colour(SNAKE_EFFECT_ROCKS), 0, SPRITE_FULL_OPACITY);
  }
}

static void draw_crack(struct spot hit) {
  const float size = cell_px();
  const struct spot at = {hit.x * size, hit.y * size};
  if (art.ready && art.kill.ready) {
    draw_sprite_at(art.kill.crack, at.x, at.y, 1.0f, SPRITE_FULL_OPACITY);
    return;
  }
  draw_cross(at, size * KILL_CRACK_REACH, size * KILL_CRACK_WIDTH, CRACK_COLOUR, 1);
}

static void draw_cross(struct spot at, float reach, float width, uint32_t colour, int slanted) {
  const float lean = slanted ? reach * 0.7071f : 0.0f;
  const float straight = slanted ? 0.0f : reach;
  const float one[4] = {at.x - lean, at.y - lean - straight, at.x + lean, at.y + lean + straight};
  const float other[4] = {at.x - lean - straight, at.y + lean, at.x + lean + straight,
    at.y - lean};
  sprite_segment(target, one, width, 1, colour, SPRITE_FULL_OPACITY);
  sprite_segment(target, other, width, 1, colour, SPRITE_FULL_OPACITY);
}

static void draw_fence(void) {
  if (SNAKE_FENCE_OUTSIDE || game.over || casting) return;
  for (unsigned side = SNAKE_SIDE_TOP; side <= SNAKE_SIDE_RIGHT; side <<= 1) {
    const enum snake_fence_look look = snake_fence_look(&game, side);
    if (look == SNAKE_FENCE_OPEN) continue;
    for (int index = 0; index < snake_fence_cells(side); index++) {
      if (!fence_gap(snake_fence_cell(side, index), side)) draw_fence_piece(side, index, look);
    }
  }
  draw_fence_posts();
}

static int fence_gap(struct snake_cell cell, unsigned side) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct portal *portal = &view.portals[r];
    if (portal->stage != PORTAL_SHUT && portal->cell.x == cell.x && portal->cell.y == cell.y) {
      return 1;
    }
  }
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game.rivals[r];
    if (rival->state != SNAKE_RIVAL_ACTIVE) continue;
    const struct track track = rival_track(r);
    if (track_crosses(&track, cell, side)) return 1;
  }
  const struct track track = player_track();
  return track_crosses(&track, cell, side);
}

static int track_crosses(const struct track *track, struct snake_cell cell, unsigned side) {
  const struct snake_fence_body snake = {track->to, track->length, track->from_length
    ? track->from[track->from_length - 1] : track->to[track->length - 1]};
  return snake_fence_crossing(&snake, cell, side);
}

static struct sprite_rect fence_piece_box(unsigned side, int index) {
  const float size = cell_px();
  const int band = (int)fmaxf(1.0f, lroundf(size * SNAKE_FENCE_BAND_SHARE));
  const int from = (int)lroundf((float)index * size);
  const int length = (int)lroundf((float)(index + 1) * size) - from;
  if (side == SNAKE_SIDE_TOP) return (struct sprite_rect){from, 0, length, band};
  if (side == SNAKE_SIDE_BOTTOM) return (struct sprite_rect){from, board_tall - band, length, band};
  if (side == SNAKE_SIDE_LEFT) return (struct sprite_rect){0, from, band, length};
  return (struct sprite_rect){board_px - band, from, band, length};
}

static void draw_fence_piece(unsigned side, int index, enum snake_fence_look look) {
  draw_plain_fence_piece(side, fence_piece_box(side, index), look);
}

static void draw_plain_fence_piece(unsigned side, struct sprite_rect box,
  enum snake_fence_look look) {
  const int upright = side & SNAKE_SIDES_UPRIGHT;
  const float length = (float)(upright ? box.width : box.height);
  const float thickness = (float)(upright ? box.height : box.width);
  const enum snake_fence_kind kind = snake_fence_kind(&game);
  const struct snake_fence_style *style = snake_fence_style(kind);
  const int phase = snake_fence_frame(kind, look, view.fence_ms) % 2;
  const int live = look == SNAKE_FENCE_LIVE;
  const int solid = live && kind == SNAKE_FENCE_STONE;
  const struct snake_fence_points line = solid ? snake_fence_bar(length, thickness)
    : live ? snake_fence_zigzag(length, thickness, phase)
    : snake_fence_dashes(length, thickness, phase);
  const float width = solid ? thickness : fmaxf(1.0f, thickness * SNAKE_FENCE_LINE_SHARE);
  const uint32_t colour = live ? style->colour : style->dark_colour;
  const int step = live ? 1 : 2;
  for (int i = 0; i + 1 < line.count; i += step) {
    const float *from = line.points[i];
    const float *to = line.points[i + 1];
    const float ends[4] = {
      upright ? (float)box.x + from[0] : (float)box.x + from[1],
      upright ? (float)box.y + from[1] : (float)box.y + from[0],
      upright ? (float)box.x + to[0] : (float)box.x + to[1],
      upright ? (float)box.y + to[1] : (float)box.y + to[0]};
    sprite_segment(target, ends, width, 1, colour, SPRITE_FULL_OPACITY);
  }
}

static void draw_fence_posts(void) {
  static const unsigned corners[4][2] = {{SNAKE_SIDE_TOP, SNAKE_SIDE_LEFT},
    {SNAKE_SIDE_TOP, SNAKE_SIDE_RIGHT}, {SNAKE_SIDE_BOTTOM, SNAKE_SIDE_LEFT},
    {SNAKE_SIDE_BOTTOM, SNAKE_SIDE_RIGHT}};
  const float band = fmaxf(1.0f, roundf(cell_px() * SNAKE_FENCE_BAND_SHARE));
  for (int i = 0; i < 4; i++) {
    const enum snake_fence_look look = snake_fence_look(&game, corners[i][0]);
    if (look == SNAKE_FENCE_OPEN || snake_fence_look(&game, corners[i][1]) == SNAKE_FENCE_OPEN) {
      continue;
    }
    const float x = corners[i][1] == SNAKE_SIDE_LEFT ? band : (float)board_px - band;
    const float y = corners[i][0] == SNAKE_SIDE_TOP ? band : (float)board_tall - band;
    const struct snake_fence_style *style = snake_fence_style(snake_fence_kind(&game));
    const uint32_t colour = look == SNAKE_FENCE_LIVE ? style->colour : style->dark_colour;
    sprite_disc(target, x, y, band * PLAIN_POST_SHARE, colour, SPRITE_FULL_OPACITY);
  }
}
