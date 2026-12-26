#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "ad_scan.h"
#include "flat_jpegs.h"
#include "library.h"
#include "outside_stream.h"
#include "player.h"
#include "recording_pictures.h"
#include "recording_pictures_file.h"
#include "recording_state.h"
#include "schedule.h"
#include "sensors.h"
#include "sha256.h"

#define ROOT RECORDING_PICTURES_ROOT
#define SHOW "/recordings/Show.ts"
#define OTHER "/recordings/Other.ts"
#define MADE "/recordings/Made.ts"
#define RECORDING_BYTES 5000
#define SMALL_WIDTH 232
#define SMALL_HEIGHT 130

#define WAIT_FOR(condition) \
  for (int step = 0; step < 400 && !(condition); step++) usleep(25000)

static volatile int tuners_idle = 1;
static volatile int standing_by;
static volatile int recording_gone;
static struct ui_recording shown[3];
static uint32_t pixels[RECORDING_PICTURE_WIDTH_LIMIT * RECORDING_PICTURE_HEIGHT_LIMIT];
static int failures;

static void prepare(void);
static void write_file(const char *path, const char *text, size_t size, mode_t mode);
static void write_pictures(const char *recording, int complete, int count);
static void pictures_path(const char *recording, char *out, size_t size);
static void test_reader(void);
static void test_no_pictures(void);
static void test_damaged_file(void);
static void test_on_demand(void);
static void test_live_tv_stops_the_maker(void);
static void test_recording_stops_the_maker(void);
static void test_forget(void);
static void test_off_switch(void);
static void test_idle(void);
static enum recording_picture_state read_at(int seconds, int width, int height);
static enum recording_picture_state settle_at(int seconds);
static int maker_runs(void);
static int maker_asked(const char *text);
static int is_standing_by(void);
static int idle_seconds(void);
static int are_tuners_idle(void);
static void expect(int condition, const char *what);

int main(void) {
  prepare();
  const struct recording_pictures_hooks hooks = {is_standing_by, idle_seconds, are_tuners_idle};
  expect(!recording_pictures_start(&hooks), "it starts");
  struct stat folder;
  expect(!stat(RECORDING_PICTURES_DIRECTORY, &folder) && (folder.st_mode & 0777) == 0700,
    "only root opens the folder");
  test_reader();
  test_no_pictures();
  test_damaged_file();
  test_on_demand();
  test_live_tv_stops_the_maker();
  test_recording_stops_the_maker();
  test_forget();
  test_off_switch();
  test_idle();
  if (failures) return 1;
  printf("recording_pictures_test: ok\n");
  return 0;
}

static void prepare(void) {
  mkdir(PICTURES_TEST_FOLDER, 0755);
  mkdir(RECORDING_PICTURES_DIRECTORY, 0755);
  mkdir(ROOT "/recordings", 0755);
  unlink(RECORDING_PICTURES_OFF_SWITCH);
  unlink(ROOT "/asked");
  static char bytes[RECORDING_BYTES];
  const char *const paths[] = {SHOW, OTHER, MADE};
  for (int i = 0; i < 3; i++) {
    char path[256];
    snprintf(path, sizeof path, "%s%s", ROOT, paths[i]);
    write_file(path, bytes, sizeof bytes, 0644);
    pictures_path(paths[i], path, sizeof path);
    unlink(path);
    shown[i] = (struct ui_recording){.duration_seconds = 60, .stop_time = time(NULL) - 1000 - i};
    snprintf(shown[i].path, sizeof shown[i].path, "%s", paths[i]);
    snprintf(shown[i].uuid, sizeof shown[i].uuid, "%d", i);
  }
  static const char maker[] = "#!/bin/sh\necho \"$$ $*\" > " ROOT "/asked\nexec sleep 30\n";
  write_file(RECORDING_PICTURES_RUNNER, maker, sizeof maker - 1, 0755);
  write_pictures(MADE, 1, 6);
}

static void write_file(const char *path, const char *text, size_t size, mode_t mode) {
  const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
  if (fd < 0 || write(fd, text, size) != (ssize_t)size) {
    fprintf(stderr, "recording_pictures_test: cannot write %s\n", path);
    exit(1);
  }
  close(fd);
}

static void write_pictures(const char *recording, int complete, int count) {
  char path[256];
  char recorded[256];
  struct pictures_header header;
  struct pictures_slot none[6] = {{0}};
  pictures_path(recording, path, sizeof path);
  snprintf(recorded, sizeof recorded, "%s%s", ROOT, recording);
  const int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
  pictures_file_describe(&header, recorded, RECORDING_BYTES, 60);
  pictures_file_create(fd, &header);
  uint32_t end = pictures_file_end(&header, none);
  for (int i = 0; i < count; i++) {
    const int red = i % 2 == 0;
    struct pictures_slot slot = {.time_ms = i * 10000 + 400, .offset = end,
      .length = red ? sizeof red_jpeg : sizeof blue_jpeg};
    pictures_file_add_picture(fd, (uint32_t)i, &slot, red ? red_jpeg : blue_jpeg);
    end += slot.length;
  }
  header.complete = (uint32_t)complete;
  pictures_file_write_header(fd, &header);
  close(fd);
}

static void pictures_path(const char *recording, char *out, size_t size) {
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  char hex[2 * SHA256_BYTES + 1];
  sha256_start(&hash);
  sha256_add(&hash, recording, strlen(recording));
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  snprintf(out, size, "%s/%.32s.pictures", RECORDING_PICTURES_DIRECTORY, hex);
}

static void test_reader(void) {
  recording_pictures_watch(&shown[2], 0);
  expect(settle_at(11) == RECORDING_PICTURE_READY, "a picture arrives");
  expect((pixels[SMALL_WIDTH * 60 + 100] & 0xff) > 200, "it is the blue one at 10 s");
  int64_t shown_ms = 10400;
  pixels[0] = 1;
  const struct recording_picture_request same = {11000, SMALL_WIDTH, SMALL_HEIGHT};
  expect(recording_pictures_read(&same, pixels, &shown_ms) == RECORDING_PICTURE_READY &&
    pixels[0] == 1, "a picture on the screen is not copied again");
  expect(settle_at(20) == RECORDING_PICTURE_READY &&
    (pixels[SMALL_WIDTH * 60 + 100] >> 16 & 0xff) > 200, "and the red one at 20 s");
  expect(read_at(-5, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_OUTSIDE, "before the start");
  expect(read_at(90, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_OUTSIDE, "past the end");
  expect(read_at(20, 4000, 4000) == RECORDING_PICTURE_NONE, "a silly size is refused");
  WAIT_FOR(read_at(30, 348, 195) == RECORDING_PICTURE_READY);
  expect(read_at(30, 348, 195) == RECORDING_PICTURE_READY, "the 1080p size works");
  WAIT_FOR(read_at(30, 360, 203) == RECORDING_PICTURE_READY);
  expect(read_at(30, 360, 203) == RECORDING_PICTURE_READY, "and a size over the stored one");
  int64_t prepared_ms = RECORDING_PICTURE_NOT_SHOWN;
  const struct recording_picture_request ahead = {50000, SMALL_WIDTH, SMALL_HEIGHT};
  recording_pictures_prepare(&ahead);
  usleep(300000);
  expect(recording_pictures_read(&ahead, pixels, &prepared_ms) == RECORDING_PICTURE_READY &&
    prepared_ms == 50400, "a prepared picture is ready at the first read");
  const struct recording_picture_request outside = {90000, SMALL_WIDTH, SMALL_HEIGHT};
  recording_pictures_prepare(&outside);
  expect(!maker_runs(), "a finished file needs no maker");
  recording_pictures_leave();
  expect(read_at(20, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_NONE,
    "nothing is readable once playback stops");
}

static void test_no_pictures(void) {
  tuners_idle = 0;
  usleep(700000);
  recording_pictures_watch(&shown[0], 0);
  usleep(700000);
  expect(read_at(10, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_NONE,
    "no file and a busy tuner: no pictures");
  expect(!maker_runs(), "nothing is made while a tuner works");
  recording_pictures_leave();
  tuners_idle = 1;
}

static void test_damaged_file(void) {
  char path[256];
  pictures_path(MADE, path, sizeof path);
  tuners_idle = 0;
  const int fd = open(path, O_WRONLY);
  struct stat facts;
  fstat(fd, &facts);
  expect(pwrite(fd, "damage", 6, facts.st_size - 100) == 6, "damage is done");
  close(fd);
  recording_pictures_watch(&shown[2], 0);
  WAIT_FOR(read_at(50, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_NONE &&
    access(path, F_OK));
  expect(access(path, F_OK) != 0, "a damaged file is removed, to be made again");
  recording_pictures_leave();
  tuners_idle = 1;
}

static void test_on_demand(void) {
  recording_pictures_watch(&shown[0], 40000);
  WAIT_FOR(maker_asked("Show.ts"));
  expect(maker_asked("Show.ts"), "the maker starts for the recording that plays");
  expect(maker_asked(" 60 40"), "from the play position");
  expect(read_at(40, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_WAITING,
    "pictures on the way show as not ready");
  write_pictures(SHOW, 0, 4);
  expect(settle_at(30) == RECORDING_PICTURE_READY, "a file still being made is readable");
  expect(read_at(55, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_WAITING,
    "with a gap where nothing is made yet");
}

static void test_live_tv_stops_the_maker(void) {
  expect(maker_runs(), "the maker still runs");
  recording_pictures_leave();
  WAIT_FOR(!maker_runs());
  expect(!maker_runs(), "live TV stops it");
  expect(read_at(30, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_NONE,
    "and hides the pictures");
}

static void test_recording_stops_the_maker(void) {
  unlink(ROOT "/asked");
  recording_pictures_watch(&shown[1], 0);
  WAIT_FOR(maker_asked("Other.ts"));
  expect(maker_runs(), "a second maker runs");
  tuners_idle = 0;
  WAIT_FOR(!maker_runs());
  expect(!maker_runs(), "a tuner that starts stops it");
  tuners_idle = 1;
  unlink(ROOT "/asked");
  WAIT_FOR(maker_asked("Other.ts"));
  expect(maker_runs(), "it goes on when the tuner rests");
}

static void test_forget(void) {
  char path[256];
  write_pictures(OTHER, 0, 2);
  pictures_path(OTHER, path, sizeof path);
  recording_gone = 1;
  recording_pictures_forget(OTHER);
  expect(access(path, F_OK) != 0, "the pictures go with the recording");
  expect(!maker_runs(), "and so does the maker");
  unlink(ROOT "/asked");
  usleep(1200000);
  expect(access(ROOT "/asked", F_OK) != 0, "which does not start again for a deleted recording");
  recording_pictures_leave();
  recording_gone = 0;
}

static void test_off_switch(void) {
  unlink(ROOT "/asked");
  write_file(RECORDING_PICTURES_OFF_SWITCH, "", 0, 0644);
  recording_pictures_watch(&shown[0], 0);
  usleep(1200000);
  expect(!maker_runs() && access(ROOT "/asked", F_OK), "the switch file stops the maker");
  expect(read_at(30, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_NONE, "and the reader");
  unlink(RECORDING_PICTURES_OFF_SWITCH);
  recording_pictures_leave();
}

static void test_idle(void) {
  standing_by = 1;
  WAIT_FOR(maker_asked("Show.ts"));
  expect(maker_asked("Show.ts"), "standby makes the newest recording first");
  standing_by = 0;
  WAIT_FOR(!maker_runs());
  expect(!maker_runs(), "use of the box stops it");
}

static enum recording_picture_state settle_at(int seconds) {
  WAIT_FOR(read_at(seconds, SMALL_WIDTH, SMALL_HEIGHT) == RECORDING_PICTURE_READY);
  return read_at(seconds, SMALL_WIDTH, SMALL_HEIGHT);
}

static enum recording_picture_state read_at(int seconds, int width, int height) {
  int64_t shown_ms = RECORDING_PICTURE_NOT_SHOWN;
  const struct recording_picture_request request = {(int64_t)seconds * 1000, width, height};
  return recording_pictures_read(&request, pixels, &shown_ms);
}

static int maker_runs(void) {
  FILE *file = fopen(ROOT "/asked", "r");
  int pid = 0;
  const int read = file && fscanf(file, "%d", &pid) == 1;
  if (file) fclose(file);
  return read && kill(pid, 0) == 0;
}

static int maker_asked(const char *text) {
  char line[1024] = "";
  FILE *file = fopen(ROOT "/asked", "r");
  if (!file) return 0;
  const int read = fgets(line, sizeof line, file) != NULL;
  fclose(file);
  return read && strstr(line, text) != NULL;
}

static int is_standing_by(void) {
  return standing_by;
}

static int idle_seconds(void) {
  return 0;
}

static int are_tuners_idle(void) {
  return tuners_idle;
}

int ad_scan_working(void) {
  return 0;
}

int library_recordings_now(void) {
  return 0;
}

void library_copy(struct library_snapshot *snapshot) {
  memcpy(snapshot->recordings, shown, sizeof shown);
  snapshot->recording_count = 3;
}

void schedule_copy(struct schedule_snapshot *snapshot) {
  snapshot->recording_count = 0;
}

int outside_stream_active(void) {
  return 0;
}

void player_read(struct player_view *view) {
  memset(view, 0, sizeof *view);
}

int sensors_box_celsius_now(void) {
  return 60;
}

int recording_state_gone(const char *uuid) {
  (void)uuid;
  return recording_gone;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "recording_pictures_test: %s\n", what);
}
