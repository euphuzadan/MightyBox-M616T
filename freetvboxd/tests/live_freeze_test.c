#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "player.h"
#include "pretend_player.h"

#define SECOND 1000
#define LOOK_MS 100
#define CHILD_SECONDS 60
struct sight {
  struct player_view view;
  struct pretend_truth truth;
};

static int failures;

static void run(void (*test)(void), const char *name);
static void test_every_step_that_helps(void);
static void test_a_picture_that_never_returns(void);
static void test_freezes_again_and_again(void);
static void test_a_freeze_that_ends_by_itself(void);
static void test_no_signal_at_all(void);
static void test_a_signal_that_returns(void);
static void test_sound_that_stutters(void);
static void test_radio(void);
static void test_a_channel_that_sends_no_video(void);
static void test_a_paused_picture(void);
static void test_the_kept_part(void);
static void test_picture_in_picture(void);
static void test_a_recording_that_hangs(void);
static void test_a_recording_that_nothing_helps(void);
static void test_a_damaged_part_of_a_recording(void);
static void test_a_paused_recording(void);
static void helped_by(enum pretend_cure cure, int64_t limit_ms, struct pretend_steps wanted);
static void play_live(const char *channel);
static void play_recording(void);
static void expect_steps(struct pretend_steps wanted, const char *what);
static struct sight pass(int64_t milliseconds);
static void expect(int condition, const char *what);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  run(test_every_step_that_helps, "every step that helps");
  run(test_a_picture_that_never_returns, "a picture that never returns");
  run(test_freezes_again_and_again, "freezes again and again");
  run(test_a_freeze_that_ends_by_itself, "a freeze that ends by itself");
  run(test_no_signal_at_all, "no signal at all");
  run(test_a_signal_that_returns, "a signal that returns");
  run(test_sound_that_stutters, "sound that stutters");
  run(test_radio, "radio");
  run(test_a_channel_that_sends_no_video, "a channel that sends no video");
  run(test_a_paused_picture, "a paused picture");
  run(test_the_kept_part, "the kept part");
  run(test_picture_in_picture, "picture in picture");
  run(test_a_recording_that_hangs, "a recording that hangs");
  run(test_a_recording_that_nothing_helps, "a recording that nothing helps");
  run(test_a_damaged_part_of_a_recording, "a damaged part of a recording");
  run(test_a_paused_recording, "a paused recording");
  if (!failures) puts("live_freeze_test OK");
  return failures != 0;
}

static void run(void (*test)(void), const char *name) {
  fflush(stdout);
  const pid_t child = fork();
  if (!child) {
    alarm(CHILD_SECONDS);
    failures = 0;
    pretend_time_begin();
    pretend_player_begin(0);
    if (player_start()) abort();
    test();
    fflush(stdout);
    _exit(failures != 0);
  }
  int status = 0;
  waitpid(child, &status, 0);
  if (!status) return;
  printf("FAILED: %s\n", name);
  failures++;
}

static void test_every_step_that_helps(void) {
  helped_by(PRETEND_CURED_BY_FLUSH, 11 * SECOND, (struct pretend_steps){1, 0, 0});
  helped_by(PRETEND_CURED_BY_START, 16 * SECOND, (struct pretend_steps){1, 1, 0});
  helped_by(PRETEND_CURED_BY_TUNE, 25 * SECOND, (struct pretend_steps){1, 1, 1});
}

static void helped_by(enum pretend_cure cure, int64_t limit_ms, struct pretend_steps wanted) {
  play_live("tv-0");
  const struct pretend_steps before = pretend_steps_taken();
  pretend_hang_picture(cure);
  pass(7 * SECOND);
  expect(pretend_steps_taken().flushes == before.flushes, "a short stop is left alone");
  const struct sight sight = pass(limit_ms - 7 * SECOND);
  const struct pretend_steps after = pretend_steps_taken();
  expect(after.flushes - before.flushes == wanted.flushes &&
    after.starts - before.starts == wanted.starts && after.tunes - before.tunes == wanted.tunes,
    "the gentlest step that helps is the last one");
  expect(sight.view.state == UI_PLAYER_PLAYING && sight.truth.tuners_held == 1 &&
    !sight.truth.fault, "live TV plays on one tuner");
  player_stop();
  pass(700 * SECOND);
}

static void test_a_picture_that_never_returns(void) {
  play_live("tv-0");
  pretend_hang_picture(PRETEND_NEVER_CURED);
  pass(3600 * SECOND);
  expect_steps((struct pretend_steps){1, 1, 1}, "each step runs once in an hour");
}

static void test_freezes_again_and_again(void) {
  play_live("tv-0");
  for (int i = 0; i < 30; i++) {
    pretend_hang_picture(PRETEND_CURED_BY_FLUSH);
    pass(18 * SECOND);
  }
  const struct pretend_steps steps = pretend_steps_taken();
  expect(steps.flushes >= 5 && steps.flushes <= 6 && steps.tunes == 1, "six steps in ten minutes");
}

static void test_a_freeze_that_ends_by_itself(void) {
  play_live("tv-0");
  for (int i = 0; i < 20; i++) {
    pretend_hang_picture(PRETEND_NEVER_CURED);
    pass(6 * SECOND);
    pretend_let_picture_go();
    pass(2 * SECOND);
  }
  expect_steps((struct pretend_steps){0, 0, 0}, "poor reception causes no step");
}

static void test_no_signal_at_all(void) {
  play_live("tv-0");
  pretend_hang_picture(PRETEND_NEVER_CURED);
  pretend_sound_stops(1);
  pass(120 * SECOND);
  expect_steps((struct pretend_steps){0, 0, 0}, "no signal causes no step");
}

static void test_a_signal_that_returns(void) {
  play_live("tv-0");
  pretend_hang_picture(PRETEND_NEVER_CURED);
  pretend_sound_stops(1);
  pass(60 * SECOND);
  pretend_sound_stops(0);
  pass(5 * SECOND);
  expect_steps((struct pretend_steps){0, 0, 0}, "the picture gets time after the sound returns");
}

static void test_sound_that_stutters(void) {
  play_live("tv-0");
  pretend_hang_picture(PRETEND_NEVER_CURED);
  for (int i = 0; i < 10; i++) {
    pretend_sound_stops(1);
    pass(5 * SECOND);
    pretend_sound_stops(0);
    pass(4 * SECOND);
  }
  expect_steps((struct pretend_steps){0, 0, 0}, "broken sound causes no step");
}

static void test_radio(void) {
  player_play(PLAYER_LIVE, "radio-0");
  pass(120 * SECOND);
  expect_steps((struct pretend_steps){0, 0, 0}, "radio causes no step");
}

static void test_a_channel_that_sends_no_video(void) {
  play_live("tv-0");
  pretend_hang_picture(PRETEND_NEVER_CURED);
  pretend_video_data(0);
  pass(120 * SECOND);
  expect_steps((struct pretend_steps){0, 0, 0}, "no video data causes no step");
}

static void test_a_paused_picture(void) {
  play_live("tv-0");
  player_set_paused(1);
  pass(300 * SECOND);
  expect_steps((struct pretend_steps){0, 0, 0}, "a pause causes no step");
}

static void test_the_kept_part(void) {
  play_live("tv-0");
  player_skip(-30);
  pass(5 * SECOND);
  pretend_hang_picture(PRETEND_NEVER_CURED);
  pass(20 * SECOND);
  expect(!pretend_steps_taken().flushes && !pretend_steps_taken().starts,
    "the kept part of live TV causes no step");
}

static void test_picture_in_picture(void) {
  play_live("tv-0");
  player_pip_show("tv-2", 1);
  expect(pass(5 * SECOND).view.pip.open, "the small picture opens");
  pass(300 * SECOND);
  expect_steps((struct pretend_steps){0, 0, 0}, "two moving pictures cause no step");
}

static void test_a_recording_that_hangs(void) {
  play_recording();
  pretend_hang_picture(PRETEND_CURED_BY_START);
  pretend_sound_stops(1);
  pass(20 * SECOND);
  expect_steps((struct pretend_steps){1, 1, 0}, "the decoder of a recording starts again");
}

static void test_a_recording_that_nothing_helps(void) {
  play_recording();
  const int opens = pass(SECOND).truth.opens;
  pretend_hang_picture(PRETEND_NEVER_CURED);
  const struct sight sight = pass(300 * SECOND);
  expect_steps((struct pretend_steps){1, 1, 0}, "a recording gets two steps");
  expect(sight.truth.opens == opens, "the recording does not open again");
}

static void test_a_damaged_part_of_a_recording(void) {
  play_recording();
  const int opens = pass(SECOND).truth.opens;
  pretend_hang_picture(PRETEND_NEVER_CURED);
  pretend_video_data(5);
  pass(30 * SECOND);
  pretend_let_picture_go();
  const struct sight sight = pass(5 * SECOND);
  expect_steps((struct pretend_steps){0, 0, 0}, "a damaged part causes no step");
  expect(sight.truth.opens == opens, "a damaged part opens nothing again");
}

static void test_a_paused_recording(void) {
  play_recording();
  player_set_paused(1);
  pass(300 * SECOND);
  expect_steps((struct pretend_steps){0, 0, 0}, "a paused recording causes no step");
}

static void play_live(const char *channel) {
  player_play(PLAYER_LIVE, channel);
  expect(pass(15 * SECOND).truth.moving, "live TV plays");
}

static void play_recording(void) {
  player_play_recording("/recordings/old-0.ts", 0);
  expect(pass(15 * SECOND).truth.moving, "the recording plays");
}

static void expect_steps(struct pretend_steps wanted, const char *what) {
  const struct pretend_steps steps = pretend_steps_taken();
  const int live_starts = steps.tunes > 0;
  expect(steps.flushes == wanted.flushes && steps.starts == wanted.starts &&
    steps.tunes - live_starts == wanted.tunes, what);
}

static struct sight pass(int64_t milliseconds) {
  struct sight sight;
  for (int64_t left_ms = milliseconds; left_ms > 0; left_ms -= LOOK_MS) {
    pretend_sleep_ms(left_ms < LOOK_MS ? left_ms : LOOK_MS);
  }
  player_read(&sight.view);
  pretend_player_look(&sight.truth);
  return sight;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("  not true: %s\n", what);
  failures++;
}
