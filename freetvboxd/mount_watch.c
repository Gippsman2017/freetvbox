#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <sys/statfs.h>
#include <unistd.h>
#include "monotonic.h"
#include "mount_watch.h"

#define PATH_TEXT 128
#define ASK_US 2000000

struct mount_watch {
  char folder[PATH_TEXT];
  int64_t answered_ms;
  int ended;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void *ask(void *argument);
static int note_answer(struct mount_watch *watch);

struct mount_watch *mount_watch_start(const char *folder) {
  struct mount_watch *watch = calloc(1, sizeof *watch);
  pthread_t thread;
  if (!watch) return NULL;
  snprintf(watch->folder, sizeof watch->folder, "%s", folder);
  watch->answered_ms = monotonic_ms();
  if (pthread_create(&thread, NULL, ask, watch)) {
    free(watch);
    return NULL;
  }
  pthread_detach(thread);
  return watch;
}

int64_t mount_watch_silent_ms(struct mount_watch *watch) {
  if (!watch) return 0;
  pthread_mutex_lock(&lock);
  const int64_t silent = monotonic_ms() - watch->answered_ms;
  pthread_mutex_unlock(&lock);
  return silent;
}

void mount_watch_end(struct mount_watch *watch) {
  if (!watch) return;
  pthread_mutex_lock(&lock);
  watch->ended = 1;
  pthread_mutex_unlock(&lock);
}

void mount_watch_unmount(const char *folder) {
#ifdef __linux__
  umount2(folder, MNT_FORCE);
  umount2(folder, MNT_DETACH);
#else
  (void)folder;
#endif
}

static void *ask(void *argument) {
  struct mount_watch *watch = argument;
  for (;;) {
    struct statfs disk;
    statfs(watch->folder, &disk);
    if (note_answer(watch)) break;
    usleep(ASK_US);
  }
  free(watch);
  return NULL;
}

static int note_answer(struct mount_watch *watch) {
  pthread_mutex_lock(&lock);
  watch->answered_ms = monotonic_ms();
  const int ended = watch->ended;
  pthread_mutex_unlock(&lock);
  return ended;
}
