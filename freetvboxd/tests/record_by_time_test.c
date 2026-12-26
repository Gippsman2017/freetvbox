#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "record_by_time.h"

#define SYDNEY "AEST-10AEDT,M10.1.0,M4.1.0/3"
#define BRISBANE "AEST-10"
#define LORD_HOWE "<+1030>-10:30<+11>-11,M10.1.0,M4.1.0"
#define CHANNEL "0123456789abcdef0123456789abcdef"
#define HOUR 3600

static int failures;

static void test_request_is_read(void);
static void test_bad_requests_are_refused(void);
static void test_same_evening(void);
static void test_end_before_start_is_the_next_day(void);
static void test_month_and_year_ends(void);
static void test_equal_times_and_long_spans_are_refused(void);
static void test_started_already_records_from_now(void);
static void test_passed_time(void);
static void test_yesterday_can_still_run(void);
static void test_clock_not_set(void);
static void test_box_zone_decides(void);
static void test_clocks_go_forward(void);
static void test_clocks_go_back(void);
static void test_half_hour_clock_change(void);
static void test_day_limit(void);
static void test_names(void);
static void test_default_name(void);
static void test_entry_fields(void);
static void test_same_recording_is_listed_once(void);
static void test_refusals(void);
static void test_uuid_lists(void);
static int refused_with(struct record_by_time_facts facts, int status, const char *words);
static struct record_by_time_plan plan_of(const char *day, const char *start, const char *end,
  int64_t now);
static int64_t local(int year, int month, int day, int hour, int minute, int summer_time);
static void use_zone(const char *zone);
static const char *read_problem(const char *json);
static void expect_name(const char *typed, const char *wanted, const char *what);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  use_zone(SYDNEY);
  test_request_is_read();
  test_bad_requests_are_refused();
  test_same_evening();
  test_end_before_start_is_the_next_day();
  test_month_and_year_ends();
  test_equal_times_and_long_spans_are_refused();
  test_started_already_records_from_now();
  test_passed_time();
  test_yesterday_can_still_run();
  test_clock_not_set();
  test_box_zone_decides();
  test_clocks_go_forward();
  test_clocks_go_back();
  test_half_hour_clock_change();
  test_day_limit();
  test_names();
  test_default_name();
  test_entry_fields();
  test_same_recording_is_listed_once();
  test_refusals();
  test_uuid_lists();
  if (failures) {
    fprintf(stderr, "record_by_time_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("record_by_time_test: ok\n");
  return 0;
}

static void test_request_is_read(void) {
  cJSON *body = cJSON_Parse("{\"channel\":\"" CHANNEL "\",\"day\":\"2026-12-24\","
    "\"start\":\"20:30\",\"end\":\"23:05\",\"name\":\" Carols  by Candlelight \"}");
  struct record_by_time_request request;
  const char *test = "request";
  expect(!record_by_time_read(body, &request), test, "accepted");
  expect(!strcmp(request.channel, CHANNEL), test, "channel");
  expect(request.day.year == 2026 && request.day.month == 12 && request.day.day == 24, test, "day");
  expect(request.start_minute == 20 * 60 + 30 && request.end_minute == 23 * 60 + 5, test, "times");
  expect(!strcmp(request.name, "Carols by Candlelight"), test, "tidy name");
  cJSON_Delete(body);
}

static void test_bad_requests_are_refused(void) {
  static const char *const bodies[] = {
    "", "[]", "{}", "{\"channel\":7}",
    "{\"channel\":\"../../etc\",\"day\":\"2026-12-24\",\"start\":\"20:30\",\"end\":\"23:00\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-02-29\",\"start\":\"20:30\",\"end\":\"23:00\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-13-01\",\"start\":\"20:30\",\"end\":\"23:00\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-1-011\",\"start\":\"20:30\",\"end\":\"23:00\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-12-24\",\"start\":\"24:00\",\"end\":\"23:00\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-12-24\",\"start\":\"20:60\",\"end\":\"23:00\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-12-24\",\"start\":\"-1:30\",\"end\":\"23:00\"}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-12-24\",\"start\":\"20:30\",\"end\":1380}",
    "{\"channel\":\"" CHANNEL "\",\"day\":\"2026-12-24\",\"start\":\"20:30\"}",
  };
  for (size_t i = 0; i < sizeof bodies / sizeof bodies[0]; i++) {
    expect(read_problem(bodies[i]) != NULL, "bad request", bodies[i]);
  }
  expect(!read_problem("{\"channel\":\"" CHANNEL "\",\"day\":\"2028-02-29\",\"start\":\"20:30\","
    "\"end\":\"23:00\"}"), "leap day", "accepted");
}

static void test_same_evening(void) {
  const struct record_by_time_plan plan = plan_of("2026-12-24", "20:30", "23:00",
    local(2026, 12, 23, 22, 0, 1));
  const char *test = "same evening";
  expect(plan.state == RECORD_BY_TIME_READY, test, "ready");
  expect(plan.start == local(2026, 12, 24, 20, 30, 1), test, "start");
  expect(plan.stop == local(2026, 12, 24, 23, 0, 1), test, "stop");
  expect(plan.minutes == 150 && !plan.next_day, test, "length");
}

static void test_end_before_start_is_the_next_day(void) {
  const struct record_by_time_plan plan = plan_of("2026-12-24", "22:00", "01:00",
    local(2026, 12, 23, 22, 0, 1));
  const char *test = "over midnight";
  expect(plan.state == RECORD_BY_TIME_READY && plan.minutes == 180, test, "three hours");
  expect(plan.next_day && plan.end_day.day == 25, test, "ends the next day");
  expect(plan.stop == local(2026, 12, 25, 1, 0, 1), test, "stop");
  const struct record_by_time_plan midnight = plan_of("2026-12-24", "22:00", "00:00",
    local(2026, 12, 23, 22, 0, 1));
  expect(midnight.minutes == 120 && midnight.next_day, test, "midnight ends the day");
}

static void test_month_and_year_ends(void) {
  const struct record_by_time_plan plan = plan_of("2026-12-31", "21:00", "00:30",
    local(2026, 12, 23, 22, 0, 1));
  char text[RECORD_BY_TIME_DAY_SIZE];
  record_by_time_day_text(&plan.end_day, text, sizeof text);
  expect(!strcmp(text, "2027-01-01"), "year end", "end day");
  expect(plan.stop == local(2027, 1, 1, 0, 30, 1), "year end", "stop");
}

static void test_equal_times_and_long_spans_are_refused(void) {
  const int64_t now = local(2026, 12, 23, 22, 0, 1);
  const char *test = "length limit";
  const struct record_by_time_plan equal = plan_of("2026-12-24", "20:30", "20:30", now);
  expect(equal.state == RECORD_BY_TIME_TOO_LONG && equal.minutes == 24 * 60, test, "equal times");
  expect(plan_of("2026-12-24", "20:30", "20:00", now).state == RECORD_BY_TIME_TOO_LONG, test,
    "an end just before the start");
  expect(plan_of("2026-12-24", "08:00", "20:00", now).state == RECORD_BY_TIME_READY, test,
    "twelve hours");
  expect(plan_of("2026-12-24", "08:00", "20:01", now).state == RECORD_BY_TIME_TOO_LONG, test,
    "a minute more");
}

static void test_started_already_records_from_now(void) {
  const int64_t now = local(2026, 12, 23, 22, 12, 1) + 30;
  const struct record_by_time_plan plan = plan_of("2026-12-23", "22:00", "23:00", now);
  const char *test = "started already";
  expect(plan.state == RECORD_BY_TIME_STARTED, test, "state");
  expect(plan.start == now, test, "starts now");
  expect(plan.stop == local(2026, 12, 23, 23, 0, 1), test, "same end");
  expect(plan.minutes == 48, test, "the time left");
}

static void test_passed_time(void) {
  const int64_t now = local(2026, 12, 23, 22, 12, 1);
  const struct record_by_time_plan plan = plan_of("2026-12-23", "18:00", "18:30", now);
  expect(plan.state == RECORD_BY_TIME_PASSED && plan.minutes == 30, "passed", "whole time");
  expect(plan_of("2026-12-23", "21:00", "22:12", now).state == RECORD_BY_TIME_PASSED, "passed",
    "ends this second");
  expect(plan_of("2026-12-23", "22:12", "22:13", now).state == RECORD_BY_TIME_STARTED, "passed",
    "starts this second");
}

static void test_yesterday_can_still_run(void) {
  const int64_t now = local(2026, 12, 24, 0, 20, 1);
  expect(plan_of("2026-12-23", "23:00", "01:00", now).state == RECORD_BY_TIME_STARTED,
    "page open over midnight", "still running");
}

static void test_clock_not_set(void) {
  struct record_by_time_request request = {
    .day = {2026, 12, 24}, .start_minute = 20 * 60 + 30, .end_minute = 23 * 60,
  };
  const struct record_by_time_plan plan = record_by_time_resolve(&request, 0, 0);
  expect(plan.state == RECORD_BY_TIME_NO_CLOCK && plan.minutes == 150, "no clock", "length only");
}

static void test_box_zone_decides(void) {
  const int64_t sydney = plan_of("2026-12-24", "20:30", "23:00", 1).start;
  use_zone(BRISBANE);
  const int64_t brisbane = plan_of("2026-12-24", "20:30", "23:00", 1).start;
  use_zone(SYDNEY);
  expect(brisbane - sydney == HOUR, "box time", "Brisbane is an hour after Sydney in summer");
}

static void test_clocks_go_forward(void) {
  const int64_t now = local(2026, 10, 3, 12, 0, 0);
  const char *test = "clocks go forward";
  const struct record_by_time_plan over = plan_of("2026-10-04", "01:00", "04:00", now);
  expect(over.stop - over.start == 2 * HOUR && over.minutes == 120, test, "an hour is missing");
  const struct record_by_time_plan missing = plan_of("2026-10-04", "02:30", "04:00", now);
  expect(missing.start == local(2026, 10, 4, 3, 0, 1), test, "a missing start is 3:00am");
  const struct record_by_time_plan inside = plan_of("2026-10-04", "02:15", "02:45", now);
  expect(inside.minutes == 30, test, "both missing keeps the length");
  const struct record_by_time_plan before = plan_of("2026-10-03", "20:30", "23:00", now);
  expect(before.minutes == 150, test, "the evening before");
}

static void test_clocks_go_back(void) {
  const int64_t now = local(2026, 4, 4, 12, 0, 1);
  const char *test = "clocks go back";
  const struct record_by_time_plan over = plan_of("2026-04-05", "01:00", "04:00", now);
  expect(over.minutes == 240, test, "an hour repeats");
  const struct record_by_time_plan twice = plan_of("2026-04-05", "02:15", "02:45", now);
  expect(twice.start == local(2026, 4, 5, 2, 15, 1), test, "starts at the first 2:15am");
  expect(twice.stop == local(2026, 4, 5, 2, 45, 0), test, "ends at the second 2:45am");
}

static void test_half_hour_clock_change(void) {
  use_zone(LORD_HOWE);
  const int64_t now = local(2026, 10, 3, 12, 0, 0);
  expect(plan_of("2026-10-04", "01:00", "04:00", now).minutes == 150, "Lord Howe",
    "half an hour is missing");
  use_zone(SYDNEY);
}

static void test_day_limit(void) {
  const int64_t now = local(2026, 12, 23, 23, 59, 1);
  const struct record_by_time_day last = {2027, 1, 5};
  const struct record_by_time_day after = {2027, 1, 6};
  expect(!record_by_time_too_far(&last, now), "day limit", "the last day of 14");
  expect(record_by_time_too_far(&after, now), "day limit", "the day after");
}

static void test_names(void) {
  expect_name("  Tom &\t\"Jerry\"\r\n<b> 100% $t ", "Tom & \"Jerry\" <b> 100% $t", "symbols");
  expect_name("Caf\xc3\xa9 \xf0\x9f\x8e\x84", "Caf\xc3\xa9 \xf0\x9f\x8e\x84", "accents and emoji");
  expect_name("a\xc2\xa0\xe2\x80\x8b" "b", "a b", "odd spaces");
  expect_name("a\xff\xc3" "b\xe2\x80", "a b", "broken text");
  expect_name("\xe2\x80\xae" "abc", "abc", "a direction mark");
  expect_name(" \t\n", "", "blank");
  char typed[400];
  char tidy[RECORD_BY_TIME_NAME_SIZE];
  typed[0] = 0;
  for (int i = 0; i < 90; i++) strcat(typed, "\xe2\x82\xac");
  record_by_time_tidy_name(typed, tidy, sizeof tidy);
  expect(strlen(tidy) == 120, "names", "a long name stops between letters");
}

static void test_default_name(void) {
  char name[RECORD_BY_TIME_NAME_SIZE];
  record_by_time_default_name("9HD Sydney", 20 * 60 + 30, 0, name, sizeof name);
  expect(!strcmp(name, "9HD Sydney 8:30pm"), "default name", "12-hour clock");
  record_by_time_default_name("9HD Sydney", 5, 0, name, sizeof name);
  expect(!strcmp(name, "9HD Sydney 12:05am"), "default name", "after midnight");
  record_by_time_default_name("9HD Sydney", 20 * 60 + 30, 1, name, sizeof name);
  expect(!strcmp(name, "9HD Sydney 20:30"), "default name", "24-hour clock");
}

static void test_entry_fields(void) {
  const struct record_by_time_entry entry = {CHANNEL, "config-1", "ABC News", 1000, 4600, 15};
  cJSON *conf = record_by_time_conf(&entry);
  char *text = cJSON_PrintUnformatted(conf);
  expect(!strcmp(text, "{\"channel\":\"" CHANNEL "\",\"start\":1000,\"stop\":4600,"
    "\"start_extra\":0,\"stop_extra\":0,\"title\":{\"eng\":\"ABC News\"},\"episode\":{\"scnt\":1},"
    "\"age_rating\":15,\"config_name\":\"config-1\",\"comment\":\"freetvbox: by time\"}"),
    "entry", text);
  free(text);
  cJSON_Delete(conf);
}

static void test_same_recording_is_listed_once(void) {
  cJSON *grid = cJSON_Parse("{\"entries\":[{\"channel\":\"" CHANNEL "\",\"start\":1000,"
    "\"stop\":4600,\"comment\":\"freetvbox: by time\"},"
    "{\"channel\":\"other\",\"start\":2000,\"stop\":5000,\"comment\":\"\"}]}");
  const struct record_by_time_entry same = {CHANNEL, "", "", 1000, 4600, 0};
  const struct record_by_time_entry later = {CHANNEL, "", "", 1500, 4600, 0};
  const char *test = "already scheduled";
  expect(record_by_time_listed(grid, &same, 0), test, "the same times");
  expect(!record_by_time_listed(grid, &later, 0), test, "another start");
  expect(record_by_time_listed(grid, &later, 1), test, "a second press while it records");
  cJSON_Delete(grid);
}

static void test_refusals(void) {
  const struct record_by_time_facts good = {RECORD_BY_TIME_READY, 0, 1, 1};
  const char *test = "refusals";
  int status = 0;
  expect(!record_by_time_refusal(&good, &status), test, "nothing wrong");
  struct record_by_time_facts facts = good;
  facts.disk_full = 1;
  expect(!record_by_time_refusal(&facts, &status), test, "a full disk can have room later");
  facts.state = RECORD_BY_TIME_STARTED;
  expect(refused_with(facts, 409, "The recordings disk is full"), test, "full disk now");
  facts.state = RECORD_BY_TIME_PASSED;
  expect(refused_with(facts, 409, "This time has passed"), test, "passed");
  facts.state = RECORD_BY_TIME_TOO_LONG;
  expect(refused_with(facts, 409, "Choose an end time within 12 hours"), test, "too long");
  facts.state = RECORD_BY_TIME_NO_CLOCK;
  expect(refused_with(facts, 409, "The box clock is not set"), test, "no clock");
  facts = good;
  facts.skips_agreed = 0;
  expect(refused_with(facts, 409, "The clash has changed"), test, "a clash the page did not show");
  facts = good;
  facts.clash_known = 0;
  expect(refused_with(facts, 503, "The recorder is not ready yet"), test, "schedule not read");
}

static void test_uuid_lists(void) {
  cJSON *uuids = cJSON_Parse("[\"a\",7,\"new\"]");
  expect(record_by_time_names(uuids, "new"), "uuid list", "named");
  expect(!record_by_time_names(uuids, "b"), "uuid list", "not named");
  expect(!record_by_time_names(NULL, "a"), "uuid list", "no list");
  cJSON_Delete(uuids);
}

static int refused_with(struct record_by_time_facts facts, int status, const char *words) {
  int answered = 0;
  const char *refusal = record_by_time_refusal(&facts, &answered);
  return refusal && answered == status && !strncmp(refusal, words, strlen(words));
}

static struct record_by_time_plan plan_of(const char *day, const char *start, const char *end,
  int64_t now) {
  cJSON *body = cJSON_CreateObject();
  cJSON_AddStringToObject(body, "channel", CHANNEL);
  cJSON_AddStringToObject(body, "day", day);
  cJSON_AddStringToObject(body, "start", start);
  cJSON_AddStringToObject(body, "end", end);
  struct record_by_time_request request;
  expect(!record_by_time_read(body, &request), day, "is read");
  cJSON_Delete(body);
  return record_by_time_resolve(&request, now, 1);
}

static int64_t local(int year, int month, int day, int hour, int minute, int summer_time) {
  struct tm wanted = {
    .tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day, .tm_hour = hour,
    .tm_min = minute, .tm_isdst = summer_time,
  };
  return (int64_t)mktime(&wanted);
}

static void use_zone(const char *zone) {
  setenv("TZ", zone, 1);
  tzset();
}

static const char *read_problem(const char *json) {
  cJSON *body = cJSON_Parse(json);
  struct record_by_time_request request;
  const char *problem = record_by_time_read(body, &request);
  cJSON_Delete(body);
  return problem;
}

static void expect_name(const char *typed, const char *wanted, const char *what) {
  char tidy[RECORD_BY_TIME_NAME_SIZE];
  record_by_time_tidy_name(typed, tidy, sizeof tidy);
  expect(!strcmp(tidy, wanted), "names", what);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAILED %s: %s\n", test, what);
}
