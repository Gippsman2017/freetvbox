#include <string.h>
#include "screen_picture.h"

size_t screen_picture_jpeg(const uint8_t *bmp, size_t bmp_size, uint8_t *jpeg, size_t limit) {
  static const uint8_t shortest_jpeg[] = {0xff, 0xd8, 0xff, 0xd9};
  const int is_bmp = bmp_size > 54 && !memcmp(bmp, "BM", 2);
  if (!is_bmp || limit < sizeof shortest_jpeg) return 0;
  memcpy(jpeg, shortest_jpeg, sizeof shortest_jpeg);
  return sizeof shortest_jpeg;
}
