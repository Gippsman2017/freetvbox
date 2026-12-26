#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "durable_file.h"

static int failures;

static void test_commit_replaces_the_file(const char *folder);
static void test_failed_rename_keeps_the_old_file(const char *folder);
static void test_long_path_opens_nothing(void);
static void write_text(const char *path, const char *text);
static void read_text(const char *path, char *text, size_t size);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  char folder[] = "/tmp/durable_file_test.XXXXXX";
  if (!mkdtemp(folder)) return 1;
  test_commit_replaces_the_file(folder);
  test_failed_rename_keeps_the_old_file(folder);
  test_long_path_opens_nothing();
  if (failures) {
    printf("durable_file_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("durable_file_test: all passed\n");
  return 0;
}

static void test_commit_replaces_the_file(const char *folder) {
  const char *test = "commit";
  char path[256], temporary[DURABLE_FILE_TEMPORARY_LIMIT], text[64];
  snprintf(path, sizeof path, "%s/scores.txt", folder);
  write_text(path, "old\n");
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  expect(file != NULL, test, "opens the new file");
  if (!file) return;
  fputs("new\n", file);
  read_text(path, text, sizeof text);
  expect(!strcmp(text, "old\n"), test, "old file stays until the commit");
  expect(durable_file_commit(file, temporary, path) == 0, test, "commits");
  read_text(path, text, sizeof text);
  expect(!strcmp(text, "new\n"), test, "new text in place");
  expect(access(temporary, F_OK) != 0, test, "no new file left behind");
}

static void test_failed_rename_keeps_the_old_file(const char *folder) {
  const char *test = "failed rename";
  char path[256], target[256], temporary[DURABLE_FILE_TEMPORARY_LIMIT], text[64];
  snprintf(path, sizeof path, "%s/volume", folder);
  snprintf(target, sizeof target, "%s/missing/volume", folder);
  write_text(path, "50 0\n");
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) {
    expect(0, test, "opens the new file");
    return;
  }
  fputs("60 0\n", file);
  expect(durable_file_commit(file, temporary, target) != 0, test, "reports the failure");
  expect(access(temporary, F_OK) != 0, test, "new file removed");
  read_text(path, text, sizeof text);
  expect(!strcmp(text, "50 0\n"), test, "old file untouched");
}

static void test_long_path_opens_nothing(void) {
  char temporary[8];
  expect(durable_file_open("/tmp/a-long-name", temporary, sizeof temporary) == NULL,
    "long path", "refuses a path with no room for .new");
}

static void write_text(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void read_text(const char *path, char *text, size_t size) {
  text[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  const size_t got = fread(text, 1, size - 1, file);
  text[got] = 0;
  fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
