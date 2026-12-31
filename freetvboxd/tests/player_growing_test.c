#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include "player.h"
#include "pretend_player.h"

#define GROWING "/recordings/new-1.ts"
#define FINISHED "/recordings/old-1.ts"
#define CHILD_SECONDS 60
#define SECOND 1000
#define LOOK_MS 100
#define FAST 8
#define SKIP_SECONDS 60

struct sight {
  struct player_view view;
  struct pretend_truth truth;
};

static int failures;

static void run(void (*test)(void), const char *name);
static void test_plays_past_the_first_length(void);
static void test_plays_on_while_the_file_grows_by_a_minute_at_a_time(void);
static void test_waits_at_the_live_end_and_plays_on(void);
static void test_a_pause_that_is_longer_than_the_rest(void);
static void test_plays_to_the_real_end_when_the_recorder_stops(void);
static void test_skips_to_the_present_end(void);
static void test_fast_forward_stops_at_the_live_end(void);
static void test_a_file_that_stands_still_and_then_closes(void);
static void test_keys_while_it_waits(void);
static void test_opens_again_with_another_library(void);
static void test_opens_the_last_part_with_another_library(void);
static void test_resume_after_close_with_another_library(void);
static void test_pause_before_reopening_with_another_library(void);
static void test_stop_before_reopening_with_another_library(void);
static void test_left_after_the_real_end(void);
static void test_a_finished_recording_opens_once(void);
static void begin(struct pretend_growth growth, const char *path, unsigned start_ms);
static struct sight pass(int64_t milliseconds);
static struct sight look(void);
static struct sight pass_to_the_last_picture(void);
static int plays(const struct sight *sight);
static int ended_at(const struct sight *sight, int64_t end_ms);
static void expect(int condition, const char *what);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  run(test_plays_past_the_first_length, "past the first length");
  run(test_plays_on_while_the_file_grows_by_a_minute_at_a_time, "a minute at a time");
  run(test_waits_at_the_live_end_and_plays_on, "the live end");
  run(test_a_pause_that_is_longer_than_the_rest, "a long pause");
  run(test_plays_to_the_real_end_when_the_recorder_stops, "the real end");
  run(test_skips_to_the_present_end, "skips to the present end");
  run(test_fast_forward_stops_at_the_live_end, "fast-forward");
  run(test_a_file_that_stands_still_and_then_closes, "a file that stands still");
  run(test_keys_while_it_waits, "keys in the wait");
  run(test_opens_again_with_another_library, "another library");
  run(test_opens_the_last_part_with_another_library, "the last part, another library");
  run(test_resume_after_close_with_another_library, "resume after close, another library");
  run(test_pause_before_reopening_with_another_library, "pause before reopening, another library");
  run(test_stop_before_reopening_with_another_library, "stop before reopening, another library");
  run(test_left_after_the_real_end, "Left after the end");
  run(test_a_finished_recording_opens_once, "a finished recording");
  if (failures) return 1;
  printf("player growing: all passed\n");
  return 0;
}

static void run(void (*test)(void), const char *name) {
  const pid_t child = fork();
  if (!child) {
    alarm(CHILD_SECONDS);
    failures = 0;
    test();
    fflush(stdout);
    kill(getpid(), failures ? SIGUSR1 : SIGKILL);
  }
  int status = 0;
  waitpid(child, &status, 0);
  if (WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL) return;
  failures++;
  printf("FAIL in: %s\n", name);
}

static void test_plays_past_the_first_length(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0}, GROWING, 0);
  const struct sight early = pass(10 * SECOND);
  const struct sight late = pass(290 * SECOND);
  expect(plays(&late), "it still plays after five minutes");
  expect(late.truth.place_ms > 295 * SECOND, "the place went on with no wait");
  expect(late.truth.opens == 1, "the file is opened once");
  expect(late.view.total_ms > early.view.total_ms + 280 * SECOND, "the length grows");
  expect(llabs((int64_t)late.view.position_ms - late.truth.place_ms) < 2 * SECOND,
    "the box tells the place past the first length");
}

static void test_plays_on_while_the_file_grows_by_a_minute_at_a_time(void) {
  begin((struct pretend_growth){30 * SECOND, 60 * SECOND, 0, 0, 0}, GROWING, 0);
  const struct sight waits = pass(50 * SECOND);
  expect(!waits.truth.over && waits.view.state == UI_PLAYER_PLAYING, "it waits for the next part");
  expect(waits.truth.place_ms > 27 * SECOND, "at the end of the first part");
  expect(waits.view.recording_no_signal, "with words after ten seconds");
  const struct sight late = pass(100 * SECOND);
  expect(plays(&late) && late.truth.place_ms > 110 * SECOND, "and plays the next parts");
  expect(!late.view.recording_no_signal, "with no words");
  expect(late.truth.opens == 1, "with one opening");
}

static void test_waits_at_the_live_end_and_plays_on(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 0}, GROWING, 59 * SECOND);
  for (int second = 0; second < 120; second++) {
    const struct sight now = pass(SECOND);
    expect(!now.truth.over && now.view.state == UI_PLAYER_PLAYING, "it never ends");
  }
  const struct sight late = look();
  expect(plays(&late) && late.truth.place_ms > 160 * SECOND, "it plays on behind the recorder");
}

static void test_a_pause_that_is_longer_than_the_rest(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0}, GROWING, 0);
  pass(10 * SECOND);
  player_set_paused(1);
  const struct sight paused = pass(300 * SECOND);
  expect(paused.view.state == UI_PLAYER_PAUSED, "the pause holds");
  player_set_paused(0);
  const struct sight late = pass(100 * SECOND);
  expect(plays(&late) && late.truth.place_ms > 105 * SECOND, "it plays on from the pause");
  expect(late.truth.opens == 1, "with one opening");
}

static void test_plays_to_the_real_end_when_the_recorder_stops(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 60 * SECOND, 61 * SECOND, 0}, GROWING, 0);
  const struct sight near = pass(75 * SECOND);
  expect(plays(&near), "it plays after the recorder stopped");
  const struct sight end = pass(30 * SECOND);
  expect(ended_at(&end, 80 * SECOND), "to the last picture");
  expect(end.view.total_ms == 80 * SECOND, "with the real length");
  expect(end.truth.opens == 1, "and does not open again");
  expect(end.view.recorder_questions == 2, "the recorder is asked at the close and at the end");
}

static void test_skips_to_the_present_end(void) {
  begin((struct pretend_growth){300 * SECOND, SECOND, 0, 0, 0}, GROWING, 0);
  pass(5 * SECOND);
  for (int i = 0; i < 8; i++) {
    player_skip(SKIP_SECONDS);
    pass(SECOND);
  }
  const struct sight now = pass(5 * SECOND);
  expect(plays(&now) && now.truth.place_ms > 300 * SECOND, "a skip reaches the present end");
  const struct sight late = pass(120 * SECOND);
  expect(plays(&late) && late.truth.place_ms > 415 * SECOND, "and it plays on from there");
}

static void test_fast_forward_stops_at_the_live_end(void) {
  begin((struct pretend_growth){300 * SECOND, SECOND, 0, 0, 0}, GROWING, 0);
  pass(5 * SECOND);
  player_set_speed(FAST);
  pass(20 * SECOND);
  expect(look().truth.speed == FAST, "fast-forward runs");
  const struct sight late = pass(60 * SECOND);
  expect(plays(&late) && late.truth.speed == 1, "it plays at normal speed at the live end");
  expect(late.view.wanted_speed == 1, "and the screen shows it");
  expect(late.truth.opens == 1, "with one opening");
  player_set_speed(FAST);
  const struct sight again = pass(5 * SECOND);
  expect(plays(&again) && again.view.wanted_speed == 1, "a second press changes nothing there");
}

static void test_a_file_that_stands_still_and_then_closes(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 90 * SECOND, 0}, GROWING, 0);
  const struct sight waits = pass(80 * SECOND);
  expect(!waits.truth.over && waits.view.state == UI_PLAYER_PLAYING, "it waits with no signal");
  expect(waits.view.recording_no_signal, "and the box tells that no signal comes");
  expect(waits.view.recorder_questions == 1, "the recorder is asked once in the wait");
  const struct sight end = pass(30 * SECOND);
  expect(ended_at(&end, 30 * SECOND), "the last part plays in the end");
  expect(!end.view.recording_no_signal, "and the words go");
}

static void test_keys_while_it_waits(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 0, 0}, GROWING, 0);
  pass(60 * SECOND);
  player_set_paused(1);
  const struct sight paused = pass(5 * SECOND);
  expect(paused.view.state == UI_PLAYER_PAUSED, "Pause holds");
  expect(!paused.view.recording_no_signal, "with its own words");
  player_set_paused(0);
  expect(pass(5 * SECOND).view.state == UI_PLAYER_PLAYING, "Play goes back to the wait");
  player_skip(SKIP_SECONDS);
  const struct sight right = pass(SECOND);
  expect(right.truth.place_ms > 27 * SECOND, "Right does not go back");
  player_skip(-10);
  const struct sight left = pass(3 * SECOND);
  expect(plays(&left) && left.truth.place_ms < 25 * SECOND, "Left plays from there");
  pass(20 * SECOND);
  player_set_speed(-FAST);
  expect(pass(SECOND + LOOK_MS).truth.speed == -FAST, "Rewind works");
  player_stop();
  const struct sight stopped = pass(2 * SECOND);
  expect(stopped.view.state == UI_PLAYER_IDLE && !stopped.truth.sources, "Stop works");
}

static void test_opens_again_with_another_library(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1}, GROWING, 0);
  pass(55 * SECOND);
  expect(look().truth.opens == 1, "it plays the first part");
  const struct sight resumed = pass(10 * SECOND);
  expect(plays(&resumed) && resumed.truth.opens == 2 && resumed.truth.place_ms > 60 * SECOND,
    "a zero position reported at the old end does not restart playback at the beginning");
  const struct sight late = pass(110 * SECOND);
  expect(late.truth.place_ms > 160 * SECOND, "it goes on past the first length");
  expect(late.truth.opens >= 2 && late.truth.opens <= 4, "with few openings");
}

static void test_opens_the_last_part_with_another_library(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 11 * SECOND, 1}, GROWING, 0);
  const struct sight end = pass(60 * SECOND);
  expect(ended_at(&end, 30 * SECOND), "the last seconds play too");
  expect(end.truth.opens == 2, "with one more opening");
}

static void test_resume_after_close_with_another_library(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 11 * SECOND, 1}, GROWING, 0);
  const struct sight before = pass(4 * SECOND);
  player_set_paused(1);
  const struct sight paused = pass(30 * SECOND);
  expect(paused.view.state == UI_PLAYER_PAUSED && paused.truth.opens == 1,
    "the recorder finishing does not resume or reopen a paused recording");
  expect(llabs(paused.truth.place_ms - before.truth.place_ms) < SECOND, "the pause holds its place");
  player_set_paused(0);
  const struct sight tail = pass(20 * SECOND);
  expect(plays(&tail) && tail.truth.opens == 2 && tail.truth.place_ms > 20 * SECOND,
    "resuming plays into the final part rather than starting over");
  expect(tail.view.request == before.view.request && tail.view.ended_request != before.view.request,
    "the first end does not finish the playback request");
  const struct sight end = pass(15 * SECOND);
  expect(ended_at(&end, 30 * SECOND) && end.truth.opens == 2,
    "the recording ends once at its final length");
}

static void test_pause_before_reopening_with_another_library(void) {
  begin((struct pretend_growth){8 * SECOND, SECOND, 24 * SECOND, 25 * SECOND, 1}, GROWING, 0);
  const struct sight waiting = pass(10 * SECOND);
  expect(waiting.truth.over && waiting.truth.opens == 1 && waiting.view.state == UI_PLAYER_PLAYING,
    "Pause is pressed at the old end while the player waits for more data");
  player_set_paused(1);
  const struct sight growing = pass(8 * SECOND);
  expect(growing.view.state == UI_PLAYER_PAUSED && growing.truth.opens == 1,
    "enough new data to reopen does not override Pause");
  const struct sight closed = pass(16 * SECOND);
  expect(closed.view.state == UI_PLAYER_PAUSED && closed.truth.opens == 1 &&
    closed.view.ended_request != waiting.view.request,
    "closing the recording does not finish or reopen the paused request");
  player_set_paused(0);
  const struct sight resumed = pass(4 * SECOND);
  expect(plays(&resumed) && resumed.view.request == waiting.view.request && resumed.truth.opens == 2 &&
    resumed.truth.place_ms > 8 * SECOND && resumed.truth.place_ms < 16 * SECOND,
    "Play opens the remaining part at the old end");
  const struct sight end = pass(30 * SECOND);
  expect(ended_at(&end, 32 * SECOND) && end.truth.opens == 2,
    "the remainder plays through the final picture without reopening again");
}

static void test_stop_before_reopening_with_another_library(void) {
  begin((struct pretend_growth){8 * SECOND, SECOND, 0, 0, 1}, GROWING, 0);
  const struct sight waiting = pass(10 * SECOND);
  expect(waiting.truth.over && waiting.truth.opens == 1 && waiting.view.state == UI_PLAYER_PLAYING,
    "the first part ended before enough new data arrived to reopen");
  player_stop();
  const struct sight stopped = pass(30 * SECOND);
  expect(stopped.view.state == UI_PLAYER_IDLE && !stopped.truth.sources && stopped.truth.opens == 1,
    "new recording data cannot reopen playback after Stop");
}

static void test_left_after_the_real_end(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0}, FINISHED,
    PRETEND_LENGTH_MS - 10 * SECOND);
  expect(pass_to_the_last_picture().truth.over, "a finished recording ends");
  player_skip(-10);
  const struct sight left = pass(3 * SECOND);
  expect(plays(&left) && left.truth.place_ms < PRETEND_LENGTH_MS - 5 * SECOND, "Left plays again");
}

static void test_a_finished_recording_opens_once(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0}, FINISHED,
    PRETEND_LENGTH_MS - 10 * SECOND);
  const struct sight end = pass(60 * SECOND);
  expect(ended_at(&end, PRETEND_LENGTH_MS), "it ends at its last picture");
  expect(end.truth.opens == 1, "with one opening");
}

static void begin(struct pretend_growth growth, const char *path, unsigned start_ms) {
  pretend_time_begin();
  pretend_grow(growth);
  pretend_player_begin(0);
  if (player_start()) abort();
  player_play_recording(path, start_ms);
  pass(SECOND);
}

static struct sight pass(int64_t milliseconds) {
  for (int64_t left_ms = milliseconds; left_ms > 0; left_ms -= LOOK_MS) {
    pretend_sleep_ms(left_ms < LOOK_MS ? left_ms : LOOK_MS);
    look();
  }
  return look();
}

static struct sight look(void) {
  struct sight sight;
  player_read(&sight.view);
  pretend_player_look(&sight.truth);
  expect(!sight.truth.fault, sight.truth.fault);
  return sight;
}

static struct sight pass_to_the_last_picture(void) {
  struct sight now = look();
  for (int looks = 0; !now.truth.over && looks < 30 * SECOND / LOOK_MS; looks++) now = pass(LOOK_MS);
  return now;
}

static int ended_at(const struct sight *sight, int64_t end_ms) {
  const int ended = sight->view.state == UI_PLAYER_IDLE && !sight->truth.sources &&
    sight->view.ended_request == sight->view.request;
  return ended && llabs((int64_t)sight->view.position_ms - end_ms) < SECOND;
}

static int plays(const struct sight *sight) {
  return sight->view.state == UI_PLAYER_PLAYING && sight->truth.moving && !sight->truth.over;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  if (!failures) printf("FAIL %s at %lld\n", what, (long long)pretend_now_ms());
  failures++;
}
