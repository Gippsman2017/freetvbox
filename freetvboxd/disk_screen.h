#ifndef FREETVBOX_DISK_SCREEN_H
#define FREETVBOX_DISK_SCREEN_H

#include <string.h>

#define DISK_SCREEN_PROGRAM_NAME "disk-screen"
#define UNINSTALL_SCREEN_PROGRAM_NAME "uninstall-screen"

static inline int disk_screen_started_as(const char *path) {
  const char *slash = strrchr(path, '/');
  const char *name = slash ? slash + 1 : path;
  return !strcmp(name, DISK_SCREEN_PROGRAM_NAME) || !strcmp(name, UNINSTALL_SCREEN_PROGRAM_NAME);
}

int disk_screen_main(void);

#endif
