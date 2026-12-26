#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "child_limits.h"
#include "settings.h"
#include "tailnet.h"

#ifndef KIT_DIRECTORY
#define KIT_DIRECTORY "/tmp/sda1/freetvbox/tailnet-kit"
#endif
#define PROGRAM_NAME "freetvbox-tailnet"
#define PROGRAM KIT_DIRECTORY "/" PROGRAM_NAME
#ifndef FOLDER
#define FOLDER "/tmp/sda1/freetvbox/tailnet"
#endif
#define STATE_FOLDER FOLDER "/state"
#define STATUS_FILE FOLDER "/status.json"
#define PID_FILE FOLDER "/" PROGRAM_NAME ".pid"
#define LOG_FILE FOLDER "/" PROGRAM_NAME ".log"
#define DEVICE_NAME_TEXT 64
#define STATUS_BYTES_LIMIT 2048
#ifndef POLL_SECONDS
#define POLL_SECONDS 2
#endif
#define RESTART_LIMIT_SECONDS 300
#define STEADY_SECONDS 60
#define STOP_WAIT_SECONDS 20
#define LOW_PRIORITY 10

static struct kit_download kit = KIT_DOWNLOAD(&tailnet_kit_spec, KIT_DIRECTORY,
  "/var/cache/freetvbox-tailnet-kit", "TAILNET KIT");
static volatile pid_t program_pid;
static volatile int signing_out;

static void *supervise(void *argument);
static int run_program(int old_kit);
static int wait_for_program(pid_t child, int old_kit);
static int ended(pid_t child, int *status);
static pid_t start_program(void);
static void stop_leftover_program(void);
static int is_our_program(pid_t pid);
static void forget_sign_in(void);
static char *read_status_file(void);
static void write_pid_file(pid_t pid);

void tailnet_start(void) {
  mkdir(FOLDER, 0700);
  kit_start(&kit);
  stop_leftover_program();
  unlink(STATUS_FILE);
  pthread_t thread;
  if (pthread_create(&thread, NULL, supervise, NULL) == 0) pthread_detach(thread);
}

void tailnet_set_enabled(int enabled) {
  settings_set_away_from_home(enabled);
  printf("FREETVBOXD TAILNET %s\n", enabled ? "ON" : "OFF");
  if (enabled) {
    kit_request_now(&kit);
    return;
  }
  const pid_t pid = program_pid;
  if (pid > 0) kill(pid, SIGTERM);
}

void tailnet_sign_out(void) {
  printf("FREETVBOXD TAILNET SIGN_OUT\n");
  settings_set_away_from_home(0);
  const pid_t pid = program_pid;
  if (pid > 0) {
    signing_out = 1;
    kill(pid, SIGUSR1);
    return;
  }
  forget_sign_in();
}

void tailnet_wait_signed_out(int longest_seconds) {
  for (int waited = 0; signing_out && waited < longest_seconds; waited++) sleep(1);
  if (signing_out) printf("FREETVBOXD TAILNET SIGN_OUT not finished\n");
}

void tailnet_read_view(struct tailnet_view *view) {
  const int running = program_pid > 0;
  char *status = running ? read_status_file() : NULL;
  const struct tailnet_facts facts = {
    settings_away_from_home(), kit_state(&kit), kit_percent(&kit), running, status,
  };
  tailnet_view_from(&facts, view);
  free(status);
}

void tailnet_home_address(char *out, size_t size) {
  struct tailnet_view view;
  tailnet_read_view(&view);
  snprintf(out, size, "%s", view.home_address);
}

void tailnet_status_json(char *out, size_t size) {
  struct tailnet_view view;
  tailnet_read_view(&view);
  tailnet_view_json(&view, out, size);
}

static void *supervise(void *argument) {
  (void)argument;
  int delay = POLL_SECONDS;
  for (;;) {
    if (!settings_away_from_home()) {
      sleep(POLL_SECONDS);
      continue;
    }
    const int old_kit = kit_state(&kit) != KIT_READY;
    if (old_kit) kit_request(&kit);
    if (old_kit && !kit_usable(&kit)) {
      sleep(POLL_SECONDS);
      continue;
    }
    const time_t started = time(NULL);
    const int status = run_program(old_kit);
    printf("FREETVBOXD TAILNET EXIT STATUS=%d\n", status);
    if (signing_out) {
      signing_out = 0;
      forget_sign_in();
    }
    const int steady = time(NULL) - started >= STEADY_SECONDS;
    delay = steady ? POLL_SECONDS
      : delay * 2 > RESTART_LIMIT_SECONDS ? RESTART_LIMIT_SECONDS : delay * 2;
    const int new_kit = old_kit && kit_state(&kit) == KIT_READY;
    if (!settings_away_from_home() || new_kit) delay = POLL_SECONDS;
    sleep((unsigned)delay);
  }
  return NULL;
}

static int run_program(int old_kit) {
  const pid_t child = start_program();
  if (child < 0) return -1;
  program_pid = child;
  write_pid_file(child);
  printf("FREETVBOXD TAILNET START PID=%d\n", child);
  const int status = wait_for_program(child, old_kit);
  program_pid = 0;
  unlink(PID_FILE);
  unlink(STATUS_FILE);
  return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
}

static int wait_for_program(pid_t child, int old_kit) {
  int status = 0;
  while (old_kit && kit_state(&kit) != KIT_READY) {
    if (ended(child, &status)) return status;
    kit_request(&kit);
    sleep(POLL_SECONDS);
  }
  if (old_kit) {
    printf("FREETVBOXD TAILNET NEW KIT\n");
    kill(child, SIGTERM);
    for (int i = 0; i < STOP_WAIT_SECONDS; i++) {
      if (ended(child, &status)) return status;
      sleep(1);
    }
    kill(child, SIGKILL);
  }
  while (waitpid(child, &status, 0) < 0 && errno == EINTR) continue;
  return status;
}

static int ended(pid_t child, int *status) {
  const pid_t found = waitpid(child, status, WNOHANG);
  return found == child || (found < 0 && errno != EINTR);
}

static pid_t start_program(void) {
  mkdir(FOLDER, 0700);
  mkdir(STATE_FOLDER, 0700);
  const pid_t child = fork();
  if (child != 0) return child;
  setsid();
  setpriority(PRIO_PROCESS, 0, LOW_PRIORITY);
  child_limits_ordinary();
  const int input = open("/dev/null", O_RDONLY);
  const int log = open(LOG_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (input >= 0) dup2(input, 0);
  if (log >= 0) {
    dup2(log, 1);
    dup2(log, 2);
  }
  for (int fd = 3; fd < 1024; fd++) close(fd);
  char hostname[DEVICE_NAME_TEXT] = "";
  gethostname(hostname, sizeof hostname - 1);
  char name[DEVICE_NAME_TEXT];
  tailnet_device_name(hostname, name, sizeof name);
  execl(PROGRAM, PROGRAM_NAME, STATE_FOLDER, STATUS_FILE, name, (char *)NULL);
  _exit(127);
}

static void stop_leftover_program(void) {
  FILE *file = fopen(PID_FILE, "r");
  if (!file) return;
  int pid = 0;
  const int read = fscanf(file, "%d", &pid);
  fclose(file);
  unlink(PID_FILE);
  if (read != 1 || pid <= 1 || !is_our_program(pid)) return;
  printf("FREETVBOXD TAILNET STOP_LEFTOVER PID=%d\n", pid);
  kill(pid, SIGTERM);
  for (int i = 0; i < STOP_WAIT_SECONDS && is_our_program(pid); i++) sleep(1);
  if (is_our_program(pid)) kill(pid, SIGKILL);
}

static int is_our_program(pid_t pid) {
  char path[64];
  snprintf(path, sizeof path, "/proc/%d/cmdline", (int)pid);
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  char command[sizeof PROGRAM_NAME];
  const size_t used = fread(command, 1, sizeof command - 1, file);
  fclose(file);
  command[used] = 0;
  return !strcmp(command, PROGRAM_NAME);
}

static void forget_sign_in(void) {
  const pid_t child = fork();
  if (child < 0) return;
  if (child == 0) {
    execl("/bin/rm", "rm", "-rf", STATE_FOLDER, (char *)NULL);
    _exit(127);
  }
  int status;
  while (waitpid(child, &status, 0) < 0 && errno == EINTR) continue;
  printf("FREETVBOXD TAILNET SIGNED_OUT\n");
}

static char *read_status_file(void) {
  FILE *file = fopen(STATUS_FILE, "r");
  if (!file) return NULL;
  char *text = malloc(STATUS_BYTES_LIMIT + 1);
  const size_t used = text ? fread(text, 1, STATUS_BYTES_LIMIT, file) : 0;
  fclose(file);
  if (text) text[used] = 0;
  return text;
}

static void write_pid_file(pid_t pid) {
  FILE *file = fopen(PID_FILE, "w");
  if (!file) return;
  fprintf(file, "%d\n", (int)pid);
  fclose(file);
}
