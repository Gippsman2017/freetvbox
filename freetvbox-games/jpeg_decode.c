#include "jpeg_decode.h"

#include <stdlib.h>

#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#include "stb/stb_image.h"
#pragma GCC diagnostic pop

#define RGB_CHANNELS 3

int jpeg_decode(const uint8_t *bytes, size_t size, uint32_t **pixels, int *width, int *height) {
  int channels = 0;
  unsigned char *rgb = stbi_load_from_memory(bytes, (int)size, width, height, &channels,
    RGB_CHANNELS);
  if (!rgb) return 1;
  const size_t count = (size_t)*width * (size_t)*height;
  *pixels = malloc(count * sizeof **pixels);
  if (*pixels) {
    for (size_t i = 0; i < count; i++) {
      const unsigned char *pixel = rgb + i * RGB_CHANNELS;
      (*pixels)[i] = 0xff000000U | (uint32_t)pixel[0] << 16 | (uint32_t)pixel[1] << 8 | pixel[2];
    }
  }
  stbi_image_free(rgb);
  return !*pixels;
}
