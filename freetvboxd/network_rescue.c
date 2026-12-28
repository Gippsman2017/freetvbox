#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "durable_file.h"
#include "monotonic.h"
#include "network_rescue.h"

#define CHECK_SECONDS 10
#define CONNECTION_LINE 256
#define CONNECTION_ADDRESS 40
#define FALLBACK_NETWORK "FEA9"
#define CONNECTED 1
#define HAD_ADDRESS 1
#define HAD_NO_ADDRESS 0
#define NO_START_SAVED -1

static const struct network_rescue_paths box_paths = {
  .ethernet_address = "/tmp/freetvbox-dhcp/eth0/address",
  .wifi_address = "/tmp/freetvbox-dhcp/wlan0/address",
  .last_start = "/tmp/sda1/freetvbox/network.last-start",
  .last_restart = "/tmp/sda1/freetvbox/network.last-restart",
  .install_pending = "/root/freetvbox/pending",
  .connections = {"/proc/net/tcp", "/proc/net/tcp6"},
};

static struct network_rescue_hooks box_hooks;

static void *watch(void *argument);
static int has_address(const struct network_rescue_paths *paths);
static int computer_at_work(const struct network_rescue_paths *paths);
static int uses_fallback_address(const char *connections);
static int is_fallback_connection(const char *line);
static int restarted_lately(const struct network_rescue_paths *paths, int64_t now);
static int64_t read_number(const char *path, int64_t otherwise);
static int save_number(const char *path, int64_t value);

int network_rescue_has_address(void) {
  return has_address(&box_paths);
}

void network_rescue_start(const struct network_rescue_hooks *hooks) {
  box_hooks = *hooks;
  pthread_t thread;
  if (pthread_create(&thread, NULL, watch, NULL) == 0) pthread_detach(thread);
}

enum network_rescue_step network_rescue_check(const struct network_rescue_paths *paths,
  const struct network_rescue_hooks *hooks, int64_t running_seconds, int64_t now) {
  const int64_t last_start = read_number(paths->last_start, NO_START_SAVED);
  if (has_address(paths)) {
    if (last_start != HAD_ADDRESS) save_number(paths->last_start, HAD_ADDRESS);
    return NETWORK_RESCUE_DONE;
  }
  if (last_start == HAD_NO_ADDRESS) return NETWORK_RESCUE_WAIT;
  if (running_seconds < NETWORK_RESCUE_AFTER_SECONDS) return NETWORK_RESCUE_WAIT;
  if (restarted_lately(paths, now)) return NETWORK_RESCUE_WAIT;
  if (computer_at_work(paths)) return NETWORK_RESCUE_WAIT;
  if (!hooks->standing_by() || !hooks->quiet()) return NETWORK_RESCUE_WAIT;
  if (save_number(paths->last_restart, now)) return NETWORK_RESCUE_WAIT;
  if (save_number(paths->last_start, HAD_NO_ADDRESS)) return NETWORK_RESCUE_WAIT;
  return NETWORK_RESCUE_RESTART;
}

static void *watch(void *argument) {
  (void)argument;
  const int64_t started_ms = monotonic_ms();
  for (;;) {
    const int64_t running_seconds = (monotonic_ms() - started_ms) / 1000;
    const enum network_rescue_step step = network_rescue_check(&box_paths, &box_hooks,
      running_seconds, time(NULL));
    if (step == NETWORK_RESCUE_DONE) return NULL;
    if (step == NETWORK_RESCUE_RESTART) {
      printf("FREETVBOXD NETWORK RESCUE RESTART AFTER_S=%lld RC=%d\n", (long long)running_seconds,
        box_hooks.restart());
      return NULL;
    }
    sleep(CHECK_SECONDS);
  }
}

static int has_address(const struct network_rescue_paths *paths) {
  return !access(paths->ethernet_address, F_OK) || !access(paths->wifi_address, F_OK);
}

static int computer_at_work(const struct network_rescue_paths *paths) {
  if (!access(paths->install_pending, F_OK)) return 1;
  for (int i = 0; i < NETWORK_RESCUE_CONNECTION_LISTS; i++) {
    if (uses_fallback_address(paths->connections[i])) return 1;
  }
  return 0;
}

static int uses_fallback_address(const char *connections) {
  FILE *file = fopen(connections, "r");
  if (!file) return 0;
  char line[CONNECTION_LINE];
  int found = 0;
  while (!found && fgets(line, sizeof line, file)) found = is_fallback_connection(line);
  fclose(file);
  return found;
}

static int is_fallback_connection(const char *line) {
  char own[CONNECTION_ADDRESS];
  unsigned state = 0;
  if (sscanf(line, " %*d: %39[0-9A-F]:%*x %*[0-9A-F]:%*x %x", own, &state) != 2) return 0;
  const size_t network = strlen(FALLBACK_NETWORK);
  const size_t length = strlen(own);
  return state == CONNECTED && length > network &&
    !strcmp(own + length - network, FALLBACK_NETWORK);
}

static int restarted_lately(const struct network_rescue_paths *paths, int64_t now) {
  const int64_t last_restart = read_number(paths->last_restart, 0);
  return last_restart && now - last_restart < NETWORK_RESCUE_BETWEEN_SECONDS;
}

static int64_t read_number(const char *path, int64_t otherwise) {
  FILE *file = fopen(path, "r");
  if (!file) return otherwise;
  long long value = otherwise;
  if (fscanf(file, "%lld", &value) != 1) value = otherwise;
  fclose(file);
  return value;
}

static int save_number(const char *path, int64_t value) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return -1;
  fprintf(file, "%lld\n", (long long)value);
  return durable_file_commit(file, temporary, path);
}
