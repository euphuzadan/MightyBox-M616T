#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <unistd.h>
#include "ad_breaks.h"
#include "cjson/cJSON.h"
#include "disk_flush.h"
#include "durable_file.h"
#include "folder_reader.h"
#include "large_file.h"
#include "directory_names.h"
#include "open_files.h"
#include "recorded_length.h"
#include "recording_state.h"
#include "split_recordings.h"
#include "tvh.h"

#define RECORDER_LOG "/alpine/var/lib/tvheadend/dvr/log"
#define RECORDINGS_ROOT "/alpine"
#define ENTRY_BYTES_LIMIT (256 * 1024)
#define PACKET_BYTES 188
#define PACKET_START 0x47
#define BLOCK_BYTES (PACKET_BYTES * 4096)
#define TRIM_PACKET_LIMIT (1024 * 1024)
#define PENDING_LIMIT 32
#ifndef PROC_ROOT
#define PROC_ROOT "/proc"
#endif
#ifndef SPARE_BYTES
#define SPARE_BYTES (8LL * 1024 * 1024 * 1024)
#define BLOCK_PAUSE_US 40000
#define FIRST_LOOK_SECONDS 120
#define LOOK_SECONDS 60
#define LOOK_AFTER_ERROR_SECONDS 600
#endif
#define FLUSH_EVERY_BLOCKS 32
#define LONGEST_ADDED_SECONDS (12 * 3600)
#define IOPRIO_WHO_PROCESS 1
#define IOPRIO_CLASS_IDLE 3
#define IOPRIO_CLASS_SHIFT 13

static char data[PATH_MAX];
static int (*restarting)(void);
static char pending[PENDING_LIMIT][NAME_MAX + 1];
static int pending_count;
static int64_t looked_until;

static void *join_when_finished(void *unused);
static int find_changed_entries(void);
static void add_pending(const char *name);
static void join_pending(void);
static int join_one(const char *name);
static int is_finished(const struct split_recording *split);
static char *read_entry(const char *name);
static int add_part(const char *path, struct split_recording *out);
static int in_use(const struct split_recording *split);
static int64_t bytes_needed(const struct split_recording *split);
static int has_room(const char *folder, int64_t bytes);
static int copy_parts(const struct split_recording *split, const char *joining);
static int append_part(int target, const char *path, int is_last, int *blocks);
static int64_t whole_bytes(int source, int is_last);
static int write_all(int target, const unsigned char *bytes, size_t size);
static int open_to_write(const char *path);
static int write_journal(const struct split_recording *split, const char *journal);
static int remove_listed_parts(const char *journal);
static void remove_side_file(const char *part);
static void set_time_of(const char *path, int64_t seconds);
static void join_path(char *out, const char *folder, const char *name);
static void lower_disk_priority(void);
#ifndef __linux__
static int fdatasync(int file);
#endif
static const char *result_name(enum split_join result);

void split_recordings_start(const char *data_directory, int (*restart_expected)(void)) {
  snprintf(data, sizeof data, "%s", data_directory);
  restarting = restart_expected;
  pthread_t thread;
  if (!pthread_create(&thread, NULL, join_when_finished, NULL)) pthread_detach(thread);
}

int split_recording_read(const char *entry, const char *recordings_root,
  struct split_recording *out) {
  memset(out, 0, sizeof *out);
  cJSON *root = cJSON_Parse(entry);
  const cJSON *file;
  cJSON_ArrayForEach(file, cJSON_GetObjectItem(root, "files")) {
    const cJSON *name = cJSON_GetObjectItem(file, "filename");
    char path[SPLIT_PATH];
    if (!cJSON_IsString(name) || name->valuestring[0] != '/') continue;
    const int length = snprintf(path, sizeof path, "%s%s", recordings_root, name->valuestring);
    if (length < 0 || (size_t)length >= sizeof path || add_part(path, out)) {
      out->count = 0;
      break;
    }
  }
  cJSON_Delete(root);
  return out->count > 1;
}

enum split_join split_recording_join(const struct split_recording *split,
  const char *data_directory, int64_t *added_ms) {
  char joining[PATH_MAX];
  char journal[PATH_MAX];
  join_path(joining, data_directory, SPLIT_JOINING_FILE);
  join_path(journal, data_directory, SPLIT_JOURNAL_FILE);
  const char *last = split->parts[split->count - 1];
  const int whole = recorded_length_between(split->parts[0], last);
  const int before = recorded_length_between(last, last);
  if (before <= 0 || whole < before || whole - before > LONGEST_ADDED_SECONDS) {
    return SPLIT_CLOCKS_DIFFER;
  }
  if (in_use(split)) return SPLIT_IN_USE;
  if (!has_room(data_directory, bytes_needed(split))) return SPLIT_NO_ROOM;
  const int64_t recorded_at = large_file_modified(last);
  if (copy_parts(split, joining)) {
    unlink(joining);
    return SPLIT_FAILED;
  }
  if (in_use(split)) {
    unlink(joining);
    return SPLIT_IN_USE;
  }
  if (write_journal(split, journal) || rename(joining, last)) {
    unlink(joining);
    unlink(journal);
    return SPLIT_FAILED;
  }
  disk_flush(last);
  set_time_of(last, recorded_at);
  remove_side_file(last);
  *added_ms = (int64_t)(whole - before) * 1000;
  return split_recordings_settle(data_directory) ? SPLIT_FAILED : SPLIT_JOINED;
}

int split_recordings_settle(const char *data_directory) {
  char joining[PATH_MAX];
  char journal[PATH_MAX];
  join_path(joining, data_directory, SPLIT_JOINING_FILE);
  join_path(journal, data_directory, SPLIT_JOURNAL_FILE);
  if (!access(joining, F_OK)) {
    if (unlink(journal) && errno != ENOENT) return -1;
    disk_flush(joining);
    return unlink(joining);
  }
  if (access(journal, F_OK)) return 0;
  if (remove_listed_parts(journal)) return -1;
  disk_flush(journal);
  return unlink(journal);
}

static void *join_when_finished(void *unused) {
  (void)unused;
  lower_disk_priority();
  sleep(FIRST_LOOK_SECONDS);
  while (split_recordings_settle(data)) sleep(LOOK_SECONDS);
  for (;;) {
    const int unread = find_changed_entries();
    if (pending_count && !(restarting && restarting())) join_pending();
    sleep(unread ? LOOK_AFTER_ERROR_SECONDS : LOOK_SECONDS);
  }
  return NULL;
}

static int find_changed_entries(void) {
  char folder[PATH_MAX];
  snprintf(folder, sizeof folder, "%s" RECORDER_LOG, data);
  struct folder_reader *entries = folder_open(folder);
  if (!entries) return 0;
  int64_t newest = looked_until;
  struct folder_entry entry;
  int found;
  while ((found = folder_next(entries, &entry)) > 0) {
    if (entry.name[0] == '.') continue;
    char path[PATH_MAX];
    join_path(path, folder, entry.name);
    const int64_t changed = large_file_modified(path);
    if (changed < looked_until) continue;
    if (changed > newest) newest = changed;
    add_pending(entry.name);
  }
  folder_close(entries);
  if (found) return -1;
  looked_until = newest;
  return 0;
}

static void add_pending(const char *name) {
  for (int i = 0; i < pending_count; i++) if (!strcmp(pending[i], name)) return;
  char *text = read_entry(name);
  struct split_recording split;
  char root[PATH_MAX];
  snprintf(root, sizeof root, "%s" RECORDINGS_ROOT, data);
  const int in_parts = text && split_recording_read(text, root, &split);
  free(text);
  if (!in_parts || pending_count == PENDING_LIMIT) return;
  snprintf(pending[pending_count++], sizeof pending[0], "%s", name);
  printf("FREETVBOXD SPLIT_RECORDING FOUND UUID=%s PARTS=%d\n", name, split.count);
}

static void join_pending(void) {
  int kept = 0;
  for (int i = 0; i < pending_count; i++) {
    if (!join_one(pending[i])) continue;
    if (kept != i) memcpy(pending[kept], pending[i], sizeof pending[0]);
    kept++;
  }
  pending_count = kept;
}

static int join_one(const char *name) {
  char *text = read_entry(name);
  struct split_recording split;
  char root[PATH_MAX];
  snprintf(root, sizeof root, "%s" RECORDINGS_ROOT, data);
  const int in_parts = text && split_recording_read(text, root, &split);
  free(text);
  if (!in_parts) return 0;
  snprintf(split.uuid, sizeof split.uuid, "%s", name);
  if (!is_finished(&split)) return 1;
  int64_t added_ms = 0;
  const enum split_join result = split_recording_join(&split, data, &added_ms);
  if (result == SPLIT_IN_USE || result == SPLIT_NO_ROOM) return 1;
  printf("FREETVBOXD SPLIT_RECORDING UUID=%s PARTS=%d RESULT=%s ADDED_MS=%lld\n", name,
    split.count, result_name(result), (long long)added_ms);
  if (result == SPLIT_JOINED) recording_state_shift(name, (unsigned)added_ms);
  return result == SPLIT_FAILED;
}

static int is_finished(const struct split_recording *split) {
  struct tvh_finished finished;
  if (tvh_find_finished(split->uuid, &finished) != TVH_FOUND) return 0;
  const char *last = split->parts[split->count - 1];
  const size_t length = strlen(last);
  const size_t shown = strlen(finished.path);
  return shown && shown < length && !strcmp(last + length - shown, finished.path);
}

static char *read_entry(const char *name) {
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s" RECORDER_LOG "/%s", data, name);
  FILE *file = fopen(path, "r");
  if (!file) return NULL;
  char *text = malloc(ENTRY_BYTES_LIMIT);
  const size_t used = text ? fread(text, 1, ENTRY_BYTES_LIMIT - 1, file) : 0;
  fclose(file);
  if (text) text[used] = 0;
  return text;
}

static int add_part(const char *path, struct split_recording *out) {
  if (access(path, F_OK)) return errno != ENOENT;
  for (int i = 0; i < out->count; i++) if (!strcmp(out->parts[i], path)) return 1;
  if (strchr(path, '\n') || out->count == SPLIT_PART_LIMIT) return 1;
  memcpy(out->parts[out->count++], path, strlen(path) + 1);
  return 0;
}

static int in_use(const struct split_recording *split) {
  for (int i = 0; i < split->count; i++) {
    if (open_files_any(PROC_ROOT, split->parts[i])) return 1;
  }
  return 0;
}

static int64_t bytes_needed(const struct split_recording *split) {
  int64_t bytes = 0;
  for (int i = 0; i < split->count; i++) {
    const int part = large_file_open(split->parts[i]);
    if (part < 0) return INT64_MAX - SPARE_BYTES;
    bytes += (int64_t)large_file_size(part);
    close(part);
  }
  return bytes;
}

static int has_room(const char *folder, int64_t bytes) {
  struct statvfs disk;
  if (statvfs(folder, &disk)) return 0;
  return (int64_t)disk.f_bavail * (int64_t)disk.f_frsize >= bytes + SPARE_BYTES;
}

static int copy_parts(const struct split_recording *split, const char *joining) {
  const int target = open_to_write(joining);
  if (target < 0) return -1;
  int failed = 0;
  int blocks = 0;
  for (int i = 0; !failed && i < split->count; i++) {
    failed = append_part(target, split->parts[i], i == split->count - 1, &blocks);
  }
  if (!failed && disk_flush_open(target)) failed = -1;
  if (close(target)) failed = -1;
  return failed;
}

static int append_part(int target, const char *path, int is_last, int *blocks) {
  const int source = large_file_open(path);
  if (source < 0) return -1;
  unsigned char *block = malloc(BLOCK_BYTES);
  int64_t left = whole_bytes(source, is_last);
  int failed = !block || left < 0 || large_file_seek(source, 0);
  while (!failed && left > 0) {
    const size_t wanted = left < BLOCK_BYTES ? (size_t)left : BLOCK_BYTES;
    const ssize_t got = read(source, block, wanted);
    if (got < 0 && errno == EINTR) continue;
    failed = got <= 0 || write_all(target, block, (size_t)got);
    left -= got > 0 ? got : 0;
    if (++*blocks % FLUSH_EVERY_BLOCKS == 0 && fdatasync(target)) failed = 1;
    if (restarting && restarting()) failed = 1;
    usleep(BLOCK_PAUSE_US);
  }
  free(block);
  close(source);
  return failed ? -1 : 0;
}

static int64_t whole_bytes(int source, int is_last) {
  const int64_t size = (int64_t)large_file_size(source);
  if (is_last) return size;
  int64_t whole = size - size % PACKET_BYTES;
  for (int tried = 0; whole > 0 && tried < TRIM_PACKET_LIMIT; tried++) {
    unsigned char start = 0;
    if (large_file_seek(source, (uint64_t)(whole - PACKET_BYTES)) || read(source, &start, 1) != 1) {
      return -1;
    }
    if (start == PACKET_START) return whole;
    whole -= PACKET_BYTES;
  }
  return whole > 0 ? -1 : 0;
}

static int write_all(int target, const unsigned char *bytes, size_t size) {
  while (size) {
    const ssize_t written = write(target, bytes, size);
    if (written < 0 && errno == EINTR) continue;
    if (written <= 0) return -1;
    bytes += written;
    size -= (size_t)written;
  }
  return 0;
}

static int write_journal(const struct split_recording *split, const char *journal) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(journal, temporary, sizeof temporary);
  if (!file) return -1;
  for (int i = 0; i < split->count - 1; i++) fprintf(file, "%s\n", split->parts[i]);
  return durable_file_commit(file, temporary, journal);
}

static int remove_listed_parts(const char *journal) {
  FILE *file = fopen(journal, "r");
  if (!file) return -1;
  char part[SPLIT_PATH + 1];
  int failed = 0;
  while (fgets(part, sizeof part, file)) {
    part[strcspn(part, "\n")] = 0;
    if (!part[0]) continue;
    remove_side_file(part);
    if (unlink(part) && errno != ENOENT) failed = -1;
  }
  if (ferror(file)) failed = -1;
  fclose(file);
  return failed;
}

static void remove_side_file(const char *part) {
  char breaks[PATH_MAX];
  if (!ad_breaks_edl_path(part, breaks, sizeof breaks)) unlink(breaks);
}

static void set_time_of(const char *path, int64_t seconds) {
  if (seconds <= 0) return;
  const struct timeval times[2] = {{(time_t)seconds, 0}, {(time_t)seconds, 0}};
  utimes(path, times);
}

static void join_path(char *out, const char *folder, const char *name) {
  snprintf(out, PATH_MAX, "%s/%s", folder, name);
}

#ifndef __linux__
static int fdatasync(int file) {
  return fsync(file);
}
#endif

#ifdef __linux__
static int open_to_write(const char *path) {
  return open(path, O_WRONLY | O_CREAT | O_TRUNC | O_LARGEFILE | O_CLOEXEC, 0664);
}

static void lower_disk_priority(void) {
  syscall(SYS_ioprio_set, IOPRIO_WHO_PROCESS, 0, IOPRIO_CLASS_IDLE << IOPRIO_CLASS_SHIFT);
}
#else
static int open_to_write(const char *path) {
  return open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0664);
}

static void lower_disk_priority(void) {
}
#endif

static const char *result_name(enum split_join result) {
  static const char *const names[] = {"joined", "in_use", "no_room", "clocks_differ", "failed"};
  return names[result];
}
