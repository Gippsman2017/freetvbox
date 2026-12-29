#include <stdio.h>
#include <string.h>
#include "tv_ask_plan.h"
#include "tv_follow.h"
#include "tv_power_report.h"
#include "wrap_points.h"

#define SECOND_MS INT64_C(1000)
#define MINUTE_MS (60 * SECOND_MS)
#define HOUR_MS (60 * MINUTE_MS)
#define START_MS (10 * MINUTE_MS)
#define BOX_LOGICAL 0x8
#define OLD_POWER_EVERY_MS MINUTE_MS
#define OLD_NAMES_EVERY_MS (5 * MINUTE_MS)
#define ANSWER_MS 200
#define NOT_YET INT64_C(-1)

enum rule {
  RULE_OLD,
  RULE_NEW,
};

struct room {
  enum rule rule;
  struct tv_ask_plan plan;
  struct tv_power_report report;
  struct tv_follow follow;
  int64_t now_ms;
  int64_t old_names_ms;
  int64_t followed_ms;
  int64_t seen_on_ms;
  int tv_on;
  int tv_acknowledges;
  int tv_answers;
  int tv_names;
  int connected;
  int awake;
  int follows;
  int power_questions;
  int name_questions;
  int sends;
};

static int failures;
static const uint8_t ours[2] = {0x30, 0x00};

static void test_night(void);
static void test_awake_beside_tv_off(void);
static void test_tv_goes_off(void);
static void test_tv_goes_off_after_box_wake(void);
static void test_tv_loses_connection_when_off(void);
static void test_silent_tv_wakes(void);
static void test_tv_never_answers(void);
static void test_tv_never_acknowledges(void);
static void test_reconnect(void);
static void test_no_display(void);
static void test_hotplug_without_a_seen_gap(void);
static void test_box_standby_tv_on(void);
static void test_standby_while_check_waits(void);
static void test_follow_setting_off(void);
static void test_key_burst(void);
static void test_tv_message_in_standby(void);
static void test_names_after_tv_wakes(void);
static void test_night_across_wraps(void);
static struct room room_of(enum rule rule, int tv_on, int awake, int64_t start_ms);
static struct room settled_room(enum rule rule, int tv_on, int awake);
static void run(struct room *room, int64_t duration_ms);
static void tick(struct room *room);
static void ask_power(struct room *room);
static void ask_names(struct room *room);
static void hear_power(struct room *room, uint8_t power);
static void clear_counts(struct room *room);
static void wake_box(struct room *room);
static void rest_box(struct room *room);
static void press_key(struct room *room);
static void connect(struct room *room, int connected);
static int messages(const struct room *room);
static void show(const char *what, int before, int after);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_night();
  test_awake_beside_tv_off();
  test_tv_goes_off();
  test_tv_goes_off_after_box_wake();
  test_tv_loses_connection_when_off();
  test_silent_tv_wakes();
  test_tv_never_answers();
  test_tv_never_acknowledges();
  test_reconnect();
  test_no_display();
  test_hotplug_without_a_seen_gap();
  test_box_standby_tv_on();
  test_standby_while_check_waits();
  test_follow_setting_off();
  test_key_burst();
  test_tv_message_in_standby();
  test_names_after_tv_wakes();
  test_night_across_wraps();
  if (failures) {
    printf("tv_ask_plan_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("tv_ask_plan_test: all passed\n");
  return 0;
}

static void test_night(void) {
  const char *test = "night";
  int total[2];
  for (int rule = RULE_OLD; rule <= RULE_NEW; rule++) {
    struct room room = settled_room(rule, 1, 1);
    clear_counts(&room);
    room.tv_on = 0;
    rest_box(&room);
    run(&room, 8 * HOUR_MS);
    total[rule] = messages(&room);
  }
  show("box in standby, TV off, 8 hours", total[RULE_OLD], total[RULE_NEW]);
  expect(total[RULE_OLD] >= 670, test, "the old rule sent hundreds of messages");
  expect(total[RULE_NEW] == 1, test, "one question a minute after the TV went off");
}

static void test_awake_beside_tv_off(void) {
  const char *test = "awake beside a TV that is off";
  int first[2];
  int later[2];
  for (int rule = RULE_OLD; rule <= RULE_NEW; rule++) {
    struct room room = room_of(rule, 0, 1, START_MS);
    run(&room, HOUR_MS);
    first[rule] = messages(&room);
    clear_counts(&room);
    run(&room, HOUR_MS);
    later[rule] = messages(&room);
  }
  show("box awake, TV off, first hour", first[RULE_OLD], first[RULE_NEW]);
  show("box awake, TV off, each later hour", later[RULE_OLD], later[RULE_NEW]);
  expect(first[RULE_NEW] <= 10, test, "at most ten messages in the first hour");
  expect(later[RULE_NEW] == 4, test, "four questions an hour later");
}

static void test_tv_goes_off(void) {
  const char *test = "TV goes off while the box is awake";
  int64_t worst_ms[2] = {0, 0};
  int hourly[2];
  for (int rule = RULE_OLD; rule <= RULE_NEW; rule++) {
    for (int offset = 0; offset < 60; offset++) {
      struct room room = settled_room(rule, 1, 1);
      clear_counts(&room);
      run(&room, HOUR_MS);
      hourly[rule] = messages(&room);
      run(&room, offset * SECOND_MS);
      const int64_t off_ms = room.now_ms;
      room.tv_on = 0;
      run(&room, 30 * MINUTE_MS);
      expect(room.followed_ms != NOT_YET, test, "the box follows a TV that says nothing");
      const int64_t waited_ms = room.followed_ms - off_ms;
      if (waited_ms > worst_ms[rule]) worst_ms[rule] = waited_ms;
    }
  }
  show("box awake, TV on, one hour", hourly[RULE_OLD], hourly[RULE_NEW]);
  show("longest follow of a silent TV, seconds", (int)(worst_ms[RULE_OLD] / SECOND_MS),
    (int)(worst_ms[RULE_NEW] / SECOND_MS));
  expect(worst_ms[RULE_NEW] <= worst_ms[RULE_OLD], test, "no later than before");
}

static void test_tv_goes_off_after_box_wake(void) {
  const char *test = "TV goes off inside the two minutes after the box wakes";
  int64_t worst_ms[2] = {0, 0};
  for (int rule = RULE_OLD; rule <= RULE_NEW; rule++) {
    for (int offset = 0; offset < 120; offset++) {
      struct room room = settled_room(rule, 1, 0);
      wake_box(&room);
      const int64_t woken_ms = room.now_ms;
      run(&room, 2 * SECOND_MS + offset * SECOND_MS);
      room.tv_on = 0;
      run(&room, 30 * MINUTE_MS);
      expect(room.followed_ms != NOT_YET, test, "the box still follows after the guard");
      const int64_t waited_ms = room.followed_ms - woken_ms;
      if (waited_ms > worst_ms[rule]) worst_ms[rule] = waited_ms;
    }
  }
  show("longest follow after a wake, seconds", (int)(worst_ms[RULE_OLD] / SECOND_MS),
    (int)(worst_ms[RULE_NEW] / SECOND_MS));
  expect(worst_ms[RULE_NEW] <= worst_ms[RULE_OLD], test, "no later than before");
}

static void test_tv_loses_connection_when_off(void) {
  const char *test = "TV that drops the HDMI connection as it goes off";
  struct room room = settled_room(RULE_NEW, 1, 1);
  run(&room, 5 * MINUTE_MS + 20 * SECOND_MS);
  clear_counts(&room);
  const int64_t off_ms = room.now_ms;
  room.tv_on = 0;
  connect(&room, 0);
  run(&room, HOUR_MS);
  expect(room.followed_ms != NOT_YET && room.followed_ms - off_ms <= 2 * SECOND_MS, test,
    "the lost connection asks at once and the box follows");
  expect(messages(&room) <= TV_ASK_LOST_QUESTIONS, test, "then no messages");
  clear_counts(&room);
  room.tv_on = 1;
  connect(&room, 1);
  run(&room, 5 * SECOND_MS);
  expect(room.seen_on_ms != NOT_YET, test, "asked again when the connection is back");
}

static void test_silent_tv_wakes(void) {
  const char *test = "silent TV wakes beside an awake box";
  struct room room = room_of(RULE_NEW, 0, 1, START_MS);
  room.follows = 0;
  run(&room, HOUR_MS);
  room.tv_on = 1;
  const int64_t on_ms = room.now_ms;
  room.seen_on_ms = NOT_YET;
  struct room without_key = room;
  run(&without_key, HOUR_MS);
  expect(without_key.seen_on_ms - on_ms <= TV_ASK_SLOW_MS + SECOND_MS, test,
    "seen within the slow interval without a key");
  press_key(&room);
  run(&room, 3 * SECOND_MS);
  expect(room.seen_on_ms != NOT_YET, test, "seen at once after a key");
}

static void test_tv_never_answers(void) {
  const char *test = "TV that never answers";
  int first[2];
  int later[2];
  for (int rule = RULE_OLD; rule <= RULE_NEW; rule++) {
    struct room room = room_of(rule, 1, 1, START_MS);
    room.tv_answers = 0;
    room.tv_names = 0;
    run(&room, HOUR_MS);
    first[rule] = room.sends;
    clear_counts(&room);
    run(&room, HOUR_MS);
    later[rule] = room.sends;
    rest_box(&room);
    run(&room, 5 * MINUTE_MS);
    clear_counts(&room);
    run(&room, 8 * HOUR_MS);
    if (rule == RULE_NEW) expect(!room.sends, test, "nothing while the box is in standby");
  }
  show("TV never answers, box awake, first hour", first[RULE_OLD], first[RULE_NEW]);
  show("TV never answers, box awake, later hour", later[RULE_OLD], later[RULE_NEW]);
  expect(first[RULE_NEW] <= 16 && later[RULE_NEW] == 4, test, "slows down");
}

static void test_tv_never_acknowledges(void) {
  const char *test = "display without HDMI-CEC";
  int later[2];
  for (int rule = RULE_OLD; rule <= RULE_NEW; rule++) {
    struct room room = room_of(rule, 1, 1, START_MS);
    room.tv_acknowledges = 0;
    run(&room, HOUR_MS);
    if (rule == RULE_NEW) expect(!room.name_questions, test, "no name questions");
    clear_counts(&room);
    run(&room, HOUR_MS);
    later[rule] = room.sends;
  }
  show("no HDMI-CEC in the display, tries an hour", later[RULE_OLD], later[RULE_NEW]);
  expect(later[RULE_NEW] == 4, test, "one try for each slow question");
}

static void test_reconnect(void) {
  const char *test = "reconnect";
  struct room room = settled_room(RULE_NEW, 1, 1);
  clear_counts(&room);
  run(&room, HOUR_MS);
  expect(!room.name_questions, test, "no name questions while connected");
  connect(&room, 0);
  run(&room, 10 * MINUTE_MS);
  clear_counts(&room);
  connect(&room, 1);
  run(&room, 5 * SECOND_MS);
  expect(room.power_questions == 1 && room.name_questions == 2, test,
    "the power state and both names once");
  run(&room, 30 * MINUTE_MS);
  expect(room.name_questions == 2, test, "answered names are not asked again");
}

static void test_no_display(void) {
  const char *test = "no display";
  struct room room = room_of(RULE_NEW, 0, 1, START_MS);
  connect(&room, 0);
  run(&room, HOUR_MS);
  press_key(&room);
  wake_box(&room);
  run(&room, HOUR_MS);
  rest_box(&room);
  run(&room, HOUR_MS);
  expect(!room.sends, test, "no messages at all");
}

static void test_hotplug_without_a_seen_gap(void) {
  const char *test = "short HDMI pulse";
  struct room room = settled_room(RULE_NEW, 0, 0);
  run(&room, HOUR_MS);
  clear_counts(&room);
  room.tv_on = 1;
  tv_ask_note_hotplug(&room.plan, 1, room.now_ms);
  run(&room, 5 * SECOND_MS);
  expect(room.power_questions == 1 && room.seen_on_ms != NOT_YET, test, "asked at once");
  expect(room.name_questions == 2, test, "names asked for the new connection");
}

static void test_box_standby_tv_on(void) {
  const char *test = "box in standby, TV on";
  int hourly[2];
  for (int rule = RULE_OLD; rule <= RULE_NEW; rule++) {
    struct room room = settled_room(rule, 1, 0);
    clear_counts(&room);
    run(&room, HOUR_MS);
    hourly[rule] = messages(&room);
    room.tv_on = 0;
    run(&room, 10 * MINUTE_MS);
    expect(room.follow.power == CEC_TV_POWER_STANDBY, test, "the off state is still noticed");
    clear_counts(&room);
    run(&room, 8 * HOUR_MS);
    if (rule == RULE_NEW) expect(!room.sends, test, "and the questions end");
  }
  show("box in standby, TV on, one hour", hourly[RULE_OLD], hourly[RULE_NEW]);
  expect(hourly[RULE_NEW] == 12, test, "every five minutes");
}

static void test_standby_while_check_waits(void) {
  const char *test = "standby while a check waits";
  struct room room = settled_room(RULE_NEW, 1, 1);
  clear_counts(&room);
  tv_ask_note_tv_sign(&room.plan, room.now_ms);
  rest_box(&room);
  run(&room, 5 * SECOND_MS);
  expect(room.power_questions == 1 && room.follow.power == CEC_TV_POWER_ON, test,
    "the TV still says on as it turns off");
  room.tv_on = 0;
  run(&room, 70 * SECOND_MS);
  expect(room.follow.power == CEC_TV_POWER_STANDBY, test, "asked again after a minute");
}

static void test_follow_setting_off(void) {
  const char *test = "Standby with the TV is off";
  struct room room = settled_room(RULE_NEW, 1, 1);
  room.follows = 0;
  clear_counts(&room);
  run(&room, HOUR_MS);
  expect(messages(&room) == 12, test, "every five minutes while the TV is on");
}

static void test_key_burst(void) {
  const char *test = "keys beside a TV that is off";
  int total[2];
  for (int rule = RULE_OLD; rule <= RULE_NEW; rule++) {
    struct room room = settled_room(rule, 0, 1);
    clear_counts(&room);
    press_key(&room);
    run(&room, 2 * SECOND_MS);
    expect(room.power_questions == 1, test, "the first key asks at once");
    for (int i = 0; i < 58; i++) {
      press_key(&room);
      run(&room, SECOND_MS);
    }
    total[rule] = messages(&room);
  }
  show("one minute of keys, TV off", total[RULE_OLD], total[RULE_NEW]);
  expect(total[RULE_NEW] <= 7, test, "then at most one question in ten seconds");
}

static void test_tv_message_in_standby(void) {
  const char *test = "TV message while the box is in standby";
  struct room room = settled_room(RULE_NEW, 0, 0);
  run(&room, HOUR_MS);
  clear_counts(&room);
  const enum ui_cec_reply reply = tv_power_report_reply(&room.report, room.now_ms);
  tv_ask_note_tv_message(&room.plan, reply, room.now_ms);
  run(&room, 2 * SECOND_MS);
  expect(room.power_questions == 1, test, "asked at once");
  tv_ask_note_tv_message(&room.plan, reply, room.now_ms);
  room.tv_on = 1;
  run(&room, 70 * SECOND_MS);
  expect(room.power_questions == 2 && room.seen_on_ms != NOT_YET, test,
    "and once more for a TV that was still starting");
}

static void test_names_after_tv_wakes(void) {
  const char *test = "names of a TV that does not tell them in standby";
  struct room room = room_of(RULE_NEW, 0, 1, START_MS);
  room.tv_names = 0;
  room.follows = 0;
  run(&room, HOUR_MS);
  expect(room.name_questions == 2 * TV_ASK_NAME_ROUNDS, test, "three rounds, then none");
  clear_counts(&room);
  room.tv_names = 1;
  room.tv_on = 1;
  press_key(&room);
  run(&room, 5 * SECOND_MS);
  expect(room.name_questions == 2, test, "asked again when the TV is on");
}

static void test_night_across_wraps(void) {
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    struct room room = room_of(RULE_NEW, 0, 1, wrap_points[i].ms - 30 * MINUTE_MS);
    run(&room, 5 * MINUTE_MS);
    clear_counts(&room);
    run(&room, HOUR_MS);
    expect(messages(&room) == 4, wrap_points[i].name, "the slow rate holds across the wrap");
  }
}

static struct room room_of(enum rule rule, int tv_on, int awake, int64_t start_ms) {
  struct room room = {.rule = rule, .tv_on = tv_on, .tv_acknowledges = 1, .tv_answers = 1,
    .tv_names = 1, .connected = 1, .awake = awake, .follows = 1, .now_ms = start_ms,
    .followed_ms = NOT_YET, .seen_on_ms = NOT_YET};
  room.plan.awake = awake;
  if (!awake) tv_follow_enter_standby(&room.follow, STANDBY_CAUSE_BOX, room.now_ms);
  return room;
}

static struct room settled_room(enum rule rule, int tv_on, int awake) {
  struct room room = room_of(rule, tv_on, awake, START_MS);
  run(&room, 20 * MINUTE_MS);
  return room;
}

static void run(struct room *room, int64_t duration_ms) {
  const int64_t end_ms = room->now_ms + duration_ms;
  while (room->now_ms < end_ms) {
    tick(room);
    room->now_ms += SECOND_MS;
  }
}

static void tick(struct room *room) {
  if (room->rule == RULE_OLD) {
    const int64_t asked_ms = room->report.asked_ms;
    const int due = !asked_ms || room->now_ms - asked_ms >= OLD_POWER_EVERY_MS;
    if (due || room->plan.wanted) ask_power(room);
    const int64_t names_ms = room->old_names_ms;
    if (!names_ms || room->now_ms - names_ms >= OLD_NAMES_EVERY_MS) ask_names(room);
    return;
  }
  tv_ask_note_connection(&room->plan, room->connected, room->now_ms);
  const enum ui_cec_reply reply = tv_power_report_reply(&room->report, room->now_ms);
  if (tv_ask_power_due(&room->plan, reply, room->follows, room->now_ms)) ask_power(room);
  if (tv_ask_names_due(&room->plan, room->now_ms)) ask_names(room);
}

static void ask_power(struct room *room) {
  const int attempts = room->rule == RULE_OLD
    ? TV_ASK_SEND_ATTEMPTS
    : tv_ask_power_attempts(&room->plan);
  room->plan.wanted = room->rule == RULE_OLD ? 0 : room->plan.wanted;
  tv_power_report_ask(&room->report, room->now_ms);
  if (room->rule == RULE_NEW) tv_ask_note_power_asked(&room->plan, room->now_ms);
  room->power_questions++;
  room->sends += room->tv_acknowledges ? 1 : attempts;
  if (room->rule == RULE_NEW) tv_ask_note_power_sent(&room->plan, room->tv_acknowledges);
  if (room->tv_acknowledges && room->tv_answers) hear_power(room, room->tv_on ? 0x00 : 0x01);
}

static void ask_names(struct room *room) {
  const int asked = room->rule == RULE_OLD || tv_ask_names_due(&room->plan, room->now_ms) ==
    (TV_NAME_OSD | TV_NAME_VENDOR) ? 2 : 1;
  room->old_names_ms = room->now_ms;
  tv_ask_note_names_asked(&room->plan, room->now_ms);
  room->name_questions += asked;
  room->sends += asked * (room->tv_acknowledges ? 1 : TV_ASK_SEND_ATTEMPTS);
  if (!room->tv_names || !room->tv_acknowledges) return;
  tv_ask_note_name_answered(&room->plan, TV_NAME_OSD);
  tv_ask_note_name_answered(&room->plan, TV_NAME_VENDOR);
}

static void hear_power(struct room *room, uint8_t power) {
  const int64_t heard_ms = room->now_ms + ANSWER_MS;
  tv_power_report_hear(&room->report, power, heard_ms);
  const enum cec_tv_power before = room->follow.power;
  const struct cec_frame frame = {0, BOX_LOGICAL, CEC_REPORT_POWER_STATUS, {power}, 1};
  const enum tv_follow_action action = tv_follow_frame(&room->follow, &frame, ours,
    room->follows, heard_ms);
  if (tv_power_report_reply(&room->report, heard_ms) == UI_CEC_TV_ON) {
    tv_ask_note_tv_on(&room->plan);
    if (room->seen_on_ms == NOT_YET) room->seen_on_ms = heard_ms;
  }
  const int turned_on = room->follow.power == CEC_TV_POWER_ON && before != CEC_TV_POWER_ON;
  if (turned_on) tv_ask_names_again(&room->plan);
  if (action != TV_FOLLOW_GO_TO_STANDBY) return;
  room->followed_ms = heard_ms;
  room->awake = 0;
  tv_follow_enter_standby(&room->follow, STANDBY_CAUSE_TV_OFF, room->now_ms);
  tv_ask_note_standby(&room->plan, heard_ms);
}

static void clear_counts(struct room *room) {
  room->power_questions = 0;
  room->name_questions = 0;
  room->sends = 0;
  room->seen_on_ms = NOT_YET;
}

static void wake_box(struct room *room) {
  room->awake = 1;
  tv_follow_wake(&room->follow, room->now_ms);
  const int doubted = tv_power_report_doubt_standby(&room->report, room->now_ms);
  if (room->rule == RULE_NEW) tv_ask_note_awake(&room->plan, room->now_ms);
  else if (doubted) room->plan.wanted = 1;
}

static void rest_box(struct room *room) {
  room->awake = 0;
  tv_follow_enter_standby(&room->follow, STANDBY_CAUSE_BOX, room->now_ms);
  if (room->rule == RULE_NEW) tv_ask_note_standby(&room->plan, room->now_ms);
}

static void press_key(struct room *room) {
  const int doubted = tv_power_report_doubt_standby(&room->report, room->now_ms);
  const enum ui_cec_reply reply = tv_power_report_reply(&room->report, room->now_ms);
  if (room->rule == RULE_NEW) tv_ask_note_key(&room->plan, doubted, reply, room->now_ms);
  else if (doubted) room->plan.wanted = 1;
}

static void connect(struct room *room, int connected) {
  room->connected = connected;
}

static int messages(const struct room *room) {
  return room->power_questions + room->name_questions;
}

static void show(const char *what, int before, int after) {
  printf("tv_ask_plan_test: %-44s before %4d, after %4d\n", what, before, after);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}
