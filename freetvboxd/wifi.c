#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "wifi.h"
#include "wifi_boot.h"

int yos_net_initWIFIDriver(void);

#define WIFI_ADDRESS_FILE "/tmp/freetvbox-dhcp/wlan0/address"
#define WIFI_ADDRESS_TEXT 48

enum wifi_state { WIFI_OFF, WIFI_SKIPPED_AFTER_FAILURE, WIFI_LOADING, WIFI_LOADED, WIFI_NO_INTERFACE };

static const struct wifi_boot_paths box_paths = {
  .enabled = "/tmp/sda1/freetvbox/wifi.enabled",
  .attempt = "/tmp/sda1/freetvbox/wifi.attempt",
  .interface = "/sys/class/net/wlan0",
  .started_this_boot = "/tmp/freetvbox-wifi-started",
};

static const char *const state_names[] = {"off", "skipped-after-failure", "loading", "loaded",
  "no-interface"};
static volatile int wifi_state = WIFI_OFF;
static volatile int driver_rc;

static enum wifi_state state_after(enum wifi_boot_step step);
static void read_address(char *out, size_t size);
static void *load_driver(void *argument);

void wifi_start(void) {
  const enum wifi_boot_step step = wifi_boot_begin(&box_paths);
  wifi_state = state_after(step);
  printf("FREETVBOXD WIFI BOOT_STEP=%s\n", wifi_boot_step_name(step));
  if (step != WIFI_BOOT_LOAD) return;
  pthread_t thread;
  if (pthread_create(&thread, NULL, load_driver, NULL)) return;
  pthread_detach(thread);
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

static void *load_driver(void *argument) {
  (void)argument;
  printf("FREETVBOXD WIFI LOADING\n");
  driver_rc = yos_net_initWIFIDriver();
  const int has_interface = access(box_paths.interface, F_OK) == 0;
  wifi_state = has_interface ? WIFI_LOADED : WIFI_NO_INTERFACE;
  printf("FREETVBOXD WIFI LOADED RC=%d INTERFACE=%d\n", driver_rc, has_interface);
  wifi_boot_finish(&box_paths);
  return NULL;
}
