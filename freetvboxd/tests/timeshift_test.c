#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "captions.h"
#include "freetvboxd.h"
#include "monotonic.h"
#include "timeshift.h"
#include "wrap_points.h"

#define TS_PACKET 188
#define VIDEO_PID 0x101
#define PMT_PID 0x100
#define READ_STEP_MS 2
#define PACKETS_PER_TABLE 20
#define BUFFER_BEFORE_MS 400
#define BUFFER_AFTER_MS 400
#define PTS_STEP 1800
#define WALL_SECONDS 1796805120
#define DRAIN_POLL_US 1000
#define DRAIN_GIVE_UP_POLLS 60000

struct freetvboxd_tap {
  unsigned reads;
  unsigned char counter;
  uint32_t pts;
  unsigned char packet[TS_PACKET * 2];
};

static struct freetvboxd_tap tap;
static pthread_mutex_t clock_lock = PTHREAD_MUTEX_INITIALIZER;
static int64_t clock_ms;
static int64_t feed_until_ms;
static int drained;
static uint32_t newest_pts;
static int failures;

static void test_buffer_across(const struct wrap_point *point);
static void feed_until(int64_t ms);
static int wait_until_drained(void);
static int take_drained(void);
static uint32_t read_newest_pts(void);
static void write_pat(unsigned char *packet);
static void write_pmt(unsigned char *packet);
static void write_picture(unsigned char *packet, unsigned char counter, uint32_t pts);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  timeshift_clear_leftovers();
  for (int i = 0; i < WRAP_POINT_COUNT; i++) test_buffer_across(&wrap_points[i]);
  if (failures) {
    printf("timeshift_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("timeshift_test: all passed\n");
  return 0;
}

static void test_buffer_across(const struct wrap_point *point) {
  const char *name = point->name;
  const int64_t wrap = point->ms;
  monotonic_start_at_ms(wrap - BUFFER_BEFORE_MS);
  memset(&tap, 0, sizeof tap);
  feed_until(wrap + BUFFER_AFTER_MS);
  const struct timeshift_pids pids = {VIDEO_PID, 0, VIDEO_PID, TIMESHIFT_H264};
  expect(!timeshift_begin(0, &pids), "buffer starts", name);
  expect(wait_until_drained(), "stream fed up to the end", name);
  const int64_t now = timeshift_now_ms();
  const int64_t oldest = timeshift_oldest_ms();
  expect(timeshift_ready(), "buffer ready", name);
  expect(now > wrap, "clock passes the wrap", name);
  expect(oldest >= wrap - BUFFER_BEFORE_MS && oldest < wrap, "oldest before the wrap", name);
  struct timeshift_spot spot = {0};
  expect(!timeshift_find(wrap, &spot), "find at the wrap", name);
  expect(spot.started_ms == oldest, "spot starts at the oldest", name);
  expect(spot.offset_ms == wrap - oldest, "spot offset at the wrap", name);
  expect(spot.available_ms > spot.offset_ms && spot.available_ms <= now - oldest,
    "spot covers the wrap", name);
  expect(!timeshift_find(now + 60000, &spot), "find past live", name);
  expect(spot.offset_ms == spot.available_ms, "past live clamps to the live edge", name);
  expect(spot.started_ms + spot.offset_ms > wrap, "live edge after the wrap", name);
  expect(!timeshift_find(oldest - 60000, &spot), "find before oldest", name);
  expect(spot.offset_ms == 0, "before oldest clamps to the start", name);
  const int64_t behind_seconds = (now - oldest) / 1000;
  const int64_t kept = timeshift_kept_since(WALL_SECONDS);
  expect(kept == WALL_SECONDS - behind_seconds, "kept since the oldest moment", name);
  expect(timeshift_kept_since(WALL_SECONDS + 1) == kept, "kept since holds still", name);
  expect(timeshift_kept_since(WALL_SECONDS + 3600) == kept + 3600, "kept since follows the clock",
    name);
  struct timeshift_picture picture = {0};
  expect(!timeshift_find_picture(read_newest_pts(), &picture), "find newest picture", name);
  expect(picture.at_ms > wrap && picture.at_ms <= now, "newest picture after the wrap", name);
  timeshift_end();
  expect(!timeshift_kept_since(WALL_SECONDS), "nothing kept after the buffer ends", name);
}

static void feed_until(int64_t ms) {
  pthread_mutex_lock(&clock_lock);
  feed_until_ms = ms;
  drained = 0;
  newest_pts = 0;
  pthread_mutex_unlock(&clock_lock);
}

static int wait_until_drained(void) {
  for (int polls = 0; polls < DRAIN_GIVE_UP_POLLS; polls++) {
    if (take_drained()) return 1;
    usleep(DRAIN_POLL_US);
  }
  return 0;
}

static int take_drained(void) {
  pthread_mutex_lock(&clock_lock);
  const int answer = drained;
  pthread_mutex_unlock(&clock_lock);
  return answer;
}

static uint32_t read_newest_pts(void) {
  pthread_mutex_lock(&clock_lock);
  const uint32_t pts = newest_pts;
  pthread_mutex_unlock(&clock_lock);
  return pts;
}

int64_t monotonic_ms(void) {
  pthread_mutex_lock(&clock_lock);
  const int64_t now = clock_ms;
  pthread_mutex_unlock(&clock_lock);
  return now;
}

int64_t monotonic_us(void) {
  return monotonic_ms() * 1000;
}

uint32_t monotonic_lvgl_tick(void) {
  return (uint32_t)monotonic_ms();
}

void monotonic_start_at_ms(int64_t ms) {
  pthread_mutex_lock(&clock_lock);
  clock_ms = ms;
  pthread_mutex_unlock(&clock_lock);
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
  else drained = 1;
  pthread_mutex_unlock(&clock_lock);
  if (!feeding) {
    *data = NULL;
    *size = 0;
    return 0;
  }
  const int table = t->reads++ % PACKETS_PER_TABLE == 0;
  if (table) {
    write_pat(t->packet);
    write_pmt(t->packet + TS_PACKET);
    *size = TS_PACKET * 2;
  } else {
    t->pts += PTS_STEP;
    write_picture(t->packet, t->counter++, t->pts);
    pthread_mutex_lock(&clock_lock);
    newest_pts = t->pts / 2;
    pthread_mutex_unlock(&clock_lock);
    *size = TS_PACKET;
  }
  *data = t->packet;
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
  (void)tuner;
  (void)stopping;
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
