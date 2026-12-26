#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "reminders.h"

#define EIGHT_THIRTY 1797150600

static int failures;
static char path[256];

static void test_adds_once_and_saves(void);
static void test_survives_restart(void);
static void test_cancels(void);
static void test_matches_new_event_id(void);
static void test_shows_at_start(void);
static void test_waits_while_hidden(void);
static void test_drops_missed(void);
static void test_skips_malformed_lines(void);
static void test_cleans_tabs(void);
static void test_limit(void);
static struct ui_reminder reminder(const char *title, int number, int64_t start, uint32_t id);
static void write_file(const char *text);
static void read_file(char *out, size_t size);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/reminders-%d.txt", (int)getpid());
  test_adds_once_and_saves();
  test_survives_restart();
  test_cancels();
  test_matches_new_event_id();
  test_shows_at_start();
  test_waits_while_hidden();
  test_drops_missed();
  test_skips_malformed_lines();
  test_cleans_tabs();
  test_limit();
  unlink(path);
  if (failures) {
    fprintf(stderr, "reminders_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("reminders_test: ok\n");
  return 0;
}

static void test_adds_once_and_saves(void) {
  const char *test = "add";
  unlink(path);
  reminders_load(path);
  const unsigned before = reminders_generation();
  const struct ui_reminder masterchef = reminder("MasterChef", 10, EIGHT_THIRTY, 77);
  expect(!reminders_add(&masterchef), test, "added");
  expect(!reminders_add(&masterchef), test, "second add is fine");
  expect(reminders_count() == 1, test, "kept once");
  expect(reminders_generation() != before, test, "generation moved");
  char saved[512];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "1797150600\t1797154200\t10\t77\tuuid-10\t10 Peach\tMasterChef\n"), test,
    "file line");
  char temporary[300];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  expect(access(temporary, F_OK) != 0, test, "no temporary file left");
}

static void test_survives_restart(void) {
  const char *test = "restart";
  unlink(path);
  reminders_load(path);
  const struct ui_reminder late = reminder("Gruen", 2, EIGHT_THIRTY + 3600, 5);
  const struct ui_reminder early = reminder("MasterChef", 10, EIGHT_THIRTY, 7);
  reminders_add(&late);
  reminders_add(&early);
  reminders_load(path);
  struct ui_reminder copied[UI_REMINDER_LIMIT];
  expect(reminders_copy(copied, UI_REMINDER_LIMIT) == 2, test, "both read back");
  expect(!strcmp(copied[0].title, "MasterChef") && !strcmp(copied[1].title, "Gruen"), test,
    "sorted by start");
  expect(!strcmp(copied[1].channel, "2 Peach") && copied[1].event_id == 5, test, "fields kept");
}

static void test_cancels(void) {
  const char *test = "cancel";
  unlink(path);
  reminders_load(path);
  const struct ui_reminder masterchef = reminder("MasterChef", 10, EIGHT_THIRTY, 7);
  reminders_add(&masterchef);
  expect(!reminders_cancel(&masterchef), test, "cancelled");
  expect(reminders_count() == 0, test, "none left");
  char saved[64];
  read_file(saved, sizeof saved);
  expect(!saved[0], test, "file empty");
}

static void test_matches_new_event_id(void) {
  const char *test = "new event id";
  unlink(path);
  reminders_load(path);
  const struct ui_reminder first = reminder("MasterChef", 10, EIGHT_THIRTY, 7);
  struct ui_reminder reloaded = reminder("MasterChef", 11, EIGHT_THIRTY, 9001);
  reminders_add(&first);
  expect(reminders_same(&first, &reloaded), test, "same channel UUID, start and title");
  reloaded.channel_uuid[0] = 0;
  expect(!reminders_same(&first, &reloaded), test, "without UUID, the number must match");
  reloaded.channel_number = 10;
  expect(reminders_same(&first, &reloaded), test, "number match");
  reloaded.start += 60;
  expect(!reminders_same(&first, &reloaded), test, "different start");
}

static void test_shows_at_start(void) {
  const char *test = "due";
  unlink(path);
  reminders_load(path);
  const struct ui_reminder masterchef = reminder("MasterChef", 10, EIGHT_THIRTY, 7);
  reminders_add(&masterchef);
  struct ui_reminder due;
  expect(!reminders_take_due(EIGHT_THIRTY - 1, 1, &due), test, "not before the start");
  expect(reminders_take_due(EIGHT_THIRTY, 1, &due), test, "at the start");
  expect(!strcmp(due.title, "MasterChef"), test, "the programme");
  expect(reminders_count() == 0, test, "shown once");
  reminders_load(path);
  expect(reminders_count() == 0, test, "gone after restart");
}

static void test_waits_while_hidden(void) {
  const char *test = "hidden";
  unlink(path);
  reminders_load(path);
  const struct ui_reminder masterchef = reminder("MasterChef", 10, EIGHT_THIRTY, 7);
  reminders_add(&masterchef);
  struct ui_reminder due;
  expect(!reminders_take_due(EIGHT_THIRTY + 60, 0, &due), test, "standby shows nothing");
  expect(reminders_count() == 1, test, "kept for the grace time");
  expect(reminders_take_due(EIGHT_THIRTY + 120, 1, &due), test, "shown after waking");
}

static void test_drops_missed(void) {
  const char *test = "missed";
  unlink(path);
  reminders_load(path);
  const struct ui_reminder masterchef = reminder("MasterChef", 10, EIGHT_THIRTY, 7);
  struct ui_reminder short_one = reminder("News", 2, EIGHT_THIRTY, 8);
  short_one.stop = EIGHT_THIRTY + 120;
  reminders_add(&masterchef);
  reminders_add(&short_one);
  struct ui_reminder due;
  expect(!reminders_take_due(EIGHT_THIRTY + 150, 0, &due), test, "nothing shown");
  expect(reminders_count() == 1, test, "finished programme dropped");
  expect(!reminders_take_due(EIGHT_THIRTY + REMINDER_GRACE_SECONDS, 1, &due), test,
    "too late to show");
  expect(reminders_count() == 0, test, "late reminder dropped");
}

static void test_skips_malformed_lines(void) {
  const char *test = "malformed";
  write_file("1797150600\t1797154200\t10\t7\tuuid\t10 Peach\tMasterChef\n"
    "nonsense\n"
    "1797150600\t1797150000\t10\t7\tuuid\t10 Peach\tStops first\n"
    "1797150600\t1797154200\t10\t7\tuuid\t10 Peach\t\n"
    "1797150600\t1797154200\tten\t7\tuuid\t10 Peach\tBad number\n"
    "1797150600\t1797154200\t10\t7\tuuid\t10 Peach\tExtra\tfield\n");
  reminders_load(path);
  expect(reminders_count() == 1, test, "one good line");
}

static void test_cleans_tabs(void) {
  const char *test = "tabs";
  unlink(path);
  reminders_load(path);
  const struct ui_reminder tabbed = reminder("Q\tand\nA", 2, EIGHT_THIRTY, 1);
  reminders_add(&tabbed);
  reminders_load(path);
  struct ui_reminder copied[1];
  reminders_copy(copied, 1);
  expect(reminders_count() == 1 && !strcmp(copied[0].title, "Q and A"), test, "title cleaned");
}

static void test_limit(void) {
  const char *test = "limit";
  unlink(path);
  reminders_load(path);
  for (int i = 0; i < UI_REMINDER_LIMIT; i++) {
    const struct ui_reminder entry = reminder("Show", 2, EIGHT_THIRTY + i * 3600, (uint32_t)i);
    reminders_add(&entry);
  }
  const struct ui_reminder extra = reminder("Show", 2, EIGHT_THIRTY - 3600, 999);
  expect(reminders_add(&extra) == 1, test, "full list refuses");
  expect(reminders_count() == UI_REMINDER_LIMIT, test, "count kept");
}

static struct ui_reminder reminder(const char *title, int number, int64_t start, uint32_t id) {
  struct ui_reminder made;
  memset(&made, 0, sizeof made);
  made.start = start;
  made.stop = start + 3600;
  made.channel_number = number;
  made.event_id = id;
  snprintf(made.channel_uuid, sizeof made.channel_uuid, "uuid-%d", number == 11 ? 10 : number);
  snprintf(made.channel, sizeof made.channel, "%d Peach", number);
  snprintf(made.title, sizeof made.title, "%s", title);
  return made;
}

static void write_file(const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void read_file(char *out, size_t size) {
  out[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  const size_t got = fread(out, 1, size - 1, file);
  out[got] = 0;
  fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "reminders_test %s: %s\n", test, what);
  failures++;
}
