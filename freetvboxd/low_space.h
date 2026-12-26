#ifndef FREETVBOX_LOW_SPACE_H
#define FREETVBOX_LOW_SPACE_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

#define LOW_SPACE_FULL_HOURS 3
#define LOW_SPACE_CLEAR_HOURS (UI_LOW_SPACE_HOURS + 5)

enum low_space_level { LOW_SPACE_NONE, LOW_SPACE_LOW, LOW_SPACE_FULL };

void low_space_load(const char *path);
enum low_space_level low_space_level(int64_t room_bytes, int64_t bytes_per_hour);
enum low_space_level low_space_due(int64_t room_bytes, int64_t bytes_per_hour);
void low_space_seen(enum low_space_level level);
enum low_space_level low_space_last_seen(void);
void low_space_message(enum low_space_level level, int64_t room_bytes, int64_t bytes_per_hour,
  char *out, size_t size);

#endif
