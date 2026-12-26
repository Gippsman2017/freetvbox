#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "clash_marks.h"
#include "recording_clash.h"
#include "recording_priority.h"

#define HOUR 3600
#define EVENING 1800000000

static int failures;
static char path[256];

static void test_order_survives_a_save(void);
static void test_merge_drops_deleted_rules(void);
static void test_merge_adds_new_rules_by_fetch_rank_then_arrival(void);
static void test_merge_puts_one_offs_first_only_when_missing(void);
static void test_move_clamps_at_the_ends(void);
static void test_fetch_rank_from_comment(void);
static void test_networks_count_once(void);
static void test_lowest_network_skips(void);
static void test_series_can_beat_one_offs(void);
static void test_kept_network_is_not_skipped(void);
static void test_recording_now_is_never_skipped(void);
static void test_later_start_loses_a_tie(void);
static void test_separate_times_do_not_clash(void);
static void test_networks_at_a_moment(void);
static void test_added_recording_names_what_it_skips(void);
static void test_added_recording_can_be_the_one_skipped(void);
static void test_added_recording_keeps_old_clashes_out(void);
static void test_two_threads_check_at_once(void);
static void *check_many_times(void *argument);
static void test_clash_marks_survive_a_save(void);
static struct clash_entry entry(const char *uuid, const char *network, int rank, int64_t start,
  int64_t stop);
static int skipped(const struct clash_entry *entries, int count, const char *uuid);
static struct priority_rule rule(const char *uuid, int fetch_rank);
static void joined(const char (*order)[UI_TEXT], int count, char *out, size_t size);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/recording-priority-%d.txt", (int)getpid());
  test_order_survives_a_save();
  test_merge_drops_deleted_rules();
  test_merge_adds_new_rules_by_fetch_rank_then_arrival();
  test_merge_puts_one_offs_first_only_when_missing();
  test_move_clamps_at_the_ends();
  test_fetch_rank_from_comment();
  test_networks_count_once();
  test_lowest_network_skips();
  test_series_can_beat_one_offs();
  test_kept_network_is_not_skipped();
  test_recording_now_is_never_skipped();
  test_later_start_loses_a_tie();
  test_separate_times_do_not_clash();
  test_networks_at_a_moment();
  test_added_recording_names_what_it_skips();
  test_added_recording_can_be_the_one_skipped();
  test_added_recording_keeps_old_clashes_out();
  test_two_threads_check_at_once();
  test_clash_marks_survive_a_save();
  unlink(path);
  if (failures) {
    fprintf(stderr, "recording_priority_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("recording_priority_test: ok\n");
  return 0;
}

static void test_order_survives_a_save(void) {
  const char saved[3][UI_TEXT] = {"aa", UI_PRIORITY_ONE_OFFS, "bb"};
  expect(!recording_priority_save(path, saved, 3), "save", "writes the file");
  FILE *file = fopen(path, "a");
  fputs("aa\n\nbb\r\n", file);
  fclose(file);
  char order[PRIORITY_LIMIT][UI_TEXT];
  char text[256];
  const int count = recording_priority_load(path, order, PRIORITY_LIMIT);
  joined((const char (*)[UI_TEXT])order, count, text, sizeof text);
  expect(!strcmp(text, "aa,one-offs,bb"), "save", "reads back once each, in order");
  expect(recording_priority_load("build/tests/no-such-order.txt", order, PRIORITY_LIMIT) == 0,
    "save", "a missing file is an empty order");
}

static void test_merge_drops_deleted_rules(void) {
  char order[PRIORITY_LIMIT][UI_TEXT] = {"gone", "bb", UI_PRIORITY_ONE_OFFS, "aa"};
  const struct priority_rule rules[] = {rule("aa", 0), rule("bb", 0)};
  char text[256];
  const int count = recording_priority_merge(order, 4, rules, 2, PRIORITY_LIMIT);
  joined((const char (*)[UI_TEXT])order, count, text, sizeof text);
  expect(!strcmp(text, "bb,one-offs,aa"), "merge deleted", "keeps the viewer's order");
}

static void test_merge_adds_new_rules_by_fetch_rank_then_arrival(void) {
  char order[PRIORITY_LIMIT][UI_TEXT] = {UI_PRIORITY_ONE_OFFS, "old"};
  const struct priority_rule rules[] = {
    rule("plain1", 0), rule("old", 0), rule("third", 3), rule("first", 1), rule("plain2", 0),
  };
  char text[256];
  const int count = recording_priority_merge(order, 2, rules, 5, PRIORITY_LIMIT);
  joined((const char (*)[UI_TEXT])order, count, text, sizeof text);
  expect(!strcmp(text, "one-offs,old,first,third,plain1,plain2"), "merge new",
    "appends Fetch ranks first, then the order TVHeadend lists them");
}

static void test_merge_puts_one_offs_first_only_when_missing(void) {
  char order[PRIORITY_LIMIT][UI_TEXT] = {0};
  const struct priority_rule rules[] = {rule("aa", 0)};
  char text[256];
  int count = recording_priority_merge(order, 0, rules, 1, PRIORITY_LIMIT);
  joined((const char (*)[UI_TEXT])order, count, text, sizeof text);
  expect(!strcmp(text, "one-offs,aa"), "one-offs", "a new order starts with one-offs");
  recording_priority_move(order, count, UI_PRIORITY_ONE_OFFS, 1);
  count = recording_priority_merge(order, count, rules, 1, PRIORITY_LIMIT);
  joined((const char (*)[UI_TEXT])order, count, text, sizeof text);
  expect(!strcmp(text, "aa,one-offs"), "one-offs", "a moved one-offs item stays moved");
}

static void test_move_clamps_at_the_ends(void) {
  char order[PRIORITY_LIMIT][UI_TEXT] = {"aa", "bb", "cc", "dd"};
  char text[256];
  expect(recording_priority_move(order, 4, "dd", -2) == 1, "move", "returns the new place");
  joined((const char (*)[UI_TEXT])order, 4, text, sizeof text);
  expect(!strcmp(text, "aa,dd,bb,cc"), "move", "moves past two items");
  expect(recording_priority_move(order, 4, "aa", -1) == 0, "move", "stays at the top");
  expect(recording_priority_move(order, 4, "cc", 5) == 3, "move", "stays at the bottom");
  expect(recording_priority_move(order, 4, "zz", 1) == -1, "move", "ignores an unknown item");
}

static void test_fetch_rank_from_comment(void) {
  expect(recording_priority_fetch_rank("freetvbox fetch-import 00111 rank 4") == 4, "fetch rank",
    "reads the rank");
  expect(recording_priority_fetch_rank("freetvbox fetch-import 00111") == 0, "fetch rank",
    "no rank is zero");
  expect(recording_priority_fetch_rank("freetvbox") == 0, "fetch rank", "series from the Guide");
}

static void test_networks_count_once(void) {
  struct clash_entry entries[] = {
    entry("a", "Seven", 1, EVENING, EVENING + HOUR),
    entry("b", "Seven", 2, EVENING, EVENING + HOUR),
    entry("c", "Nine", 3, EVENING, EVENING + HOUR),
    entry("d", "Nine", 4, EVENING, EVENING + HOUR),
    entry("e", "Ten", 5, EVENING, EVENING + HOUR),
  };
  struct ui_clash clashes[UI_CLASH_LIMIT];
  expect(recording_clash_check(entries, 5, 4, clashes, UI_CLASH_LIMIT) == 0, "networks once",
    "five channels on three networks fit four tuners");
}

static void test_lowest_network_skips(void) {
  struct clash_entry entries[] = {
    entry("vera", "ABC", 0, EVENING, EVENING + HOUR),
    entry("designs", "SBS", 0, EVENING, EVENING + HOUR),
    entry("survivor", "Ten", 1, EVENING, EVENING + HOUR),
    entry("block", "Nine", 3, EVENING, EVENING + HOUR),
    entry("kitchen", "Seven", 5, EVENING, EVENING + HOUR),
    entry("farmer", "Seven", 10, EVENING + 600, EVENING + HOUR),
  };
  struct ui_clash clashes[UI_CLASH_LIMIT];
  const int count = recording_clash_check(entries, 6, 4, clashes, UI_CLASH_LIMIT);
  expect(count == 1, "lowest", "finds one clash");
  expect(skipped(entries, 6, "kitchen") && skipped(entries, 6, "farmer"), "lowest",
    "skips every show on the lowest network");
  expect(!skipped(entries, 6, "block"), "lowest", "records the higher network");
  expect(clashes[0].network_count == 5 && clashes[0].tuners == 4, "lowest", "describes the clash");
  expect(entries[3].clash == 1 && entries[4].clash == 1, "lowest", "marks the entries");
  int seven_skipped = 0;
  for (int i = 0; i < clashes[0].network_count; i++) {
    if (!strcmp(clashes[0].networks[i].name, "Seven")) seven_skipped = clashes[0].networks[i].skipped;
  }
  expect(seven_skipped, "lowest", "names Seven as skipped");
}

static void test_series_can_beat_one_offs(void) {
  struct clash_entry entries[] = {
    entry("series", "Ten", 0, EVENING, EVENING + HOUR),
    entry("one-off", "ABC", 1, EVENING, EVENING + HOUR),
  };
  struct ui_clash clashes[UI_CLASH_LIMIT];
  recording_clash_check(entries, 2, 1, clashes, UI_CLASH_LIMIT);
  expect(skipped(entries, 2, "one-off") && !skipped(entries, 2, "series"), "series first",
    "a series above one-offs wins");
}

static void test_kept_network_is_not_skipped(void) {
  struct clash_entry entries[] = {
    entry("high", "Ten", 0, EVENING, EVENING + HOUR),
    entry("low", "ABC", 9, EVENING, EVENING + HOUR),
  };
  entries[1].kept = 1;
  struct ui_clash clashes[UI_CLASH_LIMIT];
  recording_clash_check(entries, 2, 1, clashes, UI_CLASH_LIMIT);
  expect(skipped(entries, 2, "high") && !skipped(entries, 2, "low"), "kept",
    "the viewer's choice wins over the order");
}

static void test_recording_now_is_never_skipped(void) {
  struct clash_entry entries[] = {
    entry("started", "ABC", 9, EVENING - 600, EVENING + HOUR),
    entry("new", "Ten", 0, EVENING, EVENING + HOUR),
  };
  entries[0].recording_now = 1;
  struct ui_clash clashes[UI_CLASH_LIMIT];
  recording_clash_check(entries, 2, 1, clashes, UI_CLASH_LIMIT);
  expect(!skipped(entries, 2, "started") && skipped(entries, 2, "new"), "recording now",
    "a recording that started keeps its tuner");
}

static void test_later_start_loses_a_tie(void) {
  struct clash_entry entries[] = {
    entry("early", "ABC", 2, EVENING, EVENING + HOUR),
    entry("late", "Ten", 2, EVENING + 600, EVENING + HOUR),
  };
  struct ui_clash clashes[UI_CLASH_LIMIT];
  recording_clash_check(entries, 2, 1, clashes, UI_CLASH_LIMIT);
  expect(skipped(entries, 2, "late") && !skipped(entries, 2, "early"), "tie",
    "the later start loses");
}

static void test_separate_times_do_not_clash(void) {
  struct clash_entry entries[] = {
    entry("first", "ABC", 0, EVENING, EVENING + HOUR),
    entry("second", "Ten", 0, EVENING + HOUR, EVENING + 2 * HOUR),
  };
  struct ui_clash clashes[UI_CLASH_LIMIT];
  expect(recording_clash_check(entries, 2, 1, clashes, UI_CLASH_LIMIT) == 0, "separate",
    "back-to-back recordings share one tuner");
}

static void test_networks_at_a_moment(void) {
  struct clash_entry entries[] = {
    entry("a", "ABC", 0, EVENING, EVENING + HOUR),
    entry("b", "Ten", 0, EVENING + 600, EVENING + HOUR),
    entry("c", "Ten", 0, EVENING + 600, EVENING + HOUR),
  };
  expect(recording_clash_networks_at(entries, 3, EVENING) == 1, "networks at", "one at the start");
  expect(recording_clash_networks_at(entries, 3, EVENING + 600) == 2, "networks at",
    "two once Ten starts");
}

static void test_added_recording_names_what_it_skips(void) {
  struct clash_entry entries[] = {
    entry("a", "ABC", 1, EVENING, EVENING + HOUR), entry("b", "SBS", 2, EVENING, EVENING + HOUR),
    entry("c", "Ten", 3, EVENING, EVENING + HOUR), entry("d", "Seven", 4, EVENING, EVENING + HOUR),
    entry("new", "Nine", 0, EVENING + 600, EVENING + 2 * HOUR),
  };
  struct clash_addition addition;
  const char *test = "added recording";
  expect(recording_clash_add(entries, 5, 4, &addition), test, "checked");
  expect(addition.networks == 5, test, "counts five networks");
  expect(addition.skipped_count == 1 && addition.skipped[0] == 3, test,
    "the lowest ranked one is skipped");
  entries[4].start = EVENING + HOUR;
  recording_clash_add(entries, 5, 4, &addition);
  expect(!addition.skipped_count && !addition.networks, test, "starts as the others stop");
}

static void test_added_recording_can_be_the_one_skipped(void) {
  struct clash_entry entries[] = {
    entry("a", "ABC", 0, EVENING, EVENING + HOUR), entry("b", "SBS", 1, EVENING, EVENING + HOUR),
    entry("c", "Ten", 2, EVENING, EVENING + HOUR), entry("d", "Seven", 3, EVENING, EVENING + HOUR),
    entry("new", "Nine", 4, EVENING, EVENING + HOUR),
  };
  struct clash_addition addition;
  const char *test = "added recording ranks lowest";
  recording_clash_add(entries, 5, 4, &addition);
  expect(addition.skipped_count == 1 && addition.skipped[0] == 4, test, "it is skipped itself");
  entries[4].recording_now = 1;
  for (int i = 0; i < 5; i++) entries[i].skipped = 0;
  recording_clash_add(entries, 5, 4, &addition);
  expect(addition.skipped_count == 1 && addition.skipped[0] == 3, test,
    "one that records now is kept");
  snprintf(entries[4].mux, sizeof entries[4].mux, "%s", entries[0].mux);
  for (int i = 0; i < 5; i++) entries[i].skipped = 0;
  recording_clash_add(entries, 5, 4, &addition);
  expect(!addition.skipped_count, test, "a channel on the same network needs no tuner");
}

static void test_added_recording_keeps_old_clashes_out(void) {
  struct clash_entry entries[] = {
    entry("a", "ABC", 1, EVENING, EVENING + HOUR), entry("b", "SBS", 2, EVENING, EVENING + HOUR),
    entry("c", "Ten", 3, EVENING, EVENING + HOUR), entry("d", "Seven", 4, EVENING, EVENING + HOUR),
    entry("e", "C44", 5, EVENING, EVENING + HOUR),
    entry("new", "Nine", 0, EVENING + 9 * HOUR, EVENING + 10 * HOUR),
  };
  entries[4].skipped = 1;
  struct clash_addition addition;
  recording_clash_add(entries, 6, 4, &addition);
  expect(!addition.skipped_count, "added recording", "an older clash is not its doing");
}

static void test_two_threads_check_at_once(void) {
  int backwards[] = {0, 1};
  pthread_t threads[2];
  void *wrong[2] = {NULL, NULL};
  for (int i = 0; i < 2; i++) pthread_create(&threads[i], NULL, check_many_times, &backwards[i]);
  for (int i = 0; i < 2; i++) pthread_join(threads[i], &wrong[i]);
  expect(!wrong[0] && !wrong[1], "two threads", "each gets the answer for its own list");
}

static void *check_many_times(void *argument) {
  const int backwards = *(const int *)argument;
  void *wrong = NULL;
  for (int round = 0; round < 20000; round++) {
    struct clash_entry entries[40];
    for (int i = 0; i < 40; i++) {
      const int64_t start = EVENING + (int64_t)(backwards ? 39 - i : i) * HOUR;
      entries[i] = entry("a", i % 2 ? "ABC" : "SBS", i, start, start + HOUR + 600);
    }
    struct ui_clash clashes[UI_CLASH_LIMIT];
    recording_clash_check(entries, 40, 1, clashes, UI_CLASH_LIMIT);
    const int first = backwards ? 39 : 0;
    if (clashes[0].start != EVENING + HOUR || entries[first].start != EVENING) wrong = argument;
  }
  return wrong;
}

static void test_clash_marks_survive_a_save(void) {
  struct clash_marks marks = {0};
  expect(clash_marks_set(&marks, CLASH_MARK_SKIP, "aa", 1), "marks", "adds a skip");
  expect(!clash_marks_set(&marks, CLASH_MARK_SKIP, "aa", 1), "marks", "adds a skip once");
  clash_marks_set(&marks, CLASH_MARK_SKIP, "bb", 1);
  clash_marks_set(&marks, CLASH_MARK_KEEP, "cc", 1);
  clash_marks_set(&marks, CLASH_MARK_REPEAT, "dd-1800000000", 1);
  expect(clash_marks_set(&marks, CLASH_MARK_SKIP, "aa", 0), "marks", "removes a skip");
  expect(!clash_marks_save(path, &marks), "marks", "writes the file");
  struct clash_marks loaded;
  clash_marks_load(path, &loaded);
  expect(!clash_marks_has(&loaded, CLASH_MARK_SKIP, "aa"), "marks", "the removed skip stays gone");
  expect(clash_marks_has(&loaded, CLASH_MARK_SKIP, "bb"), "marks", "reads the skip back");
  expect(clash_marks_has(&loaded, CLASH_MARK_KEEP, "cc"), "marks", "reads the keep back");
  expect(!clash_marks_has(&loaded, CLASH_MARK_SKIP, "cc"), "marks", "keeps the kinds apart");
}

static struct clash_entry entry(const char *uuid, const char *network, int rank, int64_t start,
  int64_t stop) {
  struct clash_entry out = {0};
  snprintf(out.uuid, sizeof out.uuid, "%s", uuid);
  snprintf(out.mux, sizeof out.mux, "mux-%s", network);
  snprintf(out.network, sizeof out.network, "%s", network);
  snprintf(out.title, sizeof out.title, "%s", uuid);
  out.rank = rank;
  out.start = start;
  out.stop = stop;
  return out;
}

static int skipped(const struct clash_entry *entries, int count, const char *uuid) {
  for (int i = 0; i < count; i++) if (!strcmp(entries[i].uuid, uuid)) return entries[i].skipped;
  return 0;
}

static struct priority_rule rule(const char *uuid, int fetch_rank) {
  struct priority_rule out = {0};
  snprintf(out.uuid, sizeof out.uuid, "%s", uuid);
  out.fetch_rank = fetch_rank;
  return out;
}

static void joined(const char (*order)[UI_TEXT], int count, char *out, size_t size) {
  out[0] = 0;
  for (int i = 0; i < count; i++) {
    const size_t used = strlen(out);
    snprintf(out + used, size - used, "%s%s", i ? "," : "", order[i]);
  }
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
  failures++;
}
