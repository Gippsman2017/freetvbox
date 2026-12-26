#ifndef FREETVBOX_WEB_SCREEN_PICTURE_H
#define FREETVBOX_WEB_SCREEN_PICTURE_H

#include <stddef.h>
#include <stdint.h>

#define SCREEN_PICTURE_BYTES (200 * 1024)

size_t screen_picture_jpeg(const uint8_t *bmp, size_t bmp_size, uint8_t *jpeg, size_t limit);

#endif
