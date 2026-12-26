#ifndef FREETVBOX_BOARD_FIELD_H
#define FREETVBOX_BOARD_FIELD_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"

#define BOARD_FIELD_LIMIT 8
#define BOARD_FIELD_SLOTS 2

struct board_field_shelf {
  const uint8_t *bytes[BOARD_FIELD_LIMIT];
  size_t sizes[BOARD_FIELD_LIMIT];
  int count;
  int width;
  int height;
  int wraps;
  struct sprite_image slots[BOARD_FIELD_SLOTS];
  int slot_fields[BOARD_FIELD_SLOTS];
  int shown_slot;
  pthread_t loader;
  int loading;
  int loading_slot;
  int loading_field;
  int loaded;
  int load_failed;
};

int board_field_start(struct board_field_shelf *shelf, const uint8_t *const *bytes,
  const size_t *sizes, int count, int width, int height, int wraps);
const struct sprite_image *board_field_show(struct board_field_shelf *shelf, int field);
void board_field_wait(struct board_field_shelf *shelf);
void board_field_stop(struct board_field_shelf *shelf);

#endif
