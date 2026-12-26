#include <stdio.h>
#include <string.h>
#include "channel_scan_rules.h"

#define NOW 1765000000

static int failures;

static void test_australian_plan(void);
static void test_european_plan(void);
static void test_refusal(void);
static void test_mux_frequency(void);
static void test_unknown_frequencies(void);
static void test_duplicates(void);
static void test_worst_case(void);
static void test_leftovers(void);
static void test_weak_reading(void);
static void test_better_reading(void);
static void test_weak_groups_set_aside(void);
static void test_weak_copies(void);
static void test_bad_weather(void);
static struct channel_scan_mux mux(uint32_t frequency, int services, int onid, int tsid,
  int added_now);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_australian_plan();
  test_european_plan();
  test_refusal();
  test_mux_frequency();
  test_unknown_frequencies();
  test_duplicates();
  test_worst_case();
  test_leftovers();
  test_weak_reading();
  test_better_reading();
  test_weak_groups_set_aside();
  test_weak_copies();
  test_bad_weather();
  if (failures) {
    fprintf(stderr, "channel_scan_rules_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("channel_scan_rules_test: ok\n");
  return 0;
}

static void test_australian_plan(void) {
  const char *test = "australia";
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  const int count = channel_scan_plan("Australia/Sydney", plan, CHANNEL_SCAN_PLAN_LIMIT);
  expect(count == 32, test, "8 VHF and 24 UHF channels, as the installer");
  expect(plan[0].frequency_hz == 177500000 && plan[0].bandwidth_mhz == 7, test, "first VHF");
  expect(plan[4].frequency_hz == 205625000, test, "the 205.625 MHz channel");
  expect(plan[8].frequency_hz == 529500000, test, "first UHF");
  expect(plan[31].frequency_hz == 690500000, test, "last UHF");
  expect(channel_scan_plan("", plan, CHANNEL_SCAN_PLAN_LIMIT) == 32, test, "unknown zone");
  expect(channel_scan_plan(NULL, plan, 4) == 4, test, "limit kept");
}

static void test_european_plan(void) {
  const char *test = "europe";
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  const int count = channel_scan_plan("Europe/London", plan, CHANNEL_SCAN_PLAN_LIMIT);
  expect(count == 48, test, "8 VHF and 40 UHF channels");
  expect(plan[8].frequency_hz == 474000000 && plan[8].bandwidth_mhz == 8, test, "first UHF");
}

static void test_refusal(void) {
  const char *test = "refusal";
  struct channel_scan_booking bookings[2] = {
    {NOW + 3600, NOW + 7200, 0},
    {NOW + 60, NOW + 1800, 0},
  };
  expect(channel_scan_refusal(bookings, 1, NOW, 20 * 60) == UI_CHANNEL_SCAN_ALLOWED, test,
    "an hour away");
  expect(channel_scan_refusal(bookings, 2, NOW, 20 * 60) == UI_CHANNEL_SCAN_RECORDING_SOON, test,
    "a minute away");
  bookings[0].recording_now = 1;
  expect(channel_scan_refusal(bookings, 2, NOW, 20 * 60) == UI_CHANNEL_SCAN_RECORDING_NOW, test,
    "recording now wins");
  struct channel_scan_booking past = {NOW - 3600, NOW - 60, 0};
  expect(channel_scan_refusal(&past, 1, NOW, 20 * 60) == UI_CHANNEL_SCAN_ALLOWED, test,
    "already over");
  expect(channel_scan_refusal(NULL, 0, NOW, 20 * 60) == UI_CHANNEL_SCAN_ALLOWED, test,
    "nothing booked");
  struct channel_scan_booking later = {NOW + 40 * 60, NOW + 70 * 60, 0};
  const int whole_scan =
    channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 27);
  expect(channel_scan_refusal(&later, 1, NOW, whole_scan) == UI_CHANNEL_SCAN_RECORDING_SOON,
    test, "a recording due before the slowest scan could end");
  const int mapping = channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_ADDING_CHANNELS, 0);
  expect(channel_scan_refusal(&later, 1, NOW, mapping) == UI_CHANNEL_SCAN_ALLOWED, test,
    "the last stage needs only its own time");
}

static void test_mux_frequency(void) {
  const char *test = "mux url";
  expect(channel_scan_mux_frequency("http://127.0.0.1:9990/mux/177500000") == 177500000, test,
    "the installer's url");
  expect(channel_scan_mux_frequency("http://127.0.0.1:9990/mux/529500000/7") == 529500000, test,
    "with a bandwidth");
  expect(channel_scan_mux_frequency("http://example/mux/1") == 0, test, "another server");
  expect(channel_scan_mux_frequency("http://127.0.0.1:9990/mux/x") == 0, test, "no number");
  expect(channel_scan_mux_frequency(NULL) == 0, test, "no url");
}

static void test_unknown_frequencies(void) {
  const char *test = "unknown";
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  struct channel_scan_tuning unknown[CHANNEL_SCAN_PLAN_LIMIT];
  const int plan_count = channel_scan_plan("Australia/Sydney", plan, CHANNEL_SCAN_PLAN_LIMIT);
  const struct channel_scan_mux muxes[] = {
    mux(177500000, 5, 1, 1, 0), mux(191500000, 6, 1, 2, 0),
  };
  const int count = channel_scan_unknown(plan, plan_count, muxes, 2, unknown);
  expect(count == plan_count - 2, test, "known frequencies skip the lock check");
  expect(unknown[0].frequency_hz == 184500000, test, "order kept");
}

static void test_duplicates(void) {
  const char *test = "duplicates";
  const struct channel_scan_mux muxes[] = {
    mux(177500000, 5, 4115, 1, 0),
    mux(529500000, 5, 4115, 1, 1),
    mux(536500000, 0, 0, 0, 1),
    mux(543500000, 4, 4116, 9, 1),
    mux(550500000, 6, 4116, 9, 1),
    mux(557500000, 3, 4117, 2, 1),
  };
  int doomed[8];
  const int count = channel_scan_duplicates(muxes, 6, doomed);
  expect(count == 3, test, "three new muxes go");
  expect(doomed[0] == 1, test, "a new copy of a kept mux goes");
  expect(doomed[1] == 2, test, "a new mux with no services goes");
  expect(doomed[2] == 3, test, "of two new copies, the one with fewer services goes");
  const struct channel_scan_mux old_copies[] = {
    mux(177500000, 5, 4115, 1, 0), mux(529500000, 6, 4115, 1, 0),
  };
  expect(channel_scan_duplicates(old_copies, 2, doomed) == 0, test, "muxes from before stay");
}

static void test_worst_case(void) {
  const char *test = "worst case";
  const int stages = 2 * CHANNEL_SCAN_SCAN_SECONDS + CHANNEL_SCAN_MAP_SECONDS;
  expect(channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 10) ==
    10 * CHANNEL_SCAN_LOCK_SECONDS + stages, test, "locks, two scans and mapping");
  expect(channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_SCANNING, 10) == stages, test,
    "frequency checks are done");
}

static void test_leftovers(void) {
  const char *test = "leftovers";
  struct channel_scan_mux muxes[] = {
    mux(177500000, 5, 4115, 1, 0),
    mux(529500000, 5, 4115, 1, 0),
    mux(536500000, 0, 0, 0, 0),
    mux(543500000, 4, 4116, 9, 0),
  };
  muxes[1].channels = 0;
  muxes[2].channels = 0;
  muxes[3].channels = 0;
  int doomed[8];
  const int count = channel_scan_duplicates(muxes, 4, doomed);
  expect(count == 2 && doomed[0] == 1 && doomed[1] == 2, test,
    "a cut-short scan leaves copies and empty muxes, and they go");
  expect(channel_scan_unsettled(&muxes[3]), test, "a leftover with services gets mapped");
  expect(!channel_scan_unsettled(&muxes[0]), test, "a mux with channels is settled");
}

static struct channel_scan_reading reading(int strength, int errors) {
  return (struct channel_scan_reading){1, 1, strength, errors};
}

static void test_weak_reading(void) {
  const char *test = "weak reading";
  struct channel_scan_reading now = reading(49, 0);
  expect(channel_scan_weak(&now), test, "49% is weak");
  now = reading(50, 0);
  expect(!channel_scan_weak(&now), test, "50% is strong");
  now = reading(94, 1);
  expect(channel_scan_weak(&now), test, "errors make a strong signal weak");
  now = reading(94, CHANNEL_SCAN_UNREADABLE);
  expect(channel_scan_weak(&now), test, "a stream that cannot be read is weak");
  now = (struct channel_scan_reading){0};
  expect(!channel_scan_weak(&now), test, "a missing reading never skips a group");
  now = reading(20, 5);
  now.locked = 0;
  expect(!channel_scan_weak(&now), test, "no lock is no signal, not a weak one");
}

static void test_better_reading(void) {
  const char *test = "better reading";
  const struct channel_scan_reading burst = reading(94, 3);
  const struct channel_scan_reading clean = reading(93, 0);
  const struct channel_scan_reading worse = reading(94, 9);
  struct channel_scan_reading none = {0};
  expect(channel_scan_better(&burst, &clean).errors == 0, test, "one burst does not skip a group");
  expect(channel_scan_better(&clean, &burst).errors == 0, test, "the order does not matter");
  expect(channel_scan_better(&burst, &worse).errors == 3, test, "fewer errors win");
  const struct channel_scan_reading unreadable = reading(94, CHANNEL_SCAN_UNREADABLE);
  expect(channel_scan_better(&unreadable, &worse).errors == 9, test, "an error count beats none");
  expect(channel_scan_better(&worse, &unreadable).errors == 9, test, "in either order");
  expect(channel_scan_better(&burst, &none).errors == 3, test, "a lost second reading is ignored");
}

static void test_weak_groups_set_aside(void) {
  const char *test = "set aside";
  struct channel_scan_mux muxes[4] = {
    mux(177500000, 8, 4115, 1282, 1),
    mux(536500000, 4, 12802, 768, 1),
    mux(557500000, 0, 0, 0, 1),
    mux(226500000, 16, 4112, 545, 0),
  };
  muxes[1].weak = 1;
  muxes[2].weak = 1;
  int out[8];
  expect(channel_scan_duplicates(muxes, 4, out) == 0, test, "weak groups are not leftovers");
  const int count = channel_scan_set_aside(muxes, 4, out);
  expect(count == 2 && out[0] == 1 && out[1] == 2, test,
    "both weak groups are set aside, with or without services");
  expect(channel_scan_mapped(&muxes[0]), test, "the strong new group is added");
  expect(!channel_scan_mapped(&muxes[1]), test, "a weak group is never added by the scan");
  muxes[1].added_now = 0;
  expect(!channel_scan_mapped(&muxes[1]), test, "nor by the clean-up after a restart");
}

static void test_weak_copies(void) {
  const char *test = "weak copies";
  struct channel_scan_mux muxes[3] = {
    mux(536500000, 14, 12802, 768, 1),
    mux(184500000, 4, 12802, 768, 1),
    mux(557500000, 14, 12802, 768, 1),
  };
  muxes[0].weak = 1;
  int out[8];
  int count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 1 && out[0] == 0, test,
    "the strong copy stays, even when the weak copy lists more services");
  expect(channel_scan_set_aside(muxes, 2, out) == 0, test, "a copy is not listed as weak");
  muxes[2].weak = 1;
  muxes[1].scanned_ok = 0;
  muxes[1].services = 0;
  muxes[1].onid = 0;
  muxes[1].tsid = 0;
  count = channel_scan_set_aside(muxes, 3, out);
  expect(count == 1 && out[0] == 0, test, "two weak copies are listed once");
}

static void test_bad_weather(void) {
  const char *test = "bad weather";
  struct channel_scan_mux muxes[3] = {
    mux(184500000, 14, 12802, 768, 0),
    mux(177500000, 8, 4115, 1282, 0),
    mux(536500000, 14, 12802, 768, 1),
  };
  muxes[0].scanned_ok = 0;
  muxes[1].services = 2;
  muxes[2].weak = 1;
  int out[8];
  int count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 0, test, "groups with channels stay when a scan of them fails");
  count = channel_scan_duplicates(muxes, 3, out);
  expect(count == 1 && out[0] == 2, test,
    "a weak copy goes when its channels are in the list already");
  muxes[0].weak = 1;
  muxes[1].weak = 1;
  muxes[1].added_now = 1;
  count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 0, test, "a group with channels is never deleted, whatever its marks");
  expect(channel_scan_set_aside(muxes, 2, out) == 0, test, "and never set aside");
}

static struct channel_scan_mux mux(uint32_t frequency, int services, int onid, int tsid,
  int added_now) {
  struct channel_scan_mux out;
  memset(&out, 0, sizeof out);
  snprintf(out.uuid, sizeof out.uuid, "mux%u", frequency);
  out.frequency_hz = frequency;
  out.scanned_ok = services > 0;
  out.services = services;
  out.onid = onid;
  out.tsid = tsid;
  out.channels = added_now ? 0 : services;
  out.added_now = added_now;
  return out;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "channel_scan_rules_test %s: %s\n", test, what);
  failures++;
}
