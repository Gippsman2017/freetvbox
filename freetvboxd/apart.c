#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/wait.h>
#include <unistd.h>
#include "apart.h"

static void run_apart(void *(*work)(void *), int number);
static void *wait_for(void *argument);
static void *close_file(void *argument);

void wait_apart(pid_t child) {
  if (child > 0) run_apart(wait_for, (int)child);
}

void close_apart(int file) {
  if (file >= 0) run_apart(close_file, file);
}

static void run_apart(void *(*work)(void *), int number) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, work, (void *)(intptr_t)number)) work((void *)(intptr_t)number);
  else pthread_detach(thread);
}

static void *wait_for(void *argument) {
  while (waitpid((pid_t)(intptr_t)argument, NULL, 0) < 0 && errno == EINTR) {
  }
  return NULL;
}

static void *close_file(void *argument) {
  close((int)(intptr_t)argument);
  return NULL;
}
