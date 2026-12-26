#ifndef FREETVBOX_GAME_SOUNDS_H
#define FREETVBOX_GAME_SOUNDS_H

#include <stddef.h>
#include "sound_pack.h"

#define GAME_SOUNDS_NAME_TEXT 32

struct game_sounds_source {
  int (*present)(void);
  int (*detailed)(void);
  int (*cues_on)(void);
  int (*american)(void);
  unsigned char *(*read)(const char *name, size_t *size);
  struct sound_pack *(*use)(struct sound_pack *pack);
};

void game_sounds_set_source(const struct game_sounds_source *source);
int game_sounds_start(void);
void game_sounds_use(const char *game);
int game_sounds_load(const char *game);
unsigned game_sounds_parts(int detailed, int cues_on, int american);
int game_sounds_file_name(const char *game, char *out, size_t size);

#endif
