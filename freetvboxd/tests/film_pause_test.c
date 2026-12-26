#include <unistd.h>
#define usleep fake_sleep
static int fake_sleep(unsigned microseconds);
#include "player.c"
#include "vendor_player.c"

#define LENGTH_MS 3600000
#define KEY_GAP_MS 10000
#define START_LATE_MS 200
#define TOLD_LATE_MS 300
#define BUFFER_MS 5000
#define SENT_AHEAD_MS 30000
#define PLAYER_BACK_MS 5000
#define OPEN_AGAIN_MS 10000
#define PICTURE_LATE_MS 1000
#define SLOW_SEARCH_MS 6000
#define PICTURE_MS 40
#define STEP_MS 20
#define WATCH_SECONDS 60
#define ROUNDING_MS 5
#define WRONG_PLACE_MS 30000
#define HOUR_SECONDS 3600

char gSettopParams[4096];

static struct {
  int64_t now_ms;
  int64_t place_ms;
  int64_t started_ms;
  int64_t buffered_until_ms;
  int64_t next_place_ms;
  int64_t picture_at_ms;
  int64_t furthest_ms;
  unsigned run;
  unsigned from_ms;
  int running;
  int paused;
  int connected;
  int starts;
  int frozen;
  int held_at_stop;
  int early_ms;
  int early_in_a_pause_ms;
  enum ui_player_state state_at_start;
  word last_pts;
  int slow_search_ms;
  int slow_start_ms;
  int64_t key_gap_ms;
  unsigned after_ms;
  unsigned last_key_ms;
  int search_fails;
  int pause_stored;
} library;

static int hangs;
static volatile int hold_wanted;
static volatile int held;

static struct {
  int film;
  unsigned run;
  int64_t began_ms;
  int64_t left_ms;
  int64_t starts_at_ms;
  unsigned start_ms;
  int last_known;
  unsigned last_known_ms;
  int sent_all;
  int was_sent;
  int failed;
  unsigned noted_ms;
  int subtitle;
} session;

static struct {
  unsigned last_ms;
  int64_t since_ms;
  int64_t took_ms;
  int changes;
  int steps_back;
} told;

static int failures;

static void test_film_after(int pause_seconds);
static void test_song_after(int pause_seconds);
static void test_second_pause(void);
static void test_pause_after_skip(void);
static void test_file_sent_whole(int film);
static void test_last_seconds(int film);
static void test_quick_presses(void);
static void test_pause_at_a_key_picture(void);
static void test_place_moves_in_a_pause(int film);
static void test_pause_while_opening(int film);
static void test_recording_paused_while_opening(void);
static void test_joined_presses(void);
static void test_skip_in_a_pause(void);
static void test_new_track_in_a_pause(void);
static void test_subtitles_and_skip(void);
static void test_stop_in_a_pause(void);
static void test_pause_before_the_first_picture(void);
static void test_held_picture(void);
static void test_pause_before_the_new_picture(void);
static void test_second_skip_before_the_new_picture(void);
static void play(int film, unsigned at_ms);
static void pause_for(int seconds);
static void watch(int seconds);
static void expect_playing_on(int64_t paused_at_ms, int64_t repeat_ms, const char *what);
static void test_order_of_presses(void);
static void press_pause(void);
static void test_presses_around_the_start(void);
static int wants_pause(void);
static void test_wishes_stay_with_their_film(void);
static void test_place_told_at_once(void);
static void test_place_never_steps_back(void);
static void expect_steady_place(int64_t wanted_ms, const char *what);
static void test_skip_with_rare_key_pictures(void);
static void test_skip_near_the_ends(void);
static void test_skip_after_the_last_key_picture(void);
static void test_right_through_a_film(void);
static void test_right_after_a_failed_read(void);
static void test_pause_before_the_place_is_found(void);
static void test_place_found_after_the_wait(void);
static void test_new_film_paused_before_its_place(void);
static void test_wait_told_until_the_picture(void);
static void run_player_until(int64_t until_ms);
static void begin_watching_the_told_place(void);
static void watch_the_told_place(void);
static void start_through_the_player(void);
static void hold_player(void);
static void let_player_go(void);
static void settle(void);
static int is_paused(void);
static void wait_for_player(void);
static int64_t end_of_what_came(void);
static int64_t told_place_ms(void);
static void connect_again(void);
static void advance(int64_t milliseconds);
static void step(void);
static void expect(int condition, const char *what);

int main(void) {
  static const int pauses[] = {3, 20, HOUR_SECONDS};
  for (size_t i = 0; i < sizeof pauses / sizeof pauses[0]; i++) {
    test_film_after(pauses[i]);
    test_song_after(pauses[i]);
  }
  test_second_pause();
  test_pause_after_skip();
  for (int film = 0; film < 2; film++) {
    test_file_sent_whole(film);
    test_last_seconds(film);
    test_place_moves_in_a_pause(film);
    test_pause_while_opening(film);
  }
  test_quick_presses();
  test_pause_at_a_key_picture();
  test_skip_in_a_pause();
  test_new_track_in_a_pause();
  test_subtitles_and_skip();
  test_stop_in_a_pause();
  test_pause_before_the_first_picture();
  test_held_picture();
  test_pause_before_the_new_picture();
  test_second_skip_before_the_new_picture();
  test_recording_paused_while_opening();
  test_joined_presses();
  test_order_of_presses();
  test_wishes_stay_with_their_film();
  test_place_told_at_once();
  test_place_never_steps_back();
  test_skip_with_rare_key_pictures();
  test_skip_near_the_ends();
  test_skip_after_the_last_key_picture();
  test_right_through_a_film();
  test_right_after_a_failed_read();
  test_pause_before_the_place_is_found();
  test_place_found_after_the_wait();
  test_new_film_paused_before_its_place();
  test_wait_told_until_the_picture();
  test_presses_around_the_start();
  expect(!hangs, "no order of the tests hangs the vendor player");
  if (failures) return 1;
  printf("film pause: all passed\n");
  return 0;
}

static void test_film_after(int pause_seconds) {
  char what[64];
  snprintf(what, sizeof what, "a film goes on after a pause of %d s", pause_seconds);
  play(1, 0);
  watch(47);
  const int64_t place = library.place_ms;
  pause_for(pause_seconds);
  expect_playing_on(place, KEY_GAP_MS, what);
}

static void test_song_after(int pause_seconds) {
  char what[64];
  snprintf(what, sizeof what, "a song goes on after a pause of %d s", pause_seconds);
  play(0, 0);
  watch(47);
  const int64_t place = library.place_ms;
  pause_for(pause_seconds);
  expect_playing_on(place, ROUNDING_MS, what);
}

static void test_second_pause(void) {
  play(1, 0);
  watch(47);
  pause_for(3);
  watch(30);
  const int64_t place = library.place_ms;
  pause_for(20);
  expect_playing_on(place, KEY_GAP_MS, "a film goes on after a second pause");
}

static void test_pause_before_the_new_picture(void) {
  play(1, 0);
  watch(15);
  library.slow_search_ms = SLOW_SEARCH_MS;
  apply_skip(300000);
  follow_media();
  pause_for(20);
  watch(WATCH_SECONDS);
  expect(library.place_ms > 300000 + 30000,
    "a pause before the picture of a skip keeps the place of the skip");
  play(1, 600000);
  watch(15);
  library.slow_search_ms = SLOW_SEARCH_MS;
  apply_skip(-300000);
  follow_media();
  pause_for(3);
  watch(5);
  expect(library.place_ms < 340000, "also after a skip back");
}

static void test_second_skip_before_the_new_picture(void) {
  play(1, 0);
  watch(15);
  library.slow_search_ms = SLOW_SEARCH_MS;
  apply_skip(30000);
  follow_media();
  apply_skip(30000);
  expect(library.from_ms > 15000 + 60000 - 2000, "two quick skips add up");
}

static void test_pause_after_skip(void) {
  play(1, 0);
  watch(15);
  apply_skip(30000);
  watch(28);
  const int64_t place = library.place_ms;
  pause_for(3);
  expect_playing_on(place, KEY_GAP_MS, "a film goes on after a skip and a pause");
}

static void test_file_sent_whole(int film) {
  play(film, LENGTH_MS - 60000);
  watch(35);
  expect(session.sent_all, "the file is sent whole before the pause");
  pause_for(20);
  watch(WATCH_SECONDS);
  expect(library.furthest_ms == LENGTH_MS, "a file sent whole plays to its end after a pause");
  expect(published.state == UI_PLAYER_IDLE && published.ended_request == 7, "and is finished");
}

static void test_last_seconds(int film) {
  play(film, LENGTH_MS - 20000);
  while (library.place_ms < LENGTH_MS - 2000) advance(STEP_MS);
  const int64_t place = library.place_ms;
  pause_for(20);
  expect(library.from_ms >= place && library.from_ms <= place + ROUNDING_MS,
    "Play in the last seconds does not go back 5 seconds");
  watch(WATCH_SECONDS);
  expect(library.furthest_ms == LENGTH_MS, "a pause in the last seconds still shows the end");
  expect(published.state == UI_PLAYER_IDLE && published.ended_request == 7, "and it is finished");
}

static void test_quick_presses(void) {
  play(1, 0);
  watch(47);
  const int64_t place = library.place_ms;
  for (int press = 0; press < 4; press++) {
    toggle_pause();
    advance(100);
  }
  expect(library.from_ms >= place, "quick presses do not go back one key picture each time");
  expect_playing_on(place, KEY_GAP_MS, "Pause, Play, Pause, Play keeps the place");
}

static void test_pause_at_a_key_picture(void) {
  play(1, 0);
  watch(47);
  library.place_ms = 40000;
  library.early_ms = 1;
  toggle_pause();
  toggle_pause();
  expect(library.place_ms >= 40000, "a pause on a key picture does not go to the one before");
}

static void test_place_moves_in_a_pause(int film) {
  play(film, 0);
  watch(47);
  const int64_t place = library.place_ms;
  library.early_in_a_pause_ms = WRONG_PLACE_MS;
  pause_for(20);
  expect(llabs((int64_t)library.from_ms - place) <= ROUNDING_MS,
    "a place that the decoder changes in a pause is not used");
}

static void test_skip_in_a_pause(void) {
  play(1, 0);
  watch(47);
  toggle_pause();
  advance(20000);
  apply_skip(30000);
  expect(published.state == UI_PLAYER_PLAYING, "a skip in a pause plays, and the screen says so");
  watch(WATCH_SECONDS);
  expect(library.place_ms > 47000 + 30000 + 40000, "from the new place");
  toggle_pause();
  expect(library.paused && published.state == UI_PLAYER_PAUSED, "and the next press pauses");
}

static void test_new_track_in_a_pause(void) {
  play(1, 0);
  watch(47);
  const int64_t place = library.place_ms;
  toggle_pause();
  advance(20000);
  player_choose_subtitles(2);
  apply_media_request(0, 0);
  expect(session.subtitle == 2, "the chosen subtitles");
  expect_playing_on(place, KEY_GAP_MS, "new subtitles in a pause keep the place");
}

static void test_subtitles_and_skip(void) {
  play(1, 0);
  watch(47);
  const int64_t place = library.place_ms;
  int starts = library.starts;
  player_choose_subtitles(1);
  player_seek_media(place + 60000);
  const struct player_moves moves = player_wishes_take_moves(&wishes);
  apply_media_request(moves.place == PLAYER_PLACE_TO, (unsigned)moves.place_ms);
  expect(session.subtitle == 1 && library.starts == starts + 1,
    "subtitles and a skip that wait together start the film once");
  expect_playing_on(place + 60000, KEY_GAP_MS, "at the place of the skip");
  starts = library.starts;
  player_choose_subtitles(1);
  player_choose_subtitles(9);
  apply_media_request(0, 0);
  player_choose_subtitles(1);
  apply_media_request(0, 0);
  expect(session.subtitle == 1 && library.starts == starts,
    "the same subtitles, or some that the film lacks, change nothing");
}

static void test_stop_in_a_pause(void) {
  play(1, 0);
  watch(47);
  advance(500);
  const int64_t place = library.place_ms;
  toggle_pause();
  advance(20000);
  follow_media();
  const int starts = library.starts;
  stop_playback();
  expect(library.starts == starts, "Stop in a pause does not start the film again");
  expect(llabs((int64_t)session.noted_ms - place) <= ROUNDING_MS, "and it saves the place");
}

static void test_pause_before_the_first_picture(void) {
  play(1, 600000);
  library.picture_at_ms = library.now_ms + 2000;
  media.position_ms = 600000;
  pause_for(20);
  expect_playing_on(600000, KEY_GAP_MS, "a pause before the first picture keeps the start");
}

static void test_held_picture(void) {
  play(1, 0);
  watch(47);
  pause_for(20);
  expect(library.held_at_stop, "the paused picture stays until the new one shows");
  expect(!library.frozen, "and is let go after it");
  expect(library.state_at_start == UI_PLAYER_PLAYING, "the screen says playing from the press");
}

static void test_pause_while_opening(int film) {
  play(film, 600000);
  library.slow_search_ms = SLOW_SEARCH_MS;
  apply_skip(30000);
  const int64_t wanted_ms = library.from_ms;
  for (int press = 0; press < 3; press++) toggle_pause();
  expect(!hangs, "Play, Pause, Play while a file opens does not hang the player");
  expect(published.state == UI_PLAYER_PAUSED && !library.running, "and Pause holds the file");
  for (int second = 0; second < 20; second++) {
    advance(1000);
    follow_media();
  }
  library.slow_search_ms = 0;
  toggle_pause();
  expect(!hangs && llabs((int64_t)library.from_ms - wanted_ms) <= ROUNDING_MS,
    "Play goes on from the wanted place");
  watch(WATCH_SECONDS);
  expect(library.place_ms > wanted_ms + 40000, "and plays on");
}

static void test_recording_paused_while_opening(void) {
  play(1, 0);
  watch(5);
  current.media = PLAYER_RECORDING;
  const unsigned before = requested;
  requested = current.request;
  library.picture_at_ms = library.now_ms + 500;
  toggle_pause();
  expect(library.paused && !library.pause_stored && published.state == UI_PLAYER_PAUSED,
    "a pause waits until a recording is open");
  library.paused = 0;
  current.paused = 0;
  library.picture_at_ms = library.now_ms + HOUR_SECONDS;
  requested = current.request + 1;
  const int64_t pressed_ms = library.now_ms;
  toggle_pause();
  expect(!library.paused && library.now_ms == pressed_ms, "and Stop ends that wait at once");
  requested = before;
  current.media = PLAYER_MEDIA;
}

static void test_joined_presses(void) {
  play(1, 0);
  watch(47);
  handled = requested;
  expect(!player_start(), "the player starts");
  pthread_mutex_lock(&player_lock);
  player_wishes_pause(&wishes, 1);
  player_wishes_pause(&wishes, 0);
  shape_requests++;
  pthread_cond_signal(&player_wake);
  pthread_mutex_unlock(&player_lock);
  wait_for_player();
  player_apply_four_three();
  wait_for_player();
  player_apply_four_three();
  wait_for_player();
  pthread_mutex_lock(&player_lock);
  expect(published.state == UI_PLAYER_PLAYING && !current.paused,
    "Pause and Play that wait together leave the film playing");
  pthread_mutex_unlock(&player_lock);
}

static void press_pause(void) {
  player_set_paused(!wishes.paused);
}

static void test_order_of_presses(void) {
  start_through_the_player();
  hold_player();
  player_skip(30);
  player_skip(30);
  press_pause();
  let_player_go();
  expect(is_paused() && library.from_ms >= 60000, "Right, Right, Pause ends paused there");
  start_through_the_player();
  hold_player();
  press_pause();
  player_skip(30);
  let_player_go();
  expect(!is_paused() && library.from_ms >= 30000, "Pause, Right plays there");
  start_through_the_player();
  hold_player();
  press_pause();
  player_skip(30);
  press_pause();
  let_player_go();
  expect(is_paused() && library.from_ms >= 30000, "Pause, Right, Pause ends paused");
  start_through_the_player();
  hold_player();
  player_skip(30);
  press_pause();
  press_pause();
  let_player_go();
  expect(!is_paused(), "Right, Pause, Play plays");
  start_through_the_player();
  hold_player();
  player_choose_subtitles(2);
  press_pause();
  let_player_go();
  expect(is_paused() && session.subtitle == 2, "new subtitles, then Pause, ends paused");
}

static void test_place_told_at_once(void) {
  play(1, 0);
  watch(47);
  const unsigned samples = published.position_samples;
  apply_skip(-10000);
  expect(published.position_samples != samples && published.position_ms == session.start_ms,
    "a skip back tells its new place at once");
  watch(5);
  toggle_pause();
  toggle_pause();
  apply_skip(30000);
  expect(published.position_ms == session.start_ms,
    "a skip straight after Play tells its new place at once");
  published.total_ms = 2 * LENGTH_MS;
  apply_skip(30000);
  expect(published.total_ms == LENGTH_MS, "a skip tells the length of this film, not of the last");
}

static void test_place_never_steps_back(void) {
  static const int skips[] = {-10000, 10000, 30000, 300000};
  for (size_t i = 0; i < sizeof skips / sizeof skips[0]; i++) {
    play(1, 0);
    library.early_ms = 1;
    watch(47);
    begin_watching_the_told_place();
    apply_skip(skips[i]);
    expect_steady_place((47000 + skips[i]) / KEY_GAP_MS * KEY_GAP_MS,
      "a skip tells the place of its picture once");
  }
  play(1, 0);
  watch(47);
  begin_watching_the_told_place();
  library.slow_start_ms = 1500;
  apply_skip(30000);
  expect(told.changes == 1 && told.steps_back == 0,
    "a device that finds the place late tells it once too");
  play(1, 0);
  watch(47);
  begin_watching_the_told_place();
  apply_skip(30000);
  apply_skip(30000);
  apply_skip(30000);
  expect_steady_place(130000, "three quick skips add up and never step back");
  play(1, 0);
  watch(47);
  toggle_pause();
  begin_watching_the_told_place();
  apply_skip(30000);
  expect_steady_place(70000, "Pause, then a skip, tells the place of its picture");
  apply_skip(30000);
  toggle_pause();
  const unsigned paused_ms = published.position_ms;
  for (int second = 0; second < 5; second++) {
    advance(1000);
    follow_media();
  }
  expect(is_paused() && published.position_ms / 1000 == paused_ms / 1000,
    "a skip, then Pause, keeps the told place");
}

static void expect_steady_place(int64_t wanted_ms, const char *what) {
  const int64_t took_ms = told.took_ms;
  watch(15);
  const int64_t gone_ms = library.now_ms - told.since_ms;
  const int steady = told.changes && !told.steps_back && took_ms <= TOLD_LATE_MS;
  const int right = llabs(library.place_ms - (int64_t)published.position_ms) <= 1000 &&
    library.place_ms >= wanted_ms + 10000 && library.place_ms <= wanted_ms + gone_ms;
  expect(steady && right, what);
}

static void test_skip_with_rare_key_pictures(void) {
  play(1, 0);
  library.key_gap_ms = 30000;
  watch(12);
  apply_skip(10000);
  expect(library.started_ms == 30000 && published.position_ms == 30000,
    "a skip forward goes to the next key picture");
  apply_skip(10000);
  expect(library.started_ms > 30000, "and a second one goes on from there");
  play(1, 0);
  library.key_gap_ms = 30500;
  watch(29);
  advance(1900);
  const int64_t place_ms = library.place_ms;
  apply_skip(10000);
  expect(place_ms > 30500 && library.started_ms > place_ms,
    "a skip forward never starts before the picture that shows");
}

static void test_skip_near_the_ends(void) {
  play(1, 0);
  watch(3);
  begin_watching_the_told_place();
  apply_skip(-10000);
  expect(library.from_ms == 0 && published.position_ms == 0, "a skip back at the start");
  apply_skip(-10000);
  expect(library.from_ms == 0 && published.position_ms == 0, "and again");
  for (int film = 0; film < 2; film++) {
    play(film, LENGTH_MS - 20000);
    while (library.place_ms < LENGTH_MS - 4000) advance(STEP_MS);
    const int starts = library.starts;
    apply_skip(30000);
    apply_skip(30000);
    expect(library.starts == starts, "a skip forward in the last seconds does not go back");
    watch(WATCH_SECONDS);
    expect(library.furthest_ms == LENGTH_MS, "and the end shows");
  }
}

static void test_skip_after_the_last_key_picture(void) {
  play(1, LENGTH_MS - 60000);
  library.last_key_ms = LENGTH_MS - 30000;
  watch(25);
  apply_skip(10000);
  expect(library.started_ms == LENGTH_MS - 30000, "a skip reaches the last key picture");
  watch(15);
  apply_skip(10000);
  expect(library.started_ms == LENGTH_MS - 30000, "a skip after it goes back to it once");
  watch(5);
  const int starts = library.starts;
  const int64_t place_ms = library.place_ms;
  apply_skip(10000);
  apply_skip(30000);
  expect(library.starts == starts && library.place_ms == place_ms,
    "and the next ones do nothing");
  apply_skip(-20000);
  expect(library.starts == starts + 1, "a skip back still works");
  watch(1);
  apply_skip(30000);
  expect(library.starts == starts + 2, "and a skip forward after it works again");
}

static void test_right_through_a_film(void) {
  static const int waits_ms[] = {0, 200, 1500, 4000};
  for (size_t i = 0; i < sizeof waits_ms / sizeof waits_ms[0]; i++) {
    play(1, 0);
    library.key_gap_ms = 30021;
    library.last_key_ms = 119 * 30021;
    int64_t lowest_ms = 0;
    int steps_back = 0;
    for (int press = 0; press < 400 && library.place_ms < LENGTH_MS - 60000; press++) {
      apply_skip(10000);
      if (library.started_ms < lowest_ms) steps_back++;
      lowest_ms = library.started_ms;
      if (waits_ms[i]) advance(waits_ms[i]);
      if (waits_ms[i] > 1000) follow_media();
    }
    expect(library.place_ms >= LENGTH_MS - 60000 && !steps_back,
      "Right many times reaches the end of a film with rare key pictures");
  }
}

static void test_right_after_a_failed_read(void) {
  play(1, 0);
  library.key_gap_ms = 30021;
  watch(47);
  library.search_fails = 1;
  apply_skip(10000);
  watch(2);
  library.search_fails = 0;
  apply_skip(-10000);
  watch(2);
  apply_skip(30000);
  watch(2);
  apply_skip(30000);
  expect(library.started_ms >= 60000, "a skip back makes Right work again after a failed read");
}

static void test_pause_before_the_place_is_found(void) {
  play(1, 0);
  watch(47);
  begin_watching_the_told_place();
  library.slow_start_ms = SLOW_SEARCH_MS;
  apply_skip(30000);
  toggle_pause();
  for (int second = 0; second < 5; second++) {
    advance(1000);
    follow_media();
    watch_the_told_place();
  }
  expect(published.state == UI_PLAYER_PAUSED && !told.changes,
    "a pause before the place is found does not tell the asked place");
  library.slow_start_ms = 0;
  toggle_pause();
  watch(15);
  expect(told.changes && !told.steps_back && library.started_ms == 70000,
    "and Play goes on from the skip with no step back");
}

static void test_new_film_paused_before_its_place(void) {
  play(1, 0);
  stop_playback();
  char message[96];
  requested = handled = 8;
  library.slow_start_ms = SLOW_SEARCH_MS;
  expect(!start_media(8, 2, 600000, message, sizeof message), "the next film starts");
  toggle_pause();
  follow_media();
  expect(published.position_request == 8 && published.position_ms == 600000,
    "a new film that is paused before its place is found tells the asked place");
}

static void test_place_found_after_the_wait(void) {
  for (int late_ms = 4200; late_ms <= 8200; late_ms += 4000) {
    play(1, 0);
    watch(47);
    library.slow_start_ms = late_ms - START_LATE_MS;
    apply_skip(30000);
    run_player_until(session.starts_at_ms - STEP_MS);
    expect(published.position_ms < 48000 && media.still_ticks <= (late_ms - 3000) / 1000,
      "the wait for a late place counts each second once");
    run_player_until(session.starts_at_ms + 2 * FILM_START_POLL_MS);
    expect(published.position_ms == 70000, "a late place is told as soon as it is found");
    expect(playing, "and the film goes on");
  }
}

static void test_wait_told_until_the_picture(void) {
  play(0, 0);
  expect(!published.picture_waits, "a song has no picture to wait for");
  play(1, 0);
  watch(47);
  expect(!published.picture_waits, "a film that plays waits for no picture");
  library.slow_start_ms = SLOW_SEARCH_MS;
  begin_watching_the_told_place();
  apply_skip(30000);
  expect(published.picture_waits, "a skip with no picture in 3 seconds still waits");
  run_player_until(session.starts_at_ms + 2 * FILM_START_POLL_MS);
  watch_the_told_place();
  expect(told.changes == 1 && published.picture_waits, "the place comes before the picture");
  run_player_until(library.picture_at_ms - STEP_MS);
  expect(published.picture_waits, "and the wait goes on until the picture");
  run_player_until(library.picture_at_ms + 2 * FILM_START_POLL_MS);
  watch_the_told_place();
  expect(!published.picture_waits && published.position_ms / 1000 == 70 && !told.steps_back,
    "the wait ends with the picture, at the place that was told");
  library.slow_start_ms = 0;
  library.slow_search_ms = HOUR_SECONDS * 1000;
  apply_skip(30000);
  const int64_t told_ms = media.start_told_ms;
  run_player_until(told_ms + FILM_PICTURE_LIMIT_MS - 2 * FILM_START_POLL_MS);
  expect(playing && published.picture_waits, "a picture that never comes is awaited for a while");
  run_player_until(told_ms + FILM_PICTURE_LIMIT_MS + 2 * POSITION_TICK_MS);
  expect(!published.picture_waits, "and not for more than 30 seconds");
  library.slow_search_ms = 0;
  play(1, 47000);
  apply_skip(30000);
  toggle_pause();
  expect(!published.picture_waits, "a paused film waits for no picture");
  toggle_pause();
  expect(published.picture_waits, "Play waits again");
  stop_playback();
  expect(!published.picture_waits, "a film that was stopped waits for nothing");
}

static void run_player_until(int64_t until_ms) {
  while (library.now_ms < until_ms) {
    const int64_t left_ms = until_ms - library.now_ms;
    const int64_t tick = tick_ms();
    advance(tick < left_ms ? tick : left_ms);
    if (tick <= left_ms) follow_playback();
  }
}

static void begin_watching_the_told_place(void) {
  memset(&told, 0, sizeof told);
  told.last_ms = published.position_ms;
  told.since_ms = library.now_ms;
}

static void watch_the_told_place(void) {
  if (published.position_ms == told.last_ms) return;
  if (!told.changes++) told.took_ms = library.now_ms - told.since_ms;
  else if (published.position_ms / 1000 < told.last_ms / 1000) told.steps_back++;
  told.last_ms = published.position_ms;
}

static void test_wishes_stay_with_their_film(void) {
  start_through_the_player();
  session.subtitle = 0;
  hold_player();
  player_choose_subtitles(2);
  player_seek_media(1234000);
  player_skip(30);
  player_stop();
  player_play_media(2, 0);
  let_player_go();
  expect(session.subtitle == 0, "the next film does not take the subtitles of the last one");
  expect(library.from_ms == 0, "nor its place");
  hold_player();
  player_choose_subtitles(2);
  press_pause();
  player_play_media(2, 0);
  const int starts = library.starts;
  let_player_go();
  expect(library.starts == starts + 1 && !is_paused(),
    "subtitles and a Pause for the last film do not open the next one twice");
  hold_player();
  player_skip(30);
  let_player_go();
  hold_player();
  player_play_media(3, 0);
  player_choose_subtitles(1);
  apply_media_request(0, 0);
  expect(session.subtitle == 0, "a choice for the next film does not go to the one that ends");
  let_player_go();
  expect(session.subtitle == 1, "and the next film takes it");
}

static void test_presses_around_the_start(void) {
  hold_player();
  player_expect_media(1);
  press_pause();
  expect(wants_pause(), "a Pause while the box reads the file shows at once");
  player_play_media(4, 0);
  let_player_go();
  expect(is_paused() && wants_pause(), "and the film starts paused");
  hold_player();
  player_expect_media(1);
  press_pause();
  press_pause();
  player_play_media(5, 0);
  let_player_go();
  expect(!is_paused() && !wants_pause(), "Play, Pause, Pause plays the film");
  hold_player();
  player_expect_media(1);
  press_pause();
  player_play_media(6, 0);
  press_pause();
  let_player_go();
  expect(!is_paused(), "also when the second Pause comes after the start");
  hold_player();
  player_play_media(7, 0);
  player_skip(30);
  player_set_paused(1);
  let_player_go();
  expect(is_paused() && library.from_ms == 30000, "a skip and a Pause just after Play are kept");
  hold_player();
  player_expect_media(1);
  press_pause();
  player_expect_media(0);
  expect(!wants_pause(), "a file that does not open takes its Pause away");
  player_stop();
  press_pause();
  let_player_go();
  expect(!wants_pause(), "a Pause with nothing playing goes back");
}

static int wants_pause(void) {
  struct player_view view;
  player_read(&view);
  return view.wanted_paused;
}

static void start_through_the_player(void) {
  player_play_media(1, 0);
  settle();
}

static void hold_player(void) {
  held = 0;
  hold_wanted = 1;
  player_apply_four_three();
  while (!held) sched_yield();
}

static void let_player_go(void) {
  hold_wanted = 0;
  settle();
}

static void settle(void) {
  for (int round = 0; round < 3; round++) {
    player_apply_four_three();
    wait_for_player();
  }
}

static int is_paused(void) {
  struct player_view view;
  player_read(&view);
  return view.state == UI_PLAYER_PAUSED;
}

void picture_shape_follow(const struct picture_facts *facts) {
  (void)facts;
  while (hold_wanted) {
    held = 1;
    sched_yield();
  }
}

static void wait_for_player(void) {
  for (;;) {
    pthread_mutex_lock(&player_lock);
    const int done = shape_requests_done == shape_requests;
    pthread_mutex_unlock(&player_lock);
    if (done) return;
    sched_yield();
  }
}

static void play(int film, unsigned at_ms) {
  if (playing) stop_playback();
  const int64_t now_ms = library.now_ms + 60000;
  memset(&library, 0, sizeof library);
  memset(&session, 0, sizeof session);
  memset(&published, 0, sizeof published);
  library.now_ms = now_ms;
  session.film = film;
  requested = handled = 7;
  char message[96];
  expect(!start_media(7, 1, at_ms, message, sizeof message), "the file starts");
  publish(7, UI_PLAYER_PLAYING, "");
  advance(PICTURE_LATE_MS + STEP_MS);
  follow_media();
}

static void pause_for(int seconds) {
  toggle_pause();
  expect((library.paused || !library.running) && published.state == UI_PLAYER_PAUSED,
    "Pause holds the film");
  for (int i = 0; i < seconds; i++) {
    advance(1000);
    follow_media();
  }
  toggle_pause();
}

static void watch(int seconds) {
  for (int i = 0; i < seconds; i++) {
    advance(1000);
    follow_media();
  }
}

static void expect_playing_on(int64_t paused_at_ms, int64_t repeat_ms, const char *what) {
  int64_t lowest_ms = LENGTH_MS;
  for (int i = 0; i < WATCH_SECONDS * 1000 / STEP_MS; i++) {
    advance(STEP_MS);
    if (i % (1000 / STEP_MS) == 0) follow_media();
    if (library.place_ms < lowest_ms) lowest_ms = library.place_ms;
  }
  const int went_on = lowest_ms >= paused_at_ms - repeat_ms &&
    library.place_ms > paused_at_ms + (WATCH_SECONDS - 5) * 1000 - repeat_ms;
  const int says_so = playing && published.state == UI_PLAYER_PLAYING &&
    llabs((int64_t)media.position_ms - library.place_ms) <= 1000;
  expect(went_on && says_so, what);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s (place %lld, state %d)\n", what, (long long)library.place_ms, published.state);
}

static int fake_sleep(unsigned microseconds) {
  advance(microseconds / 1000);
  return 0;
}

static void advance(int64_t milliseconds) {
  if (!library.running || library.paused) {
    library.now_ms += milliseconds;
    return;
  }
  for (int64_t gone = 0; gone < milliseconds; gone += STEP_MS) step();
}

static void step(void) {
  watch_the_told_place();
  library.now_ms += STEP_MS;
  if (library.now_ms < library.picture_at_ms) return;
  if (library.place_ms >= library.buffered_until_ms && library.next_place_ms >= 0) {
    library.place_ms = library.next_place_ms;
    library.next_place_ms = -1;
  }
  const int64_t limit_ms = end_of_what_came();
  library.place_ms = library.place_ms + STEP_MS < limit_ms ? library.place_ms + STEP_MS : limit_ms;
  if (library.place_ms > library.furthest_ms) library.furthest_ms = library.place_ms;
  if (library.connected && library.place_ms + SENT_AHEAD_MS >= LENGTH_MS) {
    session.sent_all = 1;
    session.was_sent = 1;
  }
}

static int64_t end_of_what_came(void) {
  return library.next_place_ms < 0 && library.connected ? LENGTH_MS : library.buffered_until_ms;
}

static int64_t told_place_ms(void) {
  const int64_t early_ms = library.early_ms +
    (library.paused ? library.early_in_a_pause_ms : 0);
  return library.place_ms - early_ms;
}

static void connect_again(void) {
  const int too_late = session.was_sent && library.now_ms - session.began_ms > OPEN_AGAIN_MS;
  library.connected = library.run == session.run && !session.failed && !too_late;
  if (!library.connected) return;
  session.left_ms = 0;
  session.sent_all = 0;
  const int64_t gap_ms = library.key_gap_ms ? library.key_gap_ms : KEY_GAP_MS;
  int64_t key_ms = library.from_ms / gap_ms * gap_ms;
  const int goes_on = library.after_ms && !library.search_fails;
  while (goes_on && key_ms <= library.after_ms) key_ms += gap_ms;
  if (library.last_key_ms && key_ms > library.last_key_ms) key_ms = library.last_key_ms;
  session.start_ms = session.film ? (unsigned)key_ms : library.from_ms;
  if (session.film && library.after_ms && session.start_ms <= library.after_ms) {
    session.last_known = 1;
    session.last_known_ms = session.start_ms;
  }
  session.starts_at_ms = library.now_ms + START_LATE_MS + library.slow_start_ms;
  library.next_place_ms = session.start_ms;
}

int64_t timeshift_now_ms(void) {
  return library.now_ms;
}

int ymm_stream_playerStart(int slot, const char *url, int mode) {
  (void)slot;
  (void)mode;
  const char *run = strstr(url, "&run=");
  const char *from = strstr(url, "&from_ms=");
  const char *after = strstr(url, "&after_ms=");
  if (!run || !from || !after) return -1;
  library.after_ms = (unsigned)atoi(after + 10);
  library.run = (unsigned)atoi(run + 5);
  library.from_ms = (unsigned)atoi(from + 9);
  library.running = 1;
  library.paused = 0;
  library.starts++;
  library.state_at_start = published.state;
  library.next_place_ms = -1;
  connect_again();
  library.place_ms = library.next_place_ms;
  library.started_ms = library.place_ms;
  library.next_place_ms = -1;
  library.picture_at_ms = library.now_ms + PICTURE_LATE_MS + library.slow_search_ms +
    library.slow_start_ms;
  return library.connected ? 0 : -1;
}

int ymm_stream_playerStop(int slot) {
  (void)slot;
  library.held_at_stop = library.frozen;
  hangs += library.pause_stored;
  library.pause_stored = 0;
  library.running = 0;
  library.connected = 0;
  return 0;
}

int ymm_stream_playerSetTrickMode(int slot, int mode, int argument) {
  (void)slot;
  (void)argument;
  if (mode == TRICK_PAUSE) {
    library.pause_stored = library.now_ms < library.picture_at_ms;
    library.paused = 1;
    library.connected = 0;
    if (library.next_place_ms < 0) {
      const int64_t end_ms = library.place_ms + BUFFER_MS;
      library.buffered_until_ms = end_ms < LENGTH_MS ? end_ms : LENGTH_MS;
    }
    if (!session.sent_all) session.left_ms = library.now_ms;
  }
  if (mode == TRICK_RESUME) {
    library.paused = 0;
    connect_again();
  }
  return 0;
}

int ymm_stream_playerGetStatus(int slot, int *mode, int *argument) {
  (void)slot;
  (void)argument;
  if (!library.running) return -99;
  *mode = library.now_ms < library.picture_at_ms ? VENDOR_MODE_OPENING
    : library.paused ? TRICK_PAUSE : TRICK_RESUME;
  return 0;
}

int ymm_stream_playerGetPlaytime(int slot, word *milliseconds) {
  (void)slot;
  *milliseconds = (word)(told_place_ms() - library.started_ms);
  return 0;
}

int ymm_stream_playerGetTotalTime(int slot, word *milliseconds) {
  (void)slot;
  (void)milliseconds;
  return -1;
}

int ymm_decoder_setVideoFreeze(int freeze) {
  library.frozen = freeze;
  return 0;
}

int ymm_decoder_setSTCTrickModeDisable(int slot) {
  (void)slot;
  return 0;
}

int ys_set_audio_output(void) {
  return 0;
}

int NEXUS_AudioDecoder_GetStatus(void *decoder, void *status) {
  (void)decoder;
  (void)status;
  return 0;
}

void NEXUS_AudioDecoder_GetTrickState(void *decoder, struct playback_sound *state) {
  (void)decoder;
  memset(state, 0, sizeof *state);
}

int mosaic_main_decoder_status(void *status) {
  word *words = status;
  const int shown = session.film && library.running && library.now_ms >= library.picture_at_ms;
  words[STATUS_STARTED] = library.running;
  if (shown) library.last_pts = (word)((told_place_ms() + MEDIA_HELPER_LEAD_MS) * PTS_PER_MS);
  words[VIDEO_STATUS_PTS] = library.last_pts;
  words[STATUS_DISPLAYED] = shown
    ? (word)((library.now_ms - library.picture_at_ms) / PICTURE_MS + 1)
    : 0;
  return 0;
}

int library_channel_radio(const char *uuid) {
  (void)uuid;
  return 0;
}

int media_position_known(unsigned position_ms, unsigned length_ms) {
  return position_ms < length_ms + 1000;
}

void media_progress_note(int64_t bytes, const char *name, unsigned position_ms,
  unsigned length_ms) {
  (void)bytes;
  (void)name;
  (void)length_ms;
  session.noted_ms = position_ms;
}

void media_session_forget_last_key(unsigned id) {
  (void)id;
  session.last_known = 0;
}

void media_session_choose(unsigned id, int audio, int subtitle) {
  (void)id;
  (void)audio;
  session.subtitle = subtitle;
}

unsigned media_session_next_run(unsigned id) {
  (void)id;
  session.run++;
  session.began_ms = library.now_ms;
  session.left_ms = 0;
  session.sent_all = 0;
  session.was_sent = 0;
  session.failed = 0;
  return session.run;
}

int media_session_read(unsigned id, struct media_session_view *view) {
  if (session.left_ms && library.now_ms - session.left_ms > PLAYER_BACK_MS) session.failed = 1;
  memset(view, 0, sizeof *view);
  view->id = id;
  view->run = session.run;
  view->started = library.running && library.now_ms >= session.starts_at_ms;
  view->start_ms = session.start_ms;
  view->sent_all = session.sent_all;
  view->failed = session.failed;
  view->last_key_known = session.last_known;
  view->last_key_ms = session.last_known_ms;
  view->facts.kind = session.film ? MEDIA_VIDEO : MEDIA_MUSIC;
  view->facts.length_ms = LENGTH_MS;
  view->facts.subtitle_count = 3;
  view->subtitle = session.subtitle;
  return 0;
}
