#include "cancel_recording.h"
#include "fake_tvheadend.h"

#define SAVE "/api/idnode/save"
#define DELETE "/api/idnode/delete"

static void test_scheduled_entry_is_removed(void);
static void test_series_entry_stays_off(void);
static void test_series_does_not_book_a_one_off_again(void);
static void test_words_rule_does_not_book_a_one_off_again(void);
static void test_other_rules_do_not_keep_the_entry(void);
static void test_an_unknown_pattern_keeps_the_entry_off(void);
static void test_running_recording_is_left_alone(void);
static void test_start_during_the_cancel_keeps_the_file(void);
static void test_no_answer(void);
static void test_entry_that_is_gone(void);
static void test_forty_cancels_beside_a_recording(void);
static void set_rule(const char *name, const char *comment, int books);
static void set_pattern(const char *pattern);
static enum cancel_result cancel(const char *uuid);

int main(void) {
  test_scheduled_entry_is_removed();
  test_series_entry_stays_off();
  test_series_does_not_book_a_one_off_again();
  test_words_rule_does_not_book_a_one_off_again();
  test_other_rules_do_not_keep_the_entry();
  test_an_unknown_pattern_keeps_the_entry_off();
  test_running_recording_is_left_alone();
  test_start_during_the_cancel_keeps_the_file();
  test_no_answer();
  test_entry_that_is_gone();
  test_forty_cancels_beside_a_recording();
  return fake_finish("cancel_recording_test");
}

static void test_scheduled_entry_is_removed(void) {
  fake_reset();
  struct fake_entry *entry = fake_add("aa01", 0, FAKE_SCHEDULED);
  expect(cancel("aa01") == CANCEL_DONE, "a manual entry is cancelled");
  expect(entry->state == FAKE_FREED && !fake_crashes, "it is removed without a crash");
  entry = fake_add("aa02", 7, FAKE_SCHEDULED);
  expect(cancel("aa02") == CANCEL_DONE && entry->state == FAKE_FREED, "so is a guide entry");
}

static void test_series_entry_stays_off(void) {
  fake_reset();
  set_rule("Harbour Patrol", "freetvbox", 7);
  struct fake_entry *entry = fake_add("aa01", 7, FAKE_SCHEDULED);
  snprintf(entry->autorec, sizeof entry->autorec, "%s", fake_rule.uuid);
  expect(cancel("aa01") == CANCEL_DONE, "a series episode is cancelled");
  fake_reschedule();
  expect(entry->state == FAKE_SCHEDULED && entry->off && fake_entry_count == 1,
    "it stays off, so the series cannot book it again");
}

static void test_series_does_not_book_a_one_off_again(void) {
  static const char *const titles[] = {"Harbour Patrol", "harbour patrol: Special",
    "Harbour Patrol (R)"};
  for (int i = 0; i < 3; i++) {
    fake_reset();
    set_rule("Harbour Patrol", "freetvbox", 7);
    struct fake_entry *entry = fake_add("aa01", 7, FAKE_SCHEDULED);
    snprintf(entry->title, sizeof entry->title, "%s", titles[i]);
    expect(cancel("aa01") == CANCEL_DONE, titles[i]);
    fake_reschedule();
    expect(fake_entry_count == 1 && entry->off, "a one-off inside a series is not booked again");
  }
}

static void test_words_rule_does_not_book_a_one_off_again(void) {
  fake_reset();
  set_rule("Title has \xe2\x80\x9cpatrol\xe2\x80\x9d", "freetvbox watch words", 7);
  set_pattern("\\bpatrol\\b");
  struct fake_entry *entry = fake_add("aa01", 7, FAKE_SCHEDULED);
  expect(cancel("aa01") == CANCEL_DONE, "a one-off that matches a word");
  fake_reschedule();
  expect(fake_entry_count == 1 && entry->off, "is not booked again");
  fake_reset();
  set_rule("Title has \xe2\x80\x9c" "comet\xe2\x80\x9d", "freetvbox watch words", 0);
  set_pattern("\\bcomet\\b");
  entry = fake_add("aa01", 7, FAKE_SCHEDULED);
  expect(cancel("aa01") == CANCEL_DONE && entry->state == FAKE_FREED, "another word does not match");
}

static void test_other_rules_do_not_keep_the_entry(void) {
  fake_reset();
  set_rule("Harbour", "freetvbox", 0);
  struct fake_entry *entry = fake_add("aa01", 7, FAKE_SCHEDULED);
  cancel("aa01");
  expect(entry->state == FAKE_FREED, "the start of a longer name is another show");
  set_rule("Harbour Patrol", "freetvbox", 0);
  fake_rule.off = 1;
  entry = fake_add("aa02", 7, FAKE_SCHEDULED);
  cancel("aa02");
  expect(entry->state == FAKE_FREED, "a paused series books nothing");
}

static void test_an_unknown_pattern_keeps_the_entry_off(void) {
  static const char *const comments[] = {"", "freetvbox watch words"};
  for (int i = 0; i < 2; i++) {
    fake_reset();
    set_rule("Boats", comments[i], 7);
    set_pattern("(Harbour|Port) .*");
    struct fake_entry *entry = fake_add("aa01", 7, FAKE_SCHEDULED);
    expect(cancel("aa01") == CANCEL_DONE, "a rule with its own pattern");
    fake_reschedule();
    expect(fake_entry_count == 1 && entry->off, "does not book the programme again");
  }
  fake_reset();
  set_rule("Dr. Who (new)", "freetvbox", 0);
  set_pattern("^Dr\\. Who \\(new\\)( ?[-:(].*)?$");
  struct fake_entry *entry = fake_add("aa01", 7, FAKE_SCHEDULED);
  expect(cancel("aa01") == CANCEL_DONE && entry->state == FAKE_FREED, "an escaped name is read");
}

static void test_running_recording_is_left_alone(void) {
  fake_reset();
  struct fake_entry *entry = fake_add("aa01", 7, FAKE_RECORDING);
  expect(cancel("aa01") == CANCEL_ALREADY_RECORDING, "a running recording is reported");
  expect(entry->state == FAKE_RECORDING && !fake_posts, "nothing is sent");
}

static void test_start_during_the_cancel_keeps_the_file(void) {
  fake_reset();
  struct fake_entry *entry = fake_add("aa01", 7, FAKE_SCHEDULED);
  fake_starts_before = SAVE;
  expect(cancel("aa01") == CANCEL_DONE, "it starts after the read");
  expect(entry->state == FAKE_ENDED && entry->has_file, "it stops and keeps its file");
  fake_reset();
  entry = fake_add("aa01", 7, FAKE_SCHEDULED);
  fake_starts_before = DELETE;
  expect(cancel("aa01") == CANCEL_DONE, "its start time comes before the delete");
  expect(!fake_lost_files, "an entry that is off does not record");
}

static void test_no_answer(void) {
  fake_reset();
  struct fake_entry *entry = fake_add("aa01", 0, FAKE_SCHEDULED);
  fake_down_after = 0;
  expect(cancel("aa01") == CANCEL_FAILED && !fake_posts, "no list, no change");
  fake_down_after = 1;
  expect(cancel("aa01") == CANCEL_DONE && !fake_deletes, "no second list, no delete");
  expect(entry->off, "the entry is off");
  fake_reset();
  entry = fake_add("aa01", 0, FAKE_SCHEDULED);
  fake_refused_path = SAVE;
  expect(cancel("aa01") == CANCEL_FAILED && !fake_deletes, "a refused save is a failure");
  fake_refused_path = NULL;
  fake_ignored_path = SAVE;
  expect(cancel("aa01") == CANCEL_FAILED && !fake_deletes, "a save with no effect is a failure");
  fake_ignored_path = NULL;
  fake_refused_path = DELETE;
  expect(cancel("aa01") == CANCEL_DONE && entry->off, "a refused delete leaves it off");
  fake_reset();
  entry = fake_add("aa01", 7, FAKE_SCHEDULED);
  fake_down_after = 2;
  expect(cancel("aa01") == CANCEL_DONE && !fake_deletes && entry->off,
    "no list of rules leaves it off");
}

static void test_entry_that_is_gone(void) {
  fake_reset();
  expect(cancel("aa01") == CANCEL_GONE && !fake_posts, "an entry that is gone");
}

static void test_forty_cancels_beside_a_recording(void) {
  fake_reset();
  struct fake_entry *running = fake_add("ffff", 1, FAKE_RECORDING);
  for (int i = 0; i < 40; i++) {
    char uuid[40];
    snprintf(uuid, sizeof uuid, "a%03d", i);
    struct fake_entry *entry = fake_add(uuid, (unsigned)(100 + i), FAKE_SCHEDULED);
    expect(cancel(uuid) == CANCEL_DONE && entry->state == FAKE_FREED, uuid);
  }
  expect(running->state == FAKE_RECORDING && !fake_crashes && !fake_lost_files,
    "the recording goes on");
}

static void set_rule(const char *name, const char *comment, int books) {
  snprintf(fake_rule.uuid, sizeof fake_rule.uuid, "eeee");
  snprintf(fake_rule.name, sizeof fake_rule.name, "%s", name);
  snprintf(fake_rule.comment, sizeof fake_rule.comment, "%s", comment);
  snprintf(fake_rule.pattern, sizeof fake_rule.pattern, "^%s( ?[-:(].*)?$", name);
  fake_rule.books = books;
}

static void set_pattern(const char *pattern) {
  snprintf(fake_rule.pattern, sizeof fake_rule.pattern, "%s", pattern);
}

static enum cancel_result cancel(const char *uuid) {
  const struct cancel_port port = {tvh_get_json, tvh_post_form};
  return cancel_recording(&port, uuid);
}
