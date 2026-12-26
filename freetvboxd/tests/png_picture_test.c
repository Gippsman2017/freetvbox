#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lodepng/lodepng.h"
#include "png_picture.h"

#define UNPACKED_TOO_FAR 109
#define HIDDEN_BYTES (32u * 1024 * 1024)

static int failures;

static unsigned char *png_with_hidden_data(size_t *size);
static void expect(int condition, const char *what);

int main(void) {
  unsigned char pixels[6 * 5 * 4];
  for (size_t i = 0; i < sizeof pixels; i++) pixels[i] = (unsigned char)(i * 37);
  unsigned char *png = NULL;
  size_t size = 0;
  expect(!lodepng_encode32(&png, &size, pixels, 6, 5), "a small picture is made");
  struct png_picture picture;
  expect(!png_picture_decode(png, size, 512, &picture), "a good picture is read");
  expect(picture.width == 6 && picture.height == 5 && picture.rgba &&
    !memcmp(picture.rgba, pixels, sizeof pixels), "with the same pixels");
  free(picture.rgba);
  expect(png_picture_decode(png, size, 5, &picture) == PNG_PICTURE_TOO_BIG && !picture.rgba,
    "a picture over the limit is refused");
  expect(png_picture_decode(png, size / 2, 512, &picture) && !picture.rgba, "half a file is refused");
  expect(png_picture_decode(png, 0, 512, &picture) && !picture.rgba, "an empty file is refused");
  free(png);
  unsigned char *hostile = png_with_hidden_data(&size);
  expect(png_picture_decode(hostile, size, 512, &picture) == UNPACKED_TOO_FAR && !picture.rgba,
    "a tiny picture that unpacks to 32 MB stops early");
  free(hostile);
  if (failures) return 1;
  printf("png picture: all passed\n");
  return 0;
}

static unsigned char *png_with_hidden_data(size_t *size) {
  static const unsigned char signature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  static const unsigned char header[13] = {0, 0, 0, 1, 0, 0, 0, 1, 8, 6, 0, 0, 0};
  unsigned char *zeros = calloc(1, HIDDEN_BYTES);
  unsigned char *packed = NULL;
  size_t packed_size = 0;
  lodepng_zlib_compress(&packed, &packed_size, zeros, HIDDEN_BYTES, &lodepng_default_compress_settings);
  free(zeros);
  unsigned char *png = malloc(sizeof signature);
  memcpy(png, signature, sizeof signature);
  *size = sizeof signature;
  lodepng_chunk_create(&png, size, sizeof header, "IHDR", header);
  lodepng_chunk_create(&png, size, packed_size, "IDAT", packed);
  lodepng_chunk_create(&png, size, 0, "IEND", NULL);
  free(packed);
  return png;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
