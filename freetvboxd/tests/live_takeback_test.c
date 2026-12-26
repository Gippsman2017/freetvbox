#include <stdio.h>
#include <string.h>
#include "live_takeback.h"
#include "recording_clash.h"

#define TUNERS 4
#define LEAD 90
#define EVENING 1800000000
#define HOUR 3600

static int failures;

static void test_takeback_needs_a_waiting_recording(void);
static void test_takeback_refused_cases(void);
static void test_tuners_for_recordings(void);
static void test_wait_asks_after_the_grace(void);
static void test_wait_retries_a_refused_ask(void);
static void test_wait_extends_after_an_ask(void);
static void test_wait_through_a_hold_off(void);
static void test_wait_without_a_tuner_to_take(void);
static void test_cancel_clears_the_ask(void);
static void test_request_is_taken_once(void);
static void test_hold_off_and_tv_tuners(void);
static void test_fourth_network_clashes_with_one_tv_tuner(void);
static void test_no_tv_tuner_means_no_clash(void);
static void test_two_tv_tuners_clash_sooner(void);
static void test_same_network_shares_a_tuner(void);
static void test_clash_outside_the_lead_waits(void);
static void test_skipped_and_running_entries_are_ignored(void);
static void test_earliest_clash_wins(void);
static struct live_takeback_case waiting_case(void);
static struct clash_entry entry(const char *uuid, const char *network, int64_t start,
  int64_t stop);
static void three_networks_recording(struct clash_entry *entries);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_takeback_needs_a_waiting_recording();
  test_takeback_refused_cases();
  test_tuners_for_recordings();
  test_wait_asks_after_the_grace();
  test_wait_retries_a_refused_ask();
  test_wait_extends_after_an_ask();
  test_wait_through_a_hold_off();
  test_wait_without_a_tuner_to_take();
  test_cancel_clears_the_ask();
  test_request_is_taken_once();
  test_hold_off_and_tv_tuners();
  test_fourth_network_clashes_with_one_tv_tuner();
  test_no_tv_tuner_means_no_clash();
  test_two_tv_tuners_clash_sooner();
  test_same_network_shares_a_tuner();
  test_clash_outside_the_lead_waits();
  test_skipped_and_running_entries_are_ignored();
  test_earliest_clash_wins();
  if (failures) {
    fprintf(stderr, "live_takeback_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("live_takeback_test: ok\n");
  return 0;
}

static void test_takeback_needs_a_waiting_recording(void) {
  const struct live_takeback_case request = waiting_case();
  expect(live_takeback_due(&request), "takeback", "a recording waits and the TV holds a tuner");
}

static void test_takeback_refused_cases(void) {
  struct live_takeback_case request = waiting_case();
  request.from_tvheadend = 0;
  expect(!live_takeback_due(&request), "takeback", "the TV's own claim never takes from itself");
  request = waiting_case();
  request.lock_only = 1;
  expect(!live_takeback_due(&request), "takeback", "a lock check never stops live TV");
  request = waiting_case();
  request.tv_tuners = 0;
  expect(!live_takeback_due(&request), "takeback", "nothing to take when the TV holds none");
  request = waiting_case();
  request.recording_waits = 0;
  expect(!live_takeback_due(&request), "takeback", "a guide grab or other stream never takes it");
  request = waiting_case();
  request.held_off = 1;
  expect(!live_takeback_due(&request), "takeback", "no take-back after Skip on the clash sheet");
  request = waiting_case();
  request.client_gone = 1;
  expect(!live_takeback_due(&request), "takeback", "no take-back once TVHeadend hung up");
  request = waiting_case();
  request.mux_busy = 1;
  expect(!live_takeback_due(&request), "takeback",
    "no take-back while another tuner serves the same frequency");
}

static void test_tuners_for_recordings(void) {
  expect(live_takeback_tuners_for_recordings(TUNERS, 0) == 4, "tuners", "all 4 with no live TV");
  expect(live_takeback_tuners_for_recordings(TUNERS, 1) == 3, "tuners", "3 beside live TV");
  expect(live_takeback_tuners_for_recordings(TUNERS, 2) == 2, "tuners", "2 beside two TV tuners");
  expect(live_takeback_tuners_for_recordings(TUNERS, 5) == 0, "tuners", "never below 0");
}

static void test_wait_asks_after_the_grace(void) {
  struct live_takeback_wait wait = live_takeback_wait_start(0, 3000);
  expect(!live_takeback_wait_turn(&wait, 0, 0, 1), "wait", "no ask at once");
  expect(!live_takeback_wait_turn(&wait, LIVE_TAKEBACK_GRACE_MS - 1, 0, 1), "wait",
    "no ask inside the grace");
  expect(live_takeback_wait_turn(&wait, LIVE_TAKEBACK_GRACE_MS, 0, 1), "wait",
    "asks once the grace ends");
  expect(wait.deadline == 3000, "wait", "the deadline stays until an ask succeeds");
}

static void test_wait_retries_a_refused_ask(void) {
  struct live_takeback_wait wait = live_takeback_wait_start(0, 3000);
  live_takeback_wait_answer(&wait, 1500, 0);
  expect(!wait.asked, "wait", "a refused ask is not counted");
  expect(!live_takeback_wait_turn(&wait, 1900, 0, 1), "wait", "no retry before 500 ms");
  expect(live_takeback_wait_turn(&wait, 2000, 0, 1), "wait", "retries after 500 ms");
  expect(wait.deadline == 3000, "wait", "a refused ask keeps the deadline");
}

static void test_wait_extends_after_an_ask(void) {
  struct live_takeback_wait wait = live_takeback_wait_start(0, 3000);
  live_takeback_wait_answer(&wait, 2000, 1);
  expect(wait.asked, "wait", "a successful ask is counted");
  expect(wait.deadline == 2000 + LIVE_TAKEBACK_HANDBACK_MS, "wait", "waits for the handback");
  expect(!live_takeback_wait_turn(&wait, 2600, 0, 1), "wait", "asks only once");
}

static void test_wait_through_a_hold_off(void) {
  struct live_takeback_wait wait = live_takeback_wait_start(0, 3000);
  expect(!live_takeback_wait_turn(&wait, 1500, 10000, 1), "wait", "no ask during the hold-off");
  expect(wait.deadline == 10000 + LIVE_TAKEBACK_GRACE_MS, "wait",
    "waits past the hold-off for the skipped recording's tuner");
  expect(!live_takeback_wait_turn(&wait, 10500, 10000, 1), "wait",
    "a request held off never stops live TV");
}

static void test_wait_without_a_tuner_to_take(void) {
  struct live_takeback_wait wait = live_takeback_wait_start(0, 3000);
  expect(!live_takeback_wait_turn(&wait, 2000, 10000, 0), "wait",
    "no ask for the TV's own claim or a lock check");
  expect(wait.deadline == 3000, "wait", "a hold-off does not stretch a lock check");
}

static void test_cancel_clears_the_ask(void) {
  char channel[LIVE_TAKEBACK_CHANNEL_LIMIT];
  live_takeback_ask("ABC TV");
  live_takeback_cancel();
  expect(!live_takeback_take(channel, sizeof channel), "request",
    "an ask ended by its request is not acted on");
}

static void test_request_is_taken_once(void) {
  char channel[LIVE_TAKEBACK_CHANNEL_LIMIT] = "unchanged";
  expect(!live_takeback_take(channel, sizeof channel), "request", "nothing asked yet");
  expect(!strcmp(channel, "unchanged"), "request", "no channel written when nothing is asked");
  live_takeback_ask("ABC TV");
  live_takeback_ask("9HD Sydney");
  expect(live_takeback_take(channel, sizeof channel), "request", "the ask is waiting");
  expect(!strcmp(channel, "9HD Sydney"), "request", "the latest channel wins");
  expect(!live_takeback_take(channel, sizeof channel), "request", "taken only once");
}

static void test_hold_off_and_tv_tuners(void) {
  expect(live_takeback_hold_off_end() == 0, "hold off", "none at the start");
  live_takeback_hold_off(12345);
  expect(live_takeback_hold_off_end() == 12345, "hold off", "reads back the end");
  expect(live_takeback_tv_tuners() == 0, "tv tuners", "none at the start");
  live_takeback_note_tv_tuners(1);
  expect(live_takeback_tv_tuners() == 1, "tv tuners", "one while live TV plays");
  live_takeback_note_tv_tuners(0);
  expect(live_takeback_tv_tuners() == 0, "tv tuners", "none once live TV stops");
}

static void test_fourth_network_clashes_with_one_tv_tuner(void) {
  struct clash_entry entries[4];
  three_networks_recording(entries);
  entries[3] = entry("fourth", "SBS", EVENING + 60, EVENING + HOUR);
  const int found = recording_clash_first_live(entries, 4, EVENING, LEAD,
    live_takeback_tuners_for_recordings(TUNERS, 1));
  expect(found == 3, "live clash", "the 4th network needs the TV's tuner");
}

static void test_no_tv_tuner_means_no_clash(void) {
  struct clash_entry entries[4];
  three_networks_recording(entries);
  entries[3] = entry("fourth", "SBS", EVENING + 60, EVENING + HOUR);
  const int found = recording_clash_first_live(entries, 4, EVENING, LEAD,
    live_takeback_tuners_for_recordings(TUNERS, 0));
  expect(found < 0, "live clash", "4 networks fit 4 tuners");
}

static void test_two_tv_tuners_clash_sooner(void) {
  struct clash_entry entries[3];
  three_networks_recording(entries);
  entries[2] = entry("third", "Ten", EVENING + 30, EVENING + HOUR);
  const int found = recording_clash_first_live(entries, 3, EVENING, LEAD,
    live_takeback_tuners_for_recordings(TUNERS, 2));
  expect(found == 2, "live clash", "the 3rd network clashes when the TV holds two");
}

static void test_same_network_shares_a_tuner(void) {
  struct clash_entry entries[4];
  three_networks_recording(entries);
  entries[3] = entry("fourth", "Nine", EVENING + 60, EVENING + HOUR);
  const int found = recording_clash_first_live(entries, 4, EVENING, LEAD,
    live_takeback_tuners_for_recordings(TUNERS, 1));
  expect(found < 0, "live clash", "a 2nd Nine channel shares the Nine tuner");
}

static void test_clash_outside_the_lead_waits(void) {
  struct clash_entry entries[4];
  three_networks_recording(entries);
  entries[3] = entry("fourth", "SBS", EVENING + LEAD + 1, EVENING + HOUR);
  const int found = recording_clash_first_live(entries, 4, EVENING, LEAD,
    live_takeback_tuners_for_recordings(TUNERS, 1));
  expect(found < 0, "live clash", "no notice before the lead time");
}

static void test_skipped_and_running_entries_are_ignored(void) {
  struct clash_entry entries[4];
  three_networks_recording(entries);
  entries[3] = entry("fourth", "SBS", EVENING + 60, EVENING + HOUR);
  entries[3].skipped = 1;
  int found = recording_clash_first_live(entries, 4, EVENING, LEAD,
    live_takeback_tuners_for_recordings(TUNERS, 1));
  expect(found < 0, "live clash", "a skipped recording needs no tuner");
  entries[3].skipped = 0;
  entries[3].recording_now = 1;
  found = recording_clash_first_live(entries, 4, EVENING, LEAD,
    live_takeback_tuners_for_recordings(TUNERS, 1));
  expect(found < 0, "live clash", "a recording already running gets no notice");
}

static void test_earliest_clash_wins(void) {
  struct clash_entry entries[5];
  three_networks_recording(entries);
  entries[3] = entry("later", "SBS", EVENING + 80, EVENING + HOUR);
  entries[4] = entry("sooner", "Ten", EVENING + 20, EVENING + HOUR);
  const int found = recording_clash_first_live(entries, 5, EVENING, LEAD,
    live_takeback_tuners_for_recordings(TUNERS, 1));
  expect(found == 4, "live clash", "the sooner start is shown first");
}

static struct live_takeback_case waiting_case(void) {
  return (struct live_takeback_case){
    .from_tvheadend = 1, .lock_only = 0, .tv_tuners = 1, .recording_waits = 1, .held_off = 0,
    .client_gone = 0, .mux_busy = 0,
  };
}

static struct clash_entry entry(const char *uuid, const char *network, int64_t start,
  int64_t stop) {
  struct clash_entry out = {0};
  snprintf(out.uuid, sizeof out.uuid, "%s", uuid);
  snprintf(out.mux, sizeof out.mux, "mux-%s", network);
  snprintf(out.network, sizeof out.network, "%s", network);
  snprintf(out.title, sizeof out.title, "%s", uuid);
  out.start = start;
  out.stop = stop;
  return out;
}

static void three_networks_recording(struct clash_entry *entries) {
  entries[0] = entry("seven", "Seven", EVENING - HOUR, EVENING + HOUR);
  entries[1] = entry("nine", "Nine", EVENING - HOUR, EVENING + HOUR);
  entries[2] = entry("abc", "ABC", EVENING - HOUR, EVENING + HOUR);
  for (int i = 0; i < 3; i++) entries[i].recording_now = 1;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
  failures++;
}
