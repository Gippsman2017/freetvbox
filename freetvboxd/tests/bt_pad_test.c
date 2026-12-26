#include <stdio.h>
#include <string.h>
#include "bt_pad_report.h"

static int failures;

static void test_switch_full_report(void);
static void test_switch_simple_report(void);
static void test_switch_short_reports(void);
static void test_switch_subcommand_and_reply(void);
static void test_hid_gamepad_descriptor(void);
static void test_hid_short_report(void);
static void test_change_detection(void);
static void test_menu_keys(void);
static void test_held_buttons(void);
static int has(const struct bt_pad_state *state, enum bt_pad_button button);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_switch_full_report();
  test_switch_simple_report();
  test_switch_short_reports();
  test_switch_subcommand_and_reply();
  test_hid_gamepad_descriptor();
  test_hid_short_report();
  test_change_detection();
  test_menu_keys();
  test_held_buttons();
  if (failures) {
    printf("bt_pad_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("bt_pad_test: all passed\n");
  return 0;
}

static void test_switch_full_report(void) {
  const char *test = "Switch full report";
  uint8_t report[49] = {0x30, 0x5a, 0x91, 0x0c, 0x12, 0x42, 0x00, 0x08, 0x80, 0xff, 0x0f, 0x00};
  struct bt_pad_state state;
  expect(bt_pad_decode_switch(report, sizeof report, &state) == 0, test, "decodes");
  expect(has(&state, BT_PAD_SOUTH) && has(&state, BT_PAD_EAST), test, "B and A");
  expect(has(&state, BT_PAD_START) && has(&state, BT_PAD_HOME), test, "Plus and Home");
  expect(has(&state, BT_PAD_UP) && has(&state, BT_PAD_L1), test, "Up and L");
  expect(!has(&state, BT_PAD_WEST) && !has(&state, BT_PAD_DOWN), test, "nothing else");
  expect(state.battery == 9, test, "battery nibble");
  expect(state.axes[BT_PAD_LX] == 0x80 && state.axes[BT_PAD_LY] == 0x80, test, "left centred");
  expect(state.axes[BT_PAD_RX] == 0xff && state.axes[BT_PAD_RY] == 0x00, test, "right corner");
  char text[160];
  bt_pad_describe(&state, text, sizeof text);
  expect(strstr(text, "buttons=B/south,A/east,L,Plus,Home,Up") != NULL, test, "description");
}

static void test_switch_simple_report(void) {
  const char *test = "Switch simple report";
  const uint8_t report[12] = {0x3f, 0x21, 0x10, 0x02, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x00,
    0x80};
  struct bt_pad_state state;
  expect(bt_pad_decode_switch(report, sizeof report, &state) == 0, test, "decodes");
  expect(has(&state, BT_PAD_SOUTH) && has(&state, BT_PAD_R1), test, "B and R");
  expect(has(&state, BT_PAD_HOME), test, "Home");
  expect(state.hat == 2 && has(&state, BT_PAD_RIGHT), test, "hat right");
  expect(state.axes[BT_PAD_LX] == 0x80, test, "stick high byte");
  const uint8_t pushed_up[12] = {0x3f, 0x00, 0x00, 0x08, 0xff, 0x7f, 0xff, 0x00, 0xff, 0x7f,
    0xff, 0x80};
  bt_pad_decode_switch(pushed_up, sizeof pushed_up, &state);
  expect(bt_pad_keys(&state) == 1u << BT_PAD_KEY_UP, test, "stick pushed up is Up");
  const uint8_t pushed_down[12] = {0x3f, 0x00, 0x00, 0x08, 0xff, 0x7f, 0xff, 0xff, 0xff, 0x7f,
    0xff, 0x80};
  bt_pad_decode_switch(pushed_down, sizeof pushed_down, &state);
  expect(bt_pad_keys(&state) == 1u << BT_PAD_KEY_DOWN, test, "stick pushed down is Down");
  const uint8_t neutral[12] = {0x3f, 0x00, 0x00, 0x08};
  bt_pad_decode_switch(neutral, sizeof neutral, &state);
  expect(state.hat == BT_PAD_NO_HAT && !state.buttons, test, "neutral hat");
}

static void test_menu_keys(void) {
  const char *test = "menu keys";
  struct bt_pad_state state = {.kind = BT_PAD_SWITCH, .hat = 4, .has_axes = 1};
  for (int axis = 0; axis < BT_PAD_AXES; axis++) state.axes[axis] = BT_PAD_AXIS_CENTRE;
  state.buttons = 1u << BT_PAD_EAST;
  const uint32_t keys = bt_pad_keys(&state);
  expect(keys == ((1u << BT_PAD_KEY_DOWN) | (1u << BT_PAD_KEY_OK)), test,
    "hat down and Nintendo A");
  state.kind = BT_PAD_HID;
  state.hat = BT_PAD_NO_HAT;
  expect(bt_pad_keys(&state) == 1u << BT_PAD_KEY_BACK, test, "east is B on a plain pad");
  state.buttons = 0;
  state.axes[BT_PAD_LX] = BT_PAD_AXIS_CENTRE + 18;
  state.axes[BT_PAD_LY] = BT_PAD_AXIS_CENTRE - 18;
  expect(bt_pad_keys(&state) == 0, test, "the dead zone holds a small push");
  state.axes[BT_PAD_LX] = BT_PAD_AXIS_CENTRE + 40;
  state.axes[BT_PAD_LY] = BT_PAD_AXIS_CENTRE - 40;
  expect(bt_pad_keys(&state) == ((1u << BT_PAD_KEY_RIGHT) | (1u << BT_PAD_KEY_UP)), test,
    "the stick past the dead zone is an arrow");
  expect(!strcmp(bt_pad_key_name(BT_PAD_KEY_OK), "ok"), test, "key names match the remote");
}

static void test_held_buttons(void) {
  const char *test = "held buttons";
  struct bt_pad_state state = {.kind = BT_PAD_SWITCH, .hat = 2, .has_axes = 1};
  for (int axis = 0; axis < BT_PAD_AXES; axis++) state.axes[axis] = BT_PAD_AXIS_CENTRE;
  state.axes[BT_PAD_LY] = BT_PAD_AXIS_CENTRE + 40;
  state.buttons = (1u << BT_PAD_SOUTH) | (1u << BT_PAD_L2);
  const uint32_t held = bt_pad_held(&state);
  expect(held == ((1u << BT_PAD_SOUTH) | (1u << BT_PAD_L2) | (1u << BT_PAD_RIGHT) |
    (1u << BT_PAD_UP)), test, "buttons, hat and left stick fold into one set");
  state.buttons = 1u << BT_PAD_HOME;
  expect(bt_pad_keys(&state) & (1u << BT_PAD_KEY_MENU), test, "Home is the Menu key");
  expect(!strcmp(bt_pad_key_name(BT_PAD_KEY_MENU), "menu"), test, "Menu key name");
  state.buttons = 1u << BT_PAD_SELECT;
  expect(bt_pad_keys(&state) & (1u << BT_PAD_KEY_OPTIONS), test, "Select is the Options key");
  expect(!strcmp(bt_pad_key_name(BT_PAD_KEY_OPTIONS), "yellow"), test, "Options sends Yellow");
}

static void test_switch_short_reports(void) {
  const char *test = "Switch short reports";
  const uint8_t short_full[6] = {0x30, 0, 0, 0xff, 0xff, 0xff};
  struct bt_pad_state state;
  expect(bt_pad_decode_switch(short_full, sizeof short_full, &state) != 0, test, "short 0x30");
  const uint8_t other[12] = {0x01};
  expect(bt_pad_decode_switch(other, sizeof other, &state) != 0, test, "other id");
  int acknowledged = 0;
  uint8_t subcommand = 0;
  expect(bt_switch_reply(short_full, sizeof short_full, &acknowledged, &subcommand) != 0, test,
    "short reply");
}

static void test_switch_subcommand_and_reply(void) {
  const char *test = "Switch subcommand";
  uint8_t out[64];
  const uint8_t mode = BT_SWITCH_REPORT_FULL;
  const size_t length = bt_switch_subcommand(17, BT_SWITCH_SUBCOMMAND_REPORT_MODE, &mode, 1, out,
    sizeof out);
  expect(length == BT_SWITCH_OUTPUT_BYTES, test, "output length");
  expect(out[0] == 0x01 && out[1] == 0x01, test, "report id and wrapped counter");
  expect(out[2] == 0x00 && out[3] == 0x01 && out[4] == 0x40 && out[9] == 0x40, test,
    "neutral rumble");
  expect(out[10] == 0x03 && out[11] == 0x30 && out[12] == 0, test, "subcommand and argument");
  expect(bt_switch_subcommand(0, 0x30, out, 40, out, sizeof out) == 0, test, "oversized refused");
  expect(bt_switch_player_lights(1) == 0x01 && bt_switch_player_lights(2) == 0x03 &&
    bt_switch_player_lights(4) == 0x0f, test, "player lights");
  uint8_t reply[49] = {0x21};
  reply[13] = 0x80;
  reply[14] = 0x03;
  int acknowledged = 0;
  uint8_t subcommand = 0;
  expect(bt_switch_reply(reply, sizeof reply, &acknowledged, &subcommand) == 0 && acknowledged &&
    subcommand == 0x03, test, "acknowledged reply");
}

static const uint8_t gamepad_descriptor[] = {
  0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x03,
  0x05, 0x09, 0x19, 0x01, 0x29, 0x10, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x10, 0x81, 0x02,
  0x05, 0x01, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42,
  0x75, 0x04, 0x95, 0x01, 0x81, 0x03,
  0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08,
  0x95, 0x04, 0x81, 0x02,
  0xc0,
};

static void test_hid_gamepad_descriptor(void) {
  const char *test = "plain HID gamepad";
  static struct bt_hid_layout layout;
  expect(bt_hid_layout_parse(gamepad_descriptor, sizeof gamepad_descriptor, &layout) == 0, test,
    "parses");
  expect(layout.uses_report_ids && layout.field_count == 3, test, "three input fields");
  const uint8_t report[] = {0x03, 0x05, 0x80, 0x06, 0x00, 0xff, 0x80, 0x80};
  struct bt_pad_state state;
  expect(bt_pad_decode_hid(&layout, report, sizeof report, &state) == 0, test, "decodes");
  expect(state.buttons == ((1u << 0) | (1u << 2) | (1u << 15)), test, "buttons 1, 3 and 16");
  expect(state.hat == 6, test, "hat left");
  expect(state.axes[BT_PAD_LX] == 0 && state.axes[BT_PAD_LY] == 255, test, "left stick");
  char text[160];
  bt_pad_describe(&state, text, sizeof text);
  expect(strstr(text, "buttons=1,3,16 hat=left") != NULL, test, "description");
  const uint8_t other_id[] = {0x04, 0xff};
  expect(bt_pad_decode_hid(&layout, other_id, sizeof other_id, &state) != 0, test,
    "unknown report id");
  const uint8_t broken[] = {0x05, 0x01, 0x27, 0xff};
  expect(bt_hid_layout_parse(broken, sizeof broken, &layout) != 0, test, "truncated descriptor");
}

static void test_hid_short_report(void) {
  const char *test = "plain HID short report";
  static struct bt_hid_layout layout;
  bt_hid_layout_parse(gamepad_descriptor, sizeof gamepad_descriptor, &layout);
  const uint8_t report[] = {0x03, 0x01, 0x00};
  struct bt_pad_state state;
  expect(bt_pad_decode_hid(&layout, report, sizeof report, &state) == 0, test, "decodes");
  expect(state.buttons == 1u && state.hat == BT_PAD_NO_HAT, test, "only the bytes present");
  expect(state.axes[BT_PAD_LX] == BT_PAD_AXIS_CENTRE, test, "missing axes stay centred");
}

static void test_change_detection(void) {
  const char *test = "change detection";
  uint8_t report[49] = {0x30, 0x00, 0x90, 0x00, 0x00, 0x00, 0x00, 0x08, 0x80, 0x00, 0x08, 0x80};
  struct bt_pad_state before;
  struct bt_pad_state after;
  bt_pad_decode_switch(report, sizeof report, &before);
  report[1] = 0x77;
  report[6] = 0x40;
  bt_pad_decode_switch(report, sizeof report, &after);
  expect(!bt_pad_changed(&before, &after), test, "timer and stick noise ignored");
  report[3] = 0x08;
  bt_pad_decode_switch(report, sizeof report, &after);
  expect(bt_pad_changed(&before, &after), test, "button press is a change");
}

static int has(const struct bt_pad_state *state, enum bt_pad_button button) {
  return (state->buttons & (1u << button)) != 0;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
