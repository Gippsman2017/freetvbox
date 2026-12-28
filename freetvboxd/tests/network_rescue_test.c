#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "network_rescue.h"

#define PATH_TEXT 256
#define TEN_MINUTES 600
#define NOW 1798500000LL

static char folder[] = "/tmp/network-rescue-XXXXXX";
static char ethernet_address[PATH_TEXT];
static char wifi_address[PATH_TEXT];
static char last_start[PATH_TEXT];
static char last_restart[PATH_TEXT];
static char install_pending[PATH_TEXT];
static char connections[PATH_TEXT];
static char connections6[PATH_TEXT];
static struct network_rescue_paths paths;
static int in_standby;
static int nothing_due;
static int failures;

static void test_address_is_remembered(void);
static void test_restart_after_ten_minutes(void);
static void test_restart_only_once(void);
static void test_box_with_no_network_restarts_once(void);
static void test_first_start_with_an_address_is_remembered(void);
static void test_box_in_use_waits(void);
static void test_recording_waits(void);
static void test_once_a_day(void);
static void test_computer_on_the_fallback_address_waits(void);
static void test_unconfirmed_install_waits(void);
static void new_box(void);
static void write_text(const char *path, const char *text);
static int holds(const char *path, const char *text);
static enum network_rescue_step check(int seconds, int64_t now);
static void expect(int condition, const char *what);
static int standing_by(void) { return in_standby; }
static int quiet(void) { return nothing_due; }
static int restart(void) { return 0; }

int main(void) {
  if (!mkdtemp(folder)) return 1;
  test_address_is_remembered();
  test_restart_after_ten_minutes();
  test_restart_only_once();
  test_box_with_no_network_restarts_once();
  test_first_start_with_an_address_is_remembered();
  test_box_in_use_waits();
  test_recording_waits();
  test_once_a_day();
  test_computer_on_the_fallback_address_waits();
  test_unconfirmed_install_waits();
  new_box();
  rmdir(folder);
  if (failures) return 1;
  printf("NETWORK RESCUE TEST OK\n");
  return 0;
}

static void test_address_is_remembered(void) {
  new_box();
  write_text(wifi_address, "192.168.1.51/24");
  expect(check(20, NOW) == NETWORK_RESCUE_DONE, "an address on Wi-Fi ends the watch");
  expect(holds(last_start, "1\n"), "an address is remembered for the next start");
}

static void test_restart_after_ten_minutes(void) {
  new_box();
  write_text(last_start, "1\n");
  expect(check(TEN_MINUTES - 1, NOW) == NETWORK_RESCUE_WAIT, "no restart before 10 minutes");
  expect(holds(last_start, "1\n"), "a short start changes nothing");
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_RESTART, "a restart after 10 minutes");
}

static void test_restart_only_once(void) {
  new_box();
  write_text(last_start, "1\n");
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_RESTART, "the first restart");
  const int64_t two_days_later = NOW + 2 * NETWORK_RESCUE_BETWEEN_SECONDS;
  expect(check(TEN_MINUTES, two_days_later) == NETWORK_RESCUE_WAIT,
    "no second restart until a start had an address");
}

static void test_box_with_no_network_restarts_once(void) {
  new_box();
  expect(check(TEN_MINUTES - 1, NOW) == NETWORK_RESCUE_WAIT, "a first start gets its 10 minutes");
  in_standby = 0;
  expect(check(100 * TEN_MINUTES, NOW) == NETWORK_RESCUE_WAIT, "no restart while it is in use");
  expect(access(last_start, F_OK), "a wait writes nothing");
  in_standby = 1;
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_RESTART, "one restart in standby");
  expect(holds(last_start, "0\n"), "the start without an address is remembered");
  for (int days = 0; days < 400; days++) {
    const int64_t later = NOW + days * NETWORK_RESCUE_BETWEEN_SECONDS;
    expect(check(100 * TEN_MINUTES, later) == NETWORK_RESCUE_WAIT, "and never again");
  }
}

static void test_first_start_with_an_address_is_remembered(void) {
  new_box();
  write_text(ethernet_address, "192.168.1.41/24");
  expect(check(20, NOW) == NETWORK_RESCUE_DONE, "an address on the first start ends the watch");
  expect(holds(last_start, "1\n"), "and is written down");
}

static void test_box_in_use_waits(void) {
  new_box();
  write_text(last_start, "1\n");
  in_standby = 0;
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_WAIT, "no restart while the box is in use");
  in_standby = 1;
  expect(check(TEN_MINUTES + 10, NOW) == NETWORK_RESCUE_RESTART, "the restart comes in standby");
}

static void test_recording_waits(void) {
  new_box();
  write_text(last_start, "1\n");
  nothing_due = 0;
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_WAIT, "no restart while a recording is near");
  expect(access(last_restart, F_OK), "a wait is not counted as a restart");
}

static void test_once_a_day(void) {
  new_box();
  write_text(last_start, "1\n");
  char text[32];
  snprintf(text, sizeof text, "%lld\n", NOW - 3600);
  write_text(last_restart, text);
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_WAIT, "no second restart within a day");
  expect(check(TEN_MINUTES, NOW - 7200) == NETWORK_RESCUE_WAIT, "no restart with an early clock");
  expect(check(TEN_MINUTES, NOW + NETWORK_RESCUE_BETWEEN_SECONDS) == NETWORK_RESCUE_RESTART,
    "a restart a day later");
}

static void test_computer_on_the_fallback_address_waits(void) {
  new_box();
  write_text(last_start, "1\n");
  write_text(connections, "  sl  local_address rem_address   st tx_queue rx_queue\n"
    "   0: 00000000:0016 00000000:0000 0A 00000000:00000000\n"
    "   1: A252FEA9:0016 0100FEA9:C001 01 00000000:00000000\n");
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_WAIT, "no restart during a copy over 169.254");
  expect(access(last_restart, F_OK), "that wait is not counted as a restart");
  write_text(connections, "   1: A252FEA9:0016 00000000:0000 0A 00000000:00000000\n"
    "   2: 0100007F:2706 0100007F:C001 01 00000000:00000000\n");
  write_text(connections6, "   1: 0000000000000000FFFF0000A252FEA9:0016 "
    "0000000000000000FFFF00000100FEA9:C001 01 00000000:00000000\n");
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_WAIT, "nor over an IPv6 socket");
  unlink(connections6);
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_RESTART, "a restart when the computer is gone");
}

static void test_unconfirmed_install_waits(void) {
  new_box();
  write_text(last_start, "1\n");
  write_text(install_pending, "");
  expect(check(TEN_MINUTES, NOW) == NETWORK_RESCUE_WAIT, "no restart in an unconfirmed install");
}

static void new_box(void) {
  snprintf(ethernet_address, sizeof ethernet_address, "%s/eth0", folder);
  snprintf(wifi_address, sizeof wifi_address, "%s/wlan0", folder);
  snprintf(last_start, sizeof last_start, "%s/last-start", folder);
  snprintf(last_restart, sizeof last_restart, "%s/last-restart", folder);
  snprintf(install_pending, sizeof install_pending, "%s/pending", folder);
  snprintf(connections, sizeof connections, "%s/tcp", folder);
  snprintf(connections6, sizeof connections6, "%s/tcp6", folder);
  paths = (struct network_rescue_paths){ethernet_address, wifi_address, last_start, last_restart,
    install_pending, {connections, connections6}};
  unlink(install_pending);
  unlink(connections);
  unlink(connections6);
  unlink(ethernet_address);
  unlink(wifi_address);
  unlink(last_start);
  unlink(last_restart);
  in_standby = nothing_due = 1;
}

static enum network_rescue_step check(int seconds, int64_t now) {
  const struct network_rescue_hooks hooks = {standing_by, quiet, restart};
  return network_rescue_check(&paths, &hooks, seconds, now);
}

static void write_text(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static int holds(const char *path, const char *text) {
  char found[32] = "";
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  if (!fgets(found, sizeof found, file)) found[0] = '\0';
  fclose(file);
  return !strcmp(found, text);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
