#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "bt_command.h"

#define CHECK_MS 20

static void wait_between_checks(void);

int bt_command_run(const char *const arguments[], int limit_ms) {
  const pid_t child = fork();
  if (child < 0) return -1;
  if (child == 0) {
    execvp(arguments[0], (char *const *)arguments);
    _exit(127);
  }
  int status;
  for (int waited = 0; waited < limit_ms; waited += CHECK_MS) {
    const pid_t ended = waitpid(child, &status, WNOHANG);
    if (ended < 0) return -1;
    if (ended == child) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    wait_between_checks();
  }
  kill(child, SIGKILL);
  return BT_COMMAND_LATE;
}

static void wait_between_checks(void) {
  nanosleep(&(const struct timespec){0, CHECK_MS * 1000000}, NULL);
}
