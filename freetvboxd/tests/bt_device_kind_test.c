#include <stdio.h>
#include <string.h>
#include "bt_device_kind.h"

static int failures;

static void test_remote_search_skips_controllers(void);
static void test_remote_search_keeps_the_remote(void);
static void test_classic_controller_class(void);
static void test_link_belongs_to_remote(void);
static void expect(int condition, const char *test, const char *what);

static const uint8_t no_class[BT_CLASS_BYTES] = {0, 0, 0};

int main(void) {
  test_remote_search_skips_controllers();
  test_remote_search_keeps_the_remote();
  test_classic_controller_class();
  test_link_belongs_to_remote();
  if (failures) {
    printf("bt_device_kind_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("bt_device_kind_test: all passed\n");
  return 0;
}

static void test_remote_search_skips_controllers(void) {
  const char *test = "remote search skips controllers";
  const uint8_t gamepad[] = {
    0x02, 0x01, 0x06, 0x03, 0x03, 0x12, 0x18, 0x03, 0x19, 0xc4, 0x03,
    0x05, 0x09, 'X', 'b', 'o', 'x',
  };
  struct bt_eir_info eir;
  bt_eir_read(gamepad, sizeof gamepad, &eir);
  expect(eir.hid && eir.has_appearance && eir.appearance == BT_APPEARANCE_GAMEPAD, test,
    "reads the gamepad appearance");
  expect(!strcmp(eir.name, "Xbox"), test, "reads the name");
  expect(!bt_remote_candidate(&eir, no_class, BT_DEVICE_TYPE_BLE), test, "gamepad rejected");
  const uint8_t joystick[] = {0x02, 0x01, 0x05, 0x03, 0x19, 0xc3, 0x03};
  bt_eir_read(joystick, sizeof joystick, &eir);
  expect(!bt_remote_candidate(&eir, no_class, BT_DEVICE_TYPE_BLE), test, "joystick rejected");
  const uint8_t hid_only[] = {0x02, 0x01, 0x06, 0x03, 0x03, 0x12, 0x18};
  const uint8_t gamepad_class[BT_CLASS_BYTES] = {0x00, 0x25, 0x08};
  bt_eir_read(hid_only, sizeof hid_only, &eir);
  expect(!bt_remote_candidate(&eir, gamepad_class, BT_DEVICE_TYPE_BLE), test,
    "gamepad class rejected even with the HID service");
}

static void test_remote_search_keeps_the_remote(void) {
  const char *test = "remote search keeps the remote";
  const uint8_t remote[] = {0x02, 0x01, 0x05, 0x03, 0x19, 0x80, 0x01, 0x04, 0x09, 'F', 'T', 'V'};
  struct bt_eir_info eir;
  bt_eir_read(remote, sizeof remote, &eir);
  expect(bt_remote_candidate(&eir, no_class, BT_DEVICE_TYPE_BLE), test, "remote accepted");
  expect(eir.flags & BT_EIR_FLAG_LIMITED, test, "limited flag read");
  expect(!bt_remote_candidate(&eir, no_class, 1), test, "Classic device not a remote");
  const uint8_t keyboard[] = {0x02, 0x01, 0x06, 0x03, 0x19, 0xc1, 0x03};
  bt_eir_read(keyboard, sizeof keyboard, &eir);
  expect(bt_remote_candidate(&eir, no_class, BT_DEVICE_TYPE_BLE), test,
    "other HID appearances still accepted");
  const uint8_t not_discoverable[] = {0x02, 0x01, 0x00, 0x03, 0x19, 0x80, 0x01};
  bt_eir_read(not_discoverable, sizeof not_discoverable, &eir);
  expect(!bt_remote_candidate(&eir, no_class, BT_DEVICE_TYPE_BLE), test, "needs discoverable");
  const uint8_t overrun[] = {0x02, 0x01, 0x05, 0x09, 0x19, 0x80};
  bt_eir_read(overrun, sizeof overrun, &eir);
  expect(!eir.has_appearance, test, "an item past the end is ignored");
}

static void test_classic_controller_class(void) {
  const char *test = "Classic controller class";
  const uint8_t gamepad[BT_CLASS_BYTES] = {0x00, 0x05, 0x08};
  const uint8_t joystick[BT_CLASS_BYTES] = {0x00, 0x05, 0x04};
  const uint8_t keyboard[BT_CLASS_BYTES] = {0x00, 0x05, 0x40};
  const uint8_t headphones[BT_CLASS_BYTES] = {0x24, 0x04, 0x18};
  expect(bt_class_is_game_controller(gamepad), test, "gamepad");
  expect(bt_class_is_game_controller(joystick), test, "joystick");
  expect(!bt_class_is_game_controller(keyboard), test, "keyboard");
  expect(!bt_class_is_game_controller(headphones), test, "headphones");
}

static void test_link_belongs_to_remote(void) {
  const char *test = "link belongs to remote";
  const uint8_t remote[BT_ADDRESS_BYTES] = {0xbc, 0x6d, 0x05, 0x2e, 0xdd, 0x52};
  const uint8_t pad[BT_ADDRESS_BYTES] = {0xe4, 0x17, 0xd8, 0x01, 0x02, 0x03};
  const uint8_t empty[BT_ADDRESS_BYTES] = {0};
  struct bt_remote_link link = {1, remote, 0, empty};
  expect(bt_link_is_remote(remote, &link), test, "bonded remote");
  expect(!bt_link_is_remote(pad, &link), test, "pad is not the remote");
  link = (struct bt_remote_link){0, empty, 1, pad};
  expect(bt_link_is_remote(pad, &link), test, "device being paired as a remote");
  link = (struct bt_remote_link){0, empty, 0, pad};
  expect(!bt_link_is_remote(pad, &link), test, "stale pending address ignored");
  expect(!bt_link_is_remote(empty, &link), test, "unpaired box owns no link");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
