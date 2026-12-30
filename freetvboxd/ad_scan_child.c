#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#include <sys/syscall.h>
#endif
#include "ad_scan_child.h"
#include "child_limits.h"
#include "monotonic.h"

#define RUNNER_NAME "freetvbox-web"
#define SCAN_FLAG "--scan-ads"
#define SCAN_NICE 19
#define IOPRIO_WHO_PROCESS 1
#define IOPRIO_CLASS_IDLE 3
#define IOPRIO_CLASS_SHIFT 13
#define FIRST_INHERITED_FILE 3
#define INHERITED_FILE_LIMIT 1024

static void run_scanner(const struct ad_scan_child_job *job, int orders);
static void lower_priority(void);
static void send_order(struct ad_scan_child *child, const char *order);
static double process_cpu_seconds(pid_t pid);
static double rusage_seconds(const struct rusage *usage);

int ad_scan_child_launch(struct ad_scan_child *child, const struct ad_scan_child_job *job) {
  int ends[2];
  if (pipe(ends)) return 1;
  fcntl(ends[1], F_SETFL, O_NONBLOCK);
  fcntl(ends[0], F_SETFD, FD_CLOEXEC);
  fcntl(ends[1], F_SETFD, FD_CLOEXEC);
  const pid_t pid = fork();
  if (pid == 0) run_scanner(job, ends[0]);
  close(ends[0]);
  if (pid < 0) {
    close(ends[1]);
    return 1;
  }
  *child = (struct ad_scan_child){.pid = pid, .orders = ends[1], .started_ms = monotonic_ms()};
  ad_scan_child_set_pace(child, job->kb_per_second);
  return 0;
}

void ad_scan_child_pause(struct ad_scan_child *child) {
  if (!child->pid || child->paused || kill(child->pid, SIGSTOP)) return;
  child->paused = 1;
  printf("FREETVBOXD AD_SCAN PAUSED PID=%d\n", (int)child->pid);
}

void ad_scan_child_resume(struct ad_scan_child *child) {
  if (!child->pid || !child->paused || kill(child->pid, SIGCONT)) return;
  child->paused = 0;
  printf("FREETVBOXD AD_SCAN RESUMED PID=%d\n", (int)child->pid);
}

void ad_scan_child_set_pace(struct ad_scan_child *child, int kb_per_second) {
  if (!child->pid || child->pace == kb_per_second) return;
  char order[32];
  snprintf(order, sizeof order, "PACE %d\n", kb_per_second);
  send_order(child, order);
  child->pace = kb_per_second;
}

void ad_scan_child_finish(struct ad_scan_child *child) {
  if (!child->pid || child->told_to_finish) return;
  send_order(child, "FINISH\n");
  child->told_to_finish = 1;
}

double ad_scan_child_new_cpu_seconds(struct ad_scan_child *child) {
  const double used = child->pid ? process_cpu_seconds(child->pid) : 0;
  if (used <= child->cpu_counted) return 0;
  const double fresh = used - child->cpu_counted;
  child->cpu_counted = used;
  return fresh;
}

enum ad_scan_child_end ad_scan_child_reap(struct ad_scan_child *child, double *new_cpu_seconds) {
  int status = 0;
  struct rusage usage;
  const pid_t reaped = wait4(child->pid, &status, WNOHANG, &usage);
  *new_cpu_seconds = 0;
  if (reaped == 0) return AD_SCAN_CHILD_RUNS;
  close(child->orders);
  if (reaped != child->pid) return AD_SCAN_CHILD_FAILED;
  *new_cpu_seconds = rusage_seconds(&usage) - child->cpu_counted;
  child->cpu_counted += *new_cpu_seconds;
  return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? AD_SCAN_CHILD_DONE
    : AD_SCAN_CHILD_FAILED;
}

double ad_scan_child_kill(struct ad_scan_child *child) {
  struct rusage usage;
  kill(child->pid, SIGKILL);
  const int reaped = wait4(child->pid, NULL, 0, &usage) == child->pid;
  close(child->orders);
  return reaped ? rusage_seconds(&usage) - child->cpu_counted : 0;
}

static void run_scanner(const struct ad_scan_child_job *job, int orders) {
  lower_priority();
  child_limits_expendable(CHILD_LIMITS_AD_SCAN_BYTES);
  const int output = open(job->output, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  const int nothing = open("/dev/null", O_RDWR);
  if (output < 0 || nothing < 0) _exit(126);
  dup2(orders, 0);
  dup2(output, 1);
  dup2(nothing, 2);
  for (int fd = FIRST_INHERITED_FILE; fd < INHERITED_FILE_LIMIT; fd++) close(fd);
  execl(job->program, RUNNER_NAME, SCAN_FLAG, job->recording, job->follows ? "follow" : "whole",
    (char *)NULL);
  _exit(127);
}

#ifdef __linux__
static void lower_priority(void) {
  setpriority(PRIO_PROCESS, 0, SCAN_NICE);
  syscall(SYS_ioprio_set, IOPRIO_WHO_PROCESS, 0, IOPRIO_CLASS_IDLE << IOPRIO_CLASS_SHIFT);
  prctl(PR_SET_PDEATHSIG, SIGKILL);
}
#else
static void lower_priority(void) {
  setpriority(PRIO_PROCESS, 0, SCAN_NICE);
}
#endif

static void send_order(struct ad_scan_child *child, const char *order) {
  const ssize_t sent = write(child->orders, order, strlen(order));
  if (sent < 0) printf("FREETVBOXD AD_SCAN ORDER_LOST PID=%d\n", (int)child->pid);
}

static double process_cpu_seconds(pid_t pid) {
  char path[48];
  char text[1024];
  snprintf(path, sizeof path, "/proc/%d/stat", (int)pid);
  const int file = open(path, O_RDONLY | O_CLOEXEC);
  if (file < 0) return 0;
  const ssize_t size = read(file, text, sizeof text - 1);
  close(file);
  text[size > 0 ? size : 0] = 0;
  const char *after_name = strrchr(text, ')');
  unsigned long user = 0;
  unsigned long system = 0;
  const int found = after_name && sscanf(after_name + 2,
    "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &user, &system) == 2;
  const long ticks = sysconf(_SC_CLK_TCK);
  return found && ticks > 0 ? (double)(user + system) / (double)ticks : 0;
}

static double rusage_seconds(const struct rusage *usage) {
  return usage->ru_utime.tv_sec + usage->ru_stime.tv_sec +
    (usage->ru_utime.tv_usec + usage->ru_stime.tv_usec) / 1e6;
}
