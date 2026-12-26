#include "lock_search.h"

int lock_search_run(const struct lock_search_hooks *hooks, void *tuner) {
  if (hooks->stopped(tuner) || hooks->tune(tuner)) return 0;
  for (int poll = 0; poll < LOCK_SEARCH_POLLS; poll++) {
    if (hooks->stopped(tuner)) return 0;
    if (hooks->locked(tuner)) return 1;
    hooks->pause(LOCK_SEARCH_POLL_MS);
  }
  return 0;
}
