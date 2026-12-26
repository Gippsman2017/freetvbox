#ifndef FREETVBOX_PICTURE_H
#define FREETVBOX_PICTURE_H

#include <stddef.h>
#include <stdint.h>

struct picture {
  int width;
  int height;
  uint32_t *pixels;
};

int picture_parse_ppm(const unsigned char *data, size_t size, struct picture *out);
int picture_from_rgba(const unsigned char *rgba, int width, int height, struct picture *out);
void picture_free(struct picture *picture);
void picture_contain(const struct picture *source, uint32_t *out, int width, int height);
void picture_cover(const struct picture *source, uint32_t *out, int width, int height);
int picture_jpeg_size(const unsigned char *data, size_t size, int *width, int *height);
int picture_jpeg_scale(int width, int height, int wanted_width, int wanted_height);

#endif
