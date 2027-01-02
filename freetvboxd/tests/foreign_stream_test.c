#define _GNU_SOURCE
#define main freetvboxd_main
#include <time.h>
static int pretend_nanosleep(const struct timespec *wait, struct timespec *left);
#define nanosleep pretend_nanosleep
static int freetvboxd_main(int argc, char **argv) __attribute__((unused));
#include "freetvboxd.c"
#undef main
#include "stream_packets.h"

#define TEN 1538
#define ABC 545
#define SBS 768
#define TEN_HZ 219500000
#define PMT_PID 0x100
#define OLD_PMT_PID 0x110
#define VIDEO_PID 0x200
#define OLD_VIDEO_PID 0x300
#define TRIES 3
#define PUMP_ENDS 25
#define BURST_TABLES 3
#define BURST_EVERY_MS 30000
#define MIXED_FROM_ROUND 10
#define MIXED_TO_ROUND 17
#define FILLER 120
#define ROUNDS_IN_BUFFER 40
#define ROUND_PACKETS (FILLER + 2)
#define BUFFER_BYTES (ROUNDS_IN_BUFFER * ROUND_PACKETS * PACKET_BYTES)
#define ROUNDS_TO_END 200
#define LOG_BYTES (KEPT_FOREIGN_LOG_BYTES + 400)

struct pretend_pump {
  int is_open;
  int runs;
  unsigned starts;
  unsigned opens;
  size_t read_at;
  uint8_t buffer[BUFFER_BYTES];
};

struct seen {
  unsigned tables[2048];
  unsigned bytes;
  int header;
  int answered_ok;
};

static struct pretend_pump pump;
static unsigned on_air;
static unsigned old_stream;
static unsigned old_at_start;
static unsigned old_at_round;
static int gave_nothing;
static int is_always_old;
static int holds_old_data;
static unsigned old_piece_tables;
static int gave_piece;
static int has_damaged_tables;
static int has_no_lock;
static int old_has_no_map;
static unsigned mixed_at_start;
static unsigned failing_start;
static unsigned idle_stops;
static unsigned old_until_start;
static unsigned empty_after_start;
static unsigned empty_answers_left;
static int64_t no_data_after_start_ms;
static int64_t no_data_after_second_start_ms;
static int64_t data_from_ms;
static int maps_need_second_start;
static int64_t second_look_empty_until_ms;
static unsigned other_id_every;
static unsigned tables_given;
static unsigned burst_every_rounds;
static unsigned rounds;
static unsigned changes_at_round;
static unsigned changes_to;
static int64_t clock_ms;
static int ends[2];
static struct seen seen;
static char log_text[LOG_BYTES];
static int failures;

static void test_right_stream_goes_on(void);
static void test_old_data_before_the_stream(void);
static void test_old_data_in_the_stream(void);
static void test_old_data_at_the_first_look(void);
static void test_two_streams_in_the_first_look(void);
static void test_old_data_between_right_tables(void);
static void test_two_streams_in_one_buffer(void);
static void test_signal_check_after_old_data(void);
static void test_stream_that_really_changes(void);
static void test_late_old_data(void);
static void test_old_data_in_pieces(void);
static void test_one_line_a_minute(void);
static void test_no_table_after_an_old_look(void);
static void test_frequency_with_two_ids(void);
static void test_longest_opening(void);
static void test_client_that_has_gone(void);
static void test_log_of_the_check(void);
static void test_pump_that_does_not_start(void);
static void test_count_of_the_next_stream(void);
static void test_kept_lines(void);
static void test_limit_of_kept_lines(void);
static unsigned kept(const char *path, const char *text);
static int has_right_list(void);
static int stream_to_log(void);
static unsigned logged(const char *text);
static int64_t opening_time(int client);
static unsigned id_in_round(unsigned stream_id, int round);
static void begin(void);
static int stream(void);
static void *read_all(void *argument);
static void fill(unsigned stream_id);
static void expect(int condition, const char *what);

int main(void) {
  test_right_stream_goes_on();
  test_old_data_before_the_stream();
  test_old_data_in_the_stream();
  test_old_data_at_the_first_look();
  test_two_streams_in_the_first_look();
  test_old_data_between_right_tables();
  test_two_streams_in_one_buffer();
  test_signal_check_after_old_data();
  test_stream_that_really_changes();
  test_late_old_data();
  test_old_data_in_pieces();
  test_one_line_a_minute();
  test_no_table_after_an_old_look();
  test_frequency_with_two_ids();
  test_longest_opening();
  test_client_that_has_gone();
  test_log_of_the_check();
  test_pump_that_does_not_start();
  test_count_of_the_next_stream();
  test_kept_lines();
  test_limit_of_kept_lines();
  if (failures) return 1;
  printf("FOREIGN STREAM TEST OK\n");
  return 0;
}

static void test_right_stream_goes_on(void) {
  begin();
  stream_to_log();
  expect(seen.tables[TEN] > 1000, "a right stream goes on");
  expect(pump.opens == 1 && pump.starts == 2, "a right stream is not started again");
  expect(logged("STREAM_CHECK TUNER=1 RIGHT") == 1, "a right stream passes the check");
  expect(!logged("FOREIGN_STREAM"), "and has no line about foreign data");
  expect(logged(" FOREIGN_TABLES=0\n") == 1, "and no foreign table at its end");
}

static void test_old_data_before_the_stream(void) {
  begin();
  old_stream = SBS;
  old_at_start = 2;
  stream();
  printf("before the stream: %u tables of SBS, %u of TEN\n", seen.tables[SBS], seen.tables[TEN]);
  expect(!seen.tables[SBS], "old data at the start of a stream does not reach the recorder");
  expect(seen.tables[TEN] > 1000, "the stream goes on after it");
}

static void test_old_data_in_the_stream(void) {
  begin();
  old_stream = ABC;
  old_at_round = 100;
  const int rc = stream_to_log();
  printf("in the stream: %u tables of ABC, %u of TEN\n", seen.tables[ABC], seen.tables[TEN]);
  expect(seen.tables[ABC] == ROUNDS_IN_BUFFER, "old data in a stream goes on as it came");
  expect(pump.opens == 1 && pump.starts == 2, "the stream is not started again");
  expect(rc == PUMP_ENDS && seen.tables[TEN] > 1000, "and it does not end");
  expect(logged("FOREIGN_STREAM") == 1 && logged(" SEEN AT=") == 1, "one line says so");
  expect(logged(" FOREIGN_TABLES=40\n") == 1, "and the line at the end has their number");
}

static void test_old_data_at_the_first_look(void) {
  begin();
  old_stream = SBS;
  old_at_start = 1;
  stream();
  printf("at the first look: %u tables of SBS, %u of TEN\n", seen.tables[SBS], seen.tables[TEN]);
  expect(!seen.tables[SBS] && seen.tables[TEN] > 1000, "old data at the first look: opened again");
  expect(pump.opens == 2, "before the answer to the recorder");
  begin();
  old_stream = SBS;
  old_at_start = 1;
  is_always_old = 1;
  stream();
  expect(pump.opens == OPEN_ATTEMPTS, "old data at each open: no more than three openings");
  expect(seen.answered_ok && seen.tables[TEN] > 1000, "and the last one goes on without the check");
  expect(has_right_list(), "with the right channels");
}

static void test_two_streams_in_the_first_look(void) {
  begin();
  old_stream = SBS;
  old_at_start = 1;
  old_has_no_map = 1;
  stream();
  expect(pump.opens == 2 && !seen.tables[SBS], "two streams in the first look: opened again");
  expect(has_right_list(), "with the right channels");
}

static void test_old_data_between_right_tables(void) {
  begin();
  mixed_at_start = 1;
  stream();
  expect(pump.opens == 2, "old tables between right ones in the first look: opened again");
  expect(!seen.tables[SBS] && has_right_list(), "with the right channels");
}

static void test_two_streams_in_one_buffer(void) {
  const unsigned first_looks[] = {TEN, SBS};
  for (size_t i = 0; i < sizeof first_looks / sizeof first_looks[0]; i++) {
    begin();
    old_stream = first_looks[i];
    old_until_start = 1;
    old_piece_tables = MIXED_FROM_ROUND;
    mixed_at_start = 2;
    stream_to_log();
    printf("first look %u, then two streams in one buffer: %u tables of SBS, %u openings\n",
      first_looks[i], seen.tables[SBS], pump.opens);
    expect(!seen.tables[SBS] && seen.tables[TEN] > 1000, "the old tables are not sent");
    expect(pump.opens == 2 && has_right_list(), "it is opened again with the right channels");
    expect(logged(" OPEN_AGAIN AT=") == 1, "and a line says so");
  }
}

static void test_signal_check_after_old_data(void) {
  begin();
  old_stream = SBS;
  old_at_start = 1;
  slots[0].tag = 1;
  slots[0].client = -1;
  slots[0].lock_only = 1;
  expect(count_errors(&slots[0]) != FREETVBOXD_SIGNAL_UNREADABLE, "a signal check opens it again");
  expect(pump.opens == 2 && has_right_list(), "and reads the right channels");
}

static void test_stream_that_really_changes(void) {
  begin();
  changes_at_round = 100;
  changes_to = ABC;
  expect(stream_to_log() == PUMP_ENDS, "a frequency that gets another stream goes on");
  expect(pump.opens == 1 && seen.tables[ABC] > 1000, "with the data of the other stream");
  expect(logged(" SEEN AT="), "and a line says so");
}

static void test_late_old_data(void) {
  for (unsigned empty = 0; empty <= 20; empty += empty ? 19 : 1) {
    begin();
    old_stream = SBS;
    old_until_start = 2;
    empty_after_start = empty;
    stream();
    printf("old data after %u empty answers: %u tables of SBS, %u of TEN\n", empty,
      seen.tables[SBS], seen.tables[TEN]);
    expect(!seen.tables[SBS], "old data after an empty answer does not reach the recorder");
    expect(seen.tables[TEN] > 1000, "and the right stream is not ended for it");
  }
}

static void test_old_data_in_pieces(void) {
  for (unsigned tables = 1; tables <= 20; tables += tables == 1 ? 4 : 5) {
    begin();
    old_stream = SBS;
    old_until_start = 2;
    old_piece_tables = tables;
    const int rc = stream_to_log();
    printf("old pieces of %u tables: rc %d, %u tables of SBS, %u of TEN\n", tables, rc,
      seen.tables[SBS], seen.tables[TEN]);
    expect(rc == PUMP_ENDS && seen.tables[TEN] > 1000, "old data in pieces does not end a stream");
    expect(pump.opens == 1 && logged(" SEEN AT="), "a line says that it passed the check");
  }
}

static void test_one_line_a_minute(void) {
  begin();
  burst_every_rounds = 15;
  stream_to_log();
  const unsigned bursts = (ROUNDS_TO_END - 1) / burst_every_rounds;
  printf("%u short bursts, one each 30 s: %u lines\n", bursts, logged(" SEEN AT="));
  expect(seen.tables[ABC] == bursts * BURST_TABLES, "short bursts go on as they came");
  expect(logged(" SEEN AT=") == (bursts + 1) / 2, "and have one line a minute at most");
}

static void test_no_table_after_an_old_look(void) {
  begin();
  old_stream = SBS;
  old_until_start = 1;
  second_look_empty_until_ms = clock_ms + 1500;
  const int rc = stream_to_log();
  printf("no table after an old look: %u tables of SBS, %u of TEN\n", seen.tables[SBS],
    seen.tables[TEN]);
  expect(rc == PUMP_ENDS && seen.tables[TEN] > 1000, "an old look, then no table: goes on");
  expect(logged(" NO_TABLE ") == 1 && logged(" SEEN AT="), "and the lines say so");
}

static void test_frequency_with_two_ids(void) {
  const unsigned every[] = {1, 3, 5, 10, 50, 200};
  for (size_t i = 0; i < sizeof every / sizeof every[0]; i++) {
    unsigned refused = 0;
    unsigned ended = 0;
    for (unsigned n = 0; n < TRIES; n++) {
      begin();
      other_id_every = every[i];
      tables_given = n * 37;
      const int rc = stream();
      refused += !seen.answered_ok;
      ended += seen.answered_ok && rc != PUMP_ENDS;
      expect(pump.opens <= OPEN_ATTEMPTS, "two ids: no more than three openings");
    }
    printf("another id after %u tables: %u refused, %u ended of %d\n", every[i], refused, ended,
      TRIES);
    expect(!refused && !ended, "a frequency with two ids is never refused or ended");
  }
}

static void test_longest_opening(void) {
  const int64_t late[] = {0, 1000, 2900, 3100, 5000, 5800};
  for (size_t i = 0; i < sizeof late / sizeof late[0]; i++) {
    begin();
    old_stream = SBS;
    old_at_start = 1;
    is_always_old = 1;
    no_data_after_second_start_ms = late[i];
    maps_need_second_start = 1;
    const int64_t took = opening_time(-1);
    printf("data %lld ms after the second start: the opening took %lld ms\n", (long long)late[i],
      (long long)took);
    expect(took <= DISCOVERY_MS + 10, "an opening takes no longer than one look at a frequency");
  }
}

static void test_client_that_has_gone(void) {
  begin();
  no_data_after_start_ms = 60000;
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, ends)) return;
  close(ends[1]);
  const int64_t took = opening_time(ends[0]);
  const int64_t from = clock_ms;
  data_from_ms = from + 60000;
  pump.runs = 1;
  catch_up_with_live(&slots[0], from + CATCH_UP_MS);
  const int64_t waited = clock_ms - from;
  close(ends[0]);
  expect(took < 100, "an opening stops when the client has gone");
  expect(waited < 100, "and so does the wait for the first data");
}

static void test_log_of_the_check(void) {
  begin();
  stream_to_log();
  expect(!logged("NO_FIRST_TABLE"), "a first look with a table has no line for a missing one");
  begin();
  has_damaged_tables = 1;
  stream_to_log();
  expect(logged("STREAM_CHECK TUNER=1 NO_FIRST_TABLE"), "a first look without a table has a line");
  begin();
  old_stream = SBS;
  old_at_start = 1;
  is_always_old = 1;
  stream_to_log();
  expect(logged(" OPEN_AGAIN AT=") == 2, "each new opening has a line");
  expect(logged("STREAM_CHECK TUNER=1 OFF") == 1, "and so has the last one, without the check");
}

static int has_right_list(void) {
  return has_pid(&slots[0].mux, VIDEO_PID) && !has_pid(&slots[0].mux, OLD_VIDEO_PID);
}

static void test_pump_that_does_not_start(void) {
  begin();
  old_stream = SBS;
  old_at_start = 1;
  failing_start = 3;
  stream();
  expect(pump.opens == 2 && !seen.answered_ok, "a second opening without a pump is refused");
  expect(!idle_stops, "and the pump that did not start is not stopped");
}

static void test_count_of_the_next_stream(void) {
  begin();
  old_stream = ABC;
  old_at_round = 100;
  stream();
  has_no_lock = 1;
  stream_to_log();
  expect(logged(" FOREIGN_TABLES=0\n") == 1, "a request without a lock has no old count");
}

static void test_kept_lines(void) {
  remove(KEPT_FOREIGN_LOG);
  begin();
  stream();
  expect(access(KEPT_FOREIGN_LOG, F_OK), "a right stream writes no file");
  begin();
  old_stream = SBS;
  old_at_start = 1;
  stream();
  expect(kept(KEPT_FOREIGN_LOG, " OPEN_AGAIN AT=") == 1, "a new opening is in the kept file");
  begin();
  old_stream = ABC;
  old_at_round = 100;
  stream();
  expect(kept(KEPT_FOREIGN_LOG, " SEEN AT=") == 1, "and so are foreign tables in a stream");
  expect(kept(KEPT_FOREIGN_LOG, " OPEN_AGAIN AT=") == 1, "the lines before it stay");
}

static void test_limit_of_kept_lines(void) {
  remove(KEPT_FOREIGN_LOG);
  remove(OLDER_FOREIGN_LOG);
  const char line[] = "one of many lines with about as many characters as a real one has SEEN AT=";
  for (int i = 0; i < 4000; i++) keep_foreign_line(line);
  keep_foreign_line("the last line");
  const unsigned now = kept(KEPT_FOREIGN_LOG, "\n") + kept(OLDER_FOREIGN_LOG, "\n");
  printf("4001 lines written, %u kept\n", now);
  expect(now > 500 && now < 4001, "the kept files have a limit");
  expect(kept(KEPT_FOREIGN_LOG, "the last line") == 1, "and hold the newest lines");
}

static unsigned kept(const char *path, const char *text) {
  memset(log_text, 0, sizeof log_text);
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  log_text[fread(log_text, 1, sizeof log_text - 1, file)] = 0;
  const int is_whole = fgetc(file) == EOF;
  fclose(file);
  expect(is_whole, "a kept file is no longer than its limit and one line");
  return logged(text);
}

static int stream_to_log(void) {
  memset(log_text, 0, sizeof log_text);
  FILE *file = tmpfile();
  if (!file) return -1;
  fflush(stdout);
  const int screen = dup(1);
  dup2(fileno(file), 1);
  const int rc = stream();
  fflush(stdout);
  dup2(screen, 1);
  close(screen);
  rewind(file);
  log_text[fread(log_text, 1, sizeof log_text - 1, file)] = 0;
  fclose(file);
  return rc;
}

static unsigned logged(const char *text) {
  unsigned times = 0;
  for (const char *at = log_text; (at = strstr(at, text)); at += strlen(text)) times++;
  return times;
}

static int64_t opening_time(int client) {
  int started = 0;
  slots[0].tag = 1;
  slots[0].client = client;
  slots[0].frequency_hz = TEN_HZ;
  slots[0].state = TUNING;
  const int64_t from = clock_ms;
  open_right_stream(&slots[0], &started);
  return clock_ms - from;
}

static void begin(void) {
  memset(slots, 0, sizeof slots);
  memset(&pump, 0, sizeof pump);
  memset(&seen, 0, sizeof seen);
  on_air = TEN;
  old_stream = old_at_start = old_at_round = rounds = changes_at_round = changes_to = 0;
  gave_nothing = is_always_old = maps_need_second_start = 0;
  holds_old_data = gave_piece = has_damaged_tables = 0;
  old_piece_tables = has_no_lock = old_has_no_map = mixed_at_start = failing_start = idle_stops = 0;
  old_until_start = empty_after_start = empty_answers_left = 0;
  other_id_every = tables_given = burst_every_rounds = 0;
  no_data_after_start_ms = no_data_after_second_start_ms = 0;
  data_from_ms = second_look_empty_until_ms = 0;
}

static int stream(void) {
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, ends)) return -1;
  pthread_t reader;
  pthread_create(&reader, NULL, read_all, NULL);
  slots[0].tag = 1;
  slots[0].client = ends[0];
  slots[0].frequency_hz = TEN_HZ;
  slots[0].bandwidth_mhz = 7;
  slots[0].state = TUNING;
  stream_worker(&slots[0]);
  pthread_join(reader, NULL);
  close(ends[1]);
  return slots[0].last_error;
}

static void *read_all(void *argument) {
  (void)argument;
  uint8_t packet[PACKET_BYTES];
  size_t at = 0;
  int in_header = 1;
  char last[4] = {0};
  uint8_t byte[4096];
  for (;;) {
    const ssize_t got = recv(ends[1], byte, sizeof byte, 0);
    if (got <= 0) return NULL;
    for (ssize_t i = 0; i < got; i++) {
      if (in_header) {
        memmove(last, last + 1, 3);
        last[3] = (char)byte[i];
        seen.header = 1;
        if (!memcmp(last, " 200", 4)) seen.answered_ok = 1;
        in_header = memcmp(last, "\r\n\r\n", 4) != 0;
        continue;
      }
      packet[at++] = byte[i];
      seen.bytes++;
      if (at < sizeof packet) continue;
      at = 0;
      if (packet[1] == 0x40 && !packet[2]) seen.tables[packet[8] << 8 | packet[9]]++;
    }
  }
}

static void fill(unsigned stream_id) {
  uint8_t *packet = pump.buffer;
  const int is_old = stream_id == SBS;
  const unsigned video = is_old ? OLD_VIDEO_PID : VIDEO_PID;
  const unsigned map_pid = is_old ? OLD_PMT_PID : PMT_PID;
  const uint8_t map[17] = {0x02, 0, 0, 0, 1, 0xc1, 0, 0, (uint8_t)(0xe0 | video >> 8),
    (uint8_t)video, 0xf0, 0, 0x1b, (uint8_t)(0xe0 | video >> 8), (uint8_t)video, 0xf0, 0};
  for (int round = 0; round < ROUNDS_IN_BUFFER; round++) {
    put_programme_table(packet, id_in_round(stream_id, round), 1, map_pid);
    if (has_damaged_tables) packet[9] ^= 1;
    packet += PACKET_BYTES;
    const int waits_for_map = maps_need_second_start && pump.starts % 2;
    const int has_map = !waits_for_map && !(is_old && old_has_no_map);
    put_section(packet, has_map ? map_pid : 0x1fff, map, sizeof map);
    packet += PACKET_BYTES;
    for (int i = 0; i < FILLER; i++, packet += PACKET_BYTES) {
      memset(packet, 0x55, PACKET_BYTES);
      packet[0] = 0x47;
      packet[1] = VIDEO_PID >> 8;
      packet[2] = VIDEO_PID & 0xff;
      packet[3] = 0x20;
      packet[4] = 183;
      packet[5] = 0;
    }
  }
}

static unsigned id_in_round(unsigned stream_id, int round) {
  const int is_mixed = pump.starts == mixed_at_start && !rounds;
  if (is_mixed && round >= MIXED_FROM_ROUND && round < MIXED_TO_ROUND) return SBS;
  if (other_id_every) return ++tables_given / other_id_every % 2 ? SBS : stream_id;
  const int is_burst = burst_every_rounds && rounds && rounds % burst_every_rounds == 0;
  return is_burst && round < BURST_TABLES ? ABC : stream_id;
}

static int pretend_nanosleep(const struct timespec *wait, struct timespec *left) {
  (void)left;
  clock_ms += wait->tv_sec * 1000 + wait->tv_nsec / 1000000;
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

int NEXUS_Recpump_GetDataBuffer(void *handle, const void **buffer, word *size) {
  (void)handle;
  *buffer = NULL;
  *size = 0;
  if (!pump.runs) return 1;
  if (clock_ms < data_from_ms) return 0;
  if (pump.starts > 1 && clock_ms < second_look_empty_until_ms) return 0;
  if (empty_answers_left) {
    empty_answers_left--;
    return 0;
  }
  if (pump.read_at < sizeof pump.buffer) {
    *buffer = pump.buffer + pump.read_at;
    *size = (word)(sizeof pump.buffer - pump.read_at);
    if (!holds_old_data || !old_piece_tables) return 0;
    const size_t piece = old_piece_tables * ROUND_PACKETS * PACKET_BYTES;
    const size_t left = piece - pump.read_at % piece;
    gave_piece = !gave_piece && pump.read_at && left == piece;
    if (gave_piece) *size = 0;
    else if (*size > left) *size = (word)left;
    return 0;
  }
  gave_nothing = !gave_nothing;
  if (gave_nothing) return 0;
  if (++rounds == ROUNDS_TO_END) return 1;
  if (rounds == changes_at_round) on_air = changes_to;
  if (burst_every_rounds && rounds % burst_every_rounds == 0) clock_ms += BURST_EVERY_MS;
  holds_old_data = 0;
  fill(old_at_round && rounds == old_at_round ? old_stream : on_air);
  pump.read_at = 0;
  return 0;
}

int NEXUS_Recpump_DataReadComplete(void *handle, word size) {
  (void)handle;
  pump.read_at += size;
  return 0;
}

int NEXUS_Recpump_Start(void *handle) {
  (void)handle;
  pump.starts++;
  if (pump.starts == failing_start) return 1;
  pump.runs = 1;
  empty_answers_left = empty_after_start;
  data_from_ms = clock_ms + no_data_after_start_ms +
    (pump.starts % 2 ? 0 : no_data_after_second_start_ms);
  const int is_old = pump.starts <= old_until_start || pump.starts == old_at_start ||
    (is_always_old && pump.starts % 2);
  holds_old_data = is_old || pump.starts == mixed_at_start;
  fill(is_old ? old_stream : on_air);
  pump.read_at = 0;
  return 0;
}

void NEXUS_Recpump_Stop(void *handle) {
  (void)handle;
  idle_stops += !pump.runs;
  pump.runs = 0;
}

void *NEXUS_Recpump_Open(word index, const void *settings) {
  (void)index;
  (void)settings;
  pump.is_open = 1;
  pump.opens++;
  return &pump;
}

void NEXUS_Recpump_Close(void *handle) {
  (void)handle;
  pump.is_open = 0;
}

void NEXUS_Recpump_RemoveAllPidChannels(void *handle) { (void)handle; }
void NEXUS_Recpump_GetDefaultOpenSettings(void *settings) { memset(settings, 0, 148); }
void NEXUS_Recpump_GetDefaultAddPidChannelSettings(void *settings) { (void)settings; }
void NEXUS_Recpump_GetSettings(void *handle, void *settings) {
  (void)handle;
  memset(settings, 0, 148);
}
int NEXUS_Recpump_SetSettings(void *handle, const void *settings) {
  return (void)handle, (void)settings, 0;
}
int NEXUS_Recpump_AddPidChannel(void *handle, void *channel, const void *settings) {
  return (void)handle, (void)channel, (void)settings, 0;
}
void NEXUS_ParserBand_GetSettings(word band, void *settings) {
  (void)band;
  memset(settings, 0, 148);
}
int NEXUS_ParserBand_SetSettings(word band, const void *settings) {
  return (void)band, (void)settings, 0;
}
void NEXUS_PidChannel_GetDefaultSettings(void *settings) { (void)settings; }
void *NEXUS_PidChannel_Open(word band, uint16_t pid, const void *settings) {
  return (void)band, (void)pid, (void)settings, &pump;
}
void NEXUS_PidChannel_Close(void *channel) { (void)channel; }
int DTV_frontend_ConnectParserBand(word *module, word band) {
  return (void)module, (void)band, 0;
}
int DTV_frontend_Tune(word *module) { return (void)module, 0; }
int DTV_frontend_GetLockStatus(word *module) { return (void)module, !has_no_lock; }
void tuner_layout_set_frequency(uint32_t *module, uint32_t khz, uint32_t mhz) {
  (void)module;
  (void)khz;
  (void)mhz;
}
uint32_t tuner_layout_parser_band(const uint32_t *module) { return (void)module, 1; }
int tuner_layout_is_lost(void) { return 0; }
uint32_t tuner_layout_bus(const uint32_t *module) { return (void)module, 0; }
uint32_t tuner_layout_demodulator(const uint32_t *module) { return (void)module, 0; }
uint32_t tuner_layout_tuner_address(const uint32_t *module) { return (void)module, 0; }
int nexus_size_fits(enum nexus_size size, void *handle) { return (void)size, (void)handle, 0; }
int64_t monotonic_ms(void) { return clock_ms; }
int lock_gate_stopped(const struct lock_gate *gate, int64_t now_ms) {
  return (void)gate, (void)now_ms, 0;
}
int lock_gate_admits(const struct lock_gate *gate, int64_t now_ms, int from_box, int running) {
  return (void)gate, (void)now_ms, (void)from_box, (void)running, 1;
}
void ad_scan_note_tune(void) {}
int box_only_client(int client) { return (void)client, 1; }
enum lock_search_result lock_search_run(const struct lock_search_hooks *hooks, void *tuner) {
  return (void)hooks, (void)tuner, LOCK_SEARCH_NOTHING;
}
void present_programmes_start(struct present_programmes_reader *reader) { (void)reader; }
void present_programmes_feed(struct present_programmes_reader *reader, const void *data,
  size_t size, int64_t now_ms) {
  (void)reader;
  (void)data;
  (void)size;
  (void)now_ms;
}
void signal_check_note_errors(uint32_t frequency_hz, unsigned errors) {
  (void)frequency_hz;
  (void)errors;
}
int DTV_frontend_GetStrength(word *module) { return (void)module, 0; }
int DTV_frontend_ExitStandby(word *module) { return (void)module, 0; }
int MXL101SF_HY_LockStatus(word *module) { return (void)module, 0; }
int tuner_layout_uses_lock_call(const uint32_t *module, uint32_t call) {
  return (void)module, (void)call, 0;
}
cJSON *tvh_get_json(const char *path) { return (void)path, NULL; }
int subscriptions_record_on(const cJSON *subscriptions, uint32_t frequency_hz) {
  return (void)subscriptions, (void)frequency_hz, 0;
}
void cJSON_Delete(cJSON *item) { (void)item; }
