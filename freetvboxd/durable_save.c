#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "durable_file.h"
#include "durable_save.h"
#include "monotonic.h"

struct pending_save {
  char path[DURABLE_FILE_TEMPORARY_LIMIT];
  durable_save_fill fill;
  int64_t due_ms;
};

static struct pending_save pending[DURABLE_SAVE_SLOTS];
static pthread_mutex_t pending_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t pending_added = PTHREAD_COND_INITIALIZER;
static pthread_mutex_t write_lock = PTHREAD_MUTEX_INITIALIZER;
static int worker_running;
static int is_refused;

static void start_worker_once(void);
static void *save_when_due(void *argument);
static struct pending_save *slot_for(const char *path);
static int64_t earliest_due_ms(void);
static void write_due(int64_t cutoff_ms);
static int take_due(int64_t cutoff_ms, struct pending_save *taken);
static void write_now(const char *path, durable_save_fill fill);
static void note_failed_write(const char *path);
static void pause_ms(int64_t ms);

void durable_save_later(const char *path, durable_save_fill fill, int delay_ms) {
  if (strlen(path) >= DURABLE_FILE_TEMPORARY_LIMIT) return;
  pthread_mutex_lock(&pending_lock);
  start_worker_once();
  struct pending_save *slot = slot_for(path);
  if (slot) {
    snprintf(slot->path, sizeof slot->path, "%s", path);
    slot->fill = fill;
    slot->due_ms = monotonic_ms() + delay_ms;
    pthread_cond_signal(&pending_added);
  }
  pthread_mutex_unlock(&pending_lock);
  if (!slot) printf("FREETVBOXD DURABLE_SAVE NO_SLOT PATH=%s\n", path);
}

void durable_save_soon(void) {
  pthread_mutex_lock(&pending_lock);
  const int64_t now = monotonic_ms();
  for (int i = 0; i < DURABLE_SAVE_SLOTS; i++) {
    if (pending[i].fill && pending[i].due_ms > now) pending[i].due_ms = now;
  }
  pthread_cond_signal(&pending_added);
  pthread_mutex_unlock(&pending_lock);
}

void durable_save_refuse(void) {
  is_refused = 1;
}

void durable_save_flush(void) {
  write_due(INT64_MAX);
}

static void start_worker_once(void) {
  if (worker_running) return;
  pthread_t thread;
  worker_running = pthread_create(&thread, NULL, save_when_due, NULL) == 0;
  if (worker_running) pthread_detach(thread);
  else printf("FREETVBOXD DURABLE_SAVE WORKER_FAILED\n");
}

static void *save_when_due(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&pending_lock);
    while (earliest_due_ms() == INT64_MAX) pthread_cond_wait(&pending_added, &pending_lock);
    const int64_t wait_ms = earliest_due_ms() - monotonic_ms();
    pthread_mutex_unlock(&pending_lock);
    if (wait_ms > 0) {
      pause_ms(wait_ms < DURABLE_SAVE_POLL_MS ? wait_ms : DURABLE_SAVE_POLL_MS);
      continue;
    }
    write_due(monotonic_ms());
  }
  return NULL;
}

static struct pending_save *slot_for(const char *path) {
  struct pending_save *empty = NULL;
  for (int i = 0; i < DURABLE_SAVE_SLOTS; i++) {
    if (pending[i].fill && !strcmp(pending[i].path, path)) return &pending[i];
    if (!pending[i].fill && !empty) empty = &pending[i];
  }
  return empty;
}

static int64_t earliest_due_ms(void) {
  int64_t earliest = INT64_MAX;
  for (int i = 0; i < DURABLE_SAVE_SLOTS; i++) {
    if (pending[i].fill && pending[i].due_ms < earliest) earliest = pending[i].due_ms;
  }
  return earliest;
}

static void write_due(int64_t cutoff_ms) {
  struct pending_save taken[DURABLE_SAVE_SLOTS];
  pthread_mutex_lock(&write_lock);
  const int count = take_due(cutoff_ms, taken);
  for (int i = 0; i < count; i++) write_now(taken[i].path, taken[i].fill);
  pthread_mutex_unlock(&write_lock);
}

static int take_due(int64_t cutoff_ms, struct pending_save *taken) {
  int count = 0;
  pthread_mutex_lock(&pending_lock);
  for (int i = 0; i < DURABLE_SAVE_SLOTS; i++) {
    if (!pending[i].fill || pending[i].due_ms > cutoff_ms) continue;
    taken[count++] = pending[i];
    pending[i].fill = NULL;
  }
  pthread_mutex_unlock(&pending_lock);
  return count;
}

static void write_now(const char *path, durable_save_fill fill) {
  char *text = NULL;
  size_t size = 0;
  FILE *memory = open_memstream(&text, &size);
  if (!memory) {
    note_failed_write(path);
    return;
  }
  is_refused = 0;
  fill(memory);
  const int filled = fclose(memory) == 0;
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = filled && !is_refused ? durable_file_open(path, temporary, sizeof temporary) : NULL;
  const int written = file && fwrite(text, 1, size, file) == size;
  const int committed = file && durable_file_commit(file, temporary, path) == 0;
  if (!written || !committed) note_failed_write(path);
  free(text);
}

static void note_failed_write(const char *path) {
  printf("FREETVBOXD DURABLE_SAVE FAILED PATH=%s\n", path);
}

static void pause_ms(int64_t ms) {
  struct timespec wait = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000L};
  nanosleep(&wait, NULL);
}
