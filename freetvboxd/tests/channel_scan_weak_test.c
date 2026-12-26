#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "channel_scan_signal.h"
#include "channel_scan_weak.h"
#include "freetvboxd.h"

#define NOW 1797849780

static int failures;
static const struct freetvboxd_signal *signals;
static int signal_count;
static int checks;

static void test_list_survives_a_restart(void);
static void test_order_and_removal(void);
static void test_full_list(void);
static void test_second_reading(void);
static void test_busy_tuners(void);
static struct channel_scan_reading read_with(const struct freetvboxd_signal *answers, int count);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_list_survives_a_restart();
  test_order_and_removal();
  test_full_list();
  test_second_reading();
  test_busy_tuners();
  if (failures) return 1;
  printf("channel_scan_weak_test: ok\n");
  return 0;
}

static const char *list_path(void) {
  static char path[128];
  snprintf(path, sizeof path, "/tmp/channel-scan-weak-test-%d.txt", (int)getpid());
  return path;
}

static struct channel_scan_reading weak_reading(int strength, int errors) {
  return (struct channel_scan_reading){1, 1, strength, errors};
}

static void test_list_survives_a_restart(void) {
  const char *test = "restart";
  unlink(list_path());
  weak_groups_load(list_path());
  const struct channel_scan_reading sbs = weak_reading(38, 212);
  weak_groups_note(536500000, &sbs, 0, NOW);
  weak_groups_name(536500000, "SBS", "SBS, SBS\tViceland, NITV", 4);
  weak_groups_load(list_path());
  struct ui_weak_group group;
  expect(weak_groups_find(536500000, &group), test, "the group is in the file");
  expect(!strcmp(group.name, "SBS") && !strcmp(group.names, "SBS, SBS Viceland, NITV"), test,
    "a tab in a name does not break the file");
  expect(group.strength_percent == 38 && group.errors == 212 && group.channels == 4 &&
    group.checked_at == NOW && !group.checked_again, test, "the reading is in the file");
  const struct channel_scan_reading again = weak_reading(41, 7);
  weak_groups_note(536500000, &again, 1, NOW + 60);
  weak_groups_load(list_path());
  weak_groups_find(536500000, &group);
  expect(group.checked_again && group.strength_percent == 41 && !strcmp(group.name, "SBS"), test,
    "a new reading keeps the names");
  unlink(list_path());
}

static void test_order_and_removal(void) {
  const char *test = "order";
  weak_groups_load(list_path());
  const struct channel_scan_reading weak = weak_reading(20, 0);
  weak_groups_note(557500000, &weak, 0, NOW);
  weak_groups_note(536500000, &weak, 0, NOW);
  struct ui_weak_group groups[UI_WEAK_GROUPS];
  expect(weak_groups_copy(groups, UI_WEAK_GROUPS) == 2 && groups[0].frequency_hz == 536500000,
    test, "lowest frequency first");
  weak_groups_remove(536500000);
  weak_groups_remove(1);
  weak_groups_load(list_path());
  expect(weak_groups_copy(groups, UI_WEAK_GROUPS) == 1 && groups[0].frequency_hz == 557500000,
    test, "a removed group stays removed");
  unlink(list_path());
}

static void test_full_list(void) {
  const char *test = "full";
  weak_groups_load(list_path());
  const struct channel_scan_reading weak = weak_reading(20, 0);
  for (unsigned i = 0; i < UI_WEAK_GROUPS + 4; i++) {
    weak_groups_note(500000000 - i * 1000000, &weak, 0, NOW);
  }
  struct ui_weak_group groups[UI_WEAK_GROUPS];
  expect(weak_groups_copy(groups, UI_WEAK_GROUPS) == UI_WEAK_GROUPS, test, "the limit holds");
  unlink(list_path());
}

static void test_second_reading(void) {
  const char *test = "second reading";
  static const struct freetvboxd_signal burst[] = {
    {FREETVBOXD_SIGNAL_LOCKED, 94, 56}, {FREETVBOXD_SIGNAL_LOCKED, 94, 0},
  };
  static const struct freetvboxd_signal weak_twice[] = {
    {FREETVBOXD_SIGNAL_LOCKED, 38, 6}, {FREETVBOXD_SIGNAL_LOCKED, 39, 9},
  };
  static const struct freetvboxd_signal unreadable[] = {
    {FREETVBOXD_SIGNAL_LOCKED, 94, FREETVBOXD_SIGNAL_UNREADABLE},
    {FREETVBOXD_SIGNAL_LOCKED, 94, FREETVBOXD_SIGNAL_UNREADABLE},
  };
  static const struct freetvboxd_signal strong[] = {{FREETVBOXD_SIGNAL_LOCKED, 94, 0}};
  static const struct freetvboxd_signal nothing[] = {{FREETVBOXD_SIGNAL_NO_LOCK, 12, 0}};
  struct channel_scan_reading reading = read_with(burst, 2);
  expect(!channel_scan_weak(&reading) && checks == 2, test, "one burst of errors is forgiven");
  reading = read_with(weak_twice, 2);
  expect(channel_scan_weak(&reading) && reading.errors == 6, test, "weak twice is weak");
  reading = read_with(unreadable, 2);
  expect(channel_scan_weak(&reading), test, "a stream that cannot be read is weak");
  reading = read_with(strong, 1);
  expect(!channel_scan_weak(&reading) && checks == 1, test, "a strong group is read once");
  reading = read_with(nothing, 1);
  expect(reading.tuner_found && !reading.locked && checks == 1, test, "no lock is read once");
}

static void test_busy_tuners(void) {
  const char *test = "busy tuners";
  static const struct freetvboxd_signal freed[] = {
    {FREETVBOXD_SIGNAL_NO_TUNER, 0, 0}, {FREETVBOXD_SIGNAL_LOCKED, 94, 0},
  };
  static const struct freetvboxd_signal taken_back[] = {
    {FREETVBOXD_SIGNAL_LOCKED, 94, 56}, {FREETVBOXD_SIGNAL_NO_TUNER, 0, 0},
    {FREETVBOXD_SIGNAL_NO_TUNER, 0, 0},
  };
  static const struct freetvboxd_signal busy[] = {
    {FREETVBOXD_SIGNAL_NO_TUNER, 0, 0}, {FREETVBOXD_SIGNAL_NO_TUNER, 0, 0},
  };
  struct channel_scan_reading reading = read_with(freed, 2);
  expect(reading.locked && checks == 2, test, "the check waits for a tuner");
  expect(channel_scan_finding(&reading) == CHANNEL_SCAN_SIGNAL, test, "and finds the signal");
  reading = read_with(taken_back, 3);
  expect(channel_scan_finding(&reading) == CHANNEL_SCAN_UNCHECKED, test,
    "a tuner taken back before the second reading leaves the group unchecked");
  reading = read_with(busy, 2);
  expect(channel_scan_finding(&reading) == CHANNEL_SCAN_UNCHECKED, test,
    "busy tuners leave the frequency unchecked, not without a signal");
  expect(!reading.tuner_found && !channel_scan_weak(&reading), test,
    "no free tuner is not a weak signal");
}

static struct channel_scan_reading read_with(const struct freetvboxd_signal *answers, int count) {
  const struct channel_scan_tuning tuning = {536500000, 7};
  signals = answers;
  signal_count = count;
  checks = 0;
  return channel_scan_read_signal(&tuning);
}

struct freetvboxd_signal freetvboxd_check_signal(uint32_t frequency_hz, uint32_t bandwidth_mhz) {
  (void)frequency_hz;
  (void)bandwidth_mhz;
  const int at = checks < signal_count ? checks : signal_count - 1;
  checks++;
  return signals[at];
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "channel_scan_weak_test %s: %s\n", test, what);
  failures++;
}
