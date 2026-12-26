#include "board_art.h"

#include <stdio.h>
#include <stdlib.h>
#include "game_art_pack_files.h"

#define RUNNER_FIELD "fields-runner.jpg"
#define RUNNER_SPRITES "sprites-runner.jpg"
#define RACER_NAME_LIMIT 40
#define RACER_WIDE_BOARD 1100
#define SNAKE_SPRITES "sprites-snake-1080.jpg"
#define BRICKS_SPRITES "sprites-bricks-1080.jpg"
#define TENNIS_NAME_LIMIT 32
#define TENNIS_KIT "sprites-tennis-kit.jpg"

static const char *const golf_tile_files[GOLF_TILES] = {"fields-golf-1080-felt.jpg",
  "fields-golf-1080-sand.jpg", "fields-golf-1080-water.jpg"};

static const char *const racer_land_names[RACER_LANDS] = {"coast", "desert", "forest", "city",
  "snow"};

static unsigned char *read_racer_file(const char *directory, const char *kind,
  const char *size_name, const char *part, size_t *size);
static unsigned char *read_ground_file(const char *directory, int land, size_t *size);
static int racer_files_complete(const struct racer_art_files *files);
static unsigned char *read_tennis_file(const char *directory, const char *part, int court,
  size_t *size);
static int golf_files_complete(const struct golf_art_files *files);
static const uint8_t *read_numbered(const char *directory, const char *game, int number,
  size_t *size);
static const uint8_t *read_named(const char *directory, const char *name, size_t *size);

int board_art_read(const char *directory, struct runner_art_files *out) {
  *out = (struct runner_art_files){0};
  if (!directory) return 1;
  size_t field_size = 0;
  size_t sprites_size = 0;
  unsigned char *field = game_art_pack_read(directory, RUNNER_FIELD, 1, &field_size);
  unsigned char *sprites = game_art_pack_read(directory, RUNNER_SPRITES, 1, &sprites_size);
  *out = (struct runner_art_files){field, field ? field_size : 0, sprites,
    sprites ? sprites_size : 0, board_art_runner_cells};
  return !field || !sprites;
}

void board_art_free(struct runner_art_files *files) {
  free((void *)files->field);
  free((void *)files->sprites);
  *files = (struct runner_art_files){0};
}

int board_art_read_racer(const char *directory, int width, struct racer_art_files *out) {
  *out = (struct racer_art_files){0};
  if (!directory) return 1;
  const int wide = width >= RACER_WIDE_BOARD;
  const char *size_name = wide ? "1080" : "720";
  for (int land = 0; land < RACER_LANDS; land++) {
    const char *land_name = racer_land_names[land];
    out->skies[land] = read_racer_file(directory, "fields", size_name, land_name,
      &out->sky_sizes[land]);
    out->props[land] = read_racer_file(directory, "sprites", size_name, land_name,
      &out->props_sizes[land]);
    out->cells[land] = wide ? board_art_racer_cells_1080[land] : board_art_racer_cells_720[land];
    out->grounds[land] = read_ground_file(directory, land, &out->ground_sizes[land]);
  }
  out->objects = read_racer_file(directory, "sprites", size_name, "objects", &out->objects_size);
  out->object_cells = wide ? board_art_racer_objects_1080 : board_art_racer_objects_720;
  out->effects = read_racer_file(directory, "sprites", size_name, "effects", &out->effects_size);
  out->effect_cells = wide ? board_art_racer_effects_1080 : board_art_racer_effects_720;
  out->damage = read_racer_file(directory, "sprites", size_name, "damage", &out->damage_size);
  out->damage_cells = wide ? board_art_racer_damage_1080 : board_art_racer_damage_720;
  out->road = read_racer_file(directory, "fields", size_name, "road", &out->road_size);

  return !racer_files_complete(out);
}

void board_art_free_racer(struct racer_art_files *files) {
  for (int land = 0; land < RACER_LANDS; land++) {
    free((void *)files->skies[land]);
    free((void *)files->props[land]);
    free((void *)files->grounds[land]);
  }
  free((void *)files->road);
  free((void *)files->objects);
  free((void *)files->effects);
  free((void *)files->damage);
  *files = (struct racer_art_files){0};
}

int board_art_read_tennis(const char *directory, int court, struct tennis_art_files *out) {
  *out = (struct tennis_art_files){0};
  if (!directory) return 1;
  out->court = read_tennis_file(directory, "court", court, &out->court_size);
  out->stand = read_tennis_file(directory, "stand", court, &out->stand_size);
  return !out->court || !out->stand;
}

void board_art_free_tennis(struct tennis_art_files *files) {
  free((void *)files->court);
  free((void *)files->stand);
  *files = (struct tennis_art_files){0};
}

unsigned char *board_art_read_tennis_kit(const char *directory, size_t *size) {
  *size = 0;
  unsigned char *bytes = directory ? game_art_pack_read(directory, TENNIS_KIT, 1, size) : NULL;
  if (!bytes) *size = 0;
  return bytes;
}

int board_art_read_golf(const char *directory, struct golf_art_files *out) {
  *out = (struct golf_art_files){0};
  if (!directory) return 1;
  out->carpet = game_art_pack_read(directory, "fields-golf.jpg", 1, &out->carpet_size);
  for (int tile = 0; tile < GOLF_TILES; tile++) {
    out->tiles[tile] = game_art_pack_read(directory, golf_tile_files[tile], 1,
      &out->tile_sizes[tile]);
  }
  out->sprites = game_art_pack_read(directory, "sprites-golf-1080.jpg", 1, &out->sprites_size);
  out->marks = game_art_pack_read(directory, "sprites-golf.jpg", 1, &out->marks_size);
  out->titles = game_art_pack_read(directory, "end-titles-titles.jpg", 1, &out->titles_size);
  out->cells = board_art_golf_cells;
  out->mark_cells = board_art_golf_mark_cells;
  out->title_cells = board_art_title_cells;
  return !golf_files_complete(out);
}

void board_art_free_golf(struct golf_art_files *files) {
  free((void *)files->carpet);
  for (int tile = 0; tile < GOLF_TILES; tile++) free((void *)files->tiles[tile]);
  free((void *)files->sprites);
  free((void *)files->marks);
  free((void *)files->titles);
  *files = (struct golf_art_files){0};
}

static unsigned char *read_racer_file(const char *directory, const char *kind,
  const char *size_name, const char *part, size_t *size) {
  char name[RACER_NAME_LIMIT];
  snprintf(name, sizeof name, "%s-racer-%s-%s.jpg", kind, size_name, part);
  *size = 0;
  unsigned char *bytes = game_art_pack_read(directory, name, 1, size);
  if (!bytes) *size = 0;
  return bytes;
}

static unsigned char *read_ground_file(const char *directory, int land, size_t *size) {
  char name[RACER_NAME_LIMIT];
  snprintf(name, sizeof name, "fields-ground-%s.jpg", racer_land_names[land]);
  *size = 0;
  unsigned char *bytes = game_art_pack_read(directory, name, 1, size);
  if (!bytes) *size = 0;
  return bytes;
}

static int racer_files_complete(const struct racer_art_files *files) {
  for (int land = 0; land < RACER_LANDS; land++) {
    if (!files->skies[land] || !files->props[land] || !files->grounds[land]) return 0;
  }
  return files->road && files->objects;
}

static unsigned char *read_tennis_file(const char *directory, const char *part, int court,
  size_t *size) {
  char name[TENNIS_NAME_LIMIT];
  snprintf(name, sizeof name, "fields-tennis-%s-%d.jpg", part, court);
  *size = 0;
  unsigned char *bytes = game_art_pack_read(directory, name, 1, size);
  if (!bytes) *size = 0;
  return bytes;
}

static int golf_files_complete(const struct golf_art_files *files) {
  for (int tile = 0; tile < GOLF_TILES; tile++) {
    if (!files->tiles[tile]) return 0;
  }
  return files->carpet && files->sprites && files->marks && files->titles;
}

int board_art_read_snake(const char *directory, struct snake_art_files *out) {
  *out = (struct snake_art_files){0};
  if (!directory) return 1;
  int complete = 1;
  for (int i = 0; i < SNAKE_ART_BOARDS; i++) {
    out->boards[i] = read_numbered(directory, "snake", i + 1, &out->board_sizes[i]);
    complete = complete && out->boards[i];
  }
  out->sprites = read_named(directory, SNAKE_SPRITES, &out->sprites_size);
  out->cells = board_art_snake_cells;
  return !complete || !out->sprites;
}

void board_art_free_snake(struct snake_art_files *files) {
  for (int i = 0; i < SNAKE_ART_BOARDS; i++) free((void *)files->boards[i]);
  free((void *)files->sprites);
  *files = (struct snake_art_files){0};
}

int board_art_read_bricks(const char *directory, struct bricks_art_files *out) {
  *out = (struct bricks_art_files){0};
  if (!directory) return 1;
  int complete = 1;
  for (int i = 0; i < BRICKS_ART_WALLS; i++) {
    out->walls[i] = read_numbered(directory, "bricks", i + 1, &out->wall_sizes[i]);
    complete = complete && out->walls[i];
  }
  out->sprites = read_named(directory, BRICKS_SPRITES, &out->sprites_size);
  out->cells = board_art_bricks_cells;
  return !complete || !out->sprites;
}

void board_art_free_bricks(struct bricks_art_files *files) {
  for (int i = 0; i < BRICKS_ART_WALLS; i++) free((void *)files->walls[i]);
  free((void *)files->sprites);
  *files = (struct bricks_art_files){0};
}

static const uint8_t *read_numbered(const char *directory, const char *game, int number,
  size_t *size) {
  char name[RACER_NAME_LIMIT];
  snprintf(name, sizeof name, "fields-%s-1080-%d.jpg", game, number);
  return read_named(directory, name, size);
}

static const uint8_t *read_named(const char *directory, const char *name, size_t *size) {
  *size = 0;
  unsigned char *bytes = game_art_pack_read(directory, name, 1, size);
  if (!bytes) *size = 0;
  return bytes;
}
