#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#include "child_output.h"
#include "monotonic.h"
#include "pace.h"
#include "speed_test.h"
#include "speed_test_rules.h"
#include "updates.h"

#define ALPINE_ROOT "/tmp/sda1/freetvbox/alpine"
#define CHROOT_PROGRAM "/sbin/chroot"
#define SOURCE_FILE "/tmp/sda1/freetvbox/speed-test.source"
#define DEFAULT_SOURCE \
  "https://github.com/furey/freetvbox/releases/latest/download/Freetvbox-Installer-Windows.exe"
#define CONNECT_SECONDS "5"
#define LOWEST_PRIORITY 19
#define TEST_GAP_MS 60000
#define CHILD_LIMIT_MS ((SPEED_TEST_SECONDS + 5) * 1000)
#define SOURCE_TEXT 512
#define MEASURED_TEXT 128
#define QUOTED(value) #value
#define TEXT_OF(value) QUOTED(value)

static pthread_mutex_t speed_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ui_speed latest;
static int64_t started_ms;
static struct pace test_pace;

static void *test_thread(void *argument);
static void measure(char *measured, size_t size);
static void read_source(char *out, size_t size);
static void run_download(int output, char *source);
static void finish(enum ui_speed_state state, double megabits_per_second);

int speed_test_start(void) {
  pthread_mutex_lock(&speed_lock);
  const int busy = latest.state == UI_SPEED_TESTING;
  const int starts = !busy && pace_allows(&test_pace, monotonic_ms(), TEST_GAP_MS);
  if (starts) {
    latest = (struct ui_speed){.state = UI_SPEED_TESTING};
    started_ms = monotonic_ms();
  }
  pthread_mutex_unlock(&speed_lock);
  if (!starts) return busy;
  pthread_t thread;
  if (pthread_create(&thread, NULL, test_thread, NULL)) finish(UI_SPEED_UNAVAILABLE, 0);
  else pthread_detach(thread);
  return 1;
}

void speed_test_copy(struct ui_speed *speed) {
  pthread_mutex_lock(&speed_lock);
  *speed = latest;
  if (speed->state == UI_SPEED_TESTING) {
    speed->seconds_left = speed_test_seconds_left(started_ms, monotonic_ms());
  }
  pthread_mutex_unlock(&speed_lock);
}

void speed_test_describe_json(char *out, size_t size) {
  struct ui_speed speed;
  speed_test_copy(&speed);
  speed_test_json(&speed, out, size);
}

static void *test_thread(void *argument) {
  (void)argument;
  char measured[MEASURED_TEXT];
  updates_share_name_servers();
  measure(measured, sizeof measured);
  double megabits = 0;
  const enum ui_speed_state state = speed_test_read(measured, &megabits);
  finish(state, megabits);
  measured[strcspn(measured, "\n")] = 0;
  printf("FREETVBOXD SPEED_TEST STATE=%d MBPS=%.1f CURL=%s\n", state, megabits, measured);
  return NULL;
}

static void measure(char *measured, size_t size) {
  measured[0] = 0;
  char source[SOURCE_TEXT];
  read_source(source, sizeof source);
  int pipes[2];
  if (pipe2(pipes, O_CLOEXEC)) return;
  const pid_t child = fork();
  if (child == 0) run_download(pipes[1], source);
  close(pipes[1]);
  if (child > 0) {
    const int stuck = child_output_read(child, pipes[0], CHILD_LIMIT_MS, measured, size);
    if (stuck) printf("FREETVBOXD SPEED_TEST STOPPED_A_STUCK_DOWNLOAD\n");
  }
  close(pipes[0]);
}

static void read_source(char *out, size_t size) {
  snprintf(out, size, "%s", DEFAULT_SOURCE);
  FILE *file = fopen(SOURCE_FILE, "r");
  if (!file) return;
  char line[SOURCE_TEXT] = "";
  if (fgets(line, sizeof line, file)) line[strcspn(line, "\r\n")] = 0;
  fclose(file);
  if (!strncmp(line, "http://", 7) || !strncmp(line, "https://", 8)) {
    snprintf(out, size, "%s", line);
  }
}

static void run_download(int output, char *source) {
  setpriority(PRIO_PROCESS, 0, LOWEST_PRIORITY);
  const int nothing = open("/dev/null", O_RDWR);
  dup2(nothing, 0);
  dup2(output, 1);
  dup2(nothing, 2);
  char *const argv[] = {
    (char[]){CHROOT_PROGRAM}, (char[]){ALPINE_ROOT}, (char[]){"/usr/bin/curl"}, (char[]){"-sSL"},
    (char[]){"--proto"}, (char[]){"=https,http"}, (char[]){"--connect-timeout"},
    (char[]){CONNECT_SECONDS}, (char[]){"--max-time"}, (char[]){TEXT_OF(SPEED_TEST_SECONDS)},
    (char[]){"-o"}, (char[]){"/dev/null"}, (char[]){"-w"}, (char[]){SPEED_TEST_MEASURE_FORMAT},
    source, NULL,
  };
  char *const environment[] = {(char[]){"PATH=/sbin:/usr/sbin:/bin:/usr/bin"},
    (char[]){"HOME=/root"}, NULL};
  signal(SIGPIPE, SIG_DFL);
  execve(argv[0], argv, environment);
  _exit(127);
}

static void finish(enum ui_speed_state state, double megabits_per_second) {
  pthread_mutex_lock(&speed_lock);
  latest = (struct ui_speed){.state = state, .megabits_per_second = megabits_per_second,
    .tested_at = updates_clock_synced() ? (int64_t)time(NULL) : 0};
  pthread_mutex_unlock(&speed_lock);
}
