#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "lodepng/lodepng.h"
#include "guide_icons.h"

#define ICON_DIRECTORY "/tmp/sda1/freetvbox/icons"
#define ICON_LIST_FILE ICON_DIRECTORY "/channels.txt"
#define ICON_SLOTS 64
#define DESIGN_ICON_WIDTH 64
#define DESIGN_ICON_HEIGHT 36
#define ICON_WIDTH ((unsigned)ui_px(DESIGN_ICON_WIDTH))
#define ICON_HEIGHT ((unsigned)ui_px(DESIGN_ICON_HEIGHT))
#define ICON_BYTES ((size_t)ICON_WIDTH * ICON_HEIGHT * 4)
#define ICON_PIXELS_MAX UI_SHARP_PIXELS(DESIGN_ICON_WIDTH, DESIGN_ICON_HEIGHT)
#define ICON_CACHE_EXTENSION (ui_sharp() ? "argb1080" : "argb")
#define PNG_LIMIT (256 * 1024)
#define PNG_SIDE_LIMIT 512
#define PATH_TEXT 256

struct icon_want {
  int number;
  char uuid[40];
  char url[UI_LONG_TEXT];
};

static pthread_mutex_t icons_lock = PTHREAD_MUTEX_INITIALIZER;
static struct icon_want wanted[ICON_SLOTS];
static int wanted_count;
static unsigned wanted_generation;
static struct icon_want applying[ICON_SLOTS];
static int applying_count;
static unsigned applied_generation;
static int next_want;
static uint32_t pixels[ICON_SLOTS][ICON_PIXELS_MAX];
static struct ui_channel_icon icons[ICON_SLOTS];
static int icon_count;

static int download(const struct icon_want *want);
static void save_list(const struct icon_want *wants, int count);
static void publish_wants(const struct icon_want *wants, int count, int downloaded);
static int load_icon(const struct icon_want *want, uint32_t *out);
static int decode_png(const char *path, uint32_t *out);
static void scale_into(const unsigned char *rgba, unsigned width, unsigned height, uint32_t *out);
static uint32_t average_pixel(const unsigned char *rgba, unsigned width, unsigned x0, unsigned x1,
  unsigned y0, unsigned y1);
static unsigned char *read_file(const char *path, size_t limit, size_t *size);
static int write_file(const char *path, const void *data, size_t size);
static int file_exists(const char *path);
static void icon_path(const char *uuid, const char *extension, char *out, size_t size);
static uint32_t big_endian(const unsigned char *at);

void guide_icons_update(const struct tvh_guide_channel *channels, int count) {
  static struct icon_want wants[ICON_SLOTS];
  int want_count = 0;
  int downloaded = 0;
  mkdir(ICON_DIRECTORY, 0755);
  for (int i = 0; i < count && want_count < ICON_SLOTS; i++) {
    const char *url = channels[i].icon;
    if (!url[0] || !strncmp(url, "http", 4)) continue;
    struct icon_want *want = &wants[want_count++];
    want->number = channels[i].number;
    snprintf(want->uuid, sizeof want->uuid, "%s", channels[i].uuid);
    snprintf(want->url, sizeof want->url, "%s", url);
    downloaded |= download(want);
  }
  save_list(wants, want_count);
  publish_wants(wants, want_count, downloaded);
}

void guide_icons_load_list(void) {
  static struct icon_want wants[ICON_SLOTS];
  FILE *file = fopen(ICON_LIST_FILE, "r");
  if (!file) return;
  int count = 0;
  while (count < ICON_SLOTS) {
    struct icon_want *want = &wants[count];
    if (fscanf(file, "%d %39s %127s\n", &want->number, want->uuid, want->url) != 3) break;
    count++;
  }
  fclose(file);
  publish_wants(wants, count, 0);
}

void guide_icons_apply(void) {
  pthread_mutex_lock(&icons_lock);
  if (wanted_generation != applied_generation) {
    memcpy(applying, wanted, sizeof wanted[0] * (size_t)wanted_count);
    applying_count = wanted_count;
    applied_generation = wanted_generation;
    next_want = 0;
    icon_count = 0;
  }
  pthread_mutex_unlock(&icons_lock);
  if (next_want >= applying_count) return;
  const struct icon_want *want = &applying[next_want++];
  if (load_icon(want, pixels[icon_count])) return;
  struct ui_channel_icon *icon = &icons[icon_count++];
  icon->number = want->number;
  icon->width = (int)ICON_WIDTH;
  icon->height = (int)ICON_HEIGHT;
  icon->pixels = pixels[icon_count - 1];
  ui_set_channel_icons(icons, icon_count);
}

static int download(const struct icon_want *want) {
  char argb[PATH_TEXT];
  char png[PATH_TEXT];
  icon_path(want->uuid, ICON_CACHE_EXTENSION, argb, sizeof argb);
  icon_path(want->uuid, "png", png, sizeof png);
  if (file_exists(argb) || file_exists(png)) return 0;
  char path[UI_LONG_TEXT + 2];
  snprintf(path, sizeof path, "%s%s", want->url[0] == '/' ? "" : "/", want->url);
  size_t size = 0;
  unsigned char *body = (unsigned char *)tvh_get_bytes(path, &size);
  const int is_png = body && size > 24 && size <= PNG_LIMIT && !memcmp(body + 1, "PNG", 3);
  const int saved = is_png && !write_file(png, body, size);
  if (is_png && !saved) printf("FREETVBOXD ICON SAVE FAILED %s\n", png);
  free(body);
  return saved;
}

static void save_list(const struct icon_want *wants, int count) {
  char text[ICON_SLOTS * (UI_LONG_TEXT + 64)];
  size_t used = 0;
  for (int i = 0; i < count; i++) {
    used += (size_t)snprintf(text + used, sizeof text - used, "%d %s %s\n", wants[i].number,
      wants[i].uuid, wants[i].url);
  }
  write_file(ICON_LIST_FILE, text, used);
}

static void publish_wants(const struct icon_want *wants, int count, int downloaded) {
  pthread_mutex_lock(&icons_lock);
  const int changed = downloaded || count != wanted_count ||
    memcmp(wanted, wants, sizeof wants[0] * (size_t)count) != 0;
  if (changed) {
    memcpy(wanted, wants, sizeof wants[0] * (size_t)count);
    wanted_count = count;
    wanted_generation++;
  }
  pthread_mutex_unlock(&icons_lock);
}

static int load_icon(const struct icon_want *want, uint32_t *out) {
  char argb[PATH_TEXT];
  char png[PATH_TEXT];
  icon_path(want->uuid, ICON_CACHE_EXTENSION, argb, sizeof argb);
  icon_path(want->uuid, "png", png, sizeof png);
  size_t size = 0;
  unsigned char *cached = read_file(argb, ICON_BYTES, &size);
  if (cached && size == ICON_BYTES) {
    memcpy(out, cached, size);
    free(cached);
    return 0;
  }
  free(cached);
  if (decode_png(png, out)) return 1;
  write_file(argb, out, ICON_BYTES);
  unlink(png);
  return 0;
}

static int decode_png(const char *path, uint32_t *out) {
  size_t size = 0;
  unsigned char *data = read_file(path, PNG_LIMIT, &size);
  if (!data) return 1;
  const unsigned width = size > 24 ? big_endian(data + 16) : 0;
  const unsigned height = size > 24 ? big_endian(data + 20) : 0;
  const int sane = width && height && width <= PNG_SIDE_LIMIT && height <= PNG_SIDE_LIMIT;
  unsigned char *rgba = NULL;
  unsigned decoded_width = 0;
  unsigned decoded_height = 0;
  const unsigned failed = sane
    ? lodepng_decode32(&rgba, &decoded_width, &decoded_height, data, size) : 1;
  free(data);
  if (failed || !rgba) {
    free(rgba);
    unlink(path);
    return 1;
  }
  scale_into(rgba, decoded_width, decoded_height, out);
  free(rgba);
  return 0;
}

static void scale_into(const unsigned char *rgba, unsigned width, unsigned height, uint32_t *out) {
  memset(out, 0, ICON_BYTES);
  const int width_bound = width * ICON_HEIGHT > height * ICON_WIDTH;
  unsigned target_width = width_bound ? ICON_WIDTH : (width * ICON_HEIGHT + height / 2) / height;
  unsigned target_height = width_bound ? (height * ICON_WIDTH + width / 2) / width : ICON_HEIGHT;
  if (target_width > width) target_width = width;
  if (target_height > height) target_height = height;
  if (!target_width) target_width = 1;
  if (!target_height) target_height = 1;
  const unsigned left = (ICON_WIDTH - target_width) / 2;
  const unsigned top = (ICON_HEIGHT - target_height) / 2;
  for (unsigned y = 0; y < target_height; y++) {
    const unsigned y0 = y * height / target_height;
    const unsigned y1 = (y + 1) * height / target_height;
    for (unsigned x = 0; x < target_width; x++) {
      const unsigned x0 = x * width / target_width;
      const unsigned x1 = (x + 1) * width / target_width;
      out[(top + y) * ICON_WIDTH + left + x] = average_pixel(rgba, width, x0, x1, y0, y1);
    }
  }
}

static uint32_t average_pixel(const unsigned char *rgba, unsigned width, unsigned x0, unsigned x1,
  unsigned y0, unsigned y1) {
  uint64_t red = 0;
  uint64_t green = 0;
  uint64_t blue = 0;
  uint64_t alpha = 0;
  uint64_t samples = 0;
  for (unsigned y = y0; y < (y1 > y0 ? y1 : y0 + 1); y++) {
    for (unsigned x = x0; x < (x1 > x0 ? x1 : x0 + 1); x++) {
      const unsigned char *pixel = rgba + ((size_t)y * width + x) * 4;
      red += pixel[0] * pixel[3];
      green += pixel[1] * pixel[3];
      blue += pixel[2] * pixel[3];
      alpha += pixel[3];
      samples++;
    }
  }
  if (!alpha) return 0;
  return (uint32_t)(alpha / samples << 24 | red / alpha << 16 | green / alpha << 8 | blue / alpha);
}

static unsigned char *read_file(const char *path, size_t limit, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  unsigned char *data = malloc(limit + 1);
  *size = data ? fread(data, 1, limit + 1, file) : 0;
  fclose(file);
  if (data && *size <= limit) return data;
  free(data);
  return NULL;
}

static int write_file(const char *path, const void *data, size_t size) {
  char temporary[PATH_TEXT + 8];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "wb");
  if (!file) return 1;
  const int written = fwrite(data, 1, size, file) == size;
  const int synced = fflush(file) == 0 && fsync(fileno(file)) == 0;
  if (fclose(file) || !written || !synced) {
    unlink(temporary);
    return 1;
  }
  return rename(temporary, path) != 0;
}

static int file_exists(const char *path) {
  return access(path, F_OK) == 0;
}

static void icon_path(const char *uuid, const char *extension, char *out, size_t size) {
  snprintf(out, size, "%s/%s.%s", ICON_DIRECTORY, uuid, extension);
}

static uint32_t big_endian(const unsigned char *at) {
  return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3];
}
