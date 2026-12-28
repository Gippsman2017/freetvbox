#include <stdio.h>
#include <string.h>
static unsigned pretend_sleep(unsigned seconds);
#define sleep pretend_sleep
#include "wifi.c"

#define NEVER 1000000
#define ONE_HOUR 3600

static int seconds;
static int address_from;
static int address_until;
static int unused_from;
static int load_started;
static int loads;
static int finished_loads;
static int held;
static enum wifi_boot_step retry_step;
static int failures;

static void test_no_address_at_the_start(void);
static void test_address_lost_later(void);
static void test_address_in_time(void);
static void test_waits_until_the_box_is_unused(void);
static void test_refused_retry_lets_tunes_go(void);
static void begin(void);
static void hold_first(void) {}
static int hold_unused(void) { return held = seconds >= unused_from; }
static void let_go(void) { held = 0; }
static void expect(int condition, const char *what);

int main(void) {
  test_no_address_at_the_start();
  test_address_lost_later();
  test_address_in_time();
  test_waits_until_the_box_is_unused();
  test_refused_retry_lets_tunes_go();
  if (failures) return 1;
  printf("WIFI LATE LOAD TEST OK\n");
  return 0;
}

static void test_no_address_at_the_start(void) {
  begin();
  load_when_alone(NULL);
  expect(loads == 1 && finished_loads == 1, "no address: Wi-Fi loads once");
  expect(load_started == RETRY_AFTER_SECONDS, "after 60 seconds");
  expect(!held, "tunes go on after the load");
}

static void test_address_lost_later(void) {
  begin();
  address_from = 10;
  address_until = ONE_HOUR;
  load_when_alone(NULL);
  expect(loads == 1, "address lost an hour later: Wi-Fi loads");
  expect(load_started >= ONE_HOUR && load_started <= ONE_HOUR + RETRY_CHECK_SECONDS,
    "within 5 seconds of the loss, not before");
}

static void test_address_in_time(void) {
  begin();
  address_from = RETRY_AFTER_SECONDS;
  address_until = 2 * ONE_HOUR;
  load_when_alone(NULL);
  expect(load_started >= 2 * ONE_HOUR, "an address after exactly 60 seconds: no load before its loss");
}

static void test_waits_until_the_box_is_unused(void) {
  begin();
  unused_from = ONE_HOUR;
  load_when_alone(NULL);
  expect(loads == 1 && load_started >= ONE_HOUR, "a box in use: Wi-Fi loads when it is free");
}

static void test_refused_retry_lets_tunes_go(void) {
  begin();
  retry_step = WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD;
  load_when_alone(NULL);
  expect(loads == 0 && !held, "a second retry is refused and holds no tune");
}

static void begin(void) {
  seconds = load_started = loads = finished_loads = held = unused_from = 0;
  address_from = address_until = NEVER;
  retry_step = WIFI_BOOT_LOAD;
  box_hooks = (struct wifi_hooks){hold_first, hold_unused, let_go};
}

static unsigned pretend_sleep(unsigned wait) {
  seconds += (int)wait;
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

int network_rescue_has_address(void) {
  return seconds >= address_from && seconds < address_until;
}

int yos_net_initWIFIDriver(void) {
  expect(held, "tunes are held during the load");
  loads++;
  load_started = seconds;
  return 0;
}

enum wifi_boot_step wifi_boot_begin(const struct wifi_boot_paths *paths) {
  return (void)paths, WIFI_BOOT_OFF;
}

enum wifi_boot_step wifi_boot_retry(const struct wifi_boot_paths *paths) {
  return (void)paths, retry_step;
}

void wifi_boot_finish(const struct wifi_boot_paths *paths) {
  (void)paths;
  finished_loads++;
}

const char *wifi_boot_step_name(enum wifi_boot_step step) {
  return step == WIFI_BOOT_LOAD ? "LOAD" : "OTHER";
}
