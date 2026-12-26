#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "install_hold.h"

#define START_MS 1000000

static int failures;
static char flag_path[256];

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void write_flag(const char *content) {
  FILE *file = fopen(flag_path, "w");
  if (!file) return;
  fputs(content, file);
  fclose(file);
}

static int flag_exists(void) {
  return access(flag_path, F_OK) == 0;
}

static void test_no_flag(void) {
  const char *test = "install hold without a flag";
  struct install_hold hold;
  unlink(flag_path);
  install_hold_start(&hold, flag_path);
  expect(install_hold_poll(&hold, START_MS) == INSTALL_HOLD_OFF, test, "off");
}

static void test_heartbeat_goes_stale(void) {
  const char *test = "install hold heartbeat";
  struct install_hold hold;
  write_flag("1\n");
  install_hold_start(&hold, flag_path);
  expect(install_hold_poll(&hold, START_MS) == INSTALL_HOLD_ON, test, "on at first sight");
  expect(install_hold_poll(&hold, START_MS + INSTALL_HOLD_STALE_MS - INSTALL_HOLD_POLL_MS) ==
    INSTALL_HOLD_ON, test, "on just under five minutes without a beat");
  expect(install_hold_poll(&hold, START_MS + INSTALL_HOLD_STALE_MS) == INSTALL_HOLD_STOPPED, test,
    "stale after five minutes without a beat");
  expect(flag_exists(), test, "a stale flag stays on disk for the installer to clear");
  expect(!install_hold_beat(flag_path, 42), test, "a beat rewrites the flag");
  expect(install_hold_poll(&hold, START_MS + INSTALL_HOLD_STALE_MS + INSTALL_HOLD_POLL_MS) ==
    INSTALL_HOLD_ON, test, "a beat after stale holds again");
}

static void test_key_after_stale_keeps_hold_off(void) {
  const char *test = "install hold key after stale";
  struct install_hold hold;
  write_flag("1\n");
  install_hold_start(&hold, flag_path);
  install_hold_poll(&hold, START_MS);
  expect(!install_hold_dismiss(&hold) && flag_exists(), test, "a key while held changes nothing");
  int64_t now = START_MS + INSTALL_HOLD_STALE_MS;
  expect(install_hold_poll(&hold, now) == INSTALL_HOLD_STOPPED, test, "stopped without a beat");
  expect(install_hold_dismiss(&hold) && !flag_exists(), test, "a key deletes the flag");
  expect(install_hold_beat(flag_path, 8) != 0, test, "a late beat finds no flag");
  now += INSTALL_HOLD_POLL_MS;
  expect(install_hold_poll(&hold, now) == INSTALL_HOLD_OFF, test, "off after the key");
  write_flag("1\n");
  now += INSTALL_HOLD_POLL_MS;
  expect(install_hold_poll(&hold, now) == INSTALL_HOLD_ON, test, "a new install holds again");
}

static void test_stop_shows_at_once(void) {
  const char *test = "install hold stop";
  struct install_hold hold;
  write_flag("1\n");
  install_hold_start(&hold, flag_path);
  install_hold_poll(&hold, START_MS);
  expect(!install_hold_stop(flag_path), test, "the flag is marked");
  expect(install_hold_poll(&hold, START_MS + INSTALL_HOLD_POLL_MS) == INSTALL_HOLD_STOPPED, test,
    "stopped at the next poll");
  struct install_hold restarted;
  install_hold_start(&restarted, flag_path);
  expect(install_hold_poll(&restarted, START_MS) == INSTALL_HOLD_STOPPED, test,
    "still stopped after a restart");
  unlink(flag_path);
  expect(install_hold_stop(flag_path) != 0 && !flag_exists(), test, "stop never makes a flag");
}

static void test_beats_keep_hold(void) {
  const char *test = "install hold beats";
  struct install_hold hold;
  write_flag("1\n");
  install_hold_start(&hold, flag_path);
  int64_t now = START_MS;
  install_hold_poll(&hold, now);
  for (int beat = 0; beat < 20; beat++) {
    now += 30000;
    install_hold_beat(flag_path, now);
    expect(install_hold_poll(&hold, now) == INSTALL_HOLD_ON, test, "on while beats arrive");
  }
}

static void test_fresh_grace_at_start(void) {
  const char *test = "install hold start grace";
  struct install_hold hold;
  write_flag("1\n");
  install_hold_start(&hold, flag_path);
  install_hold_poll(&hold, START_MS);
  expect(install_hold_poll(&hold, START_MS + INSTALL_HOLD_STALE_MS) == INSTALL_HOLD_STOPPED, test,
    "stale in the old run");
  struct install_hold restarted;
  install_hold_start(&restarted, flag_path);
  expect(install_hold_poll(&restarted, 3 * INSTALL_HOLD_STALE_MS) == INSTALL_HOLD_ON, test,
    "a new start holds the unchanged flag again");
  expect(install_hold_poll(&restarted, 4 * INSTALL_HOLD_STALE_MS) == INSTALL_HOLD_STOPPED, test,
    "and goes stale five minutes after that start");
}

static void test_poll_rate(void) {
  const char *test = "install hold poll rate";
  struct install_hold hold;
  write_flag("1\n");
  install_hold_start(&hold, flag_path);
  install_hold_poll(&hold, START_MS);
  unlink(flag_path);
  expect(install_hold_poll(&hold, START_MS + INSTALL_HOLD_POLL_MS - 1) == INSTALL_HOLD_ON, test,
    "no file read inside the poll interval");
  expect(install_hold_poll(&hold, START_MS + INSTALL_HOLD_POLL_MS) == INSTALL_HOLD_OFF, test,
    "off at the next poll after the flag goes");
}

static void test_beat_and_clear(void) {
  const char *test = "install hold beat and clear";
  unlink(flag_path);
  expect(install_hold_beat(flag_path, 1) != 0, test, "a beat without a flag fails");
  expect(!flag_exists(), test, "a beat never makes a flag");
  write_flag("1\n");
  expect(!install_hold_clear(flag_path), test, "clear removes the flag");
  expect(!flag_exists(), test, "the flag is gone");
  expect(!install_hold_clear(flag_path), test, "clearing a missing flag succeeds");
}

int main(void) {
  snprintf(flag_path, sizeof flag_path, "/tmp/install-hold-test-%d", (int)getpid());
  test_no_flag();
  test_heartbeat_goes_stale();
  test_key_after_stale_keeps_hold_off();
  test_stop_shows_at_once();
  test_beats_keep_hold();
  test_fresh_grace_at_start();
  test_poll_rate();
  test_beat_and_clear();
  unlink(flag_path);
  printf("%s\n", failures ? "INSTALL HOLD TEST FAILED" : "INSTALL HOLD TEST PASSED");
  return failures ? 1 : 0;
}
