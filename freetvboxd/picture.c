#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "picture.h"

#define SIDE_LIMIT 8192
#define COVER_TOP_EIGHTHS 3

struct region {
  int x0;
  int x1;
  int y0;
  int y1;
};

static int read_header_number(const unsigned char *data, size_t size, size_t *at, int *out);
static void skip_space(const unsigned char *data, size_t size, size_t *at);
static int allocate(struct picture *out, int width, int height);
static void scale_into(const struct picture *source, int scaled_width, int scaled_height,
  int left, int top, uint32_t *out, int width, int height);
static uint32_t average_of(const struct picture *source, struct region region);
static int is_frame_marker(int marker);
static int scaled_side(int side, int denominator);

int picture_parse_ppm(const unsigned char *data, size_t size, struct picture *out) {
  memset(out, 0, sizeof *out);
  if (size < 2 || data[0] != 'P' || data[1] != '6') return 1;
  size_t at = 2;
  int width, height, maxval;
  if (read_header_number(data, size, &at, &width) || read_header_number(data, size, &at, &height) ||
    read_header_number(data, size, &at, &maxval)) return 1;
  if (maxval != 255 || at >= size || !isspace(data[at])) return 1;
  at++;
  const size_t needed = (size_t)width * (size_t)height * 3;
  if (size - at < needed || allocate(out, width, height)) return 1;
  const unsigned char *rgb = data + at;
  for (size_t i = 0; i < (size_t)width * (size_t)height; i++) {
    out->pixels[i] = 0xffu << 24 | (uint32_t)rgb[i * 3] << 16 | (uint32_t)rgb[i * 3 + 1] << 8 |
      rgb[i * 3 + 2];
  }
  return 0;
}

int picture_from_rgba(const unsigned char *rgba, int width, int height, struct picture *out) {
  if (allocate(out, width, height)) return 1;
  for (size_t i = 0; i < (size_t)width * (size_t)height; i++) {
    const unsigned char *pixel = rgba + i * 4;
    out->pixels[i] = (uint32_t)pixel[3] << 24 | (uint32_t)pixel[0] << 16 |
      (uint32_t)pixel[1] << 8 | pixel[2];
  }
  return 0;
}

void picture_free(struct picture *picture) {
  free(picture->pixels);
  memset(picture, 0, sizeof *picture);
}

void picture_contain(const struct picture *source, uint32_t *out, int width, int height) {
  memset(out, 0, sizeof *out * (size_t)width * (size_t)height);
  const int width_bound = (int64_t)source->width * height > (int64_t)source->height * width;
  int scaled_width = width_bound ? width
    : (int)(((int64_t)source->width * height + source->height / 2) / source->height);
  int scaled_height = width_bound
    ? (int)(((int64_t)source->height * width + source->width / 2) / source->width) : height;
  if (scaled_width < 1) scaled_width = 1;
  if (scaled_height < 1) scaled_height = 1;
  const int left = (width - scaled_width) / 2;
  const int top = (height - scaled_height) / 2;
  scale_into(source, scaled_width, scaled_height, -left, -top, out, width, height);
}

void picture_cover(const struct picture *source, uint32_t *out, int width, int height) {
  const int height_bound = (int64_t)source->width * height > (int64_t)source->height * width;
  const int scaled_width = height_bound
    ? (int)(((int64_t)source->width * height + source->height - 1) / source->height) : width;
  const int scaled_height = height_bound ? height
    : (int)(((int64_t)source->height * width + source->width - 1) / source->width);
  const int left = (scaled_width - width) / 2;
  const int top = (scaled_height - height) * COVER_TOP_EIGHTHS / 8;
  scale_into(source, scaled_width, scaled_height, left, top, out, width, height);
}

int picture_jpeg_size(const unsigned char *data, size_t size, int *width, int *height) {
  if (size < 4 || data[0] != 0xff || data[1] != 0xd8) return 1;
  size_t at = 2;
  while (at + 4 <= size) {
    if (data[at] != 0xff) return 1;
    const int marker = data[at + 1];
    if (marker == 0xff) {
      at++;
      continue;
    }
    const size_t length = (size_t)data[at + 2] << 8 | data[at + 3];
    if (is_frame_marker(marker)) {
      if (at + 9 > size) return 1;
      *height = data[at + 5] << 8 | data[at + 6];
      *width = data[at + 7] << 8 | data[at + 8];
      return *width <= 0 || *height <= 0;
    }
    if (length < 2) return 1;
    at += 2 + length;
  }
  return 1;
}

int picture_jpeg_scale(int width, int height, int wanted_width, int wanted_height) {
  for (int denominator = 8; denominator > 1; denominator /= 2) {
    const int fits = scaled_side(width, denominator) >= wanted_width &&
      scaled_side(height, denominator) >= wanted_height;
    if (fits) return denominator;
  }
  return 1;
}

static int read_header_number(const unsigned char *data, size_t size, size_t *at, int *out) {
  skip_space(data, size, at);
  long value = 0;
  const size_t start = *at;
  while (*at < size && isdigit(data[*at]) && value <= SIDE_LIMIT * 8) {
    value = value * 10 + data[(*at)++] - '0';
  }
  if (*at == start || value <= 0 || value > SIDE_LIMIT) return 1;
  *out = (int)value;
  return 0;
}

static void skip_space(const unsigned char *data, size_t size, size_t *at) {
  while (*at < size) {
    if (data[*at] == '#') {
      while (*at < size && data[*at] != '\n') (*at)++;
      continue;
    }
    if (!isspace(data[*at])) return;
    (*at)++;
  }
}

static int allocate(struct picture *out, int width, int height) {
  memset(out, 0, sizeof *out);
  if (width <= 0 || height <= 0 || width > SIDE_LIMIT || height > SIDE_LIMIT) return 1;
  out->pixels = malloc(sizeof *out->pixels * (size_t)width * (size_t)height);
  if (!out->pixels) return 1;
  out->width = width;
  out->height = height;
  return 0;
}

static void scale_into(const struct picture *source, int scaled_width, int scaled_height,
  int left, int top, uint32_t *out, int width, int height) {
  for (int y = 0; y < height; y++) {
    const int scaled_y = y + top;
    if (scaled_y < 0 || scaled_y >= scaled_height) continue;
    const int y0 = (int)((int64_t)scaled_y * source->height / scaled_height);
    const int y1 = (int)((int64_t)(scaled_y + 1) * source->height / scaled_height);
    for (int x = 0; x < width; x++) {
      const int scaled_x = x + left;
      if (scaled_x < 0 || scaled_x >= scaled_width) continue;
      const struct region region = {
        (int)((int64_t)scaled_x * source->width / scaled_width),
        (int)((int64_t)(scaled_x + 1) * source->width / scaled_width), y0, y1,
      };
      out[(size_t)y * (size_t)width + (size_t)x] = average_of(source, region);
    }
  }
}

static uint32_t average_of(const struct picture *source, struct region region) {
  const int x1 = region.x1 > region.x0 ? region.x1 : region.x0 + 1;
  const int y1 = region.y1 > region.y0 ? region.y1 : region.y0 + 1;
  uint64_t red = 0;
  uint64_t green = 0;
  uint64_t blue = 0;
  uint64_t alpha = 0;
  uint64_t samples = 0;
  for (int y = region.y0; y < y1 && y < source->height; y++) {
    const uint32_t *row = source->pixels + (size_t)y * (size_t)source->width;
    for (int x = region.x0; x < x1 && x < source->width; x++) {
      const uint32_t pixel = row[x];
      const uint32_t weight = pixel >> 24;
      red += (pixel >> 16 & 0xff) * weight;
      green += (pixel >> 8 & 0xff) * weight;
      blue += (pixel & 0xff) * weight;
      alpha += weight;
      samples++;
    }
  }
  if (!alpha || !samples) return 0;
  return (uint32_t)((alpha + samples / 2) / samples << 24 | (red + alpha / 2) / alpha << 16 |
    (green + alpha / 2) / alpha << 8 | (blue + alpha / 2) / alpha);
}

static int is_frame_marker(int marker) {
  return marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc;
}

static int scaled_side(int side, int denominator) {
  return (side + denominator - 1) / denominator;
}
