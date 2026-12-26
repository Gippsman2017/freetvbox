#ifndef FREETVBOX_GAME_ART_PACK_H
#define FREETVBOX_GAME_ART_PACK_H

#include <stddef.h>
#include "kit.h"

void game_art_pack_start(void);
int game_art_pack_prefetch(const char *tag);
int game_art_pack_ready(void);
int game_art_pack_present(void);
unsigned char *game_art_pack_read_file(const char *name, size_t *size);

#endif
