#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "outside_stream.h"
#include "recording_sharing.h"

static int failures;

static void expect_text(const char *got, const char *wanted, const char *test);
static void expect_number(int got, int wanted, const char *test);
static void test_channel_names(void);
static void test_hold_and_evict(void);
static void test_app_hold(void);
static void test_web_app_close(void);
static void test_sharing_switch(void);
static void *hold_thread(void *argument);
static void wait_until_active(int wanted);

int main(void) {
  test_channel_names();
  test_hold_and_evict();
  test_app_hold();
  test_web_app_close();
  test_sharing_switch();
  if (failures) return 1;
  printf("outside_stream_test: all passed\n");
  return 0;
}

static void test_channel_names(void) {
  char channel[64];
  outside_stream_channel_of("/outside-stream?channel=9HD%20Sydney HTTP/1.0", channel,
    sizeof channel);
  expect_text(channel, "9HD Sydney", "percent-decoded name");
  outside_stream_channel_of("/outside-stream?channel=ABC+TV&x=1 HTTP/1.0", channel,
    sizeof channel);
  expect_text(channel, "ABC TV", "plus as a space, stops at the next field");
  outside_stream_channel_of("/outside-stream?channel=A%0AB HTTP/1.0", channel, sizeof channel);
  expect_text(channel, "AB", "control characters dropped");
  outside_stream_channel_of("/outside-stream HTTP/1.0", channel, sizeof channel);
  expect_text(channel, "", "no channel");
}

static void test_hold_and_evict(void) {
  int pair[2];
  socketpair(AF_UNIX, SOCK_STREAM, 0, pair);
  char message[160];
  expect_number(outside_stream_evict(OUTSIDE_STREAM_FOR_TV), 0, "nothing to evict");
  expect_number(outside_stream_take_message(message, sizeof message), 0, "no message yet");
  pthread_t thread;
  pthread_create(&thread, NULL, hold_thread, &pair[1]);
  wait_until_active(1);
  char channel[64];
  outside_stream_channel(channel, sizeof channel);
  expect_text(channel, "9HD Sydney", "held channel");
  char reply[64] = "";
  recv(pair[0], reply, sizeof reply - 1, 0);
  expect_number(!strncmp(reply, "HTTP/1.0 200", 12), 1, "hold answers 200");
  expect_number(outside_stream_evict(OUTSIDE_STREAM_FOR_TV), 1, "evicted for the TV");
  pthread_join(thread, NULL);
  expect_number(outside_stream_active(), 0, "inactive after eviction");
  expect_number(outside_stream_take_message(message, sizeof message), 0,
    "no message before the tuner is free");
  outside_stream_note(OUTSIDE_STREAM_FOR_TV);
  expect_number(outside_stream_take_message(message, sizeof message), 1, "message waiting");
  expect_text(message, "Live TV on the other screen stopped so this channel can play",
    "TV message");
  expect_number(outside_stream_take_message(message, sizeof message), 0, "message taken once");
  close(pair[0]);
  close(pair[1]);
}

static void *app_hold_thread(void *argument) {
  outside_stream_hold(*(int *)argument, "/outside-stream?channel=9HD%20Sydney&app=1 HTTP/1.0");
  return NULL;
}

static void test_app_hold(void) {
  int pair[2];
  socketpair(AF_UNIX, SOCK_STREAM, 0, pair);
  pthread_t thread;
  pthread_create(&thread, NULL, app_hold_thread, &pair[1]);
  wait_until_active(1);
  char channel[64];
  expect_number(outside_stream_channel(channel, sizeof channel), 1, "an app holds the stream");
  expect_text(channel, "9HD Sydney", "the app's channel");
  outside_stream_evict(OUTSIDE_STREAM_FOR_RECORDING);
  pthread_join(thread, NULL);
  expect_number(outside_stream_channel(channel, sizeof channel), 0, "no app after eviction");
  outside_stream_note(OUTSIDE_STREAM_FOR_RECORDING);
  char message[160];
  outside_stream_take_message(message, sizeof message);
  expect_text(message, "Live TV in Plex or Jellyfin stopped for a recording", "app message");
  close(pair[0]);
  close(pair[1]);
}

static void test_web_app_close(void) {
  int pair[2];
  socketpair(AF_UNIX, SOCK_STREAM, 0, pair);
  pthread_t thread;
  pthread_create(&thread, NULL, hold_thread, &pair[1]);
  wait_until_active(1);
  close(pair[0]);
  pthread_join(thread, NULL);
  expect_number(outside_stream_active(), 0, "inactive after the web app closes");
  char message[160];
  expect_number(outside_stream_take_message(message, sizeof message), 0,
    "no message when the viewer stops");
  close(pair[1]);
}

static void test_sharing_switch(void) {
  char folder[] = "/tmp/freetvbox-sharing-XXXXXX";
  if (!mkdtemp(folder)) return;
  char marker[96];
  snprintf(marker, sizeof marker, "%s/dlna-disabled", folder);
  recording_sharing_use_marker(marker);
  expect_number(recording_sharing_on(), 1, "sharing on without the marker");
  expect_number(recording_sharing_set(0), 0, "switch off");
  expect_number(recording_sharing_on(), 0, "sharing off with the marker");
  expect_number(recording_sharing_set(1), 0, "switch on");
  expect_number(recording_sharing_on(), 1, "sharing on again");
  expect_number(recording_sharing_set(1), 0, "switch on twice");
  rmdir(folder);
}

static void *hold_thread(void *argument) {
  outside_stream_hold(*(int *)argument, "/outside-stream?channel=9HD%20Sydney HTTP/1.0");
  return NULL;
}

static void wait_until_active(int wanted) {
  for (int i = 0; i < 200 && outside_stream_active() != wanted; i++) usleep(5000);
}

static void expect_text(const char *got, const char *wanted, const char *test) {
  if (!strcmp(got, wanted)) return;
  printf("FAIL %s: wanted \"%s\", got \"%s\"\n", test, wanted, got);
  failures++;
}

static void expect_number(int got, int wanted, const char *test) {
  if (got == wanted) return;
  printf("FAIL %s: wanted %d, got %d\n", test, wanted, got);
  failures++;
}
