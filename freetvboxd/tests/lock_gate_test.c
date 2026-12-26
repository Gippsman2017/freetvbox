#include <stdio.h>
#include "lock_gate.h"
#include "pace.h"

static int failures;

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  printf("FAILED %s\n", what);
}

static void test_network_callers_hold_one_tuner_at_most(void) {
  const struct lock_gate gate = {0};
  expect(lock_gate_admits(&gate, 1000, 0, 0), "the first network check gets a tuner");
  expect(!lock_gate_admits(&gate, 1000, 0, 1), "a second network check gets none");
  expect(lock_gate_admits(&gate, 1000, 1, 1), "the box itself is not limited by the network");
}

static void test_a_claim_takes_the_tuner_back(void) {
  struct lock_gate gate = {0};
  expect(!lock_gate_take_back(&gate, 1000, 0), "nothing to take back");
  expect(!lock_gate_stopped(&gate, 1000), "no claim, no stop");
  expect(lock_gate_take_back(&gate, 1000, 4), "a claim stops running checks");
  expect(lock_gate_stopped(&gate, 1001), "a running check reads the stop at once");
  expect(!lock_gate_admits(&gate, 5000, 0, 0), "the network can not take the tuner again");
  expect(!lock_gate_admits(&gate, 5000, 1, 0), "nor can a new check on the box");
  expect(lock_gate_admits(&gate, 1000 + LOCK_GATE_BARRED_MS, 0, 0), "checks go on afterwards");
}

static void test_a_claim_waits_long_enough_but_not_for_ever(void) {
  expect(lock_gate_deadline(0, 500, 3000) == 3500, "a claim waits for the check to end");
  expect(lock_gate_deadline(0, 60000, 3000) == LOCK_GATE_LONGEST_WAIT_MS, "the wait has an end");
}

static void test_pace(void) {
  struct pace pace = {0};
  expect(pace_allows(&pace, 5, 30000), "the first one starts, also just after a start-up");
  expect(!pace_allows(&pace, 30004, 30000), "one inside the gap is refused");
  expect(pace_allows(&pace, 30005, 30000), "one after the gap starts");
  expect(!pace_allows(&pace, 30006, 30000), "the gap starts again");
}

int main(void) {
  test_network_callers_hold_one_tuner_at_most();
  test_a_claim_takes_the_tuner_back();
  test_a_claim_waits_long_enough_but_not_for_ever();
  test_pace();
  printf(failures ? "lock_gate_test: %d failed\n" : "lock_gate_test: ok\n", failures);
  return failures != 0;
}
