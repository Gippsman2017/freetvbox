#define LONG_SHOW "Dr. Strangelove or: How I Learned to Stop Worrying and Love the Bomb"

static void check_help_page_fits(int page, int tv_behind_menu) {
  ui_help_show((enum ui_help_page)page, tv_behind_menu);
  char check[128];
  snprintf(check, sizeof check, "help: page %d shows every line in full, TV behind %d", page,
    tv_behind_menu);
  expect(ui_help_fits(), check);
}

static void check_help_fits(void) {
  for (int page = 0; page < UI_HELP_PAGE_COUNT; page++) {
    const int playing = page == UI_HELP_WATCHING_LIVE || page == UI_HELP_WATCHING_RECORDING ||
      page == UI_HELP_LISTENING || page == UI_HELP_WATCHING_STREAM || page == UI_HELP_PLAYING_GAME;
    for (int tv = 0; tv < (playing ? 1 : 2); tv++) {
      ui_set_keep_deleted(tv);
      check_help_page_fits(page, tv);
      ui_set_keep_deleted(!tv);
      check_help_page_fits(page, tv);
    }
  }
  ui_set_keep_deleted(1);
  ui_help_hide();
}

static void capture_help_changes(lv_display_t *display, const char *directory) {
  static const struct {enum ui_help_page page; int tv; int keep; const char *name;} shown[] = {
    {UI_HELP_WATCHING_LIVE, 0, 1, "pa1-help-watching-tv"},
    {UI_HELP_CHANNELS, 1, 1, "pa2-help-live-tv-over-tv"},
    {UI_HELP_GUIDE, 1, 1, "pa3-help-guide-over-tv"},
    {UI_HELP_RECORDINGS, 1, 1, "pa4-help-recordings-over-tv"},
    {UI_HELP_RECORDINGS, 0, 0, "pa5-help-recordings-keep-off"},
    {UI_HELP_VOICE, 1, 1, "pa6-help-voice-over-tv"},
    {UI_HELP_MENU_TITLE, 0, 1, "pa7-help-menu-title"},
    {UI_HELP_GUIDE_DETAILS, 0, 1, "pa8-help-guide-details"},
  };
  for (int i = 0; i < (int)(sizeof shown / sizeof shown[0]); i++) {
    ui_set_keep_deleted(shown[i].keep);
    ui_help_show(shown[i].page, shown[i].tv);
    expect(words_shown("Delete, or stop a recording in progress") == !shown[i].keep,
      "help: Red names Deleted only with Keep deleted recordings on");
    capture_now(display, directory, shown[i].name);
  }
  ui_set_keep_deleted(1);
  ui_help_hide();
}

static void check_colour_button_in_use(lv_display_t *display, const char *directory) {
  static const struct {enum ui_key key; const char *name;} colours[] = {
    {UI_KEY_RED, "pb1-in-use-red"}, {UI_KEY_GREEN, "pb2-in-use-green"},
    {UI_KEY_YELLOW, "pb3-in-use-yellow"},
  };
  for (int i = 0; i < 3; i++) {
    ui_show_button_capture(10, colours[i].key);
    ui_show_button_capture(9, colours[i].key);
    expect(words_shown("That button already works as the") &&
      words_shown("button. Press a different button"), "buttons: a colour button shows its dot");
    capture_now(display, directory, colours[i].name);
  }
  ui_show_button_capture(8, UI_KEY_MUTE);
  expect(!words_shown("That button already works as the") &&
    words_shown("That button already mutes the sound. Press a different button"),
    "buttons: the next button replaces the colour line");
  ui_hide_button_capture();
}

static void check_message_over_menu(lv_display_t *display, const char *directory) {
  ui_set_games_menu(0);
  go_to_rail(RAIL_LIVE);
  expect_button_explains(UI_BUTTON_GAMES,
    "Games are hidden from the menu. To show them, go to Settings › Games");
  lv_area_t area;
  expect(ui_toast_area(&area), "message: it shows over the menu");
  expect(area.x1 > ui_px(276) && area.x2 < ui_px(1010), "message: it clears the logo and the date");
  capture_now(display, directory, "pc1-message-over-menu");
  advance(3000);
  ui_set_radio_menu(0);
  expect_button_explains(UI_BUTTON_RADIO, "Radio is hidden from the menu. To show it, go to "
    "Settings › Channels › Radio");
  capture_now(display, directory, "pc2-message-over-menu-radio");
  ui_set_radio_menu(1);
  advance(3000);
  set_button(UI_BUTTON_APPS, UI_BUTTON_RECORDINGS, "");
}

static void check_dimmed_row_focus(lv_display_t *display, const char *directory) {
  show_button_channels(0);
  open_settings_group(SETTINGS_CHANNELS);
  focus_settings_row(ROW_SHOWN_CHANNELS);
  expect(words_shown("Choose favourites first"), "dimmed row: it names what is missing");
  capture(display, directory, "pd1-dimmed-row-focused");
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "pd2-dimmed-row");
  load_samples();
}

static void check_scheduled_sheet(lv_display_t *display, const char *directory) {
  load_samples();
  add_scheduled("", LONG_SHOW, "", "ABC Entertains", 60, 2 * HOUR);
  publish_schedule();
  open_scheduled_at_top();
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "pe1-scheduled-row-focused");
  press(UI_KEY_INFO, 1);
  capture(display, directory, "pe2-scheduled-sheet");
  press(UI_KEY_BACK, 1);
  for (int i = 0; i < 40 && !words_shown("ABC Entertains"); i++) press(UI_KEY_DOWN, 1);
  press(UI_KEY_INFO, 1);
  const int hides = ui_scroll_thumb_hides();
  ui_set_hide_scroll_bars(0);
  ui_scroll_hint_view();
  expect(!ui_scroll_thumb_shown(), "scroll bar: a cut title on a sheet has none");
  capture(display, directory, "pe3-scheduled-sheet-long-title");
  ui_set_hide_scroll_bars(hides);
  press(UI_KEY_BACK, 1);
  load_samples();
  go_to_rail(RAIL_LIVE);
}

static void check_polish(lv_display_t *display, const char *directory) {
  check_help_fits();
  capture_help_changes(display, directory);
  check_colour_button_in_use(display, directory);
  check_message_over_menu(display, directory);
  check_dimmed_row_focus(display, directory);
  check_scheduled_sheet(display, directory);
}
