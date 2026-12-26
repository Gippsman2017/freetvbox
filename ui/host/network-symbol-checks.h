#define SYMBOL_SETTLE_MS 6000
#define SYMBOL_FADE_IN_MS 400
#define SYMBOL_GONE_MS 7000
#define HOME_CABLE_ADDRESS "192.168.50.41"
#define HOME_WIFI_ADDRESS "192.168.50.51"

static int symbol_choice_saved = -1;

static void note_symbol_choice(int always) {
  symbol_choice_saved = always;
}

static lv_obj_t *network_symbol(void) {
  return lv_obj_get_sibling(ui_network_address_label(), -1);
}

static int symbol_opa(void) {
  return lv_obj_get_style_opa_layered(network_symbol(), 0);
}

static int address_opa(void) {
  return lv_obj_get_style_opa(ui_network_address_label(), 0);
}

static int address_shown(const char *text) {
  return !strcmp(lv_label_get_text(ui_network_address_label()), text) &&
    address_opa() == LV_OPA_COVER;
}

static void show_mock_network(enum ui_network_kind kind, const char *address) {
  struct ui_status status = sample_status();
  status.network.kind = kind;
  snprintf(status.network.address, sizeof status.network.address, "%s", address);
  ui_update(&status);
}

static void hold_network(enum ui_network_kind kind, const char *address, int hold_ms) {
  for (int spent = 0; spent < hold_ms; spent += 1000) {
    show_mock_network(kind, address);
    run_for(LV_MIN(1000, hold_ms - spent));
  }
}

static void change_network(enum ui_network_kind kind, const char *address) {
  const uint32_t limit = fake_ms + SYMBOL_SETTLE_MS;
  while (fake_ms < limit && strcmp(lv_label_get_text(ui_network_address_label()), address)) {
    show_mock_network(kind, address);
    run_for(20);
  }
  run_for(SYMBOL_FADE_IN_MS);
}

static void rest_on_cable(int always) {
  ui_set_network_symbol_always(always);
  hold_network(UI_NETWORK_ETHERNET, HOME_CABLE_ADDRESS, SYMBOL_SETTLE_MS + SYMBOL_GONE_MS);
}

static void expect_symbol_and_address(int symbol, int shown, const char *what) {
  expect(symbol_opa() == (symbol ? LV_OPA_COVER : LV_OPA_TRANSP), what);
  expect(address_opa() == (shown ? LV_OPA_COVER : LV_OPA_TRANSP), what);
}

static void check_symbol_always(lv_display_t *display, const char *directory) {
  rest_on_cable(1);
  expect_symbol_and_address(1, 0, "network symbol On: a steady connection shows no address");
  change_network(UI_NETWORK_WIFI, HOME_WIFI_ADDRESS);
  expect(address_shown(HOME_WIFI_ADDRESS), "network symbol On: Wi-Fi shows its address");
  capture_now(display, directory, "net-7-on-change");
  run_for(4500);
  expect(address_shown(HOME_WIFI_ADDRESS), "network symbol On: the address holds for 5 seconds");
  run_for(1200);
  expect_symbol_and_address(1, 0, "network symbol On: the address fades, the symbol stays");
  change_network(UI_NETWORK_WIFI, "192.168.50.52");
  expect(address_shown("192.168.50.52"), "network symbol On: a new address on the same link shows");
  run_for(SYMBOL_GONE_MS);
  hold_network(UI_NETWORK_NONE, "No network connection yet", SYMBOL_SETTLE_MS);
  expect_symbol_and_address(1, 0, "network symbol On: no connection shows no address");
  hold_network(UI_NETWORK_WIFI, "192.168.50.52", SYMBOL_SETTLE_MS);
  expect(address_shown("192.168.50.52"), "network symbol On: a connection back shows its address");
  run_for(SYMBOL_GONE_MS);
}

static void check_symbol_fades_with_address(lv_display_t *display, const char *directory) {
  rest_on_cable(0);
  expect_symbol_and_address(0, 0, "network symbol Off: a steady connection shows nothing");
  change_network(UI_NETWORK_WIFI, HOME_WIFI_ADDRESS);
  expect_symbol_and_address(1, 1, "network symbol Off: a change shows symbol and address");
  capture_now(display, directory, "net-8-off-change");
  run_for(4500);
  expect_symbol_and_address(1, 1, "network symbol Off: both hold for 5 seconds");
  int together = 1;
  int partial = 0;
  for (int spent = 0; spent < 1200; spent += 20) {
    run_for(20);
    together &= symbol_opa() == address_opa();
    partial |= symbol_opa() > LV_OPA_20 && symbol_opa() < LV_OPA_80;
  }
  expect(together && partial, "network symbol Off: both fade at the same time");
  expect_symbol_and_address(0, 0, "network symbol Off: both are gone after the fade");
}

static void check_symbol_change_while_showing(void) {
  rest_on_cable(0);
  change_network(UI_NETWORK_WIFI, HOME_WIFI_ADDRESS);
  int lowest = LV_OPA_COVER;
  const uint32_t limit = fake_ms + SYMBOL_SETTLE_MS;
  while (fake_ms < limit && !address_shown("192.168.50.52")) {
    show_mock_network(UI_NETWORK_WIFI, "192.168.50.52");
    run_for(20);
    lowest = LV_MIN(lowest, symbol_opa());
  }
  expect(address_shown("192.168.50.52"), "network symbol Off: a second change shows its address");
  run_for(4500);
  expect(lowest == LV_OPA_COVER, "network symbol Off: a second change makes no blink");
  expect_symbol_and_address(1, 1, "network symbol Off: a second change starts the wait again");
  run_for(SYMBOL_GONE_MS);
  expect_symbol_and_address(0, 0, "network symbol Off: the second change fades out");
}

static void check_symbol_flicker(void) {
  rest_on_cable(0);
  int seen = 0;
  for (int i = 0; i < 8; i++) {
    hold_network(UI_NETWORK_NONE, "", 3000);
    seen |= symbol_opa();
    hold_network(UI_NETWORK_ETHERNET, HOME_CABLE_ADDRESS, 3000);
    seen |= symbol_opa();
  }
  expect(!seen, "network symbol Off: a link that flickers shows nothing");
}

static void check_symbol_loss(lv_display_t *display, const char *directory) {
  rest_on_cable(0);
  hold_network(UI_NETWORK_NONE, "", SYMBOL_SETTLE_MS + SYMBOL_GONE_MS);
  expect_symbol_and_address(1, 0, "network symbol Off: no connection keeps the symbol");
  capture_now(display, directory, "net-3-off-no-connection");
  int lowest = LV_OPA_COVER;
  const uint32_t limit = fake_ms + SYMBOL_SETTLE_MS;
  while (fake_ms < limit) {
    show_mock_network(UI_NETWORK_ETHERNET, HOME_CABLE_ADDRESS);
    run_for(20);
    lowest = LV_MIN(lowest, symbol_opa());
  }
  expect(lowest == LV_OPA_COVER && address_shown(HOME_CABLE_ADDRESS),
    "network symbol Off: the connection back shows its address with no blink");
  run_for(SYMBOL_GONE_MS);
  expect_symbol_and_address(0, 0, "network symbol Off: the connection back fades out");
}

static void check_socket_shape(void) {
  lv_area_t area;
  lv_obj_get_coords(network_symbol(), &area);
  const uint32_t *frame = composed_frame();
  const int left = area.x1 + 1;
  int lopsided = 0;
  int lit_on_baseline = 0;
  for (int y = area.y1; y <= area.y2; y++) {
    for (int x = left; x <= area.x2; x++) {
      lopsided += frame[y * WIDTH + x] != frame[y * WIDTH + left + area.x2 - x];
    }
  }
  for (int x = left; x <= area.x2; x++) {
    lit_on_baseline += frame[area.y2 * WIDTH + x] != frame[(area.y2 + 1) * WIDTH + x];
  }
  expect(!lopsided, "network symbol: the Ethernet socket is symmetrical");
  expect(lit_on_baseline == area.x2 - left + 1,
    "network symbol: the Ethernet socket stands on the baseline of the Wi-Fi bars");
}

static void check_symbol_place(lv_display_t *display, const char *directory) {
  rest_on_cable(1);
  ui_show_home();
  capture_now(display, directory, "net-1-on");
  check_socket_shape();
  lv_area_t shown;
  ui_header_status_area(&shown);
  ui_set_network_symbol_always(0);
  run_for(SYMBOL_FADE_IN_MS / 2);
  expect(symbol_opa() > LV_OPA_TRANSP && symbol_opa() < LV_OPA_COVER,
    "network symbol: Off fades it out");
  run_for(1000);
  expect_symbol_and_address(0, 0, "network symbol: Off hides it");
  capture_now(display, directory, "net-2-off");
  lv_area_t hidden;
  ui_header_status_area(&hidden);
  expect(!memcmp(&shown, &hidden, sizeof shown), "network symbol: the clock keeps its place");
  ui_set_network_symbol_always(1);
  run_for(SYMBOL_FADE_IN_MS / 2);
  expect(symbol_opa() > LV_OPA_TRANSP && symbol_opa() < LV_OPA_COVER,
    "network symbol: On fades it in");
  run_for(SYMBOL_FADE_IN_MS);
  expect_symbol_and_address(1, 0, "network symbol: On shows it with no address");
}

static void check_symbol_row(lv_display_t *display, const char *directory) {
  ui_set_settings_handlers(&(struct ui_settings_handlers){
    .set_network_symbol_always = note_symbol_choice});
  open_settings_group(SETTINGS_NETWORK);
  focus_settings_row(ROW_NETWORK_SYMBOL);
  capture(display, directory, "net-4-row-on");
  open_settings_row(ROW_NETWORK_SYMBOL, "Always show network symbol");
  capture(display, directory, "net-5-page");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect_page_title("Network");
  expect(symbol_choice_saved == 0 && symbol_opa() == LV_OPA_TRANSP,
    "network symbol: the second choice saves Off and hides it");
  capture(display, directory, "net-6-row-off");
  open_settings_row(ROW_NETWORK_SYMBOL, "Always show network symbol");
  expect(ui_settings_row() == 1, "network symbol: the page opens on the choice in use");
  press(UI_KEY_UP, 1);
  press(UI_KEY_OK, 1);
  settle(display);
  expect(symbol_choice_saved == 1 && symbol_opa() == LV_OPA_COVER,
    "network symbol: the first choice saves On and shows it");
  ui_set_settings_handlers(&(struct ui_settings_handlers){0});
  ui_show_home();
}

static int check_network_symbol(lv_display_t *display, const char *directory) {
  const int failures_before = failures;
  ui_show_home();
  check_symbol_always(display, directory);
  check_symbol_fades_with_address(display, directory);
  check_symbol_change_while_showing();
  check_symbol_flicker();
  check_symbol_loss(display, directory);
  check_symbol_place(display, directory);
  check_symbol_row(display, directory);
  const struct ui_status usual = sample_status();
  for (int spent = 0; spent < SYMBOL_SETTLE_MS; spent += 1000) {
    ui_update(&usual);
    run_for(1000);
  }
  run_for(SYMBOL_GONE_MS);
  return failures - failures_before;
}

static void film_network(lv_display_t *display, const char *directory, const char *name,
  int length_ms) {
  static int frame;
  for (int spent = 0; spent < length_ms; spent += 40) {
    if (spent % 1000 == 0) {
      const int changed = spent >= 1000;
      show_mock_network(changed ? UI_NETWORK_WIFI : UI_NETWORK_ETHERNET,
        changed ? HOME_WIFI_ADDRESS : HOME_CABLE_ADDRESS);
    }
    char file[64];
    snprintf(file, sizeof file, "film-%s-%04d", name, frame++);
    capture_after(display, directory, file, 40);
  }
}

static int capture_network_symbol(lv_display_t *display, const char *directory) {
  const int found = check_network_symbol(display, directory);
  rest_on_cable(1);
  film_network(display, directory, "on", 12500);
  rest_on_cable(0);
  film_network(display, directory, "off", 12500);
  return found ? 1 : 0;
}
