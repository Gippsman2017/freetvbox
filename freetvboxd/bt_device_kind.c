#include <string.h>
#include "bt_device_kind.h"

#define EIR_FLAGS 0x01
#define EIR_UUID16_SOME 0x02
#define EIR_UUID16_ALL 0x03
#define EIR_SHORT_NAME 0x08
#define EIR_FULL_NAME 0x09
#define EIR_APPEARANCE 0x19
#define HID_SERVICE_UUID 0x1812
#define APPEARANCE_REMOTE_CATEGORY 0x06
#define APPEARANCE_HID_CATEGORY 0x0f
#define CLASS_MAJOR_MASK 0x1f
#define CLASS_MAJOR_PERIPHERAL 0x05
#define CLASS_MINOR_TYPE_MASK 0x3c
#define CLASS_MINOR_JOYSTICK 0x04
#define CLASS_MINOR_GAMEPAD 0x08

static void read_uuids(const uint8_t *value, int length, struct bt_eir_info *out);
static void read_appearance(const uint8_t *value, struct bt_eir_info *out);
static void read_name(const uint8_t *value, int length, struct bt_eir_info *out);

void bt_eir_read(const uint8_t *eir, size_t size, struct bt_eir_info *out) {
  memset(out, 0, sizeof *out);
  for (size_t offset = 0; offset < size && eir[offset];) {
    const int length = eir[offset];
    if (offset + (size_t)length >= size) break;
    const int type = eir[offset + 1];
    const uint8_t *value = eir + offset + 2;
    const int value_length = length - 1;
    if (type == EIR_FLAGS && value_length >= 1) out->flags = value[0];
    if (type == EIR_UUID16_SOME || type == EIR_UUID16_ALL) read_uuids(value, value_length, out);
    if (type == EIR_APPEARANCE && value_length >= 2) read_appearance(value, out);
    if (type == EIR_SHORT_NAME || type == EIR_FULL_NAME) read_name(value, value_length, out);
    offset += (size_t)length + 1;
  }
}

int bt_appearance_is_game_controller(uint16_t appearance) {
  return appearance == BT_APPEARANCE_JOYSTICK || appearance == BT_APPEARANCE_GAMEPAD;
}

int bt_class_is_game_controller(const uint8_t class_of_device[BT_CLASS_BYTES]) {
  const int peripheral = (class_of_device[1] & CLASS_MAJOR_MASK) == CLASS_MAJOR_PERIPHERAL;
  const int minor = class_of_device[2] & CLASS_MINOR_TYPE_MASK;
  return peripheral && (minor == CLASS_MINOR_JOYSTICK || minor == CLASS_MINOR_GAMEPAD);
}

int bt_remote_candidate(const struct bt_eir_info *eir,
  const uint8_t class_of_device[BT_CLASS_BYTES], int device_type) {
  const int discoverable = eir->flags & (BT_EIR_FLAG_LIMITED | BT_EIR_FLAG_GENERAL);
  const int controller = (eir->has_appearance && bt_appearance_is_game_controller(eir->appearance))
    || bt_class_is_game_controller(class_of_device);
  return eir->hid && discoverable && device_type == BT_DEVICE_TYPE_BLE && !controller;
}

int bt_link_is_remote(const uint8_t address[BT_ADDRESS_BYTES], const struct bt_remote_link *remote) {
  const int bonded = remote->paired &&
    !memcmp(address, remote->bond_address, BT_ADDRESS_BYTES);
  const int pending = remote->pairing &&
    !memcmp(address, remote->pending_address, BT_ADDRESS_BYTES);
  return bonded || pending;
}

static void read_uuids(const uint8_t *value, int length, struct bt_eir_info *out) {
  for (int i = 0; i + 1 < length; i += 2) {
    if ((value[i] | value[i + 1] << 8) == HID_SERVICE_UUID) out->hid = 1;
  }
}

static void read_appearance(const uint8_t *value, struct bt_eir_info *out) {
  out->has_appearance = 1;
  out->appearance = (uint16_t)(value[0] | value[1] << 8);
  const int category = out->appearance >> 6;
  if (category == APPEARANCE_REMOTE_CATEGORY || category == APPEARANCE_HID_CATEGORY) out->hid = 1;
}

static void read_name(const uint8_t *value, int length, struct bt_eir_info *out) {
  if (out->name[0] || length <= 0) return;
  const int copied = length < BT_NAME_BYTES - 1 ? length : BT_NAME_BYTES - 1;
  memcpy(out->name, value, (size_t)copied);
  out->name[copied] = 0;
}
