#ifndef FREETVBOX_KIDS_PICTURES_H
#define FREETVBOX_KIDS_PICTURES_H

#include <stdint.h>
#include "ui_kids_rules.h"

#define KIDS_PICTURE_WIDTH 640
#define KIDS_PICTURE_HEIGHT 360
#define KIDS_PICTURE_PIXELS (KIDS_PICTURE_WIDTH * KIDS_PICTURE_HEIGHT)
#define KIDS_PICTURE_RETRY_SECONDS (6 * 60 * 60)
#define KIDS_PICTURES_LIMIT (100 * 1000 * 1000 / (KIDS_PICTURE_PIXELS * 4) - 1)

struct kids_picture_turns {
  int64_t tried[UI_KIDS_SERIES_LIMIT];
  char titles[UI_KIDS_SERIES_LIMIT][UI_LONG_TEXT];
};

void kids_pictures_use(const char *directory);
int kids_picture_saved(const char *title);
int kids_picture_save(const char *title, const uint32_t *pixels);
int kids_picture_load(const char *title, uint32_t *pixels);
int kids_picture_due(struct kids_picture_turns *turns, int turn, const char *title,
  int64_t monotonic);
int kids_pictures_trim(const struct ui_kids_rules *rules, int limit);
int kids_picture_wanted(struct kids_picture_turns *turns, const struct ui_kids_rules *rules,
  int64_t monotonic);

#endif
