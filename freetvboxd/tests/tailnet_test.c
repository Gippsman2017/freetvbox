#include <stdio.h>
#include <string.h>
#include "tailnet.h"

static int failures;
static const char *const kit_names[] = {"missing", "downloading", "ready", "failed"};

static void test_off_shows_nothing(void);
static void test_kit_download_shows_progress(void);
static void test_failed_kit_asks_to_retry(void);
static void test_old_kit_stays_on(void);
static void test_program_not_reporting_yet_is_starting(void);
static void test_sign_in_needs_a_secure_link(void);
static void test_running_shows_name_address_and_account(void);
static void test_bad_status_file_stays_starting(void);
static void test_json_escapes_text(void);
static void test_device_name_is_the_box_hostname(void);
static struct tailnet_view view_of(int enabled, enum kit_state kit, int running,
  const char *status_json);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_off_shows_nothing();
  test_kit_download_shows_progress();
  test_failed_kit_asks_to_retry();
  test_old_kit_stays_on();
  test_program_not_reporting_yet_is_starting();
  test_sign_in_needs_a_secure_link();
  test_running_shows_name_address_and_account();
  test_bad_status_file_stays_starting();
  test_json_escapes_text();
  test_device_name_is_the_box_hostname();
  if (failures) {
    printf("TAILNET TEST FAILED (%d)\n", failures);
    return 1;
  }
  printf("TAILNET TEST PASSED\n");
  return 0;
}

static void test_off_shows_nothing(void) {
  const char *test = "off shows nothing";
  const struct tailnet_view view = view_of(0, KIT_READY, 1,
    "{\"state\":\"running\",\"name\":\"freetvbox\"}");
  expect(view.state == TAILNET_OFF, test, "off");
  expect(!view.name[0], test, "no name while off");
}

static void test_kit_download_shows_progress(void) {
  const char *test = "kit download shows progress";
  expect(view_of(1, KIT_MISSING, 0, NULL).state == TAILNET_SETTING_UP, test, "missing kit");
  const struct tailnet_facts facts = {1, KIT_DOWNLOADING, 45, 0, NULL};
  struct tailnet_view view;
  tailnet_view_from(&facts, &view);
  expect(view.state == TAILNET_SETTING_UP && view.percent == 45, test, "percent");
}

static void test_failed_kit_asks_to_retry(void) {
  expect(view_of(1, KIT_FAILED, 0, NULL).state == TAILNET_SETUP_FAILED,
    "failed kit asks to retry", "setup failed");
}

static void test_old_kit_stays_on(void) {
  const char *test = "old kit stays on";
  static const enum kit_state states[] = {KIT_MISSING, KIT_DOWNLOADING, KIT_FAILED};
  for (size_t i = 0; i < sizeof states / sizeof states[0]; i++) {
    const struct tailnet_view view = view_of(1, states[i], 1,
      "{\"state\":\"running\",\"address\":\"100.101.102.103\"}");
    expect(view.state == TAILNET_ON && !strcmp(view.address, "100.101.102.103"), test,
      kit_names[states[i]]);
  }
}

static void test_program_not_reporting_yet_is_starting(void) {
  const char *test = "program not reporting yet is starting";
  expect(view_of(1, KIT_READY, 0, NULL).state == TAILNET_STARTING, test, "not running");
  expect(view_of(1, KIT_READY, 1, NULL).state == TAILNET_STARTING, test, "no status file");
  expect(view_of(1, KIT_READY, 1, "{\"state\":\"starting\"}").state == TAILNET_STARTING, test,
    "starting");
}

static void test_sign_in_needs_a_secure_link(void) {
  const char *test = "sign in needs a secure link";
  const struct tailnet_view view = view_of(1, KIT_READY, 1,
    "{\"state\":\"needs-login\",\"login_url\":\"https://login.tailscale.com/a/abc\"}");
  expect(view.state == TAILNET_SIGN_IN, test, "sign in");
  expect(!strcmp(view.sign_in_link, "https://login.tailscale.com/a/abc"), test, "link");
  expect(view_of(1, KIT_READY, 1, "{\"state\":\"needs-login\"}").state == TAILNET_STARTING, test,
    "no link yet");
  expect(view_of(1, KIT_READY, 1,
    "{\"state\":\"needs-login\",\"login_url\":\"http://x\"}").state == TAILNET_STARTING, test,
    "plain http refused");
}

static void test_running_shows_name_address_and_account(void) {
  const char *test = "running shows name, address and account";
  const struct tailnet_view view = view_of(1, KIT_READY, 1,
    "{\"state\":\"running\",\"account\":\"you@example.com\",\"name\":\"freetvbox-1\","
    "\"address\":\"100.101.102.103\",\"home_address\":\"203.1.2.3\"}");
  expect(view.state == TAILNET_ON, test, "on");
  expect(!strcmp(view.name, "freetvbox-1"), test, "name");
  expect(!strcmp(view.address, "100.101.102.103"), test, "address");
  expect(!strcmp(view.account, "you@example.com"), test, "account");
  expect(!strcmp(view.home_address, "203.1.2.3"), test, "the public address of the home");
  char shown[1024];
  tailnet_view_json(&view, shown, sizeof shown);
  expect(!strstr(shown, "203.1.2.3"), test, "the status leaves the public address out");
}

static void test_bad_status_file_stays_starting(void) {
  const char *test = "bad status file stays starting";
  expect(view_of(1, KIT_READY, 1, "{\"state\":").state == TAILNET_STARTING, test, "cut short");
  expect(view_of(1, KIT_READY, 1, "[]").state == TAILNET_STARTING, test, "not an object");
}

static void test_json_escapes_text(void) {
  const char *test = "json escapes text";
  const struct tailnet_view view = view_of(1, KIT_READY, 1,
    "{\"state\":\"running\",\"account\":\"a\\\"b\",\"name\":\"freetvbox\"}");
  char json[512];
  tailnet_view_json(&view, json, sizeof json);
  expect(!strcmp(json, "{\"state\":\"on\",\"account\":\"a\\\"b\",\"name\":\"freetvbox\"}"), test,
    json);
  const struct tailnet_view off = view_of(0, KIT_MISSING, 0, NULL);
  tailnet_view_json(&off, json, sizeof json);
  expect(!strcmp(json, "{\"state\":\"off\"}"), test, json);
}

static void test_device_name_is_the_box_hostname(void) {
  const char *test = "device name is the box hostname";
  char name[64];
  tailnet_device_name("freetvbox-1a2b", name, sizeof name);
  expect(!strcmp(name, "freetvbox-1a2b"), test, "hostname used");
  tailnet_device_name("", name, sizeof name);
  expect(!strcmp(name, "freetvbox"), test, "empty falls back");
  tailnet_device_name(NULL, name, sizeof name);
  expect(!strcmp(name, "freetvbox"), test, "missing falls back");
  tailnet_device_name("Bad Name", name, sizeof name);
  expect(!strcmp(name, "freetvbox"), test, "not a DNS label falls back");
  tailnet_device_name("freetvbox-", name, sizeof name);
  expect(!strcmp(name, "freetvbox"), test, "trailing hyphen falls back");
}

static struct tailnet_view view_of(int enabled, enum kit_state kit, int running,
  const char *status_json) {
  const struct tailnet_facts facts = {enabled, kit, 0, running, status_json};
  struct tailnet_view view;
  tailnet_view_from(&facts, &view);
  return view;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
