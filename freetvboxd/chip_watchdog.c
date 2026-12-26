#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "chip_watchdog.h"
#include "chip_watchdog_rules.h"
#include "monotonic.h"

#define SWITCH_FILE "/tmp/sda1/freetvbox/chip-watchdog.enabled"
#define OPT_OUT_FILE "/tmp/sda1/freetvbox/chip-watchdog.disabled"
#define RESETS_FILE "/root/freetvbox/chip-resets"
#define NEXUS_OPENED_FILE "/tmp/freetvbox-nexus-opened"
#define ARMED_FILE "/tmp/freetvbox-chip-watchdog-armed"
#define RESET_LIST_FILE "/proc/device-tree/bolt/reset-list"
#define TIMEOUT_REGISTER 0x0040a7a8U
#define COMMAND_REGISTER 0x0040a7acU
#define START_FIRST 0xff00U
#define START_SECOND 0x00ffU
#define STOP_FIRST 0xee00U
#define STOP_SECOND 0x00eeU
#define TIMEOUT_SECONDS 120
#define RESET_LIST_BYTES 256
#define RESET_TEXT 128

int NEXUS_Platform_ReadRegister(uint32_t address, uint32_t *value);
int NEXUS_Platform_WriteRegister(uint32_t address, uint32_t value);

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int stopped;
static int armed;
static int froze_this_boot;
static int resets_in_a_row = -1;
static int steady_noted;
static int64_t armed_ms;
static int64_t last_pet_ms;
static char reset_text[RESET_TEXT] = "unknown";

static void create_switch_when_on_by_default(void);
static int exists(const char *path);
static int allowed(void);
static void arm(void);
static void touch(const char *path);
static void start_counting(void);
static void disarm(void);
static void note_steady_run(int64_t now);
static int read_number(const char *path);
static void write_number(const char *path, int value);

void chip_watchdog_note_nexus_opened(void) {
  touch(NEXUS_OPENED_FILE);
}

void chip_watchdog_note_boot(void) {
  create_switch_when_on_by_default();
  char list[RESET_LIST_BYTES] = {0};
  const int file = open(RESET_LIST_FILE, O_RDONLY);
  const ssize_t got = file >= 0 ? read(file, list, sizeof list) : -1;
  if (file >= 0) close(file);
  if (got > 0) {
    froze_this_boot = chip_reset_list_froze(list, (size_t)got);
    chip_reset_list_text(list, (size_t)got, reset_text, sizeof reset_text);
  }
  const int before = read_number(RESETS_FILE);
  resets_in_a_row = chip_watchdog_resets_after_boot(froze_this_boot, before);
  if (resets_in_a_row != (before < 0 ? 0 : before)) write_number(RESETS_FILE, resets_in_a_row);
  printf("FREETVBOXD CHIP_RESET LIST=%s FROZE=%d IN_A_ROW=%d\n", reset_text, froze_this_boot,
    resets_in_a_row);
}

void chip_watchdog_pet(void) {
  pthread_mutex_lock(&lock);
  const int64_t now = monotonic_ms();
  const int due = !stopped && chip_watchdog_pet_due(armed, now, last_pet_ms);
  if (due && !armed) arm();
  if (due && armed) {
    start_counting();
    last_pet_ms = now;
    note_steady_run(now);
  }
  pthread_mutex_unlock(&lock);
}

void chip_watchdog_stop(const char *reason) {
  pthread_mutex_lock(&lock);
  stopped = 1;
  const int was_armed = armed;
  if (was_armed) disarm();
  armed = 0;
  if (was_armed) unlink(ARMED_FILE);
  pthread_mutex_unlock(&lock);
  if (!was_armed) return;
  printf("FREETVBOXD CHIP_WATCHDOG STOPPED REASON=%s\n", reason);
  fflush(stdout);
}

void chip_watchdog_resume(void) {
  pthread_mutex_lock(&lock);
  stopped = 0;
  pthread_mutex_unlock(&lock);
}

int chip_watchdog_restarted_after_freezing(void) {
  return froze_this_boot;
}

void chip_watchdog_describe_json(char *out, unsigned long size) {
  snprintf(out, size, "{\"armed\":%d,\"timeout_seconds\":%d,\"restarted_after_freezing\":%d,"
    "\"reset_list\":\"%s\"}", armed, TIMEOUT_SECONDS, froze_this_boot, reset_text);
}

static void create_switch_when_on_by_default(void) {
  if (!chip_watchdog_switch_wanted(CHIP_WATCHDOG_ON_BY_DEFAULT, exists(SWITCH_FILE),
    exists(OPT_OUT_FILE))) return;
  touch(SWITCH_FILE);
  printf("FREETVBOXD CHIP_WATCHDOG SWITCH_CREATED=%d\n", exists(SWITCH_FILE));
}

static int exists(const char *path) {
  return access(path, F_OK) == 0;
}

static int allowed(void) {
  static int decision = -1;
  if (decision >= 0) return decision;
  const int switched_on = exists(SWITCH_FILE);
  decision = chip_watchdog_should_arm(switched_on, resets_in_a_row < 0 ? 0 : resets_in_a_row);
  if (!decision) {
    printf("FREETVBOXD CHIP_WATCHDOG OFF SWITCH=%d IN_A_ROW=%d\n", switched_on, resets_in_a_row);
  }
  return decision;
}

static void arm(void) {
  static int read_back_failed;
  if (read_back_failed || !allowed()) return;
  NEXUS_Platform_WriteRegister(TIMEOUT_REGISTER, chip_watchdog_ticks(TIMEOUT_SECONDS));
  uint32_t timeout = 0;
  NEXUS_Platform_ReadRegister(TIMEOUT_REGISTER, &timeout);
  const int matches = timeout == chip_watchdog_ticks(TIMEOUT_SECONDS);
  printf("FREETVBOXD CHIP_WATCHDOG ARMED=%d TIMEOUT_S=%d READ_BACK=%u\n", matches,
    TIMEOUT_SECONDS, (unsigned)timeout);
  read_back_failed = !matches;
  if (!matches) return;
  touch(ARMED_FILE);
  start_counting();
  armed = 1;
  if (!armed_ms) armed_ms = monotonic_ms();
}

static void touch(const char *path) {
  const int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (file >= 0) close(file);
}

static void start_counting(void) {
  NEXUS_Platform_WriteRegister(TIMEOUT_REGISTER, chip_watchdog_ticks(TIMEOUT_SECONDS));
  NEXUS_Platform_WriteRegister(COMMAND_REGISTER, START_FIRST);
  NEXUS_Platform_WriteRegister(COMMAND_REGISTER, START_SECOND);
}

static void disarm(void) {
  NEXUS_Platform_WriteRegister(COMMAND_REGISTER, STOP_FIRST);
  NEXUS_Platform_WriteRegister(COMMAND_REGISTER, STOP_SECOND);
}

static void note_steady_run(int64_t now) {
  if (steady_noted || !chip_watchdog_ran_steady(now, armed_ms)) return;
  steady_noted = 1;
  if (resets_in_a_row > 0) write_number(RESETS_FILE, 0);
  resets_in_a_row = 0;
}

static int read_number(const char *path) {
  FILE *file = fopen(path, "r");
  if (!file) return -1;
  int value = -1;
  if (fscanf(file, "%d", &value) != 1) value = -1;
  fclose(file);
  return value;
}

static void write_number(const char *path, int value) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fprintf(file, "%d\n", value);
  fflush(file);
  fsync(fileno(file));
  fclose(file);
}
