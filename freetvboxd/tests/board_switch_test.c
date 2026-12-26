#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "board_switch.h"

#define PATH_TEXT 256

static int failures;
static char folder[PATH_TEXT];

static void expect(int condition, const char *test, const char *what);
static void touch(const char *name);
static void remove_folder(void);
static void test_sprites_without_switch_files(void);
static void test_old_sprites_file_changes_nothing(void);
static void test_lvgl_file_opts_one_game_out(void);

int main(void) {
  snprintf(folder, sizeof folder, "/tmp/board_switch_test.XXXXXX");
  if (!mkdtemp(folder)) {
    perror("mkdtemp");
    return 1;
  }
  test_sprites_without_switch_files();
  test_old_sprites_file_changes_nothing();
  test_lvgl_file_opts_one_game_out();
  remove_folder();
  if (failures) {
    fprintf(stderr, "board_switch_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("board_switch_test: ok\n");
  return 0;
}

static void test_sprites_without_switch_files(void) {
  const char *games[] = {"runner", "racer", "tennis", "golf", "snake", "bricks"};
  for (size_t i = 0; i < sizeof games / sizeof games[0]; i++) {
    expect(!board_switch_lvgl_chosen(folder, games[i]), games[i],
      "a box with no switch files plays the sprite board");
  }
  expect(!board_switch_lvgl_chosen("/no/such/folder", "snake"), "missing folder",
    "a missing folder plays the sprite board");
}

static void test_old_sprites_file_changes_nothing(void) {
  touch("tennis-sprites");
  expect(!board_switch_lvgl_chosen(folder, "tennis"), "old switch",
    "an old sprites switch file keeps the sprite board");
}

static void test_lvgl_file_opts_one_game_out(void) {
  touch("golf-lvgl");
  expect(board_switch_lvgl_chosen(folder, "golf"), "opt out", "golf-lvgl picks LVGL for golf");
  expect(!board_switch_lvgl_chosen(folder, "snake"), "opt out",
    "golf-lvgl leaves the other games on the sprite board");
}

static void touch(const char *name) {
  char path[PATH_TEXT * 2];
  snprintf(path, sizeof path, "%s/%s", folder, name);
  FILE *file = fopen(path, "w");
  if (file) fclose(file);
}

static void remove_folder(void) {
  const char *names[] = {"tennis-sprites", "golf-lvgl"};
  char path[PATH_TEXT * 2];
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    snprintf(path, sizeof path, "%s/%s", folder, names[i]);
    unlink(path);
  }
  rmdir(folder);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
  failures++;
}
