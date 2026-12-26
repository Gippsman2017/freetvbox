#include "player_stopped_message.h"

#define SAMPLE_HALF_PAST_NINE (SAMPLE_NOW + 2 * 3600 - 2 * 60)

static struct player_stopped_words stopped_words(enum player_rescue_plan plan, int running,
  int planned) {
  return (struct player_stopped_words){.now = SAMPLE_NOW, .seconds_left = 10,
    .view = {plan, {running, planned, SAMPLE_HALF_PAST_NINE}, PLAYER_RESCUE_LIMIT, 1}};
}

static void show_stopped(struct player_stopped_words words) {
  struct ui_notice notice;
  player_stopped_describe(&words, &notice);
  ui_show_notice(&notice);
  pass_key_guard();
}

static void capture_stopped(lv_display_t *display, const char *directory, const char *name,
  struct player_stopped_words words) {
  show_stopped(words);
  capture(display, directory, name);
  ui_hide_notice(UI_NOTICE_PLAYER_STOPPED);
}

static void capture_stopped_words(lv_display_t *display, const char *directory) {
  capture_stopped(display, directory, "ps-a1-while-recording",
    stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 1, 0));
  capture_stopped(display, directory, "ps-a2-two-recordings",
    stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 2, 0));
  capture_stopped(display, directory, "ps-a3-not-started",
    stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 0, 1));
  struct player_stopped_words late = stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 1, 0);
  late.now = late.view.recordings.ends_at + 600;
  capture_stopped(display, directory, "ps-a4-late", late);
  struct player_stopped_words longest = stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 1, 0);
  longest.view.recordings.ends_at += 3600;
  capture_stopped(display, directory, "ps-a10-longest-time", longest);
  struct player_stopped_words day_clock = stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 1, 0);
  day_clock.clock_24_hour = 1;
  capture_stopped(display, directory, "ps-a5-24-hour-clock", day_clock);
  capture_stopped(display, directory, "ps-a6-recorder-silent",
    stopped_words(PLAYER_RESCUE_AFTER_CHECK, 0, 0));
  capture_stopped(display, directory, "ps-a7-after-update",
    stopped_words(PLAYER_RESCUE_AFTER_UPDATE, 0, 0));
  capture_stopped(display, directory, "ps-a11-channel-scan",
    stopped_words(PLAYER_RESCUE_AFTER_SCAN, 0, 0));
  capture_stopped(display, directory, "ps-a8-restart-limit",
    stopped_words(PLAYER_RESCUE_BY_HAND, 0, 0));
}

static void check_stopped_buttons(lv_display_t *display, const char *directory) {
  const struct player_stopped_words words = stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 1, 0);
  notice_answer = UI_NOTICE_PENDING;
  show_stopped(words);
  press(UI_KEY_OK, 1);
  expect(answered_notice == UI_NOTICE_PLAYER_STOPPED && notice_answer == UI_NOTICE_DISMISS,
    "player stopped: a quick OK chooses Wait");
  show_stopped(words);
  ui_player_stopped_take_key(UI_KEY_LEFT);
  show_stopped(words);
  capture(display, directory, "ps-a9-restart-now-focused");
  ui_player_stopped_take_key(UI_KEY_OK);
  expect(notice_answer == UI_NOTICE_ACCEPT, "player stopped: Left, OK chooses Restart now");
  show_stopped(words);
  press(UI_KEY_BACK, 1);
  expect(notice_answer == UI_NOTICE_DISMISS, "player stopped: Back waits");
}

static void check_stopped_countdown(lv_display_t *display, const char *directory) {
  struct player_stopped_words words = stopped_words(PLAYER_RESCUE_RESTART, 0, 0);
  notice_answer = UI_NOTICE_PENDING;
  show_stopped(words);
  capture(display, directory, "ps-c1-nothing-recording");
  press(UI_KEY_OK, 1);
  press(UI_KEY_BACK, 1);
  expect(ui_notice_shown() == UI_NOTICE_PLAYER_STOPPED && notice_answer == UI_NOTICE_PENDING,
    "player stopped: no key ends the count");
  show_stopped(stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 1, 0));
  press(UI_KEY_OK, 1);
  expect(notice_answer == UI_NOTICE_DISMISS,
    "player stopped: a recording that is added brings the buttons, on Wait");
  words.seconds_left = 1;
  capture_stopped(display, directory, "ps-c2-one-second", words);
  words.restarting = 1;
  capture_stopped(display, directory, "ps-c3-restarting", words);
}

static void check_stopped_over_live_tv(lv_display_t *display, const char *directory) {
  watch_from_live_list(1);
  show_sample_notice(UI_NOTICE_REMINDER, "Starting", "Now", "Watch", "Not now");
  expect(ui_shows_video() && ui_player_stopped_can_show(), "player stopped: live TV gives way");
  ui_leave_stopped_player();
  show_stopped(stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 1, 0));
  expect(!ui_shows_video() && ui_notice_shown() == UI_NOTICE_PLAYER_STOPPED,
    "player stopped: the message goes over the menu and over a reminder");
  capture(display, directory, "ps-b1-from-live-tv");
  press(UI_KEY_OK, 1);
  ui_hide_notice(UI_NOTICE_REMINDER);
  expect(ui_on_menu_screen(), "player stopped: the menu works after Wait");
  ui_show_home();
  go_to_rail(RAIL_GUIDE);
  press(UI_KEY_RIGHT, 1);
  capture(display, directory, "ps-b2-guide-after-wait");
  ui_show_home();
  ui_watch_media();
  expect(ui_shows_video(), "player stopped: a film from Your media counts as a new try");
  ui_leave_stopped_player();
  expect(!ui_shows_video(), "player stopped: and its spinner goes");
  ui_show_home();
  ui_welcome_play();
  expect(!ui_notice_allowed() && ui_player_stopped_can_show(),
    "player stopped: the message can end the welcome video");
  ui_leave_stopped_player();
  expect(!ui_shows_video(), "player stopped: the welcome video ends");
  ui_show_home();
}

static void check_stopped_in_kids_menu(lv_display_t *display, const char *directory) {
  kids_clock(SEVEN_PM, 1);
  kids_host_open();
  struct player_stopped_words words = stopped_words(PLAYER_RESCUE_AFTER_RECORDING, 1, 0);
  words.child = 1;
  notice_answer = UI_NOTICE_PENDING;
  show_stopped(words);
  expect(!words_shown("Restart now") && !words_shown("Restart now stops the recording."),
    "player stopped: a child cannot stop a recording");
  capture(display, directory, "ps-k1-kids-menu");
  expect(ui_player_stopped_take_key(UI_KEY_OK) && notice_answer == UI_NOTICE_DISMISS,
    "player stopped: any key puts it away in the kids menu");
  expect(ui_kids_over_menu(), "player stopped: and the kids menu stays");
  ui_watch_channel(22);
  if (ui_shows_video()) ui_leave_stopped_player();
  expect(!ui_shows_video() && ui_kids_over_menu(), "player stopped: a card goes back to the shelves");
}

static void check_player_stopped(lv_display_t *display, const char *directory) {
  ui_set_notice_handler(note_notice_answer);
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  capture_stopped_words(display, directory);
  check_stopped_buttons(display, directory);
  check_stopped_countdown(display, directory);
  check_stopped_over_live_tv(display, directory);
  start_kids_checks();
  check_stopped_in_kids_menu(display, directory);
  end_kids_checks();
}

