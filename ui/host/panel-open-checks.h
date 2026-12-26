#include <stdarg.h>

#define PANEL_STEP_MS 20
#define PANEL_QUICK_PICTURE_MS 600
#define PANEL_SLOW_PICTURE_MS 6200
#define PANEL_AFTER_LENGTH_MS 1000
#define PANEL_START_OVER_SECONDS 120
#define PANEL_BAR_STEPS 1000

struct panel_kind {
  const char *name;
  void (*open)(void);
  int position;
  int length;
  int length_known;
  int media;
};

struct panel_walk {
  const struct panel_kind *kind;
  struct ui_banner_parts first;
  int seen;
  int moved;
  int lowest_steps;
  int wrong_times;
};

static int panel_recording_named(const char *title, const char *subtitle) {
  for (int i = 0; i < sample_recording_count; i++) {
    const struct ui_recording *recording = &sample_recordings[i];
    if (!strcmp(recording->title, title) && !strcmp(recording->subtitle, subtitle)) return i;
  }
  return -1;
}

static void open_panel_recording(void) {
  ui_watch_recording(panel_recording_named("Muriel's Wedding", ""), UI_RECORDING_PLAY);
}

static void open_panel_resumed(void) {
  ui_watch_recording(panel_recording_named("Muriel's Wedding", ""), UI_RECORDING_CONTINUE);
}

static void open_panel_still_recording(void) {
  ui_watch_recording(panel_recording_named("ABC News", ""), UI_RECORDING_PLAY);
}

static void open_panel_start_over(void) {
  const int index = panel_recording_named("ABC News", "");
  sample_recordings[index].began_at = sample_recordings[index].start_time -
    PANEL_START_OVER_SECONDS;
  ui_set_recordings(sample_recordings, sample_recording_count);
  ui_watch_recording(index, UI_RECORDING_START_OVER);
}

static void open_panel_next_episode(void) {
  const int now = panel_recording_named("Gogglebox Australia", "Episode 3 of Season 23");
  sample_recordings[panel_recording_named("Gogglebox Australia",
    "Episode 4 of Season 23")].watched = 0;
  ui_set_recordings(sample_recordings, sample_recording_count);
  ui_set_play_next_episode(1);
  ui_watch_recording(now, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_progress(100, 4575);
  ui_player_set_progress(4574, 4575);
  expect(ui_up_next_showing(), "panel at open: the next episode is offered");
  for (int waited = 0; ui_up_next_showing() && waited < 20000; waited += 10) run_for(10);
}

static void open_panel_file(const char *name, enum ui_media_kind kind, int from_seconds) {
  const struct ui_media_file file = {.path = name, .title = name, .place = "usb-1", .kind = kind,
    .bytes = 1000000, .from_seconds = from_seconds};
  expect(!ui_media_play_file(&file), "panel at open: the file starts");
}

static void open_panel_unknown_film(void) {
  open_panel_file("Surf comp final.mp4", UI_MEDIA_KIND_VIDEO, 0);
}

static void open_panel_unknown_song(void) {
  open_panel_file("Headland.mp3", UI_MEDIA_KIND_MUSIC, 0);
}

static void open_panel_known_film(void) {
  open_media_stick();
  press_media(UI_KEY_DOWN, 3);
  ui_handle_key(UI_KEY_OK);
  ui_handle_key(UI_KEY_OK);
}

static void open_panel_known_song(void) {
  open_media_stick();
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
}

static const struct panel_kind panel_kinds[] = {
  {"recording", open_panel_recording, 0, 6900, 1, 0},
  {"resumed", open_panel_resumed, 2621, 6900, 1, 0},
  {"still-recording", open_panel_still_recording, 0, 1200, 1, 0},
  {"start-over", open_panel_start_over, PANEL_START_OVER_SECONDS, 1200, 1, 0},
  {"next-episode", open_panel_next_episode, 0, 4500, 1, 0},
  {"film", open_panel_known_film, 1750, 2840, 1, 1},
  {"film-unknown", open_panel_unknown_film, 0, 6012, 0, 1},
  {"song", open_panel_known_song, 0, 245, 1, 1},
  {"song-unknown", open_panel_unknown_song, 0, 245, 0, 1},
};

static int same_area(const lv_area_t *a, const lv_area_t *b) {
  return a->x1 == b->x1 && a->y1 == b->y1 && a->x2 == b->x2 && a->y2 == b->y2;
}

static int same_parts(const struct ui_banner_parts *a, const struct ui_banner_parts *b) {
  return a->bar_shown == b->bar_shown && same_area(&a->panel, &b->panel) &&
    same_area(&a->bar, &b->bar) && same_area(&a->time, &b->time) &&
    a->name.x1 == b->name.x1 && a->name.y1 == b->name.y1 && a->detail.y1 == b->detail.y1 &&
    a->detail.y2 == b->detail.y2;
}

static void look_at_panel(struct panel_walk *walk, const char *step) {
  struct ui_banner_parts now;
  if (!ui_banner_parts(&now)) return;
  if (!walk->seen) {
    walk->first = now;
    walk->lowest_steps = now.bar_steps;
  }
  if (now.bar_steps < walk->lowest_steps) walk->lowest_steps = now.bar_steps;
  walk->wrong_times += now.bar_shown && !strcmp(now.time_text, "0:00 / 0:00");
  if (walk->seen && !same_parts(&walk->first, &now) && !walk->moved++) {
    printf("Panel at open, %s, %s: panel %d high, then %d; bar %d, then %d\n", walk->kind->name,
      step, (int)lv_area_get_height(&walk->first.panel), (int)lv_area_get_height(&now.panel),
      walk->first.bar_shown, now.bar_shown);
  }
  walk->seen++;
}

static void walk_panel(struct panel_walk *walk, int ms, const char *step) {
  look_at_panel(walk, step);
  for (int spent = 0; spent < ms; spent += PANEL_STEP_MS) {
    run_for(PANEL_STEP_MS);
    look_at_panel(walk, step);
  }
}

static void tell_panel_progress(const struct panel_kind *kind, int position, int length) {
  if (kind->media) ui_media_set_progress(position, length);
  else ui_player_set_progress(position, length);
}

static void capture_panel(lv_display_t *display, const char *directory,
  const struct panel_kind *kind, const char *step) {
  char name[96];
  snprintf(name, sizeof name, "po-%s-%s", kind->name, step);
  capture_after(display, directory, name, 0);
}

static void expect_panel(int passed, const struct panel_kind *kind, const char *what) {
  char message[160];
  snprintf(message, sizeof message, "panel at open: %s, %s", kind->name, what);
  expect(passed, message);
}

static void expect_first_frame(const struct panel_walk *walk) {
  const struct panel_kind *kind = walk->kind;
  const int steps = kind->length_known ? kind->position * PANEL_BAR_STEPS / kind->length : 0;
  expect_panel(walk->first.bar_shown, kind, "the bar shows from the first frame");
  expect_panel(walk->first.bar_steps == steps, kind, "the bar starts at its place");
  expect_panel((walk->first.time_text[0] != 0) == kind->length_known, kind,
    "the time shows when the length is known");
}

static void walk_panel_keys(struct panel_walk *walk) {
  const struct panel_kind *kind = walk->kind;
  ui_handle_key(UI_KEY_RIGHT);
  walk_panel(walk, 200, "skip");
  tell_panel_progress(kind, kind->position + 31, kind->length);
  walk_panel(walk, 200, "skipped");
  ui_handle_key(UI_KEY_OK);
  ui_player_update(UI_PLAYER_PAUSED, "");
  walk_panel(walk, 200, "paused");
  ui_handle_key(UI_KEY_OK);
  ui_player_update(UI_PLAYER_PLAYING, "");
  walk_panel(walk, 200, "play");
  if (kind->media) return;
  ui_handle_key(UI_KEY_FAST_FORWARD);
  walk_panel(walk, 200, "fast-forward");
  ui_handle_key(UI_KEY_OK);
  walk_panel(walk, 200, "normal speed");
}

static void check_panel_kind(lv_display_t *display, const char *directory,
  const struct panel_kind *kind, int picture_ms, int length_ms, int captured) {
  struct panel_walk walk = {.kind = kind};
  kind->open();
  look_at_panel(&walk, "press");
  if (captured) capture_panel(display, directory, kind, "1-press");
  walk_panel(&walk, picture_ms, "opening");
  ui_player_update(UI_PLAYER_PLAYING, "");
  walk_panel(&walk, 0, "picture");
  if (captured) capture_panel(display, directory, kind, "2-picture");
  if (kind->media) ui_media_set_progress(kind->position, 0);
  walk_panel(&walk, length_ms, "no length yet");
  tell_panel_progress(kind, kind->position + 1, kind->length);
  walk_panel(&walk, 0, "length");
  if (captured) capture_panel(display, directory, kind, "3-length");
  walk_panel(&walk, PANEL_AFTER_LENGTH_MS, "playing");
  walk_panel_keys(&walk);
  expect_first_frame(&walk);
  expect_panel(!walk.moved, kind, "nothing moves or changes size");
  expect_panel(walk.lowest_steps == walk.first.bar_steps, kind, "the bar does not go back");
  expect_panel(!walk.wrong_times, kind, "no wrong time shows");
  ui_handle_key(UI_KEY_STOP);
  run_for(200);
}

static void check_panel_no_signal(lv_display_t *display, const char *directory) {
  static const char words[] = "No signal for this recording";
  open_panel_still_recording();
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_progress(1198, 1200);
  run_for(6000);
  struct ui_banner_parts before;
  struct ui_banner_parts after;
  ui_handle_key(UI_KEY_INFO);
  settle(display);
  ui_banner_parts(&before);
  ui_player_set_recording_no_signal(1);
  settle(display);
  ui_banner_parts(&after);
  expect(text_shown(lv_screen_active(), words), "no signal: the panel says so");
  expect(!memcmp(&before.panel, &after.panel, sizeof before.panel),
    "no signal: the panel does not move");
  capture(display, directory, "panel-no-signal");
  run_for(20000);
  expect(text_shown(lv_screen_active(), words), "no signal: the words stay");
  ui_player_update(UI_PLAYER_PAUSED, "");
  expect(!text_shown(lv_screen_active(), words), "no signal: a pause has its own words");
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect(text_shown(lv_screen_active(), words), "no signal: Play shows them again");
  ui_player_set_recording_no_signal(0);
  expect(!text_shown(lv_screen_active(), words), "no signal: the words go when data comes");
  ui_handle_key(UI_KEY_EXIT);
}

static void begin_panel_wait(void) {
  open_panel_known_film();
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(108, 120);
  run_for(6000);
  ui_handle_key(UI_KEY_RIGHT);
  ui_player_set_picture_waits(1);
}

static int panel_shows(void) {
  struct ui_banner_parts parts;
  return ui_banner_parts(&parts);
}

static void check_panel_wait(lv_display_t *display, const char *directory) {
  begin_panel_wait();
  run_for(1600);
  expect(!ui_banner_spinner_shown(), "picture wait: a quick skip has no waiting mark");
  ui_player_set_picture_waits(0);
  run_for(2900);
  expect(panel_shows(), "picture wait: the panel of a quick skip stays 5 seconds");
  run_for(700);
  expect(!panel_shows(), "picture wait: and goes then");
  ui_handle_key(UI_KEY_STOP);
  begin_panel_wait();
  run_for(2100);
  expect(ui_banner_spinner_shown(), "picture wait: a slow skip has the waiting mark");
  expect(ui_banner_spinner_clear(), "picture wait: the mark is clear of the other parts");
  ui_media_set_progress(90, 120);
  settle(display);
  capture(display, directory, "panel-picture-wait");
  run_for(8000);
  expect(panel_shows() && ui_banner_spinner_shown(),
    "picture wait: the panel and its mark stay until the picture");
  ui_player_set_picture_waits(0);
  expect(!ui_banner_spinner_shown(), "picture wait: the mark goes with the picture");
  run_for(4500);
  expect(panel_shows(), "picture wait: the panel stays a moment longer");
  run_for(1000);
  expect(!panel_shows(), "picture wait: and goes as after other openings");
  ui_handle_key(UI_KEY_RIGHT);
  ui_player_set_picture_waits(1);
  run_for(3000);
  ui_handle_key(UI_KEY_STOP);
  expect(!panel_shows() && !ui_banner_spinner_shown(), "picture wait: Stop ends it");
  run_for(200);
}

static int check_panel_open(lv_display_t *display, const char *directory) {
  const int before = failures;
  prepare_media();
  set_media_places(1, 1, 0, 0);
  for (size_t i = 0; i < sizeof panel_kinds / sizeof panel_kinds[0]; i++) {
    const struct panel_kind *kind = &panel_kinds[i];
    check_panel_kind(display, directory, kind, PANEL_QUICK_PICTURE_MS, 300, 1);
    load_samples();
    check_panel_kind(display, directory, kind, PANEL_QUICK_PICTURE_MS, 3000, 0);
    load_samples();
    check_panel_kind(display, directory, kind, PANEL_SLOW_PICTURE_MS, 300, 0);
    load_samples();
  }
  check_panel_wait(display, directory);
  load_samples();
  check_panel_no_signal(display, directory);
  load_samples();
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  return failures > before;
}
