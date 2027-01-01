#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "durable_file.h"
#include "monotonic.h"
#include "pip_log.h"
#include "pip_way.h"
#include "sha256.h"

#ifndef PIP_WAY_MAPS
#define PIP_WAY_MAPS "/proc/self/maps"
#endif
#ifndef PIP_WAY_BOOT_ID
#define PIP_WAY_BOOT_ID "/proc/sys/kernel/random/boot_id"
#endif
#ifdef PIP_WAY_FILE_SUM
int PIP_WAY_FILE_SUM(const char *path, char sum[2 * SHA256_BYTES + 1], long *bytes);
#else
#define PIP_WAY_FILE_SUM sha256_file_hex
#endif
#ifndef PIP_WAY_STALL_MS
#define PIP_WAY_STALL_MS 8000
#endif
#define STALLED_BOOT "stalled"
#define MAPS_LINE_TEXT 512
#define BOOT_ID_TEXT 48
#define VERSION_TEXT 32
#define PATH_TEXT 256

struct known_file {
  const char *name;
  const char *sha256;
};

static const struct known_file known_files[] = {
  {"/libnexus.so", "aca70da84486d671e38196590ec86ee9f2732688b6eade223337743fc08cd17c"},
  {"/libzebra.so", "00c1f3fa0373d656d44dc1cd1c467067002f2d2dc892a34d8be1532cc046bcd3"},
};

static char note_path[PATH_TEXT];
static char note_version[VERSION_TEXT];
static char boot_id[BOOT_ID_TEXT];
static int restarts;
static int rests_this_run;
static int is_running;
static pthread_mutex_t note_lock = PTHREAD_MUTEX_INITIALIZER;
static int64_t went_on_ms;
static pthread_once_t library_read = PTHREAD_ONCE_INIT;
static int library_is_known;

static void read_library(void);
static void *read_library_beside_the_player(void *argument);
static int file_is_known(const struct known_file *file);
static int mapped_path(const char *name, char *path, size_t size);
static void read_boot_id(void);
static int write_note(int running, const char *boot);
static int flush_folder(void);

const char *pip_way_reason_against(const struct pip_way_facts *facts) {
  if (facts->refused_before) return "refused_before";
  if (!facts->is_live_picture) return "not_live";
  if (!facts->known_format) return "format";
  if (!facts->known_codecs) return "codec";
  if (facts->note) return facts->note;
  if (!facts->known_places) return "places";
  if (!facts->known_library) return "library";
  return NULL;
}

int pip_way_codec_is_known(const char *video_type) {
  return !strcmp(video_type, "H264") || !strcmp(video_type, "MPEG2VIDEO");
}

int pip_way_library_is_known(void) {
  pthread_once(&library_read, read_library);
  return library_is_known;
}

void pip_way_read_library_early(void) {
  static int is_asked;
  if (is_asked) return;
  is_asked = 1;
  pthread_t thread;
  if (!pthread_create(&thread, NULL, read_library_beside_the_player, NULL)) pthread_detach(thread);
}

static void *read_library_beside_the_player(void *argument) {
  pip_way_library_is_known();
  return argument;
}

static void read_library(void) {
  library_is_known = 1;
  for (size_t i = 0; i < sizeof known_files / sizeof known_files[0]; i++) {
    library_is_known &= file_is_known(&known_files[i]);
  }
}

void pip_way_load(const char *path, const char *version, int planned_start) {
  char noted_version[VERSION_TEXT] = "";
  char noted_boot[BOOT_ID_TEXT] = "";
  int running = 0;
  snprintf(note_path, sizeof note_path, "%s", path);
  snprintf(note_version, sizeof note_version, "%s", version);
  restarts = rests_this_run = is_running = 0;
  read_boot_id();
  FILE *file = fopen(path, "r");
  if (!file) return;
  const int fields = fscanf(file, "%31s %d %d %47s", noted_version, &restarts, &running,
    noted_boot);
  fclose(file);
  const int same_version = !strcmp(noted_version, version);
  const int readable = fields == 4 && same_version && restarts >= 0;
  if (!readable) restarts = 0;
  const int planned = planned_start && strcmp(noted_boot, boot_id) &&
    strcmp(noted_boot, STALLED_BOOT);
  const int stopped_in_the_middle = readable && running && !planned;
  restarts += stopped_in_the_middle;
  rests_this_run = stopped_in_the_middle;
  pip_say("WAY NOTE RESTARTS=%d IN_THE_MIDDLE=%d PLANNED=%d", restarts, stopped_in_the_middle,
    planned);
  if (running || !same_version) write_note(0, boot_id);
}

const char *pip_way_note_against(void) {
  if (!note_path[0]) return "no_note";
  if (restarts >= PIP_WAY_RESTARTS_LIMIT) return "two_restarts";
  return rests_this_run ? "restart" : NULL;
}

int pip_way_begin(void) {
  pip_way_goes_on();
  pthread_mutex_lock(&note_lock);
  const int failed = !is_running && write_note(1, boot_id);
  is_running = !failed;
  pthread_mutex_unlock(&note_lock);
  return failed;
}

void pip_way_end(void) {
  pthread_mutex_lock(&note_lock);
  const int failed = is_running && write_note(0, boot_id);
  is_running = 0;
  pthread_mutex_unlock(&note_lock);
  if (failed) pip_say("WAY NOTE NOT_WRITTEN");
}

void pip_way_goes_on(void) {
  __atomic_store_n(&went_on_ms, monotonic_ms(), __ATOMIC_RELEASE);
}

void pip_way_note_restart(void) {
  const int64_t still_ms = monotonic_ms() - __atomic_load_n(&went_on_ms, __ATOMIC_ACQUIRE);
  if (still_ms < PIP_WAY_STALL_MS || pthread_mutex_trylock(&note_lock)) return;
  const int stalled = is_running;
  const int failed = stalled && write_note(1, STALLED_BOOT);
  pthread_mutex_unlock(&note_lock);
  if (stalled) pip_say("WAY NOTE STALLED MS=%lld FAILED=%d", (long long)still_ms, failed);
}

static int file_is_known(const struct known_file *file) {
  char path[MAPS_LINE_TEXT];
  char sum[2 * SHA256_BYTES + 1] = "";
  long bytes = 0;
  const int found = !mapped_path(file->name, path, sizeof path);
  const int known = found && !PIP_WAY_FILE_SUM(path, sum, &bytes) && !strcmp(sum, file->sha256);
  pip_say("WAY LIBRARY NAME=%s KNOWN=%d SUM=%.12s BYTES=%ld", file->name + 1, known, sum, bytes);
  return known;
}

static int mapped_path(const char *name, char *path, size_t size) {
  FILE *maps = fopen(PIP_WAY_MAPS, "r");
  if (!maps) return 1;
  char line[MAPS_LINE_TEXT];
  int found = 0;
  while (!found && fgets(line, sizeof line, maps)) {
    line[strcspn(line, "\n")] = 0;
    const char *start = strchr(line, '/');
    const size_t length = start ? strlen(start) : 0;
    const size_t tail = strlen(name);
    found = length >= tail && !strcmp(start + length - tail, name);
    if (found) snprintf(path, size, "%s", start);
  }
  fclose(maps);
  return !found;
}

static void read_boot_id(void) {
  snprintf(boot_id, sizeof boot_id, "unknown");
  FILE *file = fopen(PIP_WAY_BOOT_ID, "r");
  if (!file) return;
  if (fscanf(file, "%47s", boot_id) != 1) snprintf(boot_id, sizeof boot_id, "unknown");
  fclose(file);
}

static int write_note(int running, const char *boot) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(note_path, temporary, sizeof temporary);
  if (!file) return 1;
  fprintf(file, "%s %d %d %s\n", note_version, restarts, running, boot);
  if (durable_file_commit(file, temporary, note_path)) return 1;
  return running && flush_folder();
}

static int flush_folder(void) {
  char folder[PATH_TEXT];
  snprintf(folder, sizeof folder, "%s", note_path);
  char *slash = strrchr(folder, '/');
  if (!slash) return 1;
  *slash = 0;
  const int opened = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (opened < 0) return 1;
  const int failed = fsync(opened) != 0;
  close(opened);
  return failed;
}
