#include <stdio.h>
#include <stdlib.h>
#include "board_art.h"
#include "game_art_pack_files.h"
#include "ui_tennis_look.h"

static int failures;

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL board art: %s\n", what);
}

static void check_racer(void) {
  struct racer_art_files racer;
  expect(board_art_read_racer(NULL, 900, &racer) && !racer.road, "no folder gives plain Racer");
  expect(!board_art_read_racer(GAME_ART_PACK_HOST_DIRECTORY, 900, &racer) && racer.road_size &&
    racer.ground_sizes[RACER_DESERT] && racer.ground_sizes[RACER_SNOW] && racer.sky_sizes[RACER_SNOW] && racer.props_sizes[RACER_CITY] &&
    racer.cells[RACER_COAST] == board_art_racer_cells_720[RACER_COAST],
    "the pack gives every Racer land at 720");
  board_art_free_racer(&racer);
  expect(!racer.road && !racer.props[RACER_CITY], "free clears the Racer files");
  expect(!board_art_read_racer(GAME_ART_PACK_HOST_DIRECTORY, 1350, &racer) &&
    racer.cells[RACER_CITY] == board_art_racer_cells_1080[RACER_CITY],
    "a 1080 board reads the 1080 Racer art");
  board_art_free_racer(&racer);
}

static void check_tennis(void) {
  struct tennis_art_files tennis;
  expect(board_art_read_tennis(NULL, 1, &tennis) && !tennis.court && !tennis.stand,
    "no folder gives plain Tennis");
  for (int court = 1; court <= TENNIS_COURTS; court++) {
    expect(!board_art_read_tennis(GAME_ART_PACK_HOST_DIRECTORY, court, &tennis) &&
      tennis.court_size && tennis.stand_size, "the pack gives each court and its stand");
    board_art_free_tennis(&tennis);
  }
  expect(!tennis.court && !tennis.stand, "free clears the Tennis files");
  expect(board_art_read_tennis(GAME_ART_PACK_HOST_DIRECTORY, TENNIS_COURTS + 1, &tennis) &&
    !tennis.court_size, "a court past the last one is missing");
  board_art_free_tennis(&tennis);
  size_t kit_size = 0;
  unsigned char *kit = board_art_read_tennis_kit(GAME_ART_PACK_HOST_DIRECTORY, &kit_size);
  expect(kit && kit_size && board_art_tennis_kit_cells[0], "the pack gives the Tennis kit atlas");
  free(kit);
  expect(!board_art_read_tennis_kit(NULL, &kit_size) && !kit_size, "no folder gives no kit");
}

static void check_golf(void) {
  struct golf_art_files golf;
  expect(board_art_read_golf(NULL, &golf) && !golf.sprites, "no folder gives plain Mini golf");
  expect(!board_art_read_golf(GAME_ART_PACK_HOST_DIRECTORY, &golf) && golf.carpet_size &&
    golf.tile_sizes[GOLF_TILE_FELT] && golf.tile_sizes[GOLF_TILE_WATER] && golf.sprites_size &&
    golf.marks_size && golf.titles_size && golf.cells == board_art_golf_cells,
    "the pack gives the Mini golf carpet, tiles, sprites, stars and titles");
  board_art_free_golf(&golf);
  expect(!golf.sprites && !golf.tiles[GOLF_TILE_SAND], "free clears the Mini golf files");
}

static void check_snake_and_bricks(void) {
  struct snake_art_files snake;
  expect(board_art_read_snake(NULL, &snake) && !snake.sprites, "no folder gives plain Snake");
  expect(!board_art_read_snake(GAME_ART_PACK_HOST_DIRECTORY, &snake) && snake.sprites_size &&
    snake.board_sizes[0] && snake.board_sizes[SNAKE_ART_BOARDS - 1] &&
    snake.cells == board_art_snake_cells && snake.cells[0], "the pack gives every Snake board");
  board_art_free_snake(&snake);
  expect(!snake.sprites && !snake.boards[0], "free clears the Snake files");
  struct bricks_art_files bricks;
  expect(board_art_read_bricks("/nonexistent", &bricks) && !bricks.sprites_size,
    "a missing pack gives plain Bricks");
  board_art_free_bricks(&bricks);
  expect(!board_art_read_bricks(GAME_ART_PACK_HOST_DIRECTORY, &bricks) && bricks.sprites_size &&
    bricks.wall_sizes[BRICKS_ART_WALLS - 1] && bricks.cells[0], "the pack gives every Bricks wall");
  board_art_free_bricks(&bricks);
  expect(!bricks.sprites && !bricks.walls[0], "free clears the Bricks files");
}

int main(void) {
  check_racer();
  check_tennis();
  check_golf();
  check_snake_and_bricks();
  struct runner_art_files art;
  expect(board_art_read(NULL, &art) && !art.field && !art.sprites,
    "no folder gives the plain look");
  expect(!board_art_read(GAME_ART_PACK_HOST_DIRECTORY, &art) && art.field_size &&
    art.sprites_size && art.cells[0], "the pack gives the field, the sprites and the cells");
  board_art_free(&art);
  expect(!art.field && !art.sprites, "free clears the files");
  expect(board_art_read("/nonexistent", &art) && !art.field_size && !art.sprites_size,
    "a missing pack gives the plain look");
  board_art_free(&art);
  if (failures) return 1;
  printf("board_art_test: ok\n");
  return 0;
}
