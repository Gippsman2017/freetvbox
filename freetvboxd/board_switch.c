#include "board_switch.h"

#include <stdio.h>
#include <unistd.h>

#define BOARD_SWITCH_PATH_LIMIT 256

int board_switch_lvgl_chosen(const char *folder, const char *game) {
  char path[BOARD_SWITCH_PATH_LIMIT];
  const int written = snprintf(path, sizeof path, "%s/%s-lvgl", folder, game);
  if (written < 0 || (size_t)written >= sizeof path) return 0;
  return access(path, F_OK) == 0;
}
