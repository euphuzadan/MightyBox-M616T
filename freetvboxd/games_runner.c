#define _GNU_SOURCE
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "disk_flush.h"
#include "games_runner.h"
#include "sha256.h"

#define RUNNER_MODE 0755
#define REMEMBERED_HASHES 6

struct file_identity {
  unsigned long long device;
  unsigned long long inode;
  long long bytes;
  long long modified;
  long long modified_ns;
  long long changed;
};

struct remembered_hash {
  char path[PATH_MAX];
  struct file_identity identity;
  char sha256[2 * SHA256_BYTES + 1];
};

static pthread_mutex_t remembered_lock = PTHREAD_MUTEX_INITIALIZER;
static struct remembered_hash remembered[REMEMBERED_HASHES];
static int next_slot;

static int keep_own_runner(const char *current, const char *previous, const char *own_sha256);
static int hash_of(const char *path, char out[2 * SHA256_BYTES + 1]);
static int recall(const char *path, const struct file_identity *identity,
  char out[2 * SHA256_BYTES + 1]);
static void remember(const char *path, const struct file_identity *identity, const char *sha256);
static int identify(const char *path, struct file_identity *identity);
static void join(char *out, size_t size, const char *directory, const char *name,
  const char *suffix);
static int write_all(int descriptor, const char *data, size_t size);

int games_runner_place(const char *data_directory, const char *next_directory,
  const char *own_sha256) {
  return paired_program_place(GAMES_RUNNER_NAME, data_directory, next_directory, own_sha256);
}

int games_runner_choose(const char *data_directory, const char *own_sha256, char *out,
  size_t size) {
  return paired_program_choose(GAMES_RUNNER_NAME, data_directory, own_sha256, out, size);
}

int paired_program_place(const char *name, const char *data_directory, const char *next_directory,
  const char *own_sha256) {
  char incoming[PATH_MAX];
  char current[PATH_MAX];
  char previous[PATH_MAX];
  char staged[PATH_MAX];
  join(incoming, sizeof incoming, next_directory, name, "");
  join(current, sizeof current, data_directory, name, "");
  join(previous, sizeof previous, data_directory, name, ".previous");
  join(staged, sizeof staged, data_directory, name, ".new");
  if (access(incoming, F_OK)) return 0;
  char wanted[2 * SHA256_BYTES + 1];
  if (hash_of(incoming, wanted)) return -1;
  if (games_runner_matches(current, wanted)) return 0;
  if (keep_own_runner(current, previous, own_sha256)) return -1;
  if (games_runner_copy(incoming, staged) || !games_runner_matches(staged, wanted) ||
    rename(staged, current)) {
    unlink(staged);
    return -1;
  }
  disk_flush(current);
  return 0;
}

int paired_program_choose(const char *name, const char *data_directory, const char *own_sha256,
  char *out, size_t size) {
  char current[PATH_MAX];
  char previous[PATH_MAX];
  join(current, sizeof current, data_directory, name, "");
  join(previous, sizeof previous, data_directory, name, ".previous");
  const int known = own_sha256 && own_sha256[0];
  const char *chosen = current;
  int result = GAMES_RUNNER_CHOSEN;
  if (known && !games_runner_matches(current, own_sha256)) {
    if (games_runner_matches(previous, own_sha256)) chosen = previous;
    else result = GAMES_RUNNER_MISMATCH;
  }
  snprintf(out, size, "%s", chosen);
  return access(chosen, X_OK) ? GAMES_RUNNER_MISSING : result;
}

int games_runner_matches(const char *path, const char *sha256) {
  char actual[2 * SHA256_BYTES + 1];
  return sha256 && sha256[0] && !hash_of(path, actual) && !strcmp(actual, sha256);
}

int games_runner_copy(const char *from, const char *to) {
  const int source = open(from, O_RDONLY);
  if (source < 0) return -1;
  const int target = open(to, O_WRONLY | O_CREAT | O_TRUNC, RUNNER_MODE);
  if (target < 0) {
    close(source);
    return -1;
  }
  char buffer[65536];
  ssize_t got;
  int failed = 0;
  while (!failed && (got = read(source, buffer, sizeof buffer)) > 0) {
    failed = write_all(target, buffer, (size_t)got);
  }
  if (got < 0) failed = 1;
  if (fchmod(target, RUNNER_MODE) || fsync(target)) failed = 1;
  close(source);
  if (close(target)) failed = 1;
  if (failed) unlink(to);
  return failed ? -1 : 0;
}

static int keep_own_runner(const char *current, const char *previous, const char *own_sha256) {
  const int known = own_sha256 && own_sha256[0];
  if (!known || games_runner_matches(previous, own_sha256)) return 0;
  if (!games_runner_matches(current, own_sha256)) return 0;
  return rename(current, previous) ? -1 : 0;
}

static int hash_of(const char *path, char out[2 * SHA256_BYTES + 1]) {
  struct file_identity identity;
  if (identify(path, &identity)) return -1;
  /* A rapid replacement can reuse both the inode and the same filesystem
   * timestamp. Only cache a runner after its change timestamp has aged. */
  const time_t now = time(NULL);
  if (now == (time_t)-1 || identity.changed >= (long long)now - 1)
    return sha256_file_hex(path, out, NULL);
  if (!recall(path, &identity, out)) return 0;
  if (sha256_file_hex(path, out, NULL)) return -1;
  remember(path, &identity, out);
  return 0;
}

static int recall(const char *path, const struct file_identity *identity,
  char out[2 * SHA256_BYTES + 1]) {
  pthread_mutex_lock(&remembered_lock);
  int found = -1;
  for (int i = 0; i < REMEMBERED_HASHES && found; i++) {
    const struct remembered_hash *entry = &remembered[i];
    if (!entry->sha256[0] || strcmp(entry->path, path)) continue;
    if (memcmp(&entry->identity, identity, sizeof *identity)) continue;
    memcpy(out, entry->sha256, sizeof entry->sha256);
    found = 0;
  }
  pthread_mutex_unlock(&remembered_lock);
  return found;
}

static void remember(const char *path, const struct file_identity *identity, const char *sha256) {
  pthread_mutex_lock(&remembered_lock);
  struct remembered_hash *entry = &remembered[next_slot];
  next_slot = (next_slot + 1) % REMEMBERED_HASHES;
  snprintf(entry->path, sizeof entry->path, "%s", path);
  entry->identity = *identity;
  memcpy(entry->sha256, sha256, sizeof entry->sha256);
  pthread_mutex_unlock(&remembered_lock);
}

#ifdef __linux__
static int identify(const char *path, struct file_identity *identity) {
#if defined(SYS_stat64) && !defined(__USE_TIME_BITS64)
  struct stat64 status;
  if (syscall(SYS_stat64, path, &status)) return -1;
#else
  struct stat status;
  if (stat(path, &status)) return -1;
#endif
  *identity = (struct file_identity){status.st_dev, status.st_ino, status.st_size,
    status.st_mtim.tv_sec, status.st_mtim.tv_nsec, status.st_ctim.tv_sec};
  return 0;
}
#else
static int identify(const char *path, struct file_identity *identity) {
  struct stat status;
  if (stat(path, &status)) return -1;
  *identity = (struct file_identity){status.st_dev, status.st_ino, status.st_size,
    status.st_mtimespec.tv_sec, status.st_mtimespec.tv_nsec, status.st_ctimespec.tv_sec};
  return 0;
}
#endif

static void join(char *out, size_t size, const char *directory, const char *name,
  const char *suffix) {
  snprintf(out, size, "%s/%s%s", directory, name, suffix);
}

static int write_all(int descriptor, const char *data, size_t size) {
  while (size > 0) {
    const ssize_t written = write(descriptor, data, size);
    if (written <= 0) return -1;
    data += written;
    size -= (size_t)written;
  }
  return 0;
}
