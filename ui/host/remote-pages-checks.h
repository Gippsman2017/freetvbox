#define REMOTE_TITLE "Fetch Bluetooth remote"
#define HOLD_TEXT "and Left until the light flashes green and red"
#define OFFER_TITLE "Pair the remote to use voice search"
#define PAIRING_START_PASSED_MS 3100

static struct ui_bluetooth box_remote;
static int remote_pairs;
static int remote_cancels;
static int remote_forgets;

static void note_remote_pair(void) {
  remote_pairs++;
}

static void note_remote_cancel(void) {
  remote_cancels++;
}

static void note_remote_forget(void) {
  remote_forgets++;
}

static void tell_remote(void) {
  box_bluetooth = box_remote;
  ui_set_bluetooth(&box_remote);
}

static void tell_unpaired(void) {
  box_remote = (struct ui_bluetooth){.running = 1, .available = 1, .battery = -1};
  tell_remote();
}

static void tell_searching(void) {
  box_remote.pairing = 1;
  box_remote.connecting = 0;
  box_remote.result = UI_BLUETOOTH_RESULT_NONE;
  tell_remote();
}

static void tell_connecting(void) {
  box_remote.pairing = 1;
  box_remote.connecting = 1;
  tell_remote();
}

static void tell_ended(enum ui_bluetooth_result result) {
  box_remote.pairing = 0;
  box_remote.connecting = 0;
  box_remote.result = result;
  tell_remote();
}

static void tell_paired(int voice, const char *name) {
  box_remote.paired = 1;
  box_remote.connected = 1;
  box_remote.voice = voice;
  box_remote.battery = 80;
  snprintf(box_remote.name, sizeof box_remote.name, "%s", name);
  tell_ended(UI_BLUETOOTH_RESULT_PAIRED);
}

static void tell_link(int connected) {
  box_remote.connected = connected;
  tell_remote();
}

static int remote_text(const char *text) {
  settle(lv_display_get_default());
  return text_contains_shown(lv_screen_active(), text);
}

static int panel_text(const char *text) {
  settle(lv_display_get_default());
  return text_contains_shown(lv_layer_top(), text);
}

static void open_remote_page(void) {
  ui_open_place(UI_PLACE_BLUETOOTH);
  expect_page_title(REMOTE_TITLE);
}

static void expect_counts(int pairs, int cancels, const char *what) {
  if (remote_pairs == pairs && remote_cancels == cancels) return;
  fprintf(stderr, "%s: %d pairs and %d cancels, expected %d and %d\n", what, remote_pairs,
    remote_cancels, pairs, cancels);
  failures++;
}

static void check_remote_rows(lv_display_t *display, const char *directory) {
  tell_unpaired();
  open_settings_group(SETTINGS_POWER_AND_REMOTE);
  focus_settings_row(ROW_BLUETOOTH);
  expect(remote_text("Not paired"), "remote pages: the row says Not paired");
  expect(!remote_text("Voice search"), "remote pages: no Voice search row before pairing");
  capture(display, directory, "rpa-row-not-paired");
  press(UI_KEY_DOWN, 1);
  tell_paired(1, "FTV");
  expect(remote_text("Voice search"), "remote pages: the Voice search row shows after pairing");
  expect(ui_settings_row() == ROW_REMOTE_BUTTONS, "remote pages: the focus stays on its row");
  press(UI_KEY_UP, 1);
  expect(ui_settings_row() == ROW_VOICE_SEARCH, "remote pages: Voice search is above");
  tell_unpaired();
  expect(ui_settings_row() == ROW_BLUETOOTH, "remote pages: the focus leaves a row that goes");
  tell_paired(0, "G20S Pro");
  expect(!remote_text("Voice search"), "remote pages: no Voice search row for another brand");
  tell_paired(1, "FTV");
  capture(display, directory, "rpb-row-connected");
  tell_link(0);
  expect(remote_text("Paired") && !remote_text("Not connected"),
    "remote pages: an idle remote says Paired");
  capture(display, directory, "rpc-row-paired");
  ui_open_place(UI_PLACE_VOICE_SEARCH);
  expect_page_title("Voice search");
  tell_unpaired();
  expect_page_title("Power and remote");
  ui_open_place(UI_PLACE_VOICE_SEARCH);
  expect_page_title(REMOTE_TITLE);
  expect_hint("Back", "Power and remote");
}

static void check_remote_search(lv_display_t *display, const char *directory) {
  tell_unpaired();
  open_remote_page();
  expect(remote_text("It's the Fetch remote with a mic button"),
    "remote pages: the first page says which remote it is");
  capture(display, directory, "rpd-before-pairing");
  remote_pairs = remote_cancels = 0;
  for (int time = 1; time <= 2; time++) {
    press(UI_KEY_OK, 1);
    expect_page_title("Pair the remote");
    expect_hint("Back", REMOTE_TITLE);
    tell_searching();
    expect(remote_text(HOLD_TEXT), "remote pages: the search page names the buttons");
    check_pairing_spinner_turns();
    if (time == 1) capture(display, directory, "rpe-search");
    press(UI_KEY_BACK, 1);
    expect_page_title(REMOTE_TITLE);
    tell_ended(UI_BLUETOOTH_RESULT_NONE);
    expect_counts(time, time, "remote pages: Back while searching");
  }
  for (int time = 1; time <= 2; time++) {
    press(UI_KEY_OK, 1);
    tell_connecting();
    expect(remote_text("Remote found"), "remote pages: found and connecting");
    check_pairing_spinner_turns();
    if (time == 1) capture(display, directory, "rpf-connecting");
    run_for(12000);
    expect(remote_text("Remote found"), "remote pages: connecting holds for 12 seconds");
    press(time == 1 ? UI_KEY_OK : UI_KEY_BACK, 1);
    expect_page_title(REMOTE_TITLE);
    tell_ended(UI_BLUETOOTH_RESULT_NONE);
    expect_counts(2 + time, 2 + time, "remote pages: Cancel while connecting");
  }
}

static void check_remote_results(lv_display_t *display, const char *directory) {
  tell_unpaired();
  open_remote_page();
  remote_pairs = remote_cancels = 0;
  press(UI_KEY_OK, 1);
  tell_ended(UI_BLUETOOTH_RESULT_NONE);
  expect(remote_text(HOLD_TEXT) && !remote_text("No remote found"),
    "remote pages: a late answer to the last command doesn't end the search");
  run_for(PAIRING_START_PASSED_MS);
  tell_ended(UI_BLUETOOTH_RESULT_NONE);
  expect(remote_text("No remote found"), "remote pages: a search that never started ends");
  for (int time = 1; time <= 2; time++) {
    press(UI_KEY_OK, 1);
    tell_searching();
    tell_ended(UI_BLUETOOTH_RESULT_NOT_FOUND);
    expect(remote_text("No remote found"), "remote pages: not found");
    if (time == 1) capture(display, directory, "rpg-not-found");
    press(UI_KEY_BACK, 1);
    expect_page_title(REMOTE_TITLE);
    expect_counts(3 * time - 1, 0, "remote pages: Back after no remote was found");
    press(UI_KEY_OK, 1);
    tell_searching();
    tell_ended(UI_BLUETOOTH_RESULT_NOT_FOUND);
    press(UI_KEY_OK, 1);
    tell_searching();
    tell_connecting();
    tell_ended(UI_BLUETOOTH_RESULT_FAILED);
    expect(remote_text("The remote didn't connect"), "remote pages: found, not connected");
    if (time == 1) capture(display, directory, "rph-not-connected");
  }
  press(UI_KEY_OK, 1);
  tell_connecting();
  tell_searching();
  expect(remote_text(HOLD_TEXT), "remote pages: a new start of Bluetooth searches again");
  tell_ended(UI_BLUETOOTH_RESULT_FAILED);
  expect_counts(8, 0, "remote pages: Try again starts each time");
  press(UI_KEY_BACK, 1);
  expect_page_title(REMOTE_TITLE);
  expect_counts(8, 0, "remote pages: Back after a failure cancels nothing");
  for (int time = 1; time <= 2; time++) {
    tell_unpaired();
    press(UI_KEY_OK, 1);
    tell_connecting();
    tell_paired(1, "FTV");
    press(UI_KEY_BACK, 1);
    expect_page_title(REMOTE_TITLE);
    expect(remote_text("Pair again"), "remote pages: Back on the paired page keeps the remote");
    expect_counts(8 + time, 0, "remote pages: Back on the paired page cancels nothing");
  }
}

static void check_remote_paired(lv_display_t *display, const char *directory) {
  tell_unpaired();
  open_remote_page();
  press(UI_KEY_OK, 1);
  tell_connecting();
  tell_paired(1, "FTV");
  expect(remote_text("hold the mic button and say a channel"), "remote pages: the mic is the test");
  capture(display, directory, "rpi-paired");
  tell_link(0);
  expect(remote_text("hold the mic button and say a channel"),
    "remote pages: the paired page stays when the remote goes idle");
  ui_set_voice_search(&(struct ui_voice_search){0, UI_VOICE_KIT_READY, 0});
  expect(remote_text("point the remote away"), "remote pages: the test with Voice search off");
  capture(display, directory, "rpj-paired-voice-off");
  ui_set_voice_search(&(struct ui_voice_search){1, UI_VOICE_KIT_READY, 0});
  press(UI_KEY_OK, 1);
  expect_page_title(REMOTE_TITLE);
  expect(remote_text("Connects when you press"), "remote pages: the idle status");
  capture(display, directory, "rpk-page-paired-idle");
  tell_link(1);
  expect(remote_text("80%"), "remote pages: the battery shows");
  capture(display, directory, "rpl-page-connected");
  capture_help(display, directory, "rplh-help");
  remote_pairs = remote_cancels = 0;
  for (int time = 1; time <= 2; time++) {
    focus_settings_row(0);
    press(UI_KEY_OK, 1);
    expect_page_title("Pair the remote");
    expect(remote_text("Choose Start") && remote_text("and Left"),
      "remote pages: Pair again says what to hold");
    if (time == 1) capture(display, directory, "rpv-pair-again");
    expect_counts(time - 1, time - 1, "remote pages: Pair again waits for Start");
    press(UI_KEY_BACK, 1);
    expect_page_title(REMOTE_TITLE);
    expect_counts(time - 1, time - 1, "remote pages: Back before Start cancels nothing");
    press(UI_KEY_OK, 1);
    press(UI_KEY_OK, 1);
    expect_counts(time, time - 1, "remote pages: Start searches");
    tell_searching();
    expect(remote_text(HOLD_TEXT), "remote pages: the search says what to hold");
    if (time == 1) press(UI_KEY_BACK, 1);
    else tell_ended(UI_BLUETOOTH_RESULT_FAILED);
    if (time == 2) press(UI_KEY_BACK, 1);
    tell_ended(UI_BLUETOOTH_RESULT_NONE);
    expect(remote_text("Pair again"), "remote pages: the old remote stays after Pair again");
  }
  expect_counts(2, 1, "remote pages: Pair again twice");
  press(UI_KEY_OK, 1);
  press(UI_KEY_OK, 1);
  tell_connecting();
  tell_paired(0, "G20S Pro");
  expect(remote_text("press a button on the new remote"), "remote pages: another brand is paired");
  capture(display, directory, "rpm-paired-other-brand");
  press(UI_KEY_OK, 1);
  expect(remote_text("G20S Pro"), "remote pages: the status names another brand");
  capture(display, directory, "rpn-page-other-brand");
  tell_paired(0, "Bluetooth remote");
  expect(!text_starts_shown(lv_screen_active(), "Bluetooth remote"),
    "remote pages: a remote with no name of its own gets none");
}

static void check_remote_forget(lv_display_t *display, const char *directory) {
  tell_paired(1, "FTV");
  open_remote_page();
  remote_pairs = remote_cancels = remote_forgets = 0;
  for (int time = 1; time <= 2; time++) {
    focus_settings_row(1);
    press(UI_KEY_OK, 1);
    expect_page_title("Forget the Fetch Bluetooth remote?");
    expect_hint("Back", REMOTE_TITLE);
    if (time == 1) press(UI_KEY_BACK, 1);
    else press(UI_KEY_OK, 1);
    expect_page_title(REMOTE_TITLE);
  }
  expect(!remote_forgets, "remote pages: Back and Cancel forget nothing");
  for (int time = 1; time <= 2; time++) {
    tell_paired(1, "FTV");
    focus_settings_row(1);
    press(UI_KEY_OK, 1);
    press(UI_KEY_DOWN, 1);
    if (time == 1) capture(display, directory, "rpo-forget");
    press(UI_KEY_OK, 1);
    expect(remote_forgets == time, "remote pages: Forget forgets the remote");
    expect(remote_text("It's the Fetch remote"), "remote pages: Forget returns to the first page");
    press(UI_KEY_OK, 1);
    tell_unpaired();
    expect(remote_text(HOLD_TEXT), "remote pages: Forget, then Pair at once, searches");
    tell_searching();
    press(UI_KEY_BACK, 1);
    tell_unpaired();
  }
  expect_counts(2, 2, "remote pages: Forget then Pair");
  tell_paired(0, "G20S Pro");
  focus_settings_row(1);
  press(UI_KEY_OK, 1);
  expect_page_title("Forget G20S Pro?");
  capture(display, directory, "rpp-forget-other-brand");
  tell_unpaired();
  expect_page_title(REMOTE_TITLE);
}

static void check_remote_left_page(void) {
  static const enum ui_key leaving[] = {UI_KEY_EXIT, UI_KEY_MENU, UI_KEY_GUIDE};
  remote_pairs = remote_cancels = 0;
  for (int i = 0; i < (int)(sizeof leaving / sizeof leaving[0]); i++) {
    tell_unpaired();
    open_remote_page();
    press(UI_KEY_OK, 1);
    if (i % 2) tell_connecting();
    else tell_searching();
    press(leaving[i], 1);
    expect_counts(i + 1, i + 1, "remote pages: a key that leaves the page cancels");
    tell_paired(1, "FTV");
    expect(!heading_shown(lv_screen_active(), "Pair the remote") && !remote_text("say a channel"),
      "remote pages: a remote that pairs late opens nothing");
    open_remote_page();
    expect(remote_text("Pair again"), "remote pages: the page shows the remote that paired late");
  }
  tell_unpaired();
  open_remote_page();
  press(UI_KEY_OK, 1);
  tell_searching();
  ui_open_place(UI_PLACE_CLOCK);
  expect_counts(4, 4, "remote pages: another page that opens cancels");
  tell_paired(1, "FTV");
  expect_page_title("Clock");
}

static void check_mic_without_remote(lv_display_t *display, const char *directory) {
  tell_unpaired();
  ui_watch_channel(10);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(6000);
  for (int time = 1; time <= 2; time++) {
    voice_actions_mic_pressed();
    voice_actions_mic_pressed();
    if (time == 1) capture_now(display, directory, "rpq-mic-not-paired");
    expect(panel_text(OFFER_TITLE), "remote pages: the mic button offers to pair");
    press(UI_KEY_BACK, 1);
    expect(!panel_text(OFFER_TITLE), "remote pages: Back closes the offer");
  }
  voice_actions_mic_pressed();
  run_for(4000);
  expect(!panel_text(OFFER_TITLE), "remote pages: the offer goes away by itself");
  voice_actions_mic_pressed();
  press(UI_KEY_OK, 1);
  expect_page_title(REMOTE_TITLE);
  voice_actions_mic_pressed();
  expect(!panel_text(OFFER_TITLE), "remote pages: no offer over its own page");
  remote_pairs = remote_cancels = 0;
  press(UI_KEY_OK, 1);
  tell_searching();
  voice_actions_mic_pressed();
  tell_connecting();
  voice_actions_mic_pressed();
  expect(remote_text("Remote found") && !panel_text(OFFER_TITLE),
    "remote pages: the mic button does nothing while pairing");
  expect_counts(1, 0, "remote pages: the mic button cancels no pairing");
  press(UI_KEY_BACK, 1);
  tell_unpaired();
  go_to_rail(RAIL_LIVE);
  ui_help_show(UI_HELP_MENU, 0);
  voice_actions_mic_pressed();
  expect(!ui_help_showing(), "remote pages: the offer closes the help page");
  press(UI_KEY_OK, 1);
  expect_page_title(REMOTE_TITLE);
}

static void check_mic_in_text_field(lv_display_t *display, const char *directory) {
  tell_unpaired();
  go_to_rail(RAIL_LIVE);
  ui_open_search();
  struct ui_text_field field;
  ui_text_field_current(&field);
  expect(field.active, "remote pages: Search takes text");
  ui_text_field_add_words("bluey");
  for (int time = 1; time <= 2; time++) voice_actions_mic_pressed();
  expect(remote_text("Pair the remote in Settings") || panel_text("Pair the remote in Settings"),
    "remote pages: the text box says how to use the mic");
  capture_now(display, directory, "rpu-mic-in-search");
  expect(!panel_text(OFFER_TITLE), "remote pages: no offer over a text box");
  press(UI_KEY_OK, 1);
  expect(strncmp(ui_keyboard_text(), "bluey", 5) == 0, "remote pages: OK keeps the typed text");
  ui_show_home();
}

static void check_mic_with_pin(void) {
  const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  tell_unpaired();
  go_to_rail(RAIL_LIVE);
  ui_set_settings_lock_handlers(&lock);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  ui_settings_lock_again();
  voice_actions_mic_pressed();
  press(UI_KEY_OK, 1);
  expect(ui_pin_showing(), "remote pages: the offer asks for the Settings PIN");
  voice_actions_mic_pressed();
  expect(!panel_text(OFFER_TITLE), "remote pages: no offer over the PIN");
  type_pin("1234");
  expect_page_title(REMOTE_TITLE);
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
}

static void check_mic_other_cases(lv_display_t *display, const char *directory) {
  tell_paired(1, "FTV");
  tell_link(0);
  ui_watch_channel(10);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(6000);
  voice_actions_mic_pressed();
  expect(panel_text("Hold the mic button again"), "remote pages: paired, not connected");
  voice_actions_mic_pressed();
  capture_now(display, directory, "rpr-mic-not-connected");
  press(UI_KEY_OK, 1);
  expect(!heading_shown(lv_screen_active(), REMOTE_TITLE),
    "remote pages: OK on the other message opens no page");
  run_for(6000);
  box_remote = (struct ui_bluetooth){.running = 1, .battery = -1};
  tell_remote();
  voice_actions_mic_pressed();
  expect(panel_text("Voice search isn't available on this box"), "remote pages: no Bluetooth");
  capture_now(display, directory, "rps-mic-no-bluetooth");
  ui_voice_hide();
}

static void check_no_bluetooth(lv_display_t *display, const char *directory) {
  box_remote = (struct ui_bluetooth){.running = 1, .battery = -1};
  tell_remote();
  open_remote_page();
  capture(display, directory, "rpt-no-bluetooth");
  remote_pairs = remote_cancels = 0;
  press(UI_KEY_OK, 2);
  expect_page_title(REMOTE_TITLE);
  expect_counts(0, 0, "remote pages: nothing to start without Bluetooth");
  tell_unpaired();
  press(UI_KEY_OK, 1);
  box_remote.available = 0;
  tell_remote();
  expect_page_title("Pair the remote");
  expect(remote_text("Bluetooth isn't available"), "remote pages: Bluetooth stops while pairing");
  press(UI_KEY_OK, 1);
  expect_page_title(REMOTE_TITLE);
}

static void check_remote_pages(lv_display_t *display, const char *directory) {
  load_samples();
  ui_set_settings_handlers(&(struct ui_settings_handlers){.pair_remote = note_remote_pair,
    .cancel_pairing = note_remote_cancel, .forget_remote = note_remote_forget});
  ui_set_voice_search(&(struct ui_voice_search){1, UI_VOICE_KIT_READY, 0});
  check_remote_rows(display, directory);
  check_remote_search(display, directory);
  check_remote_results(display, directory);
  check_remote_paired(display, directory);
  check_remote_forget(display, directory);
  check_remote_left_page();
  check_mic_without_remote(display, directory);
  check_mic_in_text_field(display, directory);
  check_mic_with_pin();
  check_mic_other_cases(display, directory);
  check_no_bluetooth(display, directory);
  tell_paired(1, "FTV");
  box_bluetooth = (struct ui_bluetooth){.connected = 1};
  ui_set_settings_handlers(&(struct ui_settings_handlers){0});
  go_to_rail(RAIL_LIVE);
}
