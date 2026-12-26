#include <stdio.h>
#include "tv_power_report.h"

#define POWER_ON 0
#define POWER_STANDBY 1
#define MINUTE_MS 60000

static int failures;

static void test_not_checked_before_asking(void);
static void test_replies(void);
static void test_wake_after_standby_report(void);
static void test_standby_reported_after_use(void);
static void test_reply_in_same_ms_as_use(void);
static void test_on_report_kept_through_use(void);
static void test_waiting_and_no_reply(void);
static void test_wake_after_unanswered_ask(void);
static void test_unanswered_ask_keeps_no_reply(void);
static struct tv_power_report reported(int status, int64_t now_ms);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_not_checked_before_asking();
  test_replies();
  test_wake_after_standby_report();
  test_standby_reported_after_use();
  test_reply_in_same_ms_as_use();
  test_on_report_kept_through_use();
  test_waiting_and_no_reply();
  test_wake_after_unanswered_ask();
  test_unanswered_ask_keeps_no_reply();
  if (failures) {
    printf("tv_power_report_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("tv_power_report_test: all passed\n");
  return 0;
}

static void test_not_checked_before_asking(void) {
  const char *test = "before asking";
  struct tv_power_report report = {0};
  expect(tv_power_report_reply(&report, MINUTE_MS) == UI_CEC_NOT_CHECKED, test, "not checked");
  expect(!tv_power_report_doubt_standby(&report, MINUTE_MS), test, "nothing to doubt");
}

static void test_replies(void) {
  const char *test = "replies";
  struct tv_power_report on = reported(POWER_ON, MINUTE_MS);
  expect(tv_power_report_reply(&on, MINUTE_MS + 1000) == UI_CEC_TV_ON, test, "TV on");
  struct tv_power_report standby = reported(POWER_STANDBY, MINUTE_MS);
  expect(tv_power_report_reply(&standby, MINUTE_MS + 1000) == UI_CEC_TV_STANDBY, test,
    "TV in standby");
}

static void test_wake_after_standby_report(void) {
  const char *test = "wake after a standby report";
  struct tv_power_report report = reported(POWER_STANDBY, MINUTE_MS);
  const int64_t woken_ms = 2 * MINUTE_MS;
  expect(tv_power_report_doubt_standby(&report, woken_ms), test, "the wake doubts the report");
  expect(tv_power_report_reply(&report, woken_ms + 300) != UI_CEC_TV_STANDBY, test,
    "a screensaver preview just after the wake finds the TV not in standby");
  tv_power_report_ask(&report, woken_ms + 1000);
  expect(tv_power_report_reply(&report, woken_ms + 2000) != UI_CEC_TV_STANDBY, test,
    "still not in standby while the fresh check waits for a reply");
  tv_power_report_hear(&report, POWER_ON, woken_ms + 1200);
  expect(tv_power_report_reply(&report, woken_ms + 2000) == UI_CEC_TV_ON, test,
    "the fresh reply says on");
}

static void test_standby_reported_after_use(void) {
  const char *test = "standby reported after use";
  struct tv_power_report report = reported(POWER_STANDBY, MINUTE_MS);
  tv_power_report_doubt_standby(&report, 2 * MINUTE_MS);
  tv_power_report_ask(&report, 2 * MINUTE_MS + 1000);
  tv_power_report_hear(&report, POWER_STANDBY, 2 * MINUTE_MS + 1100);
  expect(tv_power_report_reply(&report, 2 * MINUTE_MS + 2000) == UI_CEC_TV_STANDBY, test,
    "a standby reply newer than the last key counts");
}

static void test_reply_in_same_ms_as_use(void) {
  const char *test = "reply in the same ms as use";
  struct tv_power_report report = reported(POWER_STANDBY, MINUTE_MS);
  tv_power_report_doubt_standby(&report, MINUTE_MS);
  expect(tv_power_report_reply(&report, MINUTE_MS) != UI_CEC_TV_STANDBY, test,
    "only a strictly newer reply counts");
}

static void test_on_report_kept_through_use(void) {
  const char *test = "on report through use";
  struct tv_power_report report = reported(POWER_ON, MINUTE_MS);
  expect(!tv_power_report_doubt_standby(&report, 2 * MINUTE_MS), test, "an on report stays");
  expect(tv_power_report_reply(&report, 2 * MINUTE_MS) == UI_CEC_TV_ON, test, "still TV on");
}

static void test_waiting_and_no_reply(void) {
  const char *test = "waiting";
  struct tv_power_report report = reported(POWER_ON, MINUTE_MS);
  tv_power_report_ask(&report, 2 * MINUTE_MS);
  expect(tv_power_report_reply(&report, 2 * MINUTE_MS + 1000) == UI_CEC_TV_ON, test,
    "the last reply shows while the next one is due");
  expect(tv_power_report_reply(&report, 2 * MINUTE_MS + TV_POWER_REPLY_WAIT_MS) ==
    UI_CEC_NO_REPLY, test, "no reply after the wait");
}

static void test_wake_after_unanswered_ask(void) {
  const char *test = "wake after an unanswered ask";
  struct tv_power_report report = reported(POWER_STANDBY, MINUTE_MS);
  tv_power_report_ask(&report, 2 * MINUTE_MS);
  expect(tv_power_report_reply(&report, 2 * MINUTE_MS + TV_POWER_REPLY_WAIT_MS) ==
    UI_CEC_NO_REPLY, test, "no reply after the wait");
  expect(tv_power_report_doubt_standby(&report, 2 * MINUTE_MS + 10000), test,
    "the wake still doubts the older standby reply");
  tv_power_report_ask(&report, 2 * MINUTE_MS + 11000);
  expect(tv_power_report_reply(&report, 2 * MINUTE_MS + 12000) != UI_CEC_TV_STANDBY, test,
    "the older standby reply stays doubted while the new ask waits");
}

static void test_unanswered_ask_keeps_no_reply(void) {
  const char *test = "unanswered ask";
  struct tv_power_report report = reported(POWER_STANDBY, MINUTE_MS);
  tv_power_report_ask(&report, 2 * MINUTE_MS);
  tv_power_report_ask(&report, 3 * MINUTE_MS);
  expect(tv_power_report_reply(&report, 3 * MINUTE_MS + 1000) == UI_CEC_NO_REPLY, test,
    "a standby reply from two asks ago does not come back while the next ask waits");
}

static struct tv_power_report reported(int status, int64_t now_ms) {
  struct tv_power_report report = {0};
  tv_power_report_ask(&report, now_ms - 200);
  tv_power_report_hear(&report, status, now_ms);
  return report;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}
