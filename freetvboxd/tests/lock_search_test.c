#include <pthread.h>
#include <stdio.h>
#include "lock_search.h"

#define TUNER_COUNT 4

struct pretend_tuner {
  int tune_fails;
  int locks_at_poll;
  int locks_for_polls;
  int stops_at_poll;
  int half_looks;
  int asked_half;
  int tunes;
  int polls;
  int waited_ms;
};

static int failures;
static __thread struct pretend_tuner *current;
static pthread_mutex_t tuned_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t tuned_more = PTHREAD_COND_INITIALIZER;
static int tuned;
static int together;

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  printf("FAILED %s\n", what);
}

static void wait_until_all_are_tuned(void) {
  pthread_mutex_lock(&tuned_lock);
  tuned++;
  pthread_cond_broadcast(&tuned_more);
  while (tuned < TUNER_COUNT) pthread_cond_wait(&tuned_more, &tuned_lock);
  pthread_mutex_unlock(&tuned_lock);
}

static int tune(void *argument) {
  struct pretend_tuner *tuner = argument;
  current = tuner;
  tuner->tunes++;
  if (together) wait_until_all_are_tuned();
  return tuner->tune_fails;
}

static int locked(void *argument) {
  struct pretend_tuner *tuner = argument;
  const int poll = ++tuner->polls;
  if (!tuner->locks_at_poll) return 0;
  return poll >= tuner->locks_at_poll && poll < tuner->locks_at_poll + tuner->locks_for_polls;
}

static int half_locked(void *argument) {
  struct pretend_tuner *tuner = argument;
  return ++tuner->asked_half <= tuner->half_looks;
}

static int stopped(void *argument) {
  const struct pretend_tuner *tuner = argument;
  return tuner->stops_at_poll && tuner->polls >= tuner->stops_at_poll;
}

static void pause_for(int ms) {
  current->waited_ms += ms;
}

static const struct lock_search_hooks hooks = {tune, locked, half_locked, stopped,
  pause_for};

static void test_a_strong_signal_ends_the_wait_at_once(void) {
  struct pretend_tuner tuner = {.locks_at_poll = 5, .locks_for_polls = 1000};
  expect(lock_search_run(&hooks, &tuner), "a strong signal locks");
  expect(tuner.waited_ms == 400, "and the wait ends at the lock");
}

static void test_a_late_or_short_lock_counts(void) {
  struct pretend_tuner late = {.locks_at_poll = 90, .locks_for_polls = 1};
  expect(lock_search_run(&hooks, &late), "a lock at the last look counts");
  struct pretend_tuner brief = {.locks_at_poll = 31, .locks_for_polls = 1};
  expect(lock_search_run(&hooks, &brief), "a lock of a tenth of a second counts");
}

static void test_no_signal_waits_the_whole_nine_seconds(void) {
  struct pretend_tuner tuner = {0};
  expect(!lock_search_run(&hooks, &tuner), "no signal, no lock");
  expect(tuner.polls == 90 && tuner.waited_ms == 9000, "after 90 looks in 9 seconds");
  expect(tuner.tunes == 1, "with one tune");
}

static void test_a_half_lock_shows_that_something_is_there(void) {
  struct pretend_tuner half = {.half_looks = 5};
  expect(lock_search_run(&hooks, &half) == LOCK_SEARCH_HALF_LOCK, "five half locks of nine count");
  expect(half.asked_half == 9 && half.waited_ms == 9000, "and add no time");
  struct pretend_tuner flicker = {.half_looks = 4};
  expect(lock_search_run(&hooks, &flicker) == LOCK_SEARCH_NOTHING, "four do not");
  struct pretend_tuner whole = {.half_looks = 9, .locks_at_poll = 85, .locks_for_polls = 1};
  expect(lock_search_run(&hooks, &whole) == LOCK_SEARCH_LOCKED, "a lock is a lock");
}

static void test_a_failed_tune_and_a_stop_end_the_search(void) {
  struct pretend_tuner broken = {.tune_fails = 1, .locks_at_poll = 1, .locks_for_polls = 9};
  expect(!lock_search_run(&hooks, &broken) && !broken.polls, "a failed tune is no lock");
  struct pretend_tuner taken = {.stops_at_poll = 3, .locks_at_poll = 9, .locks_for_polls = 9};
  expect(!lock_search_run(&hooks, &taken) && taken.polls == 3, "a stop ends the search");
}

static void *search(void *argument) {
  return lock_search_run(&hooks, argument) == LOCK_SEARCH_LOCKED ? argument : NULL;
}

static void test_four_tuners_wait_at_the_same_time(void) {
  struct pretend_tuner tuners[TUNER_COUNT] = {{0}, {.locks_at_poll = 4, .locks_for_polls = 9},
    {.locks_at_poll = 80, .locks_for_polls = 1}, {0}};
  pthread_t threads[TUNER_COUNT];
  together = 1;
  for (int i = 0; i < TUNER_COUNT; i++) pthread_create(&threads[i], NULL, search, &tuners[i]);
  void *found[TUNER_COUNT];
  for (int i = 0; i < TUNER_COUNT; i++) pthread_join(threads[i], &found[i]);
  together = 0;
  expect(!found[0] && found[1] && found[2] && !found[3], "each tuner gets its own answer");
  expect(tuners[0].polls == 90 && tuners[3].polls == 90, "and each one its whole wait");
}

int main(void) {
  test_a_strong_signal_ends_the_wait_at_once();
  test_a_late_or_short_lock_counts();
  test_no_signal_waits_the_whole_nine_seconds();
  test_a_half_lock_shows_that_something_is_there();
  test_a_failed_tune_and_a_stop_end_the_search();
  test_four_tuners_wait_at_the_same_time();
  if (!failures) printf("LOCK SEARCH PASS\n");
  return failures ? 1 : 0;
}
