#include <stdatomic.h>
#include "../captions.c"

#define TUNER 3
#define FIRST_PID 0x120
#define SECOND_PID 0x121
#define PAGE 0x801
#define POLL_US 1000
#define GIVE_UP_POLLS 60000

struct freetvboxd_tap {
  uint16_t pid;
  unsigned char packet[TS_PACKET_SIZE];
};

static struct freetvboxd_tap tap;
static atomic_int open_pid;
static atomic_int open_taps;
static atomic_int open_fails;
static atomic_int finished;
static volatile int stopping;
static int failures;

static void test_live_pause_hands_over(void);
static void test_a_tuner_that_does_not_open(void);
static void *read_tuner(void *argument);
static int reads(uint16_t pid);
static unsigned captions_read(void);
static void expect(int condition, const char *what);

int main(void) {
  test_live_pause_hands_over();
  test_a_tuner_that_does_not_open();
  if (failures) return 1;
  printf("captions_tuner_test: all passed\n");
  return 0;
}

static void test_live_pause_hands_over(void) {
  pthread_t thread;
  pthread_create(&thread, NULL, read_tuner, NULL);
  usleep(POLL_US * 50);
  expect(!open_taps, "nothing opens before the channel is known");
  captions_watch_live(TUNER, FIRST_PID, PAGE, 1);
  expect(reads(FIRST_PID), "the captions of the channel are read");
  const unsigned before = captions_read();
  int polls = 0;
  while (captions_read() <= before + 5 && polls++ < GIVE_UP_POLLS) usleep(POLL_US);
  expect(captions_read() > before + 5, "the decoder gets the packets");
  captions_watch_live(TUNER, SECOND_PID, PAGE, 1);
  expect(reads(SECOND_PID), "a new caption stream replaces the first");
  stopping = 1;
  pthread_join(thread, NULL);
  expect(!open_taps, "the tuner is let go");
  captions_stop();
}

static void test_a_tuner_that_does_not_open(void) {
  stopping = 0;
  finished = 0;
  open_fails = 1;
  captions_watch_live(TUNER, FIRST_PID, PAGE, 1);
  pthread_t thread;
  pthread_create(&thread, NULL, read_tuner, NULL);
  int polls = 0;
  while (!finished && polls++ < GIVE_UP_POLLS) usleep(POLL_US);
  expect(finished, "one failure ends the reading");
  stopping = 1;
  pthread_join(thread, NULL);
}

static void *read_tuner(void *argument) {
  (void)argument;
  captions_read_live_tuner(TUNER, &stopping);
  finished = 1;
  return NULL;
}

static int reads(uint16_t pid) {
  int polls = 0;
  while (open_pid != pid && polls++ < GIVE_UP_POLLS) usleep(POLL_US);
  return open_pid == pid && open_taps == 1;
}

static unsigned captions_read(void) {
  pthread_mutex_lock(&captions_lock);
  const unsigned count = live_decoder.pes_count;
  pthread_mutex_unlock(&captions_lock);
  return count;
}

struct freetvboxd_tap *freetvboxd_tap_open(int tag, const uint16_t *pids, unsigned count) {
  expect(tag == TUNER && count == 1, "one stream of the live tuner");
  if (open_fails) return NULL;
  tap.pid = pids[0];
  open_taps++;
  open_pid = pids[0];
  return &tap;
}

int freetvboxd_tap_read(struct freetvboxd_tap *t, const void **data, uint32_t *size) {
  const unsigned char head[] = {
    0x47, (unsigned char)(0x40 | (t->pid >> 8)), (unsigned char)t->pid, 0x10,
    0x00, 0x00, 0x01, 0xbd, 0x00, 0xb2, 0x80, 0x80, 0x05, 0x21, 0x00, 0x01, 0x00, 0x01, 0x10,
  };
  usleep(POLL_US);
  memset(t->packet, 0xff, sizeof t->packet);
  memcpy(t->packet, head, sizeof head);
  *data = t->packet;
  *size = sizeof t->packet;
  return 0;
}

void freetvboxd_tap_consumed(struct freetvboxd_tap *t, uint32_t size) {
  (void)t;
  (void)size;
}

void freetvboxd_tap_close(struct freetvboxd_tap *t) {
  (void)t;
  open_taps--;
}

uint32_t player_video_pts(void) {
  return 0;
}

void player_read(struct player_view *view) {
  memset(view, 0, sizeof *view);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL captions_tuner_test: %s\n", what);
  failures++;
}
