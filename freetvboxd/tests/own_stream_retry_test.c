#include <stdio.h>
#include <string.h>
#include "own_stream_retry.h"

static int failures;

static void test_first_connection(void);
static void test_dead_station(void);
static void test_short_dropout(void);
static void test_station_that_goes_off_air(void);
static void test_stuck_connection(void);
static void test_steady_playback_resets_the_tries(void);
static void expect(int condition, const char *what);

int main(void) {
  test_first_connection();
  test_dead_station();
  test_short_dropout();
  test_station_that_goes_off_air();
  test_stuck_connection();
  test_steady_playback_resets_the_tries();
  if (failures) return 1;
  printf("own_stream_retry_test: ok\n");
  return 0;
}

static void test_first_connection(void) {
  struct own_stream_retry retry = {0};
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, 1000) == OWN_STREAM_CONNECT,
    "a new stream connects at once");
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_CONNECTING, 2000) == OWN_STREAM_WAIT,
    "a connection gets time");
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_PLAYING, 3000) == OWN_STREAM_WAIT &&
    retry.playing && !retry.silent, "then it plays");
}

static void test_dead_station(void) {
  struct own_stream_retry retry = {0};
  own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, 0);
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_ENDED, 1000) == OWN_STREAM_DISCONNECT &&
    retry.silent, "a station that never played is silent after one try");
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, 60999) == OWN_STREAM_WAIT,
    "no try within the minute");
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, 61000) == OWN_STREAM_CONNECT &&
    retry.silent, "one try after a minute, with the message still up");
  own_stream_retry_step(&retry, OWN_STREAM_LINK_PLAYING, 62000);
  expect(!retry.silent, "the message goes when it plays");
}

static void test_short_dropout(void) {
  struct own_stream_retry retry = {0};
  own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, 0);
  own_stream_retry_step(&retry, OWN_STREAM_LINK_PLAYING, 1000);
  own_stream_retry_step(&retry, OWN_STREAM_LINK_ENDED, 100000);
  expect(!retry.silent && !retry.playing, "a dropout shows no message yet");
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, 100500) == OWN_STREAM_CONNECT,
    "the first new try is after half a second");
}

static void test_station_that_goes_off_air(void) {
  struct own_stream_retry retry = {0};
  int64_t now = 0;
  int tries = 0;
  own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, now);
  own_stream_retry_step(&retry, OWN_STREAM_LINK_PLAYING, now);
  while (tries < 20) {
    own_stream_retry_step(&retry, OWN_STREAM_LINK_ENDED, now);
    if (retry.silent) break;
    now = retry.next_ms;
    tries += own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, now) == OWN_STREAM_CONNECT;
  }
  expect(tries == 3 && now < 15000, "three tries within 15 seconds, then the message");
  expect(retry.next_ms == now + OWN_STREAM_CHECK_AGAIN_MS, "then one try a minute");
}

static void test_stuck_connection(void) {
  struct own_stream_retry retry = {0};
  own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, 0);
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_CONNECTING,
    OWN_STREAM_CONNECT_LIMIT_MS - 1) == OWN_STREAM_WAIT, "just inside the limit");
  expect(own_stream_retry_step(&retry, OWN_STREAM_LINK_CONNECTING,
    OWN_STREAM_CONNECT_LIMIT_MS) == OWN_STREAM_DISCONNECT && retry.silent,
    "a connection that gives nothing ends");
}

static void test_steady_playback_resets_the_tries(void) {
  struct own_stream_retry retry = {0};
  own_stream_retry_step(&retry, OWN_STREAM_LINK_CLOSED, 0);
  own_stream_retry_step(&retry, OWN_STREAM_LINK_PLAYING, 0);
  retry.quick_tries = 3;
  own_stream_retry_step(&retry, OWN_STREAM_LINK_PLAYING, OWN_STREAM_STEADY_MS - 1);
  expect(retry.quick_tries == 3, "a short burst of sound keeps the count");
  own_stream_retry_step(&retry, OWN_STREAM_LINK_PLAYING, OWN_STREAM_STEADY_MS);
  expect(retry.quick_tries == 0, "60 seconds of sound clears it");
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "own_stream_retry_test: %s\n", what);
  failures++;
}
