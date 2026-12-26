#include "game_art_pack_files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sha256.h"

#define PATH_TEXT 256

static unsigned char *read_exactly(const char *path, long bytes);
static int matches_sha256(const unsigned char *bytes, size_t size, const char *expected);

int game_art_pack_index(const char *name) {
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) {
    if (!strcmp(game_art_pack_files[i].name, name)) return i;
  }
  return -1;
}

unsigned char *game_art_pack_read(const char *directory, const char *name, int check_sha256,
  size_t *size) {
  const int index = game_art_pack_index(name);
  if (index < 0) return NULL;
  const struct game_art_pack_file *file = &game_art_pack_files[index];
  if (file->bytes > GAME_ART_PACK_FILE_BYTES_LIMIT) return NULL;
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", directory, name);
  unsigned char *bytes = read_exactly(path, file->bytes);
  const int damaged = bytes && check_sha256 &&
    !matches_sha256(bytes, (size_t)file->bytes, file->sha256);
  if (!bytes || damaged) {
    free(bytes);
    return NULL;
  }
  *size = (size_t)file->bytes;
  return bytes;
}

static unsigned char *read_exactly(const char *path, long bytes) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  unsigned char *data = malloc((size_t)bytes + 1);
  const size_t got = data ? fread(data, 1, (size_t)bytes + 1, file) : 0;
  fclose(file);
  if (got == (size_t)bytes) return data;
  free(data);
  return NULL;
}

static int matches_sha256(const unsigned char *bytes, size_t size, const char *expected) {
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  char hex[2 * SHA256_BYTES + 1];
  sha256_start(&hash);
  sha256_add(&hash, bytes, size);
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  return !strcmp(hex, expected);
}
