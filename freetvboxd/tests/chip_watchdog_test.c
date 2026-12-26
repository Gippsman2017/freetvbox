#include <stdio.h>
#include <string.h>
#include "chip_watchdog_rules.h"
#include "wrap_points.h"

static int failures;

static void expect(int condition, const char *test, const char *what);
static void test_reset_lists(void);
static void test_reset_text(void);
static void test_ticks(void);
static void test_arming(void);
static void test_switch_default(void);
static void test_resets_in_a_row(void);
static void test_petting_across_wraps(void);
static void test_steady_run_across_wraps(void);

int main(void) {
  test_reset_lists();
  test_reset_text();
  test_ticks();
  test_arming();
  test_switch_default();
  test_resets_in_a_row();
  test_petting_across_wraps();
  test_steady_run_across_wraps();
  if (failures) {
    printf("chip_watchdog_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("chip_watchdog_test: all passed\n");
  return 0;
}

static void test_switch_default(void) {
  const char *test = "switch default";
  expect(!chip_watchdog_switch_wanted(0, 0, 0), test, "off by default creates nothing");
  expect(chip_watchdog_switch_wanted(1, 0, 0), test, "on by default creates the switch");
  expect(!chip_watchdog_switch_wanted(1, 1, 0), test, "an existing switch is left alone");
  expect(!chip_watchdog_switch_wanted(1, 0, 1), test, "the opt-out file keeps it off");
}

static void test_reset_lists(void) {
  const char power_on[] = "power_on";
  expect(!chip_reset_list_froze(power_on, sizeof power_on), "reset list", "power on");
  const char watchdog[] = "watchdog_timer";
  expect(chip_reset_list_froze(watchdog, sizeof watchdog), "reset list", "watchdog alone");
  const char both[] = "software_master\0watchdog_timer";
  expect(chip_reset_list_froze(both, sizeof both), "reset list", "watchdog second");
  const char software[] = "software_master";
  expect(!chip_reset_list_froze(software, sizeof software), "reset list", "reboot");
  const char cut[] = {'w', 'a', 't', 'c', 'h'};
  expect(!chip_reset_list_froze(cut, sizeof cut), "reset list", "no terminator, no match");
  expect(!chip_reset_list_froze("", 0), "reset list", "empty");
}

static void test_reset_text(void) {
  const char both[] = "software_master\0watchdog_timer";
  char text[64];
  chip_reset_list_text(both, sizeof both, text, sizeof text);
  expect(!strcmp(text, "software_master,watchdog_timer"), "reset text", "joined");
  char small[6];
  chip_reset_list_text(both, sizeof both, small, sizeof small);
  expect(!strcmp(small, "softw"), "reset text", "cut to fit");
}

static void test_ticks(void) {
  expect(chip_watchdog_ticks(120) == 3240000000U, "ticks", "120 s at 27 MHz");
  expect(chip_watchdog_ticks(400) == 159U * 27000000U, "ticks", "capped below 32 bits");
  expect(chip_watchdog_ticks(0) == 27000000U, "ticks", "at least one second");
}

static void test_arming(void) {
  expect(!chip_watchdog_should_arm(0, 0), "arming", "switch off");
  expect(chip_watchdog_should_arm(1, 0), "arming", "switch on");
  expect(chip_watchdog_should_arm(1, 2), "arming", "after two resets");
  expect(!chip_watchdog_should_arm(1, 3), "arming", "stops after three resets in a row");
}

static void test_resets_in_a_row(void) {
  expect(chip_watchdog_resets_after_boot(0, 2) == 0, "resets", "normal boot clears");
  expect(chip_watchdog_resets_after_boot(1, -1) == 1, "resets", "first freeze");
  expect(chip_watchdog_resets_after_boot(1, 2) == 3, "resets", "third freeze");
}

static void test_petting_across_wraps(void) {
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    const int64_t at = wrap_points[i].ms;
    const char *name = wrap_points[i].name;
    expect(chip_watchdog_pet_due(0, at, 0), "petting, first pet after a late start", name);
    expect(!chip_watchdog_pet_due(1, at + 499, at - 500), "petting, too soon across", name);
    expect(chip_watchdog_pet_due(1, at + 500, at - 500), "petting, due across", name);
    expect(chip_watchdog_pet_due(1, at + 60000, at - 500), "petting, overdue across", name);
  }
}

static void test_steady_run_across_wraps(void) {
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    const int64_t at = wrap_points[i].ms;
    const char *name = wrap_points[i].name;
    const int64_t armed = at - CHIP_WATCHDOG_STEADY_MS / 2;
    expect(!chip_watchdog_ran_steady(armed + CHIP_WATCHDOG_STEADY_MS - 1, armed),
      "steady run, not yet across", name);
    expect(chip_watchdog_ran_steady(armed + CHIP_WATCHDOG_STEADY_MS, armed),
      "steady run, reached across", name);
    expect(!chip_watchdog_ran_steady(at + 1000, at), "steady run, armed late", name);
  }
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
