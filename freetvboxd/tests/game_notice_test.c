#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_notice.h"

#define LAYER_WIDTH 64
#define LAYER_HEIGHT 40
#define GAME 0xff0000ffU
#define CARD 0x00123400U
#define OPAQUE 0xff000000U

static uint32_t layer[LAYER_HEIGHT][LAYER_WIDTH];
static int failures;

static void expect(int condition, const char *what);
static void draw_card(const struct ui_board_place *card, int rows_at_once, uint32_t mark);
static void show_game_frame(void);
static uint32_t card_colour(int x, int y, uint32_t mark);
static int card_shows(const struct ui_board_place *card, uint32_t mark);

int main(void) {
  const struct ui_board_place card = {40, 4, 20, 12};
  show_game_frame();
  game_notice_paint((uint8_t *)layer, sizeof layer[0], LAYER_WIDTH, LAYER_HEIGHT, 0);
  expect(layer[8][45] == GAME, "no card, no change");
  draw_card(&card, 5, 0);
  for (int frame = 0; frame < 3; frame++) {
    show_game_frame();
    game_notice_paint((uint8_t *)layer, sizeof layer[0], LAYER_WIDTH, LAYER_HEIGHT, 0);
    expect(card_shows(&card, 0), "the card stays above each game frame");
    expect(layer[8][39] == GAME && layer[8][60] == GAME && layer[3][45] == GAME &&
      layer[16][45] == GAME, "the game shows around the card");
  }
  const struct ui_board_place digit = {48, 8, 4, 4};
  uint32_t pixels[4 * 4];
  for (int i = 0; i < 16; i++) pixels[i] = 0x00abcdefU;
  unsigned before = 0;
  unsigned after = 0;
  struct ui_board_place place;
  game_notice_pixels(&place, &before);
  game_notice_take(&card, &digit, pixels);
  game_notice_pixels(&place, &after);
  expect(before != after, "a new second has a new version");
  game_notice_paint((uint8_t *)layer, sizeof layer[0], LAYER_WIDTH, LAYER_HEIGHT, 0);
  expect(layer[9][49] == 0xffabcdefU && layer[9][47] == card_colour(47, 9, 0),
    "a small change keeps the rest of the card");
  show_game_frame();
  game_notice_paint((uint8_t *)layer, sizeof layer[0], LAYER_WIDTH, LAYER_HEIGHT, 5);
  expect(layer[4][40] == GAME && layer[4][59] == GAME && layer[15][40] == GAME &&
    layer[15][59] == GAME, "the game shows at the round corners");
  expect(layer[4][50] != GAME && layer[10][40] != GAME, "the edges between them show the card");
  const struct ui_board_place wider = {30, 4, 30, 12};
  draw_card(&wider, 12, 7);
  show_game_frame();
  game_notice_paint((uint8_t *)layer, sizeof layer[0], LAYER_WIDTH, LAYER_HEIGHT, 0);
  expect(card_shows(&wider, 7), "a card of another size replaces the first");
  const struct ui_board_place outside = {50, 4, 30, 12};
  draw_card(&outside, 12, 0);
  show_game_frame();
  game_notice_paint((uint8_t *)layer, sizeof layer[0], LAYER_WIDTH, LAYER_HEIGHT, 0);
  expect(layer[8][55] == GAME, "a card over the edge is not drawn");
  game_notice_forget();
  expect(!game_notice_pixels(&place, &after) && !place.width, "the card is gone");
  if (failures) return 1;
  printf("game_notice_test: ok\n");
  return 0;
}

static void draw_card(const struct ui_board_place *card, int rows_at_once, uint32_t mark) {
  for (int y = 0; y < LAYER_HEIGHT; y += rows_at_once) {
    const int rows = y + rows_at_once > LAYER_HEIGHT ? LAYER_HEIGHT - y : rows_at_once;
    const struct ui_board_place area = {10, y, LAYER_WIDTH, rows};
    uint32_t *pixels = malloc((size_t)rows * LAYER_WIDTH * sizeof *pixels);
    for (int i = 0; pixels && i < rows * LAYER_WIDTH; i++) {
      pixels[i] = card_colour(10 + i % LAYER_WIDTH, y + i / LAYER_WIDTH, mark) & ~OPAQUE;
    }
    if (pixels) game_notice_take(card, &area, pixels);
    free(pixels);
  }
}

static void show_game_frame(void) {
  for (int y = 0; y < LAYER_HEIGHT; y++) for (int x = 0; x < LAYER_WIDTH; x++) layer[y][x] = GAME;
}

static uint32_t card_colour(int x, int y, uint32_t mark) {
  return OPAQUE | (CARD + (uint32_t)(y * 100 + x) + mark);
}

static int card_shows(const struct ui_board_place *card, uint32_t mark) {
  for (int y = card->y; y < card->y + card->height; y++) {
    for (int x = card->x; x < card->x + card->width; x++) {
      if (layer[y][x] != card_colour(x, y, mark)) return 0;
    }
  }
  return 1;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "game_notice_test: %s\n", what);
}
