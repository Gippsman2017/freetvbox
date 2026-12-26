#include <stdio.h>
#include <string.h>
#include "settings_unlocks.h"

static int failures;

static void test_ten_minutes(void);
static void test_each_device_alone(void);
static void test_a_new_pin(void);
static void test_drop(void);
static void test_many_devices(void);
static void test_each_visit_alone(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_ten_minutes();
  test_each_device_alone();
  test_a_new_pin();
  test_drop();
  test_each_visit_alone();
  test_many_devices();
  if (failures) {
    printf("settings_unlocks_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("settings_unlocks_test: all passed\n");
  return 0;
}

static void test_ten_minutes(void) {
  const char *test = "ten minutes";
  expect(!settings_unlocks_held("phone", "", "pin", 100), test, "closed before the PIN");
  settings_unlocks_add("phone", "", "pin", 100);
  expect(settings_unlocks_held("phone", "", "pin", 699), test, "open for 10 minutes");
  settings_unlocks_extend("phone", "", 699);
  expect(settings_unlocks_held("phone", "", "pin", 1298), test,
    "a change starts the 10 minutes again");
  expect(!settings_unlocks_held("phone", "", "pin", 1299), test, "closed after 10 minutes");
  settings_unlocks_extend("phone", "", 1299);
  expect(!settings_unlocks_held("phone", "", "pin", 1300), test, "a late change opens nothing");
}

static void test_each_device_alone(void) {
  const char *test = "each device";
  settings_unlocks_add("phone", "", "pin", 0);
  expect(!settings_unlocks_held("tablet", "", "pin", 1), test, "a second device stays closed");
  settings_unlocks_add("tablet", "", "pin", 1);
  settings_unlocks_drop("phone", "");
  expect(!settings_unlocks_held("phone", "", "pin", 2), test, "one device closes");
  expect(settings_unlocks_held("tablet", "", "pin", 2), test, "and the other stays open");
  settings_unlocks_drop("tablet", "");
  expect(!settings_unlocks_held("", "", "pin", 2), test, "no device, no unlock");
}

static void test_a_new_pin(void) {
  const char *test = "new pin";
  settings_unlocks_add("phone", "", "old", 0);
  expect(!settings_unlocks_held("phone", "", "new", 1), test, "a new PIN closes it");
  expect(!settings_unlocks_held("phone", "", "old", 2), test, "for good");
}

static void test_drop(void) {
  const char *test = "drop";
  settings_unlocks_drop("nobody", "");
  settings_unlocks_drop("", "");
  settings_unlocks_add("phone", "", "pin", 0);
  settings_unlocks_drop("phone", "");
  settings_unlocks_drop("phone", "");
  settings_unlocks_add("phone", "", "pin", 5);
  expect(settings_unlocks_held("phone", "", "pin", 604), test, "the PIN opens it again");
  settings_unlocks_drop("phone", "");
}

static void test_each_visit_alone(void) {
  const char *test = "each visit";
  settings_unlocks_add("phone", "first", "pin", 0);
  expect(settings_unlocks_held("phone", "first", "pin", 1), test, "the visit is open");
  expect(!settings_unlocks_held("phone", "second", "pin", 1), test, "the next visit is not");
  expect(!settings_unlocks_held("phone", "", "pin", 1), test, "a call with no visit is not");
  settings_unlocks_add("phone", "second", "pin", 1);
  settings_unlocks_drop("phone", "second");
  expect(settings_unlocks_held("phone", "first", "pin", 2), test, "the other tab stays open");
  settings_unlocks_add("phone", "second", "pin", 2);
  settings_unlocks_drop_device("phone");
  expect(!settings_unlocks_held("phone", "first", "pin", 3), test, "a forgotten device closes");
  expect(!settings_unlocks_held("phone", "second", "pin", 3), test, "in each visit");
  const char *long_visit = "0123456789012345678901234567890123456789";
  settings_unlocks_add("phone", long_visit, "pin", 3);
  expect(!settings_unlocks_held("phone", long_visit, "pin", 4), test, "a long visit opens nothing");
}

static void test_many_devices(void) {
  const char *test = "many devices";
  char token[16];
  for (int i = 0; i <= SETTINGS_UNLOCK_DEVICES; i++) {
    snprintf(token, sizeof token, "device%d", i);
    settings_unlocks_add(token, "", "pin", i);
  }
  expect(!settings_unlocks_held("device0", "", "pin", 50), test, "the oldest makes way");
  expect(settings_unlocks_held("device1", "", "pin", 50), test, "the second stays");
  expect(settings_unlocks_held(token, "", "pin", 50), test, "the newest is open");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
