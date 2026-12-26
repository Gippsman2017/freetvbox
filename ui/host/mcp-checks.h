#include "ui_mcp.h"

static int mcp_choice = -1;
static int mcp_delete_choice = -1;
static char mcp_removed[UI_MCP_KEY_ID];

static void note_mcp(int enabled) {
  mcp_choice = enabled;
}

static void note_mcp_delete(int allowed) {
  mcp_delete_choice = allowed;
}

static void note_mcp_removed(const char *id) {
  snprintf(mcp_removed, sizeof mcp_removed, "%s", id);
}

static struct ui_mcp sample_mcp(int count) {
  static const char *const names[] = {"Claude Code", "Claude Desktop"};
  static const struct ui_mcp_key_times times[] = {
    {SAMPLE_NOW - 3600, SAMPLE_NOW - 12 * 60, SAMPLE_NOW, 0}, {SAMPLE_NOW, 0, SAMPLE_NOW, 0},
  };
  struct ui_mcp mcp = {.enabled = 1, .count = count};
  for (int i = 0; i < count; i++) {
    snprintf(mcp.keys[i].id, sizeof mcp.keys[i].id, "%016d", i + 1);
    if (i < 2) snprintf(mcp.keys[i].name, sizeof mcp.keys[i].name, "%s", names[i]);
    else snprintf(mcp.keys[i].name, sizeof mcp.keys[i].name, "An app with a name of forty letters %d", i);
    ui_mcp_key_detail(&times[i ? 1 : 0], mcp.keys[i].detail, sizeof mcp.keys[i].detail);
  }
  return mcp;
}

static void check_mcp_details(void) {
  char text[UI_LONG_TEXT];
  const struct ui_mcp_key_times earlier = {SAMPLE_NOW - 86400 * 3, SAMPLE_NOW - 86400, SAMPLE_NOW, 0};
  ui_mcp_key_detail(&earlier, text, sizeof text);
  expect(!strcmp(text, "Last used 8 Dec 2026 \xc2\xb7 Added 6 Dec 2026"), text);
  const struct ui_mcp_key_times unknown = {0, 0, SAMPLE_NOW, 0};
  ui_mcp_key_detail(&unknown, text, sizeof text);
  expect(!strcmp(text, "Never used"), text);
  const struct ui_mcp_key_times today = {0, SAMPLE_NOW - 60, SAMPLE_NOW, 1};
  ui_mcp_key_detail(&today, text, sizeof text);
  expect(!strcmp(text, "Last used today, 19:31"), text);
}

static void expect_developer_value(const struct ui_developer *ssh, const struct ui_mcp *mcp,
  const char *value) {
  ui_set_developer(ssh);
  ui_set_mcp(mcp);
  expect(text_shown(lv_screen_active(), value), value);
}

static void check_developer_row(lv_display_t *display, const char *directory) {
  static const struct ui_developer ssh_off = {0, 1, 1, 0};
  static const struct ui_developer ssh_on = {1, 1, 1, 0};
  static const struct ui_mcp mcp_off;
  const struct ui_mcp mcp_on = sample_mcp(2);
  press(UI_KEY_BACK, 1);
  expect_page_title("System");
  expect_developer_value(&ssh_off, &mcp_off, "Off");
  expect_developer_value(&ssh_on, &mcp_off, "SSH on");
  expect_developer_value(&ssh_on, &mcp_on, "SSH and MCP on");
  capture(display, directory, "t1-system-both-on");
  expect_developer_value(&ssh_off, &mcp_on, "MCP on");
  capture(display, directory, "t1-system");
  ui_set_mcp(&mcp_off);
  open_settings_row(ROW_DEVELOPER, "Developer");
}

static void check_mcp_keys(lv_display_t *display, const char *directory) {
  const struct ui_mcp two_keys = sample_mcp(2);
  const struct ui_mcp no_keys = sample_mcp(0);
  const struct ui_mcp full = sample_mcp(UI_MCP_KEY_LIMIT);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect_page_title("Keys");
  expect(text_shown(lv_screen_active(), "Last used today, 7:20pm \xc2\xb7 Added 9 Dec 2026"),
    "mcp: the times of a key");
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "t6-mcp-keys");
  ui_handle_key(UI_KEY_BLUE);
  capture(display, directory, "t6-mcp-keys-help");
  expect(text_shown(lv_screen_active(), "Remove the key of an app") && ui_help_fits(), "mcp: Help names red Remove");
  ui_handle_key(UI_KEY_BACK);
  press(UI_KEY_RED, 1);
  expect_page_title("Remove this key?");
  expect_hint("Back", "Keys");
  capture(display, directory, "t7-mcp-remove");
  press(UI_KEY_OK, 1);
  expect_page_title("Keys");
  expect(!mcp_removed[0], "mcp: Cancel removes nothing");
  press(UI_KEY_RED, 1);
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "t7-mcp-remove-focused");
  press(UI_KEY_OK, 1);
  expect(!strcmp(mcp_removed, two_keys.keys[1].id), "mcp: Remove removes the focused key");
  ui_set_mcp(&full);
  press(UI_KEY_DOWN, 14);
  expect_page_hint(page_hint_shown(lv_screen_active()), "MCP keys");
  capture(display, directory, "t6-mcp-keys-full");
  press(UI_KEY_RED, 1);
  ui_set_mcp(&no_keys);
  expect_page_title("Keys");
  capture(display, directory, "t8-mcp-no-keys");
  press(UI_KEY_RED, 1);
  expect_page_title("Keys");
  press(UI_KEY_BACK, 1);
  ui_set_mcp(&two_keys);
}

static void capture_mcp_pages(lv_display_t *display, const char *directory) {
  static const struct ui_mcp off;
  const struct ui_mcp two_keys = sample_mcp(2);
  ui_set_mcp_handlers(&(struct ui_mcp_handlers){note_mcp, note_mcp_delete, note_mcp_removed});
  check_mcp_details();
  check_developer_row(display, directory);
  ui_set_mcp(&two_keys);
  focus_settings_row(ROW_MCP_SERVER);
  capture(display, directory, "t2-developer");
  ui_set_mcp(&off);
  open_settings_row(ROW_HTTP_API, "HTTP API");
  expect_hint("Back", "Developer");
  capture(display, directory, "t3-http-api");
  press(UI_KEY_BACK, 1);
  open_settings_row(ROW_MCP_SERVER, "MCP server");
  capture(display, directory, "t4-mcp-off");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(mcp_choice == 1, "mcp: On turns it on");
  expect_page_title("MCP server");
  ui_set_mcp(&two_keys);
  capture(display, directory, "t5-mcp-on");
  expect_text_box(lv_screen_active(), ui_web_app_address());
  check_mcp_keys(display, directory);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect_page_title("Delete recordings");
  capture(display, directory, "t9-mcp-delete");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(mcp_delete_choice == 1, "mcp: On allows deleting");
  expect_page_title("MCP server");
  press(UI_KEY_OK, 1);
  ui_set_mcp(&off);
  expect_page_title("MCP server");
  show_network(UI_NETWORK_NONE, "");
  ui_set_mcp(&two_keys);
  capture(display, directory, "t5-mcp-on-no-address");
  show_network(UI_NETWORK_ETHERNET, "192.168.1.51");
  press(UI_KEY_UP, 1);
  press(UI_KEY_OK, 1);
  expect(mcp_choice == 0 && mcp_delete_choice == 1, "mcp: Off turns it off");
  expect(!text_shown(lv_screen_active(), "Address:"), "mcp: no address while it is off");
  ui_set_mcp(&off);
  press(UI_KEY_BACK, 1);
}
