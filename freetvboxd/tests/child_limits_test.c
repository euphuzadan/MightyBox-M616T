#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include "child_limits.h"

#define TEST_BYTES (64LL * 1024 * 1024)

static int failures;

static int run_in_child(void (*check)(void));
static void expendable_child(void);
static void expendable_unlimited_child(void);
static void ordinary_child(void);
static int read_oom_score(void);
static void expect(int condition, const char *what);

int main(void) {
  expect(run_in_child(expendable_child) == 0, "an expendable child gets the address space limit");
  expect(run_in_child(expendable_unlimited_child) == 0,
    "an expendable child with no limit keeps its address space");
  expect(run_in_child(ordinary_child) == 0, "an ordinary child keeps its address space");
  if (failures) {
    printf("child_limits_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("child_limits_test: all passed\n");
  return 0;
}

static int run_in_child(void (*check)(void)) {
  const pid_t child = fork();
  if (child == 0) {
    check();
    _exit(0);
  }
  int status = 0;
  waitpid(child, &status, 0);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 99;
}

static void expendable_child(void) {
  child_limits_expendable(TEST_BYTES);
#ifdef __linux__
  struct rlimit limit;
  if (getrlimit(RLIMIT_AS, &limit) || limit.rlim_cur != (rlim_t)TEST_BYTES) _exit(1);
  /* Force the allocation attempt. Clang can fold a bare malloc check to true. */
  void *(*volatile allocate)(size_t) = malloc;
  if (allocate((size_t)TEST_BYTES * 2)) _exit(3);
#endif
  const int score = read_oom_score();
  if (score != -1 && score != 800) _exit(2);
}

static void expendable_unlimited_child(void) {
  struct rlimit before;
  getrlimit(RLIMIT_AS, &before);
  child_limits_expendable(CHILD_LIMITS_NO_ADDRESS_LIMIT);
  struct rlimit after;
  if (getrlimit(RLIMIT_AS, &after) || after.rlim_cur != before.rlim_cur) _exit(1);
  const int score = read_oom_score();
  if (score != -1 && score != 800) _exit(2);
}

static void ordinary_child(void) {
  struct rlimit before;
  getrlimit(RLIMIT_AS, &before);
  child_limits_ordinary();
  struct rlimit after;
  if (getrlimit(RLIMIT_AS, &after) || after.rlim_cur != before.rlim_cur) _exit(1);
  const int score = read_oom_score();
  if (score != -1 && score != 0) _exit(2);
}

static int read_oom_score(void) {
  FILE *file = fopen(CHILD_LIMITS_OOM_SCORE_FILE, "r");
  if (!file) return -1;
  int score = -1;
  if (fscanf(file, "%d", &score) != 1) score = -1;
  fclose(file);
  return score;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
