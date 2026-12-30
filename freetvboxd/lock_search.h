#ifndef FREETVBOX_LOCK_SEARCH_H
#define FREETVBOX_LOCK_SEARCH_H

#define LOCK_SEARCH_POLLS 90
#define LOCK_SEARCH_POLL_MS 100
#define LOCK_SEARCH_HALF_LOCK_EVERY 10
#define LOCK_SEARCH_HALF_LOCKS 5

enum lock_search_result {
  LOCK_SEARCH_NOTHING,
  LOCK_SEARCH_HALF_LOCK,
  LOCK_SEARCH_LOCKED,
};

struct lock_search_hooks {
  int (*tune)(void *tuner);
  int (*locked)(void *tuner);
  int (*half_locked)(void *tuner);
  int (*stopped)(void *tuner);
  void (*pause)(int ms);
};

enum lock_search_result lock_search_run(const struct lock_search_hooks *hooks, void *tuner);

#endif
