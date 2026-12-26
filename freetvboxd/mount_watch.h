#ifndef FREETVBOX_MOUNT_WATCH_H
#define FREETVBOX_MOUNT_WATCH_H

#include <stdint.h>

struct mount_watch;

struct mount_watch *mount_watch_start(const char *folder);
int64_t mount_watch_silent_ms(struct mount_watch *watch);
void mount_watch_end(struct mount_watch *watch);
void mount_watch_unmount(const char *folder);

#endif
