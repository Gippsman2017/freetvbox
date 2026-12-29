#define INTERRUPTED_WATCHED 10
#define INTERRUPTED_OTHER 7
#define NUMBER_ENTRY_WAIT_MS 5000

static void rest_on_live_list(void) {
  ui_stop_playing();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}

static void stand_by_and_wake(void) {
  ui_leave_for_standby();
  fake_ms += 60000;
  ui_show_home();
}

static void check_number_before_standby(void) {
  rest_on_live_list();
  ui_handle_key(UI_KEY_DIGIT_2);
  stand_by_and_wake();
  run_for(NUMBER_ENTRY_WAIT_MS);
  expect(!ui_watching(), "interrupted: a number typed on the menu before standby opens no channel");
  rest_on_live_list();
  ui_watch_recording(0, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_handle_key(UI_KEY_DIGIT_2);
  stand_by_and_wake();
  run_for(NUMBER_ENTRY_WAIT_MS);
  expect(!ui_watching(),
    "interrupted: a number typed over a recording before standby opens no channel");
}

static void check_number_before_phone_play(void) {
  rest_on_live_list();
  ui_handle_key(UI_KEY_DIGIT_2);
  ui_watch_channel(INTERRUPTED_OTHER);
  run_for(NUMBER_ENTRY_WAIT_MS);
  expect(ui_watched_channel_number() == INTERRUPTED_OTHER,
    "interrupted: a channel from the phone stays after a number was typed");
}

static void check_phone_play_over_welcome_video(void) {
  rest_on_live_list();
  ui_welcome_play();
  ui_watch_channel(INTERRUPTED_OTHER);
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect(ui_watching() && !ui_welcome_playing(),
    "interrupted: a channel from the phone ends the welcome video");
  ui_handle_key(UI_KEY_CHANNEL_UP);
  expect(ui_watched_channel_number() != INTERRUPTED_OTHER,
    "interrupted: the remote changes the channel after the welcome video");
}

static void ignore_confirmed(void) {
  expect(0, "interrupted: an old question is not answered");
}

static void open_slideshow_on_stick(void) {
  prepare_media();
  set_media_places(1, 1, 0, 0);
  open_media_stick();
  press_media(UI_KEY_DOWN, 2);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  answer_media_pictures();
  ui_handle_key(UI_KEY_OK);
  answer_media_pictures();
}

static void check_channel_over_slideshow(void) {
  rest_on_live_list();
  open_slideshow_on_stick();
  expect(ui_slideshow_showing(), "interrupted: the slideshow shows");
  ui_watch_channel(INTERRUPTED_OTHER);
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect(ui_watching() && !ui_slideshow_showing(),
    "interrupted: a channel from a reminder or the phone closes the slideshow");
}

static void check_channel_over_question(void) {
  rest_on_live_list();
  ui_confirm_show(&(struct ui_confirm){.title = "Remove this stream?", .detail = "",
    .action = "Remove", .confirmed = ignore_confirmed});
  ui_watch_channel(INTERRUPTED_OTHER);
  expect(ui_watching() && !ui_confirm_open(),
    "interrupted: a channel from the phone closes a question of the menu");
  rest_on_live_list();
  show_many_voice_results();
  ui_watch_channel(INTERRUPTED_OTHER);
  expect(ui_watching() && !ui_voice_showing_results(),
    "interrupted: a channel from the phone closes the voice results");
}

static void check_questions_after_standby(void) {
  rest_on_live_list();
  ui_show_live_record_clash(&(struct ui_live_record_clash){.channel_number = 10,
    .title = "Gogglebox Australia", .channel = "10 HD", .tuners = 3});
  stand_by_and_wake();
  expect(!ui_live_record_open(), "interrupted: a recording question does not outlast standby");
  ui_extra_time_open(&(struct ui_extra_time_request){.detail = "ABC News", .confirm = "Record"});
  stand_by_and_wake();
  expect(!ui_extra_time_showing(), "interrupted: Extra time does not outlast standby");
  show_many_voice_results();
  stand_by_and_wake();
  expect(!ui_voice_showing_results(), "interrupted: voice results do not outlast standby");
}

static void note_live_recording_order(int channel_number, int minutes) {
  (void)channel_number, (void)minutes;
  guide_actions++;
}

static void check_recording_through_standby(void) {
  rest_on_live_list();
  const int before = guide_actions;
  const int scheduled_before = sample_scheduled_count;
  ui_set_live_record_handlers(note_live_recording_order, NULL);
  sample_recordings[0].recording_now = 1;
  ui_set_recordings(sample_recordings, sample_recording_count);
  ui_watch_channel(INTERRUPTED_WATCHED);
  ui_player_update(UI_PLAYER_PLAYING, "");
  stand_by_and_wake();
  ui_watch_recording(0, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  stand_by_and_wake();
  expect(!ui_watching(), "interrupted: standby ends the picture");
  expect(sample_recordings[0].recording_now && guide_actions == before &&
    sample_scheduled_count == scheduled_before,
    "interrupted: a recording in progress goes on through standby");
  sample_recordings[0].recording_now = 0;
  ui_set_recordings(sample_recordings, sample_recording_count);
  ui_set_live_record_handlers(NULL, NULL);
}

static void check_search_result_after_list_change(void) {
  rest_on_live_list();
  const int last = sample_recording_count - 1;
  char wanted[UI_TEXT];
  snprintf(wanted, sizeof wanted, "%s", sample_recordings[last].uuid);
  struct ui_voice_result result = {.recording = last, .kind = UI_VOICE_RESULT_PROGRAMME};
  snprintf(result.title, sizeof result.title, "%s", sample_recordings[last].title);
  ui_open_search();
  ui_search_show_results("x", &result, 1);
  ui_search_submit();
  ui_set_recordings(sample_recordings + 1, sample_recording_count - 1);
  ui_handle_key(UI_KEY_OK);
  if (!ui_watching()) ui_handle_key(UI_KEY_OK);
  struct ui_now_playing now;
  ui_now_playing(&now);
  expect(!strcmp(now.recording_uuid, wanted),
    "interrupted: a search result plays its own recording after another one is deleted");
  rest_on_live_list();
  ui_set_recordings(sample_recordings, sample_recording_count);
  ui_open_search();
  ui_search_show_results("x", &result, 1);
  ui_search_submit();
  ui_set_recordings(sample_recordings, last);
  ui_handle_key(UI_KEY_OK);
  expect(!ui_watching() && words_shown("That recording is no longer in Recordings"),
    "interrupted: a search result says that its recording is gone");
  load_samples();
}

static int lock_played_index;

static void note_lock_play(enum ui_recording_action action, int index) {
  lock_played_index = index;
  (void)action;
}

static void type_lock_pin(void) {
  ui_handle_key(UI_KEY_OK);
  for (int digit = 1; digit <= 4; digit++) ui_handle_key(UI_KEY_DIGIT_0 + digit);
  finish_pin_check();
}

static void open_locked_recording(int index) {
  rest_on_live_list();
  sample_recordings[index].blocked = 1;
  ui_set_recordings(sample_recordings, sample_recording_count);
  lock_played_index = -1;
  ui_watch_recording(index, UI_RECORDING_PLAY);
  expect(ui_lock_screen_showing() && lock_played_index < 0,
    "interrupted: a blocked recording waits for the PIN");
}

static void check_locked_recording_after_list_change(void) {
  const struct ui_parental controls = {.pin_set = 1, .limit = UI_LIMIT_PG};
  const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&lock);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  ui_set_parental(&controls);
  ui_set_recording_handler(note_lock_play);
  open_locked_recording(2);
  ui_set_recordings(sample_recordings + 1, sample_recording_count - 1);
  type_lock_pin();
  expect(lock_played_index == 1,
    "interrupted: the PIN plays the chosen recording after another one is deleted");
  open_locked_recording(2);
  ui_set_recordings(sample_recordings, 2);
  expect(!ui_watching() && !ui_lock_screen_showing(),
    "interrupted: the lock screen closes when its recording is deleted");
  rest_on_live_list();
  ui_set_recording_handler(apply_recording_action);
  ui_set_parental(&(struct ui_parental){0});
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  load_samples();
}

static char saved_priority[PRIORITY_SERIES + 1][UI_TEXT];
static int saved_priority_count;

static void keep_priority(const char (*order)[UI_TEXT], int count) {
  saved_priority_count = count;
  memcpy(saved_priority, order, sizeof saved_priority[0] * (size_t)LV_MIN(count, PRIORITY_SERIES + 1));
}

static void check_priority_after_series_change(void) {
  rest_on_live_list();
  ui_set_priority_handler(keep_priority);
  load_priority_schedule();
  ui_open_place(UI_PLACE_SCHEDULED);
  press(UI_KEY_GREEN, 1);
  memmove(&sample_series[0], &sample_series[1],
    sizeof sample_series[0] * (size_t)(sample_series_count - 1));
  sample_series_count--;
  publish_schedule();
  press(UI_KEY_OK, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(saved_priority_count == PRIORITY_SERIES,
    "interrupted: the priority list drops the deleted series only");
  expect(!strcmp(saved_priority[0], "01") && !strcmp(saved_priority[1], UI_PRIORITY_ONE_OFFS) &&
    !strcmp(saved_priority[2], "02"),
    "interrupted: the other series keep their order after one is deleted");
  press(UI_KEY_GREEN, 1);
  ui_set_priority_handler(note_priority);
  load_samples();
}

static void check_computer_question_after_list_change(void) {
  const struct ui_computer listed[] = {
    {"a1b2c3d4e5f6a7b8", "Study Mac", ""}, {"0f1e2d3c4b5a6978", "Kitchen Mac", ""},
  };
  rest_on_live_list();
  ui_set_settings_handlers(&(struct ui_settings_handlers){
    .remove_computer = note_computer_removed});
  removed_computer[0] = 0;
  ui_set_computers(listed, 2);
  open_settings_group(SETTINGS_NETWORK);
  focus_settings_row(ROW_COMPUTERS);
  press(UI_KEY_OK, 1);
  press(UI_KEY_RED, 1);
  expect_page_title("Remove this computer?");
  ui_set_computers(listed + 1, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(!removed_computer[0], "interrupted: a computer that was not asked about stays");
  ui_set_computers(listed, 0);
  ui_set_settings_handlers(&(struct ui_settings_handlers){0});
}

static void check_game_load_before_standby(void) {
  rest_on_live_list();
  use_page_games(1);
  sprite_board.ready_held = 1;
  ui_games_play_built_in(SNAKE_SPRITES_GAME);
  run_for(100);
  expect(ui_game_load_showing(), "interrupted: the game loads");
  stand_by_and_wake();
  release_sprite_board_ready();
  run_for(PAGE_LOAD_LIMIT_MS);
  expect(!game_frames_cover_pages(),
    "interrupted: a game that was loading at standby does not play after the wake");
  ui_game_quit();
  use_page_games(0);
}

static void check_interrupted(void) {
  load_samples();
  check_number_before_standby();
  check_number_before_phone_play();
  check_phone_play_over_welcome_video();
  check_channel_over_slideshow();
  check_channel_over_question();
  check_questions_after_standby();
  check_recording_through_standby();
  check_search_result_after_list_change();
  check_locked_recording_after_list_change();
  check_priority_after_series_change();
  check_computer_question_after_list_change();
  check_game_load_before_standby();
  rest_on_live_list();
}
