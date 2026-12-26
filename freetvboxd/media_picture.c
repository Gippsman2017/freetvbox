#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "media_helper.h"
#include "media_picture.h"

#define MAGIC "FTVP"
#define BITMAP_HEADER_BYTES 54
#define PIXEL_BYTES 4

struct answer_header {
  char magic[4];
  uint32_t width;
  uint32_t height;
};

static void put(unsigned char *at, uint32_t value);

enum media_answer media_picture_read(const char *place, const char *path, int width, int height,
  struct picture *out) {
  memset(out, 0, sizeof *out);
  if (width < 1 || height < 1 || width > MEDIA_PICTURE_WIDTH_LIMIT ||
    height > MEDIA_PICTURE_HEIGHT_LIMIT) return MEDIA_NOT_FOUND;
  const struct media_place_sources sources = media_places_of_box();
  struct media_source source;
  const enum media_answer answer = media_place_open(&sources, place, path, &source);
  if (answer != MEDIA_OK) return answer;
  const size_t room = sizeof(struct answer_header) + (size_t)width * (size_t)height * PIXEL_BYTES;
  unsigned char *bytes = malloc(room);
  size_t used = 0;
  const struct media_helper_input input = {source.file,
    source.address[0] ? source.address : NULL, source.host, 0, NULL};
  const int failed = !bytes || media_helper_picture(&input, width, height, bytes, room, &used);
  media_source_close(&source);
  struct answer_header header = {0};
  if (!failed && used >= sizeof header) memcpy(&header, bytes, sizeof header);
  const int whole = !memcmp(header.magic, MAGIC, sizeof header.magic) && header.width &&
    header.height && header.width <= (uint32_t)width && header.height <= (uint32_t)height &&
    used == sizeof header + (size_t)header.width * header.height * PIXEL_BYTES;
  if (!whole) {
    free(bytes);
    return media_place_present(&sources, place) ? MEDIA_UNREADABLE : MEDIA_GONE;
  }
  memmove(bytes, bytes + sizeof header, used - sizeof header);
  *out = (struct picture){(int)header.width, (int)header.height, (uint32_t *)(void *)bytes};
  return MEDIA_OK;
}

unsigned char *media_picture_bitmap(const struct picture *picture, size_t *size) {
  const size_t pixels = (size_t)picture->width * (size_t)picture->height * PIXEL_BYTES;
  unsigned char *file = calloc(1, BITMAP_HEADER_BYTES + pixels);
  if (!file) return NULL;
  *size = BITMAP_HEADER_BYTES + pixels;
  memcpy(file, "BM", 2);
  put(file + 2, (uint32_t)*size);
  put(file + 10, BITMAP_HEADER_BYTES);
  put(file + 14, 40);
  put(file + 18, (uint32_t)picture->width);
  put(file + 22, (uint32_t)-picture->height);
  file[26] = 1;
  file[28] = 32;
  put(file + 34, (uint32_t)pixels);
  memcpy(file + BITMAP_HEADER_BYTES, picture->pixels, pixels);
  return file;
}

static void put(unsigned char *at, uint32_t value) {
  for (int i = 0; i < 4; i++) at[i] = (unsigned char)(value >> 8 * i);
}
