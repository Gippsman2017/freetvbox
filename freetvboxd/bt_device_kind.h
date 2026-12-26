#ifndef FREETVBOX_BT_DEVICE_KIND_H
#define FREETVBOX_BT_DEVICE_KIND_H

#include <stddef.h>
#include <stdint.h>
#include "bt_bond.h"

#define BT_EIR_FLAG_LIMITED 0x01
#define BT_EIR_FLAG_GENERAL 0x02
#define BT_APPEARANCE_JOYSTICK 0x03c3
#define BT_APPEARANCE_GAMEPAD 0x03c4
#define BT_CLASS_BYTES 3

struct bt_eir_info {
  int flags;
  int hid;
  int has_appearance;
  uint16_t appearance;
  char name[BT_NAME_BYTES];
};

struct bt_remote_link {
  int paired;
  const uint8_t *bond_address;
  int pairing;
  const uint8_t *pending_address;
};

void bt_eir_read(const uint8_t *eir, size_t size, struct bt_eir_info *out);
int bt_appearance_is_game_controller(uint16_t appearance);
int bt_class_is_game_controller(const uint8_t class_of_device[BT_CLASS_BYTES]);
int bt_remote_candidate(const struct bt_eir_info *eir,
  const uint8_t class_of_device[BT_CLASS_BYTES], int device_type);
int bt_link_is_remote(const uint8_t address[BT_ADDRESS_BYTES], const struct bt_remote_link *remote);

#endif
