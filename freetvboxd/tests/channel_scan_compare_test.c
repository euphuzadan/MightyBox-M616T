#include <stdio.h>
#include <string.h>
#include "channel_scan_compare.h"
#include "channel_scan_signal.h"
#include "monotonic.h"

#define SBS_VHF 184500000
#define SBS_UHF 578500000
#define SEVEN_VHF 177500000
#define SEVEN_UHF 571500000
#define SAMPLE_MS 3000

static int failures;
static int64_t now_ms;
static int sample_ms;
static int samples;
static uint32_t noisy_hz;
static uint32_t busy_hz;

static void test_one_noisy_round(void);
static void test_four_minutes(void);
static void test_no_free_tuner(void);
static void compare(struct channel_scan_mux *muxes, int count);
static int takes_over(const struct channel_scan_mux *muxes, int from, int to);
static int bandwidth_of(uint32_t frequency_hz);
static int errors_last_hour(uint32_t frequency_hz);
static int stopped(void);
static void progress(int done, int total);
static struct channel_scan_mux mux(uint32_t frequency_hz, int tsid, int channels);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_one_noisy_round();
  test_four_minutes();
  test_no_free_tuner();
  if (failures) return 1;
  printf("channel_scan_compare_test: ok\n");
  return 0;
}

int64_t monotonic_ms(void) {
  return now_ms;
}

struct channel_scan_reading channel_scan_read_sample(const struct channel_scan_tuning *tuning) {
  now_ms += sample_ms;
  samples++;
  if (tuning->frequency_hz == busy_hz) return (struct channel_scan_reading){0};
  struct channel_scan_reading reading = {.tuner_found = 1, .locked = 1, .strength_percent = 85};
  if (tuning->frequency_hz != noisy_hz) return reading;
  noisy_hz = 0;
  reading.errors = 5;
  return reading;
}

static void test_one_noisy_round(void) {
  const char *test = "one noisy round";
  const uint32_t noisy[] = {SBS_VHF, SBS_UHF};
  for (int i = 0; i < 2; i++) {
    struct channel_scan_mux muxes[] = {mux(SBS_VHF, 330, 6), mux(SBS_UHF, 330, 2)};
    noisy_hz = noisy[i];
    compare(muxes, 2);
    expect(muxes[i].quality.bad_rounds == 1, test, "the noise is in the measurement");
    expect(!takes_over(muxes, 0, 1), test, "the copy with 6 channels never gives them to 2");
  }
  struct channel_scan_mux muxes[] = {mux(SBS_VHF, 330, 6), mux(SBS_UHF, 330, 2)};
  noisy_hz = 0;
  compare(muxes, 2);
  expect(takes_over(muxes, 1, 0), test, "without noise the 2 go to the copy with 6");
}

static void test_four_minutes(void) {
  const char *test = "four minutes";
  struct channel_scan_mux muxes[] = {mux(SBS_VHF, 330, 6), mux(SBS_UHF, 330, 0),
    mux(SEVEN_VHF, 504, 0), mux(SEVEN_UHF, 504, 3), mux(226500000, 545, 2)};
  compare(muxes, 5);
  expect(muxes[0].quality.rounds && muxes[2].quality.rounds, test, "both pairs fit in the time");
  for (int i = 0; i < 5; i++) expect(!muxes[i].not_compared, test, "so nothing is left out");
  struct channel_scan_mux slow[] = {muxes[0], muxes[1], muxes[2], muxes[3], muxes[4]};
  sample_ms = 100000;
  samples = 0;
  compare(slow, 5);
  expect(samples == 3, test, "no sample starts after 4 minutes");
  expect(!slow[0].not_compared && slow[0].quality.rounds, test, "the first pair was compared");
  expect(slow[2].not_compared && slow[3].not_compared, test, "the second pair was not");
  expect(!slow[2].quality.rounds && !takes_over(slow, 3, 2), test, "so it moves nothing");
  expect(!slow[4].not_compared, test, "a frequency with no copy needs no comparison");
}

static void test_no_free_tuner(void) {
  const char *test = "no free tuner";
  struct channel_scan_mux muxes[] = {mux(SBS_VHF, 330, 0), mux(SBS_UHF, 330, 6)};
  busy_hz = SBS_UHF;
  compare(muxes, 2);
  busy_hz = 0;
  expect(muxes[0].not_compared && muxes[1].not_compared, test, "the pair was not compared");
}

static void compare(struct channel_scan_mux *muxes, int count) {
  static const struct channel_scan_compare_hooks hooks = {
    bandwidth_of, errors_last_hour, errors_last_hour, stopped, progress,
  };
  if (!sample_ms) sample_ms = SAMPLE_MS;
  channel_scan_compare(&hooks, muxes, count);
  sample_ms = SAMPLE_MS;
}

static int takes_over(const struct channel_scan_mux *muxes, int from, int to) {
  const int copies[] = {from, to};
  return channel_scan_best_copy(muxes, copies, 2) == to &&
    channel_scan_can_take_over(&muxes[to], &muxes[from]);
}

static int bandwidth_of(uint32_t frequency_hz) {
  (void)frequency_hz;
  return 7;
}

static int errors_last_hour(uint32_t frequency_hz) {
  (void)frequency_hz;
  return 0;
}

static int stopped(void) {
  return 0;
}

static void progress(int done, int total) {
  (void)done;
  (void)total;
}

static struct channel_scan_mux mux(uint32_t frequency_hz, int tsid, int channels) {
  struct channel_scan_mux out;
  memset(&out, 0, sizeof out);
  out.frequency_hz = frequency_hz;
  out.scanned_ok = 1;
  out.services = 6;
  out.onid = 3202;
  out.tsid = tsid;
  out.channels = channels;
  return out;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "channel_scan_compare_test %s: %s\n", test, what);
  failures++;
}
