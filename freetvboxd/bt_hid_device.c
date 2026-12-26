#include <string.h>
#include "bt_hid_device.h"

static uint16_t ask_to_open(const uint8_t address[BT_ADDRESS_BYTES]);

struct bt_hid_open_status bt_hid_open(const uint8_t address[BT_ADDRESS_BYTES]) {
  const uint16_t first = ask_to_open(address);
  if (first == BSA_OK) return (struct bt_hid_open_status){first, first};
  bt_hid_add_address(address);
  bt_hid_remove(address);
  return (struct bt_hid_open_status){first, ask_to_open(address)};
}

uint16_t bt_hid_add(const struct bt_bond *bond, const struct bsa_hh_peerinfo *peer,
  uint8_t *handle) {
  struct bsa_hh_add_dev request;
  BSA_HhAddDevInit(&request);
  memcpy(request.bd_addr, bond->address, BT_ADDRESS_BYTES);
  request.attr_mask = bond->attr_mask;
  request.sub_class = bond->sub_class;
  if (peer) request.peerinfo = *peer;
  request.dscp_data.length = bond->descriptor_length;
  memcpy(request.dscp_data.data, bond->descriptor, bond->descriptor_length);
  const uint16_t status = BSA_HhAddDev(&request);
  if (handle) *handle = request.handle;
  return status;
}

uint16_t bt_hid_add_address(const uint8_t address[BT_ADDRESS_BYTES]) {
  struct bt_bond bond;
  memset(&bond, 0, sizeof bond);
  memcpy(bond.address, address, BT_ADDRESS_BYTES);
  return bt_hid_add(&bond, NULL, NULL);
}

uint16_t bt_hid_remove(const uint8_t address[BT_ADDRESS_BYTES]) {
  struct bsa_hh_remove_dev request;
  BSA_HhRemoveDevInit(&request);
  memcpy(request.bd_addr, address, BT_ADDRESS_BYTES);
  return BSA_HhRemoveDev(&request);
}

uint16_t bt_hid_remove_key(const uint8_t address[BT_ADDRESS_BYTES]) {
  struct bsa_sec_remove_dev request;
  BSA_SecRemoveDeviceInit(&request);
  memcpy(request.bd_addr, address, BT_ADDRESS_BYTES);
  return BSA_SecRemoveDevice(&request);
}

static uint16_t ask_to_open(const uint8_t address[BT_ADDRESS_BYTES]) {
  struct bsa_hh_open request;
  BSA_HhOpenInit(&request);
  memcpy(request.bd_addr, address, BT_ADDRESS_BYTES);
  request.mode = BSA_HH_REPORT_MODE;
  request.sec_mask = BSA_SEC_AUTHENTICATE | BSA_SEC_ENCRYPT;
  return BSA_HhOpen(&request);
}
