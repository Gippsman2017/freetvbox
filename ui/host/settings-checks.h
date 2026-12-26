#define ABC_UUID "a0"
#define SBS_UUID "b0"

static struct ui_button_choice saved_buttons[UI_BUTTON_COUNT];
static enum ui_recording_action last_recording_action;
static int saved_keep_deleted = 1;
static int moved_recordings;
static int removed_recordings;
static int capture_asked;
static int removed_button = -1;

static int words_shown(const char *text);

static void capture_now(lv_display_t *display, const char *directory, const char *name) {
  capture_after(display, directory, name, 100);
}

static void show_button_channels(int favourites) {
  static struct ui_channel channels[] = {
    {.number = 2, .name = "ABC TV", .now = "Now: ABC News at Seven", .uuid = ABC_UUID},
    {.number = 3, .name = "SBS", .now = "Now: SBS World News", .uuid = SBS_UUID},
    {.number = 7, .name = "Seven", .now = "Now: Home and Away", .uuid = "c0"},
    {.number = 9, .name = "Nine", .now = "Now: A Current Affair", .uuid = "d0"},
    {.number = 10, .name = "10", .now = "Now: Deal or No Deal", .uuid = "e0"},
    {.number = 201, .name = "ABC Classic", .now = "Now: Drive", .uuid = "f0", .radio = 1},
  };
  const int count = (int)(sizeof channels / sizeof channels[0]);
  for (int i = 0; i < count; i++) channels[i].favourite = i < favourites ? i + 1 : 0;
  ui_set_channels(channels, count);
}

static void note_button_choice(int button, const struct ui_button_choice *choice) {
  saved_buttons[button] = *choice;
}

static void set_button(int button, enum ui_button_place place,
  const char *channel) {
  struct ui_button_choice choice = {.place = place};
  snprintf(choice.channel, sizeof choice.channel, "%s", channel);
  ui_set_button_choice(button, &choice);
}

static void check_button_settings(lv_display_t *display, const char *directory) {
  pair_voice_remote();
  open_settings_group(SETTINGS_POWER_AND_REMOTE);
  focus_settings_row(ROW_REMOTE_BUTTONS);
  expect(text_shown(lv_screen_active(), "2 in use"), "buttons: both presets count as in use");
  capture(display, directory, "sra-power-and-remote");
  press(UI_KEY_OK, 1);
  expect_page_title("Remote buttons");
  expect(text_shown(lv_screen_active(), "Netflix button"), "buttons: the Netflix row shows");
  capture(display, directory, "srb-remote-buttons");
  press(UI_KEY_OK, 1);
  expect_page_title("Netflix button");
  expect(ui_settings_row() == UI_BUTTON_GUIDE, "buttons: the list opens on the choice");
  expect(text_shown(lv_screen_active(), "Hidden from the menu"), "buttons: Games is marked hidden");
  expect_hint("Back", "Remote buttons");
  capture(display, directory, "src-place-list");
  press(UI_KEY_DOWN, 5);
  capture(display, directory, "srd-place-list-end");
  press(UI_KEY_RIGHT, 1);
  expect_page_title("A favourite channel");
  expect_hint("Back", "Netflix button");
  press(UI_KEY_OK, 1);
  expect_page_title("Remote buttons");
  expect(saved_buttons[UI_BUTTON_NETFLIX].place == UI_BUTTON_CHANNEL &&
    !strcmp(saved_buttons[UI_BUTTON_NETFLIX].channel, ABC_UUID), "buttons: the channel is saved");
  expect(text_shown(lv_screen_active(), "ABC TV"), "buttons: the row names the channel");
  press(UI_KEY_OK, 1);
  press(UI_KEY_OK, 1);
  capture(display, directory, "sre-channel-list");
  show_button_channels(0);
  expect_page_title("Netflix button");
  press(UI_KEY_UP, 1);
  capture(display, directory, "srf-no-favourites");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect_page_title("Netflix button");
  show_button_channels(5);
  settings_to_first_row();
  press(UI_KEY_OK, 1);
  expect_page_title("Remote buttons");
  expect(saved_buttons[UI_BUTTON_NETFLIX].place == UI_BUTTON_NOTHING, "buttons: Nothing is saved");
}

static void note_added_button(void) {
  capture_asked++;
  ui_show_button_capture(10, UI_KEY_NONE);
}

static void note_removed_button(int button) {
  removed_button = button;
  ui_set_button_learnt(button, 0);
}

static void learn_button(int button) {
  ui_hide_button_capture();
  ui_set_button_learnt(button, 1);
  set_button(button, UI_BUTTON_NOTHING, "");
  ui_open_learnt_button(button);
}

static void check_button_capture(lv_display_t *display, const char *directory) {
  focus_settings_row(0);
  expect(text_shown(lv_screen_active(), "Add a button"), "buttons: Yellow adds a button");
  expect(!text_shown(lv_screen_active(), "Remove"), "buttons: Netflix cannot be removed");
  press(UI_KEY_YELLOW, 1);
  expect(capture_asked == 1 && ui_button_capture_showing(), "buttons: Yellow starts the capture");
  expect(!ui_on_menu_screen() && !ui_notice_allowed(), "buttons: the capture holds back notices");
  capture(display, directory, "srt-capture");
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_GUIDE, "");
  ui_show_button_capture(10, UI_KEY_NETFLIX);
  expect(words_shown("That button already opens the Guide. Press a different button"),
    "buttons: a button in use is named");
  capture(display, directory, "sru-capture-in-use");
  ui_show_button_capture(7, UI_KEY_INFO);
  expect(words_shown("Wait 7s to cancel"), "buttons: the wait counts down");
  ui_hide_button_capture();
  expect_page_title("Remote buttons");
  press(UI_KEY_YELLOW, 1);
  learn_button(UI_BUTTON_EXTRA);
  expect_page_title("Extra button 1");
  expect(ui_settings_row() == UI_BUTTON_NOTHING, "buttons: a learnt button starts on Nothing");
  capture(display, directory, "srv-learnt-places");
  press(UI_KEY_DOWN, UI_BUTTON_RECORDINGS);
  press(UI_KEY_OK, 1);
  expect_page_title("Remote buttons");
  expect(saved_buttons[UI_BUTTON_EXTRA].place == UI_BUTTON_RECORDINGS,
    "buttons: the learnt button is saved");
  expect(text_shown(lv_screen_active(), "Remove"), "buttons: Red removes a learnt button");
  capture(display, directory, "srw-learnt-row");
  press(UI_KEY_BLUE, 1);
  expect(text_shown(lv_screen_active(), "Remove a button you added") ||
    text_shown(lv_layer_top(), "Remove a button you added"), "buttons: Help lists the colour keys");
  capture(display, directory, "srz-help");
  press(UI_KEY_BLUE, 1);
  ui_show_button_capture(10, UI_KEY_EXTRA_1);
  expect(words_shown("That button already opens Recordings. Press a different button"),
    "buttons: a learnt button in use is named");
  ui_hide_button_capture();
}

static void check_button_limit(lv_display_t *display, const char *directory) {
  for (int i = 1; i < UI_EXTRA_BUTTON_LIMIT; i++) ui_set_button_learnt(UI_BUTTON_EXTRA + i, 1);
  expect(!text_shown(lv_screen_active(), "Add a button"), "buttons: no Add a button at the limit");
  press(UI_KEY_YELLOW, 1);
  expect(!ui_button_capture_showing(), "buttons: Yellow does nothing at the limit");
  press(UI_KEY_DOWN, UI_EXTRA_BUTTON_LIMIT - 1);
  expect(ui_settings_row() == UI_BUTTON_COUNT - 1, "buttons: the list reaches the last button");
  capture(display, directory, "srx-limit");
  for (int i = 1; i < UI_EXTRA_BUTTON_LIMIT; i++) ui_set_button_learnt(UI_BUTTON_EXTRA + i, 0);
  expect(ui_settings_row() == UI_BUTTON_EXTRA, "buttons: the highlight stays on a row");
}

static void check_button_removal(lv_display_t *display, const char *directory) {
  press(UI_KEY_RED, 1);
  expect_page_title("Remove Extra button 1?");
  expect_hint("Back", "Remote buttons");
  expect(ui_settings_row() == 0, "buttons: Cancel has the highlight");
  capture(display, directory, "sry-remove");
  press(UI_KEY_OK, 1);
  expect(removed_button == -1, "buttons: Cancel keeps the button");
  press(UI_KEY_RED, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect_page_title("Remote buttons");
  expect(removed_button == UI_BUTTON_EXTRA && ui_settings_row() == UI_BUTTON_APPS,
    "buttons: Remove takes the row away");
}

static void check_extra_button_press(void) {
  ui_set_button_learnt(UI_BUTTON_EXTRA, 1);
  set_button(UI_BUTTON_EXTRA, UI_BUTTON_NOTHING, "");
  press(UI_KEY_EXTRA_1, 1);
  expect(words_shown(
    "Set Extra button 1 in Settings › Power and remote › Remote buttons"),
    "buttons: an extra button set to Nothing points to the setting");
  set_button(UI_BUTTON_EXTRA, UI_BUTTON_GUIDE, "");
  press(UI_KEY_EXTRA_1, 1);
  expect(!ui_watching() && ui_live_behind_menu(), "buttons: an extra button opens the Guide");
  ui_set_button_learnt(UI_BUTTON_EXTRA, 0);
}

static int same_words(const char *shown, const char *text) {
  while (*shown && *text) {
    const int glued = !strncmp(shown, "\xc2\xa0", 2);
    const char at = glued || *shown == '\n' ? ' ' : *shown;
    if (at != *text++) return 0;
    shown += glued ? 2 : 1;
  }
  return !*shown && !*text;
}

static int words_shown_in(lv_obj_t *object, const char *text) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return 0;
  const int label = lv_obj_check_type(object, &lv_label_class);
  if (label && same_words(lv_label_get_text(object), text)) return 1;
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    if (words_shown_in(lv_obj_get_child(object, (int32_t)i), text)) return 1;
  }
  return 0;
}

static int words_shown(const char *text) {
  return words_shown_in(lv_screen_active(), text) || words_shown_in(lv_layer_top(), text);
}

static void expect_button_explains(enum ui_button_place place, const char *text) {
  set_button(UI_BUTTON_APPS, place, "");
  press(UI_KEY_APPS, 1);
  expect(words_shown(text), text);
}

static void expect_button_opens(enum ui_button_place place, const char *seen, const char *name) {
  set_button(UI_BUTTON_APPS, place, "");
  press(UI_KEY_APPS, 1);
  settle(lv_display_get_default());
  expect(text_shown(lv_screen_active(), seen) || text_shown(lv_layer_top(), seen), name);
}

static void check_button_presses(lv_display_t *display, const char *directory) {
  ui_watch_channel(2);
  ui_player_update(UI_PLAYER_PLAYING, "");
  advance(6000);
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_NOTHING, "");
  press(UI_KEY_NETFLIX, 1);
  expect(ui_watching(), "buttons: Nothing leaves the TV playing");
  capture_now(display, directory, "srg-toast-nothing");
  advance(3000);
  expect_button_explains(UI_BUTTON_GAMES,
    "Games are hidden from the menu. To show them, go to Settings › Games");
  expect(ui_watching(), "buttons: hidden Games leaves the TV playing");
  capture_now(display, directory, "srh-toast-hidden");
  advance(3000);
  ui_set_radio_menu(0);
  expect_button_explains(UI_BUTTON_RADIO, "Radio is hidden from the menu. To show it, go to "
    "Settings › Channels › Radio");
  capture_now(display, directory, "srk-toast-radio-hidden");
  ui_set_radio_menu(1);
  press(UI_KEY_BLUE, 1);
  expect(ui_help_showing(), "buttons: Help is open");
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_GUIDE, "");
  press(UI_KEY_NETFLIX, 1);
  expect(!ui_help_showing() && !ui_watching() && ui_live_behind_menu(),
    "buttons: the Guide opens over live TV and closes Help");
  capture(display, directory, "sri-guide-from-button");
  expect_button_opens(UI_BUTTON_SEARCH, "Search", "buttons: Search opens");
  expect(ui_search_showing(), "buttons: the search page is open");
  capture(display, directory, "srj-search-from-button");
  played_index = -1;
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_CHANNEL, SBS_UUID);
  press(UI_KEY_NETFLIX, 1);
  expect(played_index == 1 && ui_watching() && !ui_search_showing(),
    "buttons: a channel plays and closes Search");
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_CHANNEL, "99");
  press(UI_KEY_NETFLIX, 1);
  expect(words_shown(
    "Set the Netflix button in Settings › Power and remote › Remote buttons"),
    "buttons: a channel that is gone points to the setting");
  set_button(UI_BUTTON_APPS, UI_BUTTON_RECORDINGS, "");
  press(UI_KEY_APPS, 1);
  expect(text_starts_shown(lv_screen_active(), "Scheduled"), "buttons: Recordings opens");
  press(UI_KEY_EXIT, 1);
  check_extra_button_press();
  press(UI_KEY_EXIT, 1);
  press(UI_KEY_STOP, 1);
  press(UI_KEY_STOP, 1);
}

static void open_recording_info(void) {
  open_recordings_at_top();
  press(UI_KEY_DOWN, 2);
  press(UI_KEY_INFO, 1);
  expect(ui_recordings_choices_open(), "buttons: a recording's Info is open");
}

static void check_buttons_over_sheets(lv_display_t *display, const char *directory) {
  load_samples();
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_GUIDE, "");
  set_button(UI_BUTTON_APPS, UI_BUTTON_RECORDINGS, "");
  open_recording_info();
  press(UI_KEY_NETFLIX, 1);
  expect(!ui_recordings_choices_open(), "buttons: the Guide closes a recording's Info");
  capture(display, directory, "srl-guide-over-recording-info");
  ui_open_place(UI_PLACE_SCHEDULED);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  capture(display, directory, "srm-scheduled-sheet");
  press(UI_KEY_NETFLIX, 1);
  capture(display, directory, "srn-guide-over-scheduled-sheet");
  press(UI_KEY_OK, 1);
  expect(ui_guide_details_open(), "buttons: the Guide details are open");
  press(UI_KEY_APPS, 1);
  expect(!ui_guide_details_open(), "buttons: Recordings closes the Guide details");
  capture(display, directory, "sro-recordings-over-guide-details");
  open_recording_info();
  show_button_channels(5);
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_CHANNEL, SBS_UUID);
  press(UI_KEY_NETFLIX, 1);
  expect(ui_watching() && !ui_recordings_choices_open(),
    "buttons: a channel closes a recording's Info");
  capture(display, directory, "srp-channel-over-recording-info");
  press(UI_KEY_EXIT, 1);
  press(UI_KEY_STOP, 1);
}

static void capture_remote_buttons(lv_display_t *display, const char *directory) {
  ui_set_settings_handlers(&(struct ui_settings_handlers){.set_button_choice = note_button_choice,
    .add_button = note_added_button, .remove_button = note_removed_button});
  ui_set_games_menu(0);
  show_button_channels(5);
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_GUIDE, "");
  set_button(UI_BUTTON_APPS, UI_BUTTON_RECORDINGS, "");
  check_button_settings(display, directory);
  check_button_capture(display, directory);
  check_button_limit(display, directory);
  check_button_removal(display, directory);
  check_button_presses(display, directory);
  check_buttons_over_sheets(display, directory);
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_GUIDE, "");
  set_button(UI_BUTTON_APPS, UI_BUTTON_RECORDINGS, "");
  ui_set_settings_handlers(&(struct ui_settings_handlers){0});
  load_samples();
  go_to_rail(RAIL_LIVE);
}

static void show_parental_moment(int64_t now, const char *clock) {
  struct ui_status status = sample_status();
  status.now = now;
  if (clock) snprintf(status.clock, sizeof status.clock, "%s", clock);
  if (clock) status.date[0] = 0;
  ui_update(&status);
}

static void set_host_hours(int limited, int from, int until) {
  host_set_pin_hours(&(struct ui_pin_hours){limited, from, until});
}

static void check_pin_time_pages(lv_display_t *display, const char *directory) {
  unlock_from_live_tv();
  type_pin("1234");
  open_settings_row(ROW_PARENTAL, "Parental controls");
  focus_settings_row(ROW_PIN_WHEN);
  expect(words_shown("Always"), "hours: the row says Always at first");
  expect(!expect_page_hint(1, "Parental controls"), "hours: the page hint shows");
  press(UI_KEY_OK, 1);
  expect_page_title("When the PIN is needed");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect_page_title("Set hours");
  expect_hint("Back", "When the PIN is needed");
  expect_hint("\xe2\x80\xb9 \xe2\x80\xba", "Change");
  expect(words_shown("The PIN is needed from 6:00am until 8:30pm. Each press changes the time by "
    "15 minutes."), "hours: the note gives both times");
  capture(display, directory, "ssa-set-hours");
  capture_help(display, directory, "ssah-help-set-hours");
  press(UI_KEY_RIGHT, 1);
  expect(host_parental.hours.from == 375, "hours: Right adds 15 minutes");
  press(UI_KEY_LEFT, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_LEFT, 1);
  expect(host_parental.hours.from == 360 && host_parental.hours.until == 1215,
    "hours: Left takes 15 minutes from Until");
  press(UI_KEY_RIGHT, 1);
  show_parental_moment(SAMPLE_NOW, "--:--");
  expect(words_shown("The clock is not set, so the PIN is needed at all times."),
    "hours: no clock says the PIN is needed");
  capture(display, directory, "ssb-set-hours-no-clock");
  show_parental_moment(SAMPLE_NOW, NULL);
  press(UI_KEY_BACK, 1);
  expect_page_title("When the PIN is needed");
  capture(display, directory, "ssc-when-the-pin-is-needed");
  press(UI_KEY_BACK, 1);
  capture(display, directory, "ssd-parental-controls");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect_page_title("Unlock duration");
  capture(display, directory, "sse-unlock-duration");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(host_parental.unlock_minutes == 15, "hours: 15 minutes is saved");
  expect(words_shown("15 minutes"), "hours: the row says 15 minutes");
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "ssf-parental-controls-end");
  press(UI_KEY_FAST_FORWARD, 1);
  expect(ui_settings_row() == ROW_PARENTAL_LOCK, "hours: a page down stays on the last row");
  press(UI_KEY_REWIND, 2);
  expect(ui_settings_row() == 0, "hours: a page up goes to the first row");
}

static void check_pin_time_lock(void) {
  host_set_unlock_minutes(15);
  set_host_hours(1, 360, 1230);
  played_index = -1;
  ui_watch_channel(73);
  expect(ui_lock_screen_showing() && played_index < 0, "hours: 7:32pm needs the PIN");
  press(UI_KEY_OK, 1);
  type_pin("1234");
  expect(!ui_lock_screen_showing(), "hours: the PIN unlocks");
  show_parental_moment(SAMPLE_NOW + 15 * 60 - 1, NULL);
  expect(!ui_lock_screen_showing(), "hours: 15 minutes holds until the last second");
  show_parental_moment(SAMPLE_NOW + 15 * 60, NULL);
  expect(ui_lock_screen_showing(), "hours: 15 minutes later it locks in mid-programme");
  show_parental_moment(SAMPLE_NOW + 58 * 60, NULL);
  expect(!ui_lock_screen_showing(), "hours: 8:30pm plays with no PIN");
  show_parental_moment(SAMPLE_NOW + 58 * 60, "--:--");
  expect(ui_lock_screen_showing(), "hours: an unknown clock locks");
  show_parental_moment(SAMPLE_NOW + 58 * 60, NULL);
  expect(!ui_lock_screen_showing(), "hours: the known clock plays again");
  show_parental_moment(SAMPLE_NOW, NULL);
  expect(ui_lock_screen_showing(), "hours: back inside the hours it locks");
  press(UI_KEY_STOP, 1);
}

static void check_recording_resumes(void) {
  ui_parental_relock();
  set_host_hours(0, 360, 1230);
  show_rated_recordings();
  const int row = recording_row_titled("Muriel's Wedding");
  ui_watch_recording(row, UI_RECORDING_PLAY);
  press(UI_KEY_OK, 1);
  type_pin("1234");
  expect(!ui_lock_screen_showing(), "hours: a recording unlocks");
  ui_player_set_progress(600, 6000);
  show_parental_moment(SAMPLE_NOW + 15 * 60, NULL);
  expect(ui_lock_screen_showing(), "hours: the recording locks after 15 minutes");
  last_recording_action = UI_RECORDING_PLAY;
  press(UI_KEY_OK, 1);
  type_pin("1234");
  expect(last_recording_action == UI_RECORDING_CONTINUE, "hours: it goes on from the same place");
  press(UI_KEY_STOP, 1);
  show_parental_moment(SAMPLE_NOW, NULL);
}

static void note_recording_action(enum ui_recording_action action, int index) {
  (void)index;
  last_recording_action = action;
}

static void capture_pin_times(lv_display_t *display, const char *directory) {
  const struct ui_settings_lock_handlers handlers = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&handlers);
  ui_set_settings_handlers(&(struct ui_settings_handlers){
    .set_pin_hours = host_set_pin_hours, .set_unlock_minutes = host_set_unlock_minutes});
  host_lock_set("1234");
  ui_set_settings_lock(1);
  host_parental = (struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG,
    .hours = {0, UI_PIN_HOURS_FROM, UI_PIN_HOURS_UNTIL}};
  host_blocked_count = 0;
  ui_set_parental(&host_parental);
  show_parental_channels();
  ui_set_recording_handler(note_recording_action);
  check_pin_time_pages(display, directory);
  check_pin_time_lock();
  check_recording_resumes();
  ui_set_recording_handler(apply_recording_action);
  ui_parental_relock();
  host_parental = (struct ui_parental){0};
  ui_set_parental(&host_parental);
  host_parental_channels_shown = 0;
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  ui_set_settings_handlers(&(struct ui_settings_handlers){0});
  load_samples();
  go_to_rail(RAIL_LIVE);
}

static void note_keep_deleted(int keep) {
  saved_keep_deleted = keep;
}

static void count_deletes(enum ui_recording_action action, int index) {
  expect(!sample_recordings[index].protected && !sample_recordings[index].recording_now,
    "disk space: protected and running recordings stay");
  moved_recordings += action == UI_RECORDING_DELETE;
  removed_recordings += action == UI_RECORDING_DELETE_NOW;
}

static void check_delete_all_answers(lv_display_t *display, const char *directory, int takes) {
  char question[UI_LONG_TEXT];
  press(UI_KEY_RED, 1);
  snprintf(question, sizeof question, "%d recordings move to Deleted. Protected ones stay.", takes);
  expect(words_shown(question), "disk space: the question counts the recordings");
  capture(display, directory, "ste-delete-all-keep-on");
  press(UI_KEY_OK, 1);
  expect(!ui_confirm_open() && !moved_recordings, "disk space: Cancel is the first choice");
  press(UI_KEY_RED, 1);
  press(UI_KEY_NETFLIX, 1);
  expect(ui_confirm_open(), "disk space: a remote button leaves the question open");
  press(UI_KEY_BACK, 1);
  expect(!ui_confirm_open(), "disk space: Back closes the question");
  press(UI_KEY_RED, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(moved_recordings == takes && !removed_recordings, "disk space: with no PIN, all move");
  press(UI_KEY_OK, 1);
  expect(!saved_keep_deleted, "disk space: OK turns Keep deleted off");
  press(UI_KEY_RIGHT, 1);
  expect(!saved_keep_deleted, "disk space: Right leaves the switch alone");
  press(UI_KEY_RED, 1);
  snprintf(question, sizeof question, "%d recordings. Protected ones stay. This can’t be undone.",
    takes);
  expect(words_shown(question), "disk space: with Keep off, the question says it can't be undone");
  capture(display, directory, "stf-delete-all-keep-off");
  host_lock_set("1234");
  ui_set_settings_lock(1);
  ui_settings_mark_unlocked();
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(ui_pin_showing() && !removed_recordings, "disk space: a set PIN is asked for");
  capture(display, directory, "stg-delete-all-pin");
  press(UI_KEY_BACK, 1);
  expect(!removed_recordings, "disk space: no PIN, no delete");
}

static void check_delete_all_with_pin(int takes) {
  press(UI_KEY_RED, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  type_pin("1234");
  expect(removed_recordings == takes, "disk space: the PIN deletes every file");
  ui_set_settings_lock(0);
}

static void capture_disk_space(lv_display_t *display, const char *directory) {
  const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&lock);
  ui_set_settings_handlers(&(struct ui_settings_handlers){.set_keep_deleted = note_keep_deleted});
  ui_set_recording_handler(count_deletes);
  ui_set_keep_deleted(1);
  load_samples();
  struct ui_status status = sample_status();
  status.disk_free_gb = 907;
  status.disk_total_gb = 983;
  ui_update(&status);
  int takes = 0;
  for (int i = 0; i < sample_recording_count; i++) {
    takes += !sample_recordings[i].protected && !sample_recordings[i].recording_now;
  }
  open_settings_group(SETTINGS_RECORDINGS);
  focus_settings_row(ROW_DISK_SPACE);
  expect(text_shown(lv_screen_active(), "907GB free"), "disk space: the row shows the free space");
  capture(display, directory, "sta-recordings-group");
  press(UI_KEY_OK, 1);
  expect_page_title("Disk space");
  focus_settings_row(ROW_KEEP_DELETED);
  expect_hint("Back", "Recordings");
  capture(display, directory, "stb-disk-space");
  capture_help(display, directory, "stbh-help-disk-space");
  check_delete_all_answers(display, directory, takes);
  check_delete_all_with_pin(takes);
  ui_set_keep_deleted(1);
  ui_set_recording_handler(apply_recording_action);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  ui_set_settings_handlers(&(struct ui_settings_handlers){0});
}

static void capture_moved_pages(lv_display_t *display, const char *directory) {
  open_settings_group(SETTINGS_SYSTEM);
  focus_settings_row(ROW_RESTART_AND_RESET);
  capture(display, directory, "sua-system");
  show_button_channels(5);
  open_settings_group(SETTINGS_CHANNELS);
  focus_settings_row(ROW_RADIO);
  expect(text_shown(lv_screen_active(), "In the menu"), "radio page: the row says In the menu");
  capture(display, directory, "sub-channels");
  press(UI_KEY_OK, 1);
  expect_page_title("Radio");
  capture(display, directory, "suc-radio");
  load_samples();
  open_settings_group(SETTINGS_PICTURE_AND_SOUND);
  capture(display, directory, "sud-picture-and-sound");
  open_settings_row(ROW_PICTURE, "Picture");
  capture(display, directory, "sue-picture");
  press(UI_KEY_BACK, 1);
  open_settings_row(ROW_SOUND, "Sound");
  capture(display, directory, "suf-sound");
  go_to_rail(RAIL_LIVE);
}

static void check_reset_from_settings(lv_display_t *display, const char *directory) {
  const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&lock);
  ui_set_reset_handlers(&(struct ui_reset_handlers){host_reset_start, host_reset_answer});
  host_lock_set("1234");
  ui_set_settings_lock(1);
  reset_starts = 0;
  focus_settings_group(SETTINGS_SYSTEM);
  press(UI_KEY_OK, 1);
  type_pin("1234");
  open_settings_row(ROW_RESTART_AND_RESET, "Restart and reset");
  capture(display, directory, "sva-restart-and-reset");
  open_settings_row(ROW_RESET, "Reset settings?");
  expect_hint("Back", "Restart and reset");
  capture(display, directory, "svb-reset-first");
  press(UI_KEY_OK, 1);
  expect_page_title("Restart and reset");
  open_settings_row(ROW_RESET, "Reset settings?");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(ui_pin_showing(), "reset: the PIN is asked for with Settings unlocked");
  capture(display, directory, "svc-reset-pin");
  type_pin("1234");
  expect_page_title("Reset settings now?");
  capture(display, directory, "svd-reset-second");
  press(UI_KEY_BACK, 1);
  open_settings_row(ROW_RESET, "Reset settings?");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(ui_pin_showing(), "reset: a new visit asks for the PIN again");
  press(UI_KEY_BACK, 1);
  expect(!reset_starts, "reset: nothing starts without the second answer");
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  ui_set_reset_handlers(&(struct ui_reset_handlers){0});
  go_to_rail(RAIL_LIVE);
}

#include "polish-checks.h"

static void capture_settings_run(lv_display_t *display, const char *directory) {
  ui_set_clock_24_hour(0);
  check_reset_from_settings(display, directory);
  capture_moved_pages(display, directory);
  capture_disk_space(display, directory);
  capture_pin_times(display, directory);
  capture_remote_buttons(display, directory);
  check_polish(display, directory);
}
