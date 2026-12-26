#ifndef FREETVBOX_GAME_ART_PACK_FILES_H
#define FREETVBOX_GAME_ART_PACK_FILES_H

#include <stddef.h>
#include "game_art_pack_tag.h"

#define GAME_ART_PACK_ROOT "/tmp/sda1/freetvbox/game-art"
#define GAME_ART_PACK_DIRECTORY GAME_ART_PACK_ROOT "/" GAME_ART_PACK_TAG
#define GAME_ART_PACK_HOST_DIRECTORY "build/game-art/" GAME_ART_PACK_TAG
#define GAME_ART_PACK_FILE_BYTES_LIMIT (2L * 1024 * 1024)

struct game_art_pack_file {
  const char *name;
  const char *sha256;
  long bytes;
};

extern const struct game_art_pack_file game_art_pack_files[GAME_ART_PACK_FILE_COUNT];
extern const char *const game_art_pack_names[GAME_ART_PACK_FILE_COUNT];

int game_art_pack_index(const char *name);
unsigned char *game_art_pack_read(const char *directory, const char *name, int check_sha256,
  size_t *size);

#endif
