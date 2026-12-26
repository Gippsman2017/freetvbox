#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "open_files.h"

static int failures;
static char root[256];

static void make_process(const char *pid, const char *fd, const char *target);
static void give_flags(const char *pid, const char *fd, const char *flags);
static void expect(int condition, const char *what);

int main(void) {
  snprintf(root, sizeof root, "build/tests/open-files-%d", (int)getpid());
  mkdir(root, 0755);
  make_process("12", "3", "/tmp/sda1/freetvbox/alpine/recordings/News.ts");
  make_process("40", "7", "/dev/null");
  char self[300];
  snprintf(self, sizeof self, "%s/self", root);
  mkdir(self, 0755);
  expect(open_files_any(root, "/tmp/sda1/freetvbox/alpine/recordings/News.ts"),
    "a process holding the file counts");
  expect(!open_files_any(root, "/tmp/sda1/freetvbox/alpine/recordings/Other.ts"),
    "another file does not");
  give_flags("12", "3", "0400000");
  expect(!open_files_written(root, "/tmp/sda1/freetvbox/alpine/recordings/News.ts"),
    "a process that only reads the file does not write it");
  make_process("77", "9", "/tmp/sda1/freetvbox/alpine/recordings/News.ts");
  give_flags("77", "9", "02400001");
  expect(open_files_written(root, "/tmp/sda1/freetvbox/alpine/recordings/News.ts"),
    "a process that opened the file to write counts");
  expect(!open_files_any("build/tests/no-such-proc", "/x"), "a missing proc folder reads as free");
  char command[400];
  snprintf(command, sizeof command, "rm -rf %s", root);
  if (system(command)) failures++;
  if (failures) {
    fprintf(stderr, "open_files_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("open_files_test: ok\n");
  return 0;
}

static void make_process(const char *pid, const char *fd, const char *target) {
  char folder[300];
  snprintf(folder, sizeof folder, "%s/%s", root, pid);
  mkdir(folder, 0755);
  snprintf(folder, sizeof folder, "%s/%s/fd", root, pid);
  mkdir(folder, 0755);
  char link[320];
  snprintf(link, sizeof link, "%s/%s", folder, fd);
  if (symlink(target, link)) failures++;
}

static void give_flags(const char *pid, const char *fd, const char *flags) {
  char path[340];
  snprintf(path, sizeof path, "%s/%s/fdinfo", root, pid);
  mkdir(path, 0755);
  snprintf(path, sizeof path, "%s/%s/fdinfo/%s", root, pid, fd);
  FILE *file = fopen(path, "w");
  if (!file) {
    failures++;
    return;
  }
  fprintf(file, "pos:\t188\nflags:\t%s\nmnt_id:\t14\n", flags);
  fclose(file);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "open_files_test: %s\n", what);
  failures++;
}
