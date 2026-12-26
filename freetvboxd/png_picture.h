#ifndef FREETVBOX_PNG_PICTURE_H
#define FREETVBOX_PNG_PICTURE_H

#include <stddef.h>

#define PNG_PICTURE_TOO_BIG 1000

struct png_picture {
  unsigned char *rgba;
  unsigned width;
  unsigned height;
};

unsigned png_picture_decode(const unsigned char *png, size_t size, unsigned side_limit,
  struct png_picture *out);

#endif
