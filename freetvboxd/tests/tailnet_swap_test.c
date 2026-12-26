#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "child_limits.h"
#include "settings.h"
#include "tailnet.h"

#define PROGRAM_FILE "kit/freetvbox-tailnet"
#define WAIT_POLLS 600
#define WAIT_POLL_US 50000
#define SCRIPT "#!/bin/sh\necho %s >> runs\ntrap 'echo %s-ended >> runs; exit 0' TERM\n" \
  "echo '{\"state\":\"running\",\"name\":\"%s\"}' > \"$2\"\nwhile :; do sleep 0.1; done\n"

const struct kit_spec tailnet_kit_spec;

static int failures;
static volatile int away = 1;
static volatile enum kit_state kit_now = KIT_MISSING;
static volatile int kit_requests;

static void test_old_kit_runs_until_the_new_one_is_here(void);
static void place_program(const char *name);
static int runs_become(const char *wanted);
static int shows(const char *name);
static void expect(int condition, const char *what);

int main(void) {
  char folder[] = "/tmp/tailnet-swap-XXXXXX";
  if (!mkdtemp(folder) || chdir(folder) || mkdir("kit", 0755)) return 2;
  test_old_kit_runs_until_the_new_one_is_here();
  char command[64];
  snprintf(command, sizeof command, "rm -rf %s", folder);
  if (chdir("/") || system(command)) failures++;
  if (failures) return 1;
  printf("tailnet_swap_test: ok\n");
  return 0;
}

static void test_old_kit_runs_until_the_new_one_is_here(void) {
  place_program("old");
  tailnet_start();
  expect(runs_become("old\n") && shows("old"), "the old program starts, and Away from home is on");
  const int asked = kit_requests;
  for (int i = 0; i < WAIT_POLLS && kit_requests < asked + 2; i++) usleep(WAIT_POLL_US);
  expect(kit_requests >= asked + 2, "the new kit is asked for while the old program runs");
  kit_now = KIT_FAILED;
  sleep(2);
  expect(runs_become("old\n") && shows("old"), "a download that fails stops nothing");
  place_program("new");
  kit_now = KIT_READY;
  expect(runs_become("old\nold-ended\nnew\n") && shows("new"), "the new program takes over");
  tailnet_set_enabled(0);
  expect(runs_become("old\nold-ended\nnew\nnew-ended\n"), "Off ends it");
}

static void place_program(const char *name) {
  unlink(PROGRAM_FILE);
  FILE *file = fopen(PROGRAM_FILE, "w");
  if (!file) exit(2);
  fprintf(file, SCRIPT, name, name, name);
  fclose(file);
  chmod(PROGRAM_FILE, 0755);
}

static int runs_become(const char *wanted) {
  char text[256] = "";
  for (int i = 0; i < WAIT_POLLS && strcmp(text, wanted); i++) {
    usleep(WAIT_POLL_US);
    FILE *file = fopen("runs", "r");
    if (!file) continue;
    text[fread(text, 1, sizeof text - 1, file)] = 0;
    fclose(file);
  }
  return !strcmp(text, wanted);
}

static int shows(const char *name) {
  struct tailnet_view view = {0};
  for (int i = 0; i < WAIT_POLLS; i++) {
    tailnet_read_view(&view);
    if (view.state == TAILNET_ON && !strcmp(view.name, name)) return 1;
    usleep(WAIT_POLL_US);
  }
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "tailnet_swap_test: %s\n", what);
  failures++;
}

void kit_start(struct kit_download *download) { (void)download; }
void kit_request(struct kit_download *download) { (void)download; kit_requests++; }
void kit_request_now(struct kit_download *download) { (void)download; }
int kit_usable(const struct kit_download *download) { (void)download; return 1; }
int kit_percent(struct kit_download *download) { (void)download; return 0; }
enum kit_state kit_state(struct kit_download *download) { (void)download; return kit_now; }
int settings_away_from_home(void) { return away; }
void settings_set_away_from_home(int enabled) { away = enabled; }
void child_limits_ordinary(void) {}
