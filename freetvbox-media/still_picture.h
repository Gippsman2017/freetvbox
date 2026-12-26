#ifndef FREETVBOX_MEDIA_STILL_PICTURE_H
#define FREETVBOX_MEDIA_STILL_PICTURE_H

#include <libavformat/avio.h>

#define STILL_FILE_BYTES_LIMIT (64 * 1024 * 1024)
#define STILL_JPEG_PIXELS_LIMIT 110000000LL
#define STILL_PNG_PIXELS_LIMIT 26000000LL
#define STILL_SIDE_LIMIT 4096
#define STILL_MAGIC {'F', 'T', 'V', 'P'}

struct still_header {
  uint8_t magic[4];
  uint32_t width;
  uint32_t height;
};

int still_picture_write(AVIOContext *input, int width, int height, int out);

#endif
