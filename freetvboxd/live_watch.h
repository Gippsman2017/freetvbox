#ifndef FREETVBOX_LIVE_WATCH_H
#define FREETVBOX_LIVE_WATCH_H

#include "live_watch_rules.h"

struct live_watch_hooks {
  int (*needed)(void);
  live_watch_locked_fn locked;
};

void live_watch_start(const struct live_watch_hooks *hooks);

#endif
