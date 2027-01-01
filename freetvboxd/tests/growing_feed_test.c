#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "growing_feed.h"
#include "growing_recording.h"

#define PACKET 188
#define OPENED_BYTES (50 * PACKET)
#define READ_BYTES (20 * PACKET)
#define FILE_BYTES (200 * PACKET)
#define TWO_GB (1ULL << 31)
#define FOUR_GB (1ULL << 32)
#define PACKETS_BEFORE 30
#define PACKETS_AFTER 90
#define OPENED_MS 60000
#define TICKS_PER_MS 45

static char path[64];
static int written;
static int failures;

static void test_goes_on_where_the_library_ends(void);
static void test_waits_and_then_takes_new_bytes(void);
static void test_gives_whole_packets_only(void);
static void test_goes_over_two_and_four_gigabytes(void);
static void goes_over(uint64_t place);
static void write_part(uint64_t from, int size);
static void test_joins_again_after_the_library_goes_back(void);
static void test_refuses_an_offset_that_does_not_fit(void);
static void test_refuses_with_nothing_read_before(void);
static void test_a_reset_forgets_everything(void);
static void test_a_missing_file(void);
static void test_the_place_past_the_opening(void);
static void test_the_place_over_a_wrap_and_a_new_clock(void);
static void test_the_place_with_sound_only(void);
static void test_the_place_when_the_library_holds_its_time(void);
static void test_when_a_new_opening_is_needed(void);
static struct growing_feed library_read_to(uint64_t offset);
static int feeds(struct growing_feed *feed, uint64_t library_offset, uint64_t from, int size);
static unsigned place(struct growing_recording *growing, unsigned library_ms, uint32_t pts,
  int64_t now_ms);
static struct growing_recording fed_recording(int64_t total_ms);
static void write_until(int end);
static unsigned char byte_at(uint64_t offset);
static void expect(int condition, const char *what);

int main(void) {
  snprintf(path, sizeof path, "/tmp/growing-feed-%d", (int)getpid());
  test_goes_on_where_the_library_ends();
  test_waits_and_then_takes_new_bytes();
  test_gives_whole_packets_only();
  test_goes_over_two_and_four_gigabytes();
  test_joins_again_after_the_library_goes_back();
  test_refuses_an_offset_that_does_not_fit();
  test_refuses_with_nothing_read_before();
  test_a_reset_forgets_everything();
  test_a_missing_file();
  test_the_place_past_the_opening();
  test_the_place_over_a_wrap_and_a_new_clock();
  test_the_place_with_sound_only();
  test_the_place_when_the_library_holds_its_time();
  test_when_a_new_opening_is_needed();
  unlink(path);
  if (failures) return 1;
  printf("growing feed: all passed\n");
  return 0;
}

static void test_goes_on_where_the_library_ends(void) {
  write_until(FILE_BYTES);
  struct growing_feed feed = library_read_to(OPENED_BYTES + 77);
  expect(feeds(&feed, OPENED_BYTES + 77, OPENED_BYTES + 77, READ_BYTES - 77),
    "the next bytes follow, up to the end of a packet");
  expect(feeds(&feed, OPENED_BYTES + 77, OPENED_BYTES + READ_BYTES, READ_BYTES),
    "and the bytes after them, with the library still at its end");
  growing_feed_reset(&feed);
}

static void test_waits_and_then_takes_new_bytes(void) {
  unsigned char bytes[READ_BYTES];
  write_until(OPENED_BYTES);
  struct growing_feed feed = library_read_to(OPENED_BYTES);
  expect(!growing_feed_read(&feed, OPENED_BYTES, bytes, READ_BYTES), "no byte is there yet");
  expect(!growing_feed_failed(&feed), "and that is no failure");
  write_until(OPENED_BYTES + 3 * PACKET);
  expect(feeds(&feed, OPENED_BYTES, OPENED_BYTES, 3 * PACKET), "a short part comes");
  write_until(OPENED_BYTES + 5 * PACKET);
  expect(feeds(&feed, OPENED_BYTES, OPENED_BYTES + 3 * PACKET, 2 * PACKET),
    "and the next part joins it");
  growing_feed_reset(&feed);
}

static void test_gives_whole_packets_only(void) {
  unsigned char bytes[READ_BYTES];
  write_until(OPENED_BYTES + 100);
  struct growing_feed feed = library_read_to(OPENED_BYTES);
  expect(!growing_feed_read(&feed, OPENED_BYTES, bytes, READ_BYTES), "a part of a packet waits");
  expect(!growing_feed_failed(&feed), "and is no failure");
  write_until(OPENED_BYTES + 2 * PACKET + 50);
  expect(feeds(&feed, OPENED_BYTES, OPENED_BYTES, 2 * PACKET), "whole packets come");
  expect(!growing_feed_read(&feed, OPENED_BYTES, bytes, READ_BYTES), "the rest waits");
  write_until(OPENED_BYTES + 3 * PACKET);
  expect(feeds(&feed, OPENED_BYTES, OPENED_BYTES + 2 * PACKET, PACKET), "until it is whole");
  growing_feed_reset(&feed);
}

static void test_goes_over_two_and_four_gigabytes(void) {
  goes_over(TWO_GB);
  goes_over(FOUR_GB);
  goes_over(3 * FOUR_GB);
}

static void goes_over(uint64_t place) {
  const uint64_t start = (place / PACKET - PACKETS_BEFORE) * PACKET;
  write_until(0);
  write_part(start, (PACKETS_BEFORE + PACKETS_AFTER) * PACKET);
  const uint64_t opened = start + READ_BYTES;
  struct growing_feed feed = library_read_to(opened);
  for (uint64_t from = opened; from < place + 2 * READ_BYTES; from += READ_BYTES) {
    expect(feeds(&feed, opened, from, READ_BYTES), "the bytes follow over a border of gigabytes");
  }
  expect(!growing_feed_failed(&feed), "with no failure");
  growing_feed_reset(&feed);
}

static void test_joins_again_after_the_library_goes_back(void) {
  unsigned char bytes[READ_BYTES];
  write_until(FILE_BYTES);
  struct growing_feed feed = library_read_to(OPENED_BYTES);
  for (int i = 0; i < 3; i++) growing_feed_read(&feed, OPENED_BYTES, bytes, READ_BYTES);
  for (int i = 0; i < READ_BYTES; i++) bytes[i] = byte_at(OPENED_BYTES - READ_BYTES + i);
  growing_feed_note(&feed, bytes, READ_BYTES);
  expect(feeds(&feed, OPENED_BYTES, OPENED_BYTES, READ_BYTES),
    "after a skip back the bytes start at the old end again");
  growing_feed_reset(&feed);
}

static void test_refuses_an_offset_that_does_not_fit(void) {
  unsigned char bytes[READ_BYTES];
  write_until(FILE_BYTES);
  struct growing_feed feed = library_read_to(OPENED_BYTES);
  expect(growing_feed_read(&feed, OPENED_BYTES + 1, bytes, READ_BYTES) == GROWING_FEED_REFUSED,
    "an offset with other bytes before it is refused");
  expect(growing_feed_failed(&feed), "and the feed says so");
  expect(growing_feed_read(&feed, OPENED_BYTES, bytes, READ_BYTES) == GROWING_FEED_REFUSED,
    "until the next opening");
  growing_feed_reset(&feed);
}

static void test_refuses_with_nothing_read_before(void) {
  unsigned char bytes[READ_BYTES];
  write_until(FILE_BYTES);
  struct growing_feed feed = {0};
  growing_feed_open(&feed, path);
  expect(growing_feed_read(&feed, OPENED_BYTES, bytes, READ_BYTES) == GROWING_FEED_REFUSED,
    "with nothing to compare it gives no bytes");
  growing_feed_reset(&feed);
}

static void test_a_reset_forgets_everything(void) {
  write_until(FILE_BYTES);
  struct growing_feed feed = library_read_to(OPENED_BYTES);
  growing_feed_reset(&feed);
  growing_feed_reset(&feed);
  expect(!growing_feed_is_open(&feed) && !feed.tail_bytes, "nothing is left");
  feed = library_read_to(OPENED_BYTES);
  expect(feeds(&feed, OPENED_BYTES, OPENED_BYTES, READ_BYTES), "and it opens again");
  growing_feed_reset(&feed);
}

static void test_a_missing_file(void) {
  struct growing_feed feed = {0};
  expect(growing_feed_open(&feed, "/tmp/no-such-recording.ts"), "a missing file does not open");
  expect(!growing_feed_is_open(&feed), "and no feed runs");
}

static void test_the_place_past_the_opening(void) {
  struct growing_recording growing = fed_recording(600000);
  const uint32_t first = 900000;
  expect(place(&growing, 59500, first, 1000) == 59500, "the library tells the place at first");
  expect(place(&growing, OPENED_MS, first + 1000 * TICKS_PER_MS, 2000) == 60500,
    "then the picture tells it");
  for (int second = 2; second < 200; second++) {
    place(&growing, OPENED_MS, first + (uint32_t)(second * 1000 * TICKS_PER_MS + 7),
      1000 + second * 1000);
  }
  const unsigned late = place(&growing, OPENED_MS, first + 200000U * TICKS_PER_MS, 201000);
  expect(late >= 259499 && late <= 259501, "with no drift");
  expect(place(&growing, OPENED_MS, first + 200000U * TICKS_PER_MS, 260000) == late,
    "a picture that stands still keeps the place");
  expect(place(&growing, 20000, first, 261000) == 20000, "a skip back is told by the library");
}

static void test_the_place_over_a_wrap_and_a_new_clock(void) {
  struct growing_recording growing = fed_recording(600000);
  const uint32_t first = 0U - 500 * TICKS_PER_MS;
  place(&growing, 59900, first, 1000);
  expect(place(&growing, OPENED_MS, first + 1000 * TICKS_PER_MS, 2000) == 60900,
    "the place goes on over the end of the clock");
  expect(place(&growing, OPENED_MS, 2000000000U, 3000) == 61900,
    "a new clock adds only the time that has gone");
  expect(place(&growing, OPENED_MS, 2000000000U + 1000 * TICKS_PER_MS, 4000) == 62900,
    "and is followed from there");
}

static void test_the_place_with_sound_only(void) {
  struct growing_recording growing = fed_recording(70000);
  place(&growing, 59000, 0, 1000);
  expect(place(&growing, OPENED_MS, 0, 3000) == 61000, "a radio recording goes on by the time");
  const struct growing_sight paused = {OPENED_MS, 0, 9000, 0};
  expect(growing_recording_place(&growing, &paused) == 61000, "but not in a pause");
  expect(place(&growing, OPENED_MS, 0, 10000) == 62000, "and goes on after it");
  expect(place(&growing, OPENED_MS, 0, 90000) == 70000, "to the end of the file at most");
}

static void test_the_place_when_the_library_holds_its_time(void) {
  struct growing_recording growing = fed_recording(600000);
  place(&growing, 58500, 0, 1000);
  place(&growing, 59400, 0, 2000);
  expect(place(&growing, 59400, 0, 3000) == 60400, "a time that holds just below the length");
  expect(place(&growing, 59400, 0, 5000) == 62400, "goes on by the clock");
  expect(place(&growing, 30000, 0, 6000) == 30000, "a skip back is told by the library");
  expect(place(&growing, 30000, 0, 8000) == 30000, "a stop far from the length is a stop");
}

static void test_when_a_new_opening_is_needed(void) {
  struct growing_recording growing = fed_recording(600000);
  expect(!growing_recording_past_the_opening(&growing, 50000), "the first part needs none");
  expect(growing_recording_past_the_opening(&growing, 59000), "its last two seconds do");
  expect(growing_recording_wants_a_new_opening(&growing, 300000, -8), "Rewind past it needs one");
  expect(!growing_recording_wants_a_new_opening(&growing, 30000, -8), "Rewind before it does not");
  expect(growing_recording_wants_a_new_opening(&growing, 45000, 8), "fast-forward near it does");
  expect(!growing_recording_wants_a_new_opening(&growing, 300000, 1), "normal speed never does");
  growing.total_ms = OPENED_MS + 2000;
  expect(!growing_recording_wants_a_new_opening(&growing, OPENED_MS, -8),
    "with nothing new in the file it would not help");
  growing.fed = 0;
  expect(!growing_recording_past_the_opening(&growing, 300000), "the known library needs none");
}

static struct growing_feed library_read_to(uint64_t offset) {
  struct growing_feed feed = {0};
  unsigned char bytes[READ_BYTES];
  for (int i = 0; i < READ_BYTES; i++) bytes[i] = byte_at(offset - READ_BYTES + (uint64_t)i);
  growing_feed_note(&feed, bytes, READ_BYTES);
  expect(!growing_feed_open(&feed, path), "the file opens");
  return feed;
}

static int feeds(struct growing_feed *feed, uint64_t library_offset, uint64_t from, int size) {
  unsigned char bytes[READ_BYTES];
  if (growing_feed_read(feed, library_offset, bytes, READ_BYTES) != size) return 0;
  for (int i = 0; i < size; i++) if (bytes[i] != byte_at(from + (uint64_t)i)) return 0;
  return 1;
}

static unsigned place(struct growing_recording *growing, unsigned library_ms, uint32_t pts,
  int64_t now_ms) {
  const struct growing_sight sight = {library_ms, pts, now_ms, 1};
  return growing_recording_place(growing, &sight);
}

static struct growing_recording fed_recording(int64_t total_ms) {
  return (struct growing_recording){.followed = 1, .written = 1, .fed = 1, .total_ms = total_ms,
    .opened_ms = OPENED_MS};
}

static void write_until(int end) {
  if (end < written) written = 0;
  const int fd = open(path, O_WRONLY | O_CREAT | (written ? O_APPEND : O_TRUNC), 0600);
  if (fd < 0) abort();
  for (; written < end; written++) {
    const unsigned char byte = byte_at((uint64_t)written);
    if (write(fd, &byte, 1) != 1) abort();
  }
  close(fd);
}

#ifdef __linux__
static void write_part(uint64_t from, int size) {
  const int fd = open64(path, O_WRONLY);
  if (fd < 0 || lseek64(fd, (off64_t)from, SEEK_SET) != (off64_t)from) abort();
#else
static void write_part(uint64_t from, int size) {
  const int fd = open(path, O_WRONLY);
  if (fd < 0 || lseek(fd, (off_t)from, SEEK_SET) != (off_t)from) abort();
#endif
  for (int i = 0; i < size; i++) {
    const unsigned char byte = byte_at(from + (uint64_t)i);
    if (write(fd, &byte, 1) != 1) abort();
  }
  close(fd);
  written = FILE_BYTES + 1;
}

static unsigned char byte_at(uint64_t offset) {
  return (unsigned char)((uint32_t)(offset ^ offset >> 32) * 2654435761U >> 24);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
