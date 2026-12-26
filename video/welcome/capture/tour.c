#define TOUR_FRAME_MS 40

static FILE *tour_frames;
static FILE *tour_keys;
static int tour_clip_ms;
static uint8_t *tour_pictures[3];

static void tour_open(const char *directory, const char *scene) {
  char command[1024];
  snprintf(command, sizeof command,
    "ffmpeg -hide_banner -loglevel error -y -f rawvideo -pix_fmt bgra -s %dx%d -framerate 25 -i - "
    "-c:v libx264 -preset veryfast -crf 12 -pix_fmt yuv420p '%s/%s.mp4'", WIDTH, HEIGHT, directory, scene);
  tour_frames = popen(command, "w");
  char path[512];
  snprintf(path, sizeof path, "%s/%s.keys", directory, scene);
  tour_keys = fopen(path, "w");
  tour_clip_ms = 0;
  if (!tour_frames || !tour_keys) {
    fprintf(stderr, "cannot open the %s clip\n", scene);
    exit(1);
  }
}

static void tour_until(int clip_ms) {
  while (tour_clip_ms < clip_ms) {
    run_for(TOUR_FRAME_MS);
    publish_recordings();
    lv_refr_now(lv_display_get_default());
    fwrite(composed_frame(), 4, (size_t)(WIDTH * HEIGHT), tour_frames);
    tour_clip_ms += TOUR_FRAME_MS;
  }
}

static void tour_close(int clip_ms) {
  tour_until(clip_ms);
  pclose(tour_frames);
  fclose(tour_keys);
}

static void tour_tap(int at_ms, enum ui_key key, const char *badge) {
  tour_until(at_ms);
  ui_handle_key(key);
  publish_recordings();
  if (badge) fprintf(tour_keys, "%d %s\n", tour_clip_ms, badge);
}

static void tour_taps(int at_ms, int step_ms, enum ui_key key, const char *badge, int times) {
  for (int i = 0; i < times; i++) tour_tap(at_ms + i * step_ms, key, badge);
}

static uint8_t *tour_picture(const char *path) {
  FILE *file = fopen(path, "rb");
  uint8_t *pixels = malloc(FRAME_PIXELS * 3);
  if (!file || !pixels || fread(pixels, 3, FRAME_PIXELS, file) != FRAME_PIXELS) {
    fprintf(stderr, "cannot read %s\n", path);
    exit(1);
  }
  fclose(file);
  return pixels;
}

static void tour_load_pictures(const char *samples) {
  static const char *const names[] = {"hills", "coast", "kitchen"};
  for (int i = 0; i < 3; i++) {
    char path[512];
    snprintf(path, sizeof path, "%s/tv-%s.rgb", samples, names[i]);
    tour_pictures[i] = tour_picture(path);
  }
  preview_frame = tour_pictures[0];
}

static void tour_show_picture(int index) {
  preview_frame = tour_pictures[index];
}

static void tour_load_recordings(void) {
  sample_recording_count = 0;
  add_recording("Evening News", "", "Harbour TV", 20 * 60, 30 * 60, 0, 0);
  add_recording("The Big Reno", "Episode 8 of Season 4", "Metro HD", DAY + HOUR, 4575, 0, 0);
  add_recording("The Big Reno", "Episode 7 of Season 4", "Metro HD", 8 * DAY, 4560, 1421, 0);
  add_recording("The Big Reno", "Episode 6 of Season 4", "Metro HD", 15 * DAY, 4575, 0, 1);
  add_recording("The Big Reno", "Episode 5 of Season 4", "Metro HD", 22 * DAY, 4575, 0, 1);
  add_recording("The Big Reno", "Episode 4 of Season 4", "Metro HD", 29 * DAY, 4500, 0, 1);
  add_recording("Garden Patch", "Summer planting", "Harbour TV", 2 * DAY, 1800, 0, 0);
  add_recording("Puddle Jumpers", "The Raft", "Little Harbour", 3 * DAY, 420, 0, 0);
  add_recording("Puddle Jumpers", "The Kite", "Little Harbour", 4 * DAY, 420, 0, 1);
  add_recording("Puddle Jumpers", "Rainy Day", "Little Harbour", 5 * DAY, 420, 0, 1);
  add_recording("Rail Journeys", "The Ghan", "Worldview HD", 4 * DAY + HOUR, 3600, 0, 0);
  add_recording("Kitchen Rivals", "Grand Final", "Channel One HD", 6 * DAY + HOUR, 5400, 0, 0);
  add_recording("Hard Questions", "Episode 11", "Harbour TV", 12 * DAY, 1800, 0, 1);
  ui_set_recordings(sample_recordings, sample_recording_count);
}

static void tour_load_schedule(void) {
  sample_scheduled_count = 0;
  sample_series_count = 0;
  add_series("a0", "Garden Patch", "Harbour TV");
  add_series("b0", "The Big Reno", "Metro HD");
  add_scheduled("", "Evening News", "", "Harbour TV", -20 * 60, 30 * 60);
  add_scheduled("a0", "Garden Patch", "", "Harbour TV", DAY + 28 * 60, 30 * 60);
  add_scheduled("b0", "The Big Reno", "Episode 9 of Season 4", "Metro HD", DAY - 2 * 60, 4500);
  publish_schedule();
}

static struct ui_status tour_status;

static void tour_set_status(void) {
  tour_status = sample_status();
  snprintf(tour_status.version, sizeof tour_status.version, "0.59.0");
  snprintf(tour_status.network.ssid, sizeof tour_status.network.ssid, "Home");
  snprintf(tour_status.network.wifi_ssid, sizeof tour_status.network.wifi_ssid, "Home");
  snprintf(tour_status.address, sizeof tour_status.address, "192.168.1.23");
  snprintf(tour_status.network.address, sizeof tour_status.network.address, "192.168.1.23");
}

static void tour_load_samples(const char *samples) {
  tour_set_status();
  ui_set_channels(tour_live_channels, (int)(sizeof tour_live_channels / sizeof tour_live_channels[0]));
  tour_load_recordings();
  tour_load_schedule();
  ui_update(&tour_status);
  build_sample_guide();
  ui_set_guide(&sample_guide);
  ui_set_guide_marks(NULL, 0);
  int missing = load_sample_picture(samples);
  for (int i = 0; i < IMAGERY_LOGOS; i++) missing |= load_sample_logo(samples, i);
  if (missing) exit(1);
  ui_set_programme_handler(note_programme_request);
  ui_set_online_info(1, 1);
  ui_set_channel_logos(imagery_logos, IMAGERY_LOGOS);
  tour_load_pictures(samples);
}

static void tour_answer_details(void) {
  if (!imagery_requested_event) return;
  const struct ui_programme_details details = {
    imagery_requested_event, "Episode 9 of Season 4", imagery_picture, NULL, 1,
  };
  ui_set_programme_details(&details);
}

static void tour_welcome(const char *directory) {
  tour_open(directory, "welcome");
  ui_start_intro(0);
  tour_close(TOUR_WELCOME_MS);
}

static void tour_menu(const char *directory) {
  tour_open(directory, "menu");
  const int line0 = TOUR_MENU_LINE0_MS;
  tour_taps(line0 + 1900, 500, UI_KEY_DOWN, "Down", 2);
  tour_taps(line0 + 3100, 450, UI_KEY_UP, "Up", 2);
  tour_tap(line0 + 4300, UI_KEY_OK, "OK");
  tour_tap(TOUR_MENU_LINE1_MS + 500, UI_KEY_BACK, "Back");
  tour_close(TOUR_MENU_MS);
}

static void tour_live(const char *directory) {
  tour_open(directory, "live");
  tour_tap(TOUR_LIVE_LINE0_MS + 200, UI_KEY_RIGHT, "Right");
  tour_taps(TOUR_LIVE_LINE0_MS + 1300, 500, UI_KEY_DOWN, "Down", 3);
  tour_tap(TOUR_LIVE_LINE0_MS + 3200, UI_KEY_UP, "Up");
  tour_tap(TOUR_LIVE_LINE0_MS + 3900, UI_KEY_OK, "OK");
  tour_show_picture(1);
  tour_until(TOUR_LIVE_LINE0_MS + 4700);
  ui_player_update(UI_PLAYER_PLAYING, "");
  tour_tap(TOUR_LIVE_LINE1_MS + 1100, UI_KEY_UP, "Up");
  tour_until(TOUR_LIVE_LINE1_MS + 1500);
  tour_show_picture(0);
  ui_player_update(UI_PLAYER_PLAYING, "");
  tour_tap(TOUR_LIVE_LINE1_MS + 2300, UI_KEY_CHANNEL_UP, "Ch +");
  tour_until(TOUR_LIVE_LINE1_MS + 2700);
  tour_show_picture(2);
  ui_player_update(UI_PLAYER_PLAYING, "");
  tour_tap(TOUR_LIVE_LINE2_MS + 500, UI_KEY_PLAY_PAUSE, "Pause");
  struct ui_timeshift timeshift = {1, 1, 1, 1, 0, 600};
  ui_player_update(UI_PLAYER_PAUSED, "");
  ui_player_set_timeshift(&timeshift);
  for (int second = 1; second <= 2; second++) {
    tour_until(TOUR_LIVE_LINE2_MS + 500 + second * 1000);
    timeshift.behind_seconds = second;
    ui_player_set_timeshift(&timeshift);
  }
  tour_tap(TOUR_LIVE_LINE2_MS + 2700, UI_KEY_PLAY_PAUSE, "Play");
  timeshift.paused = 0;
  timeshift.behind_seconds = 3;
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_timeshift(&timeshift);
  tour_close(TOUR_LIVE_MS);
}

static void tour_guide(const char *directory) {
  tour_open(directory, "guide");
  tour_tap(150, UI_KEY_BACK, "Back");
  tour_tap(TOUR_GUIDE_LINE0_MS - 200, UI_KEY_LEFT, "Left");
  tour_tap(TOUR_GUIDE_LINE0_MS + 300, UI_KEY_DOWN, "Down");
  tour_tap(TOUR_GUIDE_LINE0_MS + 800, UI_KEY_RIGHT, "Right");
  tour_taps(TOUR_GUIDE_LINE0_MS + 2000, 400, UI_KEY_RIGHT, "Right", 2);
  tour_tap(TOUR_GUIDE_LINE0_MS + 2900, UI_KEY_DOWN, "Down");
  tour_tap(TOUR_GUIDE_LINE0_MS + 3700, UI_KEY_OK, "OK");
  tour_until(TOUR_GUIDE_LINE0_MS + 4300);
  tour_answer_details();
  tour_until(TOUR_GUIDE_LINE0_MS + 4900);
  tour_answer_details();
  tour_tap(TOUR_GUIDE_LINE1_MS + 1700, UI_KEY_RIGHT, "Right");
  tour_tap(TOUR_GUIDE_LINE1_MS + 2400, UI_KEY_OK, "OK");
  tour_tap(TOUR_GUIDE_LINE1_MS + 3300, UI_KEY_OK, "OK");
  tour_close(TOUR_GUIDE_MS);
}

static void tour_recordings(const char *directory) {
  tour_open(directory, "recordings");
  tour_tap(150, UI_KEY_BACK, "Back");
  tour_tap(500, UI_KEY_BACK, "Back");
  tour_tap(TOUR_RECORDINGS_LINE0_MS + 300, UI_KEY_DOWN, "Down");
  tour_tap(TOUR_RECORDINGS_LINE0_MS + 900, UI_KEY_RIGHT, "Right");
  tour_tap(TOUR_RECORDINGS_LINE0_MS + 1900, UI_KEY_DOWN, "Down");
  tour_tap(TOUR_RECORDINGS_LINE0_MS + 2700, UI_KEY_OK, "OK");
  tour_tap(TOUR_RECORDINGS_LINE1_MS + 200, UI_KEY_DOWN, "Down");
  tour_tap(TOUR_RECORDINGS_LINE1_MS + 900, UI_KEY_OK, "OK");
  tour_tap(TOUR_RECORDINGS_LINE1_MS + 3300, UI_KEY_OK, "OK");
  tour_show_picture(0);
  tour_until(TOUR_RECORDINGS_LINE1_MS + 3700);
  ui_player_update(UI_PLAYER_PLAYING, "");
  for (int second = 0; second < 4; second++) {
    ui_player_set_progress(1421 + second, 4560);
    tour_until(TOUR_RECORDINGS_LINE1_MS + 3700 + (second + 1) * 1000);
  }
  tour_close(TOUR_RECORDINGS_MS);
}

static void tour_keys_and_help(const char *directory) {
  tour_open(directory, "keys");
  tour_tap(150, UI_KEY_BACK, "Back");
  tour_tap(600, UI_KEY_BACK, "Back");
  tour_tap(TOUR_KEYS_LINE0_MS + 2600, UI_KEY_YELLOW, "yellow");
  tour_tap(TOUR_KEYS_LINE0_MS + 3700, UI_KEY_YELLOW, "yellow");
  tour_tap(TOUR_KEYS_LINE1_MS + 700, UI_KEY_BLUE, "blue");
  tour_tap(TOUR_KEYS_MS - 300, UI_KEY_OK, NULL);
  tour_close(TOUR_KEYS_MS);
}

static void tour_voice(const char *directory) {
  tour_open(directory, "voice");
  struct ui_bluetooth bluetooth = {.running = 1, .available = 1, .battery = 80,
    .result = UI_BLUETOOTH_RESULT_PAIRED, .paired = 1, .connected = 1};
  snprintf(bluetooth.name, sizeof bluetooth.name, "FTV");
  ui_set_bluetooth(&bluetooth);
  open_settings_group(SETTINGS_POWER_AND_REMOTE);
  focus_settings_row(ROW_BLUETOOTH);
  press(UI_KEY_OK, 1);
  tour_until(TOUR_VOICE_LINE1_MS);
  press(UI_KEY_EXIT, 1);
  tour_show_picture(1);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(6000);
  tour_until(TOUR_VOICE_LINE1_MS + 600);
  fprintf(tour_keys, "%d Mic\n", tour_clip_ms);
  static const int levels[] = {20, 55, 70, 40, 62, 75, 50, 30, 66, 45, 25, 10};
  for (int i = 0; i < 12; i++) {
    ui_voice_show(&(struct ui_voice_view){UI_VOICE_LISTENING, levels[i], 0, "", ""});
    tour_until(TOUR_VOICE_LINE1_MS + 800 + i * 200);
  }
  ui_voice_show(&(struct ui_voice_view){UI_VOICE_WORKING, 0, 0, "", ""});
  tour_until(TOUR_VOICE_LINE1_MS + 3900);
  const struct ui_voice_result results[] = {
    {"The Big Reno", "On now until 8:45pm \xc2\xb7 Metro HD", 0, -1, 9, PROGRAMME_RESULT},
    {"The Big Reno", "Tomorrow 7:30pm \xc2\xb7 Metro HD", 0, -1, 0, PROGRAMME_RESULT},
    {"The Big Reno", "Recorded Tuesday 8 December", 0, 1, 0, PROGRAMME_RESULT},
  };
  ui_voice_show_results("the big reno", results, 3);
  tour_close(TOUR_VOICE_MS);
  ui_voice_hide();
}

static void tour_settings(const char *directory) {
  go_to_rail(RAIL_LIVE);
  tour_open(directory, "settings");
  tour_taps(TOUR_SETTINGS_LINE0_MS + 200, 300, UI_KEY_DOWN, "Down", 3);
  tour_tap(TOUR_SETTINGS_LINE0_MS + 1300, UI_KEY_RIGHT, "Right");
  tour_taps(TOUR_SETTINGS_LINE0_MS + 2000, 400, UI_KEY_DOWN, "Down", 6);
  tour_taps(TOUR_SETTINGS_LINE1_MS + 100, 120, UI_KEY_UP, "Up", 6);
  tour_tap(TOUR_SETTINGS_LINE1_MS + 1300, UI_KEY_OK, "OK");
  tour_close(TOUR_SETTINGS_MS);
}

static void tour_web_app(const char *directory) {
  tour_open(directory, "web-app");
  tour_tap(TOUR_WEB_APP_LINE0_MS + 900, UI_KEY_BACK, "Back");
  tour_taps(TOUR_WEB_APP_LINE0_MS + 1800, 220, UI_KEY_DOWN, "Down", 5);
  tour_tap(TOUR_WEB_APP_LINE0_MS + 3000, UI_KEY_OK, "OK");
  tour_tap(TOUR_WEB_APP_LINE0_MS + 3800, UI_KEY_DOWN, "Down");
  tour_tap(TOUR_WEB_APP_LINE0_MS + 4300, UI_KEY_OK, "OK");
  tour_close(TOUR_WEB_APP_MS);
}

static int capture_welcome_tour(lv_display_t *display, const char *directory) {
  (void)display;
  const char *samples = getenv("FREETVBOX_WELCOME_TOUR");
  ui_set_games_menu(0);
  ui_web_app_set_address("192.168.1.23");
  tour_load_samples(samples);
  tour_welcome(directory);
  tour_menu(directory);
  tour_live(directory);
  tour_guide(directory);
  tour_recordings(directory);
  tour_keys_and_help(directory);
  tour_voice(directory);
  tour_settings(directory);
  tour_web_app(directory);
  return 0;
}
