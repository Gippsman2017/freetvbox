static int tempo_asked;
static int tempo_requests;

static void note_tempo(int percent) {
  tempo_asked = percent;
  tempo_requests++;
}

static int text_ends_shown(lv_obj_t *object, const char *end) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return 0;
  if (lv_obj_check_type(object, &lv_label_class)) {
    const char *text = lv_label_get_text(object);
    const size_t length = strlen(text);
    const size_t wanted = strlen(end);
    return length >= wanted && !strcmp(text + length - wanted, end);
  }
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    if (text_ends_shown(lv_obj_get_child(object, (int32_t)i), end)) return 1;
  }
  return 0;
}

static void expect_no_tempo(const char *what) {
  const int before = tempo_requests;
  ui_set_tempo_handler(note_tempo);
  ui_player_set_tempo_allowed(1);
  ui_handle_key(UI_KEY_GREEN);
  expect(tempo_requests == before && !text_shown(lv_screen_active(), "1.25× speed"), what);
  ui_player_set_tempo_allowed(0);
  ui_set_tempo_handler(NULL);
}

static void check_tempo_off(void) {
  const int before = tempo_requests;
  seek_start(1, 1210);
  ui_player_set_tempo_allowed(1);
  ui_handle_key(UI_KEY_GREEN);
  expect(tempo_requests == before && !text_shown(lv_screen_active(), "1.25× speed"),
    "speed: off, Green does nothing");
  ui_handle_key(UI_KEY_BLUE);
  expect(!text_starts_shown(lv_screen_active(), "Play faster"), "speed: off, Help has no line");
  expect(text_shown(lv_screen_active(), "Subtitles on or off"), "speed: off, Help is as before");
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_EXIT);
}

static void check_tempo_steps(lv_display_t *display, const char *directory) {
  static const struct {
    int percent;
    const char *text;
    const char *name;
  } steps[] = {
    {125, "1.25× speed", "sq-1-1.25x"}, {150, "1.5× speed", "sq-2-1.5x"},
    {175, "1.75× speed", "sq-3-1.75x"}, {100, "Normal speed", "sq-4-normal"},
  };
  for (int i = 0; i < 4; i++) {
    ui_handle_key(UI_KEY_GREEN);
    expect(tempo_asked == steps[i].percent, "speed: Green asks for the next speed");
    expect(text_shown(lv_screen_active(), steps[i].text), "speed: the banner names the speed");
    capture(display, directory, steps[i].name);
  }
}

static void check_tempo_stays(lv_display_t *display, const char *directory) {
  press(UI_KEY_GREEN, 2);
  const int asked = tempo_requests;
  ui_handle_key(UI_KEY_INFO);
  capture(display, directory, "sq-5-info");
  press(UI_KEY_FAST_FORWARD, 2);
  ui_handle_key(UI_KEY_GREEN);
  capture(display, directory, "sq-6-fast-forward");
  expect(tempo_requests == asked, "speed: Green does nothing in fast-forward");
  ui_handle_key(UI_KEY_OK);
  ui_handle_key(UI_KEY_RIGHT);
  ui_player_update(UI_PLAYER_PAUSED, "");
  ui_handle_key(UI_KEY_GREEN);
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect(tempo_requests == asked, "speed: it stays through fast-forward, a skip and a pause");
  settle(display);
  expect(text_ends_shown(lv_screen_active(), " · 1.5× speed"), "speed: Play shows it again");
  ui_handle_key(UI_KEY_BLUE);
  expect(ui_help_fits(), "speed: the Help page fits");
  capture(display, directory, "sq-7-help");
  ui_handle_key(UI_KEY_BACK);
  ui_player_set_tempo_allowed(0);
  expect(tempo_asked == 100 && text_shown(lv_screen_active(), "Normal speed"),
    "speed: it ends near the end of a running recording");
  ui_player_set_tempo_allowed(1);
  ui_handle_key(UI_KEY_GREEN);
  ui_player_end_tempo();
  expect(tempo_asked == 100 && text_shown(lv_screen_active(), "Normal speed"),
    "speed: a restart in place says that the speed is normal again");
  ui_handle_key(UI_KEY_GREEN);
  expect(tempo_asked == 125, "speed: and Green works after it");
  ui_player_set_tempo_allowed(0);
  const int ended = tempo_requests;
  ui_handle_key(UI_KEY_GREEN);
  expect(tempo_requests == ended, "speed: Green does nothing where the speed is not possible");
}

static void check_tempo_new_recording(void) {
  ui_player_set_tempo_allowed(1);
  ui_handle_key(UI_KEY_GREEN);
  seek_start(2, 100);
  ui_player_set_tempo_allowed(1);
  ui_handle_key(UI_KEY_INFO);
  expect(!text_ends_shown(lv_screen_active(), "× speed"),
    "speed: the next recording starts at normal speed");
  ui_handle_key(UI_KEY_GREEN);
  expect(tempo_asked == 125, "speed: and Green starts at 1.25x again");
  ui_handle_key(UI_KEY_EXIT);
}

static void check_tempo(lv_display_t *display, const char *directory) {
  check_tempo_off();
  ui_set_tempo_handler(note_tempo);
  seek_start(1, 1210);
  ui_player_set_tempo_allowed(1);
  check_tempo_steps(display, directory);
  check_tempo_stays(display, directory);
  check_tempo_new_recording();
  ui_set_tempo_handler(NULL);
}
