#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include "timeshift_readers.h"
#include "vendor_player_2622.h"

static void *pretend_dlsym(void *library, const char *name);
#define dlsym pretend_dlsym
static char stuck_switch[64];
#define PLAYER_STUCK_SWITCH stuck_switch
#include "../vendor_player.c"
#undef dlsym

#define LIBRARY_PATH "vendor-harvest/home/hybroad/lib/libzebra.so"
#define LENGTH_CODE_ADDRESS 0xae088L
#define NO_DATA_YET (-88)
#define FOUND 0
#define PRETEND_STREAM_BYTES 48500
#define PRETEND_LENGTH 5000000000LL
#define PRETEND_TOTAL_MS 600000U
#define LIMIT_MS 10000
#define VENDOR_READ_BYTES 42112
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
#define SLOW_START_US 250000
#define SLOW_LINE "VENDOR SLOW CALL=START"
#define REFUSAL_LINE "VENDOR REFUSED CALL=SEEK REASON=http"

static pthread_t reader;
static int reader_runs;
static int reading;
static int leaves_at_failure;
static volatile int let_go;
static int data_comes;
static int reads_after_stop;
static int ends_with_a_wait;
static int drains;
static int file_ends;
static int stop_comes_in_the_read;
static int read_holds;
static char library_stream[PRETEND_STREAM_BYTES] __attribute__((aligned(16)));
static int64_t told_length = PRETEND_LENGTH;
static int failures;
static int start_us;
static int trick_mode;
static int stops;
static int sources_closed;
static int closed_at_stop;
static int trick_argument;
static int mode_now = TRICK_RESUME;

static void test_stop_while_the_library_looks_for_a_time_stamp(void);
static void test_reads_work_again_after_a_stop(void);
static void test_a_stop_that_never_comes_back_is_seen(void);
static void test_a_slow_call_is_counted_and_logged_once(void);
static void test_a_seek_and_a_speed_need_a_file(void);
static void test_a_pause_waits_for_the_opening(void);
static void test_the_trick_calls(void);
static void test_a_start_closes_the_old_stream(void);
static void test_a_live_pause_with_few_bytes(void);
static int connect_sides(int sides[2]);
static void *send_few_bytes(void *argument);
static void *read_like_the_library(void *argument);
static void test_our_side_closes_before_a_stop(void);
static void note_closed_source(void);
static int lines_written(void (*work)(void), const char *wanted);
static void start_slowly_twice(void);
static void seek_twice(void);
static int described(const char *wanted);
static void test_a_read_under_way_gets_more_time(void);
static void test_the_switch_of_the_tester_holds_a_stop(void);
static void test_a_stop_ends_the_wait_for_the_last_picture(void);
static void test_the_end_of_a_file_waits_for_the_last_picture(void);
static void test_a_growing_file_waits_at_its_end(void);
static void test_a_wait_at_the_live_end_does_not_hide_a_call_that_hangs(void);
static int call_of_a_minute_is_lost(void);
static void test_the_length_grows(void);
static void test_a_read_that_hangs_does_not_hold_the_growth(void);
static void test_any_doubt_about_the_library_stops_the_growth(void);
static void test_the_code_with_the_place_of_the_lock(void);
static void put_in_library(int offset, const void *value, size_t size);
static int grows_with(int offset, const void *value, size_t size);
static void *read_for_ever(void *argument);
static void hold_the_stream(void);
static void fill_library_stream(void);
static void open_stream(void);
static void *look_for_a_time_stamp(void *argument);
static void *stop(void *argument);
static int real_read(void *stream, int size, void *bytes, int *got);
static int real_wait(void *stream);
static void expect(int condition, const char *what);

int main(void) {
  signal(SIGPIPE, SIG_IGN);
  snprintf(stuck_switch, sizeof stuck_switch, "/tmp/player-stuck-%d", (int)getpid());
  test_stop_while_the_library_looks_for_a_time_stamp();
  test_reads_work_again_after_a_stop();
  test_a_stop_that_never_comes_back_is_seen();
  test_a_slow_call_is_counted_and_logged_once();
  test_a_seek_and_a_speed_need_a_file();
  test_a_pause_waits_for_the_opening();
  test_the_trick_calls();
  test_a_start_closes_the_old_stream();
  test_a_live_pause_with_few_bytes();
  test_our_side_closes_before_a_stop();
  test_a_read_under_way_gets_more_time();
  test_the_switch_of_the_tester_holds_a_stop();
  test_a_stop_ends_the_wait_for_the_last_picture();
  test_the_end_of_a_file_waits_for_the_last_picture();
  test_a_growing_file_waits_at_its_end();
  test_a_wait_at_the_live_end_does_not_hide_a_call_that_hangs();
  test_the_length_grows();
  test_a_read_that_hangs_does_not_hold_the_growth();
  test_any_doubt_about_the_library_stops_the_growth();
  test_the_code_with_the_place_of_the_lock();
  if (failures) return 1;
  printf("vendor player: all passed\n");
  return 0;
}

static void test_stop_while_the_library_looks_for_a_time_stamp(void) {
  leaves_at_failure = 1;
  open_stream();
  usleep(20000);
  pthread_t thread;
  pthread_create(&thread, NULL, stop, NULL);
  const int64_t began_ms = monotonic_ms();
  while (reading && monotonic_ms() - began_ms < LIMIT_MS) usleep(1000);
  expect(!reading, "a stop frees a library that waits for a time stamp");
  let_go = 1;
  pthread_join(thread, NULL);
  expect(!vendor_stop_waited_ms(), "and nothing is waiting after it");
}

static void test_reads_work_again_after_a_stop(void) {
  int got = 0;
  char bytes[8];
  data_comes = 1;
  reads_after_stop = 0;
  expect(ymm_stream_read(NULL, sizeof bytes, bytes, &got) == FOUND && got == 8,
    "the next stream reads its data");
  expect(reads_after_stop == 1, "from the library");
  data_comes = 0;
}

static void test_a_stop_that_never_comes_back_is_seen(void) {
  leaves_at_failure = 0;
  open_stream();
  pthread_t thread;
  pthread_create(&thread, NULL, stop, NULL);
  const int64_t began_ms = monotonic_ms();
  while (vendor_stop_waited_ms() < 50 && monotonic_ms() - began_ms < LIMIT_MS) usleep(1000);
  expect(vendor_stop_waited_ms() >= 50, "the time of a stop that hangs goes up");
  let_go = 1;
  pthread_join(thread, NULL);
  expect(!vendor_stop_waited_ms(), "and is 0 when the stop comes back");
}

static void test_a_slow_call_is_counted_and_logged_once(void) {
  start_us = SLOW_START_US;
  expect(lines_written(start_slowly_twice, SLOW_LINE) == 1, "two slow calls write one line");
  start_us = 0;
  const char *name;
  expect(!vendor_call_running_ms(&name) && !strcmp(name, "NONE"), "no call runs after it");
  expect(described("CALL=START COUNT=2 "), "both starts are counted");
  expect(described("SLOW=2 "), "both as slow");
}

static void test_a_seek_and_a_speed_need_a_file(void) {
  vendor_start("http://127.0.0.1:9990/one");
  trick_mode = 0;
  expect(lines_written(seek_twice, REFUSAL_LINE) == 1, "two refusals write one line");
  expect(described("REFUSED=2 "), "both are counted");
  expect(vendor_speed(2) == VENDOR_REFUSED && vendor_seek(1) == VENDOR_REFUSED && !trick_mode,
    "nothing reaches the library");
  vendor_start("file:///one");
  mode_now = VENDOR_MODE_OPENING;
  expect(!vendor_seek(8000) && trick_argument == 8000, "a seek while a file opens goes out");
}

static void test_a_pause_waits_for_the_opening(void) {
  trick_mode = 0;
  mode_now = VENDOR_MODE_OPENING;
  expect(vendor_pause() == VENDOR_REFUSED && !trick_mode, "a pause in an opening is refused");
  mode_now = TRICK_RESUME;
  expect(!vendor_pause() && trick_mode == TRICK_PAUSE, "and goes out after it");
}

static void test_a_start_closes_the_old_stream(void) {
  vendor_start("file:///one");
  const int before = stops;
  vendor_start("file:///two");
  expect(stops == before + 1, "a start stops the stream that is still open");
  vendor_stop();
  const int after = stops;
  vendor_start("file:///three");
  expect(stops == after, "and only that");
}

static void test_our_side_closes_before_a_stop(void) {
  vendor_close_source_with(note_closed_source);
  vendor_start("http://127.0.0.1:9990/one");
  sources_closed = 0;
  vendor_stop();
  expect(sources_closed == 1 && closed_at_stop == 1, "our side of an http stream closes first");
  vendor_start("file:///one");
  vendor_stop();
  expect(sources_closed == 1, "a file has no side of ours");
  vendor_close_source_with(NULL);
}

static void test_a_live_pause_with_few_bytes(void) {
  int sides[2];
  pthread_t sender;
  expect(!connect_sides(sides), "a connection");
  expect(!timeshift_readers_add(sides[0]), "the live pause stream");
  vendor_close_source_with(timeshift_readers_cut);
  vendor_start("http://127.0.0.1:9990/timeshift/stream?from_ms=1");
  pthread_create(&sender, NULL, send_few_bytes, &sides[0]);
  reader_runs = 1;
  pthread_create(&reader, NULL, read_like_the_library, &sides[1]);
  usleep(100000);
  const int64_t began_ms = monotonic_ms();
  vendor_stop();
  expect(monotonic_ms() - began_ms < 2000, "a stop does not wait for a source with few bytes");
  pthread_join(sender, NULL);
  timeshift_readers_remove(sides[0]);
  vendor_close_source_with(NULL);
  close(sides[0]);
  close(sides[1]);
}

static int connect_sides(int sides[2]) {
  struct sockaddr_in address = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t size = sizeof address;
  const int listener = socket(AF_INET, SOCK_STREAM, 0);
  sides[1] = socket(AF_INET, SOCK_STREAM, 0);
  const int failed = bind(listener, (struct sockaddr *)&address, sizeof address) ||
    listen(listener, 1) || getsockname(listener, (struct sockaddr *)&address, &size) ||
    connect(sides[1], (struct sockaddr *)&address, sizeof address);
  sides[0] = failed ? -1 : accept(listener, NULL, NULL);
  close(listener);
  return sides[0] < 0;
}

static void *send_few_bytes(void *argument) {
  const int side = *(int *)argument;
  const char packet[50] = {0};
  for (int i = 0; i < 100 && send(side, packet, sizeof packet, SEND_FLAGS) > 0; i++) usleep(100000);
  return argument;
}

static void *read_like_the_library(void *argument) {
  static char data[VENDOR_READ_BYTES];
  size_t used = 0;
  ssize_t got = 1;
  while (used < sizeof data && got > 0) {
    got = recv(*(int *)argument, data + used, sizeof data - used, 0);
    if (got > 0) used += (size_t)got;
  }
  return argument;
}

static void note_closed_source(void) {
  expect(__atomic_load_n(&stop_asked_ms, __ATOMIC_ACQUIRE) != 0,
    "with new reads refused already");
  sources_closed++;
}

static void test_the_trick_calls(void) {
  vendor_pause();
  expect(trick_mode == 5 && !trick_argument, "a pause");
  vendor_resume();
  expect(trick_mode == 4 && !trick_argument, "a resume");
  vendor_seek(7000);
  expect(trick_mode == 9 && trick_argument == 7000, "a seek");
  vendor_speed(1);
  expect(trick_mode == 4 && trick_argument == 1, "normal speed");
  vendor_speed(4);
  expect(trick_mode == 6 && trick_argument == 4, "forward");
  vendor_speed(-8);
  expect(trick_mode == 7 && trick_argument == 8, "backward");
}

static int lines_written(void (*work)(void), const char *wanted) {
  FILE *kept = tmpfile();
  fflush(stdout);
  const int terminal = dup(STDOUT_FILENO);
  dup2(fileno(kept), STDOUT_FILENO);
  work();
  fflush(stdout);
  dup2(terminal, STDOUT_FILENO);
  close(terminal);
  rewind(kept);
  int lines = 0;
  char line[256];
  while (fgets(line, sizeof line, kept)) lines += strstr(line, wanted) != NULL;
  fclose(kept);
  return lines;
}

static void start_slowly_twice(void) {
  vendor_start("file:///one");
  vendor_start("file:///two");
}

static void seek_twice(void) {
  vendor_seek(4000);
  vendor_seek(8000);
}

static int described(const char *wanted) {
  char text[VENDOR_CALLS_TEXT];
  vendor_calls_describe(text, sizeof text);
  return strstr(text, wanted) != NULL;
}

static void test_a_read_under_way_gets_more_time(void) {
  expect(!vendor_stop_is_lost(VENDOR_STOP_LOST_MS - 1, 0), "a slow stop is not lost");
  expect(vendor_stop_is_lost(VENDOR_STOP_LOST_MS, 0), "a stop with no read is lost after 20 s");
  expect(!vendor_stop_is_lost(VENDOR_STOP_LOST_MS, 1), "a read of a slow disk can go on");
  expect(vendor_stop_is_lost(VENDOR_STOP_LOST_IN_READ_MS, 1), "for 60 s");
  stop_asked_ms = monotonic_ms() - 30000;
  read_ended_ms = monotonic_ms() - 100;
  expect(!vendor_stopped_for_good(), "a stop counts from the end of a long read");
  read_ended_ms = monotonic_ms() - 25000;
  expect(vendor_stopped_for_good(), "and is lost 20 s after it");
  stop_asked_ms = 0;
  expect(!vendor_call_is_lost(VENDOR_CALL_LOST_MS - 1, VENDOR_CALL_LOST_MS),
    "a slow start is not lost");
  expect(!vendor_call_is_lost(300000, 100), "nor a long seek that still reads");
  expect(vendor_call_is_lost(300000, VENDOR_CALL_LOST_MS), "60 s with no read is lost");
  expect(vendor_call_is_lost(VENDOR_CALL_LONGEST_MS, 100), "and 10 minutes also with reads");
  expect(!reads_under_way, "each read that began has ended");
  expect(!vendor_stopped_for_good(), "a player with no stop is not lost");
}

static void test_the_switch_of_the_tester_holds_a_stop(void) {
  leaves_at_failure = 1;
  open_stream();
  FILE *file = fopen(stuck_switch, "w");
  expect(file != NULL, "the switch can be made");
  if (file) fclose(file);
  pthread_t thread;
  pthread_create(&thread, NULL, stop, NULL);
  const int64_t began_ms = monotonic_ms();
  while (vendor_stop_waited_ms() < 300 && monotonic_ms() - began_ms < LIMIT_MS) usleep(1000);
  expect(vendor_stop_waited_ms() >= 300, "a stop waits while the switch is on");
  const char *name;
  expect(vendor_call_running_ms(&name) >= 200 && !strcmp(name, "STOP"), "and the log can name it");
  unlink(stuck_switch);
  pthread_join(thread, NULL);
  expect(!vendor_stop_waited_ms(), "and comes back when the switch goes");
}

static void test_a_stop_ends_the_wait_for_the_last_picture(void) {
  leaves_at_failure = 1;
  ends_with_a_wait = 1;
  open_stream();
  usleep(20000);
  pthread_t thread;
  pthread_create(&thread, NULL, stop, NULL);
  const int64_t began_ms = monotonic_ms();
  while (__atomic_load_n(&reading, __ATOMIC_SEQ_CST) && monotonic_ms() - began_ms < LIMIT_MS) {
    usleep(1000);
  }
  expect(!__atomic_load_n(&reading, __ATOMIC_SEQ_CST),
    "a stop frees a library that waits in a stored pause");
  let_go = 1;
  pthread_join(thread, NULL);
  ends_with_a_wait = 0;
}

static void test_the_end_of_a_file_waits_for_the_last_picture(void) {
  let_go = 1;
  drains = 0;
  expect(ymm_stream_waitPlayFinished(NULL) == FOUND && drains == 1,
    "the end of a file still waits for its last picture");
}

static void test_a_growing_file_waits_at_its_end(void) {
  char bytes[8];
  int got = 7;
  file_ends = 1;
  mode_now = TRICK_RESUME;
  expect(ymm_stream_read(NULL, sizeof bytes, bytes, &got) == END_OF_FILE,
    "a finished file ends");
  vendor_wait_at_the_end(1);
  expect(ymm_stream_read(NULL, sizeof bytes, bytes, &got) == FOUND && !got,
    "a file that grows gives no data and does not end");
  mode_now = TRICK_SEEK_MS;
  expect(ymm_stream_read(NULL, sizeof bytes, bytes, &got) == END_OF_FILE,
    "a seek still sees the end");
  mode_now = VENDOR_MODE_OPENING;
  expect(ymm_stream_read(NULL, sizeof bytes, bytes, &got) == END_OF_FILE,
    "an opening still sees the end");
  mode_now = TRICK_RESUME;
  vendor_start("file:///next");
  expect(ymm_stream_read(NULL, sizeof bytes, bytes, &got) == END_OF_FILE,
    "the next file does not wait");
  file_ends = 0;
}

static void test_a_wait_at_the_live_end_does_not_hide_a_call_that_hangs(void) {
  char bytes[8];
  int got = 0;
  mode_now = TRICK_RESUME;
  vendor_wait_at_the_end(1);
  file_ends = 1;
  read_ended_ms = monotonic_ms() - VENDOR_CALL_LOST_MS;
  expect(ymm_stream_read(NULL, sizeof bytes, bytes, &got) == FOUND && !got,
    "the library asks again at the live end");
  expect(call_of_a_minute_is_lost(), "and a call that hangs there still counts as lost");
  stop_asked_ms = monotonic_ms() - 100;
  expect(!vendor_stopped_for_good(), "a stop after a long wait there gets its full time");
  stop_asked_ms = 0;
  stop_comes_in_the_read = 1;
  ymm_stream_read(NULL, sizeof bytes, bytes, &got);
  expect(!vendor_stopped_for_good(), "a stop counts from a long read that finds the end");
  stop_comes_in_the_read = 0;
  stop_asked_ms = 0;
  file_ends = 0;
  data_comes = 1;
  ymm_stream_read(NULL, sizeof bytes, bytes, &got);
  expect(!call_of_a_minute_is_lost(), "a read with data starts the time again");
  data_comes = 0;
  vendor_wait_at_the_end(0);
}

static int call_of_a_minute_is_lost(void) {
  return vendor_call_is_lost(VENDOR_CALL_LOST_MS, monotonic_ms() - read_ended_ms);
}

static void test_the_length_grows(void) {
  fill_library_stream();
  int64_t length = 0;
  int64_t last_picture = 0;
  uint32_t total_ms = 0;
  uint64_t bytes = 0;
  expect(!vendor_file_length(&bytes) && bytes == PRETEND_LENGTH, "the length is told");
  expect(!vendor_grow(PRETEND_LENGTH + 1880, PRETEND_TOTAL_MS + 1000), "a longer file is taken");
  memcpy(&length, library_stream + STREAM_LENGTH, sizeof length);
  memcpy(&last_picture, library_stream + STREAM_LAST_PICTURE, sizeof last_picture);
  memcpy(&total_ms, library_stream + STREAM_TOTAL_MS, sizeof total_ms);
  expect(length == PRETEND_LENGTH + 1880 && last_picture == PRETEND_LENGTH + 880,
    "with its length and its last picture");
  expect(total_ms == PRETEND_TOTAL_MS + 1000, "and its time");
  told_length = length + 1;
  vendor_file_length(&bytes);
  expect(vendor_grow(PRETEND_LENGTH + 9999, PRETEND_TOTAL_MS) == VENDOR_REFUSED,
    "an unknown library is left alone");
  expect(!memcmp(&length, library_stream + STREAM_LENGTH, sizeof length), "with no write");
  fill_library_stream();
  told_length = PRETEND_LENGTH;
  expect(!vendor_file_length(&bytes) && !vendor_requires_reopen(), "direct layout validated");
  const int64_t invalid = 0;
  put_in_library(STREAM_LAST_PICTURE, &invalid, sizeof invalid);
  expect(vendor_grow(PRETEND_LENGTH + 1880, PRETEND_TOTAL_MS) == VENDOR_REFUSED &&
    vendor_requires_reopen(), "an invalidated last picture cancels the direct update");
  fill_library_stream();
  expect(!vendor_file_length(&bytes) && !vendor_requires_reopen(), "validated again");
  told_length = -1;
  expect(vendor_file_length(&bytes) && vendor_requires_reopen(), "a failed length clears approval");
  expect(vendor_grow(PRETEND_LENGTH + 1880, PRETEND_TOTAL_MS) == VENDOR_REFUSED,
    "a failed probe cannot leave an old stream writable");
  told_length = PRETEND_LENGTH;
}

static void test_a_read_that_hangs_does_not_hold_the_growth(void) {
  uint64_t bytes = 0;
  pthread_t thread;
  told_length = PRETEND_LENGTH;
  fill_library_stream();
  vendor_file_length(&bytes);
  let_go = 0;
  read_holds = 1;
  pthread_create(&thread, NULL, read_for_ever, NULL);
  while (__atomic_load_n(&read_holds, __ATOMIC_SEQ_CST) != 2) usleep(1000);
  expect(vendor_reads_now(), "the read is seen");
  expect(vendor_grow(PRETEND_LENGTH + 1880, PRETEND_TOTAL_MS) == VENDOR_BUSY,
    "the growth does not wait for a read that hangs");
  let_go = 1;
  pthread_join(thread, NULL);
  read_holds = 0;
  expect(!vendor_reads_now() && !vendor_grow(PRETEND_LENGTH + 1880, PRETEND_TOTAL_MS),
    "and goes on after it");
}

static void test_any_doubt_about_the_library_stops_the_growth(void) {
  const int64_t none = 0;
  const int64_t past_the_end = PRETEND_LENGTH + 1;
  const int64_t inside = PRETEND_LENGTH - 5000;
  const uint32_t no_time = 0;
  expect(grows_with(STREAM_LAST_PICTURE, &inside, sizeof inside), "a known library grows");
  expect(!grows_with(STREAM_LAST_PICTURE, &none, sizeof none), "no last picture");
  expect(!grows_with(STREAM_LAST_PICTURE, &past_the_end, sizeof past_the_end),
    "a last picture past the end");
  expect(!grows_with(STREAM_TOTAL_MS, &no_time, sizeof no_time), "no total time");
  expect(!grows_with(STREAM_LENGTH, &inside, sizeof inside), "another length");
}

static void test_the_code_with_the_place_of_the_lock(void) {
  unsigned char code[LENGTH_CODE_BYTES] = {0};
  expect(!vendor_length_code_known(code), "other code is not known");
  FILE *library = fopen(LIBRARY_PATH, "rb");
  if (!library) {
    printf("vendor player: code of the library skipped, no %s\n", LIBRARY_PATH);
    return;
  }
  char digest[2 * SHA256_BYTES + 1];
  if (sha256_file_hex(LIBRARY_PATH, digest, NULL)) {
    fclose(library);
    expect(0, "the vendor library is readable");
    return;
  }
  /* Only the exact M616T library has an alternate expected profile.
   * Retain the original positive signature test for the direct layout. */
  if (!strcmp(digest, LIBRARY_2622_SHA256)) {
    const int read = !fseek(library, LENGTH_2622_ADDRESS, SEEK_SET) &&
      fread(code, 1, sizeof code, library) == sizeof code;
    fclose(library);
    expect(read && length_mode(code) == VENDOR_GROWTH_REOPEN_2622 &&
      !vendor_length_code_known(code), "1.0.2622 uses public API reopening only");
    code[18]++;
    expect(length_mode(code) == VENDOR_GROWTH_UNKNOWN, "different code is not 1.0.2622");
    return;
  }
  const int read = !fseek(library, LENGTH_CODE_ADDRESS, SEEK_SET) &&
    fread(code, 1, sizeof code, library) == sizeof code;
  fclose(library);
  expect(read && vendor_length_code_known(code), "the code with the place of the lock is known");
  code[18]++;
  expect(!vendor_length_code_known(code), "another place of the lock is not");
}

static int grows_with(int offset, const void *value, size_t size) {
  uint64_t bytes = 0;
  told_length = PRETEND_LENGTH;
  fill_library_stream();
  put_in_library(offset, value, size);
  vendor_file_length(&bytes);
  return !vendor_grow(PRETEND_LENGTH + 1880, PRETEND_TOTAL_MS);
}

static void put_in_library(int offset, const void *value, size_t size) {
  memcpy(library_stream + offset, value, size);
}

static void *read_for_ever(void *argument) {
  char bytes[8];
  int got = 0;
  ymm_stream_read(library_stream, sizeof bytes, bytes, &got);
  return argument;
}

static void hold_the_stream(void) {
  pthread_mutex_t *lock = (pthread_mutex_t *)(void *)(library_stream + STREAM_LOCK);
  pthread_mutex_lock(lock);
  __atomic_store_n(&read_holds, 2, __ATOMIC_SEQ_CST);
  while (!let_go) usleep(1000);
  pthread_mutex_unlock(lock);
}

static void fill_library_stream(void) {
  const int64_t length = PRETEND_LENGTH;
  const int64_t last_picture = PRETEND_LENGTH - 1000;
  const uint32_t total_ms = PRETEND_TOTAL_MS;
  const pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
  memcpy(library_stream + STREAM_LENGTH, &length, sizeof length);
  memcpy(library_stream + STREAM_LAST_PICTURE, &last_picture, sizeof last_picture);
  memcpy(library_stream + STREAM_TOTAL_MS, &total_ms, sizeof total_ms);
  memcpy(library_stream + STREAM_LOCK, &lock, sizeof lock);
}

char *ymm_stream_handle_get(int slot) {
  (void)slot;
  return library_stream;
}

int ymm_stream_getLength(void *stream, int64_t *bytes) {
  (void)stream;
  *bytes = told_length;
  return 0;
}

int ymm_stream_playerGetTotalTime(int slot, uint32_t *milliseconds) {
  (void)slot;
  memcpy(milliseconds, library_stream + STREAM_TOTAL_MS, sizeof *milliseconds);
  return 0;
}

static void open_stream(void) {
  let_go = 0;
  __atomic_store_n(&reading, 1, __ATOMIC_SEQ_CST);
  reader_runs = 1;
  pthread_create(&reader, NULL, look_for_a_time_stamp, NULL);
}

static void *look_for_a_time_stamp(void *argument) {
  char bytes[8];
  int got = 0;
  while (!let_go) {
    const int answer = ymm_stream_read(NULL, sizeof bytes, bytes, &got);
    if (answer == FOUND || (answer != NO_DATA_YET && leaves_at_failure)) break;
    usleep(1000);
  }
  if (ends_with_a_wait) ymm_stream_waitPlayFinished(NULL);
  __atomic_store_n(&reading, 0, __ATOMIC_SEQ_CST);
  return argument;
}

static void *stop(void *argument) {
  vendor_stop();
  return argument;
}

int ymm_stream_playerStart(int slot, const char *url, int mode) {
  (void)slot;
  (void)url;
  (void)mode;
  usleep((useconds_t)start_us);
  return 0;
}

int ymm_stream_playerSetTrickMode(int slot, int mode, int argument) {
  (void)slot;
  trick_mode = mode;
  trick_argument = argument;
  return 0;
}

int ymm_stream_playerGetStatus(int slot, int *mode, int *argument) {
  (void)slot;
  (void)argument;
  *mode = mode_now;
  return 0;
}

int ymm_stream_playerStop(int slot) {
  (void)slot;
  stops++;
  closed_at_stop = sources_closed;
  if (!reader_runs) return 0;
  reader_runs = 0;
  return pthread_join(reader, NULL);
}

static void *pretend_dlsym(void *library, const char *name) {
  (void)library;
  if (!strcmp(name, "ymm_stream_waitPlayFinished")) return (void *)real_wait;
  return strcmp(name, "ymm_stream_read") ? NULL : (void *)real_read;
}

static int real_read(void *stream, int size, void *bytes, int *got) {
  (void)stream;
  (void)bytes;
  if (read_holds) hold_the_stream();
  if (stop_comes_in_the_read) stop_asked_ms = monotonic_ms() - 30000;
  if (file_ends) return END_OF_FILE;
  if (!data_comes) return NO_DATA_YET;
  reads_after_stop++;
  *got = size;
  return FOUND;
}

static int real_wait(void *stream) {
  (void)stream;
  while (!let_go) usleep(1000);
  drains++;
  return FOUND;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
