#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "recording_pictures_file.h"
#include "recording_pictures_rules.h"

#define RECORDING "/recordings/Show.ts"

static int failures;
static char path[64];

static void test_describe(void);
static void test_round_trip(void);
static void test_damage(void);
static void test_bounds(void);
static void test_nearest(void);
static void test_rules(void);
static void test_heat(void);
static int fresh_file(struct pictures_header *header, int seconds);
static void poke(int fd, long offset);
static struct pictures_inputs quiet_box(void);
static void expect(int condition, const char *what);

int main(void) {
  snprintf(path, sizeof path, "/tmp/recording-pictures-file-%d", (int)getpid());
  test_describe();
  test_round_trip();
  test_damage();
  test_bounds();
  test_nearest();
  test_rules();
  test_heat();
  unlink(path);
  if (failures) return 1;
  printf("recording_pictures_file_test: ok\n");
  return 0;
}

static void test_describe(void) {
  struct pictures_header header;
  expect(!pictures_file_describe(&header, RECORDING, 9, 3600) && header.slots == 360,
    "an hour has 360 places");
  expect(!pictures_file_describe(&header, RECORDING, 9, 3601) && header.slots == 361,
    "a started step gets a place");
  expect(!pictures_file_describe(&header, RECORDING, 9, 40 * 3600) &&
    header.slots <= PICTURES_SLOT_LIMIT, "a very long recording keeps the slot limit");
  expect(pictures_file_describe(&header, RECORDING, 9, 0), "no length is refused");
  expect(pictures_file_describe(&header, RECORDING, 9, 1 << 30), "a silly length is refused");
  char long_path[PICTURES_PATH_LIMIT + 1];
  memset(long_path, 'a', sizeof long_path - 1);
  long_path[sizeof long_path - 1] = 0;
  expect(pictures_file_describe(&header, long_path, 9, 60), "a long path is refused");
}

static void test_round_trip(void) {
  struct pictures_header header;
  struct pictures_header seen;
  struct pictures_slot slots[8];
  const int fd = fresh_file(&header, 60);
  expect(!pictures_file_read_header(fd, &seen) && seen.slots == 6 && !seen.complete,
    "the header reads back");
  expect(!pictures_file_read_slots(fd, &seen, slots) && !pictures_file_ready_count(slots, 6),
    "a new file has no pictures");
  uint8_t bytes[100];
  memset(bytes, 7, sizeof bytes);
  struct pictures_slot slot = {.time_ms = 20500, .offset = pictures_file_end(&header, slots),
    .length = sizeof bytes};
  expect(!pictures_file_add_picture(fd, 2, &slot, bytes), "a picture is added");
  uint8_t read_back[PICTURES_PICTURE_LIMIT];
  expect(!pictures_file_read_slots(fd, &seen, slots) &&
    !pictures_file_read_picture(fd, &slots[2], read_back) &&
    !memcmp(bytes, read_back, sizeof bytes), "the picture reads back");
  expect(pictures_file_end(&header, slots) == slot.offset + sizeof bytes,
    "the next picture goes after it");
  slots[2].time_ms++;
  expect(pictures_file_read_picture(fd, &slots[2], read_back), "a wrong time is noticed");
  close(fd);
}

static void test_damage(void) {
  struct pictures_header header;
  struct pictures_header seen;
  struct pictures_slot slots[8] = {{0}};
  uint8_t bytes[100] = {1};
  uint8_t read_back[PICTURES_PICTURE_LIMIT];
  int fd = fresh_file(&header, 60);
  struct pictures_slot slot = {.offset = pictures_file_end(&header, slots), .length = 100};
  pictures_file_add_picture(fd, 0, &slot, bytes);
  poke(fd, slot.offset + 50);
  expect(pictures_file_read_picture(fd, &slot, read_back), "a damaged picture is refused");
  expect(!ftruncate(fd, slot.offset + 20) && pictures_file_read_picture(fd, &slot, read_back),
    "a cut picture is refused");
  slot.length = PICTURES_PICTURE_LIMIT + 1;
  pictures_file_write_slot(fd, 0, &slot);
  expect(pictures_file_read_slots(fd, &header, slots), "a length over the limit is refused");
  poke(fd, 12);
  expect(pictures_file_read_header(fd, &seen), "a damaged header is refused");
  expect(!ftruncate(fd, 30) && pictures_file_read_header(fd, &seen), "a cut header is refused");
  expect(!ftruncate(fd, 0) && pictures_file_read_header(fd, &seen), "an empty file is refused");
  close(fd);
}

static void test_bounds(void) {
  struct pictures_header header;
  const int fd = fresh_file(&header, 60);
  uint8_t bytes[4] = {0};
  struct pictures_slot slot = {.offset = PICTURES_FILE_LIMIT - 2, .length = 4};
  expect(pictures_file_add_picture(fd, 0, &slot, bytes), "the file limit holds");
  slot = (struct pictures_slot){.offset = 5000, .length = 0};
  expect(pictures_file_add_picture(fd, 0, &slot, bytes), "an empty picture is refused");
  close(fd);
}

static void test_nearest(void) {
  const struct pictures_slot slots[] = {
    {.time_ms = 100, .state = PICTURES_SLOT_READY}, {.time_ms = 10000},
    {.time_ms = 21000, .state = PICTURES_SLOT_READY},
    {.time_ms = 30000, .state = PICTURES_SLOT_FAILED},
  };
  expect(pictures_file_nearest(slots, 4, 9000, 15000) == 0, "the nearer picture wins");
  expect(pictures_file_nearest(slots, 4, 12000, 15000) == 2, "empty places are passed over");
  expect(pictures_file_nearest(slots, 4, 30000, 15000) == 2, "failed places are passed over");
  expect(pictures_file_nearest(slots, 4, 60000, 15000) == -1, "a far picture does not count");
  expect(pictures_file_nearest(slots, 0, 0, 15000) == -1, "no pictures, no answer");
}

static void test_rules(void) {
  int hot = 0;
  struct pictures_inputs inputs = quiet_box();
  expect(pictures_decide(&inputs, &hot) == PICTURES_RUN_IDLE, "standby makes pictures");
  inputs.ad_scan_working = 1;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_AD_SCAN, "one disk job at a time");
  inputs = quiet_box();
  inputs.standing_by = 0;
  inputs.idle_seconds = PICTURES_IDLE_SECONDS - 1;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_USE, "the menu in use waits");
  inputs.idle_seconds = PICTURES_IDLE_SECONDS;
  expect(pictures_decide(&inputs, &hot) == PICTURES_RUN_IDLE, "an idle menu does not");
  inputs.playing = 1;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_TV, "playback waits");
  inputs.watched_needs_pictures = 1;
  expect(pictures_decide(&inputs, &hot) == PICTURES_RUN_WATCHED, "but not for its own pictures");
  inputs.recording_now = 1;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_RECORDING, "a recording stops all");
  inputs.recording_now = 0;
  inputs.next_recording_start = inputs.now + PICTURES_RECORDING_LEAD_SECONDS;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_RECORDING, "so does one about to start");
  inputs.next_recording_start++;
  expect(pictures_decide(&inputs, &hot) == PICTURES_RUN_WATCHED, "a later one does not");
  inputs.free_bytes = PICTURES_FREE_BYTES_FLOOR - 1;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_DISK, "a full disk waits");
  inputs.switched_off = 1;
  expect(pictures_decide(&inputs, &hot) == PICTURES_OFF, "the switch file wins");
}

static void test_heat(void) {
  int hot = 0;
  struct pictures_inputs inputs = quiet_box();
  inputs.celsius = PICTURES_STOP_CELSIUS;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_HEAT, "88 stops");
  inputs.celsius = PICTURES_RESUME_CELSIUS + 1;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_HEAT, "83 still waits");
  inputs.celsius = PICTURES_RESUME_CELSIUS;
  expect(pictures_decide(&inputs, &hot) == PICTURES_RUN_IDLE, "82 goes on");
  inputs.celsius = 0;
  expect(pictures_decide(&inputs, &hot) == PICTURES_WAIT_HEAT, "no reading waits");
}

static int fresh_file(struct pictures_header *header, int seconds) {
  const int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (fd < 0 || pictures_file_describe(header, RECORDING, 1234, seconds) ||
    pictures_file_create(fd, header)) {
    fprintf(stderr, "recording_pictures_file_test: no file\n");
    exit(1);
  }
  return fd;
}

static void poke(int fd, long offset) {
  uint8_t byte = 0;
  expect(pread(fd, &byte, 1, offset) == 1, "poke reads");
  byte ^= 0x5a;
  expect(pwrite(fd, &byte, 1, offset) == 1, "poke writes");
}

static struct pictures_inputs quiet_box(void) {
  return (struct pictures_inputs){.now = 1797159600, .celsius = 70, .standing_by = 1,
    .free_bytes = 100LL << 30};
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "recording_pictures_file_test: %s\n", what);
}
