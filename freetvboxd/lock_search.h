#ifndef FREETVBOX_LOCK_SEARCH_H
#define FREETVBOX_LOCK_SEARCH_H

#define LOCK_SEARCH_POLLS 90
#define LOCK_SEARCH_POLL_MS 100

struct lock_search_hooks {
  int (*tune)(void *tuner);
  int (*locked)(void *tuner);
  int (*stopped)(void *tuner);
  void (*pause)(int ms);
};

int lock_search_run(const struct lock_search_hooks *hooks, void *tuner);

#endif
