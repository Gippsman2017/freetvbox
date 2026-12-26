#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bt_pad_report.h"

#define SWITCH_FULL_BYTES 12
#define SWITCH_REPLY_BYTES 15
#define SWITCH_HAT_LIMIT 8
#define AXIS_NOISE 12
#define ITEM_LONG 0xfe
#define ITEM_MAIN 0
#define ITEM_GLOBAL 1
#define ITEM_LOCAL 2
#define MAIN_INPUT 0x8
#define GLOBAL_USAGE_PAGE 0x0
#define GLOBAL_LOGICAL_MIN 0x1
#define GLOBAL_LOGICAL_MAX 0x2
#define GLOBAL_REPORT_SIZE 0x7
#define GLOBAL_REPORT_ID 0x8
#define GLOBAL_REPORT_COUNT 0x9
#define LOCAL_USAGE 0x0
#define LOCAL_USAGE_MIN 0x1
#define LOCAL_USAGE_MAX 0x2
#define INPUT_CONSTANT 0x01
#define INPUT_VARIABLE 0x02
#define REPORT_ID_LIMIT 256
#define PAGE_DESKTOP 0x01
#define PAGE_SIMULATION 0x02
#define PAGE_BUTTON 0x09
#define USAGE_X 0x30
#define USAGE_Y 0x31
#define USAGE_Z 0x32
#define USAGE_RX 0x33
#define USAGE_RY 0x34
#define USAGE_RZ 0x35
#define USAGE_HAT 0x39
#define USAGE_ACCELERATOR 0xc4
#define USAGE_BRAKE 0xc5
#define HID_BUTTON_LIMIT 32

struct switch_bit {
  uint8_t byte;
  uint8_t mask;
  enum bt_pad_button button;
};

struct parse_state {
  uint16_t page;
  int32_t logical_min;
  int32_t logical_max;
  uint8_t report_size;
  uint8_t report_count;
  uint8_t report_id;
  uint16_t usages[BT_HID_USAGE_LIMIT];
  uint8_t usage_count;
  uint16_t usage_min;
  uint16_t usage_max;
  uint16_t offsets[REPORT_ID_LIMIT];
};

static const struct switch_bit full_bits[] = {
  {3, 0x01, BT_PAD_WEST}, {3, 0x02, BT_PAD_NORTH}, {3, 0x04, BT_PAD_SOUTH},
  {3, 0x08, BT_PAD_EAST}, {3, 0x40, BT_PAD_R1}, {3, 0x80, BT_PAD_R2},
  {4, 0x01, BT_PAD_SELECT}, {4, 0x02, BT_PAD_START}, {4, 0x04, BT_PAD_R3},
  {4, 0x08, BT_PAD_L3}, {4, 0x10, BT_PAD_HOME}, {4, 0x20, BT_PAD_CAPTURE},
  {5, 0x01, BT_PAD_DOWN}, {5, 0x02, BT_PAD_UP}, {5, 0x04, BT_PAD_RIGHT},
  {5, 0x08, BT_PAD_LEFT}, {5, 0x40, BT_PAD_L1}, {5, 0x80, BT_PAD_L2},
};

static const struct switch_bit simple_bits[] = {
  {1, 0x01, BT_PAD_SOUTH}, {1, 0x02, BT_PAD_EAST}, {1, 0x04, BT_PAD_WEST},
  {1, 0x08, BT_PAD_NORTH}, {1, 0x10, BT_PAD_L1}, {1, 0x20, BT_PAD_R1},
  {1, 0x40, BT_PAD_L2}, {1, 0x80, BT_PAD_R2},
  {2, 0x01, BT_PAD_SELECT}, {2, 0x02, BT_PAD_START}, {2, 0x04, BT_PAD_L3},
  {2, 0x08, BT_PAD_R3}, {2, 0x10, BT_PAD_HOME}, {2, 0x20, BT_PAD_CAPTURE},
};

static const char *const switch_names[BT_PAD_BUTTON_COUNT] = {
  "B/south", "A/east", "Y/west", "X/north", "L", "R", "ZL", "ZR", "Minus", "Plus", "Home",
  "Capture", "LStick", "RStick", "Up", "Down", "Left", "Right",
};

static const char *const hat_names[SWITCH_HAT_LIMIT] = {
  "up", "up-right", "right", "down-right", "down", "down-left", "left", "up-left",
};

static void start_state(struct bt_pad_state *out, enum bt_pad_kind kind, uint8_t report_id);
static uint32_t read_switch_bits(const uint8_t *report, const struct switch_bit *bits, size_t count);
static uint32_t hat_buttons(int hat);
static uint32_t stick_buttons(const struct bt_pad_state *state);
static uint32_t button_bit(enum bt_pad_button button);
static uint32_t key_bit(enum bt_pad_key key);
static int pressed(uint32_t buttons, enum bt_pad_button button);
static int twelve_bit_axis(const uint8_t *bytes, int high);
static int downward_to_upward(uint8_t value);
static int parse_item(struct parse_state *parse, int type, int tag, uint32_t value, int size,
  struct bt_hid_layout *out);
static void add_input(struct parse_state *parse, uint32_t flags, struct bt_hid_layout *out);
static void clear_locals(struct parse_state *parse);
static void decode_field(const struct bt_hid_field *field, const uint8_t *data, size_t bits,
  struct bt_pad_state *out);
static void apply_value(const struct bt_hid_field *field, uint16_t usage, int32_t value,
  struct bt_pad_state *out);
static uint16_t field_usage(const struct bt_hid_field *field, int index);
static int32_t read_bits(const uint8_t *data, size_t bit_offset, int bit_size, int is_signed);
static int scale_axis(int32_t value, int32_t low, int32_t high);
static int axis_for(uint16_t page, uint16_t usage);
static size_t append(char *out, size_t size, size_t used, const char *format, ...);

int bt_pad_decode_switch(const uint8_t *report, size_t length, struct bt_pad_state *out) {
  if (length < SWITCH_FULL_BYTES) return -1;
  const uint8_t id = report[0];
  if (id == BT_SWITCH_REPORT_FULL || id == BT_SWITCH_REPORT_REPLY) {
    start_state(out, BT_PAD_SWITCH, id);
    out->battery = report[2] >> 4;
    out->buttons = read_switch_bits(report, full_bits, sizeof full_bits / sizeof full_bits[0]);
    out->has_axes = 1;
    out->axes[BT_PAD_LX] = twelve_bit_axis(report + 6, 0);
    out->axes[BT_PAD_LY] = twelve_bit_axis(report + 6, 1);
    out->axes[BT_PAD_RX] = twelve_bit_axis(report + 9, 0);
    out->axes[BT_PAD_RY] = twelve_bit_axis(report + 9, 1);
    return 0;
  }
  if (id != BT_SWITCH_REPORT_SIMPLE) return -1;
  start_state(out, BT_PAD_SWITCH, id);
  out->buttons = read_switch_bits(report, simple_bits, sizeof simple_bits / sizeof simple_bits[0]);
  out->hat = report[3] < SWITCH_HAT_LIMIT ? report[3] : BT_PAD_NO_HAT;
  out->buttons |= hat_buttons(out->hat);
  out->has_axes = 1;
  out->axes[BT_PAD_LX] = report[5];
  out->axes[BT_PAD_LY] = downward_to_upward(report[7]);
  out->axes[BT_PAD_RX] = report[9];
  out->axes[BT_PAD_RY] = downward_to_upward(report[11]);
  return 0;
}

int bt_hid_layout_parse(const uint8_t *descriptor, size_t length, struct bt_hid_layout *out) {
  memset(out, 0, sizeof *out);
  static struct parse_state parse;
  memset(&parse, 0, sizeof parse);
  size_t at = 0;
  while (at < length) {
    const uint8_t prefix = descriptor[at];
    if (prefix == ITEM_LONG) {
      if (at + 1 >= length) return -1;
      at += 3 + (size_t)descriptor[at + 1];
      continue;
    }
    const int size = (prefix & 3) == 3 ? 4 : prefix & 3;
    if (at + 1 + (size_t)size > length) return -1;
    uint32_t value = 0;
    for (int i = 0; i < size; i++) value |= (uint32_t)descriptor[at + 1 + i] << (8 * i);
    if (parse_item(&parse, (prefix >> 2) & 3, prefix >> 4, value, size, out)) return -1;
    at += 1 + (size_t)size;
  }
  return out->field_count ? 0 : -1;
}

int bt_pad_decode_hid(const struct bt_hid_layout *layout, const uint8_t *report, size_t length,
  struct bt_pad_state *out) {
  if (!length) return -1;
  const uint8_t id = layout->uses_report_ids ? report[0] : 0;
  const uint8_t *data = layout->uses_report_ids ? report + 1 : report;
  const size_t bits = (length - (layout->uses_report_ids ? 1 : 0)) * 8;
  start_state(out, BT_PAD_HID, id);
  int matched = 0;
  for (int i = 0; i < layout->field_count; i++) {
    const struct bt_hid_field *field = &layout->fields[i];
    if (field->report_id != id) continue;
    matched = 1;
    decode_field(field, data, bits, out);
  }
  return matched ? 0 : -1;
}

uint32_t bt_pad_keys(const struct bt_pad_state *state) {
  const uint32_t buttons = bt_pad_held(state);
  const int nintendo = state->kind == BT_PAD_SWITCH;
  const enum bt_pad_button ok = nintendo ? BT_PAD_EAST : BT_PAD_SOUTH;
  const enum bt_pad_button back = nintendo ? BT_PAD_SOUTH : BT_PAD_EAST;
  uint32_t keys = 0;
  if (pressed(buttons, BT_PAD_UP)) keys |= key_bit(BT_PAD_KEY_UP);
  if (pressed(buttons, BT_PAD_DOWN)) keys |= key_bit(BT_PAD_KEY_DOWN);
  if (pressed(buttons, BT_PAD_LEFT)) keys |= key_bit(BT_PAD_KEY_LEFT);
  if (pressed(buttons, BT_PAD_RIGHT)) keys |= key_bit(BT_PAD_KEY_RIGHT);
  if (pressed(buttons, ok)) keys |= key_bit(BT_PAD_KEY_OK);
  if (pressed(buttons, back)) keys |= key_bit(BT_PAD_KEY_BACK);
  if (nintendo && pressed(buttons, BT_PAD_HOME)) keys |= key_bit(BT_PAD_KEY_MENU);
  if (pressed(buttons, BT_PAD_SELECT)) keys |= key_bit(BT_PAD_KEY_OPTIONS);
  return keys;
}

uint32_t bt_pad_held(const struct bt_pad_state *state) {
  return state->buttons | hat_buttons(state->hat) | stick_buttons(state);
}

const char *bt_pad_key_name(enum bt_pad_key key) {
  static const char *const names[BT_PAD_KEY_COUNT] = {"up", "down", "left", "right", "ok", "back",
    "menu", "yellow"};
  return key >= 0 && key < BT_PAD_KEY_COUNT ? names[key] : "";
}

int bt_pad_changed(const struct bt_pad_state *before, const struct bt_pad_state *after) {
  if (before->kind != after->kind || before->report_id != after->report_id) return 1;
  if (before->buttons != after->buttons || before->hat != after->hat) return 1;
  if (before->battery != after->battery || before->has_axes != after->has_axes) return 1;
  for (int axis = 0; axis < BT_PAD_AXES; axis++) {
    if (abs(before->axes[axis] - after->axes[axis]) > AXIS_NOISE) return 1;
  }
  return 0;
}

void bt_pad_describe(const struct bt_pad_state *state, char *out, size_t size) {
  size_t used = append(out, size, 0, "kind=%s id=0x%02x buttons=",
    state->kind == BT_PAD_SWITCH ? "switch" : "hid", state->report_id);
  int listed = 0;
  const int limit = state->kind == BT_PAD_SWITCH ? BT_PAD_BUTTON_COUNT : HID_BUTTON_LIMIT;
  for (int bit = 0; bit < limit; bit++) {
    if (!(state->buttons & (1u << bit))) continue;
    used = state->kind == BT_PAD_SWITCH
      ? append(out, size, used, "%s%s", listed ? "," : "", switch_names[bit])
      : append(out, size, used, "%s%d", listed ? "," : "", bit + 1);
    listed = 1;
  }
  if (!listed) used = append(out, size, used, "none");
  if (state->hat != BT_PAD_NO_HAT) used = append(out, size, used, " hat=%s", hat_names[state->hat]);
  if (state->has_axes) {
    used = append(out, size, used, " lx=%d ly=%d rx=%d ry=%d", state->axes[BT_PAD_LX],
      state->axes[BT_PAD_LY], state->axes[BT_PAD_RX], state->axes[BT_PAD_RY]);
  }
  if (state->battery != BT_PAD_NO_BATTERY) append(out, size, used, " battery=%d", state->battery);
}

size_t bt_switch_subcommand(uint8_t counter, uint8_t subcommand, const uint8_t *arguments,
  size_t argument_length, uint8_t *out, size_t size) {
  static const uint8_t neutral_rumble[8] = {0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40};
  if (size < BT_SWITCH_OUTPUT_BYTES || 11 + argument_length > BT_SWITCH_OUTPUT_BYTES) return 0;
  memset(out, 0, BT_SWITCH_OUTPUT_BYTES);
  out[0] = BT_SWITCH_OUTPUT_SUBCOMMAND;
  out[1] = counter & 0x0f;
  memcpy(out + 2, neutral_rumble, sizeof neutral_rumble);
  out[10] = subcommand;
  if (argument_length) memcpy(out + 11, arguments, argument_length);
  return BT_SWITCH_OUTPUT_BYTES;
}

int bt_switch_reply(const uint8_t *report, size_t length, int *acknowledged, uint8_t *subcommand) {
  if (length < SWITCH_REPLY_BYTES || report[0] != BT_SWITCH_REPORT_REPLY) return -1;
  *acknowledged = (report[13] & 0x80) != 0;
  *subcommand = report[14];
  return 0;
}

uint8_t bt_switch_player_lights(int player) {
  if (player < 1) player = 1;
  if (player > 4) player = 4;
  return (uint8_t)((1 << player) - 1);
}

static void start_state(struct bt_pad_state *out, enum bt_pad_kind kind, uint8_t report_id) {
  memset(out, 0, sizeof *out);
  out->kind = kind;
  out->report_id = report_id;
  out->hat = BT_PAD_NO_HAT;
  out->battery = BT_PAD_NO_BATTERY;
  for (int axis = 0; axis < BT_PAD_AXES; axis++) out->axes[axis] = BT_PAD_AXIS_CENTRE;
}

static uint32_t read_switch_bits(const uint8_t *report, const struct switch_bit *bits, size_t count) {
  uint32_t buttons = 0;
  for (size_t i = 0; i < count; i++) {
    if (report[bits[i].byte] & bits[i].mask) buttons |= 1u << bits[i].button;
  }
  return buttons;
}

static uint32_t hat_buttons(int hat) {
  if (hat == BT_PAD_NO_HAT) return 0;
  uint32_t buttons = 0;
  if (hat == 7 || hat <= 1) buttons |= 1u << BT_PAD_UP;
  if (hat >= 1 && hat <= 3) buttons |= 1u << BT_PAD_RIGHT;
  if (hat >= 3 && hat <= 5) buttons |= 1u << BT_PAD_DOWN;
  if (hat >= 5 && hat <= 7) buttons |= 1u << BT_PAD_LEFT;
  return buttons;
}

static int twelve_bit_axis(const uint8_t *bytes, int high) {
  const int value = high
    ? (bytes[1] >> 4) | (bytes[2] << 4)
    : bytes[0] | ((bytes[1] & 0x0f) << 8);
  return value >> 4;
}

static int downward_to_upward(uint8_t value) {
  return UINT8_MAX - value;
}

static int parse_item(struct parse_state *parse, int type, int tag, uint32_t value, int size,
  struct bt_hid_layout *out) {
  const int32_t signed_value = size == 1 ? (int8_t)value : size == 2 ? (int16_t)value
    : (int32_t)value;
  if (type == ITEM_MAIN) {
    if (tag == MAIN_INPUT) add_input(parse, value, out);
    clear_locals(parse);
    return 0;
  }
  if (type == ITEM_GLOBAL) {
    if (tag == GLOBAL_USAGE_PAGE) parse->page = (uint16_t)value;
    else if (tag == GLOBAL_LOGICAL_MIN) parse->logical_min = signed_value;
    else if (tag == GLOBAL_LOGICAL_MAX) parse->logical_max = signed_value;
    else if (tag == GLOBAL_REPORT_SIZE) parse->report_size = (uint8_t)value;
    else if (tag == GLOBAL_REPORT_COUNT) parse->report_count = (uint8_t)value;
    else if (tag == GLOBAL_REPORT_ID) {
      parse->report_id = (uint8_t)value;
      out->uses_report_ids = 1;
    }
    return 0;
  }
  if (type != ITEM_LOCAL) return 0;
  if (tag == LOCAL_USAGE && parse->usage_count < BT_HID_USAGE_LIMIT) {
    parse->usages[parse->usage_count++] = (uint16_t)value;
  } else if (tag == LOCAL_USAGE_MIN) {
    parse->usage_min = (uint16_t)value;
  } else if (tag == LOCAL_USAGE_MAX) {
    parse->usage_max = (uint16_t)value;
  }
  return 0;
}

static void add_input(struct parse_state *parse, uint32_t flags, struct bt_hid_layout *out) {
  const uint16_t offset = parse->offsets[parse->report_id];
  parse->offsets[parse->report_id] = (uint16_t)(offset + parse->report_size * parse->report_count);
  if ((flags & INPUT_CONSTANT) || out->field_count >= BT_HID_FIELD_LIMIT) return;
  if (!parse->report_size || !parse->report_count || parse->report_size > 32) return;
  struct bt_hid_field *field = &out->fields[out->field_count++];
  field->report_id = parse->report_id;
  field->bit_offset = offset;
  field->bit_size = parse->report_size;
  field->count = parse->report_count;
  field->variable = (flags & INPUT_VARIABLE) != 0;
  field->page = parse->page;
  field->usage_count = parse->usage_count;
  memcpy(field->usages, parse->usages, sizeof field->usages);
  field->usage_min = parse->usage_min;
  field->usage_max = parse->usage_max;
  field->logical_min = parse->logical_min;
  field->logical_max = parse->logical_max;
}

static void clear_locals(struct parse_state *parse) {
  parse->usage_count = 0;
  parse->usage_min = 0;
  parse->usage_max = 0;
}

static void decode_field(const struct bt_hid_field *field, const uint8_t *data, size_t bits,
  struct bt_pad_state *out) {
  const int is_signed = field->logical_min < 0;
  for (int index = 0; index < field->count; index++) {
    const size_t at = field->bit_offset + (size_t)index * field->bit_size;
    if (at + field->bit_size > bits) return;
    const int32_t value = read_bits(data, at, field->bit_size, is_signed);
    if (field->variable) {
      apply_value(field, field_usage(field, index), value, out);
      continue;
    }
    if (field->page != PAGE_BUTTON || value < field->logical_min || value <= 0) continue;
    const int32_t usage = field->usage_min + (value - field->logical_min);
    if (usage >= 1 && usage <= HID_BUTTON_LIMIT) out->buttons |= 1u << (usage - 1);
  }
}

static void apply_value(const struct bt_hid_field *field, uint16_t usage, int32_t value,
  struct bt_pad_state *out) {
  if (field->page == PAGE_BUTTON) {
    if (value && usage >= 1 && usage <= HID_BUTTON_LIMIT) out->buttons |= 1u << (usage - 1);
    return;
  }
  if (field->page == PAGE_DESKTOP && usage == USAGE_HAT) {
    const int32_t position = value - field->logical_min;
    const int inside = value >= field->logical_min && value <= field->logical_max &&
      position < SWITCH_HAT_LIMIT;
    out->hat = inside ? position : BT_PAD_NO_HAT;
    return;
  }
  const int axis = axis_for(field->page, usage);
  if (axis < 0) return;
  out->has_axes = 1;
  out->axes[axis] = scale_axis(value, field->logical_min, field->logical_max);
}

static uint16_t field_usage(const struct bt_hid_field *field, int index) {
  if (index < field->usage_count) return field->usages[index];
  if (field->usage_min || field->usage_max) {
    const int usage = field->usage_min + index;
    return (uint16_t)(usage <= field->usage_max ? usage : field->usage_max);
  }
  return field->usage_count ? field->usages[field->usage_count - 1] : 0;
}

static int32_t read_bits(const uint8_t *data, size_t bit_offset, int bit_size, int is_signed) {
  uint32_t value = 0;
  for (int bit = 0; bit < bit_size; bit++) {
    const size_t at = bit_offset + (size_t)bit;
    if (data[at / 8] & (1u << (at % 8))) value |= 1u << bit;
  }
  const int negative = is_signed && bit_size < 32 && (value & (1u << (bit_size - 1)));
  return negative ? (int32_t)(value | ~((1u << bit_size) - 1)) : (int32_t)value;
}

static int scale_axis(int32_t value, int32_t low, int32_t high) {
  if (high <= low) return BT_PAD_AXIS_CENTRE;
  if (value < low) value = low;
  if (value > high) value = high;
  return (int)(((int64_t)(value - low) * 255) / (high - low));
}

static int axis_for(uint16_t page, uint16_t usage) {
  if (page == PAGE_SIMULATION) {
    return usage == USAGE_ACCELERATOR ? BT_PAD_RT : usage == USAGE_BRAKE ? BT_PAD_LT : -1;
  }
  if (page != PAGE_DESKTOP) return -1;
  if (usage == USAGE_X) return BT_PAD_LX;
  if (usage == USAGE_Y) return BT_PAD_LY;
  if (usage == USAGE_Z) return BT_PAD_RX;
  if (usage == USAGE_RZ) return BT_PAD_RY;
  if (usage == USAGE_RX) return BT_PAD_LT;
  if (usage == USAGE_RY) return BT_PAD_RT;
  return -1;
}

static size_t append(char *out, size_t size, size_t used, const char *format, ...) {
  if (used >= size) return used;
  va_list arguments;
  va_start(arguments, format);
  const int wrote = vsnprintf(out + used, size - used, format, arguments);
  va_end(arguments);
  if (wrote < 0) return used;
  return used + (size_t)wrote < size ? used + (size_t)wrote : size;
}

static uint32_t stick_buttons(const struct bt_pad_state *state) {
  if (!state->has_axes) return 0;
  const int dead = BT_PAD_AXIS_CENTRE * BT_PAD_DEAD_ZONE_PERCENT / 100;
  const int across = state->axes[BT_PAD_LX] - BT_PAD_AXIS_CENTRE;
  const int raised = state->axes[BT_PAD_LY] - BT_PAD_AXIS_CENTRE;
  const int upward = state->kind == BT_PAD_SWITCH ? raised : -raised;
  uint32_t buttons = 0;
  if (upward > dead) buttons |= button_bit(BT_PAD_UP);
  if (upward < -dead) buttons |= button_bit(BT_PAD_DOWN);
  if (across < -dead) buttons |= button_bit(BT_PAD_LEFT);
  if (across > dead) buttons |= button_bit(BT_PAD_RIGHT);
  return buttons;
}

static uint32_t button_bit(enum bt_pad_button button) {
  return 1u << button;
}

static uint32_t key_bit(enum bt_pad_key key) {
  return 1u << key;
}

static int pressed(uint32_t buttons, enum bt_pad_button button) {
  return (buttons >> button) & 1u;
}
