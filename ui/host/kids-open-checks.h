#define OPEN_PLACES 8
#define RETURN_WAIT_MS 1100

static const char *const open_places[OPEN_PLACES] = {"the kids screen", "live TV", "a recording",
  "the first page of a game", "the subtitles sheet", "the kids screen at night",
  "the kids screen with no clock", "the intro"};

static void start_open_kids(const char *pin, int recordings) {
  start_kids_checks();
  kids_host_leave();
  char path[128];
  snprintf(path, sizeof path, "/tmp/kids-host-%d-rules", (int)getpid());
  unlink(path);
  char open_path[128];
  snprintf(open_path, sizeof open_path, "/tmp/kids-host-%d-open", (int)getpid());
  unlink(open_path);
  kids_host_pin(pin);
  kids_menu_load(path, open_path);
  kids_recording_total = 0;
  if (recordings) {
    add_kids_recording("Play School", 5, UI_RATING_C);
    add_kids_recording("Peppa Pig", 6, UI_RATING_G);
    add_kids_recording("Octonauts", 4, UI_RATING_G);
    add_kids_recording("Gogglebox Australia", 3, UI_RATING_M);
  }
  ui_set_recordings(kids_recordings, kids_recording_total);
  kids_host_find();
  kids_host_step();
  ui_kids_rules_changed();
  kids_host_channels();
}

static void to_open_place(int place) {
  kids_intro_live = 0;
  kids_host_leave();
  kids_clock(SEVEN_PM, 1);
  if (place == 7) {
    open_kids_with_intro(0);
    return;
  }
  kids_host_open();
  run_for(RETURN_WAIT_MS);
  ui_kids_shelves_focus_first();
  if (place == 1) kids_press(UI_KEY_OK, 1);
  if (place == 2 || place == 4) {
    kids_press(UI_KEY_DOWN, 1);
    kids_press(UI_KEY_OK, 1);
  }
  if (place == 3) {
    kids_press(UI_KEY_DOWN, 2);
    kids_press(UI_KEY_OK, 1);
  }
  if (place == 5) kids_clock(SAMPLE_NOW, 1);
  if (place == 6) kids_clock(0, 0);
  if (ui_watching()) ui_player_update(UI_PLAYER_PLAYING, "");
  if (place == 4) {
    ui_player_set_audio_choices(&(struct ui_audio_choices){2, 0, 1, {"English", "French"}, 1});
    ui_subtitles_open_sheet(UI_MEDIA_RECORDING);
  }
  run_for(place == 3 ? 1500 : 300);
}

static void expect_open_place(int place) {
  static const enum ui_kids_where wheres[OPEN_PLACES] = {UI_KIDS_IN_MENU, UI_KIDS_IN_LIVE_TV,
    UI_KIDS_IN_RECORDING, UI_KIDS_IN_GAME, UI_KIDS_AT_SHEET, UI_KIDS_IN_MENU, UI_KIDS_IN_MENU,
    UI_KIDS_IN_MENU};
  const int arrived = kids_state.phase == UI_KIDS_OPEN && !kids_state.locked &&
    ui_kids_where() == wheres[place];
  if (!arrived) {
    fprintf(stderr, "FAIL kids open: %s did not open, %d\n", open_places[place], ui_kids_where());
  }
  failures += !arrived;
}

static int on_kids_row(void) {
  return !ui_kids_in_use() && ui_agent_screen_now() == UI_AGENT_SCREEN_MENU_KIDS;
}

static void check_backs_reach_menu(void) {
  static const enum ui_key keys[] = {UI_KEY_BACK, UI_KEY_EXIT, UI_KEY_MENU};
  for (int key = 0; key < 3; key++) {
    for (int place = 0; place < OPEN_PLACES; place++) {
      const int back_pauses_game = place == 3 && keys[key] == UI_KEY_BACK;
      if (back_pauses_game) continue;
      to_open_place(place);
      expect_open_place(place);
      int presses = 0;
      while (ui_kids_in_use() && presses < 3) {
        kids_press(keys[key], 1);
        expect(!ui_pin_showing(), "kids open: no PIN page on the way out");
        run_for(RETURN_WAIT_MS);
        presses++;
      }
      if (!on_kids_row()) fprintf(stderr, "FAIL kids open: key %d from %s\n", keys[key], open_places[place]);
      failures += !on_kids_row();
    }
  }
}

static void check_open_keys(void) {
  for (int place = 0; place < OPEN_PLACES; place++) {
    for (int key = UI_KEY_NONE; key < UI_KEY_COUNT; key++) {
      if (key == UI_KEY_POWER) continue;
      to_open_place(place);
      kids_press((enum ui_key)key, 1);
      run_for(60);
      expect(!ui_pin_showing(), "kids open: no key opens a PIN page");
      if (ui_kids_in_use()) expect_held(open_places[place], (enum ui_key)key);
      else expect(on_kids_row(), "kids open: the main menu opens on the Kids row");
    }
  }
}

static void check_random_open_keys(int presses) {
  uint32_t seed = 20261224;
  to_open_place(0);
  for (int i = 0; i < presses; i++) {
    seed = seed * 1664525 + 1013904223;
    const enum ui_key key = (enum ui_key)((seed >> 12) % UI_KEY_COUNT);
    if (key == UI_KEY_POWER) continue;
    kids_press(key, 1);
    run_for((seed >> 5) % 23 ? 60 : 3500);
    if (ui_watching()) ui_player_update(UI_PLAYER_PLAYING, "");
    expect(!ui_pin_showing(), "kids open: random keys open no PIN page");
    if (ui_kids_in_use()) expect_held("random keys, open", key);
    else to_open_place(0);
  }
}

static void check_held_back(void) {
  static const enum ui_key keys[] = {UI_KEY_BACK, UI_KEY_EXIT, UI_KEY_MENU};
  for (int key = 0; key < 3; key++) {
    to_open_place(1);
    kids_press(keys[key], 1);
    run_for(500);
    for (int i = 0; i < 30; i++) {
      kids_press(keys[key], 1);
      run_for(110);
    }
    expect(ui_kids_over_menu(), "kids open: a held button goes only to the kids screen");
    run_for(RETURN_WAIT_MS);
    kids_press(keys[key], 1);
    expect(on_kids_row(), "kids open: a new press leaves");
  }
  to_open_place(1);
  kids_press(UI_KEY_BACK, 1);
  run_for(700);
  kids_press(UI_KEY_BACK, 1);
  expect(ui_kids_in_use(), "kids open: Back does nothing for 1 second");
}

static void check_lock_goes_on(void) {
  static struct ui_kids_rules chosen;
  to_open_place(0);
  expect(shown_label(lv_screen_active(), "Main menu") != NULL, "kids open: the hint says Back");
  kids_menu_saved_copy(&chosen);
  chosen.locked = 1;
  kids_host_save(&chosen);
  kids_host_pin(KIDS_PIN);
  kids_host_step();
  run_for(RETURN_WAIT_MS);
  expect(kids_state.locked && !shown_label(lv_screen_active(), "Main menu"),
    "kids: the hint changes when the lock goes on");
  kids_press(UI_KEY_BACK, 2);
  kids_press(UI_KEY_EXIT, 1);
  expect(ui_kids_in_use(), "kids: the lock holds at once");
}

static int kids_host_refuse_save(const struct ui_kids_rules *wanted) {
  (void)wanted;
  ui_show_message("The channels are still loading. Try again in 1 minute");
  return 1;
}

static void check_refused_lock(lv_display_t *display, const char *directory) {
  static struct ui_kids_rules chosen;
  start_open_kids(NULL, 0);
  const struct ui_kids_handlers refusing = {.read_rules = kids_menu_copy,
    .read_saved = kids_menu_saved_copy, .save_rules = kids_host_refuse_save};
  ui_set_kids_handlers(&refusing);
  ui_show_home();
  open_settings_group(SETTINGS_KIDS);
  open_kids_page(5, "Lock the kids menu");
  press(UI_KEY_OK, 1);
  type_new_pin();
  expect(ui_box_message_showing(), "kids settings: the TV says why");
  expect_page_title("Lock the kids menu");
  capture_now(display, directory, "kids-s13-lock-refused");
  kids_menu_saved_copy(&chosen);
  expect(!chosen.locked && !ui_kids_saved_rules()->locked, "kids settings: a refused lock is off");
  ui_show_home();
  end_kids_checks();
}

static const enum ui_key leave_rows[UI_KIDS_SEQUENCE_COUNT][8] = {
  {UI_KEY_MENU, UI_KEY_MENU, UI_KEY_MENU},
  {UI_KEY_MENU, UI_KEY_TEXT, UI_KEY_MENU, UI_KEY_TEXT},
  {UI_KEY_MENU, UI_KEY_TEXT, UI_KEY_INFO, UI_KEY_MENU, UI_KEY_TEXT, UI_KEY_INFO},
  {UI_KEY_UP, UI_KEY_UP, UI_KEY_DOWN, UI_KEY_DOWN, UI_KEY_LEFT, UI_KEY_RIGHT, UI_KEY_LEFT,
    UI_KEY_RIGHT},
};

static void press_leave_row(int row) {
  for (int i = 0; i < 8 && leave_rows[row][i] != UI_KEY_NONE; i++) {
    expect(!ui_pin_showing(), "kids buttons: the PIN page waits for the last button");
    kids_press(leave_rows[row][i], 1);
    run_for(200);
  }
}

static void check_buttons_to_leave(void) {
  static struct ui_kids_rules chosen;
  start_kids_checks();
  kids_host_open();
  for (int wanted = 0; wanted < UI_KIDS_SEQUENCE_COUNT; wanted++) {
    kids_menu_saved_copy(&chosen);
    chosen.buttons = (enum ui_kids_sequence)wanted;
    kids_host_save(&chosen);
    for (int place = 0; place < 8; place++) {
      if (place == 4 || place == 5) continue;
      to_kids_place(place);
      press_leave_row(wanted);
      const int arrows_away = wanted == UI_KIDS_ARROWS && place > 0 && place < 4;
      expect(ui_pin_showing() == !arrows_away, "kids buttons: the chosen buttons open the PIN page");
      if (ui_pin_showing()) kids_press(UI_KEY_EXIT, 1);
      to_kids_place(place > 5 ? place : 0);
      press_leave_row(UI_KIDS_ARROWS);
      expect(ui_pin_showing(), "kids buttons: the arrows always open it");
      expect_held("the PIN page", UI_KEY_RIGHT);
      if (ui_pin_showing()) kids_press(UI_KEY_EXIT, 1);
    }
  }
  end_kids_checks();
}

static void capture_locked_hint(lv_display_t *display, const char *directory) {
  start_kids_checks();
  kids_host_open();
  to_kids_place(0);
  capture(display, directory, "kids-q1-locked");
  kids_press(UI_KEY_MENU, 1);
  capture(display, directory, "kids-q2-locked-menu-pressed");
  run_for(10500);
  expect(shown_label(lv_screen_active(), "Parents") != NULL, "kids: the long hint goes");
  static struct ui_kids_rules chosen;
  for (int buttons = 0; buttons < UI_KIDS_SEQUENCE_COUNT; buttons++) {
    kids_menu_saved_copy(&chosen);
    chosen.buttons = (enum ui_kids_sequence)buttons;
    kids_host_save(&chosen);
    kids_host_leave();
    ui_show_kids_row();
    char name[64];
    snprintf(name, sizeof name, "kids-q3-help-buttons-%d", buttons);
    capture_help(display, directory, name);
  }
  end_kids_checks();
}

static void check_open_agents(void) {
  const struct ui_agent_box box = {.kids_menu = 1, .kids_unlocked = 1};
  to_open_place(0);
  expect(ui_agent_may(UI_AGENT_PLAY, &box) == UI_AGENT_OK &&
    ui_agent_may(UI_AGENT_PICTURE, &box) == UI_AGENT_KIDS_OPEN &&
    ui_agent_press(UI_KEY_BACK, &box) == UI_AGENT_KIDS_OPEN && ui_kids_in_use(),
    "kids open: an AI app can play, and sends no key");
  expect(ui_agent_channel_refusal(2) == UI_AGENT_OK,
    "kids open: a channel that is not chosen can play after the kids menu closes");
}

static void capture_open_kids(lv_display_t *display, const char *directory) {
  to_open_place(0);
  capture(display, directory, "kids-o1-new-box");
  kids_host_leave();
  ui_show_kids_row();
  run_for(1000);
  expect(ui_kids_still_held(), "kids open: the picture beside the menu is there");
  capture(display, directory, "kids-o2-menu-row");
  capture_help(display, directory, "kids-o3-help-row");
  const struct ui_channel nothing = {.number = 2, .name = "ABC TV", .uuid = "a0"};
  kids_menu_find(&nothing, 1, NULL, 0);
  ui_kids_rules_changed();
  kids_host_open();
  capture(display, directory, "kids-o4-no-channels");
  kids_host_find();
  const int64_t start = kids_channels[1].now_start;
  kids_channels[1].now_start = kids_channels[3].now_start = 0;
  kids_host_channels();
  run_for(RETURN_WAIT_MS);
  kids_press(UI_KEY_UP, 2);
  kids_press(UI_KEY_OK, 1);
  expect(!ui_watching(), "kids open: nothing plays before the guide is there");
  capture_after(display, directory, "kids-o5-no-guide", 300);
  kids_channels[1].now_start = kids_channels[3].now_start = start;
  kids_host_channels();
}

static void capture_beside_menu(lv_display_t *display, const char *directory) {
  static struct ui_kids_rules chosen;
  start_open_kids(KIDS_PIN, 1);
  ui_show_kids_row();
  capture(display, directory, "kids-p1-beside-menu");
  kids_menu_saved_copy(&chosen);
  chosen.locked = 1;
  chosen.bedtime.on = 1;
  kids_host_save(&chosen);
  kids_clock(SAMPLE_NOW, 1);
  ui_show_kids_row();
  run_for(2500);
  expect(ui_kids_still_held() && !ui_kids_in_use(), "kids: bedtime shows beside the menu");
  capture(display, directory, "kids-p2-beside-menu-bedtime");
  chosen.bedtime.on = 0;
  chosen.channel_count = chosen.series_count = chosen.game_count = 0;
  kids_host_save(&chosen);
  run_for(2500);
  expect(!ui_kids_still_held(), "kids: no picture with nothing chosen");
  capture(display, directory, "kids-p3-beside-menu-nothing");
  end_kids_checks();
}

#define NOT_FOR_KIDS "This show isn't for kids. Choose another one."

static void rate_kids_channels(int nickelodeon, int abc_kids) {
  kids_channels[1].now_rating = nickelodeon;
  kids_channels[3].now_rating = abc_kids;
  kids_host_channels();
}

static void expect_first_two(const char *first, const char *second, const char *what) {
  ui_kids_shelves_focus_first();
  const int first_right = !strcmp(ui_kids_shelves_focused(), first);
  kids_press(UI_KEY_RIGHT, 1);
  expect(first_right && !strcmp(ui_kids_shelves_focused(), second), what);
}

static void check_locked_card_answers(lv_display_t *display, const char *directory) {
  rate_kids_channels(UI_RATING_PG, UI_RATING_G);
  to_open_place(0);
  expect(!strcmp(ui_kids_shelves_focused(), "a3"), "kids cards: the first card can play");
  capture(display, directory, "kids-t1-locked-last");
  expect_first_two("a3", "a1", "kids cards: a card with a padlock comes last");
  kids_press(UI_KEY_OK, 1);
  run_for(100);
  expect(text_shown(lv_screen_active(), NOT_FOR_KIDS) && !ui_watching() && !ui_pin_showing(),
    "kids cards: OK on a padlock says why");
  capture_now(display, directory, "kids-t2-not-for-kids");
  rate_kids_channels(UI_RATING_G, UI_RATING_PG);
  run_for(100);
  expect(!strcmp(ui_kids_shelves_focused(), "a1"), "kids cards: the focus stays on its card");
  kids_press(UI_KEY_LEFT, 1);
  expect(!strcmp(ui_kids_shelves_focused(), "a3"), "kids cards: no card moves while they show");
  run_for(4200);
  expect(!ui_kids_head_message_showing(), "kids cards: the answer goes after 4 seconds");
  kids_press(UI_KEY_RIGHT, 1);
  kids_press(UI_KEY_OK, 1);
  run_for(300);
  expect(ui_watched_channel_number() == 13, "kids cards: the card plays now");
  kids_press(UI_KEY_BACK, 1);
  run_for(200);
  expect(!strcmp(ui_kids_shelves_focused(), "a1"), "kids cards: Back keeps the card that played");
  expect_first_two("a1", "a3", "kids cards: a return puts the padlock last again");
}

static void check_card_stops_being_for_kids(void) {
  rate_kids_channels(UI_RATING_G, UI_RATING_G);
  to_open_place(1);
  expect(ui_watched_channel_number() == 13, "kids cards: Nickelodeon plays");
  rate_kids_channels(UI_RATING_PG, UI_RATING_G);
  ui_kids_stop();
  expect(!strcmp(ui_kids_shelves_focused(), "a3"),
    "kids cards: the focus leaves a card that got a padlock");
}

static void check_stopped_programme_answer(lv_display_t *display, const char *directory) {
  static const enum ui_kids_refusal refusals[] = {UI_KIDS_ABOVE_LIMIT, UI_KIDS_UNRATED,
    UI_KIDS_CLOSED};
  static const char *const answers[] = {NOT_FOR_KIDS,
    "The guide has a gap here. Choose another one.", NULL};
  const int64_t start = kids_channels[1].now_start;
  for (int i = 0; i < 3; i++) {
    rate_kids_channels(UI_RATING_G, UI_RATING_G);
    to_open_place(1);
    expect(ui_watched_channel_number() == 13, "kids stop: Nickelodeon plays");
    if (i == 1) kids_channels[1].now_start = 0;
    rate_kids_channels(i ? UI_RATING_G : UI_RATING_PG, UI_RATING_G);
    ui_kids_stop_refused(refusals[i]);
    run_for(100);
    expect(!ui_watching() && ui_kids_over_menu(), "kids stop: the kids screen is back");
    expect(ui_kids_head_message_showing() == (answers[i] != NULL) &&
      (!answers[i] || text_shown(lv_screen_active(), answers[i])),
      "kids stop: a programme that stops says why");
    if (!i) capture_now(display, directory, "kids-t7-stopped-at-the-limit");
    run_for(4300);
    expect(!ui_kids_head_message_showing(), "kids stop: the message goes after 4 seconds");
    kids_channels[1].now_start = start;
  }
}

static void check_first_shelf_that_plays(lv_display_t *display, const char *directory) {
  rate_kids_channels(UI_RATING_PG, UI_RATING_PG);
  to_open_place(0);
  expect(!strcmp(ui_kids_shelves_focused(), "Play School"),
    "kids cards: with no channel for kids, the first focus is on the recordings");
  capture(display, directory, "kids-t3-first-shelf");
  const int64_t start = kids_channels[1].now_start;
  for (int i = 0; i < KIDS_CHANNELS; i++) kids_channels[i].now_start = 0;
  kids_host_channels();
  kids_press(UI_KEY_UP, 1);
  kids_press(UI_KEY_OK, 1);
  run_for(100);
  expect(text_shown(lv_screen_active(), "The guide is still loading. Try again soon."),
    "kids cards: a guide that loads has its own words");
  capture_now(display, directory, "kids-t4-guide-loading");
  for (int i = 0; i < KIDS_CHANNELS; i++) {
    if (!strncmp(kids_channels[i].uuid, "a", 1)) kids_channels[i].now_start = start;
  }
  kids_channels[1].now_start = 0;
  rate_kids_channels(UI_RATING_PG, UI_RATING_PG);
  kids_press(UI_KEY_LEFT, 2);
  kids_press(UI_KEY_OK, 1);
  run_for(100);
  expect(text_shown(lv_screen_active(), "The guide has a gap here. Choose another one."),
    "kids cards: a gap in the guide has its own words");
  kids_channels[1].now_start = start;
}

static void check_beside_and_intro_order(lv_display_t *display, const char *directory) {
  rate_kids_channels(UI_RATING_PG, UI_RATING_G);
  kids_host_leave();
  ui_show_kids_row();
  run_for(1500);
  capture(display, directory, "kids-t5-beside-menu-order");
  const unsigned shown_version = ui_kids_shelves_version();
  kids_host_open();
  expect(ui_kids_shelves_version() == shown_version,
    "kids cards: the kids screen has the order of the picture beside the menu");
  kids_host_leave();
  check_intro_ends_on_menu(display, 0, 1);
}

static void check_answers_with_the_lock(lv_display_t *display, const char *directory) {
  start_kids_checks();
  kids_channels[1].now_rating = UI_RATING_PG;
  kids_host_open();
  to_kids_place(0);
  kids_press(UI_KEY_BACK, 1);
  run_for(100);
  expect(text_shown(lv_screen_active(), "Only a parent can leave Kids") && ui_kids_over_menu(),
    "kids cards: Back in a locked menu gets an answer and does not leave");
  capture_now(display, directory, "kids-t6-only-a-parent");
  kids_press(UI_KEY_RIGHT, 1);
  for (int i = 0; i < 40; i++) {
    kids_press(UI_KEY_OK, 1);
    run_for(100);
    expect_held("a card with a padlock", UI_KEY_OK);
    expect(!ui_pin_showing(), "kids cards: OK on a padlock opens no PIN page");
  }
  kids_clock(SEVEN_PM + 60 * 20, 1);
  expect(text_shown(lv_screen_active(), NOT_FOR_KIDS), "kids cards: the answer stays 4 seconds");
  run_for(4300);
  expect(text_shown(lv_screen_active(), "10 minutes until bedtime"),
    "kids cards: the bedtime message comes back after the answer");
  kids_clock(SEVEN_PM, 1);
  kids_channels[1].now_rating = UI_RATING_G;
  end_kids_checks();
}

static void check_locked_cards(lv_display_t *display, const char *directory) {
  start_open_kids(NULL, 1);
  check_locked_card_answers(display, directory);
  check_card_stops_being_for_kids();
  check_stopped_programme_answer(display, directory);
  check_first_shelf_that_plays(display, directory);
  check_beside_and_intro_order(display, directory);
  rate_kids_channels(UI_RATING_G, UI_RATING_G);
  end_kids_checks();
  check_answers_with_the_lock(display, directory);
}

static void check_open_kids(lv_display_t *display, const char *directory) {
  if (!ui_kids_available()) return;
  capture_beside_menu(display, directory);
  check_locked_cards(display, directory);
  capture_locked_hint(display, directory);
  check_refused_lock(display, directory);
  check_buttons_to_leave();
  start_open_kids(NULL, 0);
  capture_open_kids(display, directory);
  end_kids_checks();
  for (int box = 0; box < 2; box++) {
    start_open_kids(box ? KIDS_PIN : NULL, 1);
    if (!box) {
      to_open_place(0);
      capture(display, directory, "kids-o6-recordings");
    }
    check_backs_reach_menu();
    check_open_keys();
    check_held_back();
    check_random_open_keys(box ? 2000 : 12000);
    check_open_agents();
    end_kids_checks();
  }
  start_open_kids(NULL, 1);
  check_lock_goes_on();
  end_kids_checks();
}
