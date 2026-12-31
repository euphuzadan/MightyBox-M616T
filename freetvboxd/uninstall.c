#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "box_restart.h"
#include "disk_flush.h"
#include "tailnet.h"
#include "uninstall.h"

#define OUTPUT_TEXT 4096
#define FILE_TEXT 65536
#define SIGN_OUT_WAIT_SECONDS 20
#define LEVEL_EVERYONE "b"
#define SUMMARY_COMMAND "sh " UNINSTALL_SCRIPT " summary " LEVEL_EVERYONE " 2>&1"
#define REQUEST_COMMAND "sh " UNINSTALL_SCRIPT " request %s 2>&1"
#define CANCEL_COMMAND "sh " UNINSTALL_SCRIPT " cancel 2>&1"
#define EXPIRE_COMMAND "sh " UNINSTALL_SCRIPT " expire 2>&1"
#define EXPIRE_POLL_SECONDS 60
#define BOOT_FILE UNINSTALL_HOME "/boot.sh"
#define GOOD_BOOT_FILE UNINSTALL_HOME "/boot.sh.good"
#define CANCELLED_SHOWN_FILE UNINSTALL_HOME "/uninstall/cancelled.shown"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct uninstall_view view;
static volatile int flow_open;
static volatile int keep_requested;
static time_t stage_since;
static uninstall_busy_fn busy_source;

static void *read_facts(void *argument);
static void publish_while_open(enum uninstall_stage stage,
  const struct uninstall_summary *summary, const char *message);
static void *request(void *argument);
static void start(void *(*work)(void *));
static void publish(enum uninstall_stage stage, const struct uninstall_summary *summary,
  const char *message);
static int boot_files_ready(void);
static int run_command(const char *command, char *output, size_t size);
static char *read_text(const char *path);
static void sign_out_of_tailscale(void);
static void copy_screen_program(void);
static void *expire_requests(void *argument);
static int copy_file(const char *from, const char *to);
static void plain_failure(const char *output, int status, char *message, size_t size);

void uninstall_set_busy_source(uninstall_busy_fn busy) {
  busy_source = busy;
}

void uninstall_start(void) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, expire_requests, NULL) == 0) pthread_detach(thread);
}

void uninstall_show_cancelled_note(void) {
  char note[UNINSTALL_MESSAGE_TEXT];
  if (!uninstall_take_cancelled_note(note, sizeof note)) return;
  printf("FREETVBOXD UNINSTALL CANCELLED_NOTE %s\n", note);
  flow_open = 1;
  publish(UNINSTALL_CANCELLED_NOTE, NULL, note);
}

void uninstall_open(void) {
  flow_open = 1;
  publish(UNINSTALL_READING, NULL, "");
  start(read_facts);
}

void uninstall_confirm(int keep) {
  keep_requested = keep;
  publish(UNINSTALL_REQUESTING, NULL, "");
  start(request);
}

void uninstall_close(void) {
  flow_open = 0;
  pthread_mutex_lock(&lock);
  const int restarting = view.stage == UNINSTALL_RESTARTING || view.stage == UNINSTALL_REQUESTING;
  pthread_mutex_unlock(&lock);
  if (!restarting) publish(UNINSTALL_CLOSED, NULL, "");
}

int uninstall_flow_open(void) {
  return flow_open;
}

void uninstall_copy(struct uninstall_view *out) {
  pthread_mutex_lock(&lock);
  *out = view;
  pthread_mutex_unlock(&lock);
}

int uninstall_requested(void) {
  return access(UNINSTALL_REQUESTED_FILE, F_OK) == 0;
}

int uninstall_take_cancelled_note(char *text, size_t size) {
  char *note = read_text(UNINSTALL_CANCELLED_FILE);
  if (note) rename(UNINSTALL_CANCELLED_FILE, CANCELLED_SHOWN_FILE);
  else note = read_text(UNINSTALL_RAM_NOTE_FILE);
  unlink(UNINSTALL_RAM_NOTE_FILE);
  if (!note) return 0;
  snprintf(text, size, "%.*s", (int)strcspn(note, "\n"), note);
  free(note);
  return text[0] != 0;
}

static void *read_facts(void *argument) {
  (void)argument;
  char reason[UNINSTALL_MESSAGE_TEXT] = "";
  if (!boot_files_ready()) {
    publish_while_open(UNINSTALL_NEEDS_COMPUTER, NULL, "");
    return NULL;
  }
  if (busy_source && busy_source(reason, sizeof reason)) {
    publish_while_open(UNINSTALL_BLOCKED, NULL, reason);
    return NULL;
  }
  char output[OUTPUT_TEXT];
  const int status = run_command(SUMMARY_COMMAND, output, sizeof output);
  if (uninstall_parse_refusal(output, reason, sizeof reason)) {
    publish_while_open(UNINSTALL_BLOCKED, NULL, reason);
    return NULL;
  }
  struct uninstall_summary summary;
  if (status || uninstall_parse_summary(output, &summary)) {
    plain_failure(output, status, reason, sizeof reason);
    publish_while_open(UNINSTALL_BLOCKED, NULL, reason);
    return NULL;
  }
  publish_while_open(UNINSTALL_READY, &summary, "");
  return NULL;
}

static void publish_while_open(enum uninstall_stage stage, const struct uninstall_summary *summary,
  const char *message) {
  if (flow_open) publish(stage, summary, message);
}

static void *request(void *argument) {
  (void)argument;
  char reason[UNINSTALL_MESSAGE_TEXT] = "";
  if (busy_source && busy_source(reason, sizeof reason)) {
    publish(UNINSTALL_REFUSED, NULL, reason);
    return NULL;
  }
  char output[OUTPUT_TEXT];
  run_command(SUMMARY_COMMAND, output, sizeof output);
  if (uninstall_parse_refusal(output, reason, sizeof reason)) {
    publish(UNINSTALL_REFUSED, NULL, reason);
    return NULL;
  }
  copy_screen_program();
  char command[160];
  snprintf(command, sizeof command, REQUEST_COMMAND, uninstall_level(keep_requested));
  const int status = run_command(command, output, sizeof output);
  printf("FREETVBOXD UNINSTALL REQUEST LEVEL=%s STATUS=%d\n", uninstall_level(keep_requested),
    status);
  if (status) {
    if (!uninstall_parse_refusal(output, reason, sizeof reason)) {
      plain_failure(output, status, reason, sizeof reason);
    }
    unlink(UNINSTALL_SCREEN_COPY);
    publish(UNINSTALL_REFUSED, NULL, reason);
    return NULL;
  }
  publish(UNINSTALL_RESTARTING, NULL, "");
  sign_out_of_tailscale();
  if (box_restart()) {
    run_command(CANCEL_COMMAND, output, sizeof output);
    publish(UNINSTALL_REFUSED, NULL,
      "The box couldn't restart, so nothing was changed. Try again.");
  }
  return NULL;
}

static void start(void *(*work)(void *)) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, work, NULL) == 0) {
    pthread_detach(thread);
    return;
  }
  publish(UNINSTALL_REFUSED, NULL, "The uninstall couldn't start. Restart the box and try again.");
}

static void publish(enum uninstall_stage stage, const struct uninstall_summary *summary,
  const char *message) {
  pthread_mutex_lock(&lock);
  view.generation++;
  if (view.stage != stage) stage_since = time(NULL);
  view.stage = stage;
  if (summary) view.summary = *summary;
  snprintf(view.message, sizeof view.message, "%s", message ? message : "");
  pthread_mutex_unlock(&lock);
}

static int boot_files_ready(void) {
  char *boot = read_text(BOOT_FILE);
  char *good = read_text(GOOD_BOOT_FILE);
  char *script = read_text(UNINSTALL_SCRIPT);
  const int ready = uninstall_boot_files_ready(boot, good, script != NULL) &&
    uninstall_script_current(script);
  free(boot);
  free(good);
  free(script);
  return ready;
}

static int run_command(const char *command, char *output, size_t size) {
  output[0] = 0;
  FILE *pipe = popen(command, "r");
  if (!pipe) return -1;
  size_t used = 0;
  while (used + 1 < size) {
    const size_t got = fread(output + used, 1, size - 1 - used, pipe);
    if (!got) break;
    used += got;
  }
  output[used] = 0;
  char rest[256];
  while (fread(rest, 1, sizeof rest, pipe) > 0) continue;
  const int status = pclose(pipe);
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static char *read_text(const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  char *text = malloc(FILE_TEXT + 1);
  const size_t got = text ? fread(text, 1, FILE_TEXT, file) : 0;
  fclose(file);
  if (!text) return NULL;
  text[got] = 0;
  return text;
}

static void sign_out_of_tailscale(void) {
  struct tailnet_view tailnet;
  tailnet_read_view(&tailnet);
  if (tailnet.state != TAILNET_ON) return;
  tailnet_sign_out();
  for (int waited = 0; waited < SIGN_OUT_WAIT_SECONDS; waited++) {
    sleep(1);
    tailnet_read_view(&tailnet);
    if (tailnet.state != TAILNET_ON) break;
  }
  printf("FREETVBOXD UNINSTALL TAILNET %s\n", tailnet.state == TAILNET_ON ? "STILL_ON" : "SIGNED_OUT");
}

static off_t file_size(const char *path) {
  const int descriptor = open(path, O_RDONLY);
  if (descriptor < 0) return -1;
  const off_t size = lseek(descriptor, 0, SEEK_END);
  close(descriptor);
  return size;
}

static void copy_screen_program(void) {
  const off_t program_size = file_size("/proc/self/exe");
  struct statvfs storage;
  const int measured = program_size >= 0 && statvfs(UNINSTALL_HOME, &storage) == 0;
  const double free_bytes = measured ? (double)storage.f_bavail * storage.f_frsize : 0;
  if (!measured || !uninstall_screen_fits(free_bytes, (double)program_size)) {
    printf("FREETVBOXD UNINSTALL SCREEN_COPY SKIPPED free=%.0f\n", free_bytes);
    return;
  }
  const int failed = copy_file("/proc/self/exe", UNINSTALL_SCREEN_COPY);
  printf("FREETVBOXD UNINSTALL SCREEN_COPY %s\n", failed ? "FAILED" : "OK");
}

static void *expire_requests(void *argument) {
  (void)argument;
  for (;;) {
    sleep(EXPIRE_POLL_SECONDS);
    if (!uninstall_requested()) continue;
    pthread_mutex_lock(&lock);
    const int paused = uninstall_expiry_paused(view.stage, stage_since, time(NULL));
    pthread_mutex_unlock(&lock);
    if (paused) continue;
    char output[OUTPUT_TEXT];
    run_command(EXPIRE_COMMAND, output, sizeof output);
    if (!strstr(output, "EXPIRED")) continue;
    printf("FREETVBOXD UNINSTALL REQUEST EXPIRED\n");
    uninstall_show_cancelled_note();
  }
  return NULL;
}

static int copy_file(const char *from, const char *to) {
  char staged[256];
  snprintf(staged, sizeof staged, "%s.new", to);
  const int source = open(from, O_RDONLY);
  if (source < 0) return -1;
  const int target = open(staged, O_WRONLY | O_CREAT | O_TRUNC, 0755);
  if (target < 0) {
    close(source);
    return -1;
  }
  char buffer[65536];
  int failed = 0;
  for (;;) {
    const ssize_t got = read(source, buffer, sizeof buffer);
    if (got < 0) failed = 1;
    if (got <= 0) break;
    if (write(target, buffer, (size_t)got) != got) {
      failed = 1;
      break;
    }
  }
  close(source);
  failed |= fchmod(target, 0755) || fsync(target);
  close(target);
  if (failed || rename(staged, to)) {
    unlink(staged);
    return -1;
  }
  disk_flush(to);
  return 0;
}

static void plain_failure(const char *output, int status, char *message, size_t size) {
  printf("FREETVBOXD UNINSTALL SCRIPT STATUS=%d OUTPUT=%.200s\n", status, output);
  snprintf(message, size, "The uninstall check didn't finish. MightyBox stays installed. "
    "Restart the box and try again.");
}
