#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "network_rescue.h"
#include "wifi.h"
#include "wifi_boot.h"
#include "wifi_memory.h"

int yos_net_initWIFIDriver(void);
int yos_systemcall_runSystemCMD(const char *command, int *result);

#define WIFI_ADDRESS_FILE "/tmp/freetvbox-dhcp/wlan0/address"
#define WIFI_ADDRESS_TEXT 48
#define RETRY_AFTER_SECONDS 60
#define RETRY_CHECK_SECONDS 5

enum wifi_state { WIFI_OFF, WIFI_SKIPPED_AFTER_FAILURE, WIFI_LOADING, WIFI_LOADED, WIFI_NO_INTERFACE };

static const struct wifi_boot_paths box_paths = {
  .enabled = "/tmp/sda1/freetvbox/wifi.enabled",
  .attempt = "/tmp/sda1/freetvbox/wifi.attempt",
  .interface = "/sys/class/net/wlan0",
  .started_this_boot = "/tmp/freetvbox-wifi-started",
  .retried = "/tmp/sda1/freetvbox/wifi.retried",
};

static const char *const state_names[] = {"off", "skipped-after-failure", "loading", "loaded",
  "no-interface"};
static volatile int wifi_state = WIFI_OFF;
static volatile int driver_rc;
static struct wifi_hooks box_hooks;

static enum wifi_state state_after(enum wifi_boot_step step);
static void read_address(char *out, size_t size);
static void start_thread(void *(*work)(void *));
static void *load_driver(void *argument);
static void *load_when_alone(void *argument);
static void load(void);

void wifi_start(const struct wifi_hooks *hooks) {
  box_hooks = *hooks;
  const enum wifi_boot_step step = wifi_boot_begin(&box_paths);
  wifi_state = state_after(step);
  printf("FREETVBOXD WIFI BOOT_STEP=%s\n", wifi_boot_step_name(step));
  if (step == WIFI_BOOT_LOAD) {
    box_hooks.hold_first_tunes();
    start_thread(load_driver);
  }
  if (step == WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD) start_thread(load_when_alone);
}

void wifi_describe_json(char *out, size_t size) {
  char address[WIFI_ADDRESS_TEXT];
  read_address(address, sizeof address);
  snprintf(out, size, "{\"state\":\"%s\",\"driver_rc\":%d,\"address\":\"%s\"}",
    state_names[wifi_state], driver_rc, address);
}

static enum wifi_state state_after(enum wifi_boot_step step) {
  switch (step) {
    case WIFI_BOOT_LOAD: return WIFI_LOADING;
    case WIFI_BOOT_ALREADY_LOADED: return WIFI_LOADED;
    case WIFI_BOOT_STARTED_EARLIER_THIS_BOOT: return WIFI_NO_INTERFACE;
    case WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD: return WIFI_SKIPPED_AFTER_FAILURE;
    case WIFI_BOOT_OFF: break;
  }
  return WIFI_OFF;
}

static void read_address(char *out, size_t size) {
  out[0] = '\0';
  FILE *file = fopen(WIFI_ADDRESS_FILE, "r");
  if (!file) return;
  if (!fgets(out, (int)size, file)) out[0] = '\0';
  fclose(file);
  out[strcspn(out, "/\r\n\"\\")] = '\0';
}

int yos_systemcall_runSystemCMD(const char *command, int *result) {
  static int (*run)(const char *, int *);
  if (!run) *(void **)&run = dlsym(RTLD_NEXT, "yos_systemcall_runSystemCMD");
  if (!run) return -1;
  char changed[WIFI_MEMORY_COMMAND];
  if (!command || !wifi_memory_command(command, changed, sizeof changed)) return run(command, result);
  printf("FREETVBOXD WIFI MEMORY MOVED COMMAND=%s\n", changed);
  return run(changed, result);
}

static void start_thread(void *(*work)(void *)) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, work, NULL)) return;
  pthread_detach(thread);
}

static void *load_driver(void *argument) {
  (void)argument;
  load();
  return NULL;
}

static void *load_when_alone(void *argument) {
  (void)argument;
  sleep(RETRY_AFTER_SECONDS);
  while (network_rescue_has_address() || !box_hooks.hold_tunes_while_unused()) {
    sleep(RETRY_CHECK_SECONDS);
  }
  const enum wifi_boot_step step = wifi_boot_retry(&box_paths);
  printf("FREETVBOXD WIFI NO_NETWORK RETRY=%s\n", wifi_boot_step_name(step));
  if (step == WIFI_BOOT_LOAD) load();
  else box_hooks.let_tunes_go();
  return NULL;
}

static void load(void) {
  wifi_state = WIFI_LOADING;
  printf("FREETVBOXD WIFI LOADING\n");
  driver_rc = yos_net_initWIFIDriver();
  box_hooks.let_tunes_go();
  const int has_interface = access(box_paths.interface, F_OK) == 0;
  wifi_state = has_interface ? WIFI_LOADED : WIFI_NO_INTERFACE;
  printf("FREETVBOXD WIFI LOADED RC=%d INTERFACE=%d\n", driver_rc, has_interface);
  wifi_boot_finish(&box_paths);
}
