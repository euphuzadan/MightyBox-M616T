#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "monotonic.h"
#include "sha256.h"
#include "vendor_call_log.h"
#include "vendor_player.h"

int ymm_stream_read(void *stream, int size, void *bytes, int *got);
int ymm_stream_waitPlayFinished(void *stream);
int ymm_stream_playerStart(int slot, const char *url, int mode);
int ymm_stream_playerStop(int slot);
int ymm_stream_playerSetTrickMode(int slot, int mode, int argument);
int ymm_stream_playerGetPlaytime(int slot, uint32_t *milliseconds);
int ymm_stream_playerGetStatus(int slot, int *mode, int *argument);
int ymm_stream_playerGetTotalTime(int slot, uint32_t *milliseconds);
char *ymm_stream_handle_get(int slot);
int ymm_stream_getLength(void *stream, int64_t *bytes);

#define READ_FAILED (-100)
#define READ_FOUND 0
#define END_OF_FILE (-84)
#define END_POLL_US 50000
#define LENGTH_CODE_BYTES 30
#define STREAM_LENGTH 48
#define STREAM_TOTAL_MS 47972
#define STREAM_LAST_PICTURE 48040
/* Only the ARM vendor ABI uses this offset. Align the host test mutex. */
#ifdef __arm__
#define STREAM_LOCK 48244
#else
#define STREAM_LOCK 48248
#endif
#define THUMB_BIT ((uintptr_t)1)
#define STUCK_POLL_US 100000
#define STREAM_SLOT_MAIN 0
#define STREAM_START_MODE 1
#define MODE_UNKNOWN -1
#define TRICK_RESUME 4
#define TRICK_PAUSE 5
#define TRICK_FORWARD 6
#define TRICK_BACKWARD 7
#define TRICK_SEEK_MS 9
#define HTTP_ADDRESS "http://"

static const char length_code_sha256[] =
  "3056f1b8c796f76920c69e0f1b63e8bd6bed368e9cf454465ea95ea4a1d4a8cb";
/* Public stream API only. This fingerprint never authorises private field access. */
static const char reopen_2622_sha256[] =
  "71ecaa9e9fa04fce38ed29d37ee5799575a75c52430811a750abd5a661f7aa6d";
static int64_t stop_asked_ms;
static int reads_under_way;
static int64_t read_ended_ms;
static int from_http;
static int slot_in_use;
static int waits_at_the_end;
static char *direct_stream;
static void (*close_our_side)(void);

static int layout_is_known(const char *stream, int64_t length);
static int grow_locked(char *stream, int64_t bytes, uint32_t total_ms);
static int plays_at_normal_speed(void);
static void stop_forgotten_stream(void);
static int trick(enum vendor_call_kind kind, int mode, int argument);
static int refuse(enum vendor_call_kind kind, const char *reason);
static int still_opening(void);
static void hold_while_stuck_switch_is_on(void);

int vendor_start(const char *url) {
  if (slot_in_use) stop_forgotten_stream();
  const struct vendor_call call = vendor_call_begin(VENDOR_START);
  vendor_wait_at_the_end(0);
  direct_stream = NULL;
  from_http = !strncmp(url, HTTP_ADDRESS, strlen(HTTP_ADDRESS));
  const int rc = ymm_stream_playerStart(STREAM_SLOT_MAIN, url, STREAM_START_MODE);
  slot_in_use = !rc;
  return vendor_call_end(&call, rc);
}

int vendor_stop(void) {
  direct_stream = NULL;
  const struct vendor_call call = vendor_call_begin(VENDOR_STOP);
  __atomic_store_n(&stop_asked_ms, monotonic_ms() | 1, __ATOMIC_RELEASE);
  if (from_http && close_our_side) close_our_side();
  hold_while_stuck_switch_is_on();
  const int rc = ymm_stream_playerStop(STREAM_SLOT_MAIN);
  __atomic_store_n(&stop_asked_ms, 0, __ATOMIC_RELEASE);
  slot_in_use = 0;
  return vendor_call_end(&call, rc);
}

void vendor_close_source_with(void (*close_source)(void)) {
  close_our_side = close_source;
}

int64_t vendor_stop_waited_ms(void) {
  const int64_t since_ms = __atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE);
  return since_ms ? monotonic_ms() - since_ms : 0;
}

int vendor_stop_is_lost(int64_t waited_ms, int reading) {
  return waited_ms >= (reading ? VENDOR_STOP_LOST_IN_READ_MS : VENDOR_STOP_LOST_MS);
}

int vendor_call_is_lost(int64_t running_ms, int64_t since_last_read_ms) {
  if (running_ms >= VENDOR_CALL_LONGEST_MS) return 1;
  return running_ms >= VENDOR_CALL_LOST_MS && since_last_read_ms >= VENDOR_CALL_LOST_MS;
}

int vendor_stopped_for_good(void) {
  const char *name;
  const int64_t running_ms = vendor_call_running_ms(&name);
  const int64_t waited_ms = vendor_stop_waited_ms();
  const int64_t quiet_ms = monotonic_ms() - __atomic_load_n(&read_ended_ms, __ATOMIC_ACQUIRE);
  if (!waited_ms) return strcmp(name, "STOP") && vendor_call_is_lost(running_ms, quiet_ms);
  const int reading = __atomic_load_n(&reads_under_way, __ATOMIC_ACQUIRE);
  return vendor_stop_is_lost(reading || quiet_ms > waited_ms ? waited_ms : quiet_ms, reading);
}

int vendor_pause(void) {
  if (still_opening()) return refuse(VENDOR_PAUSE, "opening");
  return trick(VENDOR_PAUSE, TRICK_PAUSE, 0);
}

int vendor_resume(void) {
  return trick(VENDOR_RESUME, TRICK_RESUME, 0);
}

int vendor_seek(int to_ms) {
  if (from_http) return refuse(VENDOR_SEEK, "http");
  return trick(VENDOR_SEEK, TRICK_SEEK_MS, to_ms);
}

int vendor_speed(int speed) {
  if (from_http) return refuse(VENDOR_SPEED, "http");
  return trick(VENDOR_SPEED, vendor_speed_mode(speed), abs(speed));
}

int vendor_speed_mode(int speed) {
  return speed == 1 ? TRICK_RESUME : speed > 1 ? TRICK_FORWARD : TRICK_BACKWARD;
}

int vendor_status(int *mode) {
  return ymm_stream_playerGetStatus(STREAM_SLOT_MAIN, mode, NULL);
}

int vendor_place(uint32_t *milliseconds) {
  return ymm_stream_playerGetPlaytime(STREAM_SLOT_MAIN, milliseconds);
}

int vendor_total(uint32_t *milliseconds) {
  return ymm_stream_playerGetTotalTime(STREAM_SLOT_MAIN, milliseconds);
}

int vendor_file_length(uint64_t *bytes) {
  direct_stream = NULL;
  char *stream = ymm_stream_handle_get(STREAM_SLOT_MAIN);
  int64_t length = 0;
  if (!stream || from_http || ymm_stream_getLength(stream, &length) || length < 0) return 1;
  if (vendor_library_growth() == VENDOR_GROWTH_DIRECT && layout_is_known(stream, length))
    direct_stream = stream;
  *bytes = (uint64_t)length;
  return 0;
}

int vendor_requires_reopen(void) {
  return direct_stream == NULL;
}

static enum vendor_growth_mode length_mode(const unsigned char *code) {
  if (!code) return VENDOR_GROWTH_UNKNOWN;
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  char hex[2 * SHA256_BYTES + 1];
  sha256_start(&hash);
  sha256_add(&hash, code, LENGTH_CODE_BYTES);
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  if (!strcmp(hex, length_code_sha256)) return VENDOR_GROWTH_DIRECT;
  if (!strcmp(hex, reopen_2622_sha256)) return VENDOR_GROWTH_REOPEN_2622;
  return VENDOR_GROWTH_UNKNOWN;
}

int vendor_length_code_known(const unsigned char *code) {
  return length_mode(code) == VENDOR_GROWTH_DIRECT;
}

int vendor_reads_now(void) {
  return __atomic_load_n(&reads_under_way, __ATOMIC_ACQUIRE) != 0;
}

int vendor_grow(uint64_t bytes, uint32_t total_ms) {
  if (!direct_stream || from_http || bytes > INT64_MAX) return VENDOR_REFUSED;
  char *stream = ymm_stream_handle_get(STREAM_SLOT_MAIN);
  if (stream != direct_stream) {
    direct_stream = NULL;
    return VENDOR_REFUSED;
  }
  pthread_mutex_t *lock = (pthread_mutex_t *)(void *)(stream + STREAM_LOCK);
  if (pthread_mutex_trylock(lock)) return VENDOR_BUSY;
  const int rc = grow_locked(stream, (int64_t)bytes, total_ms);
  pthread_mutex_unlock(lock);
  if (rc == VENDOR_REFUSED) direct_stream = NULL;
  return rc;
}

void vendor_wait_at_the_end(int waits) {
  __atomic_store_n(&waits_at_the_end, waits, __ATOMIC_RELEASE);
}

int ymm_stream_read(void *stream, int size, void *bytes, int *got) {
  static int (*real_read)(void *, int, void *, int *);
  if (!real_read) *(void **)&real_read = dlsym(RTLD_NEXT, "ymm_stream_read");
  if (!real_read || __atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE)) return READ_FAILED;
  __atomic_add_fetch(&reads_under_way, 1, __ATOMIC_ACQ_REL);
  const int rc = real_read(stream, size, bytes, got);
  const int in_a_stop = __atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE) != 0;
  if (rc != END_OF_FILE || in_a_stop) {
    __atomic_store_n(&read_ended_ms, monotonic_ms(), __ATOMIC_RELEASE);
  }
  __atomic_sub_fetch(&reads_under_way, 1, __ATOMIC_ACQ_REL);
  const int waits = rc == END_OF_FILE && __atomic_load_n(&waits_at_the_end, __ATOMIC_ACQUIRE);
  if (!waits || !plays_at_normal_speed()) return rc;
  usleep(END_POLL_US);
  *got = 0;
  return READ_FOUND;
}

int ymm_stream_waitPlayFinished(void *stream) {
  static int (*real_wait)(void *);
  if (!real_wait) *(void **)&real_wait = dlsym(RTLD_NEXT, "ymm_stream_waitPlayFinished");
  if (!real_wait || __atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE)) return 0;
  return real_wait(stream);
}

static int layout_is_known(const char *stream, int64_t length) {
  int64_t held = 0;
  int64_t last_picture = 0;
  uint32_t total_ms = 0;
  uint32_t held_ms = 0;
  if (vendor_total(&total_ms)) return 0;
  memcpy(&held, stream + STREAM_LENGTH, sizeof held);
  memcpy(&held_ms, stream + STREAM_TOTAL_MS, sizeof held_ms);
  memcpy(&last_picture, stream + STREAM_LAST_PICTURE, sizeof last_picture);
  const int picture_fits = last_picture > 0 && last_picture < length;
  return held == length && total_ms > 0 && held_ms == total_ms && picture_fits;
}

#if defined(__arm__) || defined(TEST_ARM_LENGTH_SYMBOL)
enum vendor_growth_mode vendor_library_growth(void) {
  const uintptr_t code = (uintptr_t)dlsym(RTLD_NEXT, "ymm_stream_getLength");
  return length_mode((const unsigned char *)(code & ~THUMB_BIT));
}
#else
enum vendor_growth_mode vendor_library_growth(void) {
  /* The host player fixtures supply a complete synthetic stream. */
  return VENDOR_GROWTH_DIRECT;
}
#endif

static int grow_locked(char *stream, int64_t bytes, uint32_t total_ms) {
  int64_t length = 0;
  int64_t last_picture = 0;
  memcpy(&length, stream + STREAM_LENGTH, sizeof length);
  memcpy(&last_picture, stream + STREAM_LAST_PICTURE, sizeof last_picture);
  if (length <= 0 || last_picture <= 0 || last_picture >= length) return VENDOR_REFUSED;
  if (bytes <= length) return 0;
  last_picture += bytes - length;
  memcpy(stream + STREAM_LENGTH, &bytes, sizeof bytes);
  memcpy(stream + STREAM_LAST_PICTURE, &last_picture, sizeof last_picture);
  if (total_ms) memcpy(stream + STREAM_TOTAL_MS, &total_ms, sizeof total_ms);
  return 0;
}

static int plays_at_normal_speed(void) {
  int mode = MODE_UNKNOWN;
  return !vendor_status(&mode) && mode == VENDOR_MODE_PLAYING;
}

static void stop_forgotten_stream(void) {
  printf("FREETVBOXD PLAYER VENDOR STOP_BEFORE_START RC=%d\n", vendor_stop());
}

static int trick(enum vendor_call_kind kind, int mode, int argument) {
  const struct vendor_call call = vendor_call_begin(kind);
  return vendor_call_end(&call, ymm_stream_playerSetTrickMode(STREAM_SLOT_MAIN, mode, argument));
}

static int refuse(enum vendor_call_kind kind, const char *reason) {
  vendor_call_refused(kind, reason);
  return VENDOR_REFUSED;
}

static int still_opening(void) {
  int mode = MODE_UNKNOWN;
  return !vendor_status(&mode) && mode == VENDOR_MODE_OPENING;
}

static void hold_while_stuck_switch_is_on(void) {
  if (access(PLAYER_STUCK_SWITCH, F_OK)) return;
  printf("FREETVBOXD PLAYER HELD_BY=%s\n", PLAYER_STUCK_SWITCH);
  while (!access(PLAYER_STUCK_SWITCH, F_OK)) usleep(STUCK_POLL_US);
}
