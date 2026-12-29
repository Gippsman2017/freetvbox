#include <stdio.h>
#include <unistd.h>
#include "channel_scan_fresh.h"

#define RUNNING_PATH "build/tests/channel-scan-fresh.running"

static int failures;

static void test_list_survives_a_restart(void);
static void test_empty_file_of_an_older_version(void);
static int lines_in_file(void);
static void expect(int condition, const char *what);

int main(void) {
  test_list_survives_a_restart();
  test_empty_file_of_an_older_version();
  if (failures) return 1;
  printf("channel_scan_fresh_test: ok\n");
  return 0;
}

static void test_list_survives_a_restart(void) {
  channel_scan_fresh_close(RUNNING_PATH);
  channel_scan_fresh_open(RUNNING_PATH);
  expect(access(RUNNING_PATH, F_OK) == 0, "the file marks a running scan before any frequency");
  channel_scan_fresh_add(RUNNING_PATH, 177500000);
  channel_scan_fresh_add(RUNNING_PATH, 177500000);
  expect(lines_in_file() == 1, "a frequency is in the file once");
  channel_scan_fresh_open(RUNNING_PATH);
  expect(channel_scan_fresh_has(177500000), "a new start reads the frequencies of the cut scan");
  channel_scan_fresh_add(RUNNING_PATH, 184500000);
  expect(lines_in_file() == 2, "a second scan keeps them");
  expect(!channel_scan_fresh_has(571500000), "other frequencies are not new");
  channel_scan_fresh_close(RUNNING_PATH);
  expect(access(RUNNING_PATH, F_OK) != 0 && !channel_scan_fresh_has(177500000),
    "a finished scan leaves no list");
}

static void test_empty_file_of_an_older_version(void) {
  FILE *file = fopen(RUNNING_PATH, "w");
  if (file) fclose(file);
  channel_scan_fresh_open(RUNNING_PATH);
  expect(!channel_scan_fresh_has(0) && lines_in_file() == 0, "an empty file has no frequency");
  channel_scan_fresh_close(RUNNING_PATH);
}

static int lines_in_file(void) {
  FILE *file = fopen(RUNNING_PATH, "r");
  int lines = 0;
  for (int read = 0; file && (read = fgetc(file)) != EOF;) lines += read == '\n';
  if (file) fclose(file);
  return lines;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "channel_scan_fresh_test: %s\n", what);
  failures++;
}
