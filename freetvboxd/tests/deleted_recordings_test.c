#include <stdio.h>
#include <string.h>
#include "deleted_recordings.h"

#define NOW 1765270000

static struct deleted_recordings list;
static int failures;

static void test_move_and_restore(void);
static void test_purge_order(void);
static void test_purge_results(void);
static void test_removed_until_unseen(void);
static void test_restart_keeps_state(void);
static void test_bad_lines(void);
static void test_dates(void);
static void test_full_list(void);
static void restart(void);
static const char *next_uuid(void);
static enum deleted_stage stage_of(const char *uuid);
static void expect(int ok, const char *what);

int main(void) {
  test_move_and_restore();
  test_purge_order();
  test_purge_results();
  test_removed_until_unseen();
  test_restart_keeps_state();
  test_bad_lines();
  test_dates();
  test_full_list();
  if (failures) return 1;
  printf("deleted_recordings_test: ok\n");
  return 0;
}

static void test_move_and_restore(void) {
  list.count = 0;
  expect(deleted_recordings_move(&list, "a", "/recordings/a.ts", NOW), "a recording moves");
  expect(!deleted_recordings_move(&list, "a", "/recordings/a.ts", NOW + 5), "only once");
  expect(!deleted_recordings_move(&list, "", "/recordings/b.ts", NOW), "never without an id");
  expect(!deleted_recordings_next_purge(&list), "a moved recording is not purged");
  expect(deleted_recordings_restore(&list, "a") && list.count == 0, "restore empties the list");
  expect(!deleted_recordings_restore(&list, "a"), "nothing left to restore");
}

static void test_purge_order(void) {
  list.count = 0;
  deleted_recordings_move(&list, "a", "", NOW);
  deleted_recordings_move(&list, "b", "", NOW);
  deleted_recordings_purge(&list, "b", "", PURGE_BY_VIEWER);
  deleted_recordings_purge(&list, "a", "", PURGE_BY_VIEWER);
  deleted_recordings_purge(&list, "c", "/recordings/c.ts", PURGE_BY_BOX);
  expect(!deleted_recordings_purge(&list, "a", "", PURGE_BY_VIEWER), "one request each");
  expect(!deleted_recordings_restore(&list, "a"), "a purge cannot be undone");
  expect(!strcmp(next_uuid(), "b"), "the first request goes first");
  deleted_recordings_note_purge(&list, "b", PURGE_REMOVED);
  expect(!strcmp(next_uuid(), "a"), "then the second");
  deleted_recordings_note_purge(&list, "a", PURGE_REMOVED);
  expect(!strcmp(next_uuid(), "c"), "then the third");
}

static void test_purge_results(void) {
  list.count = 0;
  deleted_recordings_move(&list, "a", "", NOW);
  deleted_recordings_purge(&list, "a", "", PURGE_BY_BOX);
  deleted_recordings_note_purge(&list, "a", PURGE_REFUSED);
  expect(stage_of("a") == DELETED_KEPT, "a refused purge goes back to Deleted");
  deleted_recordings_purge(&list, "b", "", PURGE_BY_BOX);
  deleted_recordings_note_purge(&list, "b", PURGE_REFUSED);
  expect(!deleted_recordings_find(&list, "b"), "a refused auto-delete shows the recording again");
  deleted_recordings_purge(&list, "a", "", PURGE_BY_VIEWER);
  for (int i = 0; i < 20; i++) deleted_recordings_note_purge(&list, "a", PURGE_NO_ANSWER);
  expect(stage_of("a") == DELETED_PURGING, "no answer waits for the recorder");
  deleted_recordings_note_purge(&list, "a", PURGE_FAILED);
  deleted_recordings_note_purge(&list, "a", PURGE_FAILED);
  expect(stage_of("a") == DELETED_PURGING, "two failures try again");
  deleted_recordings_note_purge(&list, "a", PURGE_FAILED);
  expect(stage_of("a") == DELETED_KEPT, "the third failure goes back to Deleted");
}

static void test_removed_until_unseen(void) {
  list.count = 0;
  deleted_recordings_purge(&list, "a", "", PURGE_BY_VIEWER);
  deleted_recordings_note_purge(&list, "a", PURGE_REMOVED);
  deleted_recordings_forget_removed(&list);
  expect(list.count == 1, "hidden while an old list can still name it");
  deleted_recordings_look_again(&list);
  deleted_recordings_forget_removed(&list);
  expect(list.count == 0, "forgotten once the list no longer names it");
  deleted_recordings_move(&list, "b", "", NOW);
  deleted_recordings_look_again(&list);
  deleted_recordings_forget_removed(&list);
  expect(list.count == 1, "a kept entry stays when a list misses it");
}

static void test_restart_keeps_state(void) {
  list.count = 0;
  deleted_recordings_move(&list, "a", "/recordings/The Dish.ts", NOW);
  deleted_recordings_move(&list, "b", "/recordings/b.ts", NOW + 1);
  deleted_recordings_purge(&list, "b", "", PURGE_BY_VIEWER);
  deleted_recordings_purge(&list, "c", "/recordings/c.ts", PURGE_BY_BOX);
  deleted_recordings_purge(&list, "d", "/recordings/d.ts", PURGE_BY_VIEWER);
  deleted_recordings_note_purge(&list, "d", PURGE_REMOVED);
  restart();
  expect(list.count == 4, "every entry comes back");
  expect(stage_of("a") == DELETED_KEPT, "a kept entry is still in Deleted");
  expect(!strcmp(deleted_recordings_find(&list, "a")->path, "/recordings/The Dish.ts"),
    "with its path");
  expect(deleted_recordings_find(&list, "a")->deleted_at == NOW, "and its date");
  expect(stage_of("b") == DELETED_PURGING, "a purge that was cut off starts again");
  expect(deleted_recordings_find(&list, "c")->origin == PURGE_BY_BOX, "with its checks");
  expect(stage_of("d") == DELETED_PURGING, "a removed one is checked again");
}

static void test_bad_lines(void) {
  FILE *file = tmpfile();
  fputs("half a line\n\t1\t1\tkept\t/recordings/x.ts\na\t5\t1\tkept\t/recordings/a.ts\n"
    "a\t6\t1\tkept\t/recordings/a.ts\nb\t7", file);
  rewind(file);
  deleted_recordings_read(&list, file);
  fclose(file);
  expect(list.count == 1 && list.entries[0].deleted_at == 5, "only whole, new lines count");
}

static void test_dates(void) {
  list.count = 0;
  deleted_recordings_move(&list, "a", "", 0);
  expect(!deleted_recordings_date(&list, 0), "no date before the clock is set");
  expect(deleted_recordings_date(&list, NOW), "dated when the clock is set");
  expect(!deleted_recordings_date(&list, NOW + 9) && list.entries[0].deleted_at == NOW,
    "the date then stays");
}

static void test_full_list(void) {
  list.count = 0;
  char uuid[16];
  for (int i = 0; i < DELETED_LIMIT; i++) {
    snprintf(uuid, sizeof uuid, "%d", i);
    deleted_recordings_move(&list, uuid, "", NOW);
  }
  expect(!deleted_recordings_move(&list, "one more", "", NOW), "a full list refuses");
  expect(deleted_recordings_purge(&list, "3", "", PURGE_BY_VIEWER), "but can still be emptied");
  expect(list.count == DELETED_LIMIT, "and keeps its size");
}

static void restart(void) {
  FILE *file = tmpfile();
  deleted_recordings_write(&list, file);
  rewind(file);
  deleted_recordings_read(&list, file);
  fclose(file);
}

static const char *next_uuid(void) {
  const struct deleted_recording *next = deleted_recordings_next_purge(&list);
  return next ? next->uuid : "";
}

static enum deleted_stage stage_of(const char *uuid) {
  const struct deleted_recording *entry = deleted_recordings_find(&list, uuid);
  return entry ? entry->stage : DELETED_REMOVED;
}

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  fprintf(stderr, "deleted_recordings_test: %s\n", what);
}
