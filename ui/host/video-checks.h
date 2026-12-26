enum video_kind { VIDEO_FILM, VIDEO_SONG };

static void open_file_late(enum video_kind kind) {
  run_for(700);
  ui_media_set_facts(&(struct ui_media_facts){.title = "", .artist = "", .album = "",
    .kind = kind == VIDEO_FILM ? UI_MEDIA_KIND_VIDEO : UI_MEDIA_KIND_MUSIC, .seconds = 2840});
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(4, 2840);
  run_for(8000);
}

static int clear_percent(void) {
  int clear = 0;
  for (int i = 0; i < WIDTH * HEIGHT; i++) clear += !(box_layer[i] >> 24);
  return (int)((int64_t)clear * 100 / (WIDTH * HEIGHT));
}

static void expect_picture(const char *what) {
  const int clear = clear_percent();
  if (clear >= 98) return;
  fprintf(stderr, "FAIL the menu layer covers the picture: %s, %d%% is clear\n", what, clear);
  failures++;
}

static void expect_no_picture(const char *what) {
  const int clear = clear_percent();
  if (!clear) return;
  fprintf(stderr, "FAIL the picture shows through: %s, %d%% is clear\n", what, clear);
  failures++;
}

static void open_media_place(int place) {
  open_your_media();
  press_media(UI_KEY_DOWN, place);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  run_for(500);
}

static void stop_film(void) {
  ui_handle_key(UI_KEY_STOP);
  run_for(500);
  expect_no_picture("the list after a stop");
}

static void check_films_of_places(void) {
  static const char *const names[] = {"a film from a stick", "a film from a home device"};
  for (int place = 0; place < 2; place++) {
    open_media_place(place);
    expect_no_picture("the list of files");
    press_media(UI_KEY_DOWN, 4);
    ui_handle_key(UI_KEY_OK);
    expect(ui_watching(), names[place]);
    open_file_late(VIDEO_FILM);
    expect_picture(names[place]);
    ui_handle_key(UI_KEY_OK);
    run_for(500);
    ui_player_update(UI_PLAYER_PLAYING, "");
    run_for(8000);
    expect_picture("a film after a pause");
    stop_film();
    ui_handle_key(UI_KEY_UP);
    ui_handle_key(UI_KEY_OK);
    expect(ui_media_sheet_open(), "video: a half-watched film asks");
    ui_handle_key(UI_KEY_OK);
    expect(media_played.from_seconds == 1750, "video: Continue continues");
    open_file_late(VIDEO_FILM);
    expect_picture("a film that continues");
    stop_film();
  }
}

static void check_films_after_other_files(void) {
  play_whole_folder("Music/Low Tide");
  open_file_late(VIDEO_SONG);
  expect_no_picture("a song");
  stop_film();
  open_media_place(0);
  press_media(UI_KEY_DOWN, 4);
  ui_handle_key(UI_KEY_OK);
  open_file_late(VIDEO_FILM);
  expect_picture("a film after a song");
  stop_film();
  open_media_place(0);
  press_media(UI_KEY_DOWN, 2);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  answer_media_pictures();
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  answer_media_pictures();
  expect(ui_slideshow_showing(), "video: a photo shows");
  run_for(500);
  expect_no_picture("a photo");
  ui_handle_key(UI_KEY_BACK);
  open_media_place(0);
  press_media(UI_KEY_DOWN, 4);
  ui_handle_key(UI_KEY_OK);
  open_file_late(VIDEO_FILM);
  expect_picture("a film after a photo");
  stop_film();
}

static void check_play_all_films(void) {
  static const struct ui_media_item files[] = {
    MEDIA_TRACK("Zero.mp3", 100), MEDIA_VIDEO("One.mp4", 100), MEDIA_VIDEO("Two.mp4", 200),
    MEDIA_TRACK("Three.mp3", 100),
  };
  static const struct ui_media_list films = {.items = files + 1, .count = 2};
  play_whole_folder(NULL);
  ui_media_set_list(media_list_request, &films);
  open_file_late(VIDEO_FILM);
  expect_picture("the first film of Play all");
  ui_media_ended(UI_MEDIA_END_FINISHED, "");
  expect(ui_watching(), "video: Play all goes on");
  open_file_late(VIDEO_FILM);
  expect_picture("the second film of Play all");
  stop_film();
}

static void check_film_after_pin(lv_display_t *display) {
  const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&lock);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG});
  ui_parental_relock();
  open_media_place(0);
  press_media(UI_KEY_DOWN, 4);
  ui_handle_key(UI_KEY_OK);
  run_for(500);
  expect(ui_lock_screen_showing(), "video: a film waits for the PIN");
  type_media_pin(display);
  open_file_late(VIDEO_FILM);
  expect_picture("a film after the PIN");
  stop_film();
  ui_set_parental(&(struct ui_parental){0});
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
}

static void play_stream(int number, const char *id) {
  tune_number(number);
  show_stream(id, UI_STREAM_CONNECTING, "");
  run_for(700);
  show_stream(id, UI_STREAM_PLAYING, "");
  run_for(8000);
}

static void check_streams_and_films(void) {
  load_stream_samples(0);
  play_stream(900, STREAM_UUID(90));
  expect_no_picture("a radio stream");
  play_stream(800, STREAM_UUID(80));
  expect_picture("a TV stream after a radio stream");
  ui_stop_live();
  show_stream("", UI_STREAM_NONE, "");
  open_media_place(0);
  press_media(UI_KEY_DOWN, 4);
  ui_handle_key(UI_KEY_OK);
  open_file_late(VIDEO_FILM);
  expect_picture("a film after a TV stream");
  play_stream(900, STREAM_UUID(90));
  expect_no_picture("a radio stream after a film");
  ui_stop_live();
  show_stream("", UI_STREAM_NONE, "");
  tune_number(2);
  run_for(8000);
  expect_picture("live TV");
  ui_handle_key(UI_KEY_BACK);
  open_media_place(0);
  press_media(UI_KEY_DOWN, 4);
  ui_handle_key(UI_KEY_OK);
  open_file_late(VIDEO_FILM);
  expect_picture("a film with live TV behind the menu");
  stop_film();
  ui_watch_recording(0, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(8000);
  expect_picture("a recording");
  ui_handle_key(UI_KEY_STOP);
}

static int check_picture_shows(lv_display_t *display) {
  prepare_media();
  set_media_places(1, 1, 1, 1);
  check_films_of_places();
  check_films_after_other_files();
  check_play_all_films();
  check_film_after_pin(display);
  check_streams_and_films();
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  ui_show_home();
  load_samples();
  return failures;
}
