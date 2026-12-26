#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "monotonic.h"
#include "sound_clips.h"
#include "sound_output.h"
#include "sound_queue.h"
#include "volume.h"

#define FIFO_BYTES 16384
#define FIFO_FRAMES (FIFO_BYTES / 4)
#define LEVEL 8000
#define LOUD 100
#define BLIP 60
#define BLIP_FRAMES 48000
#define RISE 480
#define CLIP_FRAMES 96000
#define LARGEST_STEP 40
#define SYNC_MS 40
#define QUIET_AFTER_MS 200
#define HOLD_LONGEST_MS 250
#define SHORT_QUEUE 2200
#define PATIENCE_MS 5000
#define US 1000

static struct {
  pthread_mutex_t lock;
  int open;
  int opens;
  int cut;
  int fails;
  int open_ms;
  int prefilled_frames;
  int status_rc;
  int muted;
  int silenced;
  int level;
  int calls_while_held;
  int held;
  int64_t empty_at_us;
  uint32_t place;
  int64_t first_loud_us;
  int64_t last_loud_us;
  int loudest;
  int steepest;
  int last_value;
  int blip_frames;
  int16_t buffer[FIFO_FRAMES * 2];
} device = {.lock = PTHREAD_MUTEX_INITIALIZER, .status_rc = 5, .level = 10};

static int16_t tune[CLIP_FRAMES];
static const struct sound_clip clip = {"tune", tune, CLIP_FRAMES, SOUND_OUTPUT_RATE, NULL};
static int16_t blip_samples[BLIP_FRAMES];
const struct sound_clip sound_clips[] = {{"select", blip_samples, BLIP_FRAMES, SOUND_OUTPUT_RATE, NULL}};
const int sound_clip_count = 1;
const struct music_song music_songs[1];
const int music_song_count = 0;

static int failures;
static const char *kind;

static void test_queue(void);
static void test_starts_with_the_picture(void);
static void test_slow_open(void);
static void test_stop_while_it_opens(void);
static void test_stop_is_soft(void);
static void test_same_tune_again(void);
static void test_hold_is_soft(void);
static void test_stop_then_hold(void);
static void test_waits_for_the_player(void);
static void test_player_takes_over(void);
static void test_new_intro_during_a_hold(void);
static void test_paused_tv(void);
static void *take_output(void *argument);
static void test_output_already_open(void);
static void test_other_sounds(void);
static void test_muted(void);
static void test_open_fails(void);
static void reset(void);
static void play(void);
static int64_t play_heard_us(void);
static void hold(enum sound_hold reason, int held);
static enum sound_intro_state state_now(void);
static int wait_for(enum sound_intro_state wanted);
static int wait_for_blip(void);
static void wait_until_quiet(void);
static void expect(int condition, const char *what);
static uint32_t queued_frames(int64_t now_us);

int main(void) {
  for (int i = 0; i < CLIP_FRAMES; i++) {
    const int left = CLIP_FRAMES - 1 - i;
    const int nearest = i < left ? i : left;
    tune[i] = (int16_t)(nearest < RISE ? LEVEL * nearest / RISE : LEVEL);
  }
  for (int i = 0; i < BLIP_FRAMES; i++) blip_samples[i] = BLIP;
  test_queue();
  sound_output_start();
  for (int way = 0; way < 3; way++) {
    static const char *const kinds[] = {"queue not reported", "queue reported", "filled at open"};
    kind = kinds[way];
    device.status_rc = way == 1 ? 0 : 5;
    device.prefilled_frames = way == 2 ? FIFO_FRAMES - 256 : 0;
    for (int again = 0; again < (way ? 1 : 2); again++) {
      test_starts_with_the_picture();
      test_slow_open();
      test_stop_while_it_opens();
      test_stop_is_soft();
      test_same_tune_again();
      test_hold_is_soft();
      test_stop_then_hold();
      test_waits_for_the_player();
      test_player_takes_over();
      test_new_intro_during_a_hold();
      test_paused_tv();
      test_output_already_open();
      test_other_sounds();
      test_muted();
    }
  }
  test_open_fails();
  if (!failures) printf("sound output: all tests passed\n");
  return failures != 0;
}

static void test_queue(void) {
  struct sound_queue queue = {0};
  kind = "queue";
  expect(sound_queue_next_heard_us(&queue, 7000) == 7000, "an empty queue is heard at once");
  sound_queue_wrote(&queue, 10000, 480);
  sound_queue_wrote(&queue, 11000, 480);
  expect(sound_queue_next_heard_us(&queue, 12000) == 30000 && !queue.dry,
    "what is written lines up behind what waits");
  expect(sound_queue_frames(&queue, 20000) == 480, "the queue plays at the output rate");
  sound_queue_wrote(&queue, 50000, 480);
  expect(queue.dry == 1 && sound_queue_next_heard_us(&queue, 50000) == 60000,
    "a queue that ran dry is counted");
}

static void test_starts_with_the_picture(void) {
  reset();
  expect(sound_output_intro_prepare(&clip), "it can play");
  expect(wait_for(SOUND_INTRO_READY), "the output opens with nothing to hear");
  usleep(60 * US);
  expect(!device.first_loud_us && state_now() == SOUND_INTRO_READY, "it waits for the picture");
  sound_output_intro_start();
  const int64_t told_us = play_heard_us();
  usleep(100 * US);
  const int64_t apart_us = llabs(device.first_loud_us - told_us);
  expect(device.first_loud_us && apart_us < SYNC_MS * US,
    "the time that it tells is the time that it is heard");
  if (apart_us >= SYNC_MS * US) printf("  %lld us apart\n", (long long)apart_us);
  sound_output_intro_stop();
}

static void test_slow_open(void) {
  reset();
  device.open_ms = 300;
  sound_output_intro_prepare(&clip);
  sound_output_intro_start();
  usleep(100 * US);
  expect(state_now() == SOUND_INTRO_OPENING, "a slow output says that it opens");
  const int64_t told_us = play_heard_us();
  usleep(100 * US);
  expect(llabs(device.first_loud_us - told_us) < SYNC_MS * US, "a slow output is on time too");
  sound_output_intro_stop();
}

static void test_stop_while_it_opens(void) {
  reset();
  device.open_ms = 150;
  sound_output_intro_prepare(&clip);
  sound_output_intro_start();
  usleep(50 * US);
  sound_output_intro_stop();
  usleep(300 * US);
  expect(!device.first_loud_us && state_now() == SOUND_INTRO_SILENT,
    "a picture that did not wait gets no late music");
}

static void test_stop_is_soft(void) {
  reset();
  play();
  usleep(200 * US);
  for (int again = 0; again < 2; again++) {
    const int64_t stopped_us = monotonic_us();
    expect(again || queued_frames(stopped_us) <= SHORT_QUEUE, "little sound waits in the output");
    sound_output_intro_stop();
    wait_until_quiet();
    expect(device.last_loud_us - stopped_us < QUIET_AFTER_MS * US, "a stop is heard at once");
    expect(device.steepest <= LARGEST_STEP, "a stop has no click");
  }
}

static void test_same_tune_again(void) {
  reset();
  play();
  usleep(200 * US);
  for (int again = 0; again < 3; again++) {
    sound_output_intro_stop();
    sound_output_intro_prepare(&clip);
    expect(play_heard_us() > 0, "a second press plays it from the start");
    usleep(80 * US);
  }
  expect(device.loudest <= LEVEL + LOUD, "the same tune never plays twice at once");
  expect(device.steepest <= LARGEST_STEP, "and it changes with no click");
  sound_output_intro_stop();
}

static void test_hold_is_soft(void) {
  static const enum sound_hold reasons[] = {SOUND_HOLD_STANDBY, SOUND_HOLD_PLAYER};
  for (int i = 0; i < 2; i++) {
    reset();
    play();
    usleep(200 * US);
    const int64_t asked_us = monotonic_us();
    hold(reasons[i], 1);
    expect(monotonic_us() - asked_us < HOLD_LONGEST_MS * US, "the player gets the output at once");
    expect(!device.open && state_now() == SOUND_INTRO_SILENT, "the output is closed");
    expect(!device.cut && device.steepest <= LARGEST_STEP, "standby and the player cause no click");
    hold(reasons[i], 0);
    usleep(50 * US);
    expect(!device.open, "and the music does not come back");
  }
}

static void test_stop_then_hold(void) {
  reset();
  play();
  usleep(200 * US);
  sound_output_intro_stop();
  hold(SOUND_HOLD_STANDBY, 1);
  hold(SOUND_HOLD_PLAYER, 1);
  expect(!device.open && !device.cut && device.steepest <= LARGEST_STEP,
    "a stop just before standby stays soft");
  hold(SOUND_HOLD_PLAYER, 0);
  hold(SOUND_HOLD_STANDBY, 0);
}

static void test_waits_for_the_player(void) {
  reset();
  hold(SOUND_HOLD_PLAYER, 1);
  const int opens = device.opens;
  expect(sound_output_intro_prepare(&clip), "it can play when TV stops");
  sound_output_intro_start();
  usleep(80 * US);
  expect(device.opens == opens && state_now() == SOUND_INTRO_OPENING,
    "nothing opens while TV plays");
  hold(SOUND_HOLD_PLAYER, 0);
  expect(play_heard_us() > 0, "it plays when TV stopped");
  sound_output_intro_stop();
  wait_until_quiet();
  hold(SOUND_HOLD_PLAYER, 1);
  const int before = device.opens;
  sound_output_intro_prepare(&clip);
  sound_output_intro_stop();
  hold(SOUND_HOLD_PLAYER, 0);
  usleep(50 * US);
  expect(device.opens == before, "a picture that did not wait opens nothing later");
}

static void test_player_takes_over(void) {
  reset();
  sound_output_intro_prepare(&clip);
  wait_for(SOUND_INTRO_READY);
  hold(SOUND_HOLD_PLAYER, 1);
  sound_output_intro_start();
  expect(state_now() == SOUND_INTRO_SILENT && !device.open, "a station ends an intro that waits");
  hold(SOUND_HOLD_PLAYER, 0);
  usleep(50 * US);
  expect(!device.open && !device.first_loud_us, "and nothing plays after the station");
  expect(!device.calls_while_held, "no call to the output while TV plays");
}

static void test_new_intro_during_a_hold(void) {
  for (int again = 0; again < 2; again++) {
    reset();
    play();
    usleep(200 * US);
    pthread_t player;
    if (pthread_create(&player, NULL, take_output, NULL)) exit(1);
    wait_for(SOUND_INTRO_SILENT);
    sound_output_intro_prepare(&clip);
    sound_output_intro_start();
    pthread_join(player, NULL);
    expect(!device.open && !device.cut && device.steepest <= LARGEST_STEP,
      "an intro that opens while the player takes the output is not cut");
    expect(state_now() == SOUND_INTRO_OPENING, "it waits for the player");
    hold(SOUND_HOLD_PLAYER, 0);
    expect(play_heard_us() > 0, "and it plays after that");
    sound_output_intro_stop();
  }
}

static void *take_output(void *argument) {
  hold(SOUND_HOLD_PLAYER, 1);
  return argument;
}

static void test_paused_tv(void) {
  reset();
  hold(SOUND_HOLD_PLAYER, 1);
  device.silenced = 1;
  const int opens = device.opens;
  expect(sound_output_intro_prepare(&clip), "it can play over live TV that is paused");
  usleep(50 * US);
  expect(device.opens == opens, "and opens nothing before TV stops");
  device.silenced = 0;
  hold(SOUND_HOLD_PLAYER, 0);
  expect(play_heard_us() > 0, "it plays when paused TV stopped");
  sound_output_intro_stop();
}

static void test_output_already_open(void) {
  reset();
  sound_output_play("select");
  wait_for_blip();
  usleep(150 * US);
  sound_output_intro_prepare(&clip);
  expect(wait_for(SOUND_INTRO_READY), "an output that is open is ready");
  sound_output_intro_start();
  const int64_t told_us = play_heard_us();
  usleep(100 * US);
  expect(told_us && llabs(device.first_loud_us - told_us) < SYNC_MS * US,
    "after another sound it is on time too");
  sound_output_intro_stop();
}

static void test_other_sounds(void) {
  reset();
  play();
  usleep(100 * US);
  sound_output_intro_stop();
  device.blip_frames = 0;
  sound_output_play("select");
  expect(wait_for_blip(), "a game sounds right after the intro");
}

static void test_muted(void) {
  reset();
  device.muted = 1;
  expect(!sound_output_intro_prepare(&clip) && state_now() == SOUND_INTRO_SILENT,
    "with Mute the picture waits for nothing");
  device.muted = 0;
  device.level = 0;
  expect(!sound_output_intro_prepare(&clip), "with the volume at 0 too");
  device.level = 10;
}

static void test_open_fails(void) {
  reset();
  device.fails = 1;
  sound_output_intro_prepare(&clip);
  expect(wait_for(SOUND_INTRO_SILENT), "an output that does not open is silent");
  expect(!sound_output_intro_prepare(&clip), "and the next intro does not wait for it");
}

static void reset(void) {
  hold(SOUND_HOLD_EXPERIMENT, 1);
  device.first_loud_us = device.last_loud_us = 0;
  device.loudest = device.steepest = device.last_value = device.cut = device.open_ms = 0;
  device.calls_while_held = device.blip_frames = 0;
  hold(SOUND_HOLD_EXPERIMENT, 0);
}

static void play(void) {
  sound_output_intro_prepare(&clip);
  sound_output_intro_start();
  expect(play_heard_us() > 0, "it plays");
}

static int64_t play_heard_us(void) {
  sound_output_intro_start();
  if (!wait_for(SOUND_INTRO_PLAYING)) return 0;
  int starts_in_ms = 0;
  sound_output_intro_state(&starts_in_ms);
  return monotonic_us() + starts_in_ms * US;
}

static void hold(enum sound_hold reason, int held) {
  sound_output_hold(reason, held);
  pthread_mutex_lock(&device.lock);
  device.held = held;
  pthread_mutex_unlock(&device.lock);
}

static enum sound_intro_state state_now(void) {
  int starts_in_ms = 0;
  return sound_output_intro_state(&starts_in_ms);
}

static int wait_for(enum sound_intro_state wanted) {
  for (int waited = 0; waited < PATIENCE_MS; waited++) {
    if (state_now() == wanted) return 1;
    usleep(US);
  }
  return 0;
}

static int wait_for_blip(void) {
  for (int waited = 0; waited < PATIENCE_MS; waited++) {
    if (device.blip_frames) return 1;
    usleep(US);
  }
  return 0;
}

static void wait_until_quiet(void) {
  for (int waited = 0; waited < PATIENCE_MS; waited++) {
    pthread_mutex_lock(&device.lock);
    const int quiet = monotonic_us() > device.last_loud_us + 60 * US;
    pthread_mutex_unlock(&device.lock);
    if (quiet) return;
    usleep(US);
  }
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL sound output, %s: %s\n", kind, what);
  failures++;
}

void volume_read(int *level, int *muted, int *silenced) {
  *level = device.level;
  *muted = device.muted;
  *silenced = device.silenced;
}

int ymm_audio_PCMSetBufferSize(void *handle, int bytes) {
  (void)handle;
  (void)bytes;
  return 0;
}

int ymm_audio_PCMOpen(void **handle, int sample_rate, int bits_per_sample, int channels) {
  (void)sample_rate;
  (void)bits_per_sample;
  (void)channels;
  usleep((useconds_t)device.open_ms * US);
  pthread_mutex_lock(&device.lock);
  device.calls_while_held += device.held;
  device.opens++;
  device.open = !device.fails;
  device.place = 0;
  device.empty_at_us = monotonic_us() + (int64_t)device.prefilled_frames * 1000000 / 48000;
  static void *playback = &device;
  *handle = device.fails ? NULL : &playback;
  pthread_mutex_unlock(&device.lock);
  return device.fails;
}

int ymm_audio_PCMGetBuffer(void *handle, void **buffer, size_t *bytes) {
  (void)handle;
  pthread_mutex_lock(&device.lock);
  device.calls_while_held += device.held;
  const uint32_t free_frames = FIFO_FRAMES - queued_frames(monotonic_us());
  const uint32_t to_the_end = FIFO_FRAMES - device.place;
  *buffer = device.buffer;
  *bytes = (free_frames < to_the_end ? free_frames : to_the_end) * 4;
  pthread_mutex_unlock(&device.lock);
  return 0;
}

int ymm_audio_PCMReadComplete(void *handle, size_t bytes) {
  (void)handle;
  const int frames = (int)(bytes / 4);
  pthread_mutex_lock(&device.lock);
  const int64_t now_us = monotonic_us();
  const int64_t from_us = device.empty_at_us > now_us ? device.empty_at_us : now_us;
  for (int i = 0; i < frames; i++) {
    const int value = device.buffer[i * 2];
    const int64_t heard_us = from_us + (int64_t)i * 1000000 / 48000;
    const int step = abs(value - device.last_value);
    if (step > device.steepest && step != BLIP) device.steepest = step;
    device.blip_frames += value == BLIP;
    if (value > device.loudest) device.loudest = value;
    if (value > LOUD && !device.first_loud_us) device.first_loud_us = heard_us;
    if (value > LOUD) device.last_loud_us = heard_us;
    device.last_value = value;
  }
  device.empty_at_us = from_us + (int64_t)frames * 1000000 / 48000;
  device.place = (device.place + (uint32_t)frames) % FIFO_FRAMES;
  pthread_mutex_unlock(&device.lock);
  return 0;
}

int ymm_audio_PCMClose(void *handle) {
  (void)handle;
  pthread_mutex_lock(&device.lock);
  device.calls_while_held += device.held;
  if (device.last_loud_us > monotonic_us() + US) device.cut = 1;
  device.open = 0;
  pthread_mutex_unlock(&device.lock);
  return 0;
}

int NEXUS_AudioPlayback_GetStatus(void *playback, void *status) {
  (void)playback;
  uint32_t *words = status;
  pthread_mutex_lock(&device.lock);
  words[10] = queued_frames(monotonic_us()) * 4;
  words[11] = FIFO_BYTES;
  pthread_mutex_unlock(&device.lock);
  return device.status_rc;
}

static uint32_t queued_frames(int64_t now_us) {
  const int64_t left_us = device.empty_at_us - now_us;
  const int64_t frames = left_us > 0 ? left_us * 48000 / 1000000 : 0;
  return frames < FIFO_FRAMES ? (uint32_t)frames : FIFO_FRAMES;
}
