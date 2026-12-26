#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "disk_flush.h"
#include "sha256.h"
#include "welcome_video.h"
#include "welcome_video_rules.h"

#define ALPINE_ROOT "/tmp/sda1/freetvbox/alpine"
#define VIDEO_DIRECTORY ALPINE_ROOT WELCOME_VIDEO_CHROOT_DIRECTORY
#define VIDEO_PATH ALPINE_ROOT WELCOME_VIDEO_CHROOT_PATH
#define TAG_PATH VIDEO_DIRECTORY "/video.tag"
#define TAG_TEXT 160

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static enum welcome_video_state state = WELCOME_VIDEO_CHECKING;
static int flag_pending;

static void *check_thread(void *argument);
static int installed(void);
static void set_state(enum welcome_video_state next);

void welcome_video_start(void) {
  pthread_mutex_lock(&lock);
  flag_pending = access(WELCOME_VIDEO_FLAG, F_OK) == 0;
  state = WELCOME_VIDEO_CHECKING;
  pthread_mutex_unlock(&lock);
  printf("FREETVBOXD WELCOME VIDEO FLAG=%d\n", flag_pending);
  pthread_t thread;
  if (pthread_create(&thread, NULL, check_thread, NULL)) {
    set_state(WELCOME_VIDEO_MISSING);
    return;
  }
  pthread_detach(thread);
}

enum welcome_video_state welcome_video_state(void) {
  pthread_mutex_lock(&lock);
  const enum welcome_video_state current = state;
  pthread_mutex_unlock(&lock);
  return current;
}

const char *welcome_video_state_name(enum welcome_video_state video_state) {
  static const char *const names[] = {"checking", "missing", "ready"};
  return names[video_state];
}

int welcome_video_first_start_pending(void) {
  pthread_mutex_lock(&lock);
  const int pending = flag_pending;
  pthread_mutex_unlock(&lock);
  return pending;
}

int welcome_video_take_first_start(void) {
  pthread_mutex_lock(&lock);
  const int pending = flag_pending;
  flag_pending = 0;
  pthread_mutex_unlock(&lock);
  if (!pending) return 0;
  const int removed = unlink(WELCOME_VIDEO_FLAG) == 0 || errno == ENOENT;
  disk_flush(WELCOME_VIDEO_FLAG);
  printf("FREETVBOXD WELCOME VIDEO FIRST_START REMOVED=%d\n", removed);
  return removed;
}

void welcome_video_status_json(int page_showing, char *out, size_t size) {
  snprintf(out, size, "{\"video\":\"%s\",\"first_start\":%s,\"page_showing\":%s}",
    welcome_video_state_name(welcome_video_state()),
    welcome_video_first_start_pending() ? "true" : "false", page_showing ? "true" : "false");
}

static void *check_thread(void *argument) {
  (void)argument;
  const int ready = installed();
  printf("FREETVBOXD WELCOME VIDEO %s\n", ready ? "READY" : "MISSING");
  set_state(ready ? WELCOME_VIDEO_READY : WELCOME_VIDEO_MISSING);
  return NULL;
}

static int installed(void) {
  char text[TAG_TEXT] = "";
  FILE *tag = fopen(TAG_PATH, "r");
  if (!tag) return 0;
  const size_t used = fread(text, 1, sizeof text - 1, tag);
  fclose(tag);
  text[used] = 0;
  char wanted_sha256[2 * SHA256_BYTES + 1];
  long wanted_bytes = 0;
  if (!welcome_video_tag_matches(text, WELCOME_VIDEO_TAG, wanted_sha256, &wanted_bytes)) return 0;
  char digest[2 * SHA256_BYTES + 1];
  long bytes = 0;
  return !sha256_file_hex(VIDEO_PATH, digest, &bytes) && bytes == wanted_bytes &&
    !strcmp(digest, wanted_sha256);
}

static void set_state(enum welcome_video_state next) {
  pthread_mutex_lock(&lock);
  state = next;
  pthread_mutex_unlock(&lock);
}
