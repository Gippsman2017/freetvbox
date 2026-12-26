#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_notice.h"
#include "game_picture.h"

#define LAYER_WIDTH 720
#define LAYER_HEIGHT 240
#define LAYER 7
#define FIRST_SURFACE 9
#define SURFACES 8
#define GAME 0xff0000ffU

static uint32_t by_chip[LAYER_HEIGHT][LAYER_WIDTH];
static uint32_t by_processor[LAYER_HEIGHT][LAYER_WIDTH];

struct pretend_surface {
  uint32_t *memory;
  int width;
  int height;
};

static struct pretend_surface surfaces[SURFACES];
static int copies;
static size_t flushed;
static int copies_until_refused = -1;
static int failures;

static void compare_corner(const struct ui_board_place *card, int corner, unsigned colour);
static void check_cost(const struct ui_board_place *card, int corner, int copy_limit);
static void check_refusals(void);
static int surfaces_in_use(void);
static struct pretend_surface *surface_of(uint32_t handle);
static void take_card(const struct ui_board_place *card, unsigned colour);
static void show_game(uint32_t shown[LAYER_HEIGHT][LAYER_WIDTH]);
static void expect(int condition, const char *what, int corner);

int main(void) {
  const struct ui_board_place card = {20, 10, 50, 40};
  for (int corner = 0; corner <= 20; corner++) compare_corner(&card, corner, (unsigned)corner);
  compare_corner(&card, 12, 99);
  expect(by_chip[10][20] == GAME && by_chip[10][69] == GAME && by_chip[49][20] == GAME &&
    by_chip[49][69] == GAME, "the game shows at the round corners", 12);
  expect(by_chip[10][45] != GAME && by_chip[30][20] != GAME, "the edges show the card", 12);
  const struct ui_board_place narrow = {5, 5, 12, 40};
  compare_corner(&narrow, 16, 3);
  const struct ui_board_place narrow_odd = {5, 5, 13, 41};
  compare_corner(&narrow_odd, 16, 4);
  const struct ui_board_place low = {5, 5, 60, 21};
  compare_corner(&low, 16, 5);
  check_cost(&(struct ui_board_place){20, 10, 460, 136}, 28, 35);
  check_cost(&(struct ui_board_place){20, 10, 690, 204}, 42, 51);
  check_refusals();
  game_picture_drop_notice();
  expect(!surfaces_in_use(), "the surfaces are freed", 0);
  game_notice_forget();
  if (failures) return 1;
  printf("game_picture_notice_test: ok\n");
  return 0;
}

static void compare_corner(const struct ui_board_place *card, int corner, unsigned colour) {
  take_card(card, colour);
  struct ui_board_place place;
  unsigned version = 0;
  const uint32_t *pixels = game_notice_pixels(&place, &version);
  show_game(by_chip);
  show_game(by_processor);
  copies = 0;
  flushed = 0;
  expect(!game_picture_show_notice(LAYER, &place, pixels, version, corner), "the chip copies",
    corner);
  game_notice_paint((uint8_t *)by_processor, sizeof by_processor[0], LAYER_WIDTH, LAYER_HEIGHT,
    corner);
  expect(!memcmp(by_chip, by_processor, sizeof by_chip), "both paths give the same picture",
    corner);
  expect(copies <= corner * 2 + 1, "rows with the same inset share one copy", corner);
  expect(surfaces_in_use() <= 3, "a card of another size frees the surfaces of the last", corner);
}

static void check_cost(const struct ui_board_place *card, int corner, int copy_limit) {
  compare_corner(card, corner, 6);
  const size_t card_bytes = (size_t)card->width * (size_t)card->height * sizeof(uint32_t);
  expect(copies <= copy_limit, "a frame needs few copies", corner);
  expect(flushed <= card_bytes * 5, "a frame flushes at most five cards", corner);
  printf("game_picture_notice_test: %dx%d corner %d: %d copies, %zu KB flushed\n", card->width,
    card->height, corner, copies, flushed / 1024);
}

static void check_refusals(void) {
  const struct ui_board_place card = {20, 10, 50, 40};
  take_card(&card, 7);
  struct ui_board_place place;
  unsigned version = 0;
  const uint32_t *pixels = game_notice_pixels(&place, &version);
  copies = 0;
  expect(!game_picture_show_notice(LAYER, &place, pixels, version, 12), "no copy is refused", 12);
  const int all = copies;
  for (int taken = 0; taken < all; taken++) {
    copies_until_refused = taken;
    show_game(by_chip);
    show_game(by_processor);
    expect(game_picture_show_notice(LAYER, &place, pixels, version, 12) != 0,
      "a refused copy is reported", 12);
    game_notice_paint((uint8_t *)by_chip, sizeof by_chip[0], LAYER_WIDTH, LAYER_HEIGHT, 12);
    game_notice_paint((uint8_t *)by_processor, sizeof by_processor[0], LAYER_WIDTH, LAYER_HEIGHT,
      12);
    expect(!memcmp(by_chip, by_processor, sizeof by_chip), "the processor completes the card", 12);
  }
  copies_until_refused = -1;
}

static void take_card(const struct ui_board_place *card, unsigned colour) {
  const size_t count = (size_t)card->width * (size_t)card->height;
  uint32_t *pixels = malloc(count * sizeof *pixels);
  if (!pixels) abort();
  for (size_t i = 0; i < count; i++) pixels[i] = 0x00100000U + colour * 0x1000U + (uint32_t)i;
  game_notice_take(card, card, pixels);
  free(pixels);
}

static void show_game(uint32_t shown[LAYER_HEIGHT][LAYER_WIDTH]) {
  for (int y = 0; y < LAYER_HEIGHT; y++) for (int x = 0; x < LAYER_WIDTH; x++) shown[y][x] = GAME;
}

static int surfaces_in_use(void) {
  int count = 0;
  for (int i = 0; i < SURFACES; i++) count += surfaces[i].memory != NULL;
  return count;
}

static struct pretend_surface *surface_of(uint32_t handle) {
  const uint32_t index = handle - FIRST_SURFACE;
  if (handle < FIRST_SURFACE || index >= SURFACES || !surfaces[index].memory) abort();
  return &surfaces[index];
}

int ygp_layer_createGraphics(int width, int height, int flags, uint32_t *layer) {
  (void)flags;
  for (uint32_t i = 0; i < SURFACES; i++) {
    if (surfaces[i].memory) continue;
    surfaces[i].memory = calloc((size_t)width * (size_t)height, sizeof(uint32_t));
    surfaces[i].width = width;
    surfaces[i].height = height;
    *layer = FIRST_SURFACE + i;
    return surfaces[i].memory ? 0 : 1;
  }
  return 1;
}

int ygp_layer_getMemory(uint32_t layer, void **buffer, uint32_t *pitch) {
  const struct pretend_surface *surface = surface_of(layer);
  *buffer = surface->memory;
  *pitch = (uint32_t)surface->width * 4;
  return 0;
}

int ygp_layer_destroyGraphics(uint32_t layer) {
  struct pretend_surface *surface = surface_of(layer);
  free(surface->memory);
  *surface = (struct pretend_surface){0};
  return 0;
}

int ygp_layer_drawFilledRect(uint32_t layer, int x, int y, int width, int height, uint32_t argb) {
  (void)layer, (void)x, (void)y, (void)width, (void)height, (void)argb;
  return 1;
}

int ygp_layer_copySurface(uint32_t output, int output_x, int output_y, int output_width,
  int output_height, uint32_t source, int source_x, int source_y, int source_width,
  int source_height) {
  if (!copies_until_refused) return 1;
  if (copies_until_refused > 0) copies_until_refused--;
  const struct pretend_surface *surface = surface_of(source);
  copies++;
  flushed += (size_t)surface->width * (size_t)surface->height * sizeof(uint32_t);
  expect(output == LAYER, "the card is copied to the layer", 0);
  expect(source_x >= 0 && source_y >= 0 && source_width > 0 && source_height > 0 &&
    source_x + source_width <= surface->width && source_y + source_height <= surface->height,
    "the copy stays inside its surface", 0);
  expect(output_width == source_width && output_height == source_height, "nothing is stretched", 0);
  for (int y = 0; y < output_height; y++) {
    memcpy(&by_chip[output_y + y][output_x],
      surface->memory + (source_y + y) * surface->width + source_x,
      (size_t)output_width * sizeof(uint32_t));
  }
  return 0;
}

static void expect(int condition, const char *what, int corner) {
  if (condition) return;
  failures++;
  fprintf(stderr, "game_picture_notice_test: %s (corner %d)\n", what, corner);
}
