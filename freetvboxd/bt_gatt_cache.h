#ifndef FREETVBOX_BT_GATT_CACHE_H
#define FREETVBOX_BT_GATT_CACHE_H

#include <stdint.h>
#include "bt_bond.h"

#define BT_GATT_ATTR_BYTES 28
#define BT_GATT_CHUNK_ATTRS 10
#define BT_GATT_CACHE_ATTRS 256

struct bt_gatt_cache {
  uint8_t address[BT_ADDRESS_BYTES];
  uint16_t count;
  int broken;
  uint8_t attrs[BT_GATT_CACHE_ATTRS][BT_GATT_ATTR_BYTES];
};

struct bt_gatt_chunk {
  uint16_t count;
  int more;
  const uint8_t *attrs;
};

void bt_gatt_cache_add(struct bt_gatt_cache *cache, const uint8_t address[BT_ADDRESS_BYTES],
  uint16_t first_index, uint16_t count, const uint8_t *attrs);
int bt_gatt_cache_complete(const struct bt_gatt_cache *cache,
  const uint8_t address[BT_ADDRESS_BYTES]);
struct bt_gatt_chunk bt_gatt_cache_chunk(const struct bt_gatt_cache *cache, uint16_t cursor);
int bt_gatt_cache_write(const char *path, const struct bt_gatt_cache *cache);
int bt_gatt_cache_read(const char *path, struct bt_gatt_cache *cache);

#endif
