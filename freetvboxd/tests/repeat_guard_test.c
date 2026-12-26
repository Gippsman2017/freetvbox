#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "late_recordings.h"
#include "recording_state.h"
#include "schedule.h"
#include "settings.h"
#include "stopped_episodes.h"
#include "tvh.h"

#define ENTRY_LIMIT 12
#define HALF_HOUR 1800
#define HOUR 3600
#define DAY 86400
#define TEXT_SIZE 128
#define WARM_UP_SECONDS 30
#define WAIT_STEPS 6000
#define WAIT_STEP_US 10000

enum state { SCHEDULED, RECORDING, STOPPED, ABORTED, REMOVED, FINISHED, FAILED };

struct entry {
  char uuid[40];
  char channel[40];
  char uri[TEXT_SIZE];
  char autorec[40];
  int64_t start;
  int64_t stop;
  int enabled;
  int data_errors;
  int64_t created;
  int broadcast;
  int stop_extra;
  enum state state;
};

struct tvheadend {
  struct entry entries[ENTRY_LIMIT];
  int count;
  char rule_comment[TEXT_SIZE];
  int rule_record;
  int removals;
  int removals_of_running;
  int follows_late;
  int event_on;
  int networks;
  int note_during_read;
  int skips_seen[4];
  int64_t last_wait;
  char asked_channel[8];
  int64_t asked_start;
  char told[40];
};

static struct tvheadend *tvheadend;
static int failures;
static int64_t now;

static atomic_int idle_waits;

int __real_pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *lock,
  const struct timespec *until);
int __wrap_pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *lock,
  const struct timespec *until);
static void test_stopped_airing_stays_stopped(void);
static void test_cancelled_airing_stays_cancelled(void);
static void test_a_skip_is_checked_again_soon(void);
static void test_started_repeat_stops_when_freetvboxd_starts(void);
static void test_removals_are_spaced(void);
static void test_running_recording_survives_a_restart(void);
static void test_record_repeats_leaves_repeats_alone(void);
static void test_old_stops_expire(void);
static void test_late_recording_continues_when_followed(void);
static void test_late_recording_stops_when_not_followed(void);
static void test_a_start_in_the_middle_follows_a_late_end(void);
static void test_a_late_end_takes_no_booked_tuner(void);
static void test_a_new_entry_counts_before_the_next_check(void);
static void add_five_quickly(void);
static int skips_for(const char *channel);
static void note_new(const char *channel, const char *uuid);
static void test_a_cancelled_clash_stays_off(void);
static void cancel_from_the_web(void);
static void test_the_told_skip_is_the_real_skip(void);
static void check_told_skip(const char *channel, int start_after, const char *loser);
static void ask_about_new(void);
static void test_damaged_episode_records_again_but_not_for_ever(void);
static void test_too_many_errors_still_show(void);
static void finish_damaged(const char *uuid, int errors);
static void reset(const char *rule_comment);
static struct entry *add(const char *uuid, const char *uri, int64_t start, enum state state);
static void unclean_reboot(void);
static void run_freetvboxd(void (*during)(void));
static void nothing(void);
static void stop_first(void);
static void cancel_first(void);
static void remove_twice(void);
static int settle(void);
static struct entry *entry_named(const char *uuid);
static int listed_in(const char *path, enum state state);
static void write_text(const char *name, const char *text);
static void read_text(const char *name, char *text, size_t size);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  tvheadend = mmap(NULL, sizeof *tvheadend, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
  if (tvheadend == MAP_FAILED) return 1;
  now = (int64_t)time(NULL);
  test_stopped_airing_stays_stopped();
  test_cancelled_airing_stays_cancelled();
  test_a_skip_is_checked_again_soon();
  test_started_repeat_stops_when_freetvboxd_starts();
  test_removals_are_spaced();
  test_running_recording_survives_a_restart();
  test_record_repeats_leaves_repeats_alone();
  test_old_stops_expire();
  test_late_recording_continues_when_followed();
  test_late_recording_stops_when_not_followed();
  test_a_start_in_the_middle_follows_a_late_end();
  test_a_late_end_takes_no_booked_tuner();
  test_a_new_entry_counts_before_the_next_check();
  test_a_cancelled_clash_stays_off();
  test_the_told_skip_is_the_real_skip();
  test_damaged_episode_records_again_but_not_for_ever();
  test_too_many_errors_still_show();
  if (failures) {
    fprintf(stderr, "repeat_guard_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("repeat_guard_test: ok\n");
  return 0;
}

static void test_stopped_airing_stays_stopped(void) {
  const char *test = "user stop";
  reset("freetvbox");
  add("a1", "crid://abc/1", now - 600, RECORDING);
  run_freetvboxd(stop_first);
  expect(entry_named("a1")->state == STOPPED, test, "the stop reaches TVHeadend");
  run_freetvboxd(nothing);
  expect(entry_named("a1")->state == STOPPED, test, "a freetvboxd restart leaves it stopped");
  unclean_reboot();
  add("a2", "crid://abc/1", now - 599, RECORDING);
  add("a3", "crid://abc/1", now + 2 * HOUR, SCHEDULED);
  struct entry *twin = add("a4", "crid://abc/1", now - 600, RECORDING);
  snprintf(twin->channel, sizeof twin->channel, "c2");
  run_freetvboxd(nothing);
  expect(entry_named("a2")->state == ABORTED, test, "a reboot does not record the airing again");
  expect(twin->state == ABORTED, test, "nor its SD twin");
  expect(entry_named("a3")->enabled, test, "a later airing records");
  expect(entry_named("a1")->state == STOPPED && !tvheadend->removals, test, "the part stays");
  unclean_reboot();
  add("a5", "crid://abc/1", now - 600, RECORDING);
  run_freetvboxd(nothing);
  expect(entry_named("a5")->state == ABORTED, test, "a second reboot does not either");
}

static void test_cancelled_airing_stays_cancelled(void) {
  const char *test = "cancelled episode";
  reset("freetvbox");
  add("b1", "", now + HOUR, SCHEDULED);
  run_freetvboxd(cancel_first);
  expect(!entry_named("b1")->enabled, test, "the cancel turns it off");
  unclean_reboot();
  add("b2", "", now + HOUR + 1, SCHEDULED);
  add("b3", "", now + HOUR + DAY, SCHEDULED);
  struct entry *manual = add("b4", "", now + HOUR, SCHEDULED);
  manual->autorec[0] = 0;
  run_freetvboxd(nothing);
  expect(!entry_named("b2")->enabled, test, "a reboot does not bring it back");
  expect(entry_named("b3")->enabled, test, "the next episode records");
  expect(manual->enabled, test, "Record on the cancelled airing records");
}

static void test_a_skip_is_checked_again_soon(void) {
  const char *test = "check after a skip";
  reset("freetvbox");
  add("b1", "", now + HOUR, SCHEDULED);
  run_freetvboxd(nothing);
  expect(tvheadend->last_wait > 290, test, "no skip keeps the usual wait");
  run_freetvboxd(cancel_first);
  expect(!entry_named("b1")->enabled, test, "the skip turns it off");
  expect(tvheadend->last_wait > 0 && tvheadend->last_wait <= 45, test, "the first look is soon");
  expect(stopped_episodes_wait_after(44, 300) == 1, test, "the first look is at 45 seconds");
  expect(stopped_episodes_wait_after(45, 300) == 45, test, "the second look is at 90 seconds");
  expect(stopped_episodes_wait_after(90, 300) == 300, test, "the usual wait comes back");
  expect(stopped_episodes_wait_after(10, 3) == 3, test, "a shorter wait stays");
}

static void test_started_repeat_stops_when_freetvboxd_starts(void) {
  const char *test = "started repeat";
  reset("freetvbox");
  write_text("recorded-episodes.txt", "1700000000 abc/7\n");
  add("d1", "crid://abc/7", now - 60, RECORDING);
  add("d2", "crid://abc/8", now - 60, RECORDING);
  add("d3", "crid://abc/7", now + HOUR, SCHEDULED);
  run_freetvboxd(nothing);
  expect(entry_named("d1")->state == ABORTED, test, "the repeat stops at the first check");
  expect(entry_named("d2")->state == RECORDING, test, "a new episode goes on");
  expect(!entry_named("d3")->enabled, test, "a coming repeat is off before it starts");
  expect(!tvheadend->removals, test, "nothing is deleted while the programme is on");
  expect(tvheadend->rule_record == 0, test, "TVHeadend leaves repeats to freetvboxd");
}

static void test_removals_are_spaced(void) {
  const char *test = "removals";
  reset("freetvbox");
  char text[TEXT_SIZE];
  snprintf(text, sizeof text, "e1 %lld\ne2 %lld\ne3 %lld\n", (long long)now - 10,
    (long long)now - 10, (long long)now + HOUR);
  write_text("aborted-recordings.txt", text);
  add("e1", "crid://abc/7", now - HOUR, ABORTED);
  add("e2", "crid://abc/8", now - HOUR, ABORTED);
  add("e3", "crid://abc/9", now - 60, ABORTED);
  run_freetvboxd(remove_twice);
  expect(tvheadend->removals == 1, test, "two checks in a row delete one file");
  run_freetvboxd(nothing);
  expect(tvheadend->removals == 2, test, "a later check deletes the next");
  run_freetvboxd(nothing);
  expect(tvheadend->removals == 2 && entry_named("e3")->state == ABORTED, test,
    "a programme still on keeps its entry");
  expect(!tvheadend->removals_of_running, test, "no running recording is deleted");
}

static void test_running_recording_survives_a_restart(void) {
  const char *test = "running recording";
  reset("freetvbox");
  char text[TEXT_SIZE];
  snprintf(text, sizeof text, "%lld abc/1\n", (long long)now - 600);
  write_text("recorded-episodes.txt", text);
  add("f1", "crid://abc/1", now - 600, RECORDING);
  run_freetvboxd(nothing);
  expect(entry_named("f1")->state == RECORDING, test,
    "an episode recorded at the same time on another channel does not stop it");
}

static void test_record_repeats_leaves_repeats_alone(void) {
  const char *test = "skip off";
  reset("freetvbox repeats");
  write_text("recorded-episodes.txt", "1700000000 abc/7\n");
  add("g1", "crid://abc/7", now - 60, RECORDING);
  add("g2", "crid://abc/7", now + HOUR, SCHEDULED);
  run_freetvboxd(nothing);
  expect(entry_named("g1")->state == RECORDING && entry_named("g2")->enabled, test,
    "repeats record");
}

static void test_old_stops_expire(void) {
  const char *test = "expiry";
  reset("freetvbox");
  char text[TEXT_SIZE * 2];
  snprintf(text, sizeof text, "old c1 %lld abc/3\nx c1 %lld\n", (long long)now - 3 * DAY,
    (long long)now + DAY);
  write_text("stopped-episodes.txt", text);
  add("01", "crid://abc/4", now + DAY, SCHEDULED);
  add("02", "crid://abc/5", now + HOUR, SCHEDULED);
  run_freetvboxd(nothing);
  expect(!entry_named("01")->enabled, test, "a line with no episode ID still counts");
  entry_named("01")->state = REMOVED;
  run_freetvboxd(cancel_first);
  read_text("stopped-episodes.txt", text, sizeof text);
  expect(!strstr(text, "abc/3"), test, "a stop two days old leaves the file");
  expect(strstr(text, "02 c1") && strstr(text, "abc/5"), test, "the new cancel is saved");
}

static void test_late_recording_continues_when_followed(void) {
  const char *test = "late programme, on";
  reset("freetvbox");
  tvheadend->follows_late = 1;
  add("late", "", now - HALF_HOUR - 600, RECORDING);
  add("forgotten", "", now - HALF_HOUR - LATE_RECORDINGS_LONGEST_SECONDS, RECORDING);
  run_freetvboxd(nothing);
  expect(entry_named("late")->state == RECORDING, test, "ten minutes late still records");
  expect(entry_named("forgotten")->state == STOPPED, test, "ninety minutes late is stopped");
}

static void test_late_recording_stops_when_not_followed(void) {
  const char *test = "late programme, off";
  reset("freetvbox");
  add("late", "", now - HALF_HOUR - 600, RECORDING);
  add("running", "", now - 600, RECORDING);
  run_freetvboxd(nothing);
  expect(entry_named("late")->state == STOPPED, test, "a recording past its end is stopped");
  expect(entry_named("running")->state == RECORDING, test, "one before its end still records");
}

static void test_a_start_in_the_middle_follows_a_late_end(void) {
  const char *test = "start in the middle";
  reset("freetvbox");
  tvheadend->follows_late = 1;
  tvheadend->networks = 5;
  struct entry *middle = add("a1", "", now - HALF_HOUR + 30, RECORDING);
  middle->broadcast = 7;
  middle->created = now - 600;
  struct entry *booked = add("a2", "", now - HALF_HOUR + 30, RECORDING);
  booked->broadcast = 7;
  booked->created = now - DAY;
  tvheadend->event_on = 8;
  run_freetvboxd(nothing);
  expect(!middle->stop_extra, test, "the next programme is on, so the end stays");
  tvheadend->event_on = 0;
  run_freetvboxd(nothing);
  expect(!middle->stop_extra, test, "the guide has nothing, so the end stays");
  tvheadend->event_on = 7;
  run_freetvboxd(nothing);
  expect(middle->stop_extra >= 1, test, "the programme still runs, so the end moves");
  expect(!booked->stop_extra, test, "TVHeadend follows the recording that was booked before");
  middle->stop_extra = 0;
  tvheadend->follows_late = 0;
  run_freetvboxd(nothing);
  expect(!middle->stop_extra, test, "off leaves the end");
}

static void test_a_late_end_takes_no_booked_tuner(void) {
  const char *test = "back to back";
  static const char *const uuids[] = {"b2", "b3", "b4", "b5"};
  reset("freetvbox");
  tvheadend->follows_late = 1;
  tvheadend->networks = 5;
  tvheadend->event_on = 7;
  struct entry *middle = add("a1", "", now - HALF_HOUR + 30, RECORDING);
  middle->broadcast = 7;
  middle->created = now - 600;
  for (int i = 0; i < 4; i++) {
    struct entry *next = add(uuids[i], "", now + 30 + WARM_UP_SECONDS, SCHEDULED);
    snprintf(next->channel, sizeof next->channel, "c%d", i + 2);
  }
  run_freetvboxd(nothing);
  expect(!middle->stop_extra, test, "four other networks start at its end, so the end stays");
  for (int i = 0; i < 4; i++) expect(entry_named(uuids[i])->enabled, test, "each one records");
  snprintf(entry_named("b5")->channel, sizeof middle->channel, "c4");
  run_freetvboxd(nothing);
  expect(middle->stop_extra >= 1, test, "with a free tuner the end moves");
}

static void test_a_new_entry_counts_before_the_next_check(void) {
  const char *test = "two new entries in a second";
  reset("freetvbox");
  tvheadend->networks = 6;
  run_freetvboxd(add_five_quickly);
  expect(tvheadend->skips_seen[0] == 0, test, "four networks fit");
  expect(tvheadend->skips_seen[1] == 1, test, "the fifth clashes with entries not read yet");
  expect(tvheadend->skips_seen[2] == 1, test, "a check that began before keeps them");
  expect(tvheadend->skips_seen[3] == 0, test, "a later check drops an entry that is gone");
}

static void add_five_quickly(void) {
  static const char *const uuids[] = {"a1", "a2", "a3", "a4"};
  static const char *const channels[] = {"c1", "c2", "c3", "c4"};
  for (int i = 0; i < 3; i++) note_new(channels[i], uuids[i]);
  tvheadend->skips_seen[0] = skips_for("c4");
  note_new(channels[3], uuids[3]);
  tvheadend->skips_seen[1] = skips_for("c5");
  tvheadend->note_during_read = 1;
  schedule_refresh();
  settle();
  tvheadend->skips_seen[2] = skips_for("c5");
  schedule_refresh();
  settle();
  tvheadend->skips_seen[3] = skips_for("c5");
}

static int skips_for(const char *channel) {
  const struct schedule_added added = {channel, "New", now + HOUR, now + 2 * HOUR, 0};
  struct schedule_added_clash clash;
  return schedule_check_added(&added, &clash) ? clash.skip_count : -1;
}

static void note_new(const char *channel, const char *uuid) {
  const struct schedule_added added = {channel, "Noted", now + HOUR, now + 2 * HOUR, 0};
  schedule_note_added(&added, uuid);
}

static void test_a_cancelled_clash_stays_off(void) {
  const char *test = "cancelled clash";
  static const char *const names[] = {"c1", "c2", "c3", "c4", "c5"};
  for (int cancelled = 0; cancelled < 2; cancelled++) {
    reset("freetvbox");
    tvheadend->networks = 5;
    for (int i = 0; i < 5; i++) {
      struct entry *listed = add(names[i], "", now + HOUR, SCHEDULED);
      snprintf(listed->channel, sizeof listed->channel, "%s", names[i]);
      listed->autorec[0] = 0;
    }
    run_freetvboxd(cancelled ? cancel_from_the_web : nothing);
    expect(!entry_named("c5")->enabled, test, "the fifth network is skipped");
    entry_named("c1")->state = REMOVED;
    run_freetvboxd(nothing);
    expect(entry_named("c5")->enabled == !cancelled, test,
      "it records when the clash goes, but not after a cancel");
  }
}

static void cancel_from_the_web(void) {
  schedule_forget_clash("c5");
  settle();
}

static void test_the_told_skip_is_the_real_skip(void) {
  check_told_skip("c3", 0, "c5");
  check_told_skip("c5", 0, "c5");
  check_told_skip("c3", -600, "c5");
  check_told_skip("c5", -600, "c4");
  check_told_skip("c3", 10, "c3");
  check_told_skip("c3", 600, "c3");
}

static void check_told_skip(const char *channel, int start_after, const char *loser) {
  char test[TEXT_SIZE];
  snprintf(test, sizeof test, "new on %s, %d s after the others", channel, start_after);
  reset("freetvbox");
  tvheadend->networks = 5;
  for (int i = 1; i <= 5; i++) {
    char name[8];
    snprintf(name, sizeof name, "c%d", i);
    if (!strcmp(name, channel)) continue;
    struct entry *listed = add(name, "", now + HOUR, SCHEDULED);
    snprintf(listed->channel, sizeof listed->channel, "%s", name);
    listed->autorec[0] = 0;
  }
  snprintf(tvheadend->asked_channel, sizeof tvheadend->asked_channel, "%s", channel);
  tvheadend->asked_start = now + HOUR + start_after;
  run_freetvboxd(ask_about_new);
  const char *told = strcmp(tvheadend->told, SCHEDULE_ADDED_ID) ? tvheadend->told : channel;
  expect(!strcmp(told, loser), test, "the page names the recording that loses");
  struct entry *made = add(channel, "", tvheadend->asked_start, SCHEDULED);
  snprintf(made->channel, sizeof made->channel, "%s", channel);
  made->autorec[0] = 0;
  run_freetvboxd(nothing);
  for (int i = 0; i < tvheadend->count; i++) {
    const struct entry *entry = &tvheadend->entries[i];
    expect(entry->enabled == (strcmp(entry->uuid, loser) != 0), test, "and the recorder skips that one");
  }
}

static void ask_about_new(void) {
  const struct schedule_added added = {tvheadend->asked_channel, "New", tvheadend->asked_start,
    tvheadend->asked_start + HALF_HOUR, 0};
  struct schedule_added_clash clash;
  const int known = schedule_check_added(&added, &clash) && clash.skip_count == 1;
  snprintf(tvheadend->told, sizeof tvheadend->told, "%s", known ? clash.skips[0].uuid : "none");
}

static void test_damaged_episode_records_again_but_not_for_ever(void) {
  const char *test = "damaged episode";
  reset("freetvbox");
  add("a1", "crid://abc/1", now - 1200, RECORDING);
  struct entry *twin = add("a2", "crid://abc/1", now - 1100, SCHEDULED);
  snprintf(twin->channel, sizeof twin->channel, "c2");
  add("b1", "crid://abc/1", now + HOUR, SCHEDULED);
  add("c1", "crid://abc/1", now + 2 * HOUR, SCHEDULED);
  add("d1", "crid://abc/1", now + 3 * HOUR, SCHEDULED);
  struct entry *manual = add("e1", "crid://abc/1", now + 4 * HOUR, SCHEDULED);
  manual->autorec[0] = 0;
  run_freetvboxd(nothing);
  expect(!entry_named("b1")->enabled && !entry_named("d1")->enabled, test,
    "repeats wait while the first airing records");
  finish_damaged("a1", 5000);
  run_freetvboxd(nothing);
  expect(!twin->enabled, test, "an airing that runs beside it does not start");
  expect(entry_named("b1")->enabled, test, "the next airing turns back on");
  expect(!entry_named("c1")->enabled, test, "only one airing at a time");
  finish_damaged("b1", 5000);
  run_freetvboxd(nothing);
  run_freetvboxd(nothing);
  expect(entry_named("c1")->enabled && !entry_named("d1")->enabled, test, "the third airing");
  finish_damaged("c1", 5000);
  entry_named("a1")->state = REMOVED;
  run_freetvboxd(nothing);
  unclean_reboot();
  add("d2", "crid://abc/1", now + 3 * HOUR, SCHEDULED);
  run_freetvboxd(nothing);
  expect(!entry_named("d2")->enabled, test, "three damaged recordings are enough");
  expect(manual->enabled, test, "Record always records");
}

static void test_too_many_errors_still_show(void) {
  const char *test = "too many errors";
  reset("freetvbox");
  add("a1", "crid://abc/1", now - 2 * HOUR, FAILED)->data_errors = 20000;
  add("a2", "crid://abc/2", now - 2 * HOUR, FAILED)->data_errors = 0;
  add("a3", "crid://abc/3", now - 2 * HOUR, FAILED)->data_errors = 20000;
  write_text("alpine/a1.ts", "a");
  write_text("alpine/a2.ts", "a");
  write_text("alpine/a3.ts", "a");
  run_freetvboxd(nothing);
  expect(entry_named("a1")->state == FINISHED, test, "a file full of errors joins the list");
  expect(entry_named("a3")->state == FAILED, test, "one at each check");
  entry_named("a1")->state = FAILED;
  run_freetvboxd(nothing);
  run_freetvboxd(nothing);
  expect(entry_named("a3")->state == FINISHED, test, "the next check takes the next one");
  expect(entry_named("a1")->state == FAILED, test, "never the same one twice");
  expect(entry_named("a2")->state == FAILED, test, "a recording that failed for another reason stays");
}

static void finish_damaged(const char *uuid, int errors) {
  entry_named(uuid)->data_errors = errors;
  entry_named(uuid)->state = FINISHED;
}

static void reset(const char *rule_comment) {
  memset(tvheadend, 0, sizeof *tvheadend);
  snprintf(tvheadend->rule_comment, sizeof tvheadend->rule_comment, "%s", rule_comment);
  tvheadend->rule_record = 14;
  mkdir(DATA_FOLDER, 0755);
  mkdir(DATA_FOLDER "/alpine", 0755);
  static const char *const names[] = {"stopped-episodes.txt", "aborted-recordings.txt",
    "recorded-episodes.txt", "clash-skips.txt", "recording-priority.txt",
    "shown-recordings.txt", "alpine/a1.ts", "alpine/a2.ts", "alpine/a3.ts"};
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    char path[TEXT_SIZE * 2];
    snprintf(path, sizeof path, "%s/%s", DATA_FOLDER, names[i]);
    unlink(path);
  }
}

static struct entry *add(const char *uuid, const char *uri, int64_t start, enum state state) {
  struct entry *entry = &tvheadend->entries[tvheadend->count++];
  snprintf(entry->uuid, sizeof entry->uuid, "%s", uuid);
  snprintf(entry->channel, sizeof entry->channel, "c1");
  snprintf(entry->uri, sizeof entry->uri, "%s", uri);
  snprintf(entry->autorec, sizeof entry->autorec, "aa");
  entry->start = start;
  entry->stop = start + HALF_HOUR;
  entry->enabled = 1;
  entry->state = state;
  return entry;
}

static void unclean_reboot(void) {
  for (int i = 0; i < tvheadend->count; i++) {
    struct entry *entry = &tvheadend->entries[i];
    if (entry->state == SCHEDULED && entry->autorec[0]) entry->state = REMOVED;
  }
}

static void run_freetvboxd(void (*during)(void)) {
  fflush(NULL);
  const pid_t child = fork();
  if (!child) {
    freopen("/dev/null", "w", stdout);
    const int started = !schedule_start() && settle();
    if (started) during();
    _exit(!started);
  }
  int status = 1;
  waitpid(child, &status, 0);
  expect(status == 0, "freetvboxd", "the schedule check ran");
}

static void nothing(void) {
}

static void stop_first(void) {
  schedule_request(UI_SCHEDULE_STOP, tvheadend->entries[0].uuid);
  settle();
}

static void cancel_first(void) {
  for (int i = 0; i < tvheadend->count; i++) {
    if (tvheadend->entries[i].state != SCHEDULED) continue;
    schedule_request(UI_SCHEDULE_CANCEL, tvheadend->entries[i].uuid);
    break;
  }
  settle();
}

static void remove_twice(void) {
  stopped_episodes_remove_aborted();
  stopped_episodes_remove_aborted();
}

static int settle(void) {
  static int seen;
  for (int i = 0; i < WAIT_STEPS && atomic_load(&idle_waits) == seen; i++) usleep(WAIT_STEP_US);
  const int idle = atomic_load(&idle_waits) != seen;
  seen = atomic_load(&idle_waits);
  return idle && schedule_generation() != 0;
}

int __wrap_pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *lock,
  const struct timespec *until) {
  struct timespec time_now;
  clock_gettime(CLOCK_MONOTONIC, &time_now);
  tvheadend->last_wait = (int64_t)(until->tv_sec - time_now.tv_sec);
  atomic_fetch_add(&idle_waits, 1);
  return __real_pthread_cond_timedwait(condition, lock, until);
}

static struct entry *entry_named(const char *uuid) {
  for (int i = 0; i < tvheadend->count; i++) {
    if (!strcmp(tvheadend->entries[i].uuid, uuid)) return &tvheadend->entries[i];
  }
  return NULL;
}

static int listed_in(const char *path, enum state state) {
  if (strstr(path, "grid_finished")) return state == FINISHED;
  if (strstr(path, "grid_failed")) return state == FAILED;
  return state == SCHEDULED || state == RECORDING;
}

cJSON *tvh_get_json(const char *path) {
  cJSON *root = cJSON_CreateObject();
  cJSON *entries = cJSON_AddArrayToObject(root, "entries");
  if (strstr(path, "autorec/grid")) {
    cJSON *rule = cJSON_CreateObject();
    cJSON_AddStringToObject(rule, "uuid", "aa");
    cJSON_AddStringToObject(rule, "comment", tvheadend->rule_comment);
    cJSON_AddNumberToObject(rule, "record", tvheadend->rule_record);
    cJSON_AddItemToArray(entries, rule);
  }
  if (tvheadend->note_during_read && strstr(path, "grid_upcoming")) {
    tvheadend->note_during_read = 0;
    static const char *const again[] = {"b1", "b2", "b3", "b4"};
    static const char *const channels[] = {"c1", "c2", "c3", "c4"};
    for (int i = 0; i < 4; i++) note_new(channels[i], again[i]);
  }
  for (int i = 1; i <= tvheadend->networks && strstr(path, "mpegts/service/grid"); i++) {
    char text[TEXT_SIZE];
    snprintf(text, sizeof text,
      "{\"multiplex_uuid\":\"m%d\",\"provider\":\"Network %d\",\"channel\":[\"c%d\"]}", i, i, i);
    cJSON_AddItemToArray(entries, cJSON_Parse(text));
  }
  if (tvheadend->event_on && strstr(path, "epg/events/grid?sort=start&dir=ASC&limit=1&")) {
    cJSON *event = cJSON_CreateObject();
    cJSON_AddNumberToObject(event, "eventId", tvheadend->event_on);
    cJSON_AddNumberToObject(event, "start", (double)(now - HOUR));
    cJSON_AddItemToArray(entries, event);
  }
  for (int i = 0; i < tvheadend->count && strstr(path, "dvr/entry/grid_"); i++) {
    const struct entry *entry = &tvheadend->entries[i];
    if (!listed_in(path, entry->state)) continue;
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "uuid", entry->uuid);
    cJSON_AddStringToObject(item, "channel", entry->channel);
    cJSON_AddStringToObject(item, "uri", entry->uri);
    cJSON_AddStringToObject(item, "autorec", entry->autorec);
    cJSON_AddNumberToObject(item, "start", (double)entry->start);
    cJSON_AddNumberToObject(item, "start_real", (double)(entry->start - WARM_UP_SECONDS));
    cJSON_AddNumberToObject(item, "stop", (double)entry->stop);
    cJSON_AddNumberToObject(item, "stop_real", (double)(entry->stop + entry->stop_extra * 60));
    cJSON_AddNumberToObject(item, "stop_extra", entry->stop_extra);
    cJSON_AddNumberToObject(item, "create", (double)entry->created);
    cJSON_AddNumberToObject(item, "broadcast", entry->broadcast);
    cJSON_AddBoolToObject(item, "enabled", entry->enabled);
    cJSON_AddStringToObject(item, "sched_status",
      entry->state == RECORDING ? "recording" : entry->state == SCHEDULED ? "scheduled"
      : "completed");
    cJSON_AddNumberToObject(item, "data_errors", entry->data_errors);
    cJSON_AddNumberToObject(item, "filesize", 1);
    cJSON_AddNumberToObject(item, "errorcode", 0);
    char filename[TEXT_SIZE];
    snprintf(filename, sizeof filename, "/%s.ts", entry->uuid);
    cJSON_AddStringToObject(item, "filename", filename);
    cJSON_AddItemToArray(entries, item);
  }
  return root;
}

int tvh_post_form(const char *path, const char *form) {
  if (!strcmp(path, "/api/dvr/entry/move/finished")) {
    entry_named(form + strlen("uuid="))->state = FINISHED;
    return 0;
  }
  if (strcmp(path, "/api/idnode/save")) return 1;
  if (strstr(form, "record")) {
    tvheadend->rule_record = atoi(strstr(form, "record%22%3A") + strlen("record%22%3A"));
    return 0;
  }
  for (int i = 0; i < tvheadend->count; i++) {
    struct entry *entry = &tvheadend->entries[i];
    char wanted[64];
    snprintf(wanted, sizeof wanted, "%%22%s%%22", entry->uuid);
    if (!strstr(form, wanted)) continue;
    const char *extra = strstr(form, "stop_extra%22%3A");
    if (extra) {
      entry->stop_extra = atoi(extra + strlen("stop_extra%22%3A"));
      return 0;
    }
    entry->enabled = strstr(form, "false") == NULL;
    if (!entry->enabled && entry->state == RECORDING) entry->state = ABORTED;
    return 0;
  }
  return 1;
}

int tvh_remove_recording(const char *uuid) {
  struct entry *entry = entry_named(uuid);
  if (!entry) return 1;
  tvheadend->removals++;
  tvheadend->removals_of_running += entry->state == RECORDING;
  entry->state = REMOVED;
  return 0;
}

int recording_state_gone(const char *uuid) {
  (void)uuid;
  return 0;
}

int tvh_stop_recording(const char *uuid) {
  stopped_episodes_note(uuid);
  entry_named(uuid)->state = STOPPED;
  return 0;
}

int settings_follow_late_programmes(void) {
  return tvheadend->follows_late;
}

int tvh_read_guide_channels(struct tvh_guide_channel *channels, int limit) {
  (void)channels;
  (void)limit;
  return 0;
}

const char *tvh_string(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

static void write_text(const char *name, const char *text) {
  char path[TEXT_SIZE * 2];
  snprintf(path, sizeof path, "%s/%s", DATA_FOLDER, name);
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void read_text(const char *name, char *text, size_t size) {
  char path[TEXT_SIZE * 2];
  snprintf(path, sizeof path, "%s/%s", DATA_FOLDER, name);
  FILE *file = fopen(path, "r");
  const size_t used = file ? fread(text, 1, size - 1, file) : 0;
  text[used] = 0;
  if (file) fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
}
