#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "settings_lock.h"
#include "sha256.h"

#define PATH_LIMIT 256
#define LINE_LIMIT 128
#define SALT_HEX (2 * SETTINGS_LOCK_SALT_BYTES)
#define FOUND_SALT 1
#define FOUND_HASH 2

struct stored_lock {
  int on;
  uint8_t salt[SETTINGS_LOCK_SALT_BYTES];
  char hash[SETTINGS_LOCK_HASH_HEX + 1];
  int failures;
  long wait_until;
  char pin_id[SETTINGS_LOCK_PIN_ID_HEX + 1];
};

static pthread_mutex_t lock_mutex = PTHREAD_MUTEX_INITIALIZER;
static char lock_path[PATH_LIMIT];
static struct stored_lock stored;
static int unread;
static unsigned generation;

static void read_stored(long now);
static int read_line(const char *line, struct stored_lock *into);
static int read_hex(const char *text, uint8_t *out, size_t bytes);
static int all_hex(const char *text, size_t length);
static int write_stored(const struct stored_lock *lock);
static void save_failures(void);
static void sync_directory(void);
static int random_salt(uint8_t salt[SETTINGS_LOCK_SALT_BYTES]);
static int same_text(const char *a, const char *b, size_t length);
static int wait_left(long now);
static void name_pin(struct stored_lock *lock);

long settings_lock_clock(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long)now.tv_sec;
}

int settings_lock_valid_pin(const char *pin) {
  if (!pin || strlen(pin) != SETTINGS_LOCK_DIGITS) return 0;
  for (int i = 0; i < SETTINGS_LOCK_DIGITS; i++) {
    if (pin[i] < '0' || pin[i] > '9') return 0;
  }
  return 1;
}

int settings_lock_wait_after(int failures) {
  if (failures < SETTINGS_LOCK_FREE_TRIES) return 0;
  const int doublings = failures - SETTINGS_LOCK_FREE_TRIES;
  if (doublings >= 5) return SETTINGS_LOCK_LONGEST_WAIT_SECONDS;
  const int wait = SETTINGS_LOCK_FIRST_WAIT_SECONDS << doublings;
  return wait < SETTINGS_LOCK_LONGEST_WAIT_SECONDS ? wait : SETTINGS_LOCK_LONGEST_WAIT_SECONDS;
}

void settings_lock_hash(const uint8_t salt[SETTINGS_LOCK_SALT_BYTES], const char *pin,
  char out[SETTINGS_LOCK_HASH_HEX + 1]) {
  uint8_t digest[SHA256_BYTES];
  struct sha256 hash;
  sha256_start(&hash);
  sha256_add(&hash, salt, SETTINGS_LOCK_SALT_BYTES);
  sha256_add(&hash, pin, strlen(pin));
  sha256_finish(&hash, digest);
  for (int round = 1; round < SETTINGS_LOCK_ROUNDS; round++) {
    sha256_start(&hash);
    sha256_add(&hash, digest, sizeof digest);
    sha256_add(&hash, salt, SETTINGS_LOCK_SALT_BYTES);
    sha256_add(&hash, pin, strlen(pin));
    sha256_finish(&hash, digest);
  }
  sha256_hex(digest, out);
}

void settings_lock_load(const char *path, long now) {
  pthread_mutex_lock(&lock_mutex);
  snprintf(lock_path, sizeof lock_path, "%s", path);
  read_stored(now);
  if (unread) printf("FREETVBOXD SETTINGS_LOCK NOT_READ\n");
  generation++;
  pthread_mutex_unlock(&lock_mutex);
}

void settings_lock_state(long now, struct settings_lock_state *out) {
  pthread_mutex_lock(&lock_mutex);
  out->on = stored.on;
  out->failures = stored.failures;
  out->wait_seconds = wait_left(now);
  memcpy(out->pin_id, stored.pin_id, sizeof out->pin_id);
  pthread_mutex_unlock(&lock_mutex);
}

unsigned settings_lock_generation(void) {
  pthread_mutex_lock(&lock_mutex);
  const unsigned current = generation;
  pthread_mutex_unlock(&lock_mutex);
  return current;
}

int settings_lock_set(const char *pin) {
  if (!settings_lock_valid_pin(pin)) return -1;
  struct stored_lock fresh = {.on = 1};
  if (random_salt(fresh.salt)) return -1;
  settings_lock_hash(fresh.salt, pin, fresh.hash);
  name_pin(&fresh);
  pthread_mutex_lock(&lock_mutex);
  const int failed = write_stored(&fresh);
  if (!failed) {
    stored = fresh;
    unread = 0;
    generation++;
  }
  pthread_mutex_unlock(&lock_mutex);
  return failed;
}

int settings_lock_clear(void) {
  pthread_mutex_lock(&lock_mutex);
  const int left = lock_path[0] && unlink(lock_path) && access(lock_path, F_OK) == 0;
  const int failed = left && !unread;
  if (!failed) {
    unread = 0;
    memset(&stored, 0, sizeof stored);
    generation++;
  }
  pthread_mutex_unlock(&lock_mutex);
  return failed ? -1 : 0;
}

enum settings_lock_answer settings_lock_check(const char *pin, long now, int *wait_seconds) {
  pthread_mutex_lock(&lock_mutex);
  if (unread) {
    read_stored(now);
    generation += !unread;
  }
  enum settings_lock_answer answer = unread ? SETTINGS_LOCK_WRONG : SETTINGS_LOCK_OFF;
  *wait_seconds = wait_left(now);
  if (stored.on && *wait_seconds) answer = SETTINGS_LOCK_WAIT;
  else if (stored.on && !unread) {
    char hash[SETTINGS_LOCK_HASH_HEX + 1] = "";
    if (settings_lock_valid_pin(pin)) settings_lock_hash(stored.salt, pin, hash);
    const int right = hash[0] && same_text(hash, stored.hash, SETTINGS_LOCK_HASH_HEX);
    const int failures_before = stored.failures;
    stored.failures = right ? 0 : stored.failures + 1;
    *wait_seconds = settings_lock_wait_after(stored.failures);
    stored.wait_until = *wait_seconds ? now + *wait_seconds : 0;
    if (stored.failures != failures_before) save_failures();
    answer = right ? SETTINGS_LOCK_RIGHT : SETTINGS_LOCK_WRONG;
  }
  pthread_mutex_unlock(&lock_mutex);
  return answer;
}

static void read_stored(long now) {
  memset(&stored, 0, sizeof stored);
  FILE *file = fopen(lock_path, "r");
  unread = !file && errno != ENOENT;
  char line[LINE_LIMIT];
  int found = 0;
  while (file && fgets(line, sizeof line, file)) found |= read_line(line, &stored);
  if (file) {
    unread = ferror(file) != 0;
    fclose(file);
  }
  if (found != (FOUND_SALT | FOUND_HASH) || unread) memset(&stored, 0, sizeof stored);
  else name_pin(&stored);
  stored.on = unread || stored.pin_id[0];
  const int wait = settings_lock_wait_after(stored.failures);
  stored.wait_until = wait ? now + wait : 0;
}

static int read_line(const char *line, struct stored_lock *into) {
  char key[16];
  char value[SETTINGS_LOCK_HASH_HEX + 2];
  if (sscanf(line, "%15[a-z]=%65s", key, value) != 2) return 0;
  if (!strcmp(key, "salt") && strlen(value) == SALT_HEX &&
    !read_hex(value, into->salt, SETTINGS_LOCK_SALT_BYTES)) return FOUND_SALT;
  if (!strcmp(key, "hash") && strlen(value) == SETTINGS_LOCK_HASH_HEX &&
    all_hex(value, SETTINGS_LOCK_HASH_HEX)) {
    memcpy(into->hash, value, SETTINGS_LOCK_HASH_HEX + 1);
    return FOUND_HASH;
  }
  int failures;
  if (!strcmp(key, "failures") && sscanf(value, "%d", &failures) == 1 && failures >= 0) {
    into->failures = failures;
  }
  return 0;
}

static int read_hex(const char *text, uint8_t *out, size_t bytes) {
  if (!all_hex(text, 2 * bytes)) return -1;
  for (size_t i = 0; i < bytes; i++) {
    unsigned value;
    if (sscanf(text + 2 * i, "%2x", &value) != 1) return -1;
    out[i] = (uint8_t)value;
  }
  return 0;
}

static int all_hex(const char *text, size_t length) {
  for (size_t i = 0; i < length; i++) {
    const char c = text[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
  }
  return 1;
}

static int write_stored(const struct stored_lock *lock) {
  if (!lock_path[0]) return -1;
  char temporary[PATH_LIMIT + 8];
  snprintf(temporary, sizeof temporary, "%s.new", lock_path);
  const int fd = open(temporary, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return -1;
  char text[LINE_LIMIT * 2];
  int length = snprintf(text, sizeof text, "salt=");
  for (int i = 0; i < SETTINGS_LOCK_SALT_BYTES; i++) {
    length += snprintf(text + length, sizeof text - (size_t)length, "%02x", lock->salt[i]);
  }
  length += snprintf(text + length, sizeof text - (size_t)length, "\nhash=%s\nfailures=%d\n",
    lock->hash, lock->failures);
  const int written = write(fd, text, (size_t)length) == length;
  const int saved = written && fsync(fd) == 0;
  if (close(fd) || !saved || rename(temporary, lock_path)) {
    unlink(temporary);
    return -1;
  }
  sync_directory();
  return 0;
}

static void save_failures(void) {
  if (write_stored(&stored)) printf("FREETVBOXD SETTINGS_LOCK FAILURES_SAVE_FAILED\n");
}

static void sync_directory(void) {
  const char *slash = strrchr(lock_path, '/');
  if (!slash) return;
  const int length = slash == lock_path ? 1 : (int)(slash - lock_path);
  char directory[PATH_LIMIT];
  snprintf(directory, sizeof directory, "%.*s", length, lock_path);
  const int fd = open(directory, O_RDONLY);
  if (fd < 0) return;
  fsync(fd);
  close(fd);
}

static int random_salt(uint8_t salt[SETTINGS_LOCK_SALT_BYTES]) {
  const int fd = open("/dev/urandom", O_RDONLY);
  if (fd < 0) return -1;
  const ssize_t got = read(fd, salt, SETTINGS_LOCK_SALT_BYTES);
  close(fd);
  return got == SETTINGS_LOCK_SALT_BYTES ? 0 : -1;
}

static int same_text(const char *a, const char *b, size_t length) {
  unsigned char difference = 0;
  for (size_t i = 0; i < length; i++) difference |= (unsigned char)(a[i] ^ b[i]);
  return difference == 0;
}

static int wait_left(long now) {
  if (!stored.wait_until || now >= stored.wait_until) return 0;
  return (int)(stored.wait_until - now);
}

static void name_pin(struct stored_lock *lock) {
  uint8_t digest[SHA256_BYTES];
  char hex[SETTINGS_LOCK_HASH_HEX + 1];
  struct sha256 hash;
  sha256_start(&hash);
  sha256_add(&hash, lock->salt, SETTINGS_LOCK_SALT_BYTES);
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  snprintf(lock->pin_id, sizeof lock->pin_id, "%.*s", SETTINGS_LOCK_PIN_ID_HEX, hex);
}
