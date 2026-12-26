#ifndef FREETVBOX_JPEG_DECODE_H
#define FREETVBOX_JPEG_DECODE_H

#include <stddef.h>
#include <stdint.h>

int jpeg_decode(const uint8_t *bytes, size_t size, uint32_t **pixels, int *width, int *height);

#endif
