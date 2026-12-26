#ifndef FREETVBOX_STANDBY_ENTRY_H
#define FREETVBOX_STANDBY_ENTRY_H

#include <stdint.h>

#define STANDBY_PLAYER_LIMIT_MS 10000

struct standby_entry {
  int waits;
  int entered;
  int turns_tv_off;
  int64_t since_ms;
};

int standby_entry_due(struct standby_entry *entry, int player_stopped, int64_t now_ms);
int standby_entry_end(struct standby_entry *entry);

#endif
