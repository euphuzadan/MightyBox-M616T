#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "bt_command.h"

static int failures;

static int run(const char *program, const char *argument, int limit_ms);
static double seconds(void);
static void expect(int condition, const char *what);

int main(void) {
  expect(run("true", NULL, 5000) == 0, "a good command gives 0");
  expect(run("false", NULL, 5000) == 1, "a failed command gives its status");
  expect(run("no-such-command-here", NULL, 5000) == 127, "a missing command gives 127");
  const double before = seconds();
  expect(run("sleep", "20", 300) == BT_COMMAND_LATE, "a command that hangs ends at the limit");
  expect(seconds() - before < 10, "the caller goes on");
  int status = 0;
  expect(wait(&status) > 0 && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL,
    "the command is stopped");
  if (failures) return 1;
  printf("bt_command_test: all passed\n");
  return 0;
}

static int run(const char *program, const char *argument, int limit_ms) {
  return bt_command_run((const char *const[]){program, argument, NULL}, limit_ms);
}

static double seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec + now.tv_nsec / 1e9;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL bt_command_test %s\n", what);
  failures++;
}
