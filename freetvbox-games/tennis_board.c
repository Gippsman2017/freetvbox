#include "tennis_board.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
#include "board_art.h"
#include "jpeg_decode.h"
#include "ui_game_difficulty.h"
#include "sprite_sheet.h"
#include "ui_hold_rules.h"
#include "ui_tennis_look.h"

#define DESIGN_SCREEN_WIDTH 1280.0f
#define DESIGN_SCREEN_HEIGHT 720.0f
#define DESIGN_BOARD_WIDTH 900.0f
#define DESIGN_BOARD_HEIGHT 540.0f
#define DESIGN_BOARD_LEFT 190.0f
#define DESIGN_BOARD_TOP 120.0f
#define HALF_TURN 3.14159265f
#define FULL_TURN 6.2831853f
#define LOADER_NICE 19

struct ground {
  int court;
  struct sprite_image image;
  struct sprite_image under_net;
};

struct ground_mark {
  struct sprite_rect rect;
  int opacity;
  int ring;
};

struct ground_loader {
  pthread_t thread;
  int running;
  int failed;
  int done;
  struct ground ground;
};

struct bounce {
  float x;
  float y;
  int bounces;
  int left_ms;
};

enum shot { SHOT_FLAT, SHOT_SLICE, SHOT_SMASH };

struct ghost {
  float x;
  float y;
  float scale;
  float degrees;
  enum shot shot;
};

struct trail {
  struct ghost samples[TENNIS_GHOST_SAMPLES];
  int newest;
  int filled;
};

struct ghost_look {
  int count;
  float gap;
  int opacity;
  float shrink;
};

struct point_mark {
  float x;
  float y;
  int mirror;
  int left_ms;
};

struct kit {
  int ready;
  struct sprite_sheet sheet;
  const struct sprite_image *paddles[2];
  const struct sprite_image *ball;
  const struct sprite_image *slice;
  const struct sprite_image *smash;
  const struct sprite_image *flash;
  const struct sprite_image *burst;
  const struct sprite_image *dust;
  const struct sprite_image *net;
  struct sprite_sheet net_sheet;
  struct sprite_rect net_place;
  struct sprite_image glow;
  struct sprite_image slice_soft;
  struct sprite_image smash_soft;
};

struct burst {
  float x;
  float y;
  int left_ms;
};

struct effects {
  int recoil_ms[2];
  int smash_glow_ms;
  int swing_missed;
  struct bounce bounces[TENNIS_BALLS_MAX];
  struct trail trails[TENNIS_BALLS_MAX];
  float spin_degrees[TENNIS_BALLS_MAX];
  struct point_mark points[TENNIS_BALLS_MAX];
  struct burst dusts[TENNIS_BALLS_MAX];
};

static struct tennis_board_state state;
static struct hold paddle_hold;
static struct effects effects;
static struct ground ground;
static struct ground_loader loader;
static struct kit kit;
static int wanted_court;
static char *art_directory;
static int board_px;
static int board_tall;

static int use_ground_for(int match);
static int build_ground_now(int court);
static void take_ready_ground(void);
static int court_for(int match);
static void prepare_ground_for(int match);
static void start_loader(int court);
static void *load_ground_later(void *unused);
static void lower_loader_priority(void);
static void join_loader(void);
static void finish_loader(void);
static int build_ground(struct ground *out, int court);
static int paint_art(const struct sprite_frame *canvas, int court);
static int paint_stand(const struct sprite_frame *canvas, const uint8_t *bytes, size_t size);
static int paint_court(const struct sprite_frame *canvas, const uint8_t *bytes, size_t size);
static void paint_plain(const struct sprite_frame *canvas);
static void paint_lines(const struct sprite_frame *canvas);
static void paint_line(const struct sprite_frame *canvas, float x1, float y1, float x2, float y2);
static struct sprite_rect court_rect(void);
static void swap_ground(struct ground *with);
static void free_ground(struct ground *place);
static int load_kit(void);
static int find_kit_cells(void);
static int make_glow(struct sprite_image *out, const struct sprite_image *from);
static int make_soft(struct sprite_image *out, const struct sprite_image *from, int radius);
static void blur_line(uint32_t *start, int step, int count, int radius, uint32_t *line);
static void free_kit(void);
static int kit_shown(void);
static void note_bursts(const int was_away[TENNIS_BALLS_MAX]);
static struct point_mark exit_mark(const struct tennis_ball *ball);
static unsigned note_event(enum tennis_event event);
static int ground_after(const struct tennis_game *game);
static void count_bounces(int *bounces);
static void draw_bursts(const struct sprite_frame *frame, int elapsed_ms);
static void draw_point(const struct sprite_frame *frame, struct point_mark *mark, int elapsed_ms);
static void draw_painted_point(const struct sprite_frame *frame, const struct point_mark *mark,
  float grown, int opacity);
static void draw_plain_point(const struct sprite_frame *frame, const struct point_mark *mark,
  float grown, int opacity);
static void draw_burst(const struct sprite_frame *frame, struct burst *burst,
  const struct sprite_image *image, float size, int duration_ms, int elapsed_ms);
static void draw_painted_paddle(const struct sprite_frame *frame, enum tennis_side side,
  struct sprite_rect paddle, int opacity);
static void draw_painted_ball(const struct sprite_frame *frame, const struct tennis_ball *ball,
  float scale);
static struct sprite_rect anchored(const struct sprite_image *image, float width, float centre_x,
  float centre_y, float anchor_x, float anchor_y, int mirror);
static int cut_board_net(const uint32_t *atlas, int width, int height,
  const struct sprite_layout *layout);
static int bake_net(const struct sprite_frame *canvas, struct sprite_image *under_net);
static int net_baked(void);
static void draw_ground_marks(const struct sprite_frame *frame, int elapsed_ms);
static int plan_ground_marks(struct ground_mark *marks, int elapsed_ms);
static int plan_bounce_mark(struct ground_mark *mark, int index, int elapsed_ms);
static struct ground_mark plan_shadow(const struct tennis_ball *ball);
static void draw_ground_mark(const struct sprite_frame *frame, const struct ground_mark *mark);
static int under_net_rows(const struct ground_mark *marks, int count, int *top, int *bottom);
static void draw_net(const struct sprite_frame *frame);
static void draw_paddle(const struct sprite_frame *frame, enum tennis_side side, float top);
static uint32_t player_colour(void);
static int player_opacity(void);
static void record_ghost(int index, int elapsed_ms);
static void draw_ghosts(const struct sprite_frame *frame, int index);
static int ghost_at(const struct trail *trail, float back, enum shot shot, struct ghost *out);
static const struct ghost *sample_back(const struct trail *trail, int back);
static struct ghost ghost_now(int index);
static float heading_degrees(const struct tennis_ball *ball);
static enum shot shot_of(const struct tennis_ball *ball);
static void draw_shot(const struct sprite_frame *frame, const struct ghost *at, float grow,
  int opacity, int ghost);
static void draw_painted_shot(const struct sprite_frame *frame, const struct ghost *at, float grow,
  int opacity, int ghost);
static void draw_plain_shot(const struct sprite_frame *frame, const struct ghost *at, float grow,
  int opacity, int ghost);
static void draw_centred(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_turn place, int opacity);
static void draw_seam(const struct sprite_frame *frame, struct sprite_turn place, float width,
  uint32_t colour, int opacity);
static void draw_ball(const struct sprite_frame *frame, int index);
static void fill_circle(const struct sprite_frame *frame, struct sprite_rect rect, uint32_t colour,
  int opacity);
static struct sprite_rect ball_cell(float x, float y, float across, float down);
static float ball_scale(const struct tennis_ball *ball);
static float serve_scale(const struct tennis_ball *ball);
static float ease_out(float t);
static float ease_spring(float t);
static float progress(int elapsed_ms, int duration_ms);
static float end_fade(int left_ms);
static int count_down(int *timer, int elapsed_ms);
static int field_px(float units);
static float field_at(float units);
static int ui_px(float design_px);

int tennis_board_start(int width, int height, const char *art_directory_path) {
  tennis_board_stop();
  if (width <= 0 || height <= 0) return 1;
  board_px = width;
  board_tall = height;
  art_directory = art_directory_path ? strdup(art_directory_path) : NULL;
  tennis_start(&state.game);
  kit.ready = art_directory && !load_kit();
  if (!kit.ready) free_kit();
  return use_ground_for(state.game.match);
}

void tennis_board_wait_for_art(void) {
  join_loader();
  take_ready_ground();
}

void tennis_board_restart(void) {
  tennis_start(&state.game);
  hold_end(&paddle_hold);
  effects = (struct effects){0};
  use_ground_for(state.game.match);
}

void tennis_board_next_match(void) {
  hold_end(&paddle_hold);
  tennis_next_match(&state.game);
  use_ground_for(state.game.match);
}

void tennis_board_move(int direction, int sends_release) {
  const int step = hold_press(&paddle_hold, direction, sends_release);
  if (step) tennis_step(&state.game, step);
}

void tennis_board_release(int direction) {
  hold_release(&paddle_hold, direction);
}

void tennis_board_let_go(void) {
  hold_end(&paddle_hold);
}

unsigned tennis_board_swing(void) {
  if (!tennis_smashes_left(&state.game)) return TENNIS_BOARD_DENIED;
  if (tennis_swing(&state.game)) effects.swing_missed = 1;
  return 0;
}

unsigned tennis_board_advance(int elapsed_ms) {
  struct tennis_game *game = &state.game;
  int was_away[TENNIS_BALLS_MAX];
  int bounces_before[TENNIS_BALLS_MAX];
  int bounces_after[TENNIS_BALLS_MAX];
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) was_away[i] = game->balls[i].away_ms > 0;
  count_bounces(bounces_before);
  tennis_run(game, hold_run_ms(&paddle_hold, elapsed_ms));
  const enum tennis_event event = tennis_advance(game, elapsed_ms);
  count_bounces(bounces_after);
  note_bursts(was_away);
  unsigned bounced = 0;
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) {
    if (bounces_after[i] > bounces_before[i]) bounced = TENNIS_BOARD_BOUNCE;
  }
  return note_event(event) | bounced;
}

static void count_bounces(int *bounces) {
  const struct tennis_game *game = &state.game;
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) {
    const struct tennis_ball *ball = &game->balls[i];
    const int live = i < game->ball_count && tennis_ball_in_play(ball);
    bounces[i] = live ? tennis_ball_bounces(ball) : 0;
  }
}

void tennis_board_draw(const struct sprite_frame *frame, int elapsed_ms) {
  const struct tennis_game *game = &state.game;
  count_down(&effects.recoil_ms[TENNIS_PLAYER], elapsed_ms);
  count_down(&effects.recoil_ms[TENNIS_COMPUTER], elapsed_ms);
  count_down(&effects.smash_glow_ms, elapsed_ms);
  take_ready_ground();
  sprite_copy(frame, &ground.image, 0, 0);
  draw_ground_marks(frame, elapsed_ms);
  if (!net_baked()) draw_net(frame);
  draw_paddle(frame, TENNIS_PLAYER, game->player_y);
  draw_paddle(frame, TENNIS_COMPUTER, game->computer_y);
  for (int i = 0; i < game->ball_count && i < TENNIS_BALLS_MAX; i++) {
    record_ghost(i, elapsed_ms);
    draw_ghosts(frame, i);
    draw_ball(frame, i);
  }
  draw_bursts(frame, elapsed_ms);
}

const struct tennis_board_state *tennis_board_state(void) {
  return &state;
}

struct tennis_game *tennis_board_stage(void) {
  return &state.game;
}

int tennis_board_has_art(void) {
  return state.painted;
}

void tennis_board_stop(void) {
  join_loader();
  free_ground(&loader.ground);
  free_ground(&ground);
  free_kit();
  free(art_directory);
  art_directory = NULL;
  loader = (struct ground_loader){0};
  state = (struct tennis_board_state){0};
  effects = (struct effects){0};
  hold_end(&paddle_hold);
}

static int use_ground_for(int match) {
  wanted_court = court_for(match);
  if (!ground.image.pixels) return build_ground_now(wanted_court);
  take_ready_ground();
  return 0;
}

static int build_ground_now(int court) {
  struct ground built = {0};
  const int painted_failed = court && build_ground(&built, court);
  if (painted_failed) {
    free(art_directory);
    art_directory = NULL;
    wanted_court = 0;
  }
  if ((painted_failed || !court) && build_ground(&built, 0)) return 1;
  swap_ground(&built);
  state.painted = ground.court != 0;
  return 0;
}

static void take_ready_ground(void) {
  if (ground.court == wanted_court) return;
  if (loader.running && !__atomic_load_n(&loader.done, __ATOMIC_ACQUIRE)) return;
  finish_loader();
  if (loader.ground.image.pixels && loader.ground.court == wanted_court) {
    swap_ground(&loader.ground);
    state.painted = ground.court != 0;
    return;
  }
  if (!wanted_court) {
    build_ground_now(0);
    return;
  }
  start_loader(wanted_court);
  if (!loader.running) build_ground_now(wanted_court);
}

static int court_for(int match) {
  return art_directory ? TENNIS_COURT_OF(match) : 0;
}

static void prepare_ground_for(int match) {
  const int court = court_for(match);
  if (!court || court == ground.court || loader.running) return;
  start_loader(court);
}

static void start_loader(int court) {
  free_ground(&loader.ground);
  loader.ground.court = court;
  loader.failed = 0;
  __atomic_store_n(&loader.done, 0, __ATOMIC_RELEASE);
  loader.running = !pthread_create(&loader.thread, NULL, load_ground_later, NULL);
}

static void *load_ground_later(void *unused) {
  (void)unused;
  lower_loader_priority();
  const int court = loader.ground.court;
  loader.failed = build_ground(&loader.ground, court);
  __atomic_store_n(&loader.done, 1, __ATOMIC_RELEASE);
  return NULL;
}

static void lower_loader_priority(void) {
#ifdef __linux__
  setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), LOADER_NICE);
#endif
}

static void join_loader(void) {
  if (!loader.running) return;
  pthread_join(loader.thread, NULL);
  loader.running = 0;
}

static void finish_loader(void) {
  join_loader();
  if (!loader.failed) return;
  free_ground(&loader.ground);
  loader.failed = 0;
  free(art_directory);
  art_directory = NULL;
  wanted_court = 0;
}

static int build_ground(struct ground *out, int court) {
  struct sprite_image image;
  if (sprite_image_make(&image, board_px, board_tall)) return 1;
  const struct sprite_frame canvas = {image.pixels, image.width, image.height, image.width};
  if (!court) paint_plain(&canvas);
  if (court && paint_art(&canvas, court)) {
    sprite_image_free(&image);
    return 1;
  }
  paint_lines(&canvas);
  image.opaque = 1;
  struct sprite_image under_net = {0};
  if (court && kit.ready && bake_net(&canvas, &under_net)) {
    sprite_image_free(&image);
    return 1;
  }
  free_ground(out);
  *out = (struct ground){court, image, under_net};
  return 0;
}

static int paint_art(const struct sprite_frame *canvas, int court) {
  struct tennis_art_files files;
  int failed = board_art_read_tennis(art_directory, court, &files);
  failed = failed || paint_stand(canvas, files.stand, files.stand_size);
  failed = failed || paint_court(canvas, files.court, files.court_size);
  board_art_free_tennis(&files);
  return failed;
}

static int paint_stand(const struct sprite_frame *canvas, const uint8_t *bytes, size_t size) {
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(bytes, size, &pixels, &width, &height)) return 1;
  const int left = (int)lroundf((float)width * DESIGN_BOARD_LEFT / DESIGN_SCREEN_WIDTH);
  const int top = (int)lroundf((float)height * DESIGN_BOARD_TOP / DESIGN_SCREEN_HEIGHT);
  const int across = (int)lroundf((float)width * DESIGN_BOARD_WIDTH / DESIGN_SCREEN_WIDTH);
  const int down = (int)lroundf((float)height * DESIGN_BOARD_HEIGHT / DESIGN_SCREEN_HEIGHT);
  sprite_scale(pixels + (size_t)top * (size_t)width + (size_t)left, across, down, width,
    canvas->pixels, canvas->width, canvas->height);
  free(pixels);
  return 0;
}

static int paint_court(const struct sprite_frame *canvas, const uint8_t *bytes, size_t size) {
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(bytes, size, &pixels, &width, &height)) return 1;
  const struct sprite_rect place = court_rect();
  struct sprite_image court;
  const int failed = sprite_image_make(&court, place.width, place.height);
  if (!failed) {
    sprite_scale(pixels, width, height, width, court.pixels, court.width, court.height);
    sprite_copy(canvas, &court, place.x, place.y);
    sprite_image_free(&court);
  }
  free(pixels);
  return failed;
}

static void paint_plain(const struct sprite_frame *canvas) {
  sprite_fill(canvas, (struct sprite_rect){0, 0, canvas->width, canvas->height},
    TENNIS_SURROUND_COLOUR);
  sprite_fill(canvas, court_rect(), TENNIS_COURT_COLOUR);
}

static void paint_lines(const struct sprite_frame *canvas) {
  const float left = TENNIS_COURT_EDGE;
  const float right = TENNIS_WIDTH - TENNIS_COURT_EDGE;
  const float top = TENNIS_COURT_EDGE;
  const float bottom = TENNIS_HEIGHT - TENNIS_COURT_EDGE;
  const float middle = TENNIS_HEIGHT / 2;
  const float net = TENNIS_WIDTH / 2;
  paint_line(canvas, left, top, right, top);
  paint_line(canvas, left, bottom, right, bottom);
  paint_line(canvas, left, top + TENNIS_ALLEY, right, top + TENNIS_ALLEY);
  paint_line(canvas, left, bottom - TENNIS_ALLEY, right, bottom - TENNIS_ALLEY);
  paint_line(canvas, left, top, left, bottom);
  paint_line(canvas, right, top, right, bottom);
  const float near_service = net - TENNIS_SERVICE_REACH;
  const float far_service = net + TENNIS_SERVICE_REACH;
  paint_line(canvas, near_service, top + TENNIS_ALLEY, near_service, bottom - TENNIS_ALLEY);
  paint_line(canvas, far_service, top + TENNIS_ALLEY, far_service, bottom - TENNIS_ALLEY);
  paint_line(canvas, near_service, middle, far_service, middle);
}

static void paint_line(const struct sprite_frame *canvas, float x1, float y1, float x2, float y2) {
  const int half = field_px(TENNIS_LINE_WIDTH) / 2;
  const struct sprite_rect line = {field_px(x1) - half, field_px(y1) - half,
    field_px(x2) - field_px(x1) + 2 * half, field_px(y2) - field_px(y1) + 2 * half};
  sprite_fill_blend(canvas, line, TENNIS_LINE_COLOUR, TENNIS_LINE_OPA);
}

static struct sprite_rect court_rect(void) {
  const float edge = TENNIS_COURT_EDGE;
  return (struct sprite_rect){field_px(edge), field_px(edge), field_px(TENNIS_WIDTH - 2 * edge),
    field_px(TENNIS_HEIGHT - 2 * edge)};
}

static void swap_ground(struct ground *with) {
  free_ground(&ground);
  ground = *with;
  *with = (struct ground){0};
}

static void free_ground(struct ground *place) {
  sprite_image_free(&place->image);
  sprite_image_free(&place->under_net);
  *place = (struct ground){0};
}

static int load_kit(void) {
  size_t size = 0;
  unsigned char *bytes = board_art_read_tennis_kit(art_directory, &size);
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  static struct sprite_layout layout;
  int failed = !bytes || jpeg_decode(bytes, size, &pixels, &width, &height);
  free(bytes);
  failed = failed || sprite_layout_parse(board_art_tennis_kit_cells, &layout);
  failed = failed || sprite_sheet_cut(&kit.sheet, pixels, width, height, &layout, 1.0f);
  failed = failed || find_kit_cells() || cut_board_net(pixels, width, height, &layout);
  free(pixels);
  return failed || make_glow(&kit.glow, kit.paddles[TENNIS_PLAYER]) ||
    make_soft(&kit.slice_soft, kit.slice, TENNIS_SLICE_BLUR_PX) ||
    make_soft(&kit.smash_soft, kit.smash, TENNIS_SMASH_BLUR_PX);
}

static int find_kit_cells(void) {
  kit.paddles[TENNIS_PLAYER] = sprite_sheet_find(&kit.sheet, "paddle-player");
  kit.paddles[TENNIS_COMPUTER] = sprite_sheet_find(&kit.sheet, "paddle-computer");
  kit.ball = sprite_sheet_find(&kit.sheet, "ball");
  kit.slice = sprite_sheet_find(&kit.sheet, "ball-slice");
  kit.smash = sprite_sheet_find(&kit.sheet, "ball-smash");
  kit.flash = sprite_sheet_find(&kit.sheet, "point-flash");
  kit.burst = sprite_sheet_find(&kit.sheet, "point-burst");
  kit.dust = sprite_sheet_find(&kit.sheet, "dust");
  kit.net = sprite_sheet_find(&kit.sheet, "net");
  return !kit.paddles[TENNIS_PLAYER] || !kit.paddles[TENNIS_COMPUTER] || !kit.ball ||
    !kit.slice || !kit.smash || !kit.flash || !kit.burst || !kit.dust || !kit.net;
}

static int make_glow(struct sprite_image *out, const struct sprite_image *from) {
  if (sprite_image_make(out, from->width, from->height)) return 1;
  const size_t count = (size_t)from->width * (size_t)from->height;
  for (size_t i = 0; i < count; i++) {
    const uint32_t pixel = from->pixels[i];
    const uint32_t alpha = pixel >> 24;
    const uint32_t glow = sprite_premultiply(alpha << 24 | TENNIS_POWER_COLOUR);
    out->pixels[i] = sprite_mix_colour(pixel, glow, TENNIS_ART_GLOW_SHARE) | alpha << 24;
  }
  return 0;
}

static int make_soft(struct sprite_image *out, const struct sprite_image *from, int radius) {
  const int pad = 2 * radius;
  if (sprite_image_make(out, from->width + 2 * pad, from->height + 2 * pad)) return 1;
  memset(out->pixels, 0, (size_t)out->width * (size_t)out->height * sizeof out->pixels[0]);
  for (int y = 0; y < from->height; y++) {
    memcpy(out->pixels + (size_t)(y + pad) * (size_t)out->width + (size_t)pad,
      from->pixels + (size_t)y * (size_t)from->width, (size_t)from->width * sizeof out->pixels[0]);
  }
  const int longest = out->width > out->height ? out->width : out->height;
  uint32_t *line = malloc((size_t)longest * sizeof *line);
  if (!line) return 1;
  for (int pass = 0; pass < 2; pass++) {
    for (int y = 0; y < out->height; y++) {
      blur_line(out->pixels + (size_t)y * (size_t)out->width, 1, out->width, radius, line);
    }
    for (int x = 0; x < out->width; x++) {
      blur_line(out->pixels + x, out->width, out->height, radius, line);
    }
  }
  free(line);
  return 0;
}

static void blur_line(uint32_t *start, int step, int count, int radius, uint32_t *line) {
  for (int i = 0; i < count; i++) line[i] = start[(size_t)i * (size_t)step];
  const uint32_t span = (uint32_t)(2 * radius + 1);
  for (int i = 0; i < count; i++) {
    uint32_t sums[4] = {0};
    for (int k = i - radius; k <= i + radius; k++) {
      if (k < 0 || k >= count) continue;
      for (int channel = 0; channel < 4; channel++) {
        sums[channel] += line[k] >> (8 * channel) & 0xff;
      }
    }
    uint32_t pixel = 0;
    for (int channel = 0; channel < 4; channel++) pixel |= sums[channel] / span << (8 * channel);
    start[(size_t)i * (size_t)step] = pixel;
  }
}

static int cut_board_net(const uint32_t *atlas, int width, int height,
  const struct sprite_layout *layout) {
  static struct sprite_layout net_layout;
  memset(&net_layout, 0, sizeof net_layout);
  net_layout.alpha_top = layout->alpha_top;
  for (int i = 0; i < layout->count; i++) {
    if (strcmp(layout->cells[i].name, "net")) continue;
    net_layout.cells[net_layout.count++] = layout->cells[i];
  }
  if (net_layout.count != 1) return 1;
  const float scale = (float)board_tall / (float)net_layout.cells[0].height;
  if (sprite_sheet_cut(&kit.net_sheet, atlas, width, height, &net_layout, scale)) return 1;
  const struct sprite_image *net = &kit.net_sheet.images[0];
  kit.net_place = (struct sprite_rect){(board_px - net->width) / 2, 0, net->width, net->height};
  return 0;
}

static int bake_net(const struct sprite_frame *canvas, struct sprite_image *under_net) {
  const struct sprite_rect place = kit.net_place;
  if (sprite_image_make(under_net, place.width, place.height)) return 1;
  const struct sprite_frame strip = {under_net->pixels, place.width, place.height, place.width};
  const struct sprite_image whole = {canvas->pixels, canvas->width, canvas->height, 1, NULL, NULL};
  sprite_copy_area(&strip, &whole, place, 0, 0);
  under_net->opaque = 1;
  sprite_draw(canvas, &kit.net_sheet.images[0], place.x, place.y, SPRITE_FULL_OPACITY);
  return 0;
}

static int net_baked(void) {
  return ground.under_net.pixels != NULL;
}

static void free_kit(void) {
  sprite_sheet_free(&kit.net_sheet);
  sprite_sheet_free(&kit.sheet);
  sprite_image_free(&kit.glow);
  sprite_image_free(&kit.slice_soft);
  sprite_image_free(&kit.smash_soft);
  kit = (struct kit){0};
}

static int kit_shown(void) {
  return kit.ready && state.painted;
}

static void note_bursts(const int was_away[TENNIS_BALLS_MAX]) {
  const struct tennis_game *game = &state.game;
  for (int i = 0; i < game->ball_count && i < TENNIS_BALLS_MAX; i++) {
    const struct tennis_ball *ball = &game->balls[i];
    const int away = ball->away_ms > 0;
    if (away && !was_away[i]) effects.points[i] = exit_mark(ball);
    if (!away && was_away[i]) effects.dusts[i] = (struct burst){ball->x, ball->y, TENNIS_DUST_MS};
  }
}

static struct point_mark exit_mark(const struct tennis_ball *ball) {
  const int far_end = ball->speed_x > 0;
  const float line = far_end ? TENNIS_WIDTH - TENNIS_COURT_EDGE : TENNIS_COURT_EDGE;
  const float centre_x = ball->x + TENNIS_BALL_SIZE / 2;
  const float since = ball->speed_x != 0 ? fmaxf((centre_x - line) / ball->speed_x, 0) : 0;
  const float y = ball->y + TENNIS_BALL_SIZE / 2 - ball->speed_y * since;
  const float inside = fminf(fmaxf(y, TENNIS_COURT_EDGE), TENNIS_HEIGHT - TENNIS_COURT_EDGE);
  return (struct point_mark){line, inside, far_end ? SPRITE_MIRROR_ACROSS : 0, TENNIS_POINT_MS};
}

static unsigned note_event(enum tennis_event event) {
  const struct tennis_game *game = &state.game;
  if (event == TENNIS_NOTHING) return 0;
  if (event == TENNIS_SMASH) {
    effects.swing_missed = 0;
    effects.smash_glow_ms = TENNIS_SMASH_GLOW_MS;
  }
  if (event == TENNIS_HIT || event == TENNIS_SMASH) {
    effects.recoil_ms[game->last_hit] = TENNIS_RECOIL_MS;
  }
  if (event == TENNIS_WON) prepare_ground_for(ground_after(game));
  return TENNIS_BOARD_EVENT(event);
}

static int ground_after(const struct tennis_game *game) {
  return tennis_match_lost(game) ? 1 : game->match + 1;
}

static void draw_bursts(const struct sprite_frame *frame, int elapsed_ms) {
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) {
    draw_burst(frame, &effects.dusts[i], kit.dust, TENNIS_DUST_SIZE, TENNIS_DUST_MS, elapsed_ms);
    draw_point(frame, &effects.points[i], elapsed_ms);
  }
}

static void draw_point(const struct sprite_frame *frame, struct point_mark *mark, int elapsed_ms) {
  if (!count_down(&mark->left_ms, elapsed_ms)) return;
  const float done = 1.0f - (float)mark->left_ms / TENNIS_POINT_MS;
  const float grown = TENNIS_BURST_FROM + (TENNIS_BURST_TO - TENNIS_BURST_FROM) * ease_out(done);
  const int opacity = (int)lroundf(SPRITE_FULL_OPACITY * end_fade(mark->left_ms));
  if (kit_shown()) {
    draw_painted_point(frame, mark, grown, opacity);
    return;
  }
  draw_plain_point(frame, mark, grown, opacity);
}

static void draw_painted_point(const struct sprite_frame *frame, const struct point_mark *mark,
  float grown, int opacity) {
  const float x = field_at(mark->x);
  const float y = field_at(mark->y);
  const float tall = field_at(TENNIS_POINT_FLASH_HEIGHT) * grown;
  const float flash_width = tall * (float)kit.flash->width / (float)kit.flash->height;
  const struct sprite_rect flash = anchored(kit.flash, flash_width, x, y, 0.5f, 0.5f, 0);
  sprite_draw_mirrored(frame, kit.flash, flash, 0, opacity);
  const struct sprite_rect burst = anchored(kit.burst, field_at(TENNIS_POINT_BURST_SIZE) * grown,
    x, y, 0.0f, TENNIS_POINT_BURST_TIP_Y, mark->mirror);
  sprite_draw_mirrored(frame, kit.burst, burst, mark->mirror, opacity);
}

static void draw_plain_point(const struct sprite_frame *frame, const struct point_mark *mark,
  float grown, int opacity) {
  const float x = field_at(mark->x);
  const float y = field_at(mark->y);
  const float half = field_at(TENNIS_POINT_FLASH_HEIGHT) * grown / 2;
  const float flash[4] = {x, y - half, x, y + half};
  sprite_segment(frame, flash, field_at(TENNIS_POINT_FLASH_WIDTH), 1, TENNIS_BALL_COLOUR, opacity);
  const float inward = mark->mirror ? -1.0f : 1.0f;
  const float reach = field_at(TENNIS_POINT_RAY_LENGTH) * grown;
  for (int ray = 0; ray < TENNIS_POINT_RAYS; ray++) {
    const float across = (float)ray / (TENNIS_POINT_RAYS - 1) * 2.0f - 1.0f;
    const float angle = across * TENNIS_POINT_RAY_SPREAD;
    const float length = ray % 2 ? reach * TENNIS_POINT_SHORT_RAY : reach;
    const float from = length * TENNIS_POINT_RAY_GAP;
    const float ends[4] = {x + inward * cosf(angle) * from, y + sinf(angle) * from,
      x + inward * cosf(angle) * length, y + sinf(angle) * length};
    sprite_segment(frame, ends, field_at(TENNIS_POINT_RAY_WIDTH), 1, TENNIS_LINE_COLOUR, opacity);
  }
}

static void draw_burst(const struct sprite_frame *frame, struct burst *burst,
  const struct sprite_image *image, float size, int duration_ms, int elapsed_ms) {
  if (!count_down(&burst->left_ms, elapsed_ms) || !kit_shown()) return;
  const float done = 1.0f - (float)burst->left_ms / (float)duration_ms;
  const float grown = TENNIS_BURST_FROM + (TENNIS_BURST_TO - TENNIS_BURST_FROM) * ease_out(done);
  const float fading = end_fade(burst->left_ms);
  const float centre_x = (float)field_px(burst->x + TENNIS_BALL_SIZE / 2);
  const float centre_y = (float)field_px(burst->y + TENNIS_BALL_SIZE / 2);
  const struct sprite_rect place = anchored(image, (float)field_px(size) * grown, centre_x,
    centre_y, 0.5f, 0.5f, 0);
  sprite_draw_mirrored(frame, image, place, 0, (int)lroundf(SPRITE_FULL_OPACITY * fading));
}

static void draw_painted_paddle(const struct sprite_frame *frame, enum tennis_side side,
  struct sprite_rect paddle, int opacity) {
  const struct sprite_image *image = kit.paddles[side];
  const float height = (float)paddle.height * TENNIS_ART_PADDLE_GROWTH;
  const float width = height * (float)image->width / (float)image->height;
  const struct sprite_rect place = anchored(image, width, (float)paddle.x + paddle.width / 2.0f,
    (float)paddle.y + paddle.height / 2.0f, 0.5f, 0.5f, 0);
  sprite_draw_mirrored(frame, image, place, 0, opacity);
  if (side != TENNIS_PLAYER || !effects.smash_glow_ms) return;
  sprite_draw_mirrored(frame, &kit.glow, place, 0, opacity);
}

static void draw_painted_ball(const struct sprite_frame *frame, const struct tennis_ball *ball,
  float scale) {
  const float size = (float)field_px(TENNIS_BALL_SIZE) * scale * TENNIS_ART_BALL_GROWTH;
  const float centre_x = (float)field_px(ball->x + TENNIS_BALL_SIZE / 2);
  const float centre_y = (float)field_px(ball->y + TENNIS_BALL_SIZE / 2);
  const struct sprite_rect place = anchored(kit.ball, size, centre_x, centre_y, 0.5f, 0.5f, 0);
  sprite_draw_mirrored(frame, kit.ball, place, 0, SPRITE_FULL_OPACITY);
}

static struct sprite_rect anchored(const struct sprite_image *image, float width, float centre_x,
  float centre_y, float anchor_x, float anchor_y, int mirror) {
  const float height = width * (float)image->height / (float)image->width;
  const float spot_x = mirror & SPRITE_MIRROR_ACROSS ? 1.0f - anchor_x : anchor_x;
  const float spot_y = mirror & SPRITE_MIRROR_DOWN ? 1.0f - anchor_y : anchor_y;
  return (struct sprite_rect){(int)lroundf(centre_x - spot_x * width),
    (int)lroundf(centre_y - spot_y * height), (int)lroundf(width), (int)lroundf(height)};
}

static void draw_ground_marks(const struct sprite_frame *frame, int elapsed_ms) {
  struct ground_mark marks[2 * TENNIS_BALLS_MAX];
  const int count = plan_ground_marks(marks, elapsed_ms);
  int top = 0;
  int bottom = 0;
  const int under_net = net_baked() && under_net_rows(marks, count, &top, &bottom);
  const struct sprite_rect place = kit.net_place;
  if (under_net) {
    const struct sprite_rect rows = {0, top, place.width, bottom - top};
    sprite_copy_area(frame, &ground.under_net, rows, place.x, top);
  }
  for (int i = 0; i < count; i++) draw_ground_mark(frame, &marks[i]);
  if (!under_net) return;
  const struct sprite_frame band = {frame->pixels + (size_t)top * (size_t)frame->stride,
    frame->width, bottom - top, frame->stride};
  sprite_draw(&band, &kit.net_sheet.images[0], place.x, place.y - top, SPRITE_FULL_OPACITY);
}

static int plan_ground_marks(struct ground_mark *marks, int elapsed_ms) {
  const struct tennis_game *game = &state.game;
  int count = 0;
  for (int i = 0; i < game->ball_count && i < TENNIS_BALLS_MAX; i++) {
    count += plan_bounce_mark(&marks[count], i, elapsed_ms);
    marks[count++] = plan_shadow(&game->balls[i]);
  }
  return count;
}

static int plan_bounce_mark(struct ground_mark *mark, int index, int elapsed_ms) {
  const struct tennis_ball *ball = &state.game.balls[index];
  struct bounce *bounce = &effects.bounces[index];
  const int bounces = tennis_ball_bounces(ball);
  if (bounces > bounce->bounces) {
    bounce->x = ball->x;
    bounce->y = ball->y;
    bounce->left_ms = TENNIS_BOUNCE_MARK_MS;
  }
  bounce->bounces = bounces;
  if (!count_down(&bounce->left_ms, elapsed_ms)) return 0;
  const float spread = ease_out(1.0f - (float)bounce->left_ms / TENNIS_BOUNCE_MARK_MS);
  const float size = 1.0f + TENNIS_BOUNCE_MARK_GROWTH * spread;
  const int opacity = (int)lroundf(TENNIS_BOUNCE_MARK_OPA * (1.0f - spread));
  *mark = (struct ground_mark){ball_cell(bounce->x, bounce->y, size, size), opacity, 1};
  return 1;
}

static struct ground_mark plan_shadow(const struct tennis_ball *ball) {
  const float height = tennis_ball_height(ball);
  const float lift = fminf(height / TENNIS_ARC_PEAK, 1.0f);
  const float slant = height * TENNIS_SHADOW_SLANT;
  const float size = serve_scale(ball) * (1.0f - TENNIS_SHADOW_SHRINK * lift);
  const int opacity = (int)lroundf(TENNIS_SHADOW_OPA -
    (TENNIS_SHADOW_OPA - TENNIS_SHADOW_HIGH_OPA) * lift);
  return (struct ground_mark){ball_cell(ball->x + slant, ball->y + slant, size, size), opacity, 0};
}

static void draw_ground_mark(const struct sprite_frame *frame, const struct ground_mark *mark) {
  if (mark->ring) {
    sprite_ring_blend(frame, mark->rect, ui_px(TENNIS_BOUNCE_MARK_BORDER), TENNIS_LINE_COLOUR,
      mark->opacity);
    return;
  }
  fill_circle(frame, mark->rect, TENNIS_SHADOW_COLOUR, mark->opacity);
}

static int under_net_rows(const struct ground_mark *marks, int count, int *top, int *bottom) {
  const struct sprite_rect place = kit.net_place;
  *top = board_tall;
  *bottom = 0;
  for (int i = 0; i < count; i++) {
    const struct sprite_rect rect = marks[i].rect;
    const int across = rect.x < place.x + place.width && rect.x + rect.width > place.x;
    if (!across || rect.height <= 0) continue;
    if (rect.y < *top) *top = rect.y;
    if (rect.y + rect.height > *bottom) *bottom = rect.y + rect.height;
  }
  if (*top < 0) *top = 0;
  if (*bottom > board_tall) *bottom = board_tall;
  return *bottom > *top;
}

static void draw_net(const struct sprite_frame *frame) {
  const int width = field_px(TENNIS_NET_WIDTH);
  const int post = field_px(TENNIS_NET_POST);
  const int left = (board_px - width) / 2;
  const int right = left + width - 1;
  const int top = post;
  const int bottom = board_tall - 1 - post;
  sprite_fill_blend(frame, (struct sprite_rect){left, top, width, bottom - top + 1},
    TENNIS_NET_SHADOW_COLOUR, TENNIS_NET_SHADOW_OPA);
  const int gap = field_px(TENNIS_MESH_GAP);
  for (int y = top; y + width <= bottom; y += gap) {
    sprite_line_blend(frame, left, y, right, y + width, TENNIS_LINE_COLOUR, TENNIS_MESH_OPA);
    sprite_line_blend(frame, right, y, left, y + width, TENNIS_LINE_COLOUR, TENNIS_MESH_OPA);
  }
  const int tape = ui_px(TENNIS_TAPE_WIDTH);
  const int centre = (left + right) / 2;
  sprite_fill(frame, (struct sprite_rect){centre - tape / 2, top, tape, bottom - top + 1},
    TENNIS_LINE_COLOUR);
  const int radius = ui_px(TENNIS_POST_RADIUS);
  sprite_fill_rounded(frame, (struct sprite_rect){left, 0, width, post}, radius,
    TENNIS_POST_COLOUR);
  sprite_fill_rounded(frame, (struct sprite_rect){left, board_tall - post, width, post}, radius,
    TENNIS_POST_COLOUR);
}

static void draw_paddle(const struct sprite_frame *frame, enum tennis_side side, float top) {
  const int swing_ms = state.game.swing_ms;
  const float push = (float)effects.recoil_ms[side] / TENNIS_RECOIL_MS;
  const float recoil = TENNIS_RECOIL_UNITS * push * push;
  const float left = side == TENNIS_PLAYER ? TENNIS_PADDLE_INSET - recoil
    : TENNIS_WIDTH - TENNIS_PADDLE_INSET - TENNIS_PADDLE_WIDTH + recoil;
  const int lunging = side == TENNIS_PLAYER && swing_ms < TENNIS_LUNGE_MS;
  const float reach = TENNIS_LUNGE_UNITS * sinf(HALF_TURN * (float)swing_ms / TENNIS_LUNGE_MS);
  const int x = field_px(lunging ? TENNIS_PADDLE_INSET + reach : left);
  const struct sprite_rect paddle = {x, field_px(top), field_px(TENNIS_PADDLE_WIDTH),
    field_px(TENNIS_PADDLE_HEIGHT)};
  const uint32_t colour = side == TENNIS_PLAYER ? player_colour() : TENNIS_COMPUTER_COLOUR;
  const int opacity = side == TENNIS_PLAYER ? player_opacity() : SPRITE_FULL_OPACITY;
  if (kit_shown()) {
    draw_painted_paddle(frame, side, paddle, opacity);
    return;
  }
  sprite_fill_rounded_blend(frame, paddle, ui_px(TENNIS_PADDLE_RADIUS), colour, opacity);
}

static uint32_t player_colour(void) {
  return effects.smash_glow_ms ? TENNIS_POWER_COLOUR : TENNIS_PLAYER_COLOUR;
}

static int player_opacity(void) {
  const struct tennis_game *game = &state.game;
  const int dimmed = effects.swing_missed && tennis_swing_resting(game) &&
    game->swing_ms > TENNIS_SWING_WINDOW_MS;
  return dimmed ? TENNIS_MISSED_OPA : SPRITE_FULL_OPACITY;
}

static void record_ghost(int index, int elapsed_ms) {
  const struct tennis_ball *ball = &state.game.balls[index];
  struct trail *trail = &effects.trails[index];
  if (ball->serve_wait_ms > 0) {
    trail->filled = 0;
    return;
  }
  if (elapsed_ms <= 0) return;
  const float turned = effects.spin_degrees[index] +
    (float)ball->curve_direction * TENNIS_SPIN_DEGREES_PER_S * (float)elapsed_ms / 1000.0f;
  effects.spin_degrees[index] = fmodf(turned, 360.0f);
  trail->newest = (trail->newest + 1) % TENNIS_GHOST_SAMPLES;
  trail->samples[trail->newest] = ghost_now(index);
  if (trail->filled < TENNIS_GHOST_SAMPLES) trail->filled++;
}

static void draw_ghosts(const struct sprite_frame *frame, int index) {
  static const struct ghost_look slice_look = {TENNIS_SLICE_GHOSTS, TENNIS_SLICE_GHOST_GAP,
    TENNIS_SLICE_GHOST_OPA, TENNIS_SLICE_GHOST_SHRINK};
  static const struct ghost_look smash_look = {TENNIS_SMASH_GHOSTS, TENNIS_SMASH_GHOST_GAP,
    TENNIS_SMASH_GHOST_OPA, TENNIS_SMASH_GHOST_SHRINK};
  const struct trail *trail = &effects.trails[index];
  const enum shot shot = shot_of(&state.game.balls[index]);
  if (shot == SHOT_FLAT || !trail->filled) return;
  const struct ghost_look *look = shot == SHOT_SMASH ? &smash_look : &slice_look;
  for (int g = look->count; g >= 1; g--) {
    struct ghost ghost;
    if (!ghost_at(trail, look->gap * (float)g, shot, &ghost)) continue;
    const float fade = 1.0f - (float)(g - 1) / (float)look->count;
    const float grow = 1.0f - look->shrink * (float)g / (float)look->count;
    draw_shot(frame, &ghost, grow, (int)lroundf((float)look->opacity * fade), 1);
  }
}

static int ghost_at(const struct trail *trail, float back, enum shot shot, struct ghost *out) {
  const int near = (int)back;
  if (near + 1 >= trail->filled) return 0;
  const struct ghost *newer = sample_back(trail, near);
  const struct ghost *older = sample_back(trail, near + 1);
  if (newer->shot != shot || older->shot != shot) return 0;
  const float share = back - (float)near;
  float turn = older->degrees - newer->degrees;
  turn -= 360.0f * roundf(turn / 360.0f);
  *out = (struct ghost){newer->x + (older->x - newer->x) * share,
    newer->y + (older->y - newer->y) * share,
    newer->scale + (older->scale - newer->scale) * share, newer->degrees + turn * share, shot};
  return 1;
}

static const struct ghost *sample_back(const struct trail *trail, int back) {
  return &trail->samples[(trail->newest - back + TENNIS_GHOST_SAMPLES) % TENNIS_GHOST_SAMPLES];
}

static struct ghost ghost_now(int index) {
  const struct tennis_ball *ball = &state.game.balls[index];
  const enum shot shot = shot_of(ball);
  const float degrees = shot == SHOT_SMASH ? heading_degrees(ball) : effects.spin_degrees[index];
  return (struct ghost){ball->x, ball->y, ball_scale(ball), degrees, shot};
}

static float heading_degrees(const struct tennis_ball *ball) {
  return atan2f(ball->speed_y, ball->speed_x) * 180.0f / HALF_TURN;
}

static enum shot shot_of(const struct tennis_ball *ball) {
  if (ball->power) return SHOT_SMASH;
  return ball->curve_direction ? SHOT_SLICE : SHOT_FLAT;
}

static void draw_shot(const struct sprite_frame *frame, const struct ghost *at, float grow,
  int opacity, int ghost) {
  if (kit_shown()) {
    draw_painted_shot(frame, at, grow, opacity, ghost);
    return;
  }
  draw_plain_shot(frame, at, grow, opacity, ghost);
}

static void draw_painted_shot(const struct sprite_frame *frame, const struct ghost *at, float grow,
  int opacity, int ghost) {
  const int smash = at->shot == SHOT_SMASH;
  const struct sprite_image *ball = smash ? kit.smash : kit.slice;
  const float size = field_at(TENNIS_BALL_SIZE) * at->scale * grow * TENNIS_ART_BALL_GROWTH *
    (smash ? TENNIS_ART_SMASH_SIZE : 1.0f);
  const float scale = size / (float)ball->width;
  const float x = field_at(at->x + TENNIS_BALL_SIZE / 2);
  const float y = field_at(at->y + TENNIS_BALL_SIZE / 2);
  if (smash && !ghost) {
    draw_centred(frame, &kit.smash_soft, (struct sprite_turn){x, y,
      scale * TENNIS_SMASH_HALO_SIZE, 0}, TENNIS_SMASH_HALO_OPA * opacity / SPRITE_FULL_OPACITY);
  }
  const struct sprite_image *soft = smash ? &kit.smash_soft : &kit.slice_soft;
  const struct sprite_image *image = ghost ? soft : ball;
  sprite_draw_turned(frame, image, (struct sprite_turn){x, y, scale, at->degrees}, opacity);
}

static void draw_centred(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_turn place, int opacity) {
  const float width = (float)image->width * place.scale;
  const float height = (float)image->height * place.scale;
  sprite_draw_scaled(frame, image, (struct sprite_area){place.x - width / 2, place.y - height / 2,
    width, height}, opacity);
}

static void draw_plain_shot(const struct sprite_frame *frame, const struct ghost *at, float grow,
  int opacity, int ghost) {
  const float radius = field_at(TENNIS_BALL_SIZE) * at->scale * grow / 2;
  const float x = field_at(at->x + TENNIS_BALL_SIZE / 2);
  const float y = field_at(at->y + TENNIS_BALL_SIZE / 2);
  if (at->shot == SHOT_SMASH && ghost) {
    sprite_disc(frame, x, y, radius * TENNIS_SMASH_GHOST_SOFT_SIZE, TENNIS_POWER_COLOUR,
      opacity / 2);
    sprite_disc(frame, x, y, radius * TENNIS_SMASH_GHOST_CORE, TENNIS_POWER_COLOUR, opacity);
    return;
  }
  const struct sprite_turn place = {x, y, radius, at->degrees};
  if (at->shot == SHOT_SMASH) {
    sprite_disc(frame, x, y, radius, TENNIS_POWER_COLOUR, opacity);
    draw_seam(frame, place, TENNIS_HOT_CORE_SIZE, TENNIS_HOT_CORE_COLOUR, opacity);
    return;
  }
  sprite_disc(frame, x, y, radius, TENNIS_BALL_COLOUR, opacity);
  draw_seam(frame, place, TENNIS_SEAM_WIDTH, TENNIS_SEAM_COLOUR, opacity);
}

static void draw_seam(const struct sprite_frame *frame, struct sprite_turn place, float width,
  uint32_t colour, int opacity) {
  const float angle = place.degrees * HALF_TURN / 180.0f;
  const float reach = place.scale * TENNIS_SEAM_REACH;
  const float seam[4] = {place.x - cosf(angle) * reach, place.y - sinf(angle) * reach,
    place.x + cosf(angle) * reach, place.y + sinf(angle) * reach};
  sprite_segment(frame, seam, place.scale * 2 * width, 1, colour, opacity);
}

static void draw_ball(const struct sprite_frame *frame, int index) {
  const struct tennis_ball *ball = &state.game.balls[index];
  const struct ghost now = ghost_now(index);
  if (now.shot != SHOT_FLAT) {
    draw_shot(frame, &now, 1.0f, SPRITE_FULL_OPACITY, 0);
    return;
  }
  const int step = tennis_ball_size_step(tennis_ball_height(ball));
  const float scale = serve_scale(ball) * tennis_ball_size_scale(step);
  if (kit_shown()) {
    draw_painted_ball(frame, ball, scale);
    return;
  }
  const int radius = (int)lroundf((float)ui_px(TENNIS_BALL_RADIUS) * tennis_ball_size_scale(step));
  sprite_fill_rounded(frame, ball_cell(ball->x, ball->y, scale, scale), radius, TENNIS_BALL_COLOUR);
}

static void fill_circle(const struct sprite_frame *frame, struct sprite_rect rect, uint32_t colour,
  int opacity) {
  const int radius = (rect.width < rect.height ? rect.width : rect.height) / 2;
  sprite_fill_rounded_blend(frame, rect, radius, colour, opacity);
}

static struct sprite_rect ball_cell(float x, float y, float across, float down) {
  const int size = field_px(TENNIS_BALL_SIZE);
  const int width = (int)lroundf((float)size * across);
  const int height = (int)lroundf((float)size * down);
  return (struct sprite_rect){field_px(x) + (size - width) / 2, field_px(y) + (size - height) / 2,
    width, height};
}

static float ball_scale(const struct tennis_ball *ball) {
  const int step = tennis_ball_size_step(tennis_ball_height(ball));
  return serve_scale(ball) * tennis_ball_size_scale(step);
}

static float serve_scale(const struct tennis_ball *ball) {
  if (ball->away_ms > 0 || ball->serve_wait_ms <= 0) return 1.0f;
  return ease_spring(progress(TENNIS_SERVE_WAIT_MS - ball->serve_wait_ms, TENNIS_BALL_SPRING_MS));
}

static float ease_out(float t) {
  const float left = 1.0f - t;
  return 1.0f - left * left * left;
}

static float ease_spring(float t) {
  if (t >= 1.0f) return 1.0f;
  return 1.0f - expf(-TENNIS_SPRING_DAMPING * t) * cosf(FULL_TURN * TENNIS_SPRING_TURNS * t);
}

static float progress(int elapsed_ms, int duration_ms) {
  if (elapsed_ms <= 0) return 0.0f;
  return elapsed_ms >= duration_ms ? 1.0f : (float)elapsed_ms / (float)duration_ms;
}

static float end_fade(int left_ms) {
  return fminf((float)left_ms / TENNIS_EFFECT_FADE_MS, 1.0f);
}

static int count_down(int *timer, int elapsed_ms) {
  *timer = *timer > elapsed_ms ? *timer - elapsed_ms : 0;
  return *timer;
}

static int field_px(float units) {
  return (int)lroundf(units * (float)board_px / TENNIS_WIDTH);
}

static float field_at(float units) {
  return units * (float)board_px / TENNIS_WIDTH;
}

static int ui_px(float design_px) {
  return (int)lroundf(design_px * (float)board_px / DESIGN_BOARD_WIDTH);
}
