#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "game_art_pack_files.h"

#define PATH_TEXT 256

static int failures;

static void test_every_built_file_reads(void);
static void test_changed_file_is_rejected(void);
static void test_missing_and_unknown_files_are_rejected(void);
static int copy_with_change(const char *from, const char *to);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_every_built_file_reads();
  test_changed_file_is_rejected();
  test_missing_and_unknown_files_are_rejected();
  if (failures) {
    printf("game_art_pack_files_test: %d failures\n", failures);
    return 1;
  }
  printf("game_art_pack_files_test: ok\n");
  return 0;
}

static void test_every_built_file_reads(void) {
  const char *test = "every built file reads";
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) {
    size_t size = 0;
    unsigned char *bytes = game_art_pack_read(GAME_ART_PACK_HOST_DIRECTORY,
      game_art_pack_files[i].name, 1, &size);
    const int read = bytes && size == (size_t)game_art_pack_files[i].bytes;
    expect(read, test, game_art_pack_files[i].name);
    free(bytes);
  }
}

static void test_changed_file_is_rejected(void) {
  const char *test = "changed file is rejected";
  char folder[] = "/tmp/game-art-XXXXXX";
  if (!mkdtemp(folder)) return;
  const char *name = game_art_pack_files[0].name;
  char from[PATH_TEXT];
  char to[PATH_TEXT];
  snprintf(from, sizeof from, "%s/%s", GAME_ART_PACK_HOST_DIRECTORY, name);
  snprintf(to, sizeof to, "%s/%s", folder, name);
  expect(!copy_with_change(from, to), test, "copies the file");
  size_t size = 0;
  unsigned char *bytes = game_art_pack_read(folder, name, 1, &size);
  expect(!bytes, test, "one changed byte fails the SHA-256 check");
  free(bytes);
  bytes = game_art_pack_read(folder, name, 0, &size);
  expect(bytes != NULL, test, "a verified file skips the SHA-256 check");
  free(bytes);
  unlink(to);
  rmdir(folder);
}

static void test_missing_and_unknown_files_are_rejected(void) {
  const char *test = "missing and unknown files are rejected";
  size_t size = 0;
  expect(!game_art_pack_read("/nonexistent", game_art_pack_files[0].name, 1, &size), test,
    "a missing pack reads as no art");
  expect(!game_art_pack_read(GAME_ART_PACK_HOST_DIRECTORY, "unknown.jpg", 1, &size), test,
    "a name outside the list reads as no art");
  expect(game_art_pack_index("../covers-snake-plate.jpg") < 0, test, "a path is not a pack name");
}

static int copy_with_change(const char *from, const char *to) {
  FILE *source = fopen(from, "rb");
  FILE *target = fopen(to, "wb");
  int failed = !source || !target;
  int byte;
  long offset = 0;
  while (!failed && (byte = fgetc(source)) != EOF) {
    if (offset++ == 100) byte ^= 1;
    failed = fputc(byte, target) == EOF;
  }
  if (source) fclose(source);
  if (target && fclose(target)) failed = 1;
  return failed;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
