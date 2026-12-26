#include <pthread.h>
#include <string.h>
#include "game_sticks.h"
#include "game_times.h"

#define FOLDER_LIMIT 4

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t asked = PTHREAD_COND_INITIALIZER;
static struct usb_mount_sources mounts;
static const char *saves_folder;
static struct game_stick_file ready[GAME_STICK_FILE_LIMIT];
static int ready_count;
static int ready_folders;
static int wanted;

static void *scan_when_asked(void *argument);
static int scan(struct game_stick_file *found, int *folders);

void game_sticks_start(const struct usb_mount_sources *sources, const char *saves) {
  mounts = *sources;
  saves_folder = saves;
  pthread_t thread;
  if (!pthread_create(&thread, NULL, scan_when_asked, NULL)) pthread_detach(thread);
}

void game_sticks_ask(void) {
  pthread_mutex_lock(&lock);
  wanted = 1;
  pthread_cond_signal(&asked);
  pthread_mutex_unlock(&lock);
}

int game_sticks_read(struct game_stick_file *out, int limit, int *folders) {
  pthread_mutex_lock(&lock);
  const int count = ready_count < limit ? ready_count : limit;
  memcpy(out, ready, sizeof out[0] * (size_t)count);
  *folders = ready_folders;
  pthread_mutex_unlock(&lock);
  return count;
}

static void *scan_when_asked(void *argument) {
  (void)argument;
  static struct game_stick_file found[GAME_STICK_FILE_LIMIT];
  for (;;) {
    pthread_mutex_lock(&lock);
    while (!wanted) pthread_cond_wait(&asked, &lock);
    wanted = 0;
    pthread_mutex_unlock(&lock);
    int folders = 0;
    const int count = scan(found, &folders);
    pthread_mutex_lock(&lock);
    memcpy(ready, found, sizeof found[0] * (size_t)count);
    ready_count = count;
    ready_folders = folders;
    pthread_mutex_unlock(&lock);
  }
  return NULL;
}

static int scan(struct game_stick_file *found, int *folders) {
  static struct game_file_entry entries[GAME_STICK_FILE_LIMIT];
  char paths[FOLDER_LIMIT][USB_MOUNT_PATH_LIMIT];
  const char *names[FOLDER_LIMIT];
  int on_usb[FOLDER_LIMIT];
  *folders = usb_mounts_folders(&mounts, GAME_USB_FOLDER, paths, FOLDER_LIMIT);
  for (int i = 0; i < *folders; i++) {
    names[i] = paths[i];
    on_usb[i] = 1;
  }
  const int count = game_files_scan(names, on_usb, *folders, saves_folder, entries,
    GAME_STICK_FILE_LIMIT);
  for (int i = 0; i < count; i++) {
    found[i] = (struct game_stick_file){entries[i], game_added_time(entries[i].path)};
  }
  return count;
}
