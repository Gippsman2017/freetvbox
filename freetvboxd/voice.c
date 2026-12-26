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
#include "bt_service.h"
#include "settings.h"
#include "voice.h"
#include "voice_kit.h"

#define EVENT_LIMIT 16
#define VOICE_LOG "/tmp/sda1/freetvbox/freetvbox-voice.log"
#define WAIT_SECONDS 2
#define RESTART_LIMIT_SECONDS 300
#define STEADY_SECONDS 60
#define LOWEST_PRIORITY 19

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct voice_event events[EVENT_LIMIT];
static unsigned head;
static unsigned tail;
static volatile int running;
static volatile int restarts;
static volatile pid_t decoder_pid;

static void *supervise(void *argument);
static int run_decoder(void);
static void push(const struct voice_event *event);

void voice_start(void) {
  voice_kit_start();
  pthread_t thread;
  if (pthread_create(&thread, NULL, supervise, NULL) == 0) pthread_detach(thread);
}

int voice_note_message(const char *message) {
  if (strncmp(message, "voice ", 6)) return 0;
  const char *rest = message + 6;
  struct voice_event event = {.kind = VOICE_EVENT_FAILED};
  if (!strcmp(rest, "listening")) event.kind = VOICE_EVENT_LISTENING;
  else if (!strncmp(rest, "level ", 6)) {
    event.kind = VOICE_EVENT_LEVEL;
    event.level = atoi(rest + 6);
  } else if (!strcmp(rest, "working")) event.kind = VOICE_EVENT_WORKING;
  else if (!strncmp(rest, "text", 4)) {
    event.kind = VOICE_EVENT_TEXT;
    snprintf(event.text, sizeof event.text, "%s", rest[4] == ' ' ? rest + 5 : "");
  } else if (!strcmp(rest, "nospeech")) event.kind = VOICE_EVENT_NO_SPEECH;
  else if (!strcmp(rest, "unavailable")) event.kind = VOICE_EVENT_UNAVAILABLE;
  if (event.kind == VOICE_EVENT_LISTENING && settings_voice_search()) voice_kit_request();
  push(&event);
  return 1;
}

int voice_take_event(struct voice_event *event) {
  pthread_mutex_lock(&lock);
  const int available = head != tail;
  if (available) {
    *event = events[tail % EVENT_LIMIT];
    tail++;
  }
  pthread_mutex_unlock(&lock);
  return available;
}

void voice_stop_when_off(void) {
  const pid_t pid = decoder_pid;
  if (pid > 0 && !settings_voice_search()) kill(pid, SIGTERM);
}

void voice_status_json(char *out, size_t size) {
  snprintf(out, size, "{\"kit\":\"%s\",\"running\":%s,\"restarts\":%d}",
    kit_state_name(voice_kit_state()), running ? "true" : "false", restarts);
}

static void *supervise(void *argument) {
  (void)argument;
  int delay = WAIT_SECONDS;
  for (;;) {
    if (voice_kit_state() != KIT_READY || !settings_voice_search()) {
      sleep(WAIT_SECONDS);
      continue;
    }
    const time_t started = time(NULL);
    const int status = run_decoder();
    const int steady = time(NULL) - started >= STEADY_SECONDS;
    restarts++;
    printf("FREETVBOXD VOICE DECODER EXIT STATUS=%d RESTARTS=%d\n", status, restarts);
    delay = steady ? WAIT_SECONDS : delay * 2 > RESTART_LIMIT_SECONDS ? RESTART_LIMIT_SECONDS
      : delay * 2;
    sleep((unsigned)delay);
  }
  return NULL;
}

static int run_decoder(void) {
  const pid_t child = fork();
  if (child < 0) return -1;
  if (child == 0) {
    setsid();
    mkdir(BT_RUN_DIRECTORY, 0755);
    setpriority(PRIO_PROCESS, 0, LOWEST_PRIORITY);
    child_limits_ordinary();
    const int input = open("/dev/null", O_RDONLY);
    const int log = open(VOICE_LOG, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (input >= 0) dup2(input, 0);
    if (log >= 0) {
      dup2(log, 1);
      dup2(log, 2);
    }
    for (int fd = 3; fd < 1024; fd++) close(fd);
    execl(VOICE_KIT_DIRECTORY "/" VOICE_KIT_LOADER, VOICE_KIT_LOADER, "--library-path",
      VOICE_KIT_DIRECTORY, VOICE_KIT_DIRECTORY "/" VOICE_KIT_PROGRAM, VOICE_KIT_DIRECTORY,
      BT_RUN_DIRECTORY "/" VOICE_SOCKET_NAME, (char *)NULL);
    _exit(127);
  }
  running = 1;
  decoder_pid = child;
  printf("FREETVBOXD VOICE DECODER START PID=%d\n", child);
  int status = 0;
  while (waitpid(child, &status, 0) < 0) {
    if (errno != EINTR) break;
  }
  running = 0;
  decoder_pid = 0;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
}

static void push(const struct voice_event *event) {
  pthread_mutex_lock(&lock);
  if (head - tail == EVENT_LIMIT) tail++;
  events[head % EVENT_LIMIT] = *event;
  head++;
  pthread_mutex_unlock(&lock);
}
