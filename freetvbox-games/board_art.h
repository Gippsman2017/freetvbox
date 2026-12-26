#ifndef FREETVBOX_BOARD_ART_H
#define FREETVBOX_BOARD_ART_H

#include "bricks_board.h"
#include "golf_board.h"
#include "racer_board.h"
#include "runner_board.h"
#include "snake_board.h"
#include "tennis_board.h"

extern const char board_art_runner_cells[];
extern const char board_art_tennis_kit_cells[];
extern const char *const board_art_racer_cells_720[RACER_LANDS];
extern const char *const board_art_racer_cells_1080[RACER_LANDS];
extern const char board_art_racer_objects_720[];
extern const char board_art_racer_objects_1080[];
extern const char board_art_racer_effects_720[];
extern const char board_art_racer_effects_1080[];
extern const char board_art_racer_damage_720[];
extern const char board_art_racer_damage_1080[];
extern const char board_art_golf_cells[];
extern const char board_art_golf_mark_cells[];
extern const char board_art_title_cells[];
extern const char board_art_snake_cells[];
extern const char board_art_bricks_cells[];

int board_art_read(const char *directory, struct runner_art_files *out);
void board_art_free(struct runner_art_files *files);
int board_art_read_racer(const char *directory, int width, struct racer_art_files *out);
void board_art_free_racer(struct racer_art_files *files);
int board_art_read_tennis(const char *directory, int court, struct tennis_art_files *out);
void board_art_free_tennis(struct tennis_art_files *files);
unsigned char *board_art_read_tennis_kit(const char *directory, size_t *size);
int board_art_read_golf(const char *directory, struct golf_art_files *out);
void board_art_free_golf(struct golf_art_files *files);
int board_art_read_snake(const char *directory, struct snake_art_files *out);
void board_art_free_snake(struct snake_art_files *files);
int board_art_read_bricks(const char *directory, struct bricks_art_files *out);
void board_art_free_bricks(struct bricks_art_files *files);

#endif
