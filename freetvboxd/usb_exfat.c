#include <dirent.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "media_helper.h"
#include "media_places.h"
#include "mount_watch.h"
#include "usb_exfat.h"

#define STICK_LIMIT 4
#define CHECK_US 3000000
#define CHECKS_BEFORE_MOUNT 2
#define FOLDER_MODE 0755
#define PATH_TEXT 96
#define SILENT_LIMIT_MS 15000

struct stick {
  char device[USB_MOUNT_DEVICE_LIMIT];
  int checks;
  pid_t server;
  int gave_up;
  struct mount_watch *watch;
};

static struct stick sticks[STICK_LIMIT];

static void *watch(void *argument);
static void clear_leftovers(void);
static void note_new_sticks(const struct media_place_sources *sources);
static void look_after(struct stick *stick);
static void mount_stick(struct stick *stick);
static int stopped(struct stick *stick);
static void folder_of(const char *device, char *out, size_t size);
static void unmount(const char *device);
static struct stick *stick_named(const char *device);
static int plugged_in(const char *device);

void usb_exfat_start(void) {
  pthread_t thread;
  if (!pthread_create(&thread, NULL, watch, NULL)) pthread_detach(thread);
}

static void *watch(void *argument) {
  (void)argument;
  clear_leftovers();
  const struct media_place_sources sources = media_places_of_box();
  for (;;) {
    note_new_sticks(&sources);
    for (int i = 0; i < STICK_LIMIT; i++) if (sticks[i].device[0]) look_after(&sticks[i]);
    usleep(CHECK_US);
  }
  return NULL;
}

static void clear_leftovers(void) {
  mkdir(USB_EXFAT_FOLDER, FOLDER_MODE);
  DIR *folder = opendir(USB_EXFAT_FOLDER);
  const struct dirent *entry;
  while (folder && (entry = readdir(folder))) if (entry->d_name[0] != '.') unmount(entry->d_name);
  if (folder) closedir(folder);
}

static void note_new_sticks(const struct media_place_sources *sources) {
  char devices[USB_MOUNT_LIMIT][USB_MOUNT_DEVICE_LIMIT];
  const int count = usb_mounts_unmounted(&sources->usb, devices, USB_MOUNT_LIMIT);
  for (int i = 0; i < count; i++) {
    if (stick_named(devices[i]) || !media_place_is_exfat(sources, devices[i])) continue;
    struct stick *spare = stick_named("");
    if (!spare) return;
    memset(spare, 0, sizeof *spare);
    snprintf(spare->device, sizeof spare->device, "%s", devices[i]);
  }
}

static void look_after(struct stick *stick) {
  const int gone = !plugged_in(stick->device);
  const int ended = stopped(stick);
  const int silent = stick->server > 0 && !ended &&
    mount_watch_silent_ms(stick->watch) > SILENT_LIMIT_MS;
  if (gone || ended || silent) {
    if (stick->server > 0) {
      if (!ended) media_helper_stop(stick->server);
      unmount(stick->device);
    }
    if (!stick->gave_up || ended) {
      printf("FREETVBOXD USB EXFAT DEVICE=%s GONE=%d STOPPED=%d SILENT=%d\n", stick->device, gone,
        ended, silent);
    }
    mount_watch_end(stick->watch);
    stick->watch = NULL;
    if (ended) stick->server = 0;
    stick->gave_up = 1;
    if (gone && !stick->server) memset(stick, 0, sizeof *stick);
    return;
  }
  if (stick->server || stick->gave_up || ++stick->checks < CHECKS_BEFORE_MOUNT) return;
  mount_stick(stick);
}

static int stopped(struct stick *stick) {
  return stick->server > 0 && waitpid(stick->server, NULL, WNOHANG) == stick->server;
}

static void mount_stick(struct stick *stick) {
  char device[PATH_TEXT];
  char folder[PATH_TEXT];
  snprintf(device, sizeof device, "/dev/%s", stick->device);
  folder_of(stick->device, folder, sizeof folder);
  mkdir(folder, FOLDER_MODE);
  stick->server = media_helper_exfat(device, folder);
  if (stick->server < 0) {
    stick->server = 0;
    stick->gave_up = 1;
  } else stick->watch = mount_watch_start(folder);
  printf("FREETVBOXD USB EXFAT DEVICE=%s SERVER=%d\n", stick->device, (int)stick->server);
}

static void folder_of(const char *device, char *out, size_t size) {
  snprintf(out, size, USB_EXFAT_FOLDER "/%.31s", device);
}

static void unmount(const char *device) {
  char folder[PATH_TEXT];
  folder_of(device, folder, sizeof folder);
  mount_watch_unmount(folder);
  rmdir(folder);
}

static struct stick *stick_named(const char *device) {
  for (int i = 0; i < STICK_LIMIT; i++) {
    if (!strcmp(sticks[i].device, device)) return &sticks[i];
  }
  return NULL;
}

static int plugged_in(const char *device) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "/sys/class/block/%s", device);
  return access(path, F_OK) == 0;
}
