#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "scan_turns.h"

static int failures;

static void test_orders(void);
static void test_waits(void);
static void test_pace_in_real_time(void);
static void test_end_of_file(void);
static double seconds_now(void);
static void expect(int condition, const char *what);

int main(void) {
  test_orders();
  test_waits();
  test_pace_in_real_time();
  test_end_of_file();
  if (failures) return 1;
  printf("scan_turns_test: ok\n");
  return 0;
}

static void test_orders(void) {
  struct scan_turns turns;
  scan_turns_begin(&turns, -1);
  scan_turns_obey(&turns, "PACE 40", 7);
  expect(turns.kb_per_second == 0, "half an order does nothing");
  scan_turns_obey(&turns, "96\nFIN", 6);
  expect(turns.kb_per_second == 4096 && !turns.finish, "an order can come in two parts");
  scan_turns_obey(&turns, "ISH\n", 4);
  expect(turns.finish, "finish");
  scan_turns_obey(&turns, "PACE -5\nNONSENSE\n", 17);
  expect(turns.kb_per_second == 4096, "bad orders do nothing");
}

static void test_waits(void) {
  struct scan_turns turns = {.kb_per_second = 1024, .window_bytes = 512 * 1024};
  expect(scan_turns_wait_ms(&turns, 0) == 500, "half a second of data waits half a second");
  expect(scan_turns_wait_ms(&turns, 600) < 0, "late data does not wait");
  turns.kb_per_second = 0;
  expect(scan_turns_wait_ms(&turns, 0) == 0, "no pace, no wait");
}

static void test_pace_in_real_time(void) {
  struct scan_turns turns;
  scan_turns_begin(&turns, -1);
  turns.kb_per_second = 8192;
  const double began = seconds_now();
  for (int i = 0; i < 192; i++) scan_turns_take(&turns, 0, 65536);
  const double took = seconds_now() - began;
  expect(took > 1.2 && took < 2.5, "12 MB at 8 MB a second takes about 1.5 s");
}

static void test_end_of_file(void) {
  int ends[2];
  struct scan_turns turns;
  expect(!pipe(ends), "a pipe opens");
  scan_turns_begin(&turns, ends[0]);
  expect(!scan_turns_take(&turns, 1, 0), "a whole file ends at its end");
  turns.follows = 1;
  const char order[] = "FINISH\n";
  expect(write(ends[1], order, strlen(order)) > 0, "an order goes out");
  expect(scan_turns_take(&turns, 1, 0), "a growing file is read once more after the order");
  expect(!scan_turns_take(&turns, 1, 0), "and then ends");
  scan_turns_begin(&turns, ends[0]);
  turns.follows = 1;
  close(ends[1]);
  scan_turns_take(&turns, 1, 0);
  expect(!scan_turns_take(&turns, 1, 0), "a lost parent ends it");
  close(ends[0]);
}

static double seconds_now(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "scan_turns_test: %s\n", what);
}
