#include <stdlib.h>
#include "lodepng/lodepng.h"
#include "png_picture.h"

#define LARGEST_PIXEL_BYTES 8
#define LARGEST_ROW_EXTRA_BYTES 8
#define SPARE_BYTES 1024

unsigned png_picture_decode(const unsigned char *png, size_t size, unsigned side_limit,
  struct png_picture *out) {
  *out = (struct png_picture){0};
  LodePNGState state;
  lodepng_state_init(&state);
  unsigned failed = lodepng_inspect(&out->width, &out->height, &state, png, size);
  if (!failed && (out->width > side_limit || out->height > side_limit)) {
    failed = PNG_PICTURE_TOO_BIG;
  }
  if (!failed) {
    state.decoder.zlibsettings.max_output_size = (size_t)out->height *
      ((size_t)out->width * LARGEST_PIXEL_BYTES + LARGEST_ROW_EXTRA_BYTES) + SPARE_BYTES;
    failed = lodepng_decode(&out->rgba, &out->width, &out->height, &state, png, size);
  }
  lodepng_state_cleanup(&state);
  if (!failed) return 0;
  free(out->rgba);
  *out = (struct png_picture){0};
  return failed;
}
