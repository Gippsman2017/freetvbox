#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ui_kids_rules.h"

#define KIDS_CHANNEL "0a0b0c0d"
#define NEWS_CHANNEL "0e0f1011"
#define DAY 86400

static int failures;
static struct ui_kids_rules rules;

static void expect(int condition, const char *test, const char *what);
static void test_start_choices(void);
static void test_childrens_channels(void);
static void test_childrens_series(void);
static void test_open_state(void);
static void test_settled_rules(void);
static void test_choices(void);
static void test_door(void);
static void test_bedtime_limits(void);
static void test_phases_through_midnight(void);
static void test_weekend_nights(void);
static void test_daylight_saving(void);
static void test_warnings(void);
static void test_extra_time(void);
static void test_extra_time_ends_tonight(void);
static void test_finish_programme(void);
static void test_clock_not_set(void);
static void test_restart_at_every_state(void);
static void test_standby(void);
static void test_standby_after_bedtime(void);
static void test_channel_rules(void);
static void test_unknown_programme(void);
static void test_programme_rating(void);
static void test_recording_rules(void);
static void test_games_and_phone(void);
static void test_leave_pin(void);
static void test_keys_that_lead_out(void);
static void test_keys_while_closed(void);
static void test_menu_presses(void);
static void test_buttons_to_leave(void);
static int pins_after(enum ui_kids_sequence wanted, const enum ui_key *keys, int count,
  int64_t apart);
static void test_random_keys_open_few_pins(void);
static void test_leaving_open_menu(void);
static void test_keys_at_pin(void);
static void test_keys_at_sheet(void);
static void test_next_episode(void);
static int below_m(const struct ui_recording *recording);
static void use_rules(enum ui_kids_opens opens);
static struct ui_kids_session session_open(void);
static int64_t at(int month, int day, int hour, int minute, int second);
static struct ui_kids_state step(struct ui_kids_session *session, int64_t clock);
static struct ui_kids_moment moment_at(int64_t clock);
static enum ui_kids_key press(enum ui_kids_phase phase, enum ui_kids_where where, enum ui_key key);

int main(void) {
  setenv("TZ", "Australia/Sydney", 1);
  tzset();
  test_start_choices();
  test_childrens_channels();
  test_childrens_series();
  test_open_state();
  test_settled_rules();
  test_choices();
  test_door();
  test_bedtime_limits();
  test_phases_through_midnight();
  test_weekend_nights();
  test_daylight_saving();
  test_warnings();
  test_extra_time();
  test_extra_time_ends_tonight();
  test_finish_programme();
  test_clock_not_set();
  test_restart_at_every_state();
  test_standby();
  test_standby_after_bedtime();
  test_channel_rules();
  test_unknown_programme();
  test_programme_rating();
  test_recording_rules();
  test_games_and_phone();
  test_leave_pin();
  test_keys_that_lead_out();
  test_keys_while_closed();
  test_menu_presses();
  test_buttons_to_leave();
  test_random_keys_open_few_pins();
  test_leaving_open_menu();
  test_keys_at_pin();
  test_keys_at_sheet();
  test_next_episode();
  if (failures) return 1;
  printf("kids rules: all tests passed\n");
  return 0;
}

static void test_start_choices(void) {
  static struct ui_channel channels[4] = {
    {.number = 2, .name = "ABC TV", .uuid = "aa"},
    {.number = 22, .name = "ABC Kids/ABC Family", .uuid = KIDS_CHANNEL},
    {.number = 200, .name = "ABC KIDS Listen", .uuid = "bb", .radio = 1},
    {.number = 23, .name = "ABC Kids", .uuid = "cc", .blocked = 1},
  };
  ui_kids_start_choices(&rules, channels, 4, NULL);
  expect(rules.opens == UI_KIDS_FROM_MENU && !rules.locked, "start",
    "Kids is in the menu from the start, with no lock");
  expect(rules.channel_count == 1 && ui_kids_channel_chosen(&rules, KIDS_CHANNEL), "start",
    "only the ABC Kids TV channel is chosen, not the radio or a blocked one");
  expect(rules.series_count == 0 && rules.game_count == UI_KIDS_BUILT_IN_GAMES, "start",
    "no series and the six built-in games");
  expect(rules.limit == UI_LIMIT_G && !rules.bedtime.on && rules.bedtime.weekdays == 1170 &&
    rules.bedtime.weekends == 1230 && rules.bedtime.morning == 360, "start", "limit and times");
  const struct ui_pin_hours hours = {1, 7 * 60, 20 * 60};
  ui_kids_start_choices(&rules, channels, 4, &hours);
  expect(rules.bedtime.weekdays == 1200 && rules.bedtime.weekends == 1200 &&
    rules.bedtime.morning == 420, "start", "the first times copy the parental hours");
  const struct ui_pin_hours night = {1, 21 * 60, 7 * 60};
  ui_kids_start_choices(&rules, channels, 4, &night);
  expect(ui_kids_bedtime_valid(&rules.bedtime) && rules.bedtime.weekdays == 1170, "start",
    "hours that make no bedtime are not copied");
}

static void test_childrens_channels(void) {
  static const struct {
    struct ui_channel channel;
    int childrens;
  } cases[] = {
    {{.name = "ABC Kids", .uuid = "a"}, 1}, {{.name = "ABC Kids/ABC Family", .uuid = "a"}, 1},
    {{.name = "ABC Kids QLD/NT/SA", .uuid = "a"}, 1}, {{.name = "ABC KIDS SE", .uuid = "a"}, 1},
    {{.name = "Nickelodeon", .uuid = "a"}, 1}, {{.name = "Nick Jr", .uuid = "a"}, 1},
    {{.name = "Nick Jr.", .uuid = "a"}, 1}, {{.name = "Kidspot TV", .uuid = "a"}, 0},
    {{.name = "Nick", .uuid = "a"}, 0}, {{.name = "ABC TV", .uuid = "a"}, 0}, {{.name = ""}, 0},
    {{.name = "ABC Kids", .uuid = "a", .hidden = 1}, 0},
    {{.name = "ABC Kids", .uuid = "a", .blocked = 1}, 0},
    {{.name = "ABC Kids listen", .uuid = "a", .radio = 1}, 0},
    {{.name = "ABC Kids", .uuid = "stream-0000000000000080"}, 0},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    ui_kids_find_channels(&rules, &cases[i].channel, 1);
    expect(rules.channel_count == cases[i].childrens && !rules.own_channels, "channels",
      cases[i].channel.name);
  }
}

static void test_childrens_series(void) {
  static const struct ui_recording recordings[] = {
    {.title = "Bluey", .channel_uuid = KIDS_CHANNEL, .rating = UI_RATING_G},
    {.title = "Bluey", .channel_uuid = KIDS_CHANNEL, .rating = UI_RATING_C},
    {.title = "A film", .channel_uuid = KIDS_CHANNEL, .rating = UI_RATING_PG},
    {.title = "No rating", .channel_uuid = KIDS_CHANNEL},
    {.title = "Play School", .channel_uuid = "aa", .rating = UI_RATING_C, .childrens = 1},
    {.title = "Teen show", .channel_uuid = "aa", .rating = UI_RATING_M, .childrens = 1},
    {.title = "News", .channel_uuid = "aa", .rating = UI_RATING_G},
    {.title = "Blocked", .channel_uuid = "aa", .rating = UI_RATING_G, .childrens = 1, .blocked = 1},
  };
  use_rules(UI_KIDS_FROM_MENU);
  ui_kids_find_series(&rules, &rules, recordings, 8);
  expect(rules.series_count == 2 && ui_kids_series_chosen(&rules, "Bluey") &&
    ui_kids_series_chosen(&rules, "Play School") && !rules.own_series, "series",
    "a children's channel or genre, with a rating of G or lower");
}

static void test_open_state(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  ui_kids_choose_series(&rules, "Play School", 1);
  rules.phone = UI_KIDS_PHONE_CHOSEN;
  ui_kids_keep_open_rules(&rules);
  struct ui_kids_session session;
  ui_kids_session_start(&session, &rules, 1);
  expect(!session.open, "open", "with no lock the box starts in the full menu");
  ui_kids_session_open(&session);
  const struct ui_kids_state night = step(&session, at(12, 23, 19, 31, 0));
  expect(night.phase == UI_KIDS_OPEN && !night.locked && night.seconds_left < 0 &&
    night.warning == UI_KIDS_NO_WARNING, "open", "there is no bedtime at 7:31pm");
  const struct ui_kids_moment no_clock = {.monotonic = 5};
  expect(ui_kids_step(&session, &rules, 1, &no_clock).phase == UI_KIDS_OPEN, "open",
    "the clock does not matter");
  expect(ui_kids_session_add_time(&session, &rules, &no_clock, 15), "open", "no extra time");
  const struct ui_pin_hours always = {0, 0, 0};
  expect(!ui_kids_leave_needs_pin(&rules, &always, 1300) &&
    !ui_kids_leave_needs_pin(&rules, &always, UI_MINUTE_UNKNOWN), "open", "no PIN to leave");
  expect(!ui_kids_phone_refusal(&rules, UI_KIDS_OPEN, 0) &&
    rules.sharing == UI_KIDS_SHARING_LEFT, "open", "phones and sharing go on");
  const struct ui_parental strict = {.pin_set = 1, .unrated_needs_pin = 1};
  const struct ui_parental plain = {.pin_set = 1};
  const struct ui_watch_subject none = {0, UI_RATING_NONE, 0};
  expect(ui_kids_recording_refusal(&rules, &strict, "Play School", none) == UI_KIDS_UNRATED &&
    !ui_kids_recording_refusal(&rules, &plain, "Play School", none), "open",
    "an episode with no rating follows the parental setting");
  ui_kids_session_standby(&session, &rules);
  expect(!session.open, "open", "standby closes it");
}

static void test_settled_rules(void) {
  ui_kids_start_choices(&rules, NULL, 0, NULL);
  rules.opens = UI_KIDS_AT_POWER_ON;
  rules.bedtime.on = 1;
  ui_kids_settle(&rules);
  expect(rules.opens == UI_KIDS_FROM_MENU && !rules.bedtime.on && !rules.own_games, "settle",
    "with no lock there is no bedtime and no start in the kids menu");
  rules.locked = 1;
  ui_kids_settle(&rules);
  expect(rules.own_channels && rules.own_series && rules.own_games, "settle",
    "the lock keeps the three lists as they are");
}

static void test_door(void) {
  const char *test = "door";
  struct ui_kids_door door = {0};
  expect(ui_kids_door_step(&door, UI_KIDS_FULL_MENU, UI_KIDS_OPEN) == UI_KIDS_WHOLE_INTRO, test,
    "opening from the menu plays the intro");
  expect(ui_kids_door_step(&door, UI_KIDS_OPEN, UI_KIDS_OPEN) == UI_KIDS_NO_ENTRANCE, test,
    "it plays once");
  expect(ui_kids_door_step(&door, UI_KIDS_OPEN, UI_KIDS_BEDTIME) == UI_KIDS_NO_ENTRANCE &&
    ui_kids_door_step(&door, UI_KIDS_BEDTIME, UI_KIDS_OPEN) == UI_KIDS_NO_ENTRANCE, test,
    "none when more time is added at bedtime");
  door = (struct ui_kids_door){0};
  expect(ui_kids_door_step(&door, UI_KIDS_FULL_MENU, UI_KIDS_NO_CLOCK) == UI_KIDS_NO_ENTRANCE &&
    ui_kids_door_step(&door, UI_KIDS_NO_CLOCK, UI_KIDS_OPEN) == UI_KIDS_WHOLE_INTRO, test,
    "it waits for the clock at the start of the box");
  door = (struct ui_kids_door){0};
  expect(ui_kids_door_step(&door, UI_KIDS_FULL_MENU, UI_KIDS_BEDTIME) == UI_KIDS_NO_ENTRANCE &&
    ui_kids_door_step(&door, UI_KIDS_BEDTIME, UI_KIDS_OPEN) == UI_KIDS_NO_ENTRANCE, test,
    "none for a start at night");
  ui_kids_door_sleep(&door);
  expect(ui_kids_door_step(&door, UI_KIDS_FULL_MENU, UI_KIDS_OPEN) == UI_KIDS_NO_ENTRANCE, test,
    "none while the box is in standby");
  ui_kids_door_wake(&door);
  expect(ui_kids_door_step(&door, UI_KIDS_OPEN, UI_KIDS_OPEN) == UI_KIDS_SHORT_INTRO, test,
    "the short one after a wake");
  ui_kids_door_sleep(&door);
  ui_kids_door_wake(&door);
  expect(ui_kids_door_step(&door, UI_KIDS_BEDTIME, UI_KIDS_BEDTIME) == UI_KIDS_NO_ENTRANCE &&
    ui_kids_door_step(&door, UI_KIDS_BEDTIME, UI_KIDS_OPEN) == UI_KIDS_NO_ENTRANCE, test,
    "none after a wake at night");
}

static void test_choices(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  expect(!ui_kids_choose_series(&rules, "Bluey", 1) && ui_kids_series_chosen(&rules, "BLUEY"),
    "choices", "a series matches in any case, as its folder does");
  const int before = rules.series_count;
  ui_kids_choose_series(&rules, "bluey", 1);
  expect(rules.series_count == before, "choices", "the same series is kept once");
  ui_kids_choose_series(&rules, "Bluey", 0);
  expect(!ui_kids_series_chosen(&rules, "Bluey"), "choices", "a series is removed");
  expect(!ui_kids_series_chosen(&rules, "") && !ui_kids_channel_chosen(&rules, ""), "choices",
    "an empty name is never chosen");
  static const char stream[] = "stream-0000000000000080";
  expect(ui_kids_choose_channel(&rules, stream, 1) && !ui_kids_channel_chosen(&rules, stream),
    "choices", "an internet stream cannot be chosen");
  snprintf(rules.channels[rules.channel_count++], sizeof rules.channels[0], "%s", stream);
  const struct ui_parental parental = {.pin_set = 1};
  const struct ui_watch_subject radio = {0, UI_RATING_NONE, 1};
  expect(ui_kids_live_refusal(&rules, &parental, stream, radio, 1) == UI_KIDS_NOT_CHOSEN,
    "choices", "a stream in a changed file is refused too");
  expect(!ui_kids_choose_channel(&rules, stream, 0), "choices", "and it can be removed");
  int refused = 0;
  for (int i = 0; i <= UI_KIDS_CHANNEL_LIMIT; i++) {
    char uuid[16];
    snprintf(uuid, sizeof uuid, "%x", 0xf000 + i);
    refused += ui_kids_choose_channel(&rules, uuid, 1);
  }
  expect(refused && rules.channel_count == UI_KIDS_CHANNEL_LIMIT, "choices", "a full list refuses");
}

static void test_bedtime_limits(void) {
  const struct ui_kids_bedtime good = {1, 16 * 60, 23 * 60 + 45, 4 * 60};
  const struct ui_kids_bedtime early = {1, 15 * 60 + 45, 1230, 360};
  const struct ui_kids_bedtime late = {1, 1170, 1230, 12 * 60};
  const struct ui_kids_bedtime odd = {1, 1171, 1230, 360};
  expect(ui_kids_bedtime_valid(&good) && !ui_kids_bedtime_valid(&early) &&
    !ui_kids_bedtime_valid(&late) && !ui_kids_bedtime_valid(&odd), "limits", "bedtime ranges");
}

static void test_phases_through_midnight(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  const int64_t tuesday = at(12, 22, 0, 0, 0);
  int wrong = 0;
  for (int64_t clock = tuesday; clock < tuesday + 2 * DAY; clock += 60) {
    const time_t moment = (time_t)clock;
    struct tm local;
    localtime_r(&moment, &local);
    const int minute = local.tm_hour * 60 + local.tm_min;
    const enum ui_kids_phase wanted = minute >= 360 && minute < 1170 ? UI_KIDS_OPEN
      : UI_KIDS_BEDTIME;
    wrong += step(&session, clock).phase != wanted;
  }
  expect(!wrong, "midnight", "closed from 7:30pm to 6:00am, through midnight, every minute");
  expect(step(&session, at(12, 22, 19, 29, 59)).phase == UI_KIDS_OPEN &&
    step(&session, at(12, 22, 19, 30, 0)).phase == UI_KIDS_BEDTIME, "midnight", "the stop second");
  expect(step(&session, at(12, 22, 23, 0, 0)).opens_at == at(12, 23, 6, 0, 0) &&
    step(&session, at(12, 23, 1, 0, 0)).opens_at == at(12, 23, 6, 0, 0), "midnight",
    "the morning time is the same before and after midnight");
}

static void test_weekend_nights(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  for (int day = 20; day < 27; day++) {
    const int weekend_night = day == 25 || day == 26;
    expect((step(&session, at(12, day, 20, 0, 0)).phase == UI_KIDS_OPEN) == weekend_night,
      "weekend", "only Friday and Saturday nights are open at 8:00pm");
  }
  expect(step(&session, at(12, 26, 0, 30, 0)).phase == UI_KIDS_BEDTIME, "weekend",
    "Friday night stays closed after midnight");
}

static void test_daylight_saving(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  for (int64_t clock = at(10, 3, 20, 30, 0); clock < at(10, 4, 6, 0, 0); clock += 60) {
    if (step(&session, clock).phase == UI_KIDS_BEDTIME) continue;
    expect(0, "daylight saving", "open during the night the clocks go forward");
    break;
  }
  const struct ui_kids_state spring = step(&session, at(10, 3, 23, 0, 0));
  expect(spring.opens_at - at(10, 3, 23, 0, 0) == 6 * 3600, "daylight saving",
    "the morning is 6 hours away when the clocks go forward");
  expect(step(&session, at(10, 4, 6, 0, 0)).phase == UI_KIDS_OPEN, "daylight saving",
    "opens at 6:00am on the new time");
  for (int64_t clock = at(4, 4, 20, 30, 0); clock < at(4, 5, 6, 0, 0); clock += 60) {
    if (step(&session, clock).phase == UI_KIDS_BEDTIME) continue;
    expect(0, "daylight saving", "open during the night the clocks go back");
    break;
  }
  const struct ui_kids_state autumn = step(&session, at(4, 4, 23, 0, 0));
  expect(autumn.opens_at - at(4, 4, 23, 0, 0) == 8 * 3600, "daylight saving",
    "the morning is 8 hours away when the clocks go back");
  expect(step(&session, at(4, 5, 19, 0, 0)).seconds_left == 1800, "daylight saving",
    "the time left is right on the day of the change");
}

static void test_warnings(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  const struct ui_kids_state day = step(&session, at(12, 22, 18, 59, 59));
  expect(!day.sunset && day.warning == UI_KIDS_NO_WARNING, "warnings", "nothing before sunset");
  expect(step(&session, at(12, 22, 19, 0, 0)).sunset, "warnings", "sunset 30 minutes before");
  expect(step(&session, at(12, 22, 19, 20, 0)).warning == UI_KIDS_FIRST_WARNING, "warnings",
    "10 minutes before");
  const struct ui_kids_state last = step(&session, at(12, 22, 19, 29, 18));
  expect(last.warning == UI_KIDS_LAST_WARNING && last.seconds_left == 42 &&
    last.stops_at == at(12, 22, 19, 30, 0), "warnings", "the last minute counts down");
  rules.bedtime.on = 0;
  const struct ui_kids_state off = step(&session, at(12, 22, 23, 0, 0));
  expect(off.phase == UI_KIDS_OPEN && off.seconds_left == -1 && !off.warning, "warnings",
    "no bedtime, no stop and no warning");
}

static void test_extra_time(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  const int64_t closed = at(12, 22, 19, 32, 0);
  step(&session, closed);
  struct ui_kids_moment moment = moment_at(closed);
  expect(!ui_kids_session_add_time(&session, &rules, &moment, 15), "extra", "15 minutes taken");
  const struct ui_kids_state state = step(&session, closed);
  expect(state.phase == UI_KIDS_OPEN && state.stops_at == at(12, 22, 19, 47, 0), "extra",
    "opens until 7:47pm");
  expect(step(&session, at(12, 22, 19, 46, 30)).warning == UI_KIDS_LAST_WARNING, "extra",
    "warns again before the new time");
  expect(step(&session, at(12, 22, 19, 47, 0)).phase == UI_KIDS_BEDTIME, "extra", "stops again");
  session = session_open();
  moment = moment_at(at(12, 22, 19, 0, 0));
  ui_kids_session_add_time(&session, &rules, &moment, 30);
  expect(step(&session, at(12, 22, 19, 59, 59)).phase == UI_KIDS_OPEN &&
    step(&session, at(12, 22, 20, 0, 0)).phase == UI_KIDS_BEDTIME, "extra",
    "before bedtime, the time is added to tonight's bedtime");
  moment = moment_at(at(12, 22, 20, 0, 0));
  expect(ui_kids_session_add_time(&session, &rules, &moment, 20) &&
    ui_kids_session_add_time(&session, &rules, &moment, 0), "extra", "other lengths are refused");
  rules.bedtime.on = 0;
  expect(ui_kids_session_add_time(&session, &rules, &moment, 15), "extra",
    "no extra time with bedtime off");
}

static void test_extra_time_ends_tonight(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  struct ui_kids_moment moment = moment_at(at(12, 22, 19, 40, 0));
  ui_kids_session_add_time(&session, &rules, &moment, 60);
  step(&session, at(12, 22, 19, 40, 1));
  expect(step(&session, at(12, 22, 20, 40, 0)).phase == UI_KIDS_BEDTIME, "tonight", "ends tonight");
  step(&session, at(12, 23, 12, 0, 0));
  expect(step(&session, at(12, 23, 19, 30, 0)).phase == UI_KIDS_BEDTIME, "tonight",
    "the next night has the usual bedtime");
  ui_kids_session_add_time(&session, &rules, &moment, 60);
  struct ui_kids_moment jumped = moment_at(at(12, 22, 19, 41, 0));
  jumped.monotonic += 3600;
  jumped.clock = at(12, 22, 18, 0, 0) + 5 * 3600;
  expect(ui_kids_step(&session, &rules, 1, &jumped).phase == UI_KIDS_BEDTIME, "tonight",
    "a clock that moves does not lengthen it");
}

static void test_finish_programme(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  const int64_t bedtime = at(12, 22, 19, 30, 0);
  struct ui_kids_moment moment = moment_at(bedtime - 1);
  moment.playing_seconds_left = 300;
  ui_kids_step(&session, &rules, 1, &moment);
  moment = moment_at(bedtime);
  moment.playing_seconds_left = 299;
  expect(ui_kids_step(&session, &rules, 1, &moment).phase == UI_KIDS_BEDTIME, "finish",
    "the first rule stops at the time");
  rules.stop = UI_KIDS_FINISH_PROGRAMME;
  session = session_open();
  moment = moment_at(bedtime - 1);
  moment.playing_seconds_left = 3000;
  ui_kids_step(&session, &rules, 1, &moment);
  moment = moment_at(bedtime);
  moment.playing_seconds_left = 2999;
  const struct ui_kids_state finishing = ui_kids_step(&session, &rules, 1, &moment);
  expect(finishing.phase == UI_KIDS_OPEN && finishing.finishing && finishing.seconds_left == 900,
    "finish", "a long programme gets 15 minutes at most");
  moment = moment_at(bedtime + 899);
  moment.playing_seconds_left = 5000;
  expect(ui_kids_step(&session, &rules, 1, &moment).phase == UI_KIDS_OPEN, "finish",
    "still open one second before");
  moment = moment_at(bedtime + 900);
  moment.playing_seconds_left = 5000;
  expect(ui_kids_step(&session, &rules, 1, &moment).phase == UI_KIDS_BEDTIME, "finish",
    "the next programme does not lengthen it");
  moment = moment_at(bedtime + 901);
  moment.playing_seconds_left = 5000;
  expect(ui_kids_step(&session, &rules, 1, &moment).phase == UI_KIDS_BEDTIME, "finish",
    "it does not start again");
}

static void test_clock_not_set(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  struct ui_kids_moment moment = moment_at(at(12, 22, 12, 0, 0));
  moment.clock_known = 0;
  expect(ui_kids_step(&session, &rules, 1, &moment).phase == UI_KIDS_NO_CLOCK, "clock",
    "closed at noon while the clock is not set");
  ui_kids_session_add_time(&session, &rules, &moment, 15);
  const struct ui_kids_state extra = ui_kids_step(&session, &rules, 1, &moment);
  expect(extra.phase == UI_KIDS_OPEN && extra.seconds_left == 900 && !extra.stops_at, "clock",
    "extra time counts without the clock");
  moment.monotonic += 900;
  expect(ui_kids_step(&session, &rules, 1, &moment).phase == UI_KIDS_NO_CLOCK, "clock",
    "and ends without the clock");
  expect(step(&session, at(12, 22, 12, 0, 0)).phase == UI_KIDS_OPEN, "clock",
    "opens when the clock is set");
  rules.bedtime.on = 0;
  expect(ui_kids_step(&session, &rules, 1, &moment).phase == UI_KIDS_OPEN, "clock",
    "with bedtime off, the clock is not needed");
}

static void test_restart_at_every_state(void) {
  const int64_t noon = at(12, 22, 12, 0, 0);
  const int64_t night = at(12, 22, 21, 0, 0);
  for (int opens = UI_KIDS_FROM_MENU; opens <= UI_KIDS_AT_POWER_ON; opens++) {
    use_rules((enum ui_kids_opens)opens);
    for (int was_open = 0; was_open < 2; was_open++) {
      const int wants_kids = was_open || opens == UI_KIDS_AT_POWER_ON;
      struct ui_kids_session session;
      ui_kids_session_start(&session, &rules, was_open);
      struct ui_kids_moment moment = moment_at(noon);
      moment.clock_known = 0;
      expect((ui_kids_step(&session, &rules, 1, &moment).phase == UI_KIDS_NO_CLOCK) == wants_kids,
        "restart", "with no clock, a box in the kids menu never shows the full menu");
      expect((step(&session, noon).phase == UI_KIDS_OPEN) == wants_kids, "restart", "at noon");
      ui_kids_session_start(&session, &rules, was_open);
      expect((step(&session, night).phase == UI_KIDS_BEDTIME) == wants_kids, "restart", "at night");
    }
  }
  use_rules(UI_KIDS_FROM_MENU);
  struct ui_kids_session session = session_open();
  struct ui_kids_moment moment = moment_at(night);
  ui_kids_session_add_time(&session, &rules, &moment, 60);
  ui_kids_session_start(&session, &rules, session.open);
  expect(step(&session, night).phase == UI_KIDS_BEDTIME, "restart",
    "extra time does not survive a restart");
  use_rules(UI_KIDS_OFF);
  ui_kids_session_start(&session, &rules, 1);
  expect(step(&session, night).phase == UI_KIDS_FULL_MENU, "restart", "off stays off");
}

static void test_standby(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  ui_kids_session_leave(&session);
  expect(step(&session, at(12, 22, 21, 0, 0)).phase == UI_KIDS_FULL_MENU, "standby",
    "a parent who left keeps the full menu at night");
  ui_kids_session_standby(&session, &rules);
  expect(step(&session, at(12, 22, 21, 0, 0)).phase == UI_KIDS_BEDTIME, "standby",
    "standby brings the kids menu back");
  rules.opens = UI_KIDS_FROM_MENU;
  ui_kids_session_leave(&session);
  ui_kids_session_standby(&session, &rules);
  expect(!session.open, "standby", "from the menu, the full menu stays after standby");
  ui_kids_session_open(&session);
  ui_kids_session_standby(&session, &rules);
  expect(session.open, "standby", "and an open kids menu stays open");
}

static void test_standby_after_bedtime(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_kids_session session = session_open();
  const int64_t bedtime = at(12, 22, 19, 30, 0);
  step(&session, bedtime - 1);
  expect(!ui_kids_standby_due(&session, bedtime + 9999), "rest", "never due while open");
  step(&session, bedtime);
  expect(!ui_kids_standby_due(&session, bedtime + 299) &&
    ui_kids_standby_due(&session, bedtime + 300), "rest", "due 5 minutes after bedtime");
  ui_kids_session_note_key(&session, bedtime + 200);
  expect(!ui_kids_standby_due(&session, bedtime + 300) &&
    ui_kids_standby_due(&session, bedtime + 500), "rest", "a button starts the 5 minutes again");
}

static void test_channel_rules(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  struct ui_parental parental = {.pin_set = 1, .limit = UI_LIMIT_PG};
  const struct ui_watch_subject g = {0, UI_RATING_G, 0};
  const struct ui_watch_subject pg = {0, UI_RATING_PG, 0};
  const struct ui_watch_subject m = {0, UI_RATING_M, 0};
  const struct ui_watch_subject none = {0, UI_RATING_NONE, 0};
  const struct ui_watch_subject blocked = {1, UI_RATING_G, 0};
  expect(!ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, g), "channels", "G plays");
  expect(ui_kids_channel_refusal(&rules, &parental, NEWS_CHANNEL, g) == UI_KIDS_NOT_CHOSEN,
    "channels", "a channel that is not chosen is refused");
  expect(ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, pg) == UI_KIDS_ABOVE_LIMIT,
    "channels", "the kids limit applies on a chosen channel");
  expect(ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, blocked) == UI_KIDS_BLOCKED,
    "channels", "a block applies on a chosen channel");
  rules.limit = UI_LIMIT_MA15;
  expect(ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, m) == UI_KIDS_ABOVE_LIMIT &&
    !ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, pg), "channels",
    "the lower limit applies");
  rules.limit = UI_LIMIT_G;
  rules.limit_from = UI_KIDS_LIMIT_SHARED;
  expect(!ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, pg) &&
    ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, m), "channels",
    "a shared limit is the parental one");
  expect(!ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, none), "channels", "no rating");
  parental.unrated_needs_pin = 1;
  expect(ui_kids_channel_refusal(&rules, &parental, KIDS_CHANNEL, none) == UI_KIDS_UNRATED,
    "channels", "no rating follows the parental setting");
}

static void test_unknown_programme(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  const struct ui_parental parental = {.pin_set = 1};
  const struct ui_watch_subject none = {0, UI_RATING_NONE, 0};
  const struct ui_watch_subject radio = {0, UI_RATING_NONE, 1};
  const struct ui_watch_subject m = {0, UI_RATING_M, 0};
  expect(ui_kids_live_refusal(&rules, &parental, KIDS_CHANNEL, none, 0) == UI_KIDS_UNRATED,
    "unknown", "no picture while the programme on a chosen channel is not known");
  expect(!ui_kids_live_refusal(&rules, &parental, KIDS_CHANNEL, none, 1), "unknown",
    "a programme that the guide lists with no rating plays");
  expect(!ui_kids_live_refusal(&rules, &parental, KIDS_CHANNEL, radio, 0), "unknown",
    "radio needs no guide");
  expect(ui_kids_live_refusal(&rules, &parental, KIDS_CHANNEL, m, 1) == UI_KIDS_ABOVE_LIMIT &&
    ui_kids_live_refusal(&rules, &parental, NEWS_CHANNEL, none, 0) == UI_KIDS_NOT_CHOSEN,
    "unknown", "the other rules come first");
}

static void test_programme_rating(void) {
  const struct ui_guide_event events[] = {
    {.start = 1000, .stop = 2000, .rating = UI_RATING_G},
    {.start = 2060, .stop = 3000, .rating = UI_RATING_M},
    {.start = 3000, .stop = 4000, .rating = UI_RATING_NONE},
    {.start = 4200, .stop = 5000, .rating = UI_RATING_G},
  };
  enum ui_rating rating;
  expect(ui_kids_programme_rating(events, 4, 1500, &rating) && rating == UI_RATING_G, "guide",
    "the programme on now gives the rating");
  expect(ui_kids_programme_rating(events, 4, 3500, &rating) && rating == UI_RATING_NONE, "guide",
    "a listed programme with no rating is known");
  expect(ui_kids_programme_rating(events, 4, 2030, &rating) && rating == UI_RATING_M, "guide",
    "a gap of a minute takes the higher rating of both sides");
  expect(!ui_kids_programme_rating(events, 4, 4100, &rating), "guide",
    "a longer gap is not known");
  expect(!ui_kids_programme_rating(events, 4, 500, &rating) &&
    !ui_kids_programme_rating(events, 4, 5000, &rating) &&
    !ui_kids_programme_rating(NULL, 0, 1500, &rating), "guide",
    "before the guide, after it and with no guide, nothing is known");
}

static void test_recording_rules(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  ui_kids_choose_series(&rules, "Play School", 1);
  const struct ui_parental parental = {.pin_set = 1, .unrated_needs_pin = 1};
  const struct ui_watch_subject none = {0, UI_RATING_NONE, 0};
  const struct ui_watch_subject m = {0, UI_RATING_M, 0};
  const struct ui_watch_subject blocked = {1, UI_RATING_NONE, 0};
  expect(!ui_kids_recording_refusal(&rules, &parental, "Play School", none), "recordings",
    "a chosen recording with no rating plays");
  expect(ui_kids_recording_refusal(&rules, &parental, "The Block", none) == UI_KIDS_NOT_CHOSEN,
    "recordings", "a new series is not chosen");
  expect(ui_kids_recording_refusal(&rules, &parental, "Play School", m) == UI_KIDS_ABOVE_LIMIT &&
    ui_kids_recording_refusal(&rules, &parental, "Play School", blocked) == UI_KIDS_BLOCKED,
    "recordings", "the limit and a block still apply");
}

static void test_games_and_phone(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  ui_kids_choose_game(&rules, "racer", 1);
  expect(!ui_kids_game_refusal(&rules, "racer") && ui_kids_game_refusal(&rules, "snake") &&
    ui_kids_game_refusal(&rules, "/tmp/sda1/freetvbox/games/files/doom.gba"), "games",
    "only chosen games start");
  expect(!ui_kids_phone_refusal(&rules, UI_KIDS_BEDTIME, 0), "phone",
    "the first rule leaves playing on a phone alone");
  rules.phone = UI_KIDS_PHONE_CHOSEN;
  expect(ui_kids_phone_refusal(&rules, UI_KIDS_OPEN, 0) &&
    !ui_kids_phone_refusal(&rules, UI_KIDS_OPEN, 1) &&
    ui_kids_phone_refusal(&rules, UI_KIDS_BEDTIME, 1) &&
    ui_kids_phone_refusal(&rules, UI_KIDS_NO_CLOCK, 1) &&
    !ui_kids_phone_refusal(&rules, UI_KIDS_FULL_MENU, 0), "phone",
    "the other rule allows only chosen things, and nothing at bedtime");
}

static void test_leave_pin(void) {
  use_rules(UI_KIDS_AT_POWER_ON);
  const struct ui_pin_hours hours = {1, 360, 1230};
  expect(ui_kids_leave_needs_pin(&rules, &hours, 1300), "leave", "the PIN is always needed");
  rules.leave = UI_KIDS_LEAVE_IN_SET_HOURS;
  expect(!ui_kids_leave_needs_pin(&rules, &hours, 1300) &&
    ui_kids_leave_needs_pin(&rules, &hours, 1200) &&
    ui_kids_leave_needs_pin(&rules, &hours, UI_MINUTE_UNKNOWN), "leave",
    "the other rule follows the set hours, and needs the PIN with no clock");
}

static void test_keys_that_lead_out(void) {
  static const enum ui_key to_menu[] = {UI_KEY_GUIDE, UI_KEY_NETFLIX, UI_KEY_APPS, UI_KEY_EXTRA_1,
    UI_KEY_EXTRA_8};
  static const enum ui_key ignored[] = {UI_KEY_RECORD, UI_KEY_INFO, UI_KEY_BLUE, UI_KEY_MIC,
    UI_KEY_NONE};
  static const enum ui_kids_where places[] = {UI_KIDS_IN_MENU, UI_KIDS_IN_LIVE_TV,
    UI_KIDS_IN_RECORDING, UI_KIDS_IN_GAME};
  for (size_t p = 0; p < sizeof places / sizeof places[0]; p++) {
    for (size_t k = 0; k < sizeof to_menu / sizeof to_menu[0]; k++) {
      expect(press(UI_KIDS_OPEN, places[p], to_menu[k]) == UI_KIDS_KEY_TO_KIDS_MENU, "keys",
        "Guide, Netflix, Apps and extra buttons open the kids menu");
    }
    for (size_t k = 0; k < sizeof ignored / sizeof ignored[0]; k++) {
      expect(press(UI_KIDS_OPEN, places[p], ignored[k]) == UI_KIDS_KEY_IGNORED, "keys",
        "Record, Info, Help and the mic do nothing");
    }
  }
  for (enum ui_key key = UI_KEY_RED; key <= UI_KEY_YELLOW; key++) {
    expect(press(UI_KIDS_OPEN, UI_KIDS_IN_RECORDING, key) == UI_KIDS_KEY_IGNORED &&
      press(UI_KIDS_OPEN, UI_KIDS_IN_LIVE_TV, key) == UI_KIDS_KEY_IGNORED &&
      press(UI_KIDS_OPEN, UI_KIDS_IN_MENU, key) == UI_KIDS_KEY_IGNORED, "keys", "colour keys");
  }
  static const enum ui_key leaving[] = {UI_KEY_BACK, UI_KEY_EXIT, UI_KEY_STOP, UI_KEY_MENU};
  for (size_t k = 0; k < sizeof leaving / sizeof leaving[0]; k++) {
    expect(press(UI_KIDS_OPEN, UI_KIDS_IN_LIVE_TV, leaving[k]) == UI_KIDS_KEY_TO_KIDS_MENU,
      "keys", "leaving a picture goes to the kids menu");
    expect(press(UI_KIDS_OPEN, UI_KIDS_IN_MENU, leaving[k]) == UI_KIDS_KEY_IGNORED, "keys",
      "and does nothing in the kids menu");
  }
  expect(press(UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_DIGIT_2) == UI_KIDS_KEY_IGNORED &&
    press(UI_KIDS_OPEN, UI_KIDS_IN_LIVE_TV, UI_KEY_DIGIT_2) == UI_KIDS_KEY_ALLOWED &&
    press(UI_KIDS_OPEN, UI_KIDS_IN_RECORDING, UI_KEY_DIGIT_2) == UI_KIDS_KEY_IGNORED, "keys",
    "numbers count only on live TV");
  expect(press(UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_OK) == UI_KIDS_KEY_ALLOWED &&
    press(UI_KIDS_OPEN, UI_KIDS_IN_GAME, UI_KEY_EXIT) == UI_KIDS_KEY_ALLOWED, "keys", "useful keys");
}

static void test_keys_while_closed(void) {
  static const enum ui_kids_phase closed[] = {UI_KIDS_BEDTIME, UI_KIDS_NO_CLOCK};
  for (size_t p = 0; p < 2; p++) {
    for (int key = UI_KEY_NONE; key <= UI_KEY_EXTRA_8; key++) {
      expect(press(closed[p], UI_KIDS_IN_MENU, (enum ui_key)key) == UI_KIDS_KEY_IGNORED, "closed",
        "no single button does anything at bedtime or with no clock");
    }
  }
}

static void test_menu_presses(void) {
  struct ui_kids_presses presses = {0};
  const enum ui_kids_phase phases[] = {UI_KIDS_OPEN, UI_KIDS_BEDTIME, UI_KIDS_NO_CLOCK};
  for (size_t p = 0; p < 3; p++) {
    ui_kids_key_action(&presses, phases[p], UI_KIDS_IN_MENU, UI_KEY_MENU, 1000);
    ui_kids_key_action(&presses, phases[p], UI_KIDS_IN_MENU, UI_KEY_MENU, 2000);
    expect(ui_kids_key_action(&presses, phases[p], UI_KIDS_IN_MENU, UI_KEY_MENU, 5000) ==
      UI_KIDS_KEY_ASKS_PIN, "menu", "three presses, 3 seconds apart at most, ask for the PIN");
  }
  ui_kids_key_action(&presses, UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_MENU, 1000);
  ui_kids_key_action(&presses, UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_MENU, 2000);
  expect(ui_kids_key_action(&presses, UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_MENU, 5001) ==
    UI_KIDS_KEY_IGNORED, "menu", "slow presses start again");
  ui_kids_key_action(&presses, UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_MENU, 5100);
  ui_kids_key_action(&presses, UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_OK, 5200);
  expect(ui_kids_key_action(&presses, UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_MENU, 5300) ==
    UI_KIDS_KEY_IGNORED, "menu", "another button between them starts again");
}

#define ROW(...) (const enum ui_key[]){__VA_ARGS__}, \
  (int)(sizeof((const enum ui_key[]){__VA_ARGS__}) / sizeof(enum ui_key))
#define MENU UI_KEY_MENU
#define TEXT UI_KEY_TEXT
#define INFO UI_KEY_INFO
#define ARROW_KEYS UI_KEY_UP, UI_KEY_UP, UI_KEY_DOWN, UI_KEY_DOWN, UI_KEY_LEFT, UI_KEY_RIGHT, \
  UI_KEY_LEFT, UI_KEY_RIGHT

static void test_buttons_to_leave(void) {
  static const enum ui_kids_sequence all[] = {UI_KIDS_MENU_THREE_TIMES, UI_KIDS_MENU_TEXT,
    UI_KIDS_MENU_TEXT_INFO, UI_KIDS_ARROWS};
  for (int i = 0; i < 4; i++) {
    expect(pins_after(all[i], ROW(ARROW_KEYS), 500) == 1, "buttons", "the arrows always work");
    expect(pins_after(all[i], ROW(MENU, MENU, MENU), 500) == (i == 0), "buttons",
      "Menu 3 times works only when it is chosen");
    expect(pins_after(all[i], ROW(MENU, TEXT, MENU, TEXT), 500) == (i == 1), "buttons",
      "Menu, Text, Menu, Text works only when it is chosen");
    expect(pins_after(all[i], ROW(MENU, TEXT, INFO, MENU, TEXT, INFO), 500) == (i == 2), "buttons",
      "the longest row works only when it is chosen");
  }
  const enum ui_kids_sequence two = UI_KIDS_MENU_TEXT;
  expect(pins_after(two, ROW(MENU, TEXT, MENU, TEXT), 3000) == 1 &&
    !pins_after(two, ROW(MENU, TEXT, MENU, TEXT), 3001), "buttons", "3 seconds between presses");
  expect(!pins_after(two, ROW(MENU, TEXT, UI_KEY_OK, MENU, TEXT), 500), "buttons",
    "a wrong button starts again");
  expect(pins_after(two, ROW(MENU, MENU, TEXT, MENU, TEXT), 500) == 1, "buttons",
    "a wrong button that is the first of the row counts as the first");
  struct ui_kids_presses held = {.wanted = UI_KIDS_MENU_THREE_TIMES};
  for (int i = 0; i < 40; i++) {
    held.repeated = i > 0;
    expect(ui_kids_key_action(&held, UI_KIDS_OPEN, UI_KIDS_IN_MENU, MENU, 1000 + i * 110) !=
      UI_KIDS_KEY_ASKS_PIN, "buttons", "a held button counts once");
  }
  struct ui_kids_presses away = {.wanted = two};
  ui_kids_key_action(&away, UI_KIDS_OPEN, UI_KIDS_IN_RECORDING, MENU, 1000);
  ui_kids_key_action(&away, UI_KIDS_OPEN, UI_KIDS_IN_MENU, TEXT, 1500);
  ui_kids_key_action(&away, UI_KIDS_OPEN, UI_KIDS_IN_MENU, MENU, 2000);
  expect(ui_kids_key_action(&away, UI_KIDS_OPEN, UI_KIDS_IN_MENU, TEXT, 2500) ==
    UI_KIDS_KEY_ASKS_PIN, "buttons", "the first Menu also counts during a programme");
  expect(ui_kids_key_action(&away, UI_KIDS_OPEN, UI_KIDS_IN_MENU, UI_KEY_UP, 3000) ==
    UI_KIDS_KEY_ALLOWED, "buttons", "an arrow of the row still moves the focus");
}

static int pins_after(enum ui_kids_sequence wanted, const enum ui_key *keys, int count,
  int64_t apart) {
  static const enum ui_kids_phase phases[] = {UI_KIDS_OPEN, UI_KIDS_BEDTIME, UI_KIDS_NO_CLOCK};
  int pins[3] = {0};
  for (int p = 0; p < 3; p++) {
    struct ui_kids_presses presses = {.wanted = wanted};
    for (int i = 0; i < count; i++) {
      pins[p] += ui_kids_key_action(&presses, phases[p], UI_KIDS_IN_MENU, keys[i],
        10000 + i * apart) == UI_KIDS_KEY_ASKS_PIN;
    }
  }
  return pins[0] == pins[1] && pins[1] == pins[2] ? pins[0] : -1;
}

static void test_random_keys_open_few_pins(void) {
  struct ui_kids_presses presses = {.wanted = UI_KIDS_MENU_TEXT};
  uint32_t seed = 20261223;
  int pins = 0;
  for (int i = 0; i < 12000; i++) {
    seed = seed * 1664525 + 1013904223;
    const enum ui_key key = (enum ui_key)((seed >> 12) % UI_KEY_COUNT);
    pins += ui_kids_key_action(&presses, UI_KIDS_OPEN, UI_KIDS_IN_MENU, key, i * 500) ==
      UI_KIDS_KEY_ASKS_PIN;
  }
  expect(pins <= 1, "buttons", "12,000 random keys open the PIN page once at most");
}

static void test_leaving_open_menu(void) {
  static const enum ui_key keys[] = {UI_KEY_BACK, UI_KEY_EXIT, UI_KEY_MENU};
  for (int i = 0; i < 3; i++) {
    struct ui_kids_exit leaving = {0};
    expect(ui_kids_open_key_action(&leaving, UI_KIDS_IN_LIVE_TV, keys[i], 5000) ==
      UI_KIDS_KEY_TO_KIDS_MENU, "leaving", "the first press goes to the kids screen");
    ui_kids_exit_note(&leaving, UI_KIDS_IN_MENU, 5010);
    for (uint32_t at = 5500; at < 9000; at += 110) {
      expect(ui_kids_open_key_action(&leaving, UI_KIDS_IN_MENU, keys[i], at) ==
        UI_KIDS_KEY_IGNORED, "leaving", "a held button does not leave");
    }
    expect(ui_kids_open_key_action(&leaving, UI_KIDS_IN_MENU, keys[i], 9400) ==
      UI_KIDS_KEY_LEAVES, "leaving", "a new press leaves");
  }
  struct ui_kids_exit leaving = {0};
  ui_kids_exit_note(&leaving, UI_KIDS_IN_GAME, 100);
  ui_kids_exit_note(&leaving, UI_KIDS_IN_MENU, 200);
  expect(ui_kids_open_key_action(&leaving, UI_KIDS_IN_MENU, UI_KEY_BACK, 1199) ==
    UI_KIDS_KEY_IGNORED, "leaving", "Back does nothing for 1 second after a game");
  expect(ui_kids_open_key_action(&leaving, UI_KIDS_IN_MENU, UI_KEY_BACK, 1500) ==
    UI_KIDS_KEY_LEAVES, "leaving", "and leaves after it");
  static const enum ui_key stays[] = {UI_KEY_GUIDE, UI_KEY_NETFLIX, UI_KEY_APPS, UI_KEY_EXTRA_1,
    UI_KEY_STOP, UI_KEY_INFO, UI_KEY_RECORD, UI_KEY_MIC, UI_KEY_BLUE, UI_KEY_TEXT};
  for (size_t i = 0; i < sizeof stays / sizeof stays[0]; i++) {
    const enum ui_kids_key action = ui_kids_open_key_action(&leaving, UI_KIDS_IN_MENU, stays[i],
      20000 + (uint32_t)i * 1000);
    expect(action == UI_KIDS_KEY_IGNORED || action == UI_KIDS_KEY_TO_KIDS_MENU, "leaving",
      "no other button leaves");
  }
}

static void test_keys_at_pin(void) {
  expect(press(UI_KIDS_BEDTIME, UI_KIDS_AT_PIN, UI_KEY_DIGIT_4) == UI_KIDS_KEY_ALLOWED &&
    press(UI_KIDS_NO_CLOCK, UI_KIDS_AT_PIN, UI_KEY_OK) == UI_KIDS_KEY_ALLOWED &&
    press(UI_KIDS_BEDTIME, UI_KIDS_AT_PIN, UI_KEY_BACK) == UI_KIDS_KEY_ALLOWED, "pin",
    "the PIN can be typed at bedtime");
  expect(press(UI_KIDS_OPEN, UI_KIDS_AT_PIN, UI_KEY_EXIT) == UI_KIDS_KEY_TO_KIDS_MENU &&
    press(UI_KIDS_OPEN, UI_KIDS_AT_PIN, UI_KEY_MENU) == UI_KIDS_KEY_TO_KIDS_MENU &&
    press(UI_KIDS_OPEN, UI_KIDS_AT_PIN, UI_KEY_GUIDE) == UI_KIDS_KEY_IGNORED, "pin",
    "no button on the PIN screen leads to live TV or the Guide");
}

static void test_keys_at_sheet(void) {
  static const enum ui_kids_phase phases[] = {UI_KIDS_OPEN, UI_KIDS_BEDTIME, UI_KIDS_NO_CLOCK};
  static const enum ui_key works[] = {UI_KEY_UP, UI_KEY_DOWN, UI_KEY_LEFT, UI_KEY_RIGHT,
    UI_KEY_OK, UI_KEY_BACK, UI_KEY_TEXT};
  static const enum ui_key closes[] = {UI_KEY_MENU, UI_KEY_EXIT, UI_KEY_STOP, UI_KEY_GUIDE,
    UI_KEY_NETFLIX, UI_KEY_APPS, UI_KEY_EXTRA_1, UI_KEY_EXTRA_8};
  for (size_t p = 0; p < 3; p++) {
    int allowed = 0;
    int closed = 0;
    for (int key = UI_KEY_NONE; key <= UI_KEY_EXTRA_8; key++) {
      const enum ui_kids_key action = press(phases[p], UI_KIDS_AT_SHEET, (enum ui_key)key);
      allowed += action == UI_KIDS_KEY_ALLOWED;
      closed += action == UI_KIDS_KEY_TO_KIDS_MENU;
    }
    for (size_t k = 0; k < sizeof works / sizeof works[0]; k++) {
      expect(press(phases[p], UI_KIDS_AT_SHEET, works[k]) == UI_KIDS_KEY_ALLOWED, "sheet",
        "arrows, OK, Back and Text work on a sheet");
    }
    for (size_t k = 0; k < sizeof closes / sizeof closes[0]; k++) {
      expect(press(phases[p], UI_KIDS_AT_SHEET, closes[k]) == UI_KIDS_KEY_TO_KIDS_MENU, "sheet",
        "Menu, Exit, Stop and Guide close a sheet to the kids menu");
    }
    expect(allowed == (int)(sizeof works / sizeof works[0]), "sheet", "no other button works");
    expect(closed == 5 + UI_KEY_EXTRA_8 - UI_KEY_EXTRA_1 + 2, "sheet",
      "and no other button closes it");
  }
}

static void test_next_episode(void) {
  struct ui_recording episodes[5];
  memset(episodes, 0, sizeof episodes);
  for (int i = 0; i < 5; i++) {
    snprintf(episodes[i].title, sizeof episodes[i].title, "%s", i == 4 ? "Bluey" : "Peppa Pig");
    episodes[i].duration_seconds = 600;
    episodes[i].start_time = 5000 - i * 100;
  }
  expect(ui_kids_pick_episode(episodes, 5, "peppa pig", below_m) == 3, "episode",
    "the oldest unwatched episode plays first");
  episodes[3].watched = 1;
  episodes[3].played_at = 50;
  expect(ui_kids_pick_episode(episodes, 5, "Peppa Pig", below_m) == 2, "episode", "then the next");
  episodes[1].position_seconds = 90;
  episodes[1].played_at = 70;
  expect(ui_kids_pick_episode(episodes, 5, "Peppa Pig", below_m) == 1, "episode",
    "a started episode carries on first");
  episodes[1].rating = UI_RATING_M;
  expect(ui_kids_pick_episode(episodes, 5, "Peppa Pig", below_m) == 2, "episode",
    "an episode above the limit is passed over");
  episodes[2].recording_now = 1;
  episodes[0].watched = 1;
  episodes[0].played_at = 60;
  expect(ui_kids_pick_episode(episodes, 5, "Peppa Pig", below_m) == 3, "episode",
    "when all are watched, the one watched longest ago plays");
  episodes[0].watched = 0;
  episodes[2].recording_now = 0;
  episodes[0].season = episodes[2].season = 1;
  episodes[0].episode = 1;
  episodes[2].episode = 2;
  expect(ui_kids_pick_episode(episodes, 5, "Peppa Pig", below_m) == 0, "episode",
    "episode numbers come before the recording date");
  expect(ui_kids_pick_episode(episodes, 5, "The Block", below_m) == -1, "episode",
    "a series with no episode has nothing to play");
}

static int below_m(const struct ui_recording *recording) {
  return recording->rating < UI_RATING_M;
}

static void use_rules(enum ui_kids_opens opens) {
  ui_kids_start_choices(&rules, NULL, 0, NULL);
  rules.opens = opens;
  rules.locked = 1;
  rules.bedtime.on = 1;
  rules.game_count = 0;
  ui_kids_choose_channel(&rules, KIDS_CHANNEL, 1);
}

static struct ui_kids_session session_open(void) {
  struct ui_kids_session session;
  ui_kids_session_open(&session);
  return session;
}

static int64_t at(int month, int day, int hour, int minute, int second) {
  struct tm local = {.tm_year = 126, .tm_mon = month - 1, .tm_mday = day, .tm_hour = hour,
    .tm_min = minute, .tm_sec = second, .tm_isdst = -1};
  return (int64_t)mktime(&local);
}

static struct ui_kids_state step(struct ui_kids_session *session, int64_t clock) {
  const struct ui_kids_moment moment = moment_at(clock);
  return ui_kids_step(session, &rules, 1, &moment);
}

static struct ui_kids_moment moment_at(int64_t clock) {
  return (struct ui_kids_moment){.clock = clock, .clock_known = 1, .monotonic = clock};
}

static enum ui_kids_key press(enum ui_kids_phase phase, enum ui_kids_where where,
  enum ui_key key) {
  struct ui_kids_presses presses = {0};
  return ui_kids_key_action(&presses, phase, where, key, 1000);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
