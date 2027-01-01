#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "growing_feed.h"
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
#define SHORT_READ_GAP_MS 70
#define LENGTH_CODE_BYTES 30
#define STREAM_LENGTH 48
#define STREAM_TOTAL_MS 47972
#define STREAM_LAST_PICTURE 48040
#define STREAM_LOCK 48244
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
static int64_t stop_asked_ms;
static int reads_under_way;
static int64_t read_ended_ms;
static int64_t bytes_given_ms;
static unsigned reads_given;
static unsigned spaced_reads;
static int from_http;
static int slot_in_use;
static int waits_at_the_end;
static int layout_known;
static char *direct_stream;
static int trick_under_way;
static int play_ended;
static struct growing_feed feed;
static pthread_mutex_t feed_lock = PTHREAD_MUTEX_INITIALIZER;
static void (*close_our_side)(void);

static int layout_is_known(const char *stream, int64_t length);
static int library_is_known(void);
static void length_code_sum(const unsigned char *code, char hex[2 * SHA256_BYTES + 1]);
static int grow_locked(char *stream, int64_t bytes, uint32_t total_ms);
static int plays_at_normal_speed(void);
static void stop_forgotten_stream(void);
static int trick(enum vendor_call_kind kind, int mode, int argument);
static int refuse(enum vendor_call_kind kind, const char *reason);
static int still_opening(void);
static int start(const char *url, const char *written_path);
static void be_ready_for_the_end(const char *path);
static void hold_while_stuck_switch_is_on(void);
static void close_the_feed(void);
static void space_a_short_read(int is_short);
static void tell_spaced_reads(void);
static void note_library_bytes(const void *bytes, int got);
static int read_past_the_library(void *stream, int size, void *bytes, int *got);
static int feed_from_the_file(void *stream, int size, void *bytes, int *got);
static int library_offset(void *stream, uint64_t *offset);
static int switch_is_on(const char *path);

int vendor_start(const char *url) {
  return start(url, NULL);
}

int vendor_start_written(const char *url, const char *path) {
  return start(url, path);
}

int vendor_stop(void) {
  const struct vendor_call call = vendor_call_begin(VENDOR_STOP);
  __atomic_store_n(&stop_asked_ms, monotonic_ms() | 1, __ATOMIC_RELEASE);
  if (from_http && close_our_side) close_our_side();
  hold_while_stuck_switch_is_on();
  const int rc = ymm_stream_playerStop(STREAM_SLOT_MAIN);
  close_the_feed();
  __atomic_store_n(&stop_asked_ms, 0, __ATOMIC_RELEASE);
  slot_in_use = 0;
  tell_spaced_reads();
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

unsigned vendor_spaced_reads(void) {
  return __atomic_load_n(&spaced_reads, __ATOMIC_ACQUIRE);
}

int vendor_play_ended(void) {
  return __atomic_load_n(&play_ended, __ATOMIC_ACQUIRE);
}

int vendor_place(uint32_t *milliseconds) {
  return ymm_stream_playerGetPlaytime(STREAM_SLOT_MAIN, milliseconds);
}

int vendor_total(uint32_t *milliseconds) {
  return ymm_stream_playerGetTotalTime(STREAM_SLOT_MAIN, milliseconds);
}

int vendor_file_length(uint64_t *bytes) {
  layout_known = 0;
  direct_stream = NULL;
  char *stream = ymm_stream_handle_get(STREAM_SLOT_MAIN);
  int64_t length = 0;
  if (!stream || from_http || ymm_stream_getLength(stream, &length) || length < 0) return 1;
  layout_known = !switch_is_on(PLAYER_OTHER_LIBRARY_SWITCH) && library_is_known() &&
    layout_is_known(stream, length);
  if (layout_known) direct_stream = stream;
  *bytes = (uint64_t)length;
  return 0;
}

static const char reopen_2622_sha256[] =
  "71ecaa9e9fa04fce38ed29d37ee5799575a75c52430811a750abd5a661f7aa6d";
int vendor_requires_reopen(void) { return !layout_known; }
static enum vendor_growth_mode length_mode(const unsigned char *code) {
  if (!code) return VENDOR_GROWTH_UNKNOWN;
  char hex[2 * SHA256_BYTES + 1];
  length_code_sum(code, hex);
  if (!strcmp(hex, length_code_sha256)) return VENDOR_GROWTH_DIRECT;
  if (!strcmp(hex, reopen_2622_sha256)) return VENDOR_GROWTH_REOPEN_2622;
  return VENDOR_GROWTH_UNKNOWN;
}
int vendor_length_code_known(const unsigned char *code) { return length_mode(code) == VENDOR_GROWTH_DIRECT; }

void vendor_length_code_text(const unsigned char *code, char text[VENDOR_LIBRARY_TEXT]) {
  char hex[2 * SHA256_BYTES + 1];
  length_code_sum(code, hex);
  snprintf(text, VENDOR_LIBRARY_TEXT, "%.*s", VENDOR_LIBRARY_TEXT - 1, hex);
}

static void length_code_sum(const unsigned char *code, char hex[2 * SHA256_BYTES + 1]) {
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  sha256_start(&hash);
  sha256_add(&hash, code, LENGTH_CODE_BYTES);
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
}

int vendor_reads_now(void) {
  return __atomic_load_n(&reads_under_way, __ATOMIC_ACQUIRE) != 0;
}

int vendor_grow(uint64_t bytes, uint32_t total_ms) {
  char *stream = ymm_stream_handle_get(STREAM_SLOT_MAIN);
  if (!stream || from_http || !layout_known || stream != direct_stream) return VENDOR_REFUSED;
  pthread_mutex_t *lock = (pthread_mutex_t *)(void *)(stream + STREAM_LOCK);
  if (pthread_mutex_trylock(lock)) return VENDOR_BUSY;
  const int rc = grow_locked(stream, (int64_t)bytes, total_ms);
  if (rc == VENDOR_REFUSED) { layout_known = 0; direct_stream = NULL; }
  pthread_mutex_unlock(lock);
  return rc;
}

int vendor_feed_from(const char *path) {
  if (from_http || layout_known || switch_is_on(PLAYER_NO_FEED_SWITCH)) return VENDOR_REFUSED;
  if (growing_feed_is_open(&feed)) return vendor_feed_failed() ? VENDOR_REFUSED : 0;
  return growing_feed_open(&feed, path) ? VENDOR_REFUSED : 0;
}

void vendor_feed_end(void) {
  close_the_feed();
}

int vendor_feed_failed(void) {
  return growing_feed_failed(&feed);
}

void vendor_wait_at_the_end(int waits) {
  __atomic_store_n(&waits_at_the_end, waits, __ATOMIC_RELEASE);
}

int ymm_stream_read(void *stream, int size, void *bytes, int *got) {
  static int (*real_read)(void *, int, void *, int *);
  if (!real_read) *(void **)&real_read = dlsym(RTLD_NEXT, "ymm_stream_read");
  if (!real_read || __atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE)) return READ_FAILED;
  __atomic_add_fetch(&reads_under_way, 1, __ATOMIC_ACQ_REL);
  const int library_rc = real_read(stream, size, bytes, got);
  const int in_a_trick = __atomic_load_n(&trick_under_way, __ATOMIC_ACQUIRE);
  if (library_rc == READ_FOUND && !from_http) note_library_bytes(bytes, *got);
  const int feeds = library_rc == END_OF_FILE && !in_a_trick;
  const int rc = feeds ? read_past_the_library(stream, size, bytes, got) : library_rc;
  const int in_a_stop = __atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE) != 0;
  if (rc != END_OF_FILE || in_a_stop) {
    __atomic_store_n(&read_ended_ms, monotonic_ms(), __ATOMIC_RELEASE);
  }
  __atomic_sub_fetch(&reads_under_way, 1, __ATOMIC_ACQ_REL);
  const int is_short = feeds ? feed.reached_the_end : *got < size;
  const int gives = rc == READ_FOUND && !from_http && *got > 0;
  if (gives) space_a_short_read(is_short && !in_a_trick);
  const int waits = rc == END_OF_FILE && !vendor_feed_failed() &&
    __atomic_load_n(&waits_at_the_end, __ATOMIC_ACQUIRE);
  if (!waits || !plays_at_normal_speed()) return rc;
  usleep(END_POLL_US);
  *got = 0;
  return READ_FOUND;
}

int ymm_stream_waitPlayFinished(void *stream) {
  static int (*real_wait)(void *);
  if (!real_wait) *(void **)&real_wait = dlsym(RTLD_NEXT, "ymm_stream_waitPlayFinished");
  if (!real_wait || __atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE)) return 0;
  const int rc = real_wait(stream);
  __atomic_store_n(&play_ended, 1, __ATOMIC_RELEASE);
  return rc;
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

static int start(const char *url, const char *written_path) {
  if (slot_in_use) stop_forgotten_stream();
  const struct vendor_call call = vendor_call_begin(VENDOR_START);
  vendor_wait_at_the_end(0);
  layout_known = 0;
  direct_stream = NULL;
  __atomic_store_n(&play_ended, 0, __ATOMIC_RELEASE);
  close_the_feed();
  from_http = !strncmp(url, HTTP_ADDRESS, strlen(HTTP_ADDRESS));
  if (written_path) be_ready_for_the_end(written_path);
  const int rc = ymm_stream_playerStart(STREAM_SLOT_MAIN, url, STREAM_START_MODE);
  slot_in_use = !rc;
  return vendor_call_end(&call, rc);
}

#if defined(__arm__) || defined(TEST_ARM_LENGTH_SYMBOL)
static const unsigned char *length_code(void) {
  const uintptr_t code = (uintptr_t)dlsym(RTLD_NEXT, "ymm_stream_getLength");
  return (const unsigned char *)(code & ~THUMB_BIT);
}

enum vendor_growth_mode vendor_library_growth(void) { return length_mode(length_code()); }
static int library_is_known(void) {
  const unsigned char *const code = length_code();
  return code && vendor_length_code_known(code);
}

void vendor_library_text(char text[VENDOR_LIBRARY_TEXT]) {
  const unsigned char *const code = length_code();
  if (code) vendor_length_code_text(code, text);
  else snprintf(text, VENDOR_LIBRARY_TEXT, "none");
}
#else
enum vendor_growth_mode vendor_library_growth(void) { return VENDOR_GROWTH_DIRECT; }
static int library_is_known(void) {
  return 1;
}

void vendor_library_text(char text[VENDOR_LIBRARY_TEXT]) {
  snprintf(text, VENDOR_LIBRARY_TEXT, "none");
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
  __atomic_store_n(&trick_under_way, mode != TRICK_PAUSE, __ATOMIC_RELEASE);
  const int rc = ymm_stream_playerSetTrickMode(STREAM_SLOT_MAIN, mode, argument);
  __atomic_store_n(&trick_under_way, 0, __ATOMIC_RELEASE);
  return vendor_call_end(&call, rc);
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

static void be_ready_for_the_end(const char *path) {
  const int known = library_is_known() && !switch_is_on(PLAYER_OTHER_LIBRARY_SWITCH);
  if (!known && !switch_is_on(PLAYER_NO_FEED_SWITCH)) growing_feed_open(&feed, path);
  vendor_wait_at_the_end(1);
}

static void space_a_short_read(int is_short) {
  const int64_t since_ms = monotonic_ms() - __atomic_load_n(&bytes_given_ms, __ATOMIC_ACQUIRE);
  const int too_soon = is_short && since_ms >= 0 && since_ms < SHORT_READ_GAP_MS;
  if (too_soon && plays_at_normal_speed()) {
    __atomic_add_fetch(&spaced_reads, 1, __ATOMIC_ACQ_REL);
    usleep((SHORT_READ_GAP_MS - since_ms) * 1000);
  }
  __atomic_add_fetch(&reads_given, 1, __ATOMIC_ACQ_REL);
  __atomic_store_n(&bytes_given_ms, monotonic_ms(), __ATOMIC_RELEASE);
}

static void tell_spaced_reads(void) {
  const unsigned given = __atomic_exchange_n(&reads_given, 0, __ATOMIC_ACQ_REL);
  const unsigned spaced = __atomic_exchange_n(&spaced_reads, 0, __ATOMIC_ACQ_REL);
  if (given) printf("FREETVBOXD PLAYER FILE_READS=%u SPACED=%u\n", given, spaced);
}

static void close_the_feed(void) {
  pthread_mutex_lock(&feed_lock);
  growing_feed_reset(&feed);
  pthread_mutex_unlock(&feed_lock);
}

static void note_library_bytes(const void *bytes, int got) {
  pthread_mutex_lock(&feed_lock);
  growing_feed_note(&feed, bytes, got);
  pthread_mutex_unlock(&feed_lock);
}

static int read_past_the_library(void *stream, int size, void *bytes, int *got) {
  if (!growing_feed_is_open(&feed) || !plays_at_normal_speed()) return END_OF_FILE;
  pthread_mutex_lock(&feed_lock);
  const int stopping = __atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE) != 0;
  const int feeds = !stopping && growing_feed_is_open(&feed) && !vendor_feed_failed();
  const int rc = feeds ? feed_from_the_file(stream, size, bytes, got) : END_OF_FILE;
  pthread_mutex_unlock(&feed_lock);
  return rc;
}

static int feed_from_the_file(void *stream, int size, void *bytes, int *got) {
  const int began = !feed.joined;
  uint64_t offset = 0;
  const int known = !library_offset(stream, &offset);
  const int fed = growing_feed_read(&feed, known ? offset : 0, bytes, size);
  if (fed < 0) printf("FREETVBOXD PLAYER GROWING FEED_REFUSED OFFSET=%llu KNOWN=%d\n",
    (unsigned long long)offset, known);
  else if (began) printf("FREETVBOXD PLAYER GROWING FEED_BEGINS OFFSET=%llu\n",
    (unsigned long long)offset);
  if (fed <= 0) return END_OF_FILE;
  *got = fed;
  return READ_FOUND;
}

static int library_offset(void *stream, uint64_t *offset) {
  static int (*tell)(void *, int64_t *);
  if (!tell) *(void **)&tell = dlsym(RTLD_NEXT, "ymm_stream_getOffset");
  int64_t told = 0;
  if (!tell || tell(stream, &told) || told <= 0) return 1;
  *offset = (uint64_t)told;
  return 0;
}

static int switch_is_on(const char *path) {
  return !access(path, F_OK);
}
