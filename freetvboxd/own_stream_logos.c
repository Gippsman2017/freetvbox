#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "durable_file.h"
#include "lodepng/lodepng.h"
#include "own_stream_engine.h"
#include "own_stream_logos.h"

#define LOGO_WIDTH_LIMIT 256
#define LOGO_HEIGHT_LIMIT 144
#define LOGO_BYTES_LIMIT (120 * 1024)
#define LOGOS_SHOWN 32
#define PATH_SIZE 256
#define UPLOAD_NAME "/tmp/freetvbox-logo-XXXXXX"

struct shown_logo {
  char id[UI_CHANNEL_UUID_SIZE];
  int64_t version;
  uint32_t *pixels;
};

static char logos_directory[PATH_SIZE / 2];
static struct shown_logo shown[LOGOS_SHOWN];
static struct ui_channel_logo listed[LOGOS_SHOWN];

static int logo_path(const char *id, char *out, size_t size);
static int decode_base64(const char *text, unsigned char *out, size_t limit, size_t *used);
static int sextet_of(char letter);
static int unlinked_file(const unsigned char *bytes, size_t size);
static int write_logo(const char *path, const struct picture *picture);
static int read_logo(const char *id, struct picture *out);
static struct shown_logo *slot_of(const char *id, int64_t version);
static int load_slot(struct shown_logo *slot);
static void drop_unlisted(const struct ui_channel *channels, int count);

void own_stream_logos_use(const char *directory) {
  snprintf(logos_directory, sizeof logos_directory, "%s", directory);
  mkdir(logos_directory, 0755);
}

int own_stream_logo_save(const char *id, const char *base64) {
  char path[PATH_SIZE];
  if (logo_path(id, path, sizeof path)) return -1;
  unsigned char *bytes = malloc(LOGO_BYTES_LIMIT);
  size_t used = 0;
  const int undecoded = !bytes || decode_base64(base64, bytes, LOGO_BYTES_LIMIT, &used);
  const int file = undecoded ? -1 : unlinked_file(bytes, used);
  free(bytes);
  if (file < 0) return -1;
  struct picture picture;
  const int unread = own_stream_engine_picture(file, LOGO_WIDTH_LIMIT, LOGO_HEIGHT_LIMIT, &picture);
  close(file);
  if (unread) return -1;
  const int failed = write_logo(path, &picture);
  picture_free(&picture);
  return failed;
}

void own_stream_logo_remove(const char *id) {
  char path[PATH_SIZE];
  if (!logo_path(id, path, sizeof path)) unlink(path);
}

unsigned char *own_stream_logo_png(const char *id, size_t *size) {
  struct picture picture;
  if (read_logo(id, &picture)) return NULL;
  const size_t pixels = (size_t)picture.width * (size_t)picture.height;
  unsigned char *rgba = malloc(pixels * 4);
  for (size_t i = 0; rgba && i < pixels; i++) {
    const uint32_t pixel = picture.pixels[i];
    rgba[i * 4] = (unsigned char)(pixel >> 16);
    rgba[i * 4 + 1] = (unsigned char)(pixel >> 8);
    rgba[i * 4 + 2] = (unsigned char)pixel;
    rgba[i * 4 + 3] = (unsigned char)(pixel >> 24);
  }
  unsigned char *png = NULL;
  const int failed = !rgba || lodepng_encode32(&png, size, rgba, (unsigned)picture.width,
    (unsigned)picture.height);
  free(rgba);
  picture_free(&picture);
  if (!failed) return png;
  free(png);
  return NULL;
}

void own_stream_logos_show(const struct ui_channel *channels, int count) {
  drop_unlisted(channels, count);
  int total = 0;
  for (int i = 0; i < count && total < LOGOS_SHOWN; i++) {
    struct own_stream stream;
    if (!own_stream_is_id(channels[i].uuid) || !own_streams_find(channels[i].uuid, &stream) ||
      !stream.logo) continue;
    const struct shown_logo *slot = slot_of(stream.id, stream.logo);
    if (!slot) continue;
    const uint32_t *row = slot->pixels + ui_px(UI_LOGO_GUIDE_WIDTH) * ui_px(UI_LOGO_GUIDE_HEIGHT);
    listed[total++] = (struct ui_channel_logo){channels[i].number, slot->pixels, row,
      row + ui_px(UI_LOGO_ROW_WIDTH) * ui_px(UI_LOGO_ROW_HEIGHT)};
  }
  ui_set_stream_logos(listed, total);
}

static int logo_path(const char *id, char *out, size_t size) {
  if (!own_stream_id_good(id)) return -1;
  snprintf(out, size, "%s/%s", logos_directory, id);
  return 0;
}

static int decode_base64(const char *text, unsigned char *out, size_t limit, size_t *used) {
  uint32_t bits = 0;
  int held = 0;
  *used = 0;
  for (; *text && *text != '='; text++) {
    const int value = sextet_of(*text);
    if (value < 0) return -1;
    bits = bits << 6 | (uint32_t)value;
    held += 6;
    if (held < 8) continue;
    held -= 8;
    if (*used == limit) return -1;
    out[(*used)++] = (unsigned char)(bits >> held);
  }
  return !*used || text[strspn(text, "=")] ? -1 : 0;
}

static int sextet_of(char letter) {
  if (letter >= 'A' && letter <= 'Z') return letter - 'A';
  if (letter >= 'a' && letter <= 'z') return letter - 'a' + 26;
  if (letter >= '0' && letter <= '9') return letter - '0' + 52;
  return letter == '+' ? 62 : letter == '/' ? 63 : -1;
}

static int unlinked_file(const unsigned char *bytes, size_t size) {
  char name[] = UPLOAD_NAME;
  const int file = mkstemp(name);
  if (file < 0) return -1;
  unlink(name);
  fcntl(file, F_SETFD, FD_CLOEXEC);
  if (write(file, bytes, size) == (ssize_t)size && !lseek(file, 0, SEEK_SET)) return file;
  close(file);
  return -1;
}

static int write_logo(const char *path, const struct picture *picture) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return -1;
  const uint32_t sides[2] = {(uint32_t)picture->width, (uint32_t)picture->height};
  fwrite(sides, sizeof sides, 1, file);
  fwrite(picture->pixels, sizeof *picture->pixels,
    (size_t)picture->width * (size_t)picture->height, file);
  return durable_file_commit(file, temporary, path);
}

static int read_logo(const char *id, struct picture *out) {
  memset(out, 0, sizeof *out);
  char path[PATH_SIZE];
  FILE *file = logo_path(id, path, sizeof path) ? NULL : fopen(path, "rb");
  if (!file) return -1;
  uint32_t sides[2] = {0};
  const int sized = fread(sides, sizeof sides, 1, file) == 1 && sides[0] && sides[1] &&
    sides[0] <= LOGO_WIDTH_LIMIT && sides[1] <= LOGO_HEIGHT_LIMIT;
  const size_t pixels = sized ? (size_t)sides[0] * sides[1] : 0;
  uint32_t *data = pixels ? malloc(pixels * sizeof *data) : NULL;
  const int whole = data && fread(data, sizeof *data, pixels, file) == pixels;
  fclose(file);
  if (!whole) {
    free(data);
    return -1;
  }
  *out = (struct picture){(int)sides[0], (int)sides[1], data};
  return 0;
}

static struct shown_logo *slot_of(const char *id, int64_t version) {
  struct shown_logo *free_slot = NULL;
  for (int i = 0; i < LOGOS_SHOWN; i++) {
    if (!strcmp(shown[i].id, id)) {
      free_slot = &shown[i];
      break;
    }
    if (!shown[i].id[0] && !free_slot) free_slot = &shown[i];
  }
  if (!free_slot) return NULL;
  if (free_slot->pixels && free_slot->version == version) return free_slot;
  snprintf(free_slot->id, sizeof free_slot->id, "%s", id);
  free_slot->version = version;
  return load_slot(free_slot) ? NULL : free_slot;
}

static int load_slot(struct shown_logo *slot) {
  static const int sides[][2] = {{UI_LOGO_GUIDE_WIDTH, UI_LOGO_GUIDE_HEIGHT},
    {UI_LOGO_ROW_WIDTH, UI_LOGO_ROW_HEIGHT}, {UI_LOGO_SHEET_WIDTH, UI_LOGO_SHEET_HEIGHT}};
  size_t pixels = 0;
  for (int i = 0; i < 3; i++) pixels += (size_t)ui_px(sides[i][0]) * (size_t)ui_px(sides[i][1]);
  struct picture picture;
  if (read_logo(slot->id, &picture)) return -1;
  if (!slot->pixels) slot->pixels = malloc(pixels * sizeof *slot->pixels);
  uint32_t *at = slot->pixels;
  for (int i = 0; at && i < 3; i++) {
    picture_contain(&picture, at, ui_px(sides[i][0]), ui_px(sides[i][1]));
    at += ui_px(sides[i][0]) * ui_px(sides[i][1]);
  }
  picture_free(&picture);
  return slot->pixels ? 0 : -1;
}

static void drop_unlisted(const struct ui_channel *channels, int count) {
  for (int i = 0; i < LOGOS_SHOWN; i++) {
    int found = !shown[i].id[0];
    for (int at = 0; !found && at < count; at++) found = !strcmp(channels[at].uuid, shown[i].id);
    if (found) continue;
    free(shown[i].pixels);
    memset(&shown[i], 0, sizeof shown[i]);
  }
}
