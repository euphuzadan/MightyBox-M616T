#include "lock_search.h"

enum lock_search_result lock_search_run(const struct lock_search_hooks *hooks, void *tuner) {
  if (hooks->stopped(tuner) || hooks->tune(tuner)) return LOCK_SEARCH_NOTHING;
  int half_locks = 0;
  for (int poll = 1; poll <= LOCK_SEARCH_POLLS; poll++) {
    if (hooks->stopped(tuner)) return LOCK_SEARCH_NOTHING;
    if (hooks->locked(tuner)) return LOCK_SEARCH_LOCKED;
    if (poll % LOCK_SEARCH_HALF_LOCK_EVERY == 0) half_locks += hooks->half_locked(tuner);
    hooks->pause(LOCK_SEARCH_POLL_MS);
  }
  return half_locks >= LOCK_SEARCH_HALF_LOCKS ? LOCK_SEARCH_HALF_LOCK : LOCK_SEARCH_NOTHING;
}
