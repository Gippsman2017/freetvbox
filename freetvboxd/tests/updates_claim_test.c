#include <pthread.h>
#ifdef __APPLE__
static inline int pthread_condattr_setclock(pthread_condattr_t *attributes, int clock) {
  return (void)attributes, (void)clock, 0;
}
#endif
#include "updates.c"

static int claim_in_install;
static int claim_answer;
static int placed;
static int failures;

static void test_no_install_after_a_claimed_restart(void);
static void test_no_go_back_after_a_claimed_restart(void);
static void test_no_claim_during_an_install(void);
static void test_no_claim_after_the_reboot_started(void);
static void begin(void);
static void expect(int condition, const char *what);

int main(void) {
  test_no_install_after_a_claimed_restart();
  test_no_go_back_after_a_claimed_restart();
  test_no_claim_during_an_install();
  test_no_claim_after_the_reboot_started();
  if (failures) return 1;
  printf("UPDATES CLAIM TEST OK\n");
  return 0;
}

static void test_no_install_after_a_claimed_restart(void) {
  begin();
  expect(updates_claim_restart(), "a restart is claimed while nothing installs");
  install("9.9.9");
  expect(!placed, "no install after the claim");
  expect(status.phase == UPDATE_PHASE_READY, "the update stays ready for the next start");
}

static void test_no_go_back_after_a_claimed_restart(void) {
  begin();
  updates_claim_restart();
  revert();
  expect(status.phase == UPDATE_PHASE_READY && !status.reverting, "no go back after the claim");
}

static void test_no_claim_during_an_install(void) {
  begin();
  claim_in_install = 1;
  install("9.9.9");
  expect(placed && !claim_answer, "no claim while an update installs");
}

static void test_no_claim_after_the_reboot_started(void) {
  begin();
  reboot_started = 1;
  expect(!updates_claim_restart(), "no claim after the update started its reboot");
}

static void begin(void) {
  restart_claimed = reboot_started = claim_in_install = placed = 0;
  claim_answer = -1;
  status = (struct update_status){.phase = UPDATE_PHASE_READY};
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

int games_runner_place(const char *data, const char *next, const char *own_sha256) {
  (void)data, (void)next, (void)own_sha256;
  placed = 1;
  if (claim_in_install) claim_answer = updates_claim_restart();
  return -1;
}

const char games_runner_sha256[] = "";
const char media_helper_sha256[] = "";
int paired_program_place(const char *name, const char *data, const char *next,
  const char *own_sha256) {
  return (void)name, (void)data, (void)next, (void)own_sha256, -1;
}
int uninstall_requested(void) { return 0; }
int reset_now_waiting(void) { return 0; }
void update_standby_sync(void) {}
void durable_save_flush(void) {}
void boot_cause_before_clean_reboot(void) {}
void chip_watchdog_stop(const char *reason) { (void)reason; }
void chip_watchdog_resume(void) {}
