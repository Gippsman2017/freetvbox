#ifndef FREETVBOX_BT_HID_DEVICE_H
#define FREETVBOX_BT_HID_DEVICE_H

#include <stdint.h>
#include "bt_bond.h"
#include "bt_bsa.h"

struct bt_hid_open_status {
  uint16_t first;
  uint16_t last;
};

struct bt_hid_open_status bt_hid_open(const uint8_t address[BT_ADDRESS_BYTES]);
uint16_t bt_hid_add(const struct bt_bond *bond, const struct bsa_hh_peerinfo *peer,
  uint8_t *handle);
uint16_t bt_hid_add_address(const uint8_t address[BT_ADDRESS_BYTES]);
uint16_t bt_hid_remove_key(const uint8_t address[BT_ADDRESS_BYTES]);
uint16_t bt_hid_remove(const uint8_t address[BT_ADDRESS_BYTES]);

#endif
