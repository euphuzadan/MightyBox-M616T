#include <stdio.h>
#include <unistd.h>
#include "channel_scan_known.h"

#define KNOWN_PATH "build/tests/channel-scan-known.txt"
#define SEVEN 177500000
#define TEN 219500000
#define NOW 1798553332

static int failures;

static void test_first_scan_offers_everything(void);
static void test_deleted_and_new_channels(void);
static void test_each_frequency_has_its_own_time(void);
static void test_clock_that_went_back(void);
static void expect(int condition, const char *what);

int main(void) {
  test_first_scan_offers_everything();
  test_deleted_and_new_channels();
  test_each_frequency_has_its_own_time();
  test_clock_that_went_back();
  if (failures) return 1;
  printf("channel_scan_known_test: ok\n");
  return 0;
}

static void test_first_scan_offers_everything(void) {
  unlink(KNOWN_PATH);
  channel_scan_known_load(KNOWN_PATH, NOW);
  expect(!channel_scan_known_before(SEVEN, NOW - 86400), "with no saved time nothing is left out");
}

static void test_deleted_and_new_channels(void) {
  channel_scan_known_note(SEVEN, NOW);
  channel_scan_known_save(KNOWN_PATH);
  channel_scan_known_load(KNOWN_PATH, NOW + 60);
  expect(channel_scan_known_before(SEVEN, NOW - 86400), "a channel that was offered before stays out");
  expect(!channel_scan_known_before(SEVEN, NOW + 30), "a channel first seen after that is new");
  expect(!channel_scan_known_before(SEVEN, 0), "a missing time never hides a channel");
}

static void test_each_frequency_has_its_own_time(void) {
  expect(!channel_scan_known_before(TEN, NOW - 86400), "a frequency that was never read is not known");
  channel_scan_known_note(TEN, NOW + 100);
  channel_scan_known_note(SEVEN, NOW + 200);
  channel_scan_known_save(KNOWN_PATH);
  channel_scan_known_load(KNOWN_PATH, NOW + 300);
  expect(channel_scan_known_before(TEN, NOW + 50) && !channel_scan_known_before(TEN, NOW + 150),
    "the time of one frequency");
  expect(channel_scan_known_before(SEVEN, NOW + 150), "does not change the time of another");
}

static void test_clock_that_went_back(void) {
  channel_scan_known_load(KNOWN_PATH, NOW - 1000);
  expect(!channel_scan_known_before(SEVEN, NOW - 2000), "a time in the future counts as no time");
  unlink(KNOWN_PATH);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL channel_scan_known: %s\n", what);
}
