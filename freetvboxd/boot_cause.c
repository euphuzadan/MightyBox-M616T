#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "boot_cause.h"
#include "disk_flush.h"

#define CLEAN_REBOOT_MARK "UPDATE clean reboot: "
#define BOOT_MARK "UPDATE boot: "
#define WATCHDOG_REASON "watchdog"
#define DISK_REASON "; disk reboot "
#define VERDICT_PLANNED "planned"
#define VERDICT_UNPLANNED "unplanned"
#define VERDICT_CLEARED "cleared"
#define VERDICT_TEXT 16
#define LINE_TEXT 256
#define POLL_SECONDS 5
#define HEALTHY_POLLS 3
#define WATCH_SECONDS 600

static const struct boot_cause_paths box_paths = {
  .update_log = "/root/freetvbox/update.log",
  .unsettled_boots = "/root/freetvbox/update/unsettled-boots",
  .verdict = "/tmp/freetvbox-boot-cause",
};

static boot_cause_healthy_fn healthy_source;
static int stop_was_planned;

static void *watch_health(void *argument);
static const char *find_mark(const char *line, size_t length, const char *mark);
static int text_holds(const char *text, size_t length, const char *wanted);
static char *read_tail(const char *path);
static int append_line(const char *path, const char *text);
static void read_verdict(const char *path, char *out, size_t size);
static void write_verdict(const char *path, const char *verdict);
static void pause_seconds(int seconds);

enum boot_cause boot_cause_from_log(const char *log, char *reason, size_t size) {
  enum boot_cause cause = BOOT_CAUSE_UNPLANNED;
  if (reason && size) reason[0] = 0;
  if (!log) return cause;
  for (const char *line = log; *line;) {
    const char *end = strchr(line, '\n');
    const size_t length = end ? (size_t)(end - line) : strlen(line);
    const char *clean = find_mark(line, length, CLEAN_REBOOT_MARK);
    if (clean) {
      cause = BOOT_CAUSE_PLANNED;
      const char *text = clean + strlen(CLEAN_REBOOT_MARK);
      const int kept = (int)(line + length - text);
      if (reason && size) snprintf(reason, size, "%.*s", kept, text);
    } else if (find_mark(line, length, BOOT_MARK)) {
      cause = BOOT_CAUSE_UNPLANNED;
      if (reason && size) reason[0] = 0;
    }
    if (!end) break;
    line = end + 1;
  }
  return cause;
}

int boot_cause_log_tells_plan(const char *log) {
  int planned = 0;
  int crashed = 0;
  for (const char *line = log; line && *line;) {
    const char *end = strchr(line, '\n');
    const size_t length = end ? (size_t)(end - line) : strlen(line);
    const char *clean = find_mark(line, length, CLEAN_REBOOT_MARK);
    if (clean) {
      const char *reason = clean + strlen(CLEAN_REBOOT_MARK);
      const size_t size = (size_t)(line + length - reason);
      const int by_watchdog = size >= strlen(WATCHDOG_REASON) &&
        !strncmp(reason, WATCHDOG_REASON, strlen(WATCHDOG_REASON));
      crashed |= by_watchdog;
      planned |= !by_watchdog && !text_holds(reason, size, DISK_REASON);
    } else if (find_mark(line, length, BOOT_MARK)) {
      planned = crashed = 0;
    }
    if (!end) break;
    line = end + 1;
  }
  return planned && !crashed;
}

enum boot_cause boot_cause_note(const struct boot_cause_paths *paths) {
  stop_was_planned = 0;
  char verdict[VERDICT_TEXT];
  read_verdict(paths->verdict, verdict, sizeof verdict);
  if (verdict[0]) return strcmp(verdict, VERDICT_PLANNED) ? BOOT_CAUSE_UNPLANNED : BOOT_CAUSE_PLANNED;
  char *log = read_tail(paths->update_log);
  char reason[BOOT_CAUSE_REASON_TEXT];
  enum boot_cause cause = boot_cause_from_log(log, reason, sizeof reason);
  const int told_plan = boot_cause_log_tells_plan(log);
  free(log);
  char line[LINE_TEXT];
  if (cause == BOOT_CAUSE_PLANNED) snprintf(line, sizeof line, BOOT_MARK "after clean reboot for %s", reason);
  else snprintf(line, sizeof line, BOOT_MARK "not after a clean reboot");
  if (append_line(paths->update_log, line)) cause = BOOT_CAUSE_UNPLANNED;
  stop_was_planned = told_plan && cause == BOOT_CAUSE_PLANNED;
  write_verdict(paths->verdict, cause == BOOT_CAUSE_PLANNED ? VERDICT_PLANNED : VERDICT_UNPLANNED);
  return cause;
}

void boot_cause_clear_count(const struct boot_cause_paths *paths) {
  unlink(paths->unsettled_boots);
  append_line(paths->update_log, "UPDATE short-boot count cleared: healthy after a clean reboot");
  write_verdict(paths->verdict, VERDICT_CLEARED);
  disk_flush(paths->update_log);
  disk_flush(paths->unsettled_boots);
}

void boot_cause_forget_short_boots(const struct boot_cause_paths *paths) {
  unlink(paths->unsettled_boots);
  disk_flush(paths->unsettled_boots);
}

void boot_cause_before_clean_reboot(void) {
  boot_cause_forget_short_boots(&box_paths);
  disk_flush_all_before_restart();
}

enum boot_cause boot_cause_note_box(void) {
  const enum boot_cause cause = boot_cause_note(&box_paths);
  printf("FREETVBOXD BOOT_CAUSE %s\n", cause == BOOT_CAUSE_PLANNED ? VERDICT_PLANNED : VERDICT_UNPLANNED);
  return cause;
}

int boot_cause_stop_was_planned(void) {
  return stop_was_planned;
}

void boot_cause_start(boot_cause_healthy_fn healthy) {
  const enum boot_cause cause = boot_cause_note(&box_paths);
  if (cause != BOOT_CAUSE_PLANNED || !healthy) return;
  healthy_source = healthy;
  pthread_t thread;
  if (pthread_create(&thread, NULL, watch_health, NULL) == 0) pthread_detach(thread);
}

static void *watch_health(void *argument) {
  (void)argument;
  int good = 0;
  for (int waited = 0; waited < WATCH_SECONDS; waited += POLL_SECONDS) {
    pause_seconds(POLL_SECONDS);
    good = healthy_source() ? good + 1 : 0;
    if (good < HEALTHY_POLLS) continue;
    boot_cause_clear_count(&box_paths);
    printf("FREETVBOXD BOOT_CAUSE short-boot count cleared\n");
    return NULL;
  }
  return NULL;
}

static const char *find_mark(const char *line, size_t length, const char *mark) {
  const size_t mark_length = strlen(mark);
  for (size_t at = 0; at + mark_length <= length; at++) {
    const int starts_word = at == 0 || line[at - 1] == ' ';
    if (starts_word && !strncmp(line + at, mark, mark_length)) return line + at;
  }
  return NULL;
}

static int text_holds(const char *text, size_t length, const char *wanted) {
  const size_t wanted_length = strlen(wanted);
  for (size_t at = 0; at + wanted_length <= length; at++) {
    if (!strncmp(text + at, wanted, wanted_length)) return 1;
  }
  return 0;
}

static char *read_tail(const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  fseek(file, 0, SEEK_END);
  const long size = ftell(file);
  const long start = size > BOOT_CAUSE_LOG_TAIL_BYTES ? size - BOOT_CAUSE_LOG_TAIL_BYTES : 0;
  fseek(file, start, SEEK_SET);
  char *text = malloc(BOOT_CAUSE_LOG_TAIL_BYTES + 1);
  if (!text) {
    fclose(file);
    return NULL;
  }
  const size_t used = fread(text, 1, BOOT_CAUSE_LOG_TAIL_BYTES, file);
  fclose(file);
  text[used] = 0;
  if (start == 0) return text;
  const char *first_whole_line = strchr(text, '\n');
  if (!first_whole_line) text[0] = 0;
  else memmove(text, first_whole_line + 1, strlen(first_whole_line + 1) + 1);
  return text;
}

static int append_line(const char *path, const char *text) {
  const int file = open(path, O_WRONLY | O_APPEND | O_CREAT, 0644);
  if (file < 0) return -1;
  char stamp[32];
  const time_t now = time(NULL);
  struct tm local;
  localtime_r(&now, &local);
  strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &local);
  char line[LINE_TEXT + sizeof stamp + 2];
  const int length = snprintf(line, sizeof line, "%s %s\n", stamp, text);
  const int written = write(file, line, (size_t)length) == length;
  const int synced = fsync(file) == 0;
  close(file);
  return written && synced ? 0 : -1;
}

static void read_verdict(const char *path, char *out, size_t size) {
  out[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  if (!fgets(out, (int)size, file)) out[0] = 0;
  fclose(file);
  out[strcspn(out, "\r\n")] = 0;
}

static void write_verdict(const char *path, const char *verdict) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fprintf(file, "%s\n", verdict);
  fclose(file);
}

static void pause_seconds(int seconds) {
  struct timespec wait = {seconds, 0};
  while (nanosleep(&wait, &wait)) {}
}
