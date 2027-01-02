#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static ssize_t pretend_sendto(int file, const void *bytes, size_t size, int flags,
  const struct sockaddr *address, socklen_t length);

#define sendto pretend_sendto
#define voice_link_decode pretend_decode
#define monotonic_ms pretend_now
#include "../bt_service.c"
#undef sendto
#undef voice_link_decode
#undef monotonic_ms
#include "fake_bsa.h"
#include "fake_bt_box.h"

#define REPORTS_PATH "freetvboxd/tests/fixtures/voice-abc.reports"
#define WORK_FOLDER "build/tests/bt-voice"
#define REPORT_COUNT 1044
#define REPORT_BYTES VOICE_SBC_REPORT_BYTES
#define REPORT_MS 4
#define RECORD_BYTES (sizeof(uint32_t) + sizeof(uint16_t) + REPORT_BYTES)
#define QUIET_REPORTS 280
#define SPEECH_FROM 300
#define SPEECH_REPORTS 640
#define SHORT_SPEECH_REPORTS 200
#define QUIET_SAMPLES (VOICE_SAMPLE_RATE / 10)
#define MESSAGES_BYTES 65536

static int failures;
static uint8_t reports[REPORT_COUNT][REPORT_BYTES];
static pthread_mutex_t model = PTHREAD_MUTEX_INITIALIZER;
static _Atomic int64_t now_ms;
static enum voice_link_result answer;
static int calls;
static int16_t given[VOICE_CLIP_SAMPLES_LIMIT];
static int given_count;
static int16_t speech[VOICE_CLIP_SAMPLES_LIMIT];
static int speech_count;
static pthread_mutex_t message_lock = PTHREAD_MUTEX_INITIALIZER;
static char messages[MESSAGES_BYTES];

static void test_press_gives_speech_then_quiet(void);
static void test_nothing_said_never_calls_the_model(void);
static void test_longest_press_fits(void);
static void test_short_press_after_a_long_one(void);
static void test_press_while_the_model_works(void);
static void test_speech_that_the_box_ends(void);
static void test_answers_without_text(void);
static void test_recording_keeps_the_packets(void);
static void begin(void);
static void hold(int first, int count);
static void release(void);
static void keep_speech(void);
static void wait_for_the_model(void);
static void expect_speech_then_quiet(const char *test);
static void load_reports(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  (void)fake_link_closes;
  load_reports();
  mkdir(WORK_FOLDER, 0755);
  snprintf(run_directory, sizeof run_directory, "%s", WORK_FOLDER);
  snprintf(data_directory, sizeof data_directory, "%s", WORK_FOLDER);
  test_press_gives_speech_then_quiet();
  test_nothing_said_never_calls_the_model();
  test_longest_press_fits();
  test_short_press_after_a_long_one();
  test_press_while_the_model_works();
  test_speech_that_the_box_ends();
  test_answers_without_text();
  test_recording_keeps_the_packets();
  if (failures) {
    printf("bt_voice_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("bt_voice_test: all passed\n");
  return 0;
}

static void test_press_gives_speech_then_quiet(void) {
  const char *test = "a press gives speech, then quiet";
  begin();
  hold(0, REPORT_COUNT);
  release();
  wait_for_the_model();
  expect_speech_then_quiet(test);
  expect(strstr(messages, "voice working\nvoice text mute\n") != NULL, test, "the text arrives");
}

static void test_nothing_said_never_calls_the_model(void) {
  const char *test = "nothing said";
  begin();
  const uint8_t start_message[REPORT_BYTES] = "\x1enanosic voice start ";
  handle_voice(start_message, REPORT_BYTES);
  release();
  expect(!calls && strstr(messages, "voice nospeech") != NULL, test, "a press with no sound");
  begin();
  hold(0, QUIET_REPORTS);
  release();
  expect(!calls && strstr(messages, "voice nospeech") != NULL, test, "a press with silence only");
}

static void test_longest_press_fits(void) {
  const char *test = "the longest press";
  begin();
  for (int round = 0; round < 4; round++) hold(SPEECH_FROM, SPEECH_REPORTS);
  expect(voice_clip.frames == VOICE_CLIP_FRAME_LIMIT, test, "the clip is full");
  release();
  wait_for_the_model();
  expect_speech_then_quiet(test);
  expect(given_count <= VOICE_CLIP_SAMPLES_LIMIT, test, "the model takes the length");
}

static void test_short_press_after_a_long_one(void) {
  const char *test = "a short press after a long one";
  begin();
  hold(SPEECH_FROM, SPEECH_REPORTS);
  release();
  wait_for_the_model();
  const int long_count = given_count;
  calls = 0;
  messages[0] = 0;
  hold(SPEECH_FROM, SHORT_SPEECH_REPORTS);
  release();
  wait_for_the_model();
  expect(given_count + QUIET_SAMPLES < long_count, test, "the second clip is shorter");
  expect_speech_then_quiet(test);
}

static void test_press_while_the_model_works(void) {
  const char *test = "a press while the model works";
  begin();
  pthread_mutex_lock(&model);
  hold(SPEECH_FROM, SHORT_SPEECH_REPORTS);
  release();
  hold(0, REPORT_COUNT);
  now_ms += VOICE_CLIP_GAP_MS;
  run_voice(now_ms);
  pthread_mutex_unlock(&model);
  wait_for_the_model();
  expect_speech_then_quiet(test);
}

static void test_speech_that_the_box_ends(void) {
  const char *test = "speech that the box ends";
  begin();
  hold(SPEECH_FROM, SPEECH_REPORTS);
  for (int round = 0; round < 2 && !bt.voice.full; round++) {
    voice_sbc_start(&voice_clip.decoder);
    for (int i = 0; i < QUIET_REPORTS && !bt.voice.full; i += 2) hold(i, 2);
  }
  expect(bt.voice.full && voice_clip.frames < VOICE_CLIP_FRAME_LIMIT, test, "the pause ends it");
  keep_speech();
  run_voice(now_ms);
  wait_for_the_model();
  hold(0, QUIET_REPORTS);
  release();
  expect(calls == 1, test, "the rest of the press is skipped");
  expect(given_count == speech_count + QUIET_SAMPLES, test, "quiet follows the speech");
}

static void test_answers_without_text(void) {
  const char *test = "answers without text";
  begin();
  answer = VOICE_LINK_UNREACHABLE;
  hold(SPEECH_FROM, SPEECH_REPORTS);
  release();
  wait_for_the_model();
  expect(strstr(messages, "voice unavailable") != NULL, test, "no kit");
  begin();
  answer = VOICE_LINK_FAILED;
  hold(SPEECH_FROM, SPEECH_REPORTS);
  release();
  wait_for_the_model();
  expect(strstr(messages, "voice failed") != NULL, test, "the model stops");
}

static void test_recording_keeps_the_packets(void) {
  const char *test = "the voice recording test";
  static uint8_t kept[RECORD_BYTES * (SPEECH_REPORTS + 1)];
  begin();
  fclose(fopen(WORK_FOLDER "/" VOICE_FLAG_FILE, "w"));
  unlink(WORK_FOLDER "/" VOICE_FILE);
  for (int i = 0; i < SPEECH_REPORTS; i++) keep_voice(reports[SPEECH_FROM + i], REPORT_BYTES);
  hold(SPEECH_FROM, SPEECH_REPORTS);
  release();
  wait_for_the_model();
  unlink(WORK_FOLDER "/" VOICE_FLAG_FILE);
  FILE *file = fopen(WORK_FOLDER "/" VOICE_FILE, "rb");
  const size_t size = file ? fread(kept, 1, sizeof kept, file) : 0;
  if (file) fclose(file);
  expect(size == RECORD_BYTES * SPEECH_REPORTS, test, "one record for each packet");
  int same = 1;
  for (int i = 0; i < SPEECH_REPORTS; i++) {
    const uint8_t *packet = kept + i * RECORD_BYTES + RECORD_BYTES - REPORT_BYTES;
    same = same && !memcmp(packet, reports[SPEECH_FROM + i], REPORT_BYTES);
  }
  expect(same, test, "the packets as they came");
}

static void begin(void) {
  memset(&bt.voice, 0, sizeof bt.voice);
  voice_clip_start(&voice_clip);
  now_ms += 10000;
  answer = VOICE_LINK_TEXT;
  calls = 0;
  given_count = 0;
  messages[0] = 0;
}

static void hold(int first, int count) {
  for (int i = first; i < first + count; i++) {
    now_ms += REPORT_MS;
    handle_voice(reports[i], REPORT_BYTES);
  }
}

static void release(void) {
  if (!bt.voice.skipping) keep_speech();
  now_ms += VOICE_CLIP_GAP_MS;
  run_voice(now_ms);
}

static void keep_speech(void) {
  int first = 0;
  speech_count = voice_clip_finish(&voice_clip, &first);
  memcpy(speech, voice_clip.pcm + first, (size_t)speech_count * sizeof *speech);
}

static void wait_for_the_model(void) {
  for (int answered = 0; !answered; usleep(1000)) {
    pthread_mutex_lock(&message_lock);
    answered = strstr(messages, "voice text") || strstr(messages, "voice unavailable") ||
      strstr(messages, "voice failed");
    pthread_mutex_unlock(&message_lock);
  }
}

static void expect_speech_then_quiet(const char *test) {
  expect(calls == 1, test, "one call of the model");
  expect(speech_count > 0 && given_count == speech_count + QUIET_SAMPLES, test,
    "100 ms longer than the speech");
  expect(!memcmp(given, speech, (size_t)speech_count * sizeof *speech), test,
    "the speech is complete");
  int loud = 0;
  for (int i = speech_count; i < given_count; i++) loud += given[i] != 0;
  expect(!loud, test, "only zeros after the speech");
}

enum voice_link_result pretend_decode(const char *socket_path, const int16_t *pcm, int count,
  int timeout_seconds, char *text, size_t size) {
  (void)socket_path;
  (void)timeout_seconds;
  pthread_mutex_lock(&model);
  calls++;
  given_count = count;
  memcpy(given, pcm, (size_t)count * sizeof *given);
  pthread_mutex_unlock(&model);
  snprintf(text, size, "%s", answer == VOICE_LINK_TEXT ? "mute" : "");
  return answer;
}

int64_t pretend_now(void) {
  return now_ms;
}

static ssize_t pretend_sendto(int file, const void *bytes, size_t size, int flags,
  const struct sockaddr *address, socklen_t length) {
  (void)file;
  (void)flags;
  (void)address;
  (void)length;
  pthread_mutex_lock(&message_lock);
  const size_t used = strlen(messages);
  snprintf(messages + used, sizeof messages - used, "%.*s\n", (int)size, (const char *)bytes);
  pthread_mutex_unlock(&message_lock);
  return (ssize_t)size;
}

static void load_reports(void) {
  FILE *file = fopen(REPORTS_PATH, "rb");
  if (!file || fread(reports, sizeof reports, 1, file) != 1) {
    printf("bt_voice_test: cannot read %s\n", REPORTS_PATH);
    exit(1);
  }
  fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
