#ifndef FREETVBOX_GAME_STICKS_H
#define FREETVBOX_GAME_STICKS_H

#include <stdint.h>
#include "game_files.h"
#include "usb_mounts.h"

#define GAME_STICK_FILE_LIMIT 64

struct game_stick_file {
  struct game_file_entry entry;
  int64_t added;
};

void game_sticks_start(const struct usb_mount_sources *sources, const char *saves);
void game_sticks_ask(void);
int game_sticks_read(struct game_stick_file *out, int limit, int *folders);

#endif
