#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#include <sys/syscall.h>
#endif
#include "ad_scan.h"
#include "child_limits.h"
#include "folder_reader.h"
#include "large_file.h"
#include "library.h"
#include "monotonic.h"
#include "outside_stream.h"
#include "player.h"
#include "recording_pictures.h"
#include "recording_pictures_file.h"
#include "recording_pictures_rules.h"
#include "recording_state.h"
#include "schedule.h"
#include "sensors.h"
#include "sha256.h"

#ifndef RECORDING_PICTURES_DIRECTORY
#define RECORDING_PICTURES_DIRECTORY "/tmp/sda1/freetvbox/recording-pictures"
#endif
#ifndef RECORDING_PICTURES_OFF_SWITCH
#define RECORDING_PICTURES_OFF_SWITCH "/tmp/sda1/freetvbox/recording-pictures.disabled"
#endif
#ifndef RECORDING_PICTURES_ROOT
#define RECORDING_PICTURES_ROOT "/tmp/sda1/freetvbox/alpine"
#endif
#define RUNNER_NAME "freetvbox-web"
#define MAKE_FLAG "--make-pictures"
#define FILE_ENDING ".pictures"
#define NAME_DIGITS 32
#define PATH_TEXT 640
#define CHECK_MS 500
#define STOP_WAIT_MS 1000
#define SCHEDULE_CHECK_MS 5000
#define SEARCH_MS (5 * 60 * 1000)
#define SWEEP_FIRST_MS (3 * 60 * 1000)
#define SWEEP_MS (6 * 3600 * 1000)
#define FINISHED_GRACE_SECONDS 60
#define FAILURE_LIMIT 6
#define FAILURE_SLOTS 64
#define RELEASE_WAIT_MS 2000
#define RELEASE_POLL_MS 10
#define MAKER_NICE 19
#define IOPRIO_WHO_PROCESS 1
#define IOPRIO_CLASS_IDLE 3
#define IOPRIO_CLASS_SHIFT 13
#define FIRST_INHERITED_FILE 3
#define INHERITED_FILE_LIMIT 1024

struct target {
  char path[PICTURES_PATH_LIMIT];
  char uuid[UI_TEXT];
  int duration_seconds;
  int from_seconds;
};

struct maker {
  pid_t pid;
  int stopped;
  int for_watched;
  int64_t started_ms;
  int64_t stopped_ms;
  struct target target;
};

struct failure {
  char path[PICTURES_PATH_LIMIT];
  int count;
};

static struct recording_pictures_hooks hooks;
static struct library_snapshot library;
static struct schedule_snapshot schedule;
static struct target watched;
static int watching;
static int watched_done;
static struct maker maker;
static struct failure failures[FAILURE_SLOTS];
static int next_failure;
static int too_hot;
static int last_verdict = -1;
static int64_t schedule_checked_ms = -SCHEDULE_CHECK_MS;
static int64_t searched_ms = -SEARCH_MS;
static int64_t next_sweep_ms;
static int64_t next_recording;
static int schedule_recording;
static pthread_mutex_t pictures_lock = PTHREAD_MUTEX_INITIALIZER;

static void *pictures_thread(void *argument);
static void check_once(void);
static struct pictures_inputs gather_inputs(void);
static void read_schedule(int64_t now_ms);
static int something_plays(void);
static int64_t free_bytes(void);
static int watched_needs_pictures(void);
static void act_on(enum pictures_verdict verdict);
static void start_for_watched(void);
static const struct ui_recording *find_in_library(const char *path);
static void start_for_idle(void);
static int find_unmade(struct target *out);
static int finished_recording(const struct ui_recording *recording, int64_t now);
static int complete(const char *path);
static int launch_locked(const struct target *target, int for_watched);
static void run_maker(const char *program, const struct target *target);
static void lower_priority(void);
static void close_inherited_files(void);
static int runner_path(char *out, size_t size);
static void stop_maker_locked(const char *reason);
static void reap_maker(void);
static int pictures_coming(void);
static void drop_damaged(const char *recording);
static int failure_count(const char *path);
static void note_failure_locked(const char *path);
static struct failure *find_failure(const char *path);
static void note_verdict(enum pictures_verdict verdict, const struct pictures_inputs *inputs);
static void sweep_when_due(void);
static void sweep(void);
static int kept_file(const char *name);
static int recording_file(const char *path, char out[PATH_TEXT]);
static int pictures_file(const char *path, char out[PATH_TEXT]);
static void pictures_name(const char *path, char out[NAME_DIGITS + sizeof FILE_ENDING]);

int recording_pictures_start(const struct recording_pictures_hooks *given) {
  hooks = *given;
  mkdir(RECORDING_PICTURES_DIRECTORY, 0700);
  chmod(RECORDING_PICTURES_DIRECTORY, 0700);
  next_sweep_ms = monotonic_ms() + SWEEP_FIRST_MS;
  const struct recording_pictures_source source = {pictures_coming, drop_damaged};
  if (recording_pictures_reader_start(&source)) return 1;
  pthread_t thread;
  if (pthread_create(&thread, NULL, pictures_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

void recording_pictures_watch(const struct ui_recording *recording, unsigned start_ms) {
  char recorded[PATH_TEXT];
  char pictures[PATH_TEXT];
  if (access(RECORDING_PICTURES_OFF_SWITCH, F_OK) == 0 ||
    recording_file(recording->path, recorded) || pictures_file(recording->path, pictures)) {
    recording_pictures_leave();
    return;
  }
  pthread_mutex_lock(&pictures_lock);
  if (maker.pid && strcmp(maker.target.path, recording->path)) stop_maker_locked("playing");
  snprintf(watched.path, sizeof watched.path, "%s", recording->path);
  snprintf(watched.uuid, sizeof watched.uuid, "%s", recording->uuid);
  watched.duration_seconds = recording->duration_seconds;
  watched.from_seconds = (int)(start_ms / 1000);
  watching = 1;
  watched_done = 0;
  pthread_mutex_unlock(&pictures_lock);
  recording_pictures_reader_open(recording->path, recorded, pictures, start_ms);
}

void recording_pictures_leave(void) {
  pthread_mutex_lock(&pictures_lock);
  watching = 0;
  stop_maker_locked("tv");
  pthread_mutex_unlock(&pictures_lock);
  recording_pictures_reader_close();
}

int recording_pictures_making_for_watched(void) {
  pthread_mutex_lock(&pictures_lock);
  const int making = maker.pid && !maker.stopped && maker.for_watched;
  pthread_mutex_unlock(&pictures_lock);
  return making;
}

void recording_pictures_release(const char *recording_path) {
  for (int waited = 0; waited < RELEASE_WAIT_MS; waited += RELEASE_POLL_MS) {
    pthread_mutex_lock(&pictures_lock);
    const int busy = maker.pid && !strcmp(maker.target.path, recording_path);
    if (busy) stop_maker_locked("deleted");
    pthread_mutex_unlock(&pictures_lock);
    if (!busy) return;
    usleep(RELEASE_POLL_MS * 1000);
  }
}

void recording_pictures_forget(const char *recording_path) {
  char path[PATH_TEXT];
  if (pictures_file(recording_path, path)) return;
  recording_pictures_release(recording_path);
  if (unlink(path) == 0) printf("FREETVBOXD PICTURES REMOVED PATH=%s\n", recording_path);
}

static void *pictures_thread(void *argument) {
  (void)argument;
  for (;;) {
    check_once();
    usleep(CHECK_MS * 1000);
  }
  return NULL;
}

static void check_once(void) {
  reap_maker();
  const struct pictures_inputs inputs = gather_inputs();
  const enum pictures_verdict verdict = pictures_decide(&inputs, &too_hot);
  note_verdict(verdict, &inputs);
  act_on(verdict);
  sweep_when_due();
}

static struct pictures_inputs gather_inputs(void) {
  struct pictures_inputs inputs = {0};
  inputs.switched_off = access(RECORDING_PICTURES_OFF_SWITCH, F_OK) == 0;
  if (inputs.switched_off) return inputs;
  read_schedule(monotonic_ms());
  inputs.now = time(NULL);
  inputs.recording_now = library_recordings_now() > 0 || schedule_recording ||
    !hooks.tuners_idle();
  inputs.next_recording_start = next_recording;
  inputs.celsius = sensors_box_celsius_now();
  inputs.free_bytes = free_bytes();
  inputs.watched_needs_pictures = watched_needs_pictures();
  inputs.playing = something_plays();
  inputs.standing_by = hooks.standing_by();
  inputs.idle_seconds = hooks.idle_seconds();
  inputs.ad_scan_working = ad_scan_working();
  return inputs;
}

static void read_schedule(int64_t now_ms) {
  if (now_ms - schedule_checked_ms < SCHEDULE_CHECK_MS) return;
  schedule_checked_ms = now_ms;
  schedule_copy(&schedule);
  const int64_t now = time(NULL);
  next_recording = 0;
  schedule_recording = 0;
  for (int i = 0; i < schedule.recording_count; i++) {
    const struct ui_scheduled *entry = &schedule.recordings[i];
    if (entry->recording_now) schedule_recording = 1;
    if (entry->stop && entry->stop <= now) continue;
    if (!next_recording || entry->start < next_recording) next_recording = entry->start;
  }
}

static int something_plays(void) {
  struct player_view view;
  player_read(&view);
  return view.watching_live || outside_stream_active() ||
    (view.state != UI_PLAYER_IDLE && view.state != UI_PLAYER_FAILED);
}

static int64_t free_bytes(void) {
  struct statvfs disk;
  if (statvfs(RECORDING_PICTURES_DIRECTORY, &disk)) return 0;
  return (int64_t)disk.f_bavail * (int64_t)disk.f_frsize;
}

static int watched_needs_pictures(void) {
  pthread_mutex_lock(&pictures_lock);
  const int undecided = watching && !watched_done;
  const struct target target = watched;
  pthread_mutex_unlock(&pictures_lock);
  if (!undecided) return 0;
  if (recording_state_gone(target.uuid)) return 0;
  const int needed = target.path[0] && target.duration_seconds > 0 &&
    failure_count(target.path) < FAILURE_LIMIT && !complete(target.path);
  if (needed) return 1;
  pthread_mutex_lock(&pictures_lock);
  if (!strcmp(watched.path, target.path)) watched_done = 1;
  pthread_mutex_unlock(&pictures_lock);
  return 0;
}

static void act_on(enum pictures_verdict verdict) {
  pthread_mutex_lock(&pictures_lock);
  const int running = maker.pid && !maker.stopped;
  const int misplaced = running && verdict == PICTURES_RUN_WATCHED &&
    strcmp(maker.target.path, watched.path);
  const int gone = running && recording_state_gone(maker.target.uuid);
  if (running && verdict != PICTURES_RUN_WATCHED && verdict != PICTURES_RUN_IDLE) {
    stop_maker_locked(pictures_verdict_name(verdict));
  } else if (misplaced || gone) {
    stop_maker_locked(gone ? "deleted" : "playing");
  }
  const int free_to_start = !maker.pid;
  pthread_mutex_unlock(&pictures_lock);
  if (free_to_start && verdict == PICTURES_RUN_WATCHED) start_for_watched();
  if (free_to_start && verdict == PICTURES_RUN_IDLE) start_for_idle();
}

static void start_for_watched(void) {
  library_copy(&library);
  pthread_mutex_lock(&pictures_lock);
  const struct ui_recording *recording = watching ? find_in_library(watched.path) : NULL;
  if (recording) watched.duration_seconds = recording->duration_seconds;
  const int unfinished = recording && !finished_recording(recording, time(NULL));
  if (watching && !unfinished) launch_locked(&watched, 1);
  pthread_mutex_unlock(&pictures_lock);
}

static const struct ui_recording *find_in_library(const char *path) {
  for (int i = 0; i < library.recording_count; i++) {
    if (!strcmp(library.recordings[i].path, path)) return &library.recordings[i];
  }
  return NULL;
}

static void start_for_idle(void) {
  const int64_t now = monotonic_ms();
  if (now - searched_ms < SEARCH_MS) return;
  struct target target;
  if (find_unmade(&target)) {
    searched_ms = now;
    return;
  }
  pthread_mutex_lock(&pictures_lock);
  if (!watching) launch_locked(&target, 0);
  pthread_mutex_unlock(&pictures_lock);
}

static int find_unmade(struct target *out) {
  const int64_t now = time(NULL);
  const struct ui_recording *newest = NULL;
  library_copy(&library);
  for (int i = 0; i < library.recording_count; i++) {
    const struct ui_recording *recording = &library.recordings[i];
    if (newest && recording->stop_time <= newest->stop_time) continue;
    if (!finished_recording(recording, now) || recording_state_gone(recording->uuid)) continue;
    if (failure_count(recording->path) >= FAILURE_LIMIT || complete(recording->path)) continue;
    newest = recording;
  }
  if (!newest) return 1;
  memset(out, 0, sizeof *out);
  snprintf(out->path, sizeof out->path, "%s", newest->path);
  snprintf(out->uuid, sizeof out->uuid, "%s", newest->uuid);
  out->duration_seconds = newest->duration_seconds;
  return 0;
}

static int finished_recording(const struct ui_recording *recording, int64_t now) {
  char path[PATH_TEXT];
  return !recording->recording_now && recording->duration_seconds > 0 &&
    recording->stop_time <= now - FINISHED_GRACE_SECONDS &&
    !recording_file(recording->path, path) && access(path, R_OK) == 0;
}

static int complete(const char *path) {
  char recorded[PATH_TEXT];
  char pictures[PATH_TEXT];
  if (recording_file(path, recorded) || pictures_file(path, pictures)) return 0;
  const int fd = open(pictures, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return 0;
  struct pictures_header header;
  const int readable = !pictures_file_read_header(fd, &header);
  close(fd);
  if (!readable || !header.complete) return 0;
  const int recording = large_file_open(recorded);
  if (recording < 0) return 0;
  const uint64_t size = large_file_size(recording);
  close(recording);
  return header.recording_size == size;
}

static int launch_locked(const struct target *target, int for_watched) {
  char program[PATH_MAX];
  if (maker.pid || runner_path(program, sizeof program)) return 1;
  const pid_t child = fork();
  if (child < 0) return 1;
  if (child == 0) run_maker(program, target);
  maker = (struct maker){child, 0, for_watched, monotonic_ms(), 0, *target};
  printf("FREETVBOXD PICTURES STARTED PID=%d FOR=%s FROM_S=%d PATH=%s\n", (int)child,
    for_watched ? "watched" : "idle", target->from_seconds, target->path);
  return 0;
}

static void run_maker(const char *program, const struct target *target) {
  char recorded[PATH_TEXT];
  char pictures[PATH_TEXT];
  char duration[16];
  char from[16];
  if (recording_file(target->path, recorded) || pictures_file(target->path, pictures)) _exit(126);
  snprintf(duration, sizeof duration, "%d", target->duration_seconds);
  snprintf(from, sizeof from, "%d", target->from_seconds);
  lower_priority();
  child_limits_expendable(CHILD_LIMITS_PICTURE_MAKER_BYTES);
  const int nothing = open("/dev/null", O_RDWR);
  if (nothing < 0) _exit(126);
  dup2(nothing, 0);
  dup2(nothing, 2);
  close_inherited_files();
  execl(program, RUNNER_NAME, MAKE_FLAG, recorded, pictures, duration, from, (char *)NULL);
  _exit(127);
}

#ifdef __linux__
static void lower_priority(void) {
  setpriority(PRIO_PROCESS, 0, MAKER_NICE);
  syscall(SYS_ioprio_set, IOPRIO_WHO_PROCESS, 0, IOPRIO_CLASS_IDLE << IOPRIO_CLASS_SHIFT);
  prctl(PR_SET_PDEATHSIG, SIGKILL);
}
#else
static void lower_priority(void) {
  setpriority(PRIO_PROCESS, 0, MAKER_NICE);
}
#endif

static void close_inherited_files(void) {
  for (int fd = FIRST_INHERITED_FILE; fd < INHERITED_FILE_LIMIT; fd++) close(fd);
}

#ifdef RECORDING_PICTURES_RUNNER
static int runner_path(char *out, size_t size) {
  snprintf(out, size, "%s", RECORDING_PICTURES_RUNNER);
  return access(out, X_OK) != 0;
}
#else
static int runner_path(char *out, size_t size) {
  char self[PATH_MAX];
  const ssize_t length = readlink("/proc/self/exe", self, sizeof self - 1);
  if (length <= 0) return 1;
  self[length] = 0;
  char *slash = strrchr(self, '/');
  if (!slash) return 1;
  *slash = 0;
  const int written = snprintf(out, size, "%s/%s", self, RUNNER_NAME);
  return written < 0 || (size_t)written >= size || access(out, X_OK) != 0;
}
#endif

static void stop_maker_locked(const char *reason) {
  if (!maker.pid || maker.stopped) return;
  kill(maker.pid, SIGTERM);
  maker.stopped = 1;
  maker.stopped_ms = monotonic_ms();
  printf("FREETVBOXD PICTURES STOPPED FOR=%s PATH=%s\n", reason, maker.target.path);
}

static void reap_maker(void) {
  pthread_mutex_lock(&pictures_lock);
  int status = 0;
  const pid_t reaped = maker.pid ? waitpid(maker.pid, &status, WNOHANG) : 0;
  const int stuck = !reaped && maker.stopped && monotonic_ms() - maker.stopped_ms >= STOP_WAIT_MS;
  if (stuck) kill(maker.pid, SIGKILL);
  if (reaped != 0) {
    const int succeeded = reaped == maker.pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    if (!succeeded && !maker.stopped) note_failure_locked(maker.target.path);
    if (!maker.stopped) {
      printf("FREETVBOXD PICTURES %s STATUS=%d MS=%lld PATH=%s\n", succeeded ? "DONE" : "FAILED",
        status, (long long)(monotonic_ms() - maker.started_ms), maker.target.path);
    }
    memset(&maker, 0, sizeof maker);
  }
  pthread_mutex_unlock(&pictures_lock);
}

static int pictures_coming(void) {
  pthread_mutex_lock(&pictures_lock);
  const int coming = watching && !watched_done && last_verdict > PICTURES_WAIT_DISK;
  pthread_mutex_unlock(&pictures_lock);
  return coming;
}

static void drop_damaged(const char *recording) {
  recording_pictures_forget(recording);
  pthread_mutex_lock(&pictures_lock);
  note_failure_locked(recording);
  if (!strcmp(watched.path, recording)) watched_done = 0;
  pthread_mutex_unlock(&pictures_lock);
}

static int failure_count(const char *path) {
  pthread_mutex_lock(&pictures_lock);
  const struct failure *failure = find_failure(path);
  const int count = failure ? failure->count : 0;
  pthread_mutex_unlock(&pictures_lock);
  return count;
}

static void note_failure_locked(const char *path) {
  struct failure *failure = find_failure(path);
  if (!failure) {
    failure = &failures[next_failure];
    next_failure = (next_failure + 1) % FAILURE_SLOTS;
    snprintf(failure->path, sizeof failure->path, "%s", path);
    failure->count = 0;
  }
  failure->count++;
}

static struct failure *find_failure(const char *path) {
  for (int i = 0; i < FAILURE_SLOTS; i++) {
    if (failures[i].path[0] && !strcmp(failures[i].path, path)) return &failures[i];
  }
  return NULL;
}

static void note_verdict(enum pictures_verdict verdict, const struct pictures_inputs *inputs) {
  pthread_mutex_lock(&pictures_lock);
  const int changed = (int)verdict != last_verdict;
  last_verdict = (int)verdict;
  pthread_mutex_unlock(&pictures_lock);
  if (!changed) return;
  printf("FREETVBOXD PICTURES STATE=%s CELSIUS=%d FREE_MB=%lld IDLE_S=%d\n",
    pictures_verdict_name(verdict), inputs->celsius,
    (long long)(inputs->free_bytes / (1024 * 1024)), inputs->idle_seconds);
}

static void sweep_when_due(void) {
  const int64_t now = monotonic_ms();
  if (now < next_sweep_ms) return;
  next_sweep_ms = now + SWEEP_MS;
  sweep();
}

static void sweep(void) {
  struct folder_reader *folder = folder_open(RECORDING_PICTURES_DIRECTORY);
  if (!folder) return;
  int removed = 0;
  for (struct folder_entry entry; folder_next(folder, &entry) > 0;) {
    if (entry.name[0] == '.' || kept_file(entry.name)) continue;
    removed += unlinkat(folder_descriptor(folder), entry.name, 0) == 0;
  }
  folder_close(folder);
  if (removed) printf("FREETVBOXD PICTURES SWEPT REMOVED=%d\n", removed);
}

static int kept_file(const char *name) {
  char path[PATH_TEXT];
  char recorded[PATH_TEXT];
  char right_name[NAME_DIGITS + sizeof FILE_ENDING];
  snprintf(path, sizeof path, "%s/%s", RECORDING_PICTURES_DIRECTORY, name);
  pthread_mutex_lock(&pictures_lock);
  const int being_made = maker.pid != 0;
  if (being_made) pictures_name(maker.target.path, right_name);
  pthread_mutex_unlock(&pictures_lock);
  if (being_made && !strcmp(name, right_name)) return 1;
  const int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return 0;
  struct pictures_header header;
  const int readable = !pictures_file_read_header(fd, &header);
  close(fd);
  const size_t root_length = strlen(RECORDING_PICTURES_ROOT);
  if (!readable || strncmp(header.recording, RECORDING_PICTURES_ROOT, root_length)) return 0;
  if (recording_file(header.recording + root_length, recorded)) return 0;
  pictures_name(header.recording + root_length, right_name);
  if (strcmp(name, right_name)) return 0;
  return access(recorded, F_OK) == 0 || errno != ENOENT;
}

static int recording_file(const char *path, char out[PATH_TEXT]) {
  const int written = snprintf(out, PATH_TEXT, "%s%s", RECORDING_PICTURES_ROOT, path);
  return path[0] != '/' || written < 0 || written >= PICTURES_PATH_LIMIT;
}

static int pictures_file(const char *path, char out[PATH_TEXT]) {
  char name[NAME_DIGITS + sizeof FILE_ENDING];
  if (path[0] != '/') return 1;
  pictures_name(path, name);
  snprintf(out, PATH_TEXT, "%s/%s", RECORDING_PICTURES_DIRECTORY, name);
  return 0;
}

static void pictures_name(const char *path, char out[NAME_DIGITS + sizeof FILE_ENDING]) {
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  char hex[2 * SHA256_BYTES + 1];
  sha256_start(&hash);
  sha256_add(&hash, path, strlen(path));
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  snprintf(out, NAME_DIGITS + sizeof FILE_ENDING, "%.*s%s", NAME_DIGITS, hex, FILE_ENDING);
}
