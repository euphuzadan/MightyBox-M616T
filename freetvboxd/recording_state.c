#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "ad_scan.h"
#include "cjson/cJSON.h"
#include "deleted_recordings.h"
#include "durable_file.h"
#include "recording_pictures.h"
#include "recording_pins.h"
#include "recording_state.h"
#include "tvh.h"
#include "watch_progress.h"
#include "open_files.h"
#include "saved_clock.h"

#define PROGRESS_LIMIT 2000
#define MARK_LIMIT 64
#define JOB_LIMIT 64
#define KEY_TEXT (UI_LONG_TEXT * 2)
#define PATH_TEXT 256
#define ALPINE_ROOT "/tmp/sda1/freetvbox/alpine"
#define PROTECT_PROBLEM "The lock did not save. Try again"

enum job_kind { JOB_STOP, JOB_PROTECT, JOB_UNPROTECT };

struct progress {
  char key[KEY_TEXT];
  unsigned position_ms;
  int watched;
  int64_t watched_at;
  int64_t played_at;
};

struct protect_mark {
  char uuid[UI_TEXT];
  int protected;
  int done;
};

struct job {
  enum job_kind kind;
  char uuid[UI_TEXT];
};

typedef void (*write_list)(const struct deleted_recordings *list, FILE *file);

static struct progress progress[PROGRESS_LIMIT];
static int progress_count;
static struct deleted_recordings deleted;
static int deleted_dirty;
static struct recording_pins pins;
static int pins_dirty;
static int started;
static unsigned refusals;
static struct protect_mark marks[MARK_LIMIT];
static int mark_count;
static char problem[UI_LONG_TEXT];
static struct job jobs[JOB_LIMIT];
static int job_count;
static int dirty;
static unsigned generation;
static struct recording_state_files files;
static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t deleted_file_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t state_wake = PTHREAD_COND_INITIALIZER;
static pthread_cond_t purge_wake = PTHREAD_COND_INITIALIZER;

static void *worker_thread(void *argument);
static void load(void);
static void save(void);
static void run_job(const struct job *job);
static struct progress *find_progress(const char *key);
static struct progress *claim_progress(const char *key);
static void forget_progress(const char *key);
static void *purge_thread(void *argument);
static enum purge_result purge(const struct deleted_recording *entry);
static const char *purge_word(enum purge_result result);
static void load_deleted(void);
static void save_deleted(void);
static int write_deleted(const char *path, write_list write,
  const struct deleted_recordings *list);
static void load_pins(void);
static void save_pins(void);
static void pins_changed(void);
static void deleted_changed(void);
static int queue_purge(const char *uuid, const char *path, enum purge_origin origin);
static void apply_protect_mark(struct ui_recording *recording);
static struct protect_mark *find_mark(const char *uuid);
static void forget_mark(const char *uuid);
static void run_protect_job(const struct job *job);
static int still_deletable(const struct deleted_recording *entry,
  const struct tvh_finished *recording);
static const char *job_name(enum job_kind kind);
static int queue_job(enum job_kind kind, const char *uuid);
static void changed(void);
static void set_watched(struct progress *entry, int watched);
static void date_watched(struct progress *entry);
static int64_t clock_now(void);

int recording_state_start(const struct recording_state_files *paths) {
  files = *paths;
  load();
  load_deleted();
  load_pins();
  pthread_t worker;
  pthread_t purger;
  if (pthread_create(&worker, NULL, worker_thread, NULL)) return 1;
  pthread_detach(worker);
  if (pthread_create(&purger, NULL, purge_thread, NULL)) return 1;
  pthread_detach(purger);
  pthread_mutex_lock(&state_lock);
  started = 1;
  pthread_mutex_unlock(&state_lock);
  return 0;
}

unsigned recording_state_generation(void) {
  pthread_mutex_lock(&state_lock);
  const unsigned current = generation;
  pthread_mutex_unlock(&state_lock);
  return current;
}

int recording_state_apply(struct ui_recording *recordings, int count,
  struct ui_recording *deleted_out, int *deleted_count) {
  pthread_mutex_lock(&state_lock);
  if (deleted_recordings_date(&deleted, clock_now())) deleted_changed();
  int kept = 0;
  int moved = 0;
  char key[KEY_TEXT];
  deleted_recordings_look_again(&deleted);
  for (int i = 0; i < count; i++) {
    struct ui_recording *recording = &recordings[i];
    struct deleted_recording *gone = deleted_recordings_find(&deleted, recording->uuid);
    if (gone) gone->seen = 1;
    if (gone && gone->stage != DELETED_KEPT) continue;
    apply_protect_mark(recording);
    recording_state_key(recording, key, sizeof key);
    struct progress *saved = find_progress(key);
    if (saved) date_watched(saved);
    recording->position_seconds = saved ? (int)(saved->position_ms / 1000) : 0;
    recording->watched = saved ? saved->watched : 0;
    recording->watched_at = saved && saved->watched ? saved->watched_at : 0;
    recording->played_at = saved ? saved->played_at : 0;
    recording->pinned = recording_pins_has_recording(&pins, recording->uuid);
    recording->series_pinned = recording_pins_has_series(&pins, recording->title);
    recording->deleted_at = gone ? gone->deleted_at : 0;
    if (gone) {
      deleted_out[moved++] = *recording;
      continue;
    }
    if (kept != i) recordings[kept] = *recording;
    kept++;
  }
  *deleted_count = moved;
  const int known = deleted.count;
  deleted_recordings_forget_removed(&deleted);
  if (deleted.count != known) deleted_changed();
  pthread_mutex_unlock(&state_lock);
  return kept;
}

void recording_state_key(const struct ui_recording *recording, char *out, size_t size) {
  snprintf(out, size, "%s", recording->uuid[0] ? recording->uuid : recording->path);
}

void recording_state_note(const char *key, unsigned position_ms, unsigned total_ms,
  int still_recording) {
  if (!key[0]) return;
  const enum watch_progress progress_now = watch_progress_of(position_ms, total_ms,
    still_recording);
  pthread_mutex_lock(&state_lock);
  struct progress *entry = claim_progress(key);
  if (clock_now()) entry->played_at = clock_now();
  if (progress_now == WATCH_PROGRESS_FINISHED) {
    set_watched(entry, 1);
    entry->position_ms = 0;
  } else if (progress_now == WATCH_PROGRESS_PART) {
    set_watched(entry, 0);
    entry->position_ms = position_ms;
  } else {
    entry->position_ms = 0;
  }
  changed();
  pthread_mutex_unlock(&state_lock);
}

void recording_state_shift(const char *key, unsigned added_ms) {
  pthread_mutex_lock(&state_lock);
  struct progress *entry = find_progress(key);
  const int started = entry && entry->position_ms;
  if (started) {
    entry->position_ms += added_ms;
    changed();
  }
  pthread_mutex_unlock(&state_lock);
}

void recording_state_mark(const char *key, int watched) {
  if (!key[0]) return;
  pthread_mutex_lock(&state_lock);
  struct progress *entry = claim_progress(key);
  set_watched(entry, watched);
  entry->position_ms = 0;
  changed();
  pthread_mutex_unlock(&state_lock);
}

int recording_state_move_to_deleted(const char *uuid, const char *path) {
  pthread_mutex_lock(&state_lock);
  const int moved = deleted_recordings_move(&deleted, uuid, path, clock_now());
  if (moved) deleted_changed();
  pthread_mutex_unlock(&state_lock);
  if (moved) printf("FREETVBOXD RECORDING MOVE_TO_DELETED UUID=%s\n", uuid);
  return moved;
}

int recording_state_restore(const char *uuid) {
  pthread_mutex_lock(&state_lock);
  const int restored = deleted_recordings_restore(&deleted, uuid);
  if (restored) deleted_changed();
  pthread_mutex_unlock(&state_lock);
  if (restored) printf("FREETVBOXD RECORDING RESTORE UUID=%s\n", uuid);
  return restored;
}

int recording_state_delete_now(const char *uuid, const char *path) {
  return queue_purge(uuid, path, PURGE_BY_VIEWER);
}

int recording_state_drop_old_episode(const char *uuid, const char *path, int keep_deleted) {
  return keep_deleted ? recording_state_move_to_deleted(uuid, path)
    : recording_state_delete_now(uuid, path);
}

int recording_state_auto_delete(const char *uuid, const char *path) {
  return queue_purge(uuid, path, PURGE_BY_BOX);
}

void recording_state_pin(const char *uuid, int pinned) {
  pthread_mutex_lock(&state_lock);
  recording_pins_set_recording(&pins, uuid, pinned);
  pins_changed();
  pthread_mutex_unlock(&state_lock);
}

void recording_state_pin_series(const char *title, int pinned) {
  pthread_mutex_lock(&state_lock);
  recording_pins_set_series(&pins, title, pinned);
  pins_changed();
  pthread_mutex_unlock(&state_lock);
}

int recording_state_gone(const char *uuid) {
  pthread_mutex_lock(&state_lock);
  const int gone = deleted_recordings_find(&deleted, uuid) != NULL;
  pthread_mutex_unlock(&state_lock);
  return gone;
}

int recording_state_kept_in_deleted(const char *uuid) {
  pthread_mutex_lock(&state_lock);
  const struct deleted_recording *entry = deleted_recordings_find(&deleted, uuid);
  const int kept = entry && entry->stage == DELETED_KEPT;
  pthread_mutex_unlock(&state_lock);
  return kept;
}

int recording_state_deleting(void) {
  pthread_mutex_lock(&state_lock);
  const int deleting = deleted_recordings_next_purge(&deleted) != NULL;
  pthread_mutex_unlock(&state_lock);
  return deleting;
}

unsigned recording_state_refusals(void) {
  pthread_mutex_lock(&state_lock);
  const unsigned current = refusals;
  pthread_mutex_unlock(&state_lock);
  return current;
}

char *recording_state_deleted_json(void) {
  pthread_mutex_lock(&state_lock);
  if (!started) {
    pthread_mutex_unlock(&state_lock);
    return NULL;
  }
  cJSON *root = cJSON_CreateObject();
  cJSON *list = cJSON_AddArrayToObject(root, "recordings");
  for (int i = 0; i < deleted.count; i++) {
    const struct deleted_recording *entry = &deleted.entries[i];
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "uuid", entry->uuid);
    cJSON_AddNumberToObject(item, "deleted_at", (double)entry->deleted_at);
    cJSON_AddBoolToObject(item, "restorable", entry->stage == DELETED_KEPT);
    cJSON_AddItemToArray(list, item);
  }
  pthread_mutex_unlock(&state_lock);
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  return text;
}

char *recording_state_watched_json(void) {
  pthread_mutex_lock(&state_lock);
  if (!started) {
    pthread_mutex_unlock(&state_lock);
    return NULL;
  }
  cJSON *root = cJSON_CreateObject();
  cJSON *list = cJSON_AddArrayToObject(root, "states");
  for (int i = 0; i < progress_count; i++) {
    const struct progress *entry = &progress[i];
    if (!entry->key[0] || entry->key[0] == '/') continue;
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "uuid", entry->key);
    cJSON_AddBoolToObject(item, "watched", entry->watched != 0);
    cJSON_AddNumberToObject(item, "position_seconds", (double)(entry->position_ms / 1000));
    cJSON_AddItemToArray(list, item);
  }
  pthread_mutex_unlock(&state_lock);
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  return text;
}

int recording_state_take_problem(char *out, size_t size) {
  pthread_mutex_lock(&state_lock);
  const int waiting = problem[0] != 0;
  if (waiting) snprintf(out, size, "%s", problem);
  problem[0] = 0;
  pthread_mutex_unlock(&state_lock);
  return waiting;
}

static int queue_purge(const char *uuid, const char *path, enum purge_origin origin) {
  pthread_mutex_lock(&state_lock);
  const int queued = deleted_recordings_purge(&deleted, uuid, path, origin);
  if (queued) deleted_changed();
  pthread_mutex_unlock(&state_lock);
  return queued;
}

void recording_state_stop(const char *uuid) {
  pthread_mutex_lock(&state_lock);
  if (uuid[0]) queue_job(JOB_STOP, uuid);
  pthread_mutex_unlock(&state_lock);
}

void recording_state_protect(const char *uuid, int protected) {
  pthread_mutex_lock(&state_lock);
  struct protect_mark *mark = find_mark(uuid);
  if (!mark && uuid[0] && mark_count < MARK_LIMIT) {
    mark = &marks[mark_count++];
    snprintf(mark->uuid, sizeof mark->uuid, "%s", uuid);
  }
  if (mark && queue_job(protected ? JOB_PROTECT : JOB_UNPROTECT, uuid)) {
    mark->protected = protected != 0;
    mark->done = 0;
    generation++;
  }
  pthread_mutex_unlock(&state_lock);
}

static void *worker_thread(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&state_lock);
    while (!dirty && !deleted_dirty && !pins_dirty && !job_count) {
      pthread_cond_wait(&state_wake, &state_lock);
    }
    struct job pending[JOB_LIMIT];
    const int pending_count = job_count;
    memcpy(pending, jobs, sizeof jobs[0] * (size_t)job_count);
    job_count = 0;
    const int save_wanted = dirty;
    const int deleted_save_wanted = deleted_dirty;
    const int pins_save_wanted = pins_dirty;
    pins_dirty = 0;
    dirty = 0;
    pthread_mutex_unlock(&state_lock);
    if (deleted_save_wanted) save_deleted();
    if (pins_save_wanted) save_pins();
    for (int i = 0; i < pending_count; i++) run_job(&pending[i]);
    if (save_wanted) save();
  }
  return NULL;
}

static void *purge_thread(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&state_lock);
    const struct deleted_recording *next = deleted_recordings_next_purge(&deleted);
    while (!next) {
      pthread_cond_wait(&purge_wake, &state_lock);
      next = deleted_recordings_next_purge(&deleted);
    }
    const struct deleted_recording entry = *next;
    pthread_mutex_unlock(&state_lock);
    save_deleted();
    const enum purge_result result = purge(&entry);
    printf("FREETVBOXD RECORDING %s UUID=%s RESULT=%s\n",
      entry.origin == PURGE_BY_BOX ? "AUTO_DELETE" : "DELETE", entry.uuid, purge_word(result));
    pthread_mutex_lock(&state_lock);
    deleted_recordings_note_purge(&deleted, entry.uuid, result);
    refusals += result == PURGE_REFUSED;
    if (result == PURGE_REMOVED && recording_pins_has_recording(&pins, entry.uuid)) {
      recording_pins_set_recording(&pins, entry.uuid, 0);
      pins_changed();
    }
    if (result == PURGE_REMOVED) forget_progress(entry.uuid);
    if (result != PURGE_NO_ANSWER) deleted_changed();
    pthread_mutex_unlock(&state_lock);
    sleep(DELETED_PURGE_GAP_SECONDS);
  }
  return NULL;
}

static enum purge_result purge(const struct deleted_recording *entry) {
  struct tvh_finished recording;
  const enum tvh_finding finding = tvh_find_finished(entry->uuid, &recording);
  if (finding == TVH_NO_ANSWER) return PURGE_NO_ANSWER;
  if (finding == TVH_NOT_FOUND) {
    return entry->tries + 1 < DELETED_PURGE_TRIES ? PURGE_FAILED : PURGE_REMOVED;
  }
  ad_scan_release(recording.path);
  recording_pictures_release(recording.path);
  if (entry->origin == PURGE_BY_BOX && !still_deletable(entry, &recording)) return PURGE_REFUSED;
  if (tvh_remove_recording(entry->uuid)) return PURGE_FAILED;
  if (recording.path[0]) {
    ad_scan_forget(recording.path);
    recording_pictures_forget(recording.path);
  }
  return PURGE_REMOVED;
}

static const char *purge_word(enum purge_result result) {
  if (result == PURGE_REMOVED) return "REMOVED";
  if (result == PURGE_REFUSED) return "REFUSED";
  return result == PURGE_FAILED ? "FAILED" : "NO_ANSWER";
}

static int still_deletable(const struct deleted_recording *entry,
  const struct tvh_finished *recording) {
  if (recording->protected) return 0;
  char host_path[PATH_TEXT * 2];
  snprintf(host_path, sizeof host_path, "%s%s", ALPINE_ROOT, entry->path);
  return !entry->path[0] || !open_files_any("/proc", host_path);
}

static void run_job(const struct job *job) {
  if (job->kind != JOB_STOP) {
    run_protect_job(job);
    return;
  }
  const int failed = tvh_stop_recording(job->uuid);
  printf("FREETVBOXD RECORDING %s UUID=%s RC=%d\n", job_name(job->kind), job->uuid, failed);
}

static void run_protect_job(const struct job *job) {
  const int protected = job->kind == JOB_PROTECT;
  const int failed = tvh_set_recording_protected(job->uuid, protected);
  printf("FREETVBOXD RECORDING %s UUID=%s RC=%d\n", job_name(job->kind), job->uuid, failed);
  pthread_mutex_lock(&state_lock);
  struct protect_mark *mark = find_mark(job->uuid);
  if (mark && mark->protected == protected) mark->done = 1;
  if (mark && failed) forget_mark(job->uuid);
  if (failed) snprintf(problem, sizeof problem, PROTECT_PROBLEM);
  if (failed) generation++;
  pthread_mutex_unlock(&state_lock);
}

static const char *job_name(enum job_kind kind) {
  if (kind == JOB_STOP) return "STOP";
  return kind == JOB_PROTECT ? "PROTECT" : "UNPROTECT";
}

static void load(void) {
  FILE *file = fopen(files.progress, "r");
  if (!file) return;
  char line[KEY_TEXT + 64];
  pthread_mutex_lock(&state_lock);
  while (progress_count < PROGRESS_LIMIT && fgets(line, sizeof line, file)) {
    char *position = strchr(line, '\t');
    char *watched = position ? strchr(position + 1, '\t') : NULL;
    if (!watched) continue;
    char *watched_at = strchr(watched + 1, '\t');
    char *played_at = watched_at ? strchr(watched_at + 1, '\t') : NULL;
    *position = 0;
    struct progress *entry = &progress[progress_count++];
    snprintf(entry->key, sizeof entry->key, "%s", line);
    entry->position_ms = (unsigned)strtoul(position + 1, NULL, 10);
    entry->watched = atoi(watched + 1) != 0;
    entry->watched_at = watched_at ? strtoll(watched_at + 1, NULL, 10) : 0;
    entry->played_at = played_at ? strtoll(played_at + 1, NULL, 10) : 0;
  }
  generation++;
  pthread_mutex_unlock(&state_lock);
  fclose(file);
}

static void save(void) {
  static struct progress snapshot[PROGRESS_LIMIT];
  pthread_mutex_lock(&state_lock);
  const int count = progress_count;
  memcpy(snapshot, progress, sizeof progress[0] * (size_t)count);
  pthread_mutex_unlock(&state_lock);
  char temporary[PATH_TEXT + 8];
  snprintf(temporary, sizeof temporary, "%s.tmp", files.progress);
  FILE *file = fopen(temporary, "w");
  if (!file) return;
  for (int i = 0; i < count; i++) {
    const struct progress *entry = &snapshot[i];
    if (!entry->position_ms && !entry->watched && !entry->played_at) continue;
    fprintf(file, "%s\t%u\t%d\t%lld\t%lld\n", entry->key, entry->position_ms, entry->watched,
      (long long)entry->watched_at, (long long)entry->played_at);
  }
  const int failed = fflush(file) != 0 || fsync(fileno(file)) != 0;
  if (fclose(file) || failed || rename(temporary, files.progress)) remove(temporary);
}

static void load_deleted(void) {
  FILE *file = fopen(files.deleted, "r");
  pthread_mutex_lock(&state_lock);
  if (file) deleted_recordings_read(&deleted, file);
  deleted_changed();
  pthread_mutex_unlock(&state_lock);
  if (file) fclose(file);
}

static void save_deleted(void) {
  static struct deleted_recordings snapshot;
  pthread_mutex_lock(&deleted_file_lock);
  pthread_mutex_lock(&state_lock);
  const int wanted = deleted_dirty;
  deleted_dirty = 0;
  if (wanted) snapshot = deleted;
  pthread_mutex_unlock(&state_lock);
  const int failed = wanted &&
    (write_deleted(files.deleted, deleted_recordings_write, &snapshot) |
      write_deleted(files.hidden_paths, deleted_recordings_write_paths, &snapshot));
  if (failed) printf("FREETVBOXD DELETED SAVE FAILED\n");
  pthread_mutex_unlock(&deleted_file_lock);
}

static int write_deleted(const char *path, write_list write,
  const struct deleted_recordings *list) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return 1;
  write(list, file);
  return durable_file_commit(file, temporary, path) != 0;
}

static void load_pins(void) {
  FILE *file = fopen(files.pins, "r");
  if (!file) return;
  pthread_mutex_lock(&state_lock);
  recording_pins_read(&pins, file);
  generation++;
  pthread_mutex_unlock(&state_lock);
  fclose(file);
}

static void save_pins(void) {
  static struct recording_pins snapshot;
  pthread_mutex_lock(&state_lock);
  snapshot = pins;
  pthread_mutex_unlock(&state_lock);
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(files.pins, temporary, sizeof temporary);
  if (file) recording_pins_write(&snapshot, file);
  if (!file || durable_file_commit(file, temporary, files.pins)) {
    printf("FREETVBOXD PINS SAVE FAILED\n");
  }
}

static void pins_changed(void) {
  pins_dirty = 1;
  generation++;
  pthread_cond_signal(&state_wake);
}

static void deleted_changed(void) {
  deleted_dirty = 1;
  generation++;
  pthread_cond_signal(&state_wake);
  pthread_cond_signal(&purge_wake);
}

static struct progress *find_progress(const char *key) {
  for (int i = 0; i < progress_count; i++) if (!strcmp(progress[i].key, key)) return &progress[i];
  return NULL;
}

static struct progress *claim_progress(const char *key) {
  struct progress *entry = find_progress(key);
  if (entry) return entry;
  if (progress_count == PROGRESS_LIMIT) {
    memmove(progress, progress + 1, sizeof progress[0] * (PROGRESS_LIMIT - 1));
    progress_count--;
  }
  entry = &progress[progress_count++];
  memset(entry, 0, sizeof *entry);
  snprintf(entry->key, sizeof entry->key, "%s", key);
  return entry;
}

static void forget_progress(const char *key) {
  struct progress *entry = find_progress(key);
  if (!entry) return;
  const int at = (int)(entry - progress);
  memmove(entry, entry + 1, sizeof progress[0] * (size_t)(progress_count - at - 1));
  progress_count--;
  changed();
}

static void apply_protect_mark(struct ui_recording *recording) {
  struct protect_mark *mark = find_mark(recording->uuid);
  if (!mark) return;
  if (mark->done && recording->protected == mark->protected) {
    forget_mark(recording->uuid);
    return;
  }
  recording->protected = mark->protected;
}

static struct protect_mark *find_mark(const char *uuid) {
  if (!uuid[0]) return NULL;
  for (int i = 0; i < mark_count; i++) if (!strcmp(marks[i].uuid, uuid)) return &marks[i];
  return NULL;
}

static void forget_mark(const char *uuid) {
  struct protect_mark *mark = find_mark(uuid);
  if (!mark) return;
  const int at = (int)(mark - marks);
  memmove(mark, mark + 1, sizeof marks[0] * (size_t)(mark_count - at - 1));
  mark_count--;
}

static int queue_job(enum job_kind kind, const char *uuid) {
  if (job_count == JOB_LIMIT) return 0;
  jobs[job_count].kind = kind;
  snprintf(jobs[job_count].uuid, sizeof jobs[0].uuid, "%s", uuid);
  job_count++;
  pthread_cond_signal(&state_wake);
  return 1;
}

static void set_watched(struct progress *entry, int watched) {
  if (watched && !entry->watched) entry->watched_at = clock_now();
  if (!watched) entry->watched_at = 0;
  entry->watched = watched;
}

static void date_watched(struct progress *entry) {
  if (!entry->watched || entry->watched_at > 0) return;
  entry->watched_at = clock_now();
  if (!entry->watched_at) return;
  dirty = 1;
  pthread_cond_signal(&state_wake);
}

static int64_t clock_now(void) {
  return saved_clock_synced() ? (int64_t)time(NULL) : 0;
}

static void changed(void) {
  dirty = 1;
  generation++;
  pthread_cond_signal(&state_wake);
}
