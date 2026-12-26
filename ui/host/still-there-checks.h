#define STILL_THERE_QUIET_MS (10 * 60 * 1000)
#define STILL_THERE_FILE_QUIET_MS (30 * 60 * 1000)
#define STILL_THERE_WAIT_MS (5 * 60 * 1000)
#define STILL_THERE_SHORT_QUIET 20
#define STILL_THERE_SHORT_WAIT 15
#define STILL_THERE_TENNIS 1
#define STILL_THERE_RUNNER 3
#define STILL_THERE_GOLF 4
#define STILL_THERE_RACER 5
#define STILL_THERE_PAGE_WAIT_MS 40000
#define STILL_THERE_LINES 3
#define KEEP_PLAYING_WORDS "Press any button to keep playing."

static int still_there_counts[UI_STILL_THERE_CLOSED + 1];
static char still_there_game[UI_TEXT];
static int still_there_seconds;
static int runner_best_saved;

static void note_still_there_step(enum ui_still_there_step step, const char *game, int seconds) {
  still_there_counts[step]++;
  still_there_seconds = seconds;
  snprintf(still_there_game, sizeof still_there_game, "%s", game);
}

static void expect_steps(int shown, int answered, int closed, const char *what) {
  char check[200];
  snprintf(check, sizeof check, "still there: %s (shown %d, answered %d, closed %d)", what,
    still_there_counts[UI_STILL_THERE_SHOWN], still_there_counts[UI_STILL_THERE_ANSWERED],
    still_there_counts[UI_STILL_THERE_CLOSED]);
  expect(still_there_counts[UI_STILL_THERE_SHOWN] == shown &&
    still_there_counts[UI_STILL_THERE_ANSWERED] == answered &&
    still_there_counts[UI_STILL_THERE_CLOSED] == closed, check);
  memset(still_there_counts, 0, sizeof still_there_counts);
}

static void use_short_times(void) {
  const struct ui_still_there_times times = {STILL_THERE_SHORT_QUIET, STILL_THERE_SHORT_WAIT};
  ui_still_there_set_test_times(&times);
}

static void start_short_game(enum page_game game) {
  start_page_game(game);
  use_short_times();
}

static void wait_for_question(void) {
  run_for(STILL_THERE_SHORT_QUIET * 1000 + 500);
  expect(ui_still_there_asking() && !game_frames_cover_pages(),
    "still there: the question shows over the paused game");
  run_for(600);
}

static int question_on_top(void) {
  return ui_still_there_on_top() && words_shown("Are you still there?") && !words_shown("Resume");
}

static int pause_menu_on_top(void) {
  return !ui_still_there_asking() && ui_notice_shown() == UI_NOTICE_NONE && ui_game_playing() &&
    words_shown("Resume");
}

static void press_after_answer(enum ui_key key) {
  run_for(400);
  press(key, 1);
}

static const char *label_with(lv_obj_t *object, const char *words) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return NULL;
  if (lv_obj_check_type(object, &lv_label_class) && strstr(lv_label_get_text(object), words)) {
    return lv_label_get_text(object);
  }
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    const char *found = label_with(lv_obj_get_child(object, i), words);
    if (found) return found;
  }
  return NULL;
}

static const char *question_words(void) {
  static char plain[UI_LONG_TEXT];
  const char *shown = label_with(lv_screen_active(), "button to keep");
  size_t used = 0;
  for (const char *c = shown ? shown : ""; *c && used < sizeof plain - 1; c++) {
    if ((unsigned char)*c == 0xc2) continue;
    plain[used++] = (unsigned char)*c == 0xa0 ? ' ' : *c;
  }
  plain[used] = '\0';
  return plain;
}

static void expect_question_words(const char *time, const char *place) {
  char wanted[UI_LONG_TEXT];
  snprintf(wanted, sizeof wanted, KEEP_PLAYING_WORDS "\nThis game closes in %s.%s", time,
    place ? "\n" : "");
  if (place) strncat(wanted, place, sizeof wanted - strlen(wanted) - 1);
  char check[UI_LONG_TEXT * 3];
  snprintf(check, sizeof check, "still there: the words are \"%s\", not \"%s\"", wanted,
    question_words());
  expect(!strcmp(question_words(), wanted), check);
  const char *shown = label_with(lv_screen_active(), "button to keep");
  lv_point_t size;
  lv_text_get_size(&size, shown ? shown : "", ui_fonts.body, 0, 0, ui_px(620) - 2 * ui_px(32),
    LV_TEXT_FLAG_NONE);
  const int lines = size.y / lv_font_get_line_height(ui_fonts.body);
  expect(lines == (place ? STILL_THERE_LINES : STILL_THERE_LINES - 1),
    "still there: each sentence has a line of its own");
}

static void run_until_seconds_shown(const char *time) {
  for (int spent = 0; spent < 20000 && !strstr(question_words(), time); spent += 50) run_for(50);
}

static void check_real_times(lv_display_t *display, const char *directory) {
  start_page_game(PAGE_OVER_BOARD);
  run_for(STILL_THERE_QUIET_MS - 2000);
  expect(!ui_still_there_asking(), "still there: no question before 10 minutes with no button");
  run_for(3000);
  expect(question_on_top() && sprite_board.paused, "still there: Snake pauses after 10 minutes");
  expect_question_words("5 minutes", NULL);
  capture_sprite_board(display, directory, "still-there-snake");
  static const char *const minutes[] = {"4 minutes", "3 minutes", "2 minutes", "1 minute"};
  for (int i = 0; i < 4; i++) {
    run_for(57000);
    expect_question_words(minutes[i], NULL);
  }
  for (int left = 59; left > 1; left--) {
    char time[UI_TEXT];
    snprintf(time, sizeof time, "%d seconds", left);
    run_until_seconds_shown(time);
    expect_question_words(time, NULL);
  }
  run_until_seconds_shown("1 second");
  expect_question_words("1 second", NULL);
  capture_sprite_board(display, directory, "still-there-last-second");
  run_for(1500);
  expect(!ui_game_playing() && ui_notice_shown() == UI_NOTICE_NONE && !sprite_board.running,
    "still there: Snake closes after 5 minutes with no answer");
  expect(!strcmp(still_there_game, "snake") && still_there_seconds == STILL_THERE_WAIT_MS / 1000,
    "still there: the last step names the game and the wait");
  expect_steps(1, 0, 1, "one question and one close");
}

static void check_file_times(lv_display_t *display, const char *directory) {
  page_file_quits = 0;
  start_page_game(PAGE_OVER_FILE);
  run_for(STILL_THERE_FILE_QUIET_MS - 2000);
  expect(!ui_still_there_asking(), "still there: a game file is not asked before 30 minutes");
  run_for(3000);
  expect(question_on_top() && page_file_paused && !strstr(question_words(), "place"),
    "still there: the question says nothing of the place before the save");
  for (int turn = 0; turn < 2; turn++) {
    ui_game_set_place(UI_GAME_PLACE_LOST);
    run_for(300);
    expect_question_words("5 minutes", UI_PLACE_LOST_TEXT ".");
    if (!turn) capture_sprite_board(display, directory, "still-there-file-lost");
    ui_game_set_place(UI_GAME_PLACE_SAVED);
    run_for(300);
    expect_question_words("5 minutes", "Your place is saved.");
  }
  capture_sprite_board(display, directory, "still-there-file");
  run_for(STILL_THERE_WAIT_MS);
  expect(!ui_game_playing() && page_file_quits == 1 && !strcmp(still_there_game, "file"),
    "still there: the game file closes as Exit does");
  expect_steps(1, 0, 1, "one question and one close of a game file");
  start_page_game(PAGE_OVER_FILE);
  for (int turn = 0; turn < 2; turn++) {
    press(UI_KEY_BACK, 1);
    expect(!label_with(lv_screen_active(), UI_PLACE_LOST_TEXT),
      "still there: the pause menu says nothing before a failed save");
    ui_game_set_place(UI_GAME_PLACE_LOST);
    expect(label_with(lv_screen_active(), UI_PLACE_LOST_TEXT) != NULL,
      "still there: the pause menu says that the place could not be saved");
    if (!turn) capture_sprite_board(display, directory, "still-there-paused-lost");
    press(UI_KEY_BACK, 1);
    ui_game_set_place(UI_GAME_PLACE_UNKNOWN);
  }
  ui_game_quit();
}

static void check_answers(enum page_game game) {
  start_short_game(game);
  for (int turn = 0; turn < 2; turn++) {
    run_for(STILL_THERE_SHORT_QUIET * 1000 + 300);
    expect(question_on_top(), "still there: the question shows");
    press(UI_KEY_OK, 1);
    ui_still_there_note_use();
    expect(!ui_still_there_take_key(UI_KEY_VOLUME_UP, 0) && question_on_top(),
      "still there: a press in the first half second does not answer, and volume still acts");
    run_for(600);
    expect(ui_still_there_take_key(UI_KEY_OK, 1) && question_on_top(),
      "still there: a button held from before does not answer");
    const enum ui_key key = turn ? UI_KEY_VOLUME_UP : UI_KEY_OK;
    expect(ui_still_there_take_key(key, 0) && pause_menu_on_top(),
      "still there: any button answers and leaves the pause menu");
    run_for(100);
    expect(ui_still_there_take_key(key, 0) && ui_still_there_take_key(key, 1),
      "still there: the same button, still held, does nothing in the pause menu");
    run_for(500);
    expect(ui_still_there_take_key(key, 1) && pause_menu_on_top(),
      "still there: also after a while");
    press_after_answer(UI_KEY_OK);
    expect(game_frames_cover_pages(), "still there: a new OK goes on with the game");
  }
  for (int held_ms = 0; held_ms < STILL_THERE_SHORT_QUIET * 1000 + 500; held_ms += 100) {
    ui_still_there_take_key(UI_KEY_UP, 1);
    run_for(100);
  }
  expect(question_on_top(), "still there: a held button does not put the question off");
  run_for(600);
  press(UI_KEY_EXIT, 1);
  expect(pause_menu_on_top(), "still there: Exit answers and does not close the game");
  press_after_answer(UI_KEY_BACK);
  for (int turn = 0; turn < 4; turn++) {
    run_for(STILL_THERE_SHORT_QUIET * 1000 - 3000);
    if (turn % 2) ui_still_there_note_use();
    else ui_still_there_take_key(UI_KEY_VOLUME_DOWN, 0);
  }
  expect(!ui_still_there_asking(), "still there: each new press starts the time again");
  ui_game_quit();
  expect_steps(3, 3, 0, "three questions and three answers");
}

static void check_fast_presses(void) {
  start_short_game(PAGE_OVER_BOARD);
  for (int turn = 0; turn < 2; turn++) {
    wait_for_question();
    int presses = 0;
    while (!game_frames_cover_pages() && presses < 20) {
      press(UI_KEY_OK, 1);
      presses++;
      run_for(100);
    }
    expect(presses <= 5, "still there: new presses soon act on the pause menu");
  }
  ui_game_quit();
  expect_steps(2, 2, 0, "two fast answers");
}

static char pin_over_question[8];

static enum ui_pin_answer note_pin_over_question(const char *pin, int *wait_seconds) {
  (void)wait_seconds;
  snprintf(pin_over_question, sizeof pin_over_question, "%s", pin);
  return UI_PIN_RIGHT;
}

static void check_fast_pin_over_question(void) {
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){
    .check = note_pin_over_question});
  start_short_game(PAGE_OVER_BOARD);
  for (int turn = 0; turn < 2; turn++) {
    wait_for_question();
    open_locked_pairing_page();
    run_for(600);
    pin_over_question[0] = 0;
    type_pin_keys("1");
    expect(!ui_still_there_take_key(UI_KEY_DIGIT_1, 1),
      "still there: a held button goes to the page over the question");
    type_pin("123");
    expect(!strcmp(pin_over_question, "1123") && !ui_pin_showing(),
      "still there: a PIN page over the question takes two fast presses of one digit");
    hide_locked_pairing_page();
    expect(pause_menu_on_top(), "still there: the PIN page ends on the pause menu");
    press_after_answer(UI_KEY_BACK);
  }
  ui_game_quit();
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  expect_steps(2, 2, 0, "a PIN over the question");
}

static void check_lost_question(void) {
  for (int turn = 0; turn < 2; turn++) {
    start_short_game(PAGE_OVER_BOARD);
    wait_for_question();
    raise_sample_notice(UI_NOTICE_SLEEP, "Going to standby in 60 seconds", "", "", "");
    raise_sample_notice(UI_NOTICE_RECORDING, "Recording soon", "", "OK", "Cancel");
    run_for(1000);
    ui_hide_notice(UI_NOTICE_RECORDING);
    ui_hide_notice(UI_NOTICE_SLEEP);
    if (turn) expect(ui_still_there_take_key(UI_KEY_OK, 0) && pause_menu_on_top(),
      "still there: a press before the question is back only answers");
    if (!turn) {
      run_for(300);
      expect(question_on_top(), "still there: the question comes back after two other notices");
      run_for(STILL_THERE_SHORT_WAIT * 1000);
      expect(!ui_game_playing(), "still there: and closes the game");
    }
    ui_game_quit();
    expect_steps(1, turn, !turn, "a question behind two notices");
  }
}

static void check_old_test_times(void) {
  for (int turn = 0; turn < 2; turn++) {
    use_short_times();
    run_for(11 * 60 * 1000);
    start_page_game(PAGE_OVER_BOARD);
    run_for((STILL_THERE_SHORT_QUIET + 5) * 1000);
    expect(!ui_still_there_asking(), "still there: the short times end by themselves");
    ui_game_quit();
  }
  expect_steps(0, 0, 0, "old short times");
}

static void check_pad_answers(void) {
  start_short_game(PAGE_OVER_FILE);
  for (int turn = 0; turn < 4; turn++) {
    wait_for_question();
    const int buttons_first = turn % 2;
    if (buttons_first) ui_still_there_note_use();
    press(UI_KEY_OK, 1);
    if (!buttons_first) ui_still_there_note_use();
    expect(pause_menu_on_top(), "still there: one press of a pad answers once, in either order");
    press_after_answer(UI_KEY_BACK);
    expect(game_frames_cover_pages(), "still there: and the next press goes on");
  }
  for (int turn = 0; turn < 2; turn++) {
    wait_for_question();
    ui_apply_key(UI_KEY_BACK);
    expect(question_on_top(), "still there: no other way takes the question off the screen");
    ui_still_there_note_use();
    expect(pause_menu_on_top(), "still there: a pad button with no key in the menus answers");
    press_after_answer(UI_KEY_BACK);
  }
  ui_game_quit();
  expect_steps(6, 6, 0, "six answers of a pad");
}

static void check_closes_twice(enum page_game game) {
  for (int turn = 0; turn < 2; turn++) {
    start_short_game(game);
    wait_for_question();
    run_for(STILL_THERE_SHORT_WAIT * 1000);
    expect(!ui_game_playing() && ui_notice_shown() == UI_NOTICE_NONE && !words_shown("Resume"),
      "still there: with no answer the game closes and nothing of it stays");
    start_page_game(game);
    run_for((STILL_THERE_SHORT_QUIET + 5) * 1000);
    expect(!ui_still_there_asking(), "still there: the short times end with the game");
    ui_game_quit();
    expect_steps(1, 0, 1, "one close");
  }
}

static void expect_never_asked(const char *what) {
  char check[160];
  snprintf(check, sizeof check, "still there: %s is not asked and lets the box go to standby",
    what);
  use_short_times();
  expect(ui_game_playing() && !ui_game_runs_alone(), check);
  run_for(STILL_THERE_SHORT_QUIET * 4000);
  expect(ui_game_playing() && !ui_still_there_asking() && !ui_game_runs_alone(), check);
  expect_steps(0, 0, 0, what);
}

static void check_never_asked(void) {
  for (int game = 0; game < PAGE_GAMES; game++) {
    start_page_game(game);
    expect(ui_game_runs_alone(), "still there: a game that runs holds standby off");
    press(UI_KEY_BACK, 1);
    expect_never_asked("a paused game");
    ui_game_quit();
  }
  use_page_games(0);
  ui_set_game_tips_seen(ALL_GAME_TIPS_SEEN);
  ui_games_play_built_in(STILL_THERE_GOLF);
  run_for(COVER_OK_GUARD_MS);
  press(UI_KEY_OK, 1);
  run_for(500);
  expect_never_asked("Mini golf");
  ui_game_quit();
  set_game_choices(STILL_THERE_TENNIS, GAME_DIFFICULTY_NORMAL, 1, 0);
  ui_games_play_built_in(STILL_THERE_TENNIS);
  run_for(500);
  for (int second = 0; second < 120 && ui_game_runs_alone(); second++) run_for(1000);
  expect(words_shown("Play again"), "still there: Tennis ends by itself");
  expect_never_asked("an end card");
  for (int turn = 0; turn < 2; turn++) {
    raise_sample_notice(UI_NOTICE_SLEEP, "Going to standby in 60 seconds", "", "", "");
    expect(!words_shown("Resume"), "still there: no pause menu over an end card");
    ui_hide_notice(UI_NOTICE_SLEEP);
    expect(words_shown("Play again") && !words_shown("Resume"),
      "still there: the end card is there after the standby warning");
  }
  ui_leave_for_standby();
  expect(words_shown("Play again") && !words_shown("Resume"),
    "still there: also after standby");
  ui_game_quit();
  use_page_games(1);
  sprite_board.ready_held = 1;
  ui_games_play_built_in(SNAKE_SPRITES_GAME);
  run_for(100);
  expect(ui_game_load_showing() && !ui_game_runs_alone(), "still there: a load does not count");
  release_sprite_board_ready();
  ui_game_quit();
}

static void check_page_over_question(const struct game_page *page, enum page_game game) {
  start_short_game(game);
  for (int turn = 0; turn < 2; turn++) {
    wait_for_question();
    page->open();
    if (page->open == open_reminder_page) {
      expect_page(question_on_top(), page, "waits behind the question");
      press(UI_KEY_OK, 1);
      expect_page(ui_notice_shown() == UI_NOTICE_REMINDER, page, "shows after the answer");
      page->close();
    } else {
      expect_page(page->showing() && !ui_still_there_on_top(), page, "shows over the question");
      if (page->open != open_pairing_page) run_for(STILL_THERE_PAGE_WAIT_MS / 4);
      page->close();
      if (page->close == close_page_by_back) {
        expect_page(!ui_still_there_asking(), page, "a press on the page answers the question too");
      } else {
        expect_page(question_on_top(), page, "leaves the question that was there");
        press_after_answer(UI_KEY_OK);
      }
    }
    expect_page(!page->showing() && pause_menu_on_top(), page, "ends on the pause menu");
    press_after_answer(UI_KEY_BACK);
    expect_page(game_frames_cover_pages(), page, "Back goes on after the question");
  }
  ui_game_quit();
  expect_steps(2, 2, 0, page->name);
}

static void check_page_holds_wait(void) {
  start_short_game(PAGE_OVER_BOARD);
  wait_for_question();
  open_clash_page();
  run_for(STILL_THERE_PAGE_WAIT_MS);
  expect(ui_game_playing() && ui_still_there_asking() && ui_clash_open(),
    "still there: the wait stands still under another page");
  ui_clash_hide();
  run_for(STILL_THERE_SHORT_WAIT * 1000 - 2000);
  expect(question_on_top(), "still there: and goes on after it");
  run_for(3000);
  expect(!ui_game_playing(), "still there: until the game closes");
  expect_steps(1, 0, 1, "one close after a page");
}

static void check_tv_over_question(enum tv_way way, enum page_game game) {
  for (int turn = 0; turn < 4; turn++) {
    start_short_game(game);
    wait_for_question();
    ask_for_tv(way);
    expect(!ui_still_there_asking(), "still there: a channel from the phone answers");
    if (turn % 2) {
      ui_player_update(UI_PLAYER_FAILED, "All tuners are busy");
      expect(pause_menu_on_top() && !ui_watching(),
        "still there: with no free tuner the paused game stays");
      ui_game_quit();
    } else {
      ui_player_update(UI_PLAYER_PLAYING, "");
      expect(!ui_game_playing() && ui_watching() && ui_notice_shown() == UI_NOTICE_NONE,
        "still there: the TV shows and the question is gone");
      if (!ui_stop_live()) ui_stop_watching();
    }
    expect_steps(1, 1, 0, "one answer from the phone");
  }
}

static void check_other_moments(enum page_game game) {
  for (int turn = 0; turn < 2; turn++) {
    start_short_game(game);
    wait_for_question();
    expect(ui_follow_recording(0) && question_on_top(),
      "still there: a recording that starts leaves the question");
    raise_sample_notice(UI_NOTICE_SLEEP, "Going to standby in 60 seconds", "", "", "");
    run_for(STILL_THERE_PAGE_WAIT_MS);
    expect(ui_notice_shown() == UI_NOTICE_SLEEP && ui_still_there_asking(),
      "still there: the standby countdown shows over the question");
    if (turn) ui_hide_notice(UI_NOTICE_SLEEP);
    if (turn) expect(question_on_top(), "still there: the question comes back after it");
    run_for(600);
    press(UI_KEY_OK, 1);
    expect(pause_menu_on_top(), "still there: one press ends both");
    press_after_answer(UI_KEY_BACK);
    wait_for_question();
    ui_leave_for_standby();
    run_for(STILL_THERE_PAGE_WAIT_MS);
    expect(pause_menu_on_top(), "still there: standby ends the question and keeps the paused game");
    press(UI_KEY_BACK, 1);
    expect(game_frames_cover_pages(), "still there: Back goes on after standby");
    ui_game_quit();
    expect_steps(2, 1, 0, "two questions, one answer");
  }
}

static void check_update_over_question(void) {
  start_short_game(PAGE_OVER_BOARD);
  wait_for_question();
  ui_show_updating();
  run_for(STILL_THERE_PAGE_WAIT_MS);
  expect(ui_updating_showing() && ui_game_playing() && !ui_still_there_on_top(),
    "still there: the update page stays over the question");
  ui_game_quit();
}

static void check_next_game(void) {
  for (int turn = 0; turn < 2; turn++) {
    start_page_game(PAGE_OVER_BOARD);
    if (turn) ui_games_play_path(PAGE_GAME_FILE);
    use_short_times();
    wait_for_question();
    if (turn) ui_games_play_built_in(SNAKE_SPRITES_GAME);
    else ui_games_play_path(PAGE_GAME_FILE);
    run_for(500);
    expect(!ui_still_there_asking() && ui_notice_shown() == UI_NOTICE_NONE &&
      game_frames_cover_pages(), "still there: another game starts without the old question");
    run_for(STILL_THERE_PAGE_WAIT_MS);
    expect(game_frames_cover_pages(), "still there: and the old wait does not close it");
    ui_game_quit();
    expect_steps(1, 0, 0, "one question that went with its game");
  }
}

static void check_still_there_in_kids(void) {
  ui_set_still_there_handler(note_still_there_step);
  memset(still_there_counts, 0, sizeof still_there_counts);
  for (int turn = 0; turn < 3; turn++) {
    to_kids_place(3);
    ui_games_play_built_in(STILL_THERE_RACER);
    for (int tries = 0; tries < 10 && !ui_game_runs_alone(); tries++) {
      run_for(COVER_OK_GUARD_MS);
      kids_press(UI_KEY_OK, 1);
      run_for(300);
    }
    expect(ui_game_runs_alone(), "still there: the game runs in Kids");
    use_short_times();
    wait_for_question();
    expect(!ui_pin_showing() && question_on_top(), "still there: Kids asks with no PIN");
    if (turn == 0) {
      expect(ui_still_there_take_key(UI_KEY_MENU, 0) && ui_game_playing(),
        "still there: Menu only answers in Kids");
      ui_kids_stop();
    }
    if (turn == 1) run_for(STILL_THERE_SHORT_WAIT * 1000);
    if (turn == 2) ui_kids_stop();
    expect(!ui_game_playing() && ui_notice_shown() == UI_NOTICE_NONE && ui_kids_over_menu(),
      "still there: the game closes to the Kids menu, also at bedtime");
    expect_steps(1, turn == 0, turn == 1, "one question in Kids");
  }
  ui_set_still_there_handler(NULL);
}

static void note_runner_best(const char *game, int best) {
  if (strcmp(game, "Runner zones")) return;
  runner_best_saved = best;
}

static struct runner_game *open_lvgl_runner(void) {
  const struct ui_games_handlers handlers = {ignore_game_file, ignore_game_pause,
    ignore_game_action, ignore_game_action, ignore_game_key, note_runner_best, ignore_game_sound,
    note_deleted_game, note_cleared_game, ignore_game_sound, ignore_game_pause, NULL, NULL, NULL,
    NULL, NULL};
  ui_set_games_handlers(&handlers);
  ui_set_board_handlers(&(struct ui_board_handlers){0});
  ui_games_play_built_in(STILL_THERE_RUNNER);
  run_for(COVER_OK_GUARD_MS);
  if (ui_games_intro_open()) press(UI_KEY_OK, 1);
  run_for(300);
  return (struct runner_game *)ui_games_runner();
}

static void end_runner_at(struct runner_game *game, int points) {
  stage_runner(game, 141000);
  game->lives = 1;
  game->shields = 0;
  game->chip_points = 0;
  game->metre_points = points;
  game->score = points;
  add_staged_chip(game, RUNNER_X + 200.0f, 0, RUNNER_YELLOW_CHIP);
  add_staged_hazard(game, (struct runner_hazard){RUNNER_X + 700.0f, RUNNER_CHIP, RUNNER_STACK, 2,
    0});
}

static void check_runner_best(lv_display_t *display, const char *directory) {
  set_game_choices(STILL_THERE_RUNNER, GAME_DIFFICULTY_NORMAL, 0, 0);
  ui_set_game_best("Runner zones", 5000);
  end_runner_at(open_lvgl_runner(), RUNNER_TOP_SCORE - 5);
  run_for(700);
  expect(ui_games_runner()->score == RUNNER_TOP_SCORE && words_shown("999"),
    "top score: the Runner on the menu layer stops at the top score");
  capture_after(display, directory, "runner-top-score-plain", 20);
  run_for(6000);
  expect(runner_best_saved == RUNNER_TOP_SCORE,
    "top score: the best that is saved is the top score");
  capture_after(display, directory, "runner-top-score-card", 2000);
  ui_game_quit();
  open_lvgl_runner();
  expect(words_shown("Best: 9,999,999"), "top score: the best shows as 9,999,999");
  capture_after(display, directory, "runner-top-score-best", 20);
  ui_game_quit();
  ui_set_game_best("Runner zones", 123456789);
  runner_best_saved = 0;
  end_runner_at(open_lvgl_runner(), RUNNER_TOP_SCORE + 5);
  expect(words_shown("Best: 9,999,999"), "top score: an older best above it shows as 9,999,999");
  run_for(8000);
  expect(!runner_best_saved, "top score: and the same score is no new best");
  ui_game_quit();
  ui_set_game_best("Runner zones", 0);
}

static unsigned steer_runner_rules(struct runner_game *game) {
  const int due = runner_press_due(game) || runner_extra_due(game);
  return (due ? runner_press(game) : 0) | runner_advance(game, 20);
}

static unsigned take_staged_chip(struct runner_game *game) {
  game->hazard_count = 0;
  game->platform_count = 0;
  for (int i = 0; i < RUNNER_PICKUPS; i++) game->pickups[i].shown = 0;
  add_staged_chip(game, RUNNER_X + RUNNER_SIZE / 2, game->height, RUNNER_YELLOW_CHIP);
  return runner_advance(game, 20);
}

struct best_note {
  char name[UI_TEXT];
  int best;
};

static struct best_note best_notes[8];
static int best_note_count;

static void note_any_best(const char *game, int best) {
  struct best_note *note = &best_notes[best_note_count++ % 8];
  snprintf(note->name, sizeof note->name, "%s", game);
  note->best = best;
}

static int best_noted(const char *name) {
  int best = 0;
  for (int i = 0; i < best_note_count && i < 8; i++) {
    if (!strcmp(best_notes[i].name, name)) best = best_notes[i].best;
  }
  return best;
}

struct best_game {
  int game;
  const char *name;
  int old_best;
  int score;
};

static const struct ui_games_handlers best_handlers = {ignore_game_file, ignore_game_pause,
  ignore_game_action, ignore_game_action, ignore_game_key, note_any_best, ignore_game_sound,
  note_deleted_game, note_cleared_game, ignore_game_sound, ignore_game_pause, NULL, NULL, NULL,
  NULL, NULL};

static void open_best_game(const struct best_game *of, enum game_difficulty level) {
  ui_set_games_handlers(&best_handlers);
  ui_set_board_handlers(&(struct ui_board_handlers){0});
  set_game_choices(of->game, level, 1, 0);
  char name[UI_TEXT];
  snprintf(name, sizeof name, "%s%s", of->name, level == GAME_DIFFICULTY_HARD ? " Hard" : "");
  ui_set_game_best(name, of->old_best);
  ui_games_play_built_in(of->game);
  run_for(COVER_OK_GUARD_MS);
  if (ui_games_intro_open()) press(UI_KEY_OK, 1);
  run_for(100);
  best_note_count = 0;
}

static void give_score(const struct best_game *of) {
  if (of->game == 0) ((struct snake_game *)ui_games_snake())->foods_eaten = of->score - 1;
  if (of->game == 1) ((struct tennis_game *)ui_games_tennis())->run_points = of->score;
  if (of->game == 2) ((struct bricks_game *)ui_games_bricks())->score = of->score;
  if (of->game == 3) ((struct runner_game *)ui_games_runner())->score = of->score;
  if (of->game == 5) ((struct racer_game *)ui_games_racer())->distance = of->score;
  if (of->game != 4) return;
  struct golf_game *golf = (struct golf_game *)ui_games_golf();
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    golf->strokes[hole] = 2;
    golf->holed[hole] = 1;
  }
  golf->hole = GOLF_HOLES - 1;
}

enum best_way { BEST_QUESTION, BEST_EXIT, BEST_STANDBY, BEST_PHONE, BEST_OTHER_GAME,
  BEST_RESTART, BEST_WAYS };

static void leave_best_game(enum best_way way) {
  if (way == BEST_QUESTION && ui_game_runs_alone()) {
    ui_still_there_set_test_times(&(struct ui_still_there_times){1, 1});
    run_for(3000);
    expect(!ui_game_playing(), "bests: the question closes the game");
  } else if (way == BEST_QUESTION) {
    ui_game_quit();
  }
  if (way == BEST_EXIT) press(UI_KEY_EXIT, 1);
  if (way == BEST_STANDBY) ui_leave_for_standby();
  if (way == BEST_OTHER_GAME) ui_games_play_built_in(STILL_THERE_TENNIS);
  if (way == BEST_RESTART) {
    ui_show_restarting();
    ui_restart_failed();
  }
  if (way != BEST_PHONE) return;
  ui_watch_channel(TV_WAY_CHANNEL);
  ui_player_update(UI_PLAYER_PLAYING, "");
}

static void expect_best(int passed, const struct best_game *of, int way, const char *what) {
  char check[160];
  snprintf(check, sizeof check, "bests: %s, way %d: %s", of->name, way, what);
  expect(passed, check);
}

static void check_bests_at_each_way(void) {
  static const struct best_game games[] = {{0, "Snake fence level", 3, 9}, {1, "Tennis", 4, 12},
    {2, "Bricks", 50, 700}, {3, "Runner zones", 5000, 80000}, {4, "Mini golf v2", 80, 36},
    {5, "Racer", 5000, 90000}};
  for (int i = 0; i < 6; i++) {
    const struct best_game *of = &games[i];
    for (enum best_way way = 0; way < BEST_WAYS; way++) {
      open_best_game(of, GAME_DIFFICULTY_NORMAL);
      give_score(of);
      leave_best_game(way);
      expect_best(best_noted(of->name) >= of->score, of, way, "the new best is saved");
      if (!ui_stop_live()) ui_stop_watching();
      ui_game_quit();
      open_best_game(of, GAME_DIFFICULTY_NORMAL);
      const struct best_game worse = {of->game, of->name, of->old_best,
        1};
      if (of->game != 4) give_score(&worse);
      leave_best_game(way);
      expect_best(!best_noted(of->name), of, way, "no new best saves nothing");
      if (!ui_stop_live()) ui_stop_watching();
      ui_game_quit();
    }
    open_best_game(of, GAME_DIFFICULTY_HARD);
    give_score(of);
    ui_game_quit();
    char hard[UI_TEXT];
    snprintf(hard, sizeof hard, "%s Hard", of->name);
    expect_best(best_noted(hard) == of->score && !best_noted(of->name), of, BEST_EXIT,
      "Hard has a best of its own");
    if (of->game == 4) continue;
    open_best_game(of, GAME_DIFFICULTY_FREE_PLAY);
    give_score(of);
    ui_game_quit();
    expect_best(!best_note_count, of, BEST_EXIT, "Free play saves no best");
  }
}

static void check_best_after_pause(void) {
  const struct best_game runner = {STILL_THERE_RUNNER, "Runner zones", 5000, 0};
  open_best_game(&runner, GAME_DIFFICULTY_NORMAL);
  struct runner_game *game = (struct runner_game *)ui_games_runner();
  end_runner_at(game, 700000);
  press(UI_KEY_BACK, 1);
  expect(best_noted("Runner zones") >= 700000 && best_noted("Runner distance") >= 141000,
    "bests: a pause keeps the score and the distance of Runner");
  press(UI_KEY_BACK, 1);
  run_for(8000);
  expect(words_shown("NEW BEST") && label_with(lv_screen_active(), "Old best: 5,000"),
    "bests: the end card still says that it is a new best");
  ui_game_quit();
  set_game_choices(STILL_THERE_RUNNER, GAME_DIFFICULTY_HARD, 0, 0);
  ui_set_game_best("Runner zones Hard", 0);
  ui_set_game_tips_seen(0);
  ui_games_play_built_in(STILL_THERE_RUNNER);
  expect(ui_games_intro_open(), "bests: the intro screen shows");
  best_note_count = 0;
  ui_game_quit();
  ui_set_game_tips_seen(ALL_GAME_TIPS_SEEN);
  expect(!best_note_count, "bests: leaving the intro screen saves no old score");
}

static void check_best_of_board(void) {
  for (int turn = 0; turn < 2; turn++) {
    const struct best_game snake = {SNAKE_SPRITES_GAME, "Snake fence level", 3, 0};
    ui_set_game_best(snake.name, snake.old_best);
    set_game_choices(SNAKE_SPRITES_GAME, GAME_DIFFICULTY_NORMAL, 0, 0);
    use_sprite_boards();
    ui_set_games_handlers(&best_handlers);
    ui_games_play_built_in(SNAKE_SPRITES_GAME);
    run_for(300);
    expect(sprite_board.running, "bests: the board runs");
    ((struct snake_game *)sprite_board.game->state())->foods_eaten = 8;
    for (int i = 0; i < 10; i++) {
      step_sprite_board();
      run_for(SPRITE_REFRESH_MS);
    }
    best_note_count = 0;
    if (turn) ui_leave_for_standby();
    else press(UI_KEY_EXIT, 1);
    expect(best_noted(snake.name) == 9, "bests: a board that is left keeps its new best");
    ui_game_quit();
  }
}

static void check_runner_rules(void) {
  static struct runner_game game;
  runner_start(&game, 11);
  runner_beam_in(&game);
  for (int ms = 0; ms < 4000; ms += 20) steer_runner_rules(&game);
  expect(game.running && !game.over && !game.respawn_ms, "top score: the staged runner runs");
  game.metre_points = RUNNER_TOP_SCORE - game.chip_points - 5;
  const unsigned filled = take_staged_chip(&game);
  expect(filled & RUNNER_SCORE_FULL && game.last_points > 0 && game.score == RUNNER_TOP_SCORE,
    "top score: the chip that fills the score still counts");
  for (int turn = 0; turn < 2; turn++) {
    const unsigned events = take_staged_chip(&game);
    expect(events & RUNNER_CHIP_TAKEN && !(events & RUNNER_SCORE_FULL) && !game.last_points &&
      game.score == RUNNER_TOP_SCORE, "top score: each chip after it counts +0");
  }
  game.metre_points = 2000000000;
  runner_advance(&game, 20);
  expect(game.score == RUNNER_TOP_SCORE && game.metre_points <= RUNNER_TOP_SCORE,
    "top score: the parts of the score stay in reach too");
}

static void check_runner_spill(lv_display_t *display, const char *directory) {
  use_sprite_boards();
  set_game_choices(STILL_THERE_RUNNER, GAME_DIFFICULTY_FREE_PLAY, 0, 0);
  ui_games_play_built_in(STILL_THERE_RUNNER);
  run_sprite_board_for(3000, 1);
  runner_board_stage()->metre_points = RUNNER_TOP_SCORE - 1000;
  for (int ms = 0; ms < 20000 && !runner_score_full(runner_board_game()); ms += SPRITE_REFRESH_MS) {
    run_sprite_board_for(SPRITE_REFRESH_MS, 1);
  }
  run_sprite_board_for(400, 1);
  expect(ui_games_runner()->score == RUNNER_TOP_SCORE && game_frames_cover_pages(),
    "top score: the game runs on at the top score");
  capture_sprite_board(display, directory, "runner-top-score-spill");
  ui_game_quit();
}

static int run_board_to_card(enum tennis_side winner) {
  end_tennis_point(winner);
  for (int ms = 0; ms < 20000 && ui_game_runs_alone(); ms += SPRITE_REFRESH_MS) {
    run_tennis_board_for(SPRITE_REFRESH_MS, 0);
  }
  return !ui_game_runs_alone() && ui_game_playing();
}

static void check_board_rests_at_end(lv_display_t *display, const char *directory) {
  use_sprite_boards();
  set_game_choices(STILL_THERE_TENNIS, GAME_DIFFICULTY_NORMAL, 0, 0);
  for (int turn = 0; turn < 2; turn++) {
    ui_games_play_built_in(STILL_THERE_TENNIS);
    run_for(300);
    expect(sprite_board.running && !sprite_board.paused, "end card: the board plays");
    expect(run_board_to_card(TENNIS_COMPUTER) && sprite_board.paused,
      "end card: the board rests behind it");
    expect(ui_game_over_animating(), "end card: its own animation starts");
    run_for(6000);
    expect(!ui_game_over_animating() && words_shown("Play again"),
      "end card: its own animation plays to the end");
    if (!turn) capture_sprite_board(display, directory, "end-card-over-board");
    ui_leave_for_standby();
    run_for(1000);
    expect(sprite_board.paused, "end card: the board rests in standby");
    press(UI_KEY_OK, 1);
    run_for(500);
    expect(ui_game_runs_alone() && !sprite_board.paused, "end card: Play again plays");
    ui_game_quit();
  }
}

static void check_next_match_runs(void) {
  ui_games_play_built_in(STILL_THERE_TENNIS);
  run_for(300);
  for (int turn = 0; turn < 2; turn++) {
    expect(run_board_to_card(TENNIS_PLAYER) && sprite_board.paused,
      "end card: the board rests at a won match");
    press(UI_KEY_BACK, 1);
    press(UI_KEY_BACK, 1);
    expect(sprite_board.paused, "end card: a pause over it does not wake the board");
    run_for(2000);
    press(UI_KEY_OK, 1);
    run_for(500);
    expect(ui_game_runs_alone() && !sprite_board.paused, "end card: the next match runs");
  }
  ui_game_quit();
}

static void forget_checked_bests(void) {
  static const char *const names[] = {"Snake fence level", "Tennis", "Bricks", "Runner zones",
    "Runner distance", "Mini golf v2", "Mini golf stars front", "Mini golf stars back", "Racer"};
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    char hard[UI_TEXT];
    snprintf(hard, sizeof hard, "%s Hard", names[i]);
    ui_set_game_best(names[i], 0);
    ui_set_game_best(hard, 0);
  }
}

static void check_still_there(lv_display_t *display, const char *directory) {
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  ui_set_games_menu(1);
  ui_set_games_free_play(1);
  go_to_rail(RAIL_LIVE);
  offer_tv_samples();
  ui_set_still_there_handler(note_still_there_step);
  memset(still_there_counts, 0, sizeof still_there_counts);
  check_real_times(display, directory);
  check_file_times(display, directory);
  check_pad_answers();
  check_page_holds_wait();
  check_next_game();
  check_never_asked();
  for (int game = 0; game < PAGE_GAMES; game++) {
    check_answers(game);
    check_closes_twice(game);
    check_other_moments(game);
    for (enum tv_way way = TV_CHANNEL; way <= TV_FILM; way++) check_tv_over_question(way, game);
    for (int i = 0; i < GAME_PAGE_COUNT; i++) check_page_over_question(&game_pages[i], game);
  }
  check_fast_presses();
  check_fast_pin_over_question();
  check_lost_question();
  check_old_test_times();
  check_bests_at_each_way();
  check_best_after_pause();
  check_best_of_board();
  check_board_rests_at_end(display, directory);
  check_next_match_runs();
  check_runner_rules();
  check_runner_best(display, directory);
  check_runner_spill(display, directory);
  forget_checked_bests();
  ui_set_still_there_handler(NULL);
  reset_game_choices();
  use_page_games(0);
  ui_set_game_files(NULL, 0);
  ui_set_games_menu(0);
  load_samples();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}
