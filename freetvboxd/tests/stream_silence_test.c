#include <stdio.h>
#include "stream_silence.h"

static int failures;

static void expect(int condition, const char *what);
static struct stream_silence silent_since(int64_t ms);

static void test_short_gaps(void) {
  const struct stream_silence silence = silent_since(1000);
  expect(stream_silence_look(&silence, 11000) == STREAM_SILENCE_WAIT, "10 seconds are a short gap");
  expect(stream_silence_look(&silence, 11001) == STREAM_SILENCE_TUNE_AGAIN,
    "after 10 seconds the tuner tunes again");
}

static void test_one_tune_only(void) {
  struct stream_silence silence = silent_since(0);
  stream_silence_tuned(&silence, 0, 19000);
  expect(stream_silence_look(&silence, 19000) == STREAM_SILENCE_ASK_FOR_RECORDING,
    "with no lock the use of the stream decides");
  stream_silence_answer(&silence, 0);
  expect(stream_silence_look(&silence, 19000) == STREAM_SILENCE_END,
    "a stream that is no recording ends");
}

static void test_a_lock_gets_time(void) {
  struct stream_silence silence = silent_since(0);
  stream_silence_tuned(&silence, 1, 10500);
  expect(stream_silence_look(&silence, 15500) == STREAM_SILENCE_WAIT, "data may follow the lock");
  expect(stream_silence_look(&silence, 15501) == STREAM_SILENCE_ASK_FOR_RECORDING,
    "but not for ever");
}

static void test_a_recording_waits_longer(void) {
  struct stream_silence silence = silent_since(0);
  stream_silence_tuned(&silence, 0, 19000);
  stream_silence_answer(&silence, 1);
  expect(stream_silence_look(&silence, 30000) == STREAM_SILENCE_WAIT, "a recording waits 30 seconds");
  expect(stream_silence_look(&silence, 30001) == STREAM_SILENCE_END, "and then ends too");
}

static void test_data_starts_afresh(void) {
  struct stream_silence silence = silent_since(0);
  stream_silence_tuned(&silence, 1, 10500);
  stream_silence_answer(&silence, 1);
  stream_silence_data(&silence, 12000);
  expect(stream_silence_look(&silence, 22000) == STREAM_SILENCE_WAIT &&
    stream_silence_look(&silence, 22001) == STREAM_SILENCE_TUNE_AGAIN,
    "after new data the next gap gets its own tune");
}

int main(void) {
  test_short_gaps();
  test_one_tune_only();
  test_a_lock_gets_time();
  test_a_recording_waits_longer();
  test_data_starts_afresh();
  if (failures) return 1;
  printf("stream_silence_test: ok\n");
  return 0;
}

static struct stream_silence silent_since(int64_t ms) {
  struct stream_silence silence;
  stream_silence_data(&silence, ms);
  return silence;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "stream_silence_test: %s\n", what);
  failures++;
}
