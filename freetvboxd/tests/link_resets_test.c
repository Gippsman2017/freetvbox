#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "link_resets.h"

#define RESET "3,%d,522000000,-;ata1: hard resetting link\n"

static int failures;

static void test_only_kernel_resets_count(void);
static void test_replayed_records_count_once(void);
static void test_rolled_log_keeps_the_count(void);
static void test_restart_carries_on(const char *folder);
static void test_broken_file_starts_again(const char *folder);
static void test_read_until_empty(void);
static int note(struct link_resets *resets, int sequence);
static void expect(int condition, const char *what);

int main(void) {
  char folder[] = "/tmp/link_resets_test.XXXXXX";
  if (!mkdtemp(folder)) return 1;
  test_only_kernel_resets_count();
  test_replayed_records_count_once();
  test_rolled_log_keeps_the_count();
  test_restart_carries_on(folder);
  test_broken_file_starts_again(folder);
  test_read_until_empty();
  if (failures) return 1;
  printf("link_resets_test: ok\n");
  return 0;
}

static void test_only_kernel_resets_count(void) {
  struct link_resets resets = {0};
  expect(!link_resets_note(&resets, "6,1,10,-;ata1: SATA link up 6.0 Gbps\n"), "a link up");
  expect(!link_resets_note(&resets, "12,2,10,-;ata1: hard resetting link\n"), "a user message");
  expect(!link_resets_note(&resets, "6,3,10,-;note: ata1: hard resetting link\n"), "a quote");
  expect(!link_resets_note(&resets, "6,4,10,-;ata1: x\n A=: hard resetting link\n"), "a tag line");
  expect(!link_resets_note(&resets, "nonsense") && !link_resets_note(&resets, ""), "nonsense");
  expect(link_resets_note(&resets, "3,5,10,-;ata1: hard resetting link\n"), "a reset counts");
  expect(resets.count == 1 && resets.next_record == 6, "one reset");
}

static void test_replayed_records_count_once(void) {
  struct link_resets resets = {0};
  for (int pass = 0; pass < 3; pass++) for (int i = 0; i < 5; i++) note(&resets, i);
  expect(resets.count == 5, "the same log read three times counts once");
}

static void test_rolled_log_keeps_the_count(void) {
  struct link_resets resets = {0};
  for (int i = 0; i < 5; i++) note(&resets, i);
  note(&resets, 9000);
  expect(resets.count == 6, "a rolled log keeps the old resets and adds the new one");
}

static void test_restart_carries_on(const char *folder) {
  char path[128];
  snprintf(path, sizeof path, "%s/resets", folder);
  struct link_resets resets;
  link_resets_load(&resets, path);
  expect(!resets.count && !resets.next_record, "no file starts at nothing");
  for (int i = 0; i < 5; i++) note(&resets, i);
  expect(!link_resets_save(&resets, path), "saves");
  struct link_resets after;
  link_resets_load(&after, path);
  for (int i = 2; i < 6; i++) note(&after, i);
  expect(after.count == 6, "a restart reads the log again and adds only the new reset");
}

static void test_broken_file_starts_again(const char *folder) {
  char path[128];
  snprintf(path, sizeof path, "%s/broken", folder);
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs("12", file);
  fclose(file);
  struct link_resets resets;
  link_resets_load(&resets, path);
  expect(!resets.count && !resets.next_record, "half a file is no count");
}

static void test_read_until_empty(void) {
  int ends[2];
  if (socketpair(AF_UNIX, SOCK_DGRAM, 0, ends)) return expect(0, "socket pair");
  fcntl(ends[0], F_SETFL, O_NONBLOCK);
  for (int i = 0; i < 3; i++) dprintf(ends[1], RESET, i);
  struct link_resets resets = {0};
  expect(link_resets_read(&resets, ends[0]) == 3, "every waiting record is read");
  expect(link_resets_read(&resets, ends[0]) == 0 && resets.count == 3, "then none");
  close(ends[0]);
  close(ends[1]);
}

static int note(struct link_resets *resets, int sequence) {
  char record[128];
  snprintf(record, sizeof record, RESET, sequence);
  return link_resets_note(resets, record);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL link_resets_test: %s\n", what);
}
