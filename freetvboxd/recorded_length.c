#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "large_file.h"
#include "recorded_length.h"

#define PACKET_SIZE 188
#define SYNC_BYTE 0x47
#define SYNC_RUN 3
#define PROBE_BYTES (512 * 1024)
#define PCR_TICKS_PER_SECOND 90000ULL
#define PCR_WRAP (1ULL << 33)
#define NO_PID (-1)
#define CACHE_SLOTS 2048
#define PATH_LIMIT 256

struct probe_memory {
  char path[PATH_LIMIT];
  uint64_t size;
  int seconds;
};

struct store_stamp {
  long long size;
  long long modified;
  long long modified_nanoseconds;
};

static struct probe_memory memory[CACHE_SLOTS];
static int next_slot;
static int filled_slots;
static char store_path[PATH_LIMIT];
static struct store_stamp loaded_stamp;
static pthread_mutex_t memory_lock = PTHREAD_MUTEX_INITIALIZER;

static size_t first_sync_offset(const unsigned char *data, size_t size);
static int pcr_pid_of(const unsigned char *packet);
static uint64_t pcr_ticks_of(const unsigned char *packet);
static int first_pcr(const unsigned char *data, size_t size, int *pid, uint64_t *ticks);
static int last_pcr_on(const unsigned char *data, size_t size, int pid, uint64_t *ticks);
static int probe_file(const char *path, uint64_t *size, int *seconds);
static size_t read_block(int fd, uint64_t offset, unsigned char *out, size_t size);
static int remembered(const char *path, uint64_t size, int *seconds);
static int remembered_locked(const char *path, uint64_t size, int *seconds);
static void remember(const char *path, uint64_t size, int seconds);
static void remember_locked(const char *path, uint64_t size, int seconds);
static void reload_store_if_changed_locked(void);
static void load_store_locked(void);
static int parse_store_line(char *line, uint64_t *size, int *seconds, const char **path);
static void save_store_locked(void);
static int write_store_lines(FILE *file);
static struct store_stamp stamp_of_store(void);

void recorded_length_use_store(const char *path) {
  pthread_mutex_lock(&memory_lock);
  snprintf(store_path, sizeof store_path, "%s", path ? path : "");
  load_store_locked();
  pthread_mutex_unlock(&memory_lock);
}

int recorded_length_choose(int planned_seconds, int probed_seconds) {
  if (probed_seconds <= 0) return planned_seconds;
  if (planned_seconds <= 0) return probed_seconds;
  return probed_seconds < planned_seconds ? probed_seconds : planned_seconds;
}

int recorded_length_from_ts(const unsigned char *head, size_t head_size,
  const unsigned char *tail, size_t tail_size) {
  int pid = NO_PID;
  uint64_t first = 0;
  uint64_t last = 0;
  if (first_pcr(head, head_size, &pid, &first)) return 0;
  if (last_pcr_on(tail, tail_size, pid, &last)) return 0;
  const uint64_t ticks = (last + PCR_WRAP - first) % PCR_WRAP;
  return (int)(ticks / PCR_TICKS_PER_SECOND);
}

int recorded_length_of_file(const char *path, int planned_seconds) {
  if (!path[0] || strlen(path) >= PATH_LIMIT) return planned_seconds;
  uint64_t size = 0;
  int seconds = 0;
  if (probe_file(path, &size, &seconds)) return planned_seconds;
  return recorded_length_choose(planned_seconds, seconds);
}

int recorded_length_between(const char *first, const char *last) {
  const int opening = large_file_open(first);
  const int ending = large_file_open(last);
  unsigned char *blocks = opening >= 0 && ending >= 0 ? malloc(2 * PROBE_BYTES) : NULL;
  int seconds = 0;
  if (blocks) {
    const uint64_t size = large_file_size(ending);
    const size_t head_size = read_block(opening, 0, blocks, PROBE_BYTES);
    const size_t tail_size = read_block(ending, size > PROBE_BYTES ? size - PROBE_BYTES : 0,
      blocks + PROBE_BYTES, PROBE_BYTES);
    seconds = recorded_length_from_ts(blocks, head_size, blocks + PROBE_BYTES, tail_size);
  }
  free(blocks);
  if (opening >= 0) close(opening);
  if (ending >= 0) close(ending);
  return seconds;
}

int recorded_clock_before(const char *path, uint64_t limit, uint64_t *size, uint64_t *ticks) {
  const int fd = large_file_open(path);
  if (fd < 0) return 1;
  *size = large_file_size(fd);
  const uint64_t end = limit < *size ? limit : *size;
  const size_t wanted = end < PROBE_BYTES ? (size_t)end : PROBE_BYTES;
  unsigned char *tail = malloc(PROBE_BYTES);
  const size_t got = tail ? read_block(fd, end - wanted, tail, wanted) : 0;
  close(fd);
  int pid = NO_PID;
  const int failed = first_pcr(tail, got, &pid, ticks) || last_pcr_on(tail, got, pid, ticks);
  free(tail);
  return failed;
}

static int probe_file(const char *path, uint64_t *size, int *seconds) {
  const int fd = large_file_open(path);
  if (fd < 0) return 1;
  *size = large_file_size(fd);
  if (remembered(path, *size, seconds)) {
    close(fd);
    return 0;
  }
  unsigned char *blocks = malloc(2 * PROBE_BYTES);
  if (!blocks) {
    close(fd);
    return 1;
  }
  unsigned char *head = blocks;
  unsigned char *tail = blocks + PROBE_BYTES;
  const size_t head_size = read_block(fd, 0, head, PROBE_BYTES);
  const uint64_t tail_offset = *size > PROBE_BYTES ? *size - PROBE_BYTES : 0;
  const size_t tail_size = read_block(fd, tail_offset, tail, PROBE_BYTES);
  close(fd);
  *seconds = recorded_length_from_ts(head, head_size, tail, tail_size);
  free(blocks);
  const size_t expected = *size < PROBE_BYTES ? (size_t)*size : PROBE_BYTES;
  if (head_size == expected && tail_size == expected) remember(path, *size, *seconds);
  return 0;
}

static size_t read_block(int fd, uint64_t offset, unsigned char *out, size_t size) {
  if (large_file_seek(fd, offset)) return 0;
  size_t have = 0;
  while (have < size) {
    const ssize_t got = read(fd, out + have, size - have);
    if (got <= 0) break;
    have += (size_t)got;
  }
  return have;
}

static int remembered(const char *path, uint64_t size, int *seconds) {
  pthread_mutex_lock(&memory_lock);
  int found = remembered_locked(path, size, seconds);
  if (!found && store_path[0]) {
    reload_store_if_changed_locked();
    found = remembered_locked(path, size, seconds);
  }
  pthread_mutex_unlock(&memory_lock);
  return found;
}

static int remembered_locked(const char *path, uint64_t size, int *seconds) {
  for (int i = 0; i < filled_slots; i++) {
    if (memory[i].size != size || strcmp(memory[i].path, path)) continue;
    *seconds = memory[i].seconds;
    return 1;
  }
  return 0;
}

static void remember(const char *path, uint64_t size, int seconds) {
  pthread_mutex_lock(&memory_lock);
  if (store_path[0]) reload_store_if_changed_locked();
  remember_locked(path, size, seconds);
  if (store_path[0]) save_store_locked();
  pthread_mutex_unlock(&memory_lock);
}

static void remember_locked(const char *path, uint64_t size, int seconds) {
  struct probe_memory *slot = &memory[next_slot];
  next_slot = (next_slot + 1) % CACHE_SLOTS;
  if (filled_slots < CACHE_SLOTS) filled_slots++;
  memset(slot, 0, sizeof *slot);
  memcpy(slot->path, path, strlen(path) + 1);
  slot->size = size;
  slot->seconds = seconds;
}

static void reload_store_if_changed_locked(void) {
  const struct store_stamp stamp = stamp_of_store();
  const int same = stamp.size == loaded_stamp.size && stamp.modified == loaded_stamp.modified
    && stamp.modified_nanoseconds == loaded_stamp.modified_nanoseconds;
  if (same) return;
  load_store_locked();
}

static void load_store_locked(void) {
  next_slot = 0;
  filled_slots = 0;
  loaded_stamp = stamp_of_store();
  if (!store_path[0]) return;
  FILE *file = fopen(store_path, "r");
  if (!file) return;
  char line[PATH_LIMIT + 64];
  while (fgets(line, sizeof line, file)) {
    uint64_t size = 0;
    int seconds = 0;
    const char *path = NULL;
    if (parse_store_line(line, &size, &seconds, &path)) continue;
    remember_locked(path, size, seconds);
  }
  fclose(file);
}

static int parse_store_line(char *line, uint64_t *size, int *seconds, const char **path) {
  const size_t length = strlen(line);
  if (!length || line[length - 1] != '\n') return 1;
  line[length - 1] = '\0';
  unsigned long long parsed_size = 0;
  int path_at = 0;
  if (sscanf(line, "%llu %d %n", &parsed_size, seconds, &path_at) != 2) return 1;
  if (!path_at || line[path_at] != '/' || *seconds < 0) return 1;
  if (strlen(line + path_at) >= PATH_LIMIT) return 1;
  *size = parsed_size;
  *path = line + path_at;
  return 0;
}

static void save_store_locked(void) {
  char temp_path[PATH_LIMIT + 32];
  snprintf(temp_path, sizeof temp_path, "%s.%ld.new", store_path, (long)getpid());
  FILE *file = fopen(temp_path, "w");
  if (!file) return;
  const int write_failed = write_store_lines(file) || fflush(file) || fsync(fileno(file));
  const int close_failed = fclose(file) != 0;
  if (write_failed || close_failed || rename(temp_path, store_path)) {
    unlink(temp_path);
    return;
  }
  loaded_stamp = stamp_of_store();
}

static int write_store_lines(FILE *file) {
  for (int i = 0; i < filled_slots; i++) {
    const unsigned long long size = memory[i].size;
    if (fprintf(file, "%llu %d %s\n", size, memory[i].seconds, memory[i].path) < 0) return 1;
  }
  return 0;
}

#ifdef __linux__
static struct store_stamp stamp_of_store(void) {
#if defined(SYS_stat64) && !defined(__USE_TIME_BITS64)
  struct stat64 info;
  if (syscall(SYS_stat64, store_path, &info)) return (struct store_stamp){-1, -1, -1};
#else
  struct stat info;
  if (stat(store_path, &info)) return (struct store_stamp){-1, -1, -1};
#endif
  return (struct store_stamp){info.st_size, info.st_mtim.tv_sec, info.st_mtim.tv_nsec};
}
#else
static struct store_stamp stamp_of_store(void) {
  struct stat info;
  if (stat(store_path, &info)) return (struct store_stamp){-1, -1, -1};
  return (struct store_stamp){info.st_size, info.st_mtimespec.tv_sec, info.st_mtimespec.tv_nsec};
}
#endif

static size_t first_sync_offset(const unsigned char *data, size_t size) {
  for (size_t offset = 0; offset + PACKET_SIZE * SYNC_RUN <= size; offset++) {
    int aligned = 1;
    for (int run = 0; run < SYNC_RUN && aligned; run++) {
      aligned = data[offset + (size_t)run * PACKET_SIZE] == SYNC_BYTE;
    }
    if (aligned) return offset;
  }
  return size;
}

static int pcr_pid_of(const unsigned char *packet) {
  const int has_adaptation = packet[3] & 0x20;
  const int adaptation_length = packet[4];
  const int has_pcr = packet[5] & 0x10;
  if (!has_adaptation || adaptation_length < 7 || !has_pcr) return NO_PID;
  return ((packet[1] & 0x1f) << 8) | packet[2];
}

static uint64_t pcr_ticks_of(const unsigned char *packet) {
  return ((uint64_t)packet[6] << 25) | ((uint64_t)packet[7] << 17) |
    ((uint64_t)packet[8] << 9) | ((uint64_t)packet[9] << 1) | (packet[10] >> 7);
}

static int first_pcr(const unsigned char *data, size_t size, int *pid, uint64_t *ticks) {
  for (size_t at = first_sync_offset(data, size); at + PACKET_SIZE <= size; at += PACKET_SIZE) {
    const int found = pcr_pid_of(data + at);
    if (found == NO_PID) continue;
    *pid = found;
    *ticks = pcr_ticks_of(data + at);
    return 0;
  }
  return 1;
}

static int last_pcr_on(const unsigned char *data, size_t size, int pid, uint64_t *ticks) {
  int found = 0;
  for (size_t at = first_sync_offset(data, size); at + PACKET_SIZE <= size; at += PACKET_SIZE) {
    if (pcr_pid_of(data + at) != pid) continue;
    *ticks = pcr_ticks_of(data + at);
    found = 1;
  }
  return found ? 0 : 1;
}
