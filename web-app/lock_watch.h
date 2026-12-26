#ifndef FREETVBOX_WEB_LOCK_WATCH_H
#define FREETVBOX_WEB_LOCK_WATCH_H

#include <stdint.h>
#include "upstream.h"

struct lock_watch {
  struct upstream freetvboxd;
  char path[96];
  int64_t next_check_ms;
  int unanswered;
};

void lock_watch_start(struct lock_watch *watch, const struct upstream *freetvboxd,
  const char *kind, const char *uuid);
int lock_watch_locked(struct lock_watch *watch);

#endif
