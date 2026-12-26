#ifndef FREETVBOX_BT_CONNECT_SCAN_H
#define FREETVBOX_BT_CONNECT_SCAN_H

#include <stdint.h>

#define BT_CONNECT_SCAN_UNSET 0xffff
#define BT_CONNECT_SCAN_INTERVAL_ADDRESS 0x3403f2
#define BT_CONNECT_SCAN_WINDOW_ADDRESS 0x3403f4

enum bt_connect_scan_status {
  BT_CONNECT_SCAN_SET,
  BT_CONNECT_SCAN_NO_MEMORY,
  BT_CONNECT_SCAN_UNKNOWN_SERVER,
  BT_CONNECT_SCAN_NOT_DEFAULT,
  BT_CONNECT_SCAN_WRITE_FAILED,
};

struct bt_connect_scan {
  uint16_t interval;
  uint16_t window;
};

enum bt_connect_scan_status bt_connect_scan_set(const char *memory_path,
  struct bt_connect_scan wanted, struct bt_connect_scan *now);
enum bt_connect_scan_status bt_connect_scan_read(const char *memory_path,
  struct bt_connect_scan *now);
const char *bt_connect_scan_status_name(enum bt_connect_scan_status status);

#endif
