#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include "apart.h"
#include "game_sticks.h"
#include "media_files.h"
#include "monotonic.h"
#include "mount_watch.h"

#define STICK "/tmp/stick"
#define MOUNTS "/tmp/stick-mounts"
#define DEVICES "/tmp/stick-devices"
#define UI_LIMIT_MS 100
#define RELEASE_MS 20000
#define LONG_LETTERS 120

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static struct usb_mount_sources sources(void) {
  mkdir(DEVICES, 0755);
  mkdir(DEVICES "/sda1", 0755);
  mkdir(DEVICES "/sdb1", 0755);
  FILE *file = fopen(MOUNTS, "w");
  fprintf(file, "/dev/sda1 /tmp/sda1 ext4 rw 0 0\n/dev/sdb1 " STICK " fuseblk ro 0 0\n");
  fclose(file);
  return (struct usb_mount_sources){MOUNTS, DEVICES, "/tmp/sda1"};
}

static void *look(void *argument) {
  int *done = argument;
  struct stat status;
  stat(STICK "/Games/none", &status);
  *done = 1;
  return NULL;
}

static void test_hang(void) {
  const struct usb_mount_sources box = sources();
  struct game_stick_file files[GAME_STICK_FILE_LIMIT];
  int folders = 0;
  int64_t longest = 0;
  game_sticks_start(&box, "/tmp");
  for (int i = 0; i < 40; i++) {
    const int64_t began = monotonic_ms();
    game_sticks_ask();
    game_sticks_read(files, GAME_STICK_FILE_LIMIT, &folders);
    const int64_t took = monotonic_ms() - began;
    if (took > longest) longest = took;
    usleep(50000);
  }
  expect(longest < UI_LIMIT_MS, "the screens never wait for a stick that hangs");
}

static void test_silent(pid_t helper) {
  int done = 0;
  pthread_t reader;
  struct mount_watch *watch = mount_watch_start(STICK);
  const int file = open(STICK "/ok.bin", O_RDONLY);
  usleep(500000);
  expect(file >= 0 && mount_watch_silent_ms(watch) < 5000, "a good stick answers");
  kill(helper, SIGSTOP);
  usleep(3000000);
  pthread_create(&reader, NULL, look, &done);
  usleep(3000000);
  expect(!done && mount_watch_silent_ms(watch) > 2000, "a stopped helper is silent");
  const int64_t began = monotonic_ms();
  close_apart(file);
  expect(monotonic_ms() - began < UI_LIMIT_MS, "a file of a silent stick closes apart");
  mount_watch_unmount(STICK);
  while (!done && monotonic_ms() - began < RELEASE_MS) usleep(10000);
  expect(done, "the forced end of a mount lets a waiting reader go");
  if (done) pthread_join(reader, NULL);
  mount_watch_end(watch);
}

static void test_device_file(void) {
  char events[4096];
  int file = -1;
  int64_t bytes = 0;
  mkdir("/tmp/devices", 0755);
  mknod("/tmp/devices/film.srt", S_IFCHR | 0600, makedev(1, 3));
  mkfifo("/tmp/devices/pipe.srt", 0600);
  fclose(fopen("/tmp/devices/good.srt", "w"));
  const int watch = inotify_init1(IN_NONBLOCK);
  inotify_add_watch(watch, "/tmp/devices/film.srt", IN_OPEN);
  inotify_add_watch(watch, "/tmp/devices/pipe.srt", IN_OPEN);
  expect(media_files_open("/tmp/devices", "film.srt", &file, &bytes) == MEDIA_NOT_FOUND &&
    media_files_open("/tmp/devices", "pipe.srt", &file, &bytes) == MEDIA_NOT_FOUND,
    "a device file and a pipe are refused");
  expect(read(watch, events, sizeof events) <= 0, "and are never opened");
  expect(media_files_open("/tmp/devices", "good.srt", &file, &bytes) == MEDIA_OK, "a file opens");
  if (file >= 0) close(file);
}

static void test_long_name(void) {
  char name[LONG_LETTERS * 3 + 8] = "";
  for (int i = 0; i < LONG_LETTERS; i++) strcat(name, "\xe6\x9d\xb1");
  strcat(name, ".jpg");
  struct media_listing listing;
  int file = -1;
  int64_t bytes = 0;
  expect(media_files_list(STICK, "", MEDIA_BY_NAME, &listing) == MEDIA_OK && listing.count == 1 &&
    !strcmp(listing.entries[0].name, name), "a long name is in the list");
  media_listing_free(&listing);
  expect(media_files_open(STICK, name, &file, &bytes) == MEDIA_OK && bytes == 5, "and opens");
  if (file >= 0) close(file);
}

int main(int count, char **words) {
  const char *test = count > 1 ? words[1] : "";
  if (!strcmp(test, "hang")) test_hang();
  else if (!strcmp(test, "silent") && count > 2) test_silent(atoi(words[2]));
  else if (!strcmp(test, "device")) test_device_file();
  else if (!strcmp(test, "name")) test_long_name();
  else failures++;
  if (!failures) printf("stick test %s passed\n", test);
  return failures != 0;
}
