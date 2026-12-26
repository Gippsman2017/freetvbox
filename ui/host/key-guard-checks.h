static void expect_key_held(const char *message) {
  run_for(100);
  press(UI_KEY_OK, 1);
  expect(ui_message_holds_key(UI_KEY_OK) && ui_message_holds_key(UI_KEY_BACK), message);
  expect(!ui_message_holds_key(UI_KEY_POWER) && !ui_message_holds_key(UI_KEY_VOLUME_UP) &&
    !ui_message_holds_key(UI_KEY_VOLUME_DOWN) && !ui_message_holds_key(UI_KEY_MUTE),
    "key guard: Power and volume work at once");
}

static void check_guarded_notice(void) {
  notice_answer = UI_NOTICE_PENDING;
  raise_sample_notice(UI_NOTICE_REMINDER, "Starting", "Now", "Watch", "Not now");
  expect_key_held("key guard: a new notice holds keys");
  expect(ui_notice_shown() == UI_NOTICE_REMINDER && notice_answer == UI_NOTICE_PENDING,
    "key guard: an early OK does not answer a notice");
  expect(!ui_watching(), "key guard: an early OK does not reach the screen behind");
  run_for(500);
  raise_sample_notice(UI_NOTICE_REMINDER, "Starting", "Later", "Watch", "Not now");
  expect(!ui_message_holds_key(UI_KEY_OK), "key guard: an update does not hold keys again");
  press(UI_KEY_OK, 1);
  expect(notice_answer == UI_NOTICE_ACCEPT, "key guard: a later OK answers the notice");
}

static void check_guarded_update_prompt(void) {
  ui_offer_update();
  expect_key_held("key guard: the update question holds keys");
  expect(ui_update_prompt_showing(), "key guard: an early OK does not install an update");
  run_for(500);
  press(UI_KEY_BACK, 1);
  expect(!ui_update_prompt_showing(), "key guard: a later Back answers the update question");
}

static void check_key_guard(void) {
  ui_set_notice_handler(note_notice_answer);
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  check_guarded_notice();
  check_guarded_update_prompt();
  ui_show_home();
}
