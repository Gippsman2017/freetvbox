#define KIDS_INTRO_FRAME_MS 20
#define KIDS_INTRO_LONGEST_MS 9000
#define SCREEN_BYTES (sizeof(uint32_t) * (size_t)WIDTH * (size_t)HEIGHT)

static void kids_intro_frame(lv_display_t *display) {
  fake_ms += KIDS_INTRO_FRAME_MS;
  lv_anim_refr_now();
  lv_timer_handler();
  lv_refr_now(display);
}

static void open_kids_with_intro(int animation) {
  kids_clock(SEVEN_PM, 1);
  kids_host_leave();
  ui_show_home();
  kids_intro_live = 1;
  kids_intro_next = animation;
  kids_host_open();
}

static void close_kids_intro(void) {
  kids_intro_live = 0;
  ui_kids_intro_end();
}

static int run_intro_to(lv_display_t *display, int at_ms) {
  int waited = 0;
  while (ui_kids_intro_showing() && waited < KIDS_INTRO_LONGEST_MS &&
    (!ui_kids_intro_moving() || ui_kids_intro_at_ms() < at_ms)) {
    kids_intro_frame(display);
    waited += KIDS_INTRO_FRAME_MS;
  }
  return ui_kids_intro_showing();
}

static void keep_intro_picture(const char *directory, const char *name, int at_ms) {
  char path[512];
  snprintf(path, sizeof path, "%s/%s-%04d.bmp", directory, name, at_ms);
  write_bmp(path);
  printf("%s\n", path);
}

static int kids_screen_is(uint32_t colour) {
  for (int i = 0; i < WIDTH * HEIGHT; i++) if (box_layer[i] != (0xff000000U | colour)) return 0;
  return 1;
}

static uint32_t *copy_of_screen(void) {
  uint32_t *copy = malloc(SCREEN_BYTES);
  if (!copy) exit(1);
  memcpy(copy, box_layer, SCREEN_BYTES);
  return copy;
}

static int changed_pixels(const uint32_t *before, int tolerance) {
  int changed = 0;
  for (int i = 0; i < WIDTH * HEIGHT; i++) {
    int most = 0;
    for (int shift = 0; shift < 24; shift += 8) {
      const int step = abs((int)(before[i] >> shift & 0xff) - (int)(box_layer[i] >> shift & 0xff));
      if (step > most) most = step;
    }
    changed += most > tolerance;
  }
  return changed;
}

static void capture_intro_frames(lv_display_t *display, const char *directory, int animation) {
  static const int times[] = {500, 1000, 1500, 1900, 2300, 2900, 3300, 4000, 4600, 5100, 5500,
    6100};
  char name[64];
  snprintf(name, sizeof name, "kids-j-%s", ui_kids_intro_name(animation));
  open_kids_with_intro(animation);
  lv_refr_now(display);
  expect(kids_screen_is(0), "kids intro: it starts black");
  for (size_t i = 0; i < sizeof times / sizeof times[0]; i++) {
    if (run_intro_to(display, times[i])) keep_intro_picture(directory, name, times[i]);
  }
  close_kids_intro();
}

static void measure_intro(lv_display_t *display, int animation) {
  int frames = 0;
  uint64_t total = 0;
  uint64_t most = 0;
  int most_at = 0;
  open_kids_with_intro(animation);
  run_intro_to(display, 0);
  lv_display_add_event_cb(display, count_rendered, LV_EVENT_RENDER_START, NULL);
  while (ui_kids_intro_showing()) {
    rendered_pixels = 0;
    kids_intro_frame(display);
    const int at_ms = ui_kids_intro_at_ms();
    const int full_redraw = rendered_pixels >= (uint64_t)(WIDTH * HEIGHT);
    if (!ui_kids_intro_showing() || full_redraw) continue;
    frames++;
    total += rendered_pixels;
    if (rendered_pixels > most) most_at = at_ms;
    if (rendered_pixels > most) most = rendered_pixels;
  }
  lv_display_remove_event_cb_with_user_data(display, count_rendered, NULL);
  printf("KIDS INTRO REDRAWS %s: %d%% of the screen on average, %d%% at most, at %d ms\n",
    ui_kids_intro_name(animation), (int)(total * 100 / (uint64_t)(WIDTH * HEIGHT) /
    (uint64_t)frames), (int)(most * 100 / (uint64_t)(WIDTH * HEIGHT)), most_at);
  expect(most * 100 < (uint64_t)(WIDTH * HEIGHT) * 90,
    "kids intro: no frame draws the whole screen again");
  close_kids_intro();
}

static void check_partial_redraws(lv_display_t *display, int animation) {
  int wrong = 0;
  int64_t drawn = 0;
  open_kids_with_intro(animation);
  while (ui_kids_intro_showing()) {
    for (int i = 0; i < 5; i++) kids_intro_frame(display);
    uint32_t *partial = copy_of_screen();
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(display);
    const int bad = changed_pixels(partial, 0);
    if (bad && !wrong) {
      printf("KIDS INTRO %s: %d wrong px at %d ms\n", ui_kids_intro_name(animation), bad,
        ui_kids_intro_at_ms());
    }
    wrong += bad;
    drawn++;
    free(partial);
  }
  expect(!wrong && drawn > 20, "kids intro: a frame drawn in parts is the same as a whole frame");
  close_kids_intro();
}

static void check_every_frame_moves(lv_display_t *display, int animation) {
  int moved = 0;
  open_kids_with_intro(animation);
  run_intro_to(display, 700);
  for (int i = 0; i < 30; i++) {
    uint32_t *before = copy_of_screen();
    kids_intro_frame(display);
    moved += changed_pixels(before, 0) > 0;
    free(before);
  }
  if (moved < 28) printf("KIDS INTRO %s: %d of 30\n", ui_kids_intro_name(animation), moved);
  expect(moved >= 28, "kids intro: each frame of 20 ms shows a new moment");
  close_kids_intro();
}

static void check_intro_ends_on_menu(lv_display_t *display, int animation, int has_ending) {
  open_kids_with_intro(animation);
  uint32_t *last = copy_of_screen();
  int moved = 0;
  while (ui_kids_intro_showing()) {
    moved = ui_kids_intro_at_ms();
    memcpy(last, box_layer, SCREEN_BYTES);
    kids_intro_frame(display);
  }
  expect(moved > ui_kids_intro_blank_ms(animation) - 100 &&
    (!has_ending || moved > ui_kids_intro_film_ms(animation) + 1900),
    "kids intro: it plays to the end");
  expect(ui_kids_over_menu(), "kids intro: it ends in the kids menu");
  const int changed = changed_pixels(last, 40);
  if (changed) printf("KIDS INTRO %d px change at the end, %dx%d\n", changed, WIDTH, HEIGHT);
  expect(!has_ending || changed < 700, "kids intro: the menu takes its place with no jump");
  free(last);
  close_kids_intro();
}

static void check_keys_end_intro(lv_display_t *display) {
  static const int moments[] = {0, 40, 900, 2900, 4300, 4700, 5600};
  to_kids_place(0);
  run_for(200);
  lv_refr_now(display);
  uint32_t *menu_picture = copy_of_screen();
  for (size_t moment = 0; moment < sizeof moments / sizeof moments[0]; moment++) {
    for (int key = UI_KEY_NONE + 1; key < UI_KEY_COUNT; key++) {
      open_kids_with_intro((int)(moment + (size_t)key) % ui_kids_intro_count());
      if (moment) run_intro_to(display, moments[moment]);
      expect(ui_kids_intro_showing(), "kids intro: it still plays at the time of the key");
      kids_press((enum ui_key)key, 1);
      expect(!ui_kids_intro_showing(), "kids intro: any key ends it");
      expect(!kids_music.sounding, "kids music: any key ends it with the picture");
      expect(ui_kids_over_menu() && !ui_pin_showing() && !ui_help_showing() &&
        !ui_kids_sheet_showing() && !strcmp(ui_kids_shelves_focused(), "a3"),
        "kids intro: the key does nothing else");
      expect_held("the kids intro", (enum ui_key)key);
    }
    run_for(200);
    lv_refr_now(display);
    expect(!changed_pixels(menu_picture, 0), "kids intro: a key shows the finished menu");
  }
  free(menu_picture);
  open_kids_with_intro(0);
  kids_press(UI_KEY_MENU, 3);
  expect(!ui_pin_showing(), "kids intro: the key that ends it does not count for Menu x 3");
  close_kids_intro();
}

static void check_held_key_keeps_intro(void) {
  kids_clock(SEVEN_PM, 1);
  kids_host_leave();
  kids_intro_live = 1;
  ui_kids_open();
  for (int i = 0; i < 6; i++) {
    run_for(110);
    kids_press(UI_KEY_OK, 1);
  }
  expect(ui_kids_intro_showing(),
    "kids intro: OK that is still held from the menu does not end it");
  run_for(600);
  kids_press(UI_KEY_OK, 1);
  expect(!ui_kids_intro_showing() && !ui_watching(), "kids intro: a new press of OK ends it");
  kids_host_leave();
  ui_kids_open();
  for (int i = 0; i < 4; i++) {
    run_for(250);
    if (ui_kids_intro_showing()) kids_press(UI_KEY_OK, 1);
  }
  expect(!ui_kids_intro_showing() && !ui_watching(), "kids intro: quick presses of OK end it");
  close_kids_intro();
}

static void check_intro_interrupted(lv_display_t *display) {
  static const char *const names[] = {"bedtime", "leaving", "standby", "the PIN page",
    "a clock that is not set"};
  for (int way = 0; way < 5; way++) {
    char what[96];
    snprintf(what, sizeof what, "kids intro: %s ends it", names[way]);
    open_kids_with_intro(way % ui_kids_intro_count());
    run_intro_to(display, 900 * (way + 1));
    expect(ui_kids_intro_showing(), what);
    if (way == 0) kids_clock(SAMPLE_NOW, 1);
    if (way == 1) kids_host_leave();
    if (way == 2) ui_kids_set_standby(1);
    if (way == 3) ui_pin_open(UI_PIN_LEAVE_KIDS, NULL);
    if (way == 4) kids_clock(SEVEN_PM, 0);
    kids_intro_frame(display);
    kids_intro_frame(display);
    expect(!ui_kids_intro_showing() && !kids_music.sounding, what);
    if (way == 3) ui_pin_cancel();
    kids_intro_live = 0;
    ui_kids_set_standby(0);
    kids_clock(SEVEN_PM, 1);
    close_kids_intro();
  }
}

static void check_intro_after_standby(lv_display_t *display) {
  open_kids_with_intro(0);
  ui_kids_set_standby(1);
  kids_host_step();
  expect(!ui_kids_intro_showing(), "kids intro: nothing plays in standby");
  ui_kids_set_standby(0);
  kids_host_step();
  expect(ui_kids_intro_showing(), "kids intro: the short one plays after a wake");
  int waited = 0;
  for (; ui_kids_intro_showing() && waited < KIDS_INTRO_LONGEST_MS; waited += KIDS_INTRO_FRAME_MS) {
    kids_intro_frame(display);
  }
  expect(waited < 2800, "kids intro: a wake waits less than 3 seconds");
  close_kids_intro();
}

static void check_intro_over_what_plays(void) {
  for (int way = 0; way < 4; way++) {
    kids_clock(SEVEN_PM, 1);
    kids_host_leave();
    ui_show_home();
    if (way == 1) ui_watch_recording(kids_recording_total - 1, UI_RECORDING_PLAY);
    else if (way == 2) ui_games_play_built_in(0);
    else ui_watch_channel(2);
    if (way == 3) ui_handle_key(UI_KEY_BACK);
    run_for(500);
    kids_intro_live = 1;
    kids_host_open();
    expect(ui_kids_intro_showing() && ui_kids_over_menu(),
      "kids intro: it plays when the kids menu opens over TV, a recording or a game");
    close_kids_intro();
  }
}

static void music_opens_after(int opens_after_ms, int lead_ms) {
  kids_music.opens_after_ms = opens_after_ms;
  kids_music.lead_ms = lead_ms;
  kids_music.refuses = kids_music.breaks = 0;
}

enum on_demand { PLAYS_RECORDING, PLAYS_FILM, ON_DEMAND_WAYS };

static void play_on_demand(enum on_demand what, int paused) {
  static const struct ui_media_file film = {"usb-sdb1", "Films/The Dish.mkv", "The Dish",
    UI_MEDIA_KIND_VIDEO, 5000, 90};
  kids_clock(SEVEN_PM, 1);
  kids_host_leave();
  ui_show_home();
  if (what == PLAYS_FILM) ui_media_play_file(&film);
  else ui_watch_recording_from_web(0);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_progress(600, 5400);
  run_for(5000);
  if (paused) ui_player_update(UI_PLAYER_PAUSED, "");
  run_for(2000);
  expect(ui_watching(), "kids intro: a recording or a film plays");
}

static void player_goes_idle(void) {
  kids_press(UI_KEY_NONE, 1);
  ui_player_set_progress(612, 5400);
  ui_player_update(UI_PLAYER_IDLE, "");
  kids_recordings[0].position_seconds = 612;
  ui_set_recordings(kids_recordings, kids_recording_total);
  kids_host_find();
  kids_host_channels();
  kids_host_step();
}

static void check_intro_over_on_demand(lv_display_t *display) {
  music_opens_after(120, 38);
  for (int way = 0; way < ON_DEMAND_WAYS * 8; way++) {
    const int paused = way / ON_DEMAND_WAYS & 1;
    const int by_keys = way / ON_DEMAND_WAYS & 2;
    play_on_demand(way % ON_DEMAND_WAYS, paused);
    kids_intro_live = 1;
    kids_intro_next = way % ui_kids_intro_count();
    if (by_keys) {
      kids_press(UI_KEY_MENU, 1);
      player_goes_idle();
      ui_show_kids_row();
      run_for(500);
      kids_press(UI_KEY_OK, 1);
    } else {
      kids_host_open();
      for (int i = 0; i < 2; i++) kids_intro_frame(display);
      player_goes_idle();
    }
    int apart = 0;
    while (ui_kids_intro_showing() && ui_kids_intro_at_ms() < 1000) {
      kids_intro_frame(display);
      const int late = ui_kids_intro_at_ms() - ui_kids_intro_drawn_ms();
      if (ui_kids_intro_moving() && abs(late) > 1) apart++;
    }
    expect(!apart, "kids intro: each frame tells its own moment, also the first one");
    expect(ui_kids_intro_showing() && ui_kids_intro_at_ms() >= 1000 && kids_music.sounding,
      "kids intro: it plays with its music over a recording or a film");
    close_kids_intro();
  }
}

static void check_long_black_start(lv_display_t *display) {
  kids_host_leave();
  kids_intro_live = 1;
  ui_start_intro(61000);
  kids_host_open();
  run_for(60500);
  expect(ui_kids_intro_showing() && !ui_kids_intro_moving(), "kids intro: a long wait is black");
  run_for(1200);
  expect(ui_kids_intro_moving(), "kids intro: it plays after a wait of more than a minute");
  run_intro_to(display, KIDS_INTRO_LONGEST_MS);
  expect(!ui_kids_intro_showing(), "kids intro: and it ends");
  close_kids_intro();
}

static void check_intro_moments(lv_display_t *display) {
  open_kids_with_intro(0);
  kids_clock(SAMPLE_NOW, 1);
  expect(!ui_kids_intro_showing(), "kids intro: none at bedtime");
  kids_clock(SEVEN_PM, 1);
  expect(kids_state.phase == UI_KIDS_OPEN && !ui_kids_intro_showing(),
    "kids intro: none when bedtime is over");
  kids_host_leave();
  kids_clock(SEVEN_PM, 0);
  kids_host_open();
  expect(kids_state.phase == UI_KIDS_NO_CLOCK && !ui_kids_intro_showing(),
    "kids intro: none while the clock is not set");
  kids_clock(SEVEN_PM, 1);
  expect(ui_kids_intro_showing(), "kids intro: it plays when the clock is set");
  kids_host_leave();
  ui_start_intro(3000);
  run_for(500);
  kids_host_open();
  expect(ui_kids_intro_showing() && !ui_intro_playing(),
    "kids intro: it takes the place of the intro at the start of the box");
  run_for(1500);
  lv_refr_now(display);
  expect(!ui_kids_intro_moving() && kids_screen_is(0),
    "kids intro: it stays black while the TV finds the picture");
  run_for(1700);
  expect(ui_kids_intro_moving(), "kids intro: then it plays");
  close_kids_intro();
}

static void check_intro_with_fewer(lv_display_t *display, const char *directory) {
  static const char *const names[] = {"kids-k-two-shelves", "kids-k-one-shelf", "kids-k-one-card",
    "kids-k-nothing"};
  struct ui_kids_rules chosen;
  for (int i = 0; i < 4; i++) {
    choose_for_kids(&chosen);
    chosen.series_count = 0;
    if (i > 0) chosen.channel_count = 0;
    if (i == 2) chosen.game_count = 1;
    if (i == 3) chosen.game_count = 0;
    kids_host_save(&chosen);
    check_intro_ends_on_menu(display, i % ui_kids_intro_count(), i < 3);
    open_kids_with_intro(1);
    if (run_intro_to(display, ui_kids_intro_film_ms(1) + 700)) {
      keep_intro_picture(directory, names[i], 700);
    }
    close_kids_intro();
  }
  choose_for_kids(&chosen);
  kids_host_save(&chosen);
}

static void check_music_in_step(lv_display_t *display) {
  static const int opens[] = {0, 15, 90, 240, 430, 470};
  static const int leads[] = {0, 38, 85};
  for (int i = 0; i < 18; i++) {
    music_opens_after(opens[i % 6], leads[i / 6]);
    const int animation = i % ui_kids_intro_count();
    open_kids_with_intro(animation);
    const int64_t opened_at = fake_ms;
    run_intro_to(display, 0);
    expect(!strcmp(kids_music.name, ui_kids_intro_name(animation)), "kids music: the right one");
    expect(kids_music.sounding && kids_music.heard_at <= fake_ms,
      "kids music: the picture waits for the music");
    expect(fake_ms - opened_at <= 600 + KIDS_INTRO_FRAME_MS, "kids music: never more than 600 ms");
    for (int frame = 0; frame < 20; frame++) {
      kids_intro_frame(display);
      const int apart = (int)(fake_ms - kids_music.heard_at) - ui_kids_intro_drawn_ms();
      expect(abs(apart) <= 1, "kids music: the picture is at the same moment as the music");
    }
    close_kids_intro();
    expect(!kids_music.sounding, "kids music: it stops with the picture");
  }
}

static void check_music_too_late(lv_display_t *display) {
  static const int opens[] = {590, 700, 60000};
  for (int i = 0; i < 6; i++) {
    music_opens_after(opens[i % 3], 38);
    open_kids_with_intro(i);
    const int64_t opened_at = fake_ms;
    run_intro_to(display, 0);
    expect(ui_kids_intro_moving() && fake_ms - opened_at <= 600 + KIDS_INTRO_FRAME_MS,
      "kids music: the picture starts without music that is late");
    const int started = kids_music.started;
    run_intro_to(display, 2000);
    expect(!kids_music.sounding && kids_music.started == started,
      "kids music: late music never starts");
    close_kids_intro();
  }
  for (int way = 0; way < 2; way++) {
    music_opens_after(60000, 38);
    kids_music.refuses = way == 0;
    kids_music.breaks = way == 1;
    open_kids_with_intro(way);
    const int64_t opened_at = fake_ms;
    run_intro_to(display, 0);
    expect(fake_ms - opened_at <= 200, "kids music: an output that cannot play holds nothing up");
    close_kids_intro();
  }
  music_opens_after(0, 38);
}

static void check_music_plays_once(lv_display_t *display) {
  music_opens_after(0, 38);
  for (int i = 0; i < 3; i++) {
    const int prepared = kids_music.prepared;
    open_kids_with_intro(0);
    run_intro_to(display, 700);
    expect(!ui_kids_try_intro(0), "kids music: the same intro can start again");
    run_intro_to(display, 700);
    expect(kids_music.prepared == prepared + 2 && kids_music.sounding,
      "kids music: each start of an intro plays its music once");
    kids_press(UI_KEY_BACK, 1);
    kids_press(UI_KEY_OK, 1);
    expect(!kids_music.sounding, "kids music: a second key starts nothing");
    close_kids_intro();
  }
  open_kids_with_intro(0);
  run_intro_to(display, KIDS_INTRO_LONGEST_MS);
  expect(!ui_kids_intro_showing() && !kids_music.sounding,
    "kids music: the end of the picture ends it");
  close_kids_intro();
}

static void check_no_music(lv_display_t *display) {
  int prepared = kids_music.prepared;
  ui_set_kids_intro(1, 0);
  ui_set_menu_sounds(1);
  open_kids_with_intro(0);
  run_intro_to(display, 500);
  expect(ui_kids_intro_showing() && kids_music.prepared == prepared,
    "kids music: turned off, only the picture plays");
  close_kids_intro();
  ui_set_kids_intro(1, 1);
  ui_set_menu_sounds(0);
  open_kids_with_intro(0);
  expect(kids_music.prepared == prepared + 1, "kids music: menu sounds have no part in it");
  close_kids_intro();
  prepared = kids_music.prepared;
  open_kids_with_intro(0);
  ui_kids_set_standby(1);
  kids_host_step();
  ui_kids_set_standby(0);
  kids_host_step();
  expect(ui_kids_intro_showing() && kids_music.prepared == prepared + 1 && !kids_music.sounding,
    "kids music: the short intro after standby has none");
  close_kids_intro();
}

static void expect_kids_at_once(const char *what) {
  expect(!ui_kids_intro_showing() && ui_kids_over_menu() && !ui_intro_playing() &&
    !strcmp(ui_kids_shelves_focused(), "a3"), what);
}

static void check_no_intro(lv_display_t *display) {
  to_kids_place(0);
  run_for(200);
  lv_refr_now(display);
  uint32_t *menu_picture = copy_of_screen();
  const int prepared = kids_music.prepared;
  ui_set_kids_intro(0, 1);
  for (int again = 0; again < 2; again++) {
    open_kids_with_intro(again);
    expect_kids_at_once("no kids intro: Kids opens at once");
    run_for(200);
    lv_refr_now(display);
    expect(!changed_pixels(menu_picture, 0), "no kids intro: it is the finished kids menu");
    ui_kids_set_standby(1);
    kids_host_step();
    ui_kids_set_standby(0);
    kids_host_step();
    expect_kids_at_once("no kids intro: none after standby");
    kids_host_leave();
    ui_start_intro(3000);
    kids_host_open();
    expect_kids_at_once("no kids intro: none when the box turns on");
    kids_host_leave();
    ui_show_kids_row();
    ui_kids_open();
    for (int i = 0; i < 6; i++) {
      run_for(110);
      kids_press(UI_KEY_OK, 1);
    }
    expect(ui_kids_over_menu() && !ui_watching(),
      "no kids intro: OK that is still held from the menu plays nothing");
    run_for(600);
    kids_press(UI_KEY_OK, 1);
    expect(ui_watching(), "no kids intro: a new press of OK plays the card");
    kids_press(UI_KEY_BACK, 1);
  }
  expect(kids_music.prepared == prepared, "no kids intro: no music");
  free(menu_picture);
  ui_set_kids_intro(1, 1);
  close_kids_intro();
}

static void check_kids_menu_intro(lv_display_t *display, const char *directory) {
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    capture_intro_frames(display, directory, i);
    check_partial_redraws(display, i);
    check_every_frame_moves(display, i);
    measure_intro(display, i);
    check_intro_ends_on_menu(display, i, 1);
  }
  check_keys_end_intro(display);
  check_held_key_keeps_intro();
  check_intro_interrupted(display);
  check_intro_after_standby(display);
  check_intro_moments(display);
  check_intro_over_what_plays();
  check_long_black_start(display);
  check_intro_with_fewer(display, directory);
  check_music_in_step(display);
  check_intro_over_on_demand(display);
  check_music_too_late(display);
  check_music_plays_once(display);
  check_no_music(display);
  check_no_intro(display);
  kids_intro_live = 1;
  check_random_keys(3000);
  close_kids_intro();
  kids_clock(SEVEN_PM, 1);
  kids_host_open();
}

static void check_words_stay_whole(void) {
  static const char *const titles[] = {"Gymnastics Finals", "Octonauts Underwater Adventures",
    "Thunderbirds Are Go", "The Extraordinary Chipmunks", "Bluey", "Kangaroos at a Waterhole"};
  const lv_font_t *font = ui_kids_font(UI_KIDS_FONT_CARD);
  lv_obj_t *label = ui_text(lv_layer_top(), font, COLOUR_TEXT_1, "");
  for (size_t i = 0; i < sizeof titles / sizeof titles[0]; i++) {
    for (int width = ui_px(257); width < ui_px(420); width += 3) {
      const int longest = ui_longest_word(font, titles[i]);
      if (longest > width) continue;
      ui_set_balanced_text(label, titles[i], width);
      expect(lv_obj_get_style_max_width(label, 0) >= longest,
        "kids: a title does not break inside a word");
    }
  }
  lv_obj_delete(label);
}

static void check_kids_bedtime_pill(lv_display_t *display, const char *directory) {
  to_kids_place(0);
  kids_clock(SEVEN_PM + 60 * 20, 1);
  run_for(100);
  expect(text_shown(lv_screen_active(), "10 minutes until bedtime") &&
    ui_kids_head_message_showing() && !ui_kids_warning_showing(),
    "kids: the kids screen shows the bedtime message in its header");
  capture_now(display, directory, "kids-l1-ten-minutes");
  kids_clock(SEVEN_PM + 60 * 23, 1);
  run_for(15000);
  expect(text_shown(lv_screen_active(), "7 minutes until bedtime"),
    "kids: the message stays and counts the minutes");
  kids_clock(SEVEN_PM + 60 * 29 + 15, 1);
  run_for(100);
  expect(text_shown(lv_screen_active(), "Bedtime in 45 seconds") && !ui_kids_warning_showing(),
    "kids: the last minute counts the seconds in the header");
  capture_now(display, directory, "kids-l2-seconds");
  kids_press(UI_KEY_OK, 1);
  run_for(100);
  expect(ui_watching() && ui_kids_warning_showing(), "kids: the big count shows over a programme");
  kids_press(UI_KEY_BACK, 1);
  run_for(100);
  expect(ui_kids_head_message_showing() && !ui_kids_warning_showing(),
    "kids: back on the kids screen the count is in the header");
  kids_clock(SEVEN_PM + 60 * 30, 1);
  expect(kids_state.phase == UI_KIDS_BEDTIME && !ui_kids_head_message_showing(),
    "kids: the message goes at bedtime");
  kids_clock(SEVEN_PM, 1);
}

static void record_kids_intro(lv_display_t *display, const char *directory) {
  const char *name = getenv("FREETVBOX_KIDS_INTRO_CLIP");
  struct ui_status status = sample_status();
  snprintf(status.clock, sizeof status.clock, "7:00pm");
  status.now = SEVEN_PM;
  ui_update(&status);
  open_kids_with_intro(ui_kids_intro_named(name));
  char title[64];
  snprintf(title, sizeof title, "kids-intro-%s", name);
  FILE *film = open_film(directory, title);
  for (int still = 0; film && still < 60; still += !ui_kids_intro_showing()) {
    kids_intro_frame(display);
    fwrite(box_layer, 1, SCREEN_BYTES, film);
  }
  expect(film && !pclose(film), "kids intro: the film is made");
  close_kids_intro();
}
