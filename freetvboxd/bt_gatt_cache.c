#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "bt_gatt_cache.h"

#define FORMAT_VERSION 1
#define LINE_BYTES (2 * BT_GATT_ATTR_BYTES + 32)

static int read_line(struct bt_gatt_cache *cache, const char *name, const char *value,
  int *version, unsigned *declared);
static int read_attr(const char *text, uint8_t out[BT_GATT_ATTR_BYTES]);
static int hex_digit(int c);

void bt_gatt_cache_add(struct bt_gatt_cache *cache, const uint8_t address[BT_ADDRESS_BYTES],
  uint16_t first_index, uint16_t count, const uint8_t *attrs) {
  if (first_index == 0) {
    memset(cache, 0, sizeof *cache);
    memcpy(cache->address, address, BT_ADDRESS_BYTES);
  }
  const int in_order = first_index == cache->count &&
    !memcmp(cache->address, address, BT_ADDRESS_BYTES);
  const int fits = count <= BT_GATT_CHUNK_ATTRS &&
    (size_t)cache->count + count <= BT_GATT_CACHE_ATTRS;
  if (!in_order || !fits) {
    cache->broken = 1;
    return;
  }
  memcpy(cache->attrs[cache->count], attrs, (size_t)count * BT_GATT_ATTR_BYTES);
  cache->count = (uint16_t)(cache->count + count);
}

int bt_gatt_cache_complete(const struct bt_gatt_cache *cache,
  const uint8_t address[BT_ADDRESS_BYTES]) {
  return cache->count > 0 && !cache->broken &&
    !memcmp(cache->address, address, BT_ADDRESS_BYTES);
}

struct bt_gatt_chunk bt_gatt_cache_chunk(const struct bt_gatt_cache *cache, uint16_t cursor) {
  if (cursor >= cache->count) return (struct bt_gatt_chunk){0, 0, NULL};
  const uint16_t left = (uint16_t)(cache->count - cursor);
  const uint16_t count = left < BT_GATT_CHUNK_ATTRS ? left : BT_GATT_CHUNK_ATTRS;
  return (struct bt_gatt_chunk){count, left > count, cache->attrs[cursor]};
}

int bt_gatt_cache_write(const char *path, const struct bt_gatt_cache *cache) {
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  char address[18];
  bt_address_format(cache->address, address, sizeof address);
  fprintf(file, "version %d\naddress %s\ncount %u\n", FORMAT_VERSION, address, cache->count);
  for (uint16_t i = 0; i < cache->count; i++) {
    fputs("attr ", file);
    for (int j = 0; j < BT_GATT_ATTR_BYTES; j++) fprintf(file, "%02x", cache->attrs[i][j]);
    fputc('\n', file);
  }
  fflush(file);
  const int synced = fsync(fileno(file)) == 0;
  if (fclose(file) || !synced) return 1;
  return rename(temporary, path) ? 1 : 0;
}

int bt_gatt_cache_read(const char *path, struct bt_gatt_cache *cache) {
  memset(cache, 0, sizeof *cache);
  FILE *file = fopen(path, "r");
  if (!file) return 1;
  char line[LINE_BYTES];
  int version = 0;
  unsigned declared = 0;
  int failed = 0;
  while (!failed && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\r\n")] = 0;
    char *space = strchr(line, ' ');
    if (!space) continue;
    *space = 0;
    failed = read_line(cache, line, space + 1, &version, &declared);
  }
  fclose(file);
  if (failed || version != FORMAT_VERSION || !cache->count || declared != cache->count) {
    memset(cache, 0, sizeof *cache);
    return 1;
  }
  return 0;
}

static int read_line(struct bt_gatt_cache *cache, const char *name, const char *value,
  int *version, unsigned *declared) {
  if (!strcmp(name, "version")) return sscanf(value, "%d", version) != 1;
  if (!strcmp(name, "address")) return bt_address_parse(value, cache->address);
  if (!strcmp(name, "count")) return sscanf(value, "%u", declared) != 1;
  if (strcmp(name, "attr")) return 0;
  if (cache->count >= BT_GATT_CACHE_ATTRS) return 1;
  if (read_attr(value, cache->attrs[cache->count])) return 1;
  cache->count++;
  return 0;
}

static int read_attr(const char *text, uint8_t out[BT_GATT_ATTR_BYTES]) {
  if (strlen(text) != 2 * BT_GATT_ATTR_BYTES) return 1;
  for (int i = 0; i < BT_GATT_ATTR_BYTES; i++) {
    const int high = hex_digit(text[2 * i]);
    const int low = hex_digit(text[2 * i + 1]);
    if (high < 0 || low < 0) return 1;
    out[i] = (uint8_t)(high << 4 | low);
  }
  return 0;
}

static int hex_digit(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
