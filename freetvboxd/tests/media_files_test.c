#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
#include "media_files.h"
#include "media_home.h"
#include "media_places.h"

#define PATH_TEXT 1024
#define MANY_FILES 6000

static int failures;
static char root[] = "/tmp/freetvbox-media-files-test-XXXXXX";
static char stick[PATH_TEXT / 2];

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void write_at(const char *folder, const char *name, const char *text, time_t when) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", folder, name);
  FILE *file = fopen(path, "w");
  if (!file) {
    expect(0, name);
    return;
  }
  fputs(text, file);
  fclose(file);
  if (when) utime(path, &(struct utimbuf){when, when});
}

static void make_folder(const char *folder, const char *name) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", folder, name);
  if (mkdir(path, 0755)) expect(0, name);
}

static void expect_order(enum media_order order, const char *const *names, int count,
  const char *test) {
  struct media_listing listing;
  expect(media_files_list(stick, "", order, &listing) == MEDIA_OK, test);
  int same = listing.count == count;
  for (int i = 0; same && i < count; i++) same = !strcmp(listing.entries[i].name, names[i]);
  if (!same) {
    printf("FAIL %s:", test);
    for (int i = 0; i < listing.count; i++) printf(" [%s]", listing.entries[i].name);
    printf("\n");
    failures++;
  }
  media_listing_free(&listing);
}

static void fill_stick(void) {
  make_folder(stick, "trips");
  make_folder(stick, "Films");
  make_folder(stick, "games");
  make_folder(stick, "System Volume Information");
  make_folder(stick, ".Trashes");
  write_at(stick, "Show 10.mp4", "1234567890", 100);
  write_at(stick, "show 2.MKV", "12345", 300);
  write_at(stick, "Show 02b.mkv", "123", 200);
  write_at(stick, "\xc3\x89t\xc3\xa9.mp3", "1", 400);
  write_at(stick, "\xe6\x9d\xb1\xe4\xba\xac.mp4", "12", 500);
  write_at(stick, "photo.JPG", "1234", 600);
  write_at(stick, "notes.txt", "1", 0);
  write_at(stick, "._Show 10.mp4", "1", 0);
  write_at(stick, "no-extension", "1", 0);
  char link[PATH_TEXT];
  snprintf(link, sizeof link, "%s/link.mp4", stick);
  if (symlink("/etc/passwd", link)) expect(0, "make a link");
  snprintf(link, sizeof link, "%s/linked", stick);
  if (symlink("/etc", link)) expect(0, "make a folder link");
  snprintf(link, sizeof link, "%s/pipe.mp4", stick);
  if (mkfifo(link, 0600)) expect(0, "make a pipe");
}

static void test_lists(void) {
  static const char *const by_name[] = {"Films", "trips", "\xc3\x89t\xc3\xa9.mp3", "photo.JPG",
    "show 2.MKV", "Show 02b.mkv", "Show 10.mp4", "\xe6\x9d\xb1\xe4\xba\xac.mp4"};
  static const char *const by_newest[] = {"trips", "Films", "photo.JPG",
    "\xe6\x9d\xb1\xe4\xba\xac.mp4", "\xc3\x89t\xc3\xa9.mp3", "show 2.MKV", "Show 02b.mkv",
    "Show 10.mp4"};
  static const char *const by_size[] = {"Films", "trips", "Show 10.mp4", "show 2.MKV",
    "photo.JPG", "Show 02b.mkv", "\xe6\x9d\xb1\xe4\xba\xac.mp4", "\xc3\x89t\xc3\xa9.mp3"};
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/trips", stick);
  utime(path, &(struct utimbuf){900, 900});
  snprintf(path, sizeof path, "%s/Films", stick);
  utime(path, &(struct utimbuf){800, 800});
  expect_order(MEDIA_BY_NAME, by_name, 8, "folders first, numbers and accents in order");
  expect_order(MEDIA_BY_NEWEST, by_newest, 8, "newest first");
  expect_order(MEDIA_BY_SIZE, by_size, 8, "largest first");
  struct media_listing listing;
  media_files_list(stick, "", MEDIA_BY_NAME, &listing);
  expect(listing.has_games && !listing.more, "the Games folder is only a note");
  expect(listing.count == 8 && listing.entries[6].bytes == 10 &&
    listing.entries[6].modified == 100 && listing.entries[6].kind == MEDIA_VIDEO,
    "size, time and kind");
  media_listing_free(&listing);
}

static void test_names(void) {
  expect(media_name_compare("a2", "a10") < 0 && media_name_compare("a02", "a2") != 0,
    "numbers count as numbers");
  expect(media_name_compare("E\xcc\x81" "a", "\xc3\x89" "b") < 0,
    "a letter with a separate accent sorts as the letter");
  char shown[64];
  media_shown_name("good \xe6\x9d\xb1", shown, sizeof shown);
  expect(!strcmp(shown, "good \xe6\x9d\xb1"), "non-Latin names stay");
  media_shown_name("bad \xff\x01", shown, sizeof shown);
  expect(!strcmp(shown, "bad \xef\xbf\xbd\xef\xbf\xbd"), "broken letters show as a mark");
  char long_name[MEDIA_NAME_LIMIT + 1];
  memset(long_name, 'x', sizeof long_name);
  long_name[MEDIA_NAME_LIMIT] = 0;
  char small[8];
  media_shown_name("\xe6\x9d\xb1\xe4\xba\xac\xe6\x9d\xb1", small, sizeof small);
  expect(strlen(small) == 6, "a cut name keeps whole letters");
  expect(!media_path_allowed(long_name), "a name over the limit is refused");
  long_name[MEDIA_NAME_LIMIT - 1] = 0;
  expect(media_path_allowed(long_name), "the longest name of exFAT is allowed");
}

static void test_paths(void) {
  static const char *const refused[] = {"/etc/passwd", "../x.mp4", "a/../../x.mp4", "a//b.mp4",
    "a/", ".hidden/x.mp4", "./x.mp4"};
  for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) {
    int file = -1;
    int64_t bytes = 0;
    expect(media_files_open(stick, refused[i], &file, &bytes) == MEDIA_NOT_FOUND, refused[i]);
  }
  int file = -1;
  int64_t bytes = 0;
  expect(media_files_open(stick, "Show 10.mp4", &file, &bytes) == MEDIA_OK && bytes == 10,
    "a file opens");
  if (file >= 0) close(file);
  expect(media_files_open(stick, "link.mp4", &file, &bytes) == MEDIA_NOT_FOUND, "no file links");
  expect(media_files_open(stick, "linked/passwd", &file, &bytes) == MEDIA_NOT_FOUND,
    "no folder links");
  expect(media_files_open(stick, "pipe.mp4", &file, &bytes) == MEDIA_NOT_FOUND, "no pipes");
  expect(media_files_open(stick, "Films", &file, &bytes) == MEDIA_NOT_FOUND, "no folders");
  struct media_listing listing;
  expect(media_files_list(stick, "linked", MEDIA_BY_NAME, &listing) == MEDIA_NOT_FOUND,
    "no list through a link");
  expect(media_files_list("/nowhere/stick", "", MEDIA_BY_NAME, &listing) == MEDIA_GONE,
    "a stick that is out");
}

static void test_many(void) {
  make_folder(stick, "many");
  char folder[PATH_TEXT];
  snprintf(folder, sizeof folder, "%s/many", stick);
  for (int i = 0; i < MANY_FILES; i++) {
    char name[32];
    snprintf(name, sizeof name, "%d.mp3", i);
    write_at(folder, name, "", 0);
  }
  struct media_listing listing;
  expect(media_files_list(stick, "many", MEDIA_BY_NAME, &listing) == MEDIA_OK, "many files");
  expect(listing.count == MEDIA_LIST_LIMIT && listing.more, "a long folder stops at the limit");
  int ordered = 1;
  for (int i = 1; i < listing.count; i++) {
    ordered = ordered && atoi(listing.entries[i - 1].name) < atoi(listing.entries[i].name);
  }
  expect(ordered, "a long folder is in order");
  media_listing_free(&listing);
}

enum media_answer media_home_list(const char *id, const char *object, enum media_order order,
  struct media_listing *listing) {
  (void)id;
  (void)object;
  (void)order;
  (void)listing;
  return MEDIA_GONE;
}

enum media_answer media_home_find(const char *id, const char *object,
  struct media_source *source) {
  (void)id;
  (void)object;
  (void)source;
  return MEDIA_GONE;
}

int media_home_present(const char *id) {
  (void)id;
  return 0;
}

int media_home_places(struct media_place *out, int limit) {
  (void)out;
  (void)limit;
  return 0;
}

static void test_places(void) {
  char devices[PATH_TEXT];
  char files[PATH_TEXT];
  char mounts[PATH_TEXT];
  snprintf(devices, sizeof devices, "%s/sys", root);
  snprintf(files, sizeof files, "%s/dev", root);
  snprintf(mounts, sizeof mounts, "%s/mounts", root);
  make_folder(root, "sys");
  make_folder(root, "dev");
  static const char *const parts[] = {"sda1", "sdb", "sdb1", "sdb2", "sdc", "sdc1", "sdd"};
  static const char *const sectors[] = {"100", "61000000", "409600", "60000000", "250000000",
    "249000000", "7000000"};
  for (int i = 0; i < 7; i++) {
    make_folder(devices, parts[i]);
    char folder[PATH_TEXT + 16];
    snprintf(folder, sizeof folder, "%s/%s", devices, parts[i]);
    write_at(folder, "size", sectors[i], 0);
    make_folder(folder, "device");
    snprintf(folder, sizeof folder, "%s/%s/device", devices, parts[i]);
    write_at(folder, "vendor", "SanDisk \n", 0);
  }
  char sector[512] = {0};
  memcpy(sector + 3, "EXFAT   ", 8);
  char path[PATH_TEXT + 16];
  snprintf(path, sizeof path, "%s/sdc1", files);
  FILE *device = fopen(path, "w");
  fwrite(sector, 1, sizeof sector, device);
  fclose(device);
  char text[PATH_TEXT * 2];
  snprintf(text, sizeof text, "/dev/sda1 /tmp/sda1 xfs rw 0 0\n/dev/sdb1 %s/efi vfat rw 0 0\n"
    "/dev/sdb2 %s vfat rw 0 0\n", root, stick);
  write_at(root, "mounts", text, 0);
  const struct media_place_sources sources = {{mounts, devices, "/tmp/sda1"}, files};
  struct media_place places[8];
  const int count = media_places_read(&sources, places, 8);
  expect(count == 3, "the small first part of a Mac stick is left out");
  expect(count == 3 && !strcmp(places[0].id, "usb-sdb2") && places[0].readable &&
    !strcmp(places[0].maker, "SanDisk") && places[0].bytes == 30720000000LL, "a stick");
  int unread = 0;
  int exfat = 0;
  for (int i = 1; i < count; i++) {
    unread += !places[i].readable;
    exfat += !strcmp(places[i].format, "exfat") && !strcmp(places[i].id, "usb-sdc1");
  }
  expect(media_place_is_exfat(&sources, "sdc1") && !media_place_is_exfat(&sources, "sdd"),
    "exFAT is known by its first sector");
  expect(unread == 2 && exfat == 1, "sticks that the box can't read, with the format");
  struct media_listing listing;
  expect(media_place_list(&sources, "usb-sdb2", "", MEDIA_BY_NAME, &listing) == MEDIA_OK &&
    listing.count > 0, "a place lists its files");
  media_listing_free(&listing);
  expect(media_place_list(&sources, "usb-sda1", "", MEDIA_BY_NAME, &listing) == MEDIA_GONE,
    "never the box disk");
  snprintf(path, sizeof path, "rm -r %s/sdb2", devices);
  expect(!system(path) && media_place_list(&sources, "usb-sdb2", "", MEDIA_BY_NAME, &listing) ==
    MEDIA_GONE && !media_place_present(&sources, "usb-sdb2"), "a stick that is pulled out");
}

int main(void) {
  if (!mkdtemp(root)) return 1;
  snprintf(stick, sizeof stick, "%s/stick", root);
  make_folder(root, "stick");
  fill_stick();
  test_lists();
  test_names();
  test_paths();
  test_many();
  test_places();
  char command[PATH_TEXT];
  snprintf(command, sizeof command, "rm -rf %s", root);
  if (system(command)) expect(0, "clean up");
  if (failures) return 1;
  printf("media files tests passed\n");
  return 0;
}
