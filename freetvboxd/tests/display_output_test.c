#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "display_output.h"
#include "output_format.h"
#include "picture_shape.h"

#define REFUSES_NOTHING -1

#define LISTS(system) (1u << (system))
#define HD_READY (LISTS(TV_SYSTEM_720P_50) | LISTS(TV_SYSTEM_720P_60) | LISTS(TV_SYSTEM_1080I_50))

static int failures;
static int64_t now_ms = 1000;
static int hd_system = TV_SYSTEM_1080P_50;
static int refused_system = REFUSES_NOTHING;
static int pip_stuck;
static int connected = 1;
static const char *tv_model = "FULL HD";
static unsigned tv_listed = ~0u;
static int format_changes;
static int sound_changes;
static int saved_rate = -1;
static int saved_resolution = -1;
static int question_showing;
static int question_seconds;
static enum ui_picture_rate shown_rate;
static char message[80];

static void test_kept(void);
static void test_timeout(void);
static void test_timeout_with_a_failing_restore(void);
static void test_restart(void);
static void test_refused_format(void);
static void test_standby(void);
static void test_standby_during_a_failing_restore(void);
static void test_sixty_at_start(void);
static void test_resolution_keeps_rate(void);
static void test_late_tv_without_a_choice(void);
static void test_late_tv_on_automatic(void);
static void test_late_tv_with_a_slow_list(void);
static void test_same_tv_again(void);
static void test_other_tv(void);
static void test_other_tv_without_a_gap(void);
static void test_other_tv_during_a_question(void);
static void test_late_tv_in_standby(void);
static void test_other_tv_in_standby(void);
static void test_other_tv_just_before_the_wake(void);
static void test_other_tv_during_a_game(void);
static int status_has(const char *text);
static void start(enum ui_resolution resolution, enum ui_picture_rate rate);
static void wait_ms(int64_t duration_ms);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  static void (*const tests[])(void) = {
    test_kept, test_timeout, test_timeout_with_a_failing_restore, test_restart,
    test_refused_format, test_standby, test_standby_during_a_failing_restore,
    test_sixty_at_start, test_resolution_keeps_rate, test_late_tv_without_a_choice,
    test_late_tv_on_automatic, test_late_tv_with_a_slow_list, test_same_tv_again, test_other_tv,
    test_other_tv_without_a_gap, test_other_tv_during_a_question, test_late_tv_in_standby,
    test_other_tv_in_standby, test_other_tv_just_before_the_wake, test_other_tv_during_a_game,
  };
  int failed = 0;
  for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
    fflush(stdout);
    const pid_t child = fork();
    if (!child) {
      if (!freopen("/dev/null", "w", stdout)) _exit(1);
      tests[i]();
      _exit(failures != 0);
    }
    int status = 1;
    if (child < 0 || waitpid(child, &status, 0) != child || status) failed++;
  }
  if (failed) {
    fprintf(stderr, "display_output_test: %d of the tests failed\n", failed);
    return 1;
  }
  printf("display_output_test: ok\n");
  return 0;
}

static void test_kept(void) {
  const char *test = "kept";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_COUNT);
  display_output_try_rate(UI_PICTURE_RATE_60);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "the output changes at once");
  expect(question_showing && question_seconds == 15, test, "the question shows 15 seconds");
  expect(saved_rate == -1, test, "nothing is saved before the answer");
  display_output_answer(1);
  expect(saved_rate == UI_PICTURE_RATE_60, test, "Keep saves 60 Hz");
  expect(saved_resolution == -1, test, "Keep leaves the resolution alone");
  wait_ms(20000);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "the output stays at 60 Hz");
  expect(shown_rate == UI_PICTURE_RATE_60, test, "the row shows 60 Hz");
}

static void test_timeout(void) {
  const char *test = "timeout";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_try_rate(UI_PICTURE_RATE_60);
  connected = 0;
  wait_ms(14800);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "60 Hz until the time is up");
  wait_ms(400);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "50 Hz comes back with no TV picture");
  expect(!question_showing, test, "the question closes");
  expect(saved_rate == -1, test, "nothing is saved");
  expect(shown_rate == UI_PICTURE_RATE_50, test, "the row shows 50 Hz");
}

static void test_timeout_with_a_failing_restore(void) {
  const char *test = "failing restore";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_try_rate(UI_PICTURE_RATE_60);
  pip_stuck = 1;
  wait_ms(15200);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "the first restore fails");
  display_output_try_rate(UI_PICTURE_RATE_60);
  expect(!question_showing, test, "no new try starts while the restore is due");
  pip_stuck = 0;
  wait_ms(2200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "a later restore brings 50 Hz back");
}

static void test_restart(void) {
  const char *test = "restart";
  start(UI_RESOLUTION_1080P, UI_PICTURE_RATE_50);
  display_output_try_rate(UI_PICTURE_RATE_60);
  wait_ms(5000);
  expect(saved_rate == -1 && saved_resolution == -1, test,
    "the settings file still holds 50 Hz while the question shows");
  hd_system = TV_SYSTEM_720P_50;
  display_output_choose(UI_RESOLUTION_1080P, UI_PICTURE_RATE_50);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the next start uses the saved 50 Hz");
}

static void test_refused_format(void) {
  const char *test = "refused";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  refused_system = TV_SYSTEM_1080P_60;
  display_output_try_rate(UI_PICTURE_RATE_60);
  expect(!question_showing, test, "no question for a format that did not start");
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the output stays at 50 Hz");
  expect(message[0], test, "a message says so");
}

static void test_standby(void) {
  const char *test = "standby";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_60);
  display_output_rest(1);
  expect(hd_system == TV_SYSTEM_720P_60, test, "standby rests at the chosen rate");
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "wake brings the format back");
}

static void test_standby_during_a_failing_restore(void) {
  const char *test = "standby in a restore";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_try_rate(UI_PICTURE_RATE_60);
  pip_stuck = 1;
  display_output_cancel_trial();
  pip_stuck = 0;
  display_output_rest(1);
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "wake uses 50 Hz, not the rate that was tried");
}

static void test_sixty_at_start(void) {
  const char *test = "start";
  start(UI_RESOLUTION_COUNT, UI_PICTURE_RATE_60);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "a saved rate applies with no saved resolution");
}

static void test_resolution_keeps_rate(void) {
  const char *test = "resolution";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_60);
  display_output_try(UI_RESOLUTION_720P);
  expect(hd_system == TV_SYSTEM_720P_60, test, "a new resolution keeps 60 Hz");
  display_output_answer(1);
  expect(saved_resolution == UI_RESOLUTION_720P && saved_rate == -1, test,
    "Keep saves the resolution only");
}

static void test_late_tv_without_a_choice(void) {
  const char *test = "late TV, no choice";
  connected = 0;
  hd_system = TV_SYSTEM_720P_50;
  start(UI_RESOLUTION_COUNT, UI_PICTURE_RATE_COUNT);
  expect(status_has("\"720p50\":null"), test, "no formats without a TV");
  wait_ms(5000);
  connected = 1;
  wait_ms(1200);
  expect(status_has("\"720p50\":true"), test, "the formats of the TV are read");
  expect(!format_changes, test, "the format stays");
  connected = 0;
  wait_ms(1200);
  expect(status_has("\"720p50\":null"), test, "the formats go with the TV");
}

static void test_late_tv_on_automatic(void) {
  const char *test = "late TV, Automatic";
  connected = 0;
  hd_system = TV_SYSTEM_720P_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  expect(!format_changes, test, "the format stays without a TV");
  wait_ms(5000);
  connected = 1;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the sharpest format of the TV");
  wait_ms(60000);
  expect(format_changes == 1, test, "one change only");
}

static void test_late_tv_with_a_slow_list(void) {
  const char *test = "slow list";
  connected = 0;
  hd_system = TV_SYSTEM_1080I_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  tv_listed = 0;
  connected = 1;
  wait_ms(3000);
  expect(!format_changes, test, "an empty list does not bring 720p");
  tv_listed = ~0u;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the list is read again");
  expect(sound_changes == 1, test, "the sound is set up again with it");
}

static void test_same_tv_again(void) {
  const char *test = "same TV";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  for (int i = 0; i < 3; i++) {
    connected = 0;
    wait_ms(3000);
    connected = 1;
    wait_ms(3000);
    display_output_note_hotplug();
    wait_ms(3000);
  }
  expect(!format_changes, test, "no change of format, so no black flash");
  expect(!sound_changes, test, "no change of sound");
}

static void test_other_tv(void) {
  const char *test = "other TV";
  start(UI_RESOLUTION_1080P, UI_PICTURE_RATE_50);
  connected = 0;
  wait_ms(5000);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  connected = 1;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a format that the new TV lists");
  expect(saved_resolution == -1, test, "the setting stays");
}

static void test_other_tv_without_a_gap(void) {
  const char *test = "other TV, no gap";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  wait_ms(20000);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  display_output_note_hotplug();
  wait_ms(100);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "read at the hotplug event");
  expect(sound_changes == 1, test, "the sound is set up for the new TV");
}

static void test_other_tv_during_a_question(void) {
  const char *test = "other TV, question";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_try(UI_RESOLUTION_720P);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  display_output_note_hotplug();
  wait_ms(10000);
  expect(question_showing && hd_system == TV_SYSTEM_720P_50, test, "nothing moves in the question");
  display_output_answer(1);
  const int changes = format_changes;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_720P_50 && format_changes == changes, test,
    "the answer stays when the new TV lists it");
}

static void test_late_tv_in_standby(void) {
  const char *test = "late TV, standby";
  connected = 0;
  hd_system = TV_SYSTEM_720P_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_rest(1);
  connected = 1;
  wait_ms(60000);
  expect(!format_changes, test, "no change in standby");
  expect(status_has("\"1080p50\":true"), test, "the TV is read in standby");
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50 && format_changes == 1, test, "one change at the wake");
}

static void test_other_tv_in_standby(void) {
  const char *test = "other TV, standby";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_rest(1);
  connected = 0;
  wait_ms(3000);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  connected = 1;
  wait_ms(3000);
  format_changes = 0;
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080I_50 && format_changes == 1, test,
    "the wake goes straight to a format of the new TV");
}

static void test_other_tv_just_before_the_wake(void) {
  const char *test = "other TV, wake";
  start(UI_RESOLUTION_COUNT, UI_PICTURE_RATE_50);
  display_output_rest(1);
  expect(hd_system == TV_SYSTEM_720P_50, test, "standby rests at 720p");
  tv_model = "OTHER FULL HD";
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test,
    "a rate with no resolution brings the resolution from before standby back");
}

static void test_other_tv_during_a_game(void) {
  const char *test = "other TV, game";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_set_game_rate(1);
  tv_model = "OTHER FULL HD";
  display_output_note_hotplug();
  wait_ms(2000);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "a game keeps a format that the new TV lists");
  format_changes = 0;
  display_output_set_game_rate(0);
  expect(hd_system == TV_SYSTEM_1080P_50 && format_changes == 1, test, "50 Hz after the game");
  display_output_set_game_rate(1);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  display_output_note_hotplug();
  wait_ms(2000);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a game gives way when the new TV cannot show it");
  display_output_set_game_rate(0);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "the old format does not come back");
}

static int status_has(const char *text) {
  char status[1024];
  display_output_describe_json(status, sizeof status);
  return strstr(status, text) != NULL;
}

static void start(enum ui_resolution resolution, enum ui_picture_rate rate) {
  display_output_choose(resolution, rate);
  display_output_start();
}

static void wait_ms(int64_t duration_ms) {
  const int64_t end_ms = now_ms + duration_ms;
  while (now_ms < end_ms) {
    now_ms += 100;
    display_output_poll();
  }
}

int64_t monotonic_ms(void) {
  return now_ms;
}

int yhw_vout_getHdmiConnectStatus(int *is_connected, int *powered) {
  *is_connected = connected;
  *powered = connected;
  return 0;
}

int yhw_vout_getHdmiSupportTVSystemStatus(int tv_system, int *supported) {
  *supported = (tv_listed >> tv_system) & 1;
  return 0;
}

int yhw_vout_getHdmiVendorInfo(char *maker, char *model) {
  snprintf(maker, TV_MAKER_TEXT, "ABC");
  snprintf(model, TV_MODEL_TEXT, "%s", tv_model);
  return 0;
}

int yhw_vout_getHdmiVersion(int *version) {
  *version = 1;
  return 0;
}

int yhw_vout_getTVSystem(int *hd, int *sd) {
  *hd = hd_system;
  *sd = 1;
  return 0;
}

int yhw_vout_setTVSystem(int hd, int sd) {
  (void)sd;
  if (hd == refused_system) return -1;
  format_changes += hd != hd_system;
  hd_system = hd;
  return 0;
}

int yhw_vout_getDisplaySizeByTVSystem(int system, int *width, int *height) {
  const int full = system != TV_SYSTEM_720P_50 && system != TV_SYSTEM_720P_60;
  *width = full ? 1920 : 1280;
  *height = full ? 1080 : 720;
  return 0;
}

int player_pip_close_and_wait(int timeout_ms) {
  (void)timeout_ms;
  return pip_stuck;
}

void player_set_surround_sound(enum ui_surround_sound surround) {
  (void)surround;
  sound_changes++;
}

enum ui_surround_sound settings_surround_sound(void) {
  return UI_SURROUND_AUTOMATIC;
}

void picture_shape_hold_window(void) {
}

void picture_shape_let_window_go(void) {
}

void settings_set_resolution(enum ui_resolution resolution) {
  saved_resolution = resolution;
}

void settings_set_picture_rate(enum ui_picture_rate rate) {
  saved_rate = rate;
}

void ui_set_resolution(enum ui_resolution setting, const char *format) {
  (void)setting;
  (void)format;
}

void ui_set_picture_rate(enum ui_picture_rate rate) {
  shown_rate = rate;
}

void ui_resolution_confirm_show(const char *previous, int seconds) {
  (void)previous;
  question_showing = 1;
  question_seconds = seconds;
}

void ui_picture_rate_confirm_show(enum ui_picture_rate tried, int seconds) {
  (void)tried;
  question_showing = 1;
  question_seconds = seconds;
}

void ui_resolution_confirm_hide(void) {
  question_showing = 0;
}

void ui_show_message(const char *text) {
  snprintf(message, sizeof message, "%s", text);
}

int ui_sharp(void) {
  return 1;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "display_output_test %s: %s\n", test, what);
}
