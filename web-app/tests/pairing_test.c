#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "pairing.h"

static int failures;

static void test_invite_issues_a_code(void);
static void test_invite_replaces_codes(void);
static void test_invite_reports_a_tv_code(void);
static void test_invite_leaves_the_tv_gap_alone(void);
static void test_invite_expires(void);
static void test_invite_obeys_the_lockout(void);
static enum pairing_result redeem(const char *pin);
static void wait_out_the_window(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  char data_dir[] = "/tmp/pairing-test-XXXXXX";
  if (!mkdtemp(data_dir) || pairing_init(data_dir)) {
    fprintf(stderr, "pairing_test: no data folder\n");
    return 1;
  }
  test_invite_issues_a_code();
  test_invite_reports_a_tv_code();
  test_invite_leaves_the_tv_gap_alone();
  test_invite_expires();
  test_invite_replaces_codes();
  wait_out_the_window();
  test_invite_obeys_the_lockout();
  if (failures) {
    fprintf(stderr, "pairing_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("pairing_test: ok\n");
  return 0;
}

static void test_invite_issues_a_code(void) {
  const char *test = "issue";
  char pin[PAIRING_PIN_DIGITS + 1] = "";
  int replaced_tv_pin = -1;
  expect(pairing_invite(pin, &replaced_tv_pin) == PAIRING_OK, test, "code made");
  expect(strlen(pin) == PAIRING_PIN_DIGITS && strspn(pin, "0123456789") == PAIRING_PIN_DIGITS,
    test, "six digits");
  expect(replaced_tv_pin == 0, test, "no TV code replaced");
  expect(redeem(pin) == PAIRING_OK, test, "code pairs");
  expect(redeem(pin) == PAIRING_NO_PIN, test, "code works once");
}

static void test_invite_reports_a_tv_code(void) {
  const char *test = "tv code";
  char tv_pin[PAIRING_PIN_DIGITS + 1];
  char pin[PAIRING_PIN_DIGITS + 1];
  int replaced_tv_pin = 0;
  expect(pairing_start(tv_pin) == PAIRING_OK, test, "TV code made");
  expect(pairing_invite(pin, &replaced_tv_pin) == PAIRING_OK, test, "invite made");
  expect(replaced_tv_pin == 1, test, "TV code reported as replaced");
  expect(pairing_invite(pin, &replaced_tv_pin) == PAIRING_OK, test, "second invite made");
  expect(replaced_tv_pin == 0, test, "invite code not reported as a TV code");
  expect(redeem(pin) == PAIRING_OK, test, "latest invite pairs");
}

static void test_invite_leaves_the_tv_gap_alone(void) {
  const char *test = "tv gap";
  char pin[PAIRING_PIN_DIGITS + 1];
  char tv_pin[PAIRING_PIN_DIGITS + 1];
  int replaced_tv_pin = 0;
  expect(pairing_invite(pin, &replaced_tv_pin) == PAIRING_OK, test, "invite made");
  expect(pairing_start(tv_pin) == PAIRING_OK, test, "TV code may replace an invite at once");
  expect(redeem(tv_pin) == PAIRING_OK, test, "TV code pairs");
}

static void test_invite_expires(void) {
  const char *test = "expiry";
  char pin[PAIRING_PIN_DIGITS + 1];
  int replaced_tv_pin = 0;
  expect(pairing_invite(pin, &replaced_tv_pin) == PAIRING_OK, test, "code made");
  sleep(PAIRING_PIN_SECONDS + 1);
  expect(redeem(pin) == PAIRING_NO_PIN, test, "code gone after expiry");
}

static void test_invite_replaces_codes(void) {
  const char *test = "replace";
  char first[PAIRING_PIN_DIGITS + 1];
  char second[PAIRING_PIN_DIGITS + 1];
  int replaced_tv_pin = 0;
  expect(pairing_invite(first, &replaced_tv_pin) == PAIRING_OK, test, "first code made");
  do {
    expect(pairing_invite(second, &replaced_tv_pin) == PAIRING_OK, test, "second code made");
  } while (!strcmp(first, second));
  expect(redeem(first) == PAIRING_WRONG_PIN, test, "first code replaced");
  expect(redeem(second) == PAIRING_OK, test, "second code pairs");
}

static void test_invite_obeys_the_lockout(void) {
  const char *test = "lockout";
  char pin[PAIRING_PIN_DIGITS + 1];
  int replaced_tv_pin = 0;
  expect(pairing_invite(pin, &replaced_tv_pin) == PAIRING_OK, test, "code made");
  const char *wrong = strcmp(pin, "000000") ? "000000" : "111111";
  for (int i = 0; i < PAIRING_ATTEMPTS; i++) redeem(wrong);
  expect(redeem(pin) == PAIRING_LOCKED, test, "right code refused while locked");
  expect(pairing_invite(pin, &replaced_tv_pin) == PAIRING_LOCKED, test, "no invite while locked");
  wait_out_the_window();
  expect(pairing_invite(pin, &replaced_tv_pin) == PAIRING_OK, test, "invite after the lockout");
  expect(redeem(pin) == PAIRING_OK, test, "code pairs after the lockout");
}

static enum pairing_result redeem(const char *pin) {
  char token[PAIRING_TOKEN_HEX + 1];
  int retry_after = 0;
  return pairing_redeem(pin, "test", token, &retry_after);
}

static void wait_out_the_window(void) {
  sleep(PAIRING_ATTEMPT_WINDOW_SECONDS + 1);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "pairing_test %s: %s\n", test, what);
  failures++;
}
