#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "voice_clip.h"

#define REPORTS_PATH "freetvboxd/tests/fixtures/voice-abc.reports"
#define REPORT_COUNT 1044
#define FRAME_SAMPLES VOICE_SBC_FRAME_SAMPLES
#define RELEASE_CLICK_FRAME 500
#define QUIET_SAMPLES (VOICE_SAMPLE_RATE / 10)
#define GUARD_SAMPLES 16
#define LOUD 500
#define SHORTEST_SPEECH_FRAMES 15

static int failures;
static uint8_t reports[REPORT_COUNT][VOICE_SBC_REPORT_BYTES];
static struct voice_clip clip;

static void test_capture_keeps_speech_and_drops_release_click(void);
static void test_capture_levels_rise_while_speaking(void);
static void test_silence_has_no_speech(void);
static void test_clip_stops_at_limit(void);
static void test_key_reports_are_ignored(void);
static void test_pause_after_speech_ends_capture(void);
static void test_release_gap_does_not_end_capture(void);
static void test_silence_alone_does_not_end_capture(void);
static void test_shortest_speech(void);
static void test_copy_adds_quiet(void);
static void test_copy_of_the_longest_clip_fits(void);
static void make_loud_clip(int from, int loud_frames, int frames);
static enum voice_clip_add add_reports(int first, int count);
static void add_capture(int *loudest);
static void load_reports(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  load_reports();
  test_capture_keeps_speech_and_drops_release_click();
  test_capture_levels_rise_while_speaking();
  test_silence_has_no_speech();
  test_clip_stops_at_limit();
  test_key_reports_are_ignored();
  test_pause_after_speech_ends_capture();
  test_release_gap_does_not_end_capture();
  test_silence_alone_does_not_end_capture();
  test_shortest_speech();
  test_copy_adds_quiet();
  test_copy_of_the_longest_clip_fits();
  if (failures) {
    printf("voice_clip_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("voice_clip_test: all passed\n");
  return 0;
}

static void test_pause_after_speech_ends_capture(void) {
  const char *test = "pause after speech ends capture";
  voice_clip_start(&clip);
  enum voice_clip_add added = add_reports(0, 2 * 470);
  expect(added == VOICE_CLIP_ADDED, test, "speech alone keeps listening");
  int quiet_frames = 0;
  for (int round = 0; round < 2 && added != VOICE_CLIP_SPEECH_ENDED; round++) {
    voice_sbc_start(&clip.decoder);
    for (int i = 0; i < 2 * 140 && added != VOICE_CLIP_SPEECH_ENDED; i += 2) {
      added = add_reports(i, 2);
      quiet_frames++;
    }
  }
  expect(added == VOICE_CLIP_SPEECH_ENDED, test, "a second of quiet ends it");
  expect(quiet_frames >= 90 && quiet_frames <= 140, test, "ends after about one second");
}

static void test_release_gap_does_not_end_capture(void) {
  const char *test = "release gap does not end capture";
  voice_clip_start(&clip);
  expect(add_reports(0, REPORT_COUNT) == VOICE_CLIP_ADDED, test,
    "a normal hold-and-release keeps listening to the end");
}

static void test_silence_alone_does_not_end_capture(void) {
  const char *test = "silence alone does not end capture";
  voice_clip_start(&clip);
  enum voice_clip_add added = VOICE_CLIP_ADDED;
  for (int round = 0; round < 3; round++) {
    voice_sbc_start(&clip.decoder);
    for (int i = 0; i < 2 * 140; i += 2) {
      const enum voice_clip_add step = add_reports(i, 2);
      if (step == VOICE_CLIP_SPEECH_ENDED) added = step;
    }
  }
  expect(added != VOICE_CLIP_SPEECH_ENDED, test, "no speech, no early end");
}

static void test_shortest_speech(void) {
  const char *test = "shortest speech";
  int first;
  make_loud_clip(60, SHORTEST_SPEECH_FRAMES - 1, 200);
  expect(voice_clip_finish(&clip, &first) == 0, test, "less than 150 ms is no speech");
  make_loud_clip(60, SHORTEST_SPEECH_FRAMES, 200);
  expect(voice_clip_finish(&clip, &first) > 0, test, "150 ms is speech");
}

static void test_copy_adds_quiet(void) {
  const char *test = "copy adds quiet";
  static int16_t copy[VOICE_CLIP_SAMPLES_LIMIT + GUARD_SAMPLES];
  memset(copy, 1, sizeof copy);
  make_loud_clip(60, SHORTEST_SPEECH_FRAMES, 200);
  int first;
  const int count = voice_clip_finish(&clip, &first);
  const int copied = voice_clip_copy(&clip, first, count, copy);
  expect(copied == count + QUIET_SAMPLES, test, "100 ms longer");
  expect(!memcmp(copy, clip.pcm + first, (size_t)count * sizeof *copy), test, "same speech");
  int loud = 0;
  for (int i = count; i < count + QUIET_SAMPLES; i++) loud += copy[i] != 0;
  expect(!loud, test, "zeros after the speech");
  expect(copy[count + QUIET_SAMPLES] != 0, test, "nothing after the quiet changes");
}

static void test_copy_of_the_longest_clip_fits(void) {
  const char *test = "copy of the longest clip";
  static int16_t copy[VOICE_CLIP_SAMPLES_LIMIT + GUARD_SAMPLES];
  memset(copy, 1, sizeof copy);
  make_loud_clip(0, VOICE_CLIP_FRAME_LIMIT, VOICE_CLIP_FRAME_LIMIT);
  int first;
  const int count = voice_clip_finish(&clip, &first);
  expect(first == 0 && count == 124800, test, "all but the release noise");
  expect(voice_clip_copy(&clip, first, count, copy) == 126400, test, "speech and quiet");
  expect(copy[count - 1] == LOUD && copy[count] == 0, test, "the last of the speech stays");
  expect(copy[VOICE_CLIP_SAMPLES_LIMIT] != 0, test, "nothing after the limit changes");
}

static void make_loud_clip(int from, int loud_frames, int frames) {
  voice_clip_start(&clip);
  memset(clip.pcm, 0, sizeof clip.pcm);
  for (int i = 0; i < loud_frames * FRAME_SAMPLES; i++) clip.pcm[from * FRAME_SAMPLES + i] = LOUD;
  clip.frames = frames;
}

static enum voice_clip_add add_reports(int first, int count) {
  enum voice_clip_add last = VOICE_CLIP_IGNORED;
  int level;
  for (int i = first; i < first + count; i++) {
    const enum voice_clip_add added = voice_clip_add_report(&clip, reports[i],
      VOICE_SBC_REPORT_BYTES, &level);
    if (added != VOICE_CLIP_IGNORED) last = added;
  }
  return last;
}

static void test_capture_keeps_speech_and_drops_release_click(void) {
  const char *test = "capture keeps speech and drops release click";
  int loudest;
  add_capture(&loudest);
  expect(clip.frames == REPORT_COUNT / 2, test, "every frame decodes");
  int first = 0;
  const int count = voice_clip_finish(&clip, &first);
  const int first_frame = first / FRAME_SAMPLES;
  const int end_frame = (first + count) / FRAME_SAMPLES;
  expect(first_frame >= 150 && first_frame <= 180, test, "starts just before the A");
  expect(end_frame >= 460 && end_frame < RELEASE_CLICK_FRAME, test, "ends after the C");
  expect(count >= 2 * VOICE_SAMPLE_RATE && count <= 3 * VOICE_SAMPLE_RATE, test,
    "keeps 2 to 3 seconds");
}

static void test_capture_levels_rise_while_speaking(void) {
  const char *test = "capture levels rise while speaking";
  int loudest;
  add_capture(&loudest);
  expect(loudest >= 80, test, "the loudest frame nears full scale");
  expect(voice_clip_level(clip.pcm, FRAME_SAMPLES) < 5, test, "the first frame is quiet");
}

static void test_silence_has_no_speech(void) {
  const char *test = "silence has no speech";
  voice_clip_start(&clip);
  int level;
  for (int i = 0; i < 2 * 140; i++) voice_clip_add_report(&clip, reports[i], VOICE_SBC_REPORT_BYTES,
    &level);
  int first = -1;
  expect(clip.frames == 140, test, "frames decode");
  expect(voice_clip_finish(&clip, &first) == 0, test, "no speech found");
}

static void test_clip_stops_at_limit(void) {
  const char *test = "clip stops at limit";
  voice_clip_start(&clip);
  enum voice_clip_add added = VOICE_CLIP_ADDED;
  int level;
  for (int round = 0; round < 3 && added != VOICE_CLIP_FULL; round++) {
    voice_sbc_start(&clip.decoder);
    for (int i = 0; i < REPORT_COUNT && added != VOICE_CLIP_FULL; i++) {
      added = voice_clip_add_report(&clip, reports[i], VOICE_SBC_REPORT_BYTES, &level);
    }
  }
  expect(added == VOICE_CLIP_FULL, test, "reports full");
  expect(clip.frames == VOICE_CLIP_FRAME_LIMIT, test, "holds 8 seconds");
  expect(voice_clip_add_report(&clip, reports[0], VOICE_SBC_REPORT_BYTES, &level) ==
    VOICE_CLIP_FULL, test, "a full clip takes no more");
}

static void test_key_reports_are_ignored(void) {
  const char *test = "key reports are ignored";
  voice_clip_start(&clip);
  const uint8_t key[3] = {0x01, 0x44, 0x00};
  int level = 0;
  expect(voice_clip_add_report(&clip, key, sizeof key, &level) == VOICE_CLIP_IGNORED, test,
    "ignored");
  expect(level == VOICE_CLIP_NO_LEVEL && clip.frames == 0, test, "no frame or level");
}

static void add_capture(int *loudest) {
  voice_clip_start(&clip);
  *loudest = 0;
  for (int i = 0; i < REPORT_COUNT; i++) {
    int level;
    voice_clip_add_report(&clip, reports[i], VOICE_SBC_REPORT_BYTES, &level);
    if (level > *loudest) *loudest = level;
  }
}

static void load_reports(void) {
  FILE *file = fopen(REPORTS_PATH, "rb");
  if (!file || fread(reports, sizeof reports, 1, file) != 1) {
    printf("voice_clip_test: cannot read %s\n", REPORTS_PATH);
    exit(1);
  }
  fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
