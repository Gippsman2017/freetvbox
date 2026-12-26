#define SEEK_LENGTH 3480
#define SEEK_SLOT_SECONDS 10
#define SEEK_FRAME_MS 20
#define SEEK_BAR_LEFT ui_px(309)
#define SEEK_BAR_WIDTH ui_px(664)
#define SEEK_MOTION_SECONDS 12
#define SEEK_KEPT_LIMIT 3

static enum ui_seek_picture_state seek_state = UI_SEEK_PICTURE_READY;
static int seek_delay_ms;
static uint32_t seek_asked_ms[SEEK_LENGTH / SEEK_SLOT_SECONDS + 1];
static int seek_asked[SEEK_LENGTH / SEEK_SLOT_SECONDS + 1];
static int seek_copies;

static uint32_t seek_slot_colour(int slot) {
  return 0xff000000U | (uint32_t)(40 + slot * 53 % 200) << 16 | (uint32_t)(40 + slot * 31 % 200) << 8 |
    (uint32_t)(40 + slot * 17 % 200);
}

static int seek_slot_loaded(int slot) {
  if (!seek_asked[slot]) seek_asked_ms[slot] = fake_ms;
  seek_asked[slot] = 1;
  return fake_ms - seek_asked_ms[slot] >= (uint32_t)seek_delay_ms;
}

static void seek_paint(uint32_t *out, int width, int height, int slot) {
  const uint32_t colour = seek_slot_colour(slot);
  for (int i = 0; i < width * height; i++) {
    const int x = i % width;
    const int y = i / width;
    const int sun = (x - width * 3 / 4) * (x - width * 3 / 4) + (y - height / 3) * (y - height / 3);
    const uint32_t sky = sun < height * height / 50 ? 0xffffd27a : 0xff2b5876;
    out[i] = y > height * 3 / 5 || abs(x - width / 2) < width / 12 ? colour : sky;
  }
}

static enum ui_seek_picture_state read_fake_seek_picture(int64_t time_ms, int width, int height,
  uint32_t *out, int64_t *shown_ms) {
  if (seek_state != UI_SEEK_PICTURE_READY) return seek_state;
  const int slot = (int)((time_ms / 1000 + SEEK_SLOT_SECONDS / 2) / SEEK_SLOT_SECONDS);
  if (!seek_slot_loaded(slot)) return UI_SEEK_PICTURE_LOADING;
  if (*shown_ms == slot * SEEK_SLOT_SECONDS * 1000) return UI_SEEK_PICTURE_READY;
  *shown_ms = slot * SEEK_SLOT_SECONDS * 1000;
  seek_copies++;
  seek_paint(out, width, height, slot);
  return UI_SEEK_PICTURE_READY;
}

static void prepare_fake_seek_picture(int64_t time_ms, int width, int height) {
  (void)width;
  (void)height;
  seek_slot_loaded((int)((time_ms / 1000 + SEEK_SLOT_SECONDS / 2) / SEEK_SLOT_SECONDS));
}

static void seek_forget(void) {
  memset(seek_asked, 0, sizeof seek_asked);
}

static int seek_centre(int position) {
  return SEEK_BAR_LEFT + SEEK_BAR_WIDTH * (position * 1000 / SEEK_LENGTH) / 1000;
}

static uint32_t seek_pixel(int x, int y) {
  return composed_frame()[y * WIDTH + x];
}

static int seek_picture_left(void) {
  const int y = HEIGHT - ui_px(60 + 140 + 12 + 135 / 2);
  const uint32_t *frame = composed_frame();
  for (int x = 0; x < WIDTH - 2; x++) {
    if ((frame[y * WIDTH + x] & 0xffffff) == COLOUR_TEXT_1) return x;
  }
  return -1;
}

static int seek_slot_on_screen(int left) {
  const uint32_t seen = seek_pixel(left + ui_px(120), HEIGHT - ui_px(60 + 140 + 12 + 80));
  for (int slot = 0; slot <= SEEK_LENGTH / SEEK_SLOT_SECONDS; slot++) {
    if ((seek_slot_colour(slot) & 0xffffff) == (seen & 0xffffff)) return slot;
  }
  return -1;
}

static void seek_start(int index, int position) {
  ui_watch_recording(index, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_progress(position, SEEK_LENGTH);
}

static void check_seek_motion(lv_display_t *display, const char *directory, enum ui_key key,
  int presses, const char *name) {
  const int saved = getenv("FREETVBOX_SEEK_FRAMES") != NULL;
  const int direction = key == UI_KEY_FAST_FORWARD ? 1 : -1;
  const int speed = direction * (1 << presses);
  int position = SEEK_LENGTH / 2;
  int last_left = -1;
  int gone = 0;
  int backwards = 0;
  int late = 0;
  int misplaced = 0;
  int late_run = 0;
  seek_forget();
  seek_delay_ms = 90;
  ui_player_set_progress(position, SEEK_LENGTH);
  press(key, presses);
  for (int elapsed = 0; elapsed < SEEK_MOTION_SECONDS * 1000; elapsed += SEEK_FRAME_MS) {
    if (elapsed && elapsed % 1000 == 0) {
      position += speed;
      ui_player_set_progress(position, SEEK_LENGTH);
    }
    fake_ms += SEEK_FRAME_MS;
    lv_timer_handler();
    lv_refr_now(display);
    if (saved && elapsed < 5000) {
      char path[512];
      snprintf(path, sizeof path, "%s/%s-%03d.bmp", directory, name, elapsed / SEEK_FRAME_MS);
      write_bmp(path);
      printf("%s\n", path);
    }
    if (elapsed < 300) continue;
    const int left = seek_picture_left();
    if (left < 0) {
      gone++;
      continue;
    }
    const int slot = seek_slot_on_screen(left);
    const int wrong = slot < 0 || abs(slot * SEEK_SLOT_SECONDS - position) > SEEK_SLOT_SECONDS;
    late_run = wrong ? late_run + 1 : 0;
    if (late_run > SEEK_KEPT_LIMIT) late++;
    backwards += last_left >= 0 && (left - last_left) * direction < 0;
    misplaced += abs(left + ui_px(120) - seek_centre(position)) > 1;
    last_left = left;
  }
  printf("Small pictures %s %d×: gone %d, backwards %d, late %d, misplaced %d\n", name, speed, gone,
    backwards, late, misplaced);
  expect(!gone, "small pictures: the picture stays on the screen while it moves");
  expect(!backwards, "small pictures: the picture moves one way only");
  expect(!late, "small pictures: the picture is the one of the time on the bar");
  expect(!misplaced, "small pictures: the picture sits above the place on the bar");
  seek_delay_ms = 0;
}

static void check_seek_wobble(lv_display_t *display) {
  ui_player_set_progress(1000, SEEK_LENGTH);
  press(UI_KEY_FAST_FORWARD, 1);
  settle(display);
  const int left = seek_picture_left();
  const int copies = seek_copies;
  ui_player_set_progress(994, SEEK_LENGTH);
  settle(display);
  expect(seek_picture_left() == left && seek_copies == copies,
    "small pictures: a time a few seconds back does not move the picture");
  press(UI_KEY_REWIND, 1);
  ui_player_set_progress(990, SEEK_LENGTH);
  settle(display);
  expect(seek_slot_on_screen(seek_picture_left()) == 99, "small pictures: rewind turns at once");
  press(UI_KEY_OK, 1);
}

static void check_seek_states(lv_display_t *display, const char *directory) {
  ui_player_set_progress(1392, SEEK_LENGTH);
  expect(seek_picture_left() < 0, "small pictures: no picture at normal speed");
  press(UI_KEY_FAST_FORWARD, 3);
  capture(display, directory, "sp-1-fast-forward");
  seek_state = UI_SEEK_PICTURE_NOT_MADE;
  ui_player_set_progress(1393, SEEK_LENGTH);
  settle(display);
  expect(shown_label_with_text(lv_screen_active(), "23:13") != NULL,
    "small pictures: the plain box shows the time");
  capture(display, directory, "sp-2-not-ready");
  seek_state = UI_SEEK_PICTURE_READY;
  settle(display);
  expect(!shown_label_with_text(lv_screen_active(), "23:13"),
    "small pictures: the picture takes the place of the box when it is made");
  seek_state = UI_SEEK_PICTURE_NONE;
  ui_player_set_progress(1392, SEEK_LENGTH);
  settle(display);
  expect(seek_picture_left() < 0, "small pictures: no pictures, no box");
  capture(display, directory, "sp-3-no-pictures");
  seek_state = UI_SEEK_PICTURE_READY;
  ui_player_set_progress(0, SEEK_LENGTH);
  press(UI_KEY_REWIND, 2);
  capture(display, directory, "sp-4-rewind-at-the-start");
  ui_player_set_progress(SEEK_LENGTH, SEEK_LENGTH);
  capture(display, directory, "sp-5-at-the-end");
  ui_player_set_progress(1392, SEEK_LENGTH);
  press(UI_KEY_OK, 1);
  settle(display);
  expect(seek_picture_left() < 0, "small pictures: Play hides the picture");
  press(UI_KEY_LEFT, 1);
  settle(display);
  expect(seek_picture_left() < 0, "small pictures: a skip shows no picture");
  press(UI_KEY_PLAY_PAUSE, 1);
  ui_player_update(UI_PLAYER_PAUSED, "");
  settle(display);
  expect(seek_picture_left() < 0, "small pictures: pause shows no picture");
  ui_player_update(UI_PLAYER_PLAYING, "");
}

static void check_seek_captions(lv_display_t *display, const char *directory) {
  const struct ui_audio_choices choices = {.subtitles_available = 1, .stream_known = 1};
  const int on = ui_captions_wanted();
  ui_set_subtitle_settings(1, 0);
  ui_player_set_audio_choices(&choices);
  ui_show_caption("every time you get up there\nin front of a crowd");
  settle(display);
  lv_area_t area;
  expect(ui_subtitles_area(&area), "small pictures: subtitles show at normal speed");
  press(UI_KEY_FAST_FORWARD, 2);
  settle(display);
  expect(!ui_subtitles_area(&area), "small pictures: subtitles hide while the picture shows");
  capture(display, directory, "sp-6-subtitles-hidden");
  expect(ui_banner_hint_time_gap() >= ui_px(6), "recording banner: the hint is clear of the time");
  press(UI_KEY_OK, 1);
  settle(display);
  expect(ui_subtitles_area(&area), "small pictures: subtitles come back at normal speed");
  ui_show_caption("");
  ui_set_subtitle_settings(on, 0);
  ui_player_set_audio_choices(&(struct ui_audio_choices){0});
}

static void check_seek_ad_marks(lv_display_t *display, const char *directory) {
  static const struct ui_ad_mark marks[] = {{487, 679}, {1253, 1462}, {2018, 2192}, {2784, 2975}};
  const int bar_y = HEIGHT - ui_px(60 + 29);
  ui_player_set_ad_marks(marks, 4);
  ui_player_set_progress(1392, SEEK_LENGTH);
  ui_player_set_ad_break(1462, 0);
  press(UI_KEY_FAST_FORWARD, 3);
  capture(display, directory, "sp-7-ad-breaks");
  expect((seek_pixel(seek_centre(580), bar_y) & 0xffffff) == 0xa8f0df,
    "ad marks: an ad break behind is pale green");
  expect((seek_pixel(seek_centre(1300), bar_y) & 0xffffff) == 0xa8f0df &&
    (seek_pixel(seek_centre(1440), bar_y) & 0xffffff) == COLOUR_TEXT_2,
    "ad marks: the break of now changes colour at the place on the bar");
  expect((seek_pixel(seek_centre(2100), bar_y) & 0xffffff) == COLOUR_TEXT_2,
    "ad marks: an ad break ahead is grey");
  expect((seek_pixel(seek_centre(1000), bar_y) & 0xffffff) == COLOUR_PRIMARY,
    "ad marks: the bar between breaks keeps its colour");
  ui_player_set_ad_break(-1, 0);
  press(UI_KEY_OK, 1);
  ui_player_set_ad_marks(NULL, 0);
}

static void check_seek_still_recording(lv_display_t *display, const char *directory) {
  const int index = 0;
  const int was = sample_recordings[index].recording_now;
  sample_recordings[index].recording_now = 1;
  ui_set_recordings(sample_recordings, sample_recording_count);
  seek_state = UI_SEEK_PICTURE_NONE;
  ui_watch_recording(index, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_progress(1900, 1935);
  press(UI_KEY_FAST_FORWARD, 3);
  capture(display, directory, "sp-8-still-recording");
  expect((seek_pixel(seek_centre(1000), HEIGHT - ui_px(60 + 29)) & 0xffffff) == COLOUR_RECORD,
    "still recording: the bar is red");
  sample_recordings[index].recording_now = was;
  ui_set_recordings(sample_recordings, sample_recording_count);
  seek_state = UI_SEEK_PICTURE_READY;
  ui_handle_key(UI_KEY_EXIT);
}

static void check_seek_pictures(lv_display_t *display, const char *directory) {
  const struct ui_seek_picture_source none = {0};
  const struct ui_seek_picture_source fake = {read_fake_seek_picture, prepare_fake_seek_picture};
  ui_set_seek_picture_source(&fake);
  seek_start(1, 1392);
  check_seek_states(display, directory);
  check_seek_captions(display, directory);
  check_seek_ad_marks(display, directory);
  check_seek_wobble(display);
  for (int presses = 1; presses <= 4; presses++) {
    check_seek_motion(display, directory, UI_KEY_FAST_FORWARD, presses, "seek-forward");
    press(UI_KEY_OK, 1);
    check_seek_motion(display, directory, UI_KEY_REWIND, presses, "seek-rewind");
    press(UI_KEY_OK, 1);
  }
  ui_player_set_progress(700, SEEK_LENGTH);
  press(UI_KEY_FAST_FORWARD, 1);
  settle(display);
  ui_handle_key(UI_KEY_EXIT);
  seek_start(2, 700);
  settle(display);
  expect(seek_picture_left() < 0, "small pictures: the next recording starts without a picture");
  const int copies = seek_copies;
  press(UI_KEY_FAST_FORWARD, 1);
  settle(display);
  expect(seek_copies == copies + 1, "small pictures: the next recording reads its own picture");
  ui_handle_key(UI_KEY_EXIT);
  check_seek_still_recording(display, directory);
  ui_set_seek_picture_source(&none);
}
