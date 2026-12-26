#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "disk_flush.h"
#include "monotonic.h"

#define RESTART_LIMIT_MS 3000
#define STEP_NS 20000000L

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned finished;

static int open_folder_of(const char *path);
static void *flush_all(void *argument);
static unsigned finished_count(void);

int disk_flush(const char *written_path) {
  const int folder = open_folder_of(written_path);
  if (folder < 0) return -1;
  const int failed = disk_flush_open(folder);
  close(folder);
  return failed;
}

int disk_flush_open(int file) {
#ifdef __linux__
  return syscall(SYS_syncfs, file) ? -1 : 0;
#else
  return fsync(file) ? -1 : 0;
#endif
}

int disk_flush_all_before_restart(void) {
  const unsigned before = finished_count();
  pthread_t thread;
  if (pthread_create(&thread, NULL, flush_all, NULL)) return -1;
  pthread_detach(thread);
  const int64_t deadline = monotonic_ms() + RESTART_LIMIT_MS;
  while (finished_count() == before && monotonic_ms() < deadline) {
    nanosleep(&(struct timespec){0, STEP_NS}, NULL);
  }
  const int in_time = finished_count() != before;
  if (!in_time) printf("FREETVBOXD DISK FLUSH a disk did not answer in %d ms\n", RESTART_LIMIT_MS);
  return in_time ? 0 : -1;
}

static int open_folder_of(const char *path) {
  char folder[PATH_MAX];
  if (snprintf(folder, sizeof folder, "%s", path) >= (int)sizeof folder) return -1;
  for (;;) {
    char *slash = strrchr(folder, '/');
    if (!slash) return open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    slash[slash == folder] = 0;
    const int opened = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (opened >= 0 || errno != ENOENT || !folder[1]) return opened;
  }
}

static void *flush_all(void *argument) {
  (void)argument;
  sync();
  pthread_mutex_lock(&lock);
  finished++;
  pthread_mutex_unlock(&lock);
  return NULL;
}

static unsigned finished_count(void) {
  pthread_mutex_lock(&lock);
  const unsigned count = finished;
  pthread_mutex_unlock(&lock);
  return count;
}
