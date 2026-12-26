#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "channel_list.h"

static int failures;
static char path[256];

static struct ui_channel channel(int number, const char *name, const char *uuid);
static void expect_file(const char *wanted, const char *what);
static void expect(int condition, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/channel-list-%d.txt", (int)getpid());
  const struct ui_channel channels[] = {channel(7, "Hill\tTV", "aa"), channel(0, "", "bb"),
    channel(72, "Hill \"Two\"", "cc")};
  const char *whole = "aa\t7\tHill TV\ncc\t72\tHill \"Two\"\n";
  expect(!channel_list_save(path, channels, 3), "the list is saved");
  expect_file(whole, "each named channel has a line");
  struct stat before = {0};
  struct stat after = {0};
  stat(path, &before);
  expect(!channel_list_save(path, channels, 3), "the same list is no failure");
  stat(path, &after);
  expect(before.st_ino == after.st_ino, "the same list is not written again");
  expect(!channel_list_save(path, channels, 0) && !channel_list_save(path, channels, -1),
    "no channels is no failure");
  expect_file(whole, "an empty or failed read keeps the last list");
  channel_list_save(path, channels, 1);
  expect_file("aa\t7\tHill TV\n", "a shorter list replaces a longer one");
  unlink(path);
  expect(channel_list_save("build/tests/no-such-folder/list.txt", channels, 3), "a failure is told");
  if (failures) return 1;
  printf("channel_list_test: ok\n");
  return 0;
}

static struct ui_channel channel(int number, const char *name, const char *uuid) {
  struct ui_channel made = {.number = number};
  snprintf(made.name, sizeof made.name, "%s", name);
  snprintf(made.uuid, sizeof made.uuid, "%s", uuid);
  return made;
}

static void expect_file(const char *wanted, const char *what) {
  char text[512] = {0};
  FILE *file = fopen(path, "r");
  const size_t size = file ? fread(text, 1, sizeof text - 1, file) : 0;
  if (file) fclose(file);
  expect(size == strlen(wanted) && !strcmp(text, wanted), what);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "channel_list_test: %s\n", what);
}
