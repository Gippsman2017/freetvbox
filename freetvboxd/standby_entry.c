#include "standby_entry.h"

int standby_entry_due(struct standby_entry *entry, int player_stopped, int64_t now_ms) {
  if (!entry->waits) return 0;
  if (!player_stopped && now_ms - entry->since_ms < STANDBY_PLAYER_LIMIT_MS) return 0;
  entry->waits = 0;
  entry->entered = 1;
  return 1;
}

int standby_entry_end(struct standby_entry *entry) {
  const int entered = entry->entered;
  *entry = (struct standby_entry){0};
  return entered;
}
