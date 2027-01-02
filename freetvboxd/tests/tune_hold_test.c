#define _GNU_SOURCE
#define main freetvboxd_main
#include <time.h>
static int pretend_nanosleep(const struct timespec *wait, struct timespec *left);
#define nanosleep pretend_nanosleep
static int freetvboxd_main(int argc, char **argv) __attribute__((unused));
#include "freetvboxd.c"
#undef main

#define LOAD_FINISHES_NEVER INT64_MAX

static int64_t clock_ms;
static int64_t load_finishes_ms;
static int64_t tuned_ms;
static int plays;
static int records;
static int failures;

static void test_no_hold_without_a_load(void);
static void test_first_tune_waits_for_the_load(void);
static void test_first_tune_waits_under_two_seconds(void);
static void test_late_load_only_when_unused(void);
static void test_tune_in_a_late_load_waits(void);
static void test_load_that_never_ends_lets_tunes_go(void);
static void begin(void);
static int64_t tune(void);
static void expect(int condition, const char *what);

int main(void) {
  test_no_hold_without_a_load();
  test_first_tune_waits_for_the_load();
  test_first_tune_waits_under_two_seconds();
  test_late_load_only_when_unused();
  test_tune_in_a_late_load_waits();
  test_load_that_never_ends_lets_tunes_go();
  if (failures) return 1;
  printf("TUNE HOLD TEST OK\n");
  return 0;
}

static void test_no_hold_without_a_load(void) {
  begin();
  expect(tune() == 0, "no load: a tune starts at once");
}

static void test_first_tune_waits_for_the_load(void) {
  begin();
  hold_first_tunes();
  load_finishes_ms = clock_ms + 500;
  const int64_t waited = tune();
  expect(waited >= 500 && waited < 600, "the first tune starts when the load ends");
  expect(tune() == 0, "the next tune starts at once");
}

static void test_first_tune_waits_under_two_seconds(void) {
  begin();
  hold_first_tunes();
  const int64_t waited = tune();
  expect(waited >= 1000 && waited < 2000, "a long load costs the first tune under 2 seconds");
}

static void test_late_load_only_when_unused(void) {
  begin();
  plays = 1;
  expect(!hold_tunes_while_unused(), "no late load while something plays or a game is open");
  begin();
  records = 1;
  expect(!hold_tunes_while_unused(), "no late load during a recording");
  begin();
  slots[2].state = STREAMING;
  expect(!hold_tunes_while_unused(), "no late load while a tuner is in use");
  begin();
  slots[1].kept_for_live = 1;
  expect(!hold_tunes_while_unused(), "no late load while a tuner is kept for live TV");
  expect(tune() == 0, "a refused late load holds no tune");
  begin();
  expect(hold_tunes_while_unused(), "a late load on an unused box");
}

static void test_tune_in_a_late_load_waits(void) {
  begin();
  hold_tunes_while_unused();
  load_finishes_ms = clock_ms + 6000;
  const int64_t waited = tune();
  expect(waited >= 6000 && waited < 6100, "a tune in a late load starts when the load ends");
}

static void test_load_that_never_ends_lets_tunes_go(void) {
  begin();
  hold_tunes_while_unused();
  const int64_t waited = tune();
  expect(waited >= 9000 && waited < 11000, "a load that hangs holds a tune for 10 seconds");
  clock_ms += TUNE_HOLD_LIMIT_MS;
  expect(tune() == 0, "and later tunes not at all");
}

static void begin(void) {
  clock_ms = 100000;
  load_finishes_ms = LOAD_FINISHES_NEVER;
  plays = records = 0;
  memset(slots, 0, sizeof slots);
  let_tunes_go();
}

static int64_t tune(void) {
  slots[0].client = 5;
  slots[0].state = TUNING;
  const int64_t asked = clock_ms;
  tune_and_lock(&slots[0]);
  slots[0].state = IDLE;
  return tuned_ms - asked;
}

static int pretend_nanosleep(const struct timespec *wait, struct timespec *left) {
  (void)left;
  clock_ms += wait->tv_sec * 1000 + wait->tv_nsec / 1000000;
  if (clock_ms >= load_finishes_ms) let_tunes_go();
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

int64_t monotonic_ms(void) { return clock_ms; }
int display_plays(void) { return plays; }
int library_recordings_now(void) { return records; }
int lock_gate_stopped(const struct lock_gate *gate, int64_t now_ms) {
  return (void)gate, (void)now_ms, 0;
}
int tuner_layout_is_lost(void) {
  tuned_ms = clock_ms;
  return 1;
}
enum lock_search_result lock_search_run(const struct lock_search_hooks *hooks, void *tuner) {
  return (void)hooks, (void)tuner, LOCK_SEARCH_NOTHING;
}
uint32_t tuner_layout_bus(const uint32_t *module) { return (void)module, 0; }
uint32_t tuner_layout_demodulator(const uint32_t *module) { return (void)module, 0; }
uint32_t tuner_layout_tuner_address(const uint32_t *module) { return (void)module, 0; }
int tuner_layout_uses_lock_call(const uint32_t *module, uint32_t lock_call) {
  return (void)module, (void)lock_call, 0;
}
int DTV_frontend_ExitStandby(word *module) { return (void)module, 0; }
int MXL101SF_HY_LockStatus(word *module) { return (void)module, 0; }
int HY_MXL101SF_HY_setAddInfo(word bus, word demodulator, word tuner) {
  return (void)bus, (void)demodulator, (void)tuner, 0;
}
int MxLWare_API_GetDemodStatus(word item, word *answer) { return (void)item, (void)answer, 0; }
