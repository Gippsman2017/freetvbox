#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>

int fake_statvfs(const char *path, struct statvfs *disk);

#include "../timeshift.c"

#define VIDEO_PID 0x101
#define PMT_PID 0x100
#define READ_STEP_MS 500
#define PACKETS_PER_TABLE 20
#define PTS_STEP 45000
#define MINUTE_MS 60000LL
#define HOUR_MS (60 * MINUTE_MS)
#define POLL_US 1000
#define GIVE_UP_POLLS 60000
#define QUIET_MS 1000
#define SEGMENT_BYTES_ABOUT ((int64_t)(HOUR_MS / READ_STEP_MS / 6) * TS_PACKET)
#define HOUR_BYTES_ABOUT (SEGMENT_BYTES_ABOUT * 6)
#define WANTED_FREE ((int64_t)FREE_FLOOR_BYTES + 100 * HOUR_BYTES_ABOUT)
#define PLENTY (2 * (int64_t)GIGABYTE + WANTED_FREE)

struct freetvboxd_tap {
  unsigned reads;
  unsigned char counter;
  uint32_t pts;
  unsigned char packet[TS_PACKET * 2];
};

static struct freetvboxd_tap tap;
static pthread_mutex_t clock_lock = PTHREAD_MUTEX_INITIALIZER;
static int64_t clock_ms = HOUR_MS;
static int64_t feed_until_ms;
static int64_t disk_bytes = PLENTY;
static atomic_int captions_tuner = -1;
static int failures;

static void test_one_hour(void);
static void test_four_hours(void);
static void test_short_of_space(void);
static void test_reader_of_a_deleted_part(void);
static void *send_old_part(void *argument);
static int64_t read_to_the_live_edge(int client);
static void test_nearly_full(void);
static void test_space_comes_back(void);
static void test_space_back_after_a_full_start(void);
static void test_captions_without_live_pause(void);
static int captions_fed(int wanted);
static void test_choice_rules(void);
static int decide(struct timeshift_length *length, int chosen, int64_t free, int64_t held,
  int64_t bytes_per_hour);
static void start_buffer(int hours);
static void end_buffer(const char *test);
static void feed(int64_t ms);
static void pass(int64_t ms);
static void set_disk(int64_t bytes);
static int64_t kept_minutes(void);
static int64_t files_bytes(void);
static void expect(int condition, const char *test, const char *what);
static void write_pat(unsigned char *packet);
static void write_pmt(unsigned char *packet);
static void write_picture(unsigned char *packet, unsigned char counter, uint32_t pts);

int main(void) {
  mkdir(TIMESHIFT_BASE, 0755);
  timeshift_clear_leftovers();
  test_choice_rules();
  test_one_hour();
  test_four_hours();
  test_short_of_space();
  test_reader_of_a_deleted_part();
  test_nearly_full();
  test_space_comes_back();
  test_space_back_after_a_full_start();
  test_captions_without_live_pause();
  if (failures) {
    printf("timeshift_length_test: %d failed\n", failures);
    return 1;
  }
  printf("timeshift_length_test: all passed\n");
  return 0;
}

static void test_choice_rules(void) {
  const char *test = "rules";
  expect(timeshift_hours_choice(2) == 2, test, "2 hours is a choice");
  expect(timeshift_hours_choice(3) == 2, test, "3 hours falls back to the default");
  struct timeshift_length length = {1, 1, TIMESHIFT_NOT_SHORTENED};
  expect(decide(&length, 4, 10, 0, 0) == 4, test, "unknown sizes keep the choice");
  expect(decide(&length, 4, 220, 40, 10) == 4, test, "22 hours free keeps 4 hours");
  expect(decide(&length, 4, 219, 50, 10) == 1, test, "under 22 hours free gives 1 hour");
  expect(decide(&length, 4, 254, 15, 10) == 1, test, "the space it freed changes nothing");
  expect(decide(&length, 4, 264, 14, 10) == 1, test, "a little more space changes nothing");
  expect(decide(&length, 4, 264, 15, 10) == 4, test, "an hour more space brings 4 hours back");
  expect(decide(&length, 4, 219, 50, 10) == 1, test, "it is short again");
  expect(decide(&length, 2, 254, 15, 10) == 2, test, "a shorter choice that fits applies");
  expect(decide(&length, 1, 5, 15, 10) == 1, test, "1 hour is the shortest");
  expect(decide(&length, 4, 235, 15, 10) == 1, test, "a longer choice that does not fit waits");
  expect(decide(&length, 4, 245, 15, 10) == 4, test, "it applies when it fits");
}

static int decide(struct timeshift_length *length, int chosen, int64_t free, int64_t held,
  int64_t bytes_per_hour) {
  const struct timeshift_space space = {free, held, bytes_per_hour, 22 * bytes_per_hour};
  timeshift_length_decide(length, chosen, &space);
  return length->hours;
}

static void test_one_hour(void) {
  const char *test = "1 hour";
  start_buffer(1);
  feed(3 * HOUR_MS);
  expect(kept_minutes() >= 60 && kept_minutes() <= 71, test, "60 to 70 minutes are kept");
  expect(timeshift_held_bytes() == files_bytes(), test, "the size matches the files");
  end_buffer(test);
}

static void test_four_hours(void) {
  const char *test = "4 hours";
  start_buffer(4);
  feed(5 * HOUR_MS);
  expect(kept_minutes() >= 240 && kept_minutes() <= 251, test, "240 to 250 minutes are kept");
  expect(timeshift_held_bytes() == files_bytes(), test, "the size matches the files");
  struct timeshift_spot spot;
  const int64_t wanted = timeshift_now_ms() - 235 * MINUTE_MS;
  expect(!timeshift_find(wanted, &spot), test, "a moment 235 minutes ago is found");
  expect(spot.started_ms + spot.offset_ms == wanted, test, "it is the right moment");
  timeshift_set_limits(2, HOUR_BYTES_ABOUT, WANTED_FREE);
  feed(MINUTE_MS);
  expect(kept_minutes() >= 120 && kept_minutes() <= 131, test, "2 hours apply within a minute");
  end_buffer(test);
}

static void test_short_of_space(void) {
  const char *test = "short of space";
  start_buffer(4);
  feed(5 * HOUR_MS);
  set_disk(WANTED_FREE + timeshift_held_bytes() - 1);
  timeshift_set_limits(4, HOUR_BYTES_ABOUT, WANTED_FREE);
  expect(timeshift_hours_now() == 1, test, "the length falls to 1 hour");
  feed(MINUTE_MS);
  expect(kept_minutes() >= 60 && kept_minutes() <= 71, test, "1 hour is kept");
  expect(timeshift_ready(), test, "live pause still works");
  for (int i = 0; i < 5; i++) {
    timeshift_set_limits(4, HOUR_BYTES_ABOUT, WANTED_FREE);
    expect(timeshift_hours_now() == 1, test, "the space it freed does not bring 4 hours back");
    feed(MINUTE_MS);
  }
  set_disk(PLENTY);
  timeshift_set_limits(4, HOUR_BYTES_ABOUT, WANTED_FREE);
  expect(timeshift_hours_now() == 4, test, "new space brings 4 hours back");
  end_buffer(test);
}

static void test_reader_of_a_deleted_part(void) {
  const char *test = "reader of a deleted part";
  start_buffer(4);
  feed(5 * HOUR_MS);
  int ends[2];
  expect(!socketpair(AF_UNIX, SOCK_STREAM, 0, ends), test, "the player connects");
  pthread_t sender;
  pthread_create(&sender, NULL, send_old_part, &ends[0]);
  struct pollfd first = {ends[1], POLLIN, 0};
  expect(poll(&first, 1, GIVE_UP_POLLS) == 1, test, "it plays 235 minutes behind");
  set_disk(WANTED_FREE + timeshift_held_bytes() - 1);
  timeshift_set_limits(4, HOUR_BYTES_ABOUT, WANTED_FREE);
  feed(MINUTE_MS);
  expect(kept_minutes() <= 71, test, "little space deletes its part");
  expect(read_to_the_live_edge(ends[1]) >= HOUR_BYTES_ABOUT * 9 / 10, test,
    "it goes on with the oldest part that is left");
  close(ends[1]);
  set_disk(PLENTY);
  end_buffer(test);
  pthread_join(sender, NULL);
  close(ends[0]);
}

static void *send_old_part(void *argument) {
  const int client = *(const int *)argument;
  timeshift_stream(client, timeshift_now_ms() - 235 * MINUTE_MS);
  return NULL;
}

static int64_t read_to_the_live_edge(int client) {
  static unsigned char data[STREAM_CHUNK];
  struct pollfd ready = {client, POLLIN, 0};
  int64_t total = 0;
  while (poll(&ready, 1, QUIET_MS) == 1) {
    const ssize_t got = read(client, data, sizeof data);
    if (got <= 0) break;
    total += got;
  }
  return total;
}

static void test_nearly_full(void) {
  const char *test = "nearly full";
  start_buffer(4);
  feed(5 * HOUR_MS);
  set_disk((int64_t)FREE_FLOOR_BYTES + timeshift_held_bytes() - SEGMENT_BYTES_ABOUT * 3 / 2);
  const int64_t before = kept_minutes();
  feed(MINUTE_MS);
  expect(kept_minutes() < before && kept_minutes() > before - 40, test,
    "only the oldest part is deleted");
  expect(timeshift_ready() && !timeshift_disk_full(), test, "live pause still works");
  set_disk((int64_t)FREE_FLOOR_BYTES - 1);
  feed(MINUTE_MS);
  expect(!timeshift_ready() && timeshift_disk_full(), test, "a full disk stops it with a reason");
  end_buffer(test);
  set_disk((int64_t)FREE_FLOOR_BYTES);
  start_buffer(1);
  usleep(POLL_US * 50);
  expect(timeshift_disk_full(), test, "a full disk gives the reason at the start");
  end_buffer(test);
  set_disk(PLENTY);
  start_buffer(1);
  feed(MINUTE_MS);
  expect(!timeshift_disk_full() && timeshift_ready(), test, "it works again with space");
  end_buffer(test);
}

static void test_space_comes_back(void) {
  const char *test = "space comes back";
  start_buffer(1);
  feed(30 * MINUTE_MS);
  expect(!timeshift_restart_with_space(), test, "a working buffer is left alone");
  set_disk((int64_t)FREE_FLOOR_BYTES - 1);
  feed(MINUTE_MS);
  expect(timeshift_disk_full(), test, "a full disk stops it");
  pass(MINUTE_MS);
  expect(!timeshift_restart_with_space() && timeshift_disk_full(), test,
    "a disk that is still full keeps the reason");
  set_disk((int64_t)(FREE_FLOOR_BYTES + START_HEADROOM_BYTES / 2) + timeshift_held_bytes());
  pass(MINUTE_MS);
  expect(!timeshift_restart_with_space() && timeshift_disk_full(), test,
    "too little space keeps the reason");
  set_disk(PLENTY);
  expect(!timeshift_restart_with_space(), test, "the disk is checked every 30 seconds");
  pass(DISK_CHECK_MS);
  memset(&tap, 0, sizeof tap);
  expect(timeshift_restart_with_space() && !timeshift_disk_full(), test,
    "enough space clears the reason");
  feed(5 * MINUTE_MS);
  expect(timeshift_ready() && kept_minutes() <= 5, test, "live pause starts again from now");
  end_buffer(test);
  pass(MINUTE_MS);
  expect(!timeshift_restart_with_space(), test, "nothing starts without a channel");
}

static void test_space_back_after_a_full_start(void) {
  const char *test = "full at the start";
  set_disk((int64_t)FREE_FLOOR_BYTES);
  start_buffer(1);
  int polls = 0;
  while (!timeshift_disk_full() && polls++ < GIVE_UP_POLLS) usleep(POLL_US);
  set_disk(PLENTY);
  pass(DISK_CHECK_MS);
  expect(timeshift_restart_with_space(), test, "enough space starts live pause");
  feed(MINUTE_MS);
  expect(timeshift_ready() && !timeshift_disk_full(), test, "live pause works");
  end_buffer(test);
}

static void test_captions_without_live_pause(void) {
  const char *test = "captions";
  start_buffer(1);
  feed(MINUTE_MS);
  expect(captions_tuner == -1, test, "live pause hands them their data");
  set_disk((int64_t)FREE_FLOOR_BYTES - 1);
  feed(MINUTE_MS);
  expect(timeshift_disk_full() && captions_fed(1), test, "they go on when a full disk stops it");
  pass(DISK_CHECK_MS);
  set_disk(PLENTY);
  memset(&tap, 0, sizeof tap);
  expect(timeshift_restart_with_space() && captions_fed(0), test,
    "live pause takes over again with space");
  end_buffer(test);
  set_disk((int64_t)FREE_FLOOR_BYTES);
  start_buffer(1);
  expect(captions_fed(1), test, "they start with a disk that is already full");
  end_buffer(test);
  expect(captions_fed(0), test, "they stop with the channel");
  set_disk(PLENTY);
}

static int captions_fed(int wanted) {
  int polls = 0;
  while ((captions_tuner >= 0) != wanted && polls++ < GIVE_UP_POLLS) usleep(POLL_US);
  return (captions_tuner >= 0) == wanted;
}

static void start_buffer(int hours) {
  memset(&tap, 0, sizeof tap);
  pthread_mutex_lock(&clock_lock);
  clock_ms += MINUTE_MS;
  pthread_mutex_unlock(&clock_lock);
  timeshift_set_limits(hours, HOUR_BYTES_ABOUT, WANTED_FREE);
  const struct timeshift_pids pids = {VIDEO_PID, 0, VIDEO_PID, TIMESHIFT_H264};
  expect(!timeshift_begin(0, &pids), "start", "the buffer starts");
}

static void end_buffer(const char *test) {
  timeshift_end();
  int polls = 0;
  while (timeshift_held_bytes() && polls++ < GIVE_UP_POLLS) usleep(POLL_US);
  expect(!timeshift_held_bytes(), test, "nothing is held after the end");
}

static void feed(int64_t ms) {
  pthread_mutex_lock(&clock_lock);
  feed_until_ms = clock_ms + ms;
  pthread_mutex_unlock(&clock_lock);
  int polls = 0;
  while (polls++ < GIVE_UP_POLLS) {
    pthread_mutex_lock(&clock_lock);
    const int done = feed_until_ms == 0;
    pthread_mutex_unlock(&clock_lock);
    pthread_mutex_lock(&timeshift_lock);
    const int stopped = disk_full;
    pthread_mutex_unlock(&timeshift_lock);
    if (done || stopped) break;
    usleep(POLL_US);
  }
  if (!timeshift_disk_full()) return;
  polls = 0;
  while (timeshift_ready() && polls++ < GIVE_UP_POLLS) usleep(POLL_US);
}

static void pass(int64_t ms) {
  pthread_mutex_lock(&clock_lock);
  clock_ms += ms;
  pthread_mutex_unlock(&clock_lock);
}

static void set_disk(int64_t bytes) {
  pthread_mutex_lock(&clock_lock);
  disk_bytes = bytes;
  pthread_mutex_unlock(&clock_lock);
}

static int64_t kept_minutes(void) {
  return (timeshift_now_ms() - timeshift_oldest_ms()) / MINUTE_MS;
}

static int64_t files_bytes(void) {
  int64_t total = 0;
  for (int i = 0; i < segment_count; i++) {
    char path[TIMESHIFT_PATH_TEXT];
    struct stat file;
    segment_path(session_directory, segments[i].number, path, sizeof path);
    if (!stat(path, &file)) total += file.st_size;
  }
  return total;
}

int fake_statvfs(const char *path, struct statvfs *disk) {
  (void)path;
  memset(disk, 0, sizeof *disk);
  const int64_t held = timeshift_held_bytes();
  pthread_mutex_lock(&clock_lock);
  const int64_t left = disk_bytes - held;
  pthread_mutex_unlock(&clock_lock);
  disk->f_frsize = 4096;
  disk->f_bavail = (fsblkcnt_t)(left < 0 ? 0 : left / 4096);
  return 0;
}

int64_t monotonic_ms(void) {
  pthread_mutex_lock(&clock_lock);
  const int64_t now = clock_ms;
  pthread_mutex_unlock(&clock_lock);
  return now;
}

struct freetvboxd_tap *freetvboxd_tap_open(int tag, const uint16_t *pids, unsigned count) {
  (void)tag;
  (void)pids;
  (void)count;
  return &tap;
}

int freetvboxd_tap_add_pids(struct freetvboxd_tap *t, const uint16_t *pids, unsigned count) {
  (void)t;
  (void)pids;
  (void)count;
  return 0;
}

int freetvboxd_tap_read(struct freetvboxd_tap *t, const void **data, uint32_t *size) {
  pthread_mutex_lock(&clock_lock);
  const int feeding = clock_ms < feed_until_ms;
  if (feeding) clock_ms += READ_STEP_MS;
  else feed_until_ms = 0;
  pthread_mutex_unlock(&clock_lock);
  *data = feeding ? t->packet : NULL;
  *size = 0;
  if (!feeding) return 0;
  const int table = t->reads++ % PACKETS_PER_TABLE == 0;
  if (table) {
    write_pat(t->packet);
    write_pmt(t->packet + TS_PACKET);
  } else {
    t->pts += PTS_STEP;
    write_picture(t->packet, t->counter++, t->pts);
  }
  *size = table ? TS_PACKET * 2 : TS_PACKET;
  return 0;
}

void freetvboxd_tap_consumed(struct freetvboxd_tap *t, uint32_t size) {
  (void)t;
  (void)size;
}

void freetvboxd_tap_close(struct freetvboxd_tap *t) {
  (void)t;
}

void captions_take_live_packet(const unsigned char *packet) {
  (void)packet;
}

void captions_read_live_tuner(int tuner, const volatile int *stopping) {
  captions_tuner = tuner;
  while (!*stopping) usleep(POLL_US);
  captions_tuner = -1;
}

static void write_pat(unsigned char *packet) {
  memset(packet, 0xff, TS_PACKET);
  const unsigned char head[] = {
    0x47, 0x40, 0x00, 0x10, 0x00,
    0x00, 0xb0, 13, 0x00, 0x01, 0xc1, 0x00, 0x00,
    0x00, 0x01, 0xe0 | (PMT_PID >> 8), PMT_PID & 0xff,
    0, 0, 0, 0,
  };
  memcpy(packet, head, sizeof head);
}

static void write_pmt(unsigned char *packet) {
  memset(packet, 0xff, TS_PACKET);
  const unsigned char head[] = {
    0x47, 0x40 | (PMT_PID >> 8), PMT_PID & 0xff, 0x10, 0x00,
    0x02, 0xb0, 18, 0x00, 0x01, 0xc1, 0x00, 0x00,
    0xe0 | (VIDEO_PID >> 8), VIDEO_PID & 0xff, 0xf0, 0x00,
    0x1b, 0xe0 | (VIDEO_PID >> 8), VIDEO_PID & 0xff, 0xf0, 0x00,
    0, 0, 0, 0,
  };
  memcpy(packet, head, sizeof head);
}

static void write_picture(unsigned char *packet, unsigned char counter, uint32_t pts) {
  memset(packet, 0, TS_PACKET);
  const unsigned char head[] = {
    0x47, 0x40 | (VIDEO_PID >> 8), VIDEO_PID & 0xff, (unsigned char)(0x30 | (counter & 0x0f)),
    0x01, 0x40,
    0x00, 0x00, 0x01, 0xe0, 0x00, 0x00, 0x80, 0x80, 0x05,
    (unsigned char)(0x21 | ((pts >> 29) & 0x0e)), (unsigned char)(pts >> 22),
    (unsigned char)(((pts >> 14) & 0xfe) | 1), (unsigned char)(pts >> 7),
    (unsigned char)(((pts << 1) & 0xfe) | 1),
    0x00, 0x00, 0x00, 0x01, 0x65,
  };
  memcpy(packet, head, sizeof head);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
