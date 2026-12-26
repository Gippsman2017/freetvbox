#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "computer_pairing.h"

static int failures;
static char shown_pin[PIN_GATE_DIGITS + 1];
static char shown_who[COMPUTER_PAIRING_WHO_LIMIT];
static char confirm_who[COMPUTER_PAIRING_WHO_LIMIT];
static int hides;
static int adds;
static char added_key[128];
static char added_name[64];
static char added_address[64];
static int standby;
static int tv_answer;
static char state_file[128];
static long fake_seconds = 1;
static long wall_start;

static void show(const char *pin, const char *who);
static void confirm(const char *who);
static void *press_on_tv(void *unused);
static void hide(void);
static enum developer_add_result add(const char *key, const char *name, const char *address);
static int standing_by(void);
static int lan_contains(unsigned address);
static void test_standby_refused(void);
static void test_ok_on_the_tv_adds_the_key_once(void);
static void test_back_on_the_tv_adds_nothing(void);
static void test_no_answer_adds_nothing(void);
static void test_finish_from_another_computer_refused(void);
static void test_finish_in_standby_refused(void);
static void test_code_expires(void);
static void test_lockouts_lengthen(void);
static void test_three_wrong_guesses_end_the_code(void);
static void test_lockout_survives_a_restart(void);
static void test_lockouts_decay(void);
static void configure(const char *path);
static void configure_with_floor(const char *path, long floor);
static void test_saved_lockout_is_capped(void);
static void test_home_network_only(void);
static void test_headers(void);
static void test_names(void);
static enum computer_pairing_answer finish(const char *pin);
static void lock_out(void);
static void advance(long seconds);
static long monotonic_seconds(void);
static long wall_seconds(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  wall_start = (long)time(NULL);
  snprintf(state_file, sizeof state_file, "/tmp/computer-pairing-test-%d", (int)getpid());
  configure(state_file);
  test_standby_refused();
  test_ok_on_the_tv_adds_the_key_once();
  test_back_on_the_tv_adds_nothing();
  test_no_answer_adds_nothing();
  test_code_expires();
  test_finish_from_another_computer_refused();
  test_finish_in_standby_refused();
  test_three_wrong_guesses_end_the_code();
  test_lockouts_lengthen();
  test_lockout_survives_a_restart();
  test_lockouts_decay();
  test_saved_lockout_is_capped();
  test_home_network_only();
  test_headers();
  test_names();
  remove(state_file);
  if (failures) return 1;
  printf("computer_pairing_test: all passed\n");
  return 0;
}

static void test_standby_refused(void) {
  int retry = 0;
  standby = 1;
  expect(computer_pairing_start("Laptop", "192.168.1.9", &retry) == COMPUTER_PAIRING_STANDBY,
    "standby", "no code while the box is in standby");
  standby = 0;
}

static void test_ok_on_the_tv_adds_the_key_once(void) {
  const char *test = "OK on the TV";
  int retry = 0;
  expect(computer_pairing_start("Jo's MacBook", "192.168.1.9", &retry) ==
    COMPUTER_PAIRING_SHOWN, test, "code shown");
  expect(!strcmp(shown_who, "192.168.1.9 (Jos MacBook)"), test,
    "the TV shows the address first, then the cleaned name");
  expect(computer_pairing_start("Other", "192.168.1.10", &retry) == COMPUTER_PAIRING_TOO_SOON,
    test, "a second start right away is refused");
  tv_answer = 1;
  expect(finish(shown_pin) == COMPUTER_PAIRING_ADDED, test, "right code and OK add the key");
  expect(!strcmp(confirm_who, "192.168.1.9 (Jos MacBook)"), test, "the confirm shows it");
  expect(!strcmp(added_key, "ssh-ed25519 AAAA jo") && !strcmp(added_address, "192.168.1.9"),
    test, "the key and address are saved");
  expect(!strcmp(added_name, "Jos MacBook"), test, "the cleaned name is saved");
  expect(finish(shown_pin) == COMPUTER_PAIRING_NO_CODE, test, "the code works once");
}

static void test_back_on_the_tv_adds_nothing(void) {
  const char *test = "Back on the TV";
  int retry = 0;
  advance(1);
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  const int before = adds;
  tv_answer = -1;
  expect(finish(shown_pin) == COMPUTER_PAIRING_DECLINED, test, "declined");
  expect(adds == before, test, "no key added");
}

static void test_no_answer_adds_nothing(void) {
  const char *test = "no answer on the TV";
  int retry = 0;
  advance(1);
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  const int before = adds;
  tv_answer = 0;
  expect(finish(shown_pin) == COMPUTER_PAIRING_DECLINED, test, "declined after the wait");
  expect(adds == before, test, "no key added");
}

static void test_code_expires(void) {
  int retry = 0;
  advance(1);
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  advance(3);
  tv_answer = 1;
  expect(finish(shown_pin) == COMPUTER_PAIRING_NO_CODE, "code expires", "an old code is refused");
}

static void test_finish_from_another_computer_refused(void) {
  const char *test = "finish from another computer";
  int retry = 0;
  advance(1);
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  const int before = adds;
  tv_answer = 1;
  expect(computer_pairing_finish(shown_pin, "ssh-ed25519 AAAA guest", "Laptop", "192.168.1.66",
    &retry) == COMPUTER_PAIRING_WRONG_CODE, test, "the right code from another address is refused");
  expect(adds == before, test, "no key added");
  expect(finish(shown_pin) == COMPUTER_PAIRING_ADDED, test,
    "the computer that asked can still use the code");
}

static void test_finish_in_standby_refused(void) {
  const char *test = "finish in standby";
  int retry = 0;
  advance(1);
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  const int before = adds;
  tv_answer = 1;
  standby = 1;
  expect(finish(shown_pin) == COMPUTER_PAIRING_STANDBY, test, "refused while in standby");
  standby = 0;
  expect(adds == before, test, "no key added");
  expect(finish(shown_pin) == COMPUTER_PAIRING_ADDED, test, "the code works after the wake");
}

static void test_three_wrong_guesses_end_the_code(void) {
  const char *test = "three wrong guesses";
  int retry = 0;
  configure("");
  advance(1);
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  char wrong[PIN_GATE_DIGITS + 1];
  snprintf(wrong, sizeof wrong, "%s", shown_pin);
  wrong[0] = wrong[0] == '9' ? '0' : (char)(wrong[0] + 1);
  for (int i = 0; i < 3; i++) finish(wrong);
  tv_answer = 1;
  expect(finish(shown_pin) == COMPUTER_PAIRING_NO_CODE, test,
    "the right code no longer works after 3 wrong guesses");
  expect(computer_pairing_start("Laptop", "192.168.1.9", &retry) == COMPUTER_PAIRING_SHOWN,
    test, "a new code can be asked for");
  for (int i = 0; i < 2; i++) finish(wrong[0] == shown_pin[0] ? "000000" : wrong);
  expect(computer_pairing_start("Laptop", "192.168.1.9", &retry) == COMPUTER_PAIRING_LOCKED,
    test, "five wrong guesses across codes lock pairing");
  configure(state_file);
}

static void test_lockouts_lengthen(void) {
  const char *test = "lockouts";
  int retry = 0;
  remove(state_file);
  configure(state_file);
  advance(1);
  lock_out();
  expect(computer_pairing_start("Laptop", "192.168.1.9", &retry) == COMPUTER_PAIRING_LOCKED &&
    retry == 1, test, "the first lockout is the shortest");
  advance(2);
  lock_out();
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  expect(retry == 2, test, "the second lockout is longer");
}

static void test_lockout_survives_a_restart(void) {
  const char *test = "lockout on disk";
  int retry = 0;
  configure("");
  expect(computer_pairing_start("Laptop", "192.168.1.9", &retry) != COMPUTER_PAIRING_LOCKED,
    test, "a box with no saved state is not locked");
  configure(state_file);
  expect(computer_pairing_start("Laptop", "192.168.1.9", &retry) == COMPUTER_PAIRING_LOCKED,
    test, "the saved lockout applies after a restart");
}

static void test_lockouts_decay(void) {
  const char *test = "lockouts decay";
  int retry = 0;
  advance(10);
  lock_out();
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  expect(retry == 1, test, "quiet time drops the lockout level");
}

static void test_home_network_only(void) {
  const char *test = "home network only";
  expect(computer_pairing_allowed_peer(0xC0A80109u, 0), test, "home network allowed");
  expect(!computer_pairing_allowed_peer(0x0A000002u, 0), test, "a subnet the box is not on");
  expect(!computer_pairing_allowed_peer(0x7F000001u, 1), test, "the box itself refused");
  expect(!computer_pairing_allowed_peer(0x64650203u, 0), test, "tailnet addresses refused");
  expect(!computer_pairing_allowed_peer(0, 0), test, "an unknown peer refused");
}

static void test_headers(void) {
  const char *test = "headers";
  expect(computer_pairing_headers_ok("POST /computer-pairing HTTP/1.1\r\nHost: b\r\n"
    "Content-Type: application/json\r\n\r\n{}"), test, "JSON accepted");
  expect(computer_pairing_headers_ok("POST /x HTTP/1.1\r\ncontent-type: application/json; "
    "charset=utf-8\r\n\r\n"), test, "a charset is fine");
  expect(!computer_pairing_headers_ok("POST /x HTTP/1.1\r\nContent-Type: text/plain\r\n\r\n"),
    test, "plain text refused");
  expect(!computer_pairing_headers_ok("POST /x HTTP/1.1\r\n\r\n"), test, "no type refused");
  expect(!computer_pairing_headers_ok("POST /x HTTP/1.1\r\nOrigin: http://evil\r\n"
    "Content-Type: application/json\r\n\r\n"), test, "browser requests refused");
}

static void test_names(void) {
  const char *test = "names";
  char who[COMPUTER_PAIRING_WHO_LIMIT];
  computer_pairing_describe("Evil\n\x1b[31mName", "10.0.0.2", who, sizeof who);
  expect(!strcmp(who, "10.0.0.2 (Evil31mName)"), test, "control characters dropped");
  computer_pairing_describe("Press OK: it's your TV's update!", "10.0.0.2", who, sizeof who);
  expect(!strcmp(who, "10.0.0.2 (Press OK its your TVs up)"), test,
    "punctuation dropped and the name cut to 24 characters");
  computer_pairing_describe("", "10.0.0.2", who, sizeof who);
  expect(!strcmp(who, "10.0.0.2"), test, "address alone");
}

static enum computer_pairing_answer finish(const char *pin) {
  int retry = 0;
  return computer_pairing_finish(pin, "ssh-ed25519 AAAA jo", "Jo's MacBook", "192.168.1.9",
    &retry);
}

static void lock_out(void) {
  for (int guesses = 0; guesses < PIN_GATE_ATTEMPTS;) {
    int retry = 0;
    if (computer_pairing_start("Laptop", "192.168.1.9", &retry) != COMPUTER_PAIRING_SHOWN) {
      advance(1);
      continue;
    }
    char wrong[PIN_GATE_DIGITS + 1];
    snprintf(wrong, sizeof wrong, "%s", shown_pin);
    wrong[0] = wrong[0] == '9' ? '0' : (char)(wrong[0] + 1);
    for (int i = 0; i < 2 && guesses < PIN_GATE_ATTEMPTS; i++, guesses++) finish(wrong);
  }
}

static void configure(const char *path) {
  configure_with_floor(path, 0);
}

static void configure_with_floor(const char *path, long floor) {
  const struct computer_pairing_hooks hooks = {show, confirm, hide, add, standing_by,
    lan_contains, path[0] ? path : NULL, floor, monotonic_seconds, wall_seconds};
  computer_pairing_configure(&hooks);
}

static void test_saved_lockout_is_capped(void) {
  const char *test = "saved lockout";
  int retry = 0;
  FILE *file = fopen(state_file, "w");
  fprintf(file, "2 0 %ld %ld\n", wall_seconds() + 10L * 365 * 86400, wall_seconds());
  fclose(file);
  configure(state_file);
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  expect(retry > 0 && retry <= 4, test, "a lockout years ahead is cut to the longest lockout");
  configure_with_floor(state_file, wall_seconds() + 86400);
  computer_pairing_start("Laptop", "192.168.1.9", &retry);
  expect(retry == 2, test, "an unknown clock keeps the level and restarts its timer");
}

static void show(const char *pin, const char *who) {
  snprintf(shown_pin, sizeof shown_pin, "%s", pin);
  snprintf(shown_who, sizeof shown_who, "%s", who);
}

static void confirm(const char *who) {
  snprintf(confirm_who, sizeof confirm_who, "%s", who);
  if (!tv_answer) return;
  pthread_t thread;
  pthread_create(&thread, NULL, press_on_tv, NULL);
  pthread_detach(thread);
}

static void *press_on_tv(void *unused) {
  (void)unused;
  usleep(50000);
  computer_pairing_confirmed(tv_answer > 0);
  return NULL;
}

static void hide(void) {
  hides++;
}

static enum developer_add_result add(const char *key, const char *name, const char *address) {
  adds++;
  snprintf(added_key, sizeof added_key, "%s", key);
  snprintf(added_name, sizeof added_name, "%s", name);
  snprintf(added_address, sizeof added_address, "%s", address);
  return DEVELOPER_ADDED;
}

static int standing_by(void) {
  return standby;
}

static int lan_contains(unsigned address) {
  return (address >> 8) == 0xC0A801u;
}

static void advance(long seconds) {
  fake_seconds += seconds;
}

static long monotonic_seconds(void) {
  return fake_seconds;
}

static long wall_seconds(void) {
  return wall_start + fake_seconds;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}
