#ifndef FREETVBOX_MEDIA_PICTURE_H
#define FREETVBOX_MEDIA_PICTURE_H

#include "media_places.h"
#include "picture.h"

#define MEDIA_PICTURE_WIDTH_LIMIT 1920
#define MEDIA_PICTURE_HEIGHT_LIMIT 1080

enum media_answer media_picture_read(const char *place, const char *path, int width, int height,
  struct picture *out);
unsigned char *media_picture_bitmap(const struct picture *picture, size_t *size);

#endif
