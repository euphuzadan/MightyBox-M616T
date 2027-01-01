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
#define ORDER_SEEDS 40
#define ORDER_STEPS 25
#define LOG_PATH PLAYER_STUCK_SWITCH "-log"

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
static void test_another_library_plays_on_with_one_opening(void);
static void test_another_library_plays_the_last_part(void);
static void test_another_library_waits_at_the_live_end(void);
static void test_another_library_pauses_past_the_first_length(void);
static void test_another_library_skips_back_and_plays_over_it_again(void);
static void test_another_library_skips_past_the_first_length(void);
static void test_another_library_at_speed(void);
static void test_another_library_stops_and_plays_again(void);
static void test_another_library_in_mixed_orders(void);
static void run_mixed_orders(unsigned seed);
static void test_openings_near_the_live_end(void);
static void opens_near_the_live_end(int other_library, int unknown, int radio);
static void expect_it_plays_soon(const char *what);
static void test_an_opening_that_ends_by_itself(void);
static void test_openings_that_always_end(void);
static void test_a_library_that_tells_opening_after_each_seek(void);
static void seeks_with_no_more_openings(int other_library, int64_t tells_opening_ms);
static void press_something(unsigned choice);
static void test_a_radio_recording_after_a_channel(void);
static void test_a_library_that_holds_its_time_below_the_length(void);
static void tells_the_place_past_the_first_length(struct pretend_growth growth);
static void test_a_radio_recording_sounds_at_once_after_an_opening(void);
static void test_a_late_video_decoder_keeps_the_held_picture(void);
static void test_opens_again_when_the_feed_does_not_fit(void);
static void test_opens_the_last_part_when_the_feed_does_not_fit(void);
static void test_left_after_the_real_end(void);
static void test_a_finished_recording_opens_once(void);
static void test_the_old_end_is_told_as_the_cause(void);
static void test_a_key_or_an_ad_skip_is_told_as_the_cause(void);
static void test_fast_forward_is_told_as_the_cause(void);
static void test_an_early_end_is_told_as_the_cause(void);
static void test_the_log_tells_when_and_with_which_library(void);
static void listen(void);
static int heard(const char *words);
static void begin(struct pretend_growth growth, const char *path, unsigned start_ms);
static struct sight pass(int64_t milliseconds);
static struct sight look(void);
static struct sight pass_to_the_last_picture(void);
static int plays(const struct sight *sight);
static int ended_at(const struct sight *sight, int64_t end_ms);
static void expect(int condition, const char *what);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  pretend_unknown_library(0);
  run(test_plays_past_the_first_length, "past the first length");
  run(test_plays_on_while_the_file_grows_by_a_minute_at_a_time, "a minute at a time");
  run(test_waits_at_the_live_end_and_plays_on, "the live end");
  run(test_a_pause_that_is_longer_than_the_rest, "a long pause");
  run(test_plays_to_the_real_end_when_the_recorder_stops, "the real end");
  run(test_skips_to_the_present_end, "skips to the present end");
  run(test_fast_forward_stops_at_the_live_end, "fast-forward");
  run(test_a_file_that_stands_still_and_then_closes, "a file that stands still");
  run(test_keys_while_it_waits, "keys in the wait");
  run(test_another_library_plays_on_with_one_opening, "another library");
  run(test_another_library_plays_the_last_part, "the last part, another library");
  run(test_another_library_waits_at_the_live_end, "the live end, another library");
  run(test_another_library_pauses_past_the_first_length, "a pause, another library");
  run(test_another_library_skips_back_and_plays_over_it_again, "back, another library");
  run(test_another_library_skips_past_the_first_length, "skips, another library");
  run(test_another_library_at_speed, "speed, another library");
  run(test_another_library_stops_and_plays_again, "stop and play, another library");
  run(test_another_library_in_mixed_orders, "mixed orders, another library");
  run(test_a_radio_recording_after_a_channel, "radio, another library");
  run(test_a_library_that_holds_its_time_below_the_length, "a time that holds");
  run(test_a_radio_recording_sounds_at_once_after_an_opening, "the sound of radio");
  run(test_a_late_video_decoder_keeps_the_held_picture, "a late video decoder");
  run(test_openings_near_the_live_end, "openings near the live end");
  run(test_an_opening_that_ends_by_itself, "an opening that ends");
  run(test_openings_that_always_end, "openings that always end");
  run(test_a_library_that_tells_opening_after_each_seek, "opening after a seek");
  run(test_opens_again_when_the_feed_does_not_fit, "a feed that does not fit");
  run(test_opens_the_last_part_when_the_feed_does_not_fit, "the last part, no feed");
  run(test_left_after_the_real_end, "Left after the end");
  run(test_a_finished_recording_opens_once, "a finished recording");
  run(test_the_old_end_is_told_as_the_cause, "the old end in the log");
  run(test_a_key_or_an_ad_skip_is_told_as_the_cause, "skips in the log");
  run(test_fast_forward_is_told_as_the_cause, "fast-forward in the log");
  run(test_an_early_end_is_told_as_the_cause, "an early end in the log");
  run(test_the_log_tells_when_and_with_which_library, "the log of an opening");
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
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 0);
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
  begin((struct pretend_growth){30 * SECOND, 60 * SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 0);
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
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 59 * SECOND);
  for (int second = 0; second < 120; second++) {
    const struct sight now = pass(SECOND);
    expect(!now.truth.over && now.view.state == UI_PLAYER_PLAYING, "it never ends");
  }
  const struct sight late = look();
  expect(plays(&late) && late.truth.place_ms > 160 * SECOND, "it plays on behind the recorder");
}

static void test_a_pause_that_is_longer_than_the_rest(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 0);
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
  begin((struct pretend_growth){20 * SECOND, SECOND, 60 * SECOND, 61 * SECOND,
    0, 0, 0, 0}, GROWING, 0);
  const struct sight near = pass(75 * SECOND);
  expect(plays(&near), "it plays after the recorder stopped");
  const struct sight end = pass(30 * SECOND);
  expect(ended_at(&end, 80 * SECOND), "to the last picture");
  expect(end.view.total_ms == 80 * SECOND, "with the real length");
  expect(end.truth.opens == 1, "and does not open again");
  expect(end.view.recorder_questions == 2, "the recorder is asked at the close and at the end");
}

static void test_skips_to_the_present_end(void) {
  begin((struct pretend_growth){300 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 0);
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
  begin((struct pretend_growth){300 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 0);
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
  begin((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 90 * SECOND,
    0, 0, 0, 0}, GROWING, 0);
  const struct sight waits = pass(80 * SECOND);
  expect(!waits.truth.over && waits.view.state == UI_PLAYER_PLAYING, "it waits with no signal");
  expect(waits.view.recording_no_signal, "and the box tells that no signal comes");
  expect(waits.view.recorder_questions == 1, "the recorder is asked once in the wait");
  const struct sight end = pass(30 * SECOND);
  expect(ended_at(&end, 30 * SECOND), "the last part plays in the end");
  expect(!end.view.recording_no_signal, "and the words go");
}

static void test_keys_while_it_waits(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 0, 0, 0, 0, 0}, GROWING, 0);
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

static void test_another_library_plays_on_with_one_opening(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  const struct sight early = pass(10 * SECOND);
  for (int second = 0; second < 290; second++) {
    const struct sight now = pass(SECOND);
    expect(plays(&now), "it never stops");
    expect(llabs((int64_t)now.view.position_ms - now.truth.place_ms) < 2 * SECOND,
      "the box tells the place past the first length");
  }
  const struct sight late = look();
  expect(late.truth.place_ms > 295 * SECOND, "the place went on with no wait");
  expect(late.truth.opens == 1, "with one opening");
  expect(late.view.total_ms > early.view.total_ms + 280 * SECOND, "the length grows");
}

static void test_another_library_plays_the_last_part(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 11 * SECOND,
    1, 0, 0, 0}, GROWING, 0);
  const struct sight end = pass(60 * SECOND);
  expect(ended_at(&end, 30 * SECOND), "the last seconds play too");
  expect(end.truth.opens == 1, "with one opening");
}

static void test_another_library_waits_at_the_live_end(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 57 * SECOND);
  for (int second = 0; second < 120; second++) {
    const struct sight now = pass(SECOND);
    expect(!now.truth.over && now.view.state == UI_PLAYER_PLAYING, "it never ends");
  }
  const struct sight late = look();
  expect(plays(&late) && late.truth.place_ms > 160 * SECOND, "it plays on behind the recorder");
  expect(late.truth.opens == 1, "with one opening");
}

static void test_another_library_pauses_past_the_first_length(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  pass(40 * SECOND);
  for (int round = 0; round < 3; round++) {
    player_set_paused(1);
    const struct sight paused = pass(20 * SECOND);
    expect(paused.view.state == UI_PLAYER_PAUSED, "the pause holds");
    player_set_paused(0);
    const struct sight again = pass(5 * SECOND);
    expect(plays(&again) && again.truth.place_ms > paused.truth.place_ms + 3 * SECOND,
      "it plays on from the pause");
  }
  expect(look().truth.opens == 1, "with one opening");
}

static void test_another_library_skips_back_and_plays_over_it_again(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 30 * SECOND);
  pass(40 * SECOND);
  expect(look().truth.place_ms > 65 * SECOND, "it is past the first length");
  player_skip(-30);
  const struct sight back = pass(3 * SECOND);
  expect(plays(&back) && back.truth.place_ms < 50 * SECOND, "a skip back before it");
  expect(back.truth.opens == 1, "needs no opening");
  const struct sight over = pass(30 * SECOND);
  expect(plays(&over) && over.truth.place_ms > 65 * SECOND, "it plays over the place again");
  expect(over.truth.opens == 1, "with no opening");
  pass(20 * SECOND);
  player_skip(-10);
  const struct sight late = pass(4 * SECOND);
  expect(plays(&late) && late.truth.place_ms > 75 * SECOND, "a skip back behind it");
  expect(late.truth.opens == 2, "opens the file once");
}

static void test_another_library_skips_past_the_first_length(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  pass(200 * SECOND);
  player_skip(-100);
  pass(5 * SECOND);
  for (int i = 0; i < 8; i++) {
    player_skip(SKIP_SECONDS);
    pass(4 * SECOND);
  }
  const struct sight now = look();
  expect(plays(&now) && now.truth.place_ms > 250 * SECOND, "a skip reaches the present end");
  const int opens = now.truth.opens;
  player_skip(SKIP_SECONDS);
  pass(5 * SECOND);
  const struct sight late = pass(100 * SECOND);
  expect(plays(&late) && late.truth.place_ms > 355 * SECOND, "and it plays on from there");
  expect(late.truth.opens <= opens + 1, "with no more openings");
}

static void test_another_library_at_speed(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  pass(200 * SECOND);
  player_set_speed(-FAST);
  const struct sight rewind = pass(5 * SECOND);
  expect(rewind.truth.speed == -FAST, "Rewind runs past the first length");
  expect(rewind.truth.place_ms > 130 * SECOND && rewind.truth.place_ms < 195 * SECOND,
    "from the place that was shown");
  pass(10 * SECOND);
  player_set_speed(1);
  pass(100 * SECOND);
  player_skip(-200);
  pass(5 * SECOND);
  player_set_speed(FAST);
  for (int second = 0; second < 60; second++) expect(!pass(SECOND).truth.over, "it does not end");
  const struct sight late = look();
  expect(plays(&late) && late.truth.speed == 1, "fast-forward stops at the live end");
}

static void test_another_library_stops_and_plays_again(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  for (int round = 0; round < 3; round++) {
    const struct sight now = pass(60 * SECOND);
    expect(plays(&now), "it plays");
    player_stop();
    expect(pass(2 * SECOND).view.state == UI_PLAYER_IDLE, "Stop works past the first length");
    player_play_recording(GROWING, now.view.position_ms);
    const struct sight again = pass(3 * SECOND);
    expect(plays(&again), "and it plays again");
    expect(llabs(again.truth.place_ms - now.truth.place_ms) < 5 * SECOND, "from the same place");
  }
}

static void test_another_library_in_mixed_orders(void) {
  for (unsigned seed = 1; seed <= ORDER_SEEDS; seed++) {
    fflush(stdout);
    const pid_t child = fork();
    if (!child) {
      failures = 0;
      run_mixed_orders(seed);
      fflush(stdout);
      kill(getpid(), failures ? SIGUSR1 : SIGKILL);
    }
    int status = 0;
    waitpid(child, &status, 0);
    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL) continue;
    printf("FAIL seed %u\n", seed);
    failures++;
  }
}

static void test_a_radio_recording_after_a_channel(void) {
  tells_the_place_past_the_first_length((struct pretend_growth){20 * SECOND, SECOND, 60 * SECOND,
    61 * SECOND, 1, 0, 1, 0});
}

static void test_a_library_that_holds_its_time_below_the_length(void) {
  tells_the_place_past_the_first_length((struct pretend_growth){20 * SECOND, SECOND, 60 * SECOND,
    61 * SECOND, 1, 0, 1, 700});
}

static void tells_the_place_past_the_first_length(struct pretend_growth growth) {
  begin(growth, GROWING, 0);
  for (int second = 0; second < 40; second++) {
    const struct sight now = pass(SECOND);
    expect(llabs((int64_t)now.view.position_ms - now.truth.place_ms) < 2 * SECOND,
      "the box tells the place past the first length");
  }
  player_set_paused(1);
  const unsigned held_ms = pass(2 * SECOND).view.position_ms;
  expect(pass(10 * SECOND).view.position_ms == held_ms, "the place stands in a pause");
  player_set_paused(0);
  pass(5 * SECOND);
  player_skip(-10);
  const struct sight back = pass(3 * SECOND);
  expect(llabs((int64_t)back.view.position_ms - back.truth.place_ms) < 2 * SECOND,
    "and is right after a skip back");
  const int opens = back.truth.opens;
  const struct sight end = pass(60 * SECOND);
  expect(ended_at(&end, 80 * SECOND), "the last place is the real end");
  expect(end.truth.opens == opens, "with no more openings at the end");
}

static void test_a_radio_recording_sounds_at_once_after_an_opening(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 1, 0, 1, 0}, GROWING, 0);
  pass(60 * SECOND);
  player_skip(-10);
  const struct sight now = pass(3 * SECOND / 2);
  expect(now.truth.opens == 2, "a skip past the first length opens the file again");
  expect(now.truth.sounds && !now.truth.silenced, "and does not wait for a picture");
}

static void test_a_late_video_decoder_keeps_the_held_picture(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  pass(60 * SECOND);
  pretend_start_video_late(2 * SECOND);
  player_skip(-10);
  struct sight now = pass(LOOK_MS);
  int looks = 0;
  for (; !now.truth.moving && looks < 40; looks++) {
    expect(now.truth.held, "the last picture is held until the new one comes");
    now = pass(LOOK_MS);
  }
  expect(looks > 15, "the video decoder started late");
  expect(now.truth.opens == 2 && now.truth.moving, "and the new picture comes");
  expect(!pass(SECOND).truth.held, "then nothing is held any more");
}

static void test_openings_near_the_live_end(void) {
  opens_near_the_live_end(0, 0, 0);
  if (failures) printf("FAIL with the known library\n");
  opens_near_the_live_end(1, 1, 0);
  if (failures) printf("FAIL with an unknown library, or before\n");
  opens_near_the_live_end(1, 0, 0);
  if (failures) printf("FAIL with odd values, or before\n");
  opens_near_the_live_end(1, 1, 1);
}

static void opens_near_the_live_end(int other_library, int unknown, int radio) {
  static int started;
  if (!started) pretend_time_begin();
  pretend_grow((struct pretend_growth){6 * SECOND, SECOND, 0, 0, other_library, 0, radio, 0});
  pretend_unknown_library(unknown);
  pretend_player_begin(0);
  pretend_read_ahead();
  pretend_start_video_late(3 * SECOND / 2);
  if (!started && player_start()) abort();
  started = 1;
  player_play_recording(GROWING, 0);
  expect_it_plays_soon("a young recording");
  player_stop();
  pass(2 * SECOND);
  const int64_t written_ms = look().view.position_ms + 8 * SECOND;
  player_play_recording(GROWING, (unsigned)written_ms - 5 * SECOND);
  expect_it_plays_soon("Continue near the live end");
  for (int round = 0; round < 3; round++) {
    pass(12 * SECOND);
    player_skip(-10);
    pass(2 * SECOND);
    player_skip(SKIP_SECONDS);
    expect_it_plays_soon("a skip to the live end");
  }
  player_stop();
  pass(2 * SECOND);
  pretend_unknown_library(0);
}

static void expect_it_plays_soon(const char *what) {
  for (int looks = 0; looks < 35; looks++) expect(!pass(LOOK_MS).truth.over, what);
  expect(look().truth.moving, what);
}

static void test_an_opening_that_ends_by_itself(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 0);
  player_stop();
  pass(2 * SECOND);
  pretend_end_openings(1);
  player_play_recording(GROWING, 40 * SECOND);
  const struct sight late = pass(8 * SECOND);
  expect(plays(&late) && late.truth.place_ms > 40 * SECOND, "it opens again by itself");
  expect(late.truth.opens == 3, "once");
}

static void test_openings_that_always_end(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 0);
  player_stop();
  pass(2 * SECOND);
  pretend_end_openings(100);
  player_play_recording(GROWING, 40 * SECOND);
  const struct sight late = pass(9 * SECOND);
  expect(late.truth.opens <= 5, "it does not try for ever");
}

static void test_a_library_that_tells_opening_after_each_seek(void) {
  seeks_with_no_more_openings(0, 1400);
  seeks_with_no_more_openings(1, 1400);
  seeks_with_no_more_openings(0, 2500);
  seeks_with_no_more_openings(1, 2500);
}

static void seeks_with_no_more_openings(int other_library, int64_t tells_opening_ms) {
  static int started;
  if (!started) pretend_time_begin();
  pretend_grow((struct pretend_growth){200 * SECOND, SECOND, 0, 0, other_library, 0, 0, 0});
  pretend_player_begin(0);
  pretend_say_opening_at_each_seek(tells_opening_ms);
  if (!started && player_start()) abort();
  started = 1;
  const int before = look().truth.opens;
  player_play_recording(GROWING, 40 * SECOND);
  pass(12 * SECOND);
  expect(look().truth.opens == before + 1, "Continue opens the file once");
  for (int round = 0; round < 3; round++) {
    player_skip(-10);
    pass(8 * SECOND);
  }
  expect(look().truth.opens == before + 1, "a skip back opens nothing");
  if (other_library) {
    pass(30 * SECOND);
    for (int press = 0; press < 5 && look().truth.opens == before + 1; press++) {
      player_skip(SKIP_SECONDS);
      pass(4 * SECOND);
    }
    const struct sight now = pass(12 * SECOND);
    expect(now.truth.opens == before + 2, "a skip past the first length opens it once");
    expect(plays(&now), "and it plays");
  }
  player_stop();
  pass(2 * SECOND);
}

static void run_mixed_orders(unsigned seed) {
  srand(seed);
  begin((struct pretend_growth){30 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  for (int step = 0; step < ORDER_STEPS; step++) {
    press_something((unsigned)rand() % 8);
    pass((rand() % 25 + 1) * SECOND);
    expect(!look().truth.over, "the recording does not end");
  }
  player_set_paused(0);
  player_set_speed(1);
  pass(20 * SECOND);
  const struct sight now = look();
  expect(now.view.state == UI_PLAYER_PLAYING, "it plays at the end of the orders");
  expect(llabs((int64_t)now.view.position_ms - now.truth.place_ms) < 3 * SECOND,
    "and the box tells the right place");
}

static void press_something(unsigned choice) {
  if (choice == 0) player_set_paused(1);
  if (choice == 1) player_set_paused(0);
  if (choice == 2) player_skip(-10);
  if (choice == 3) player_skip(SKIP_SECONDS);
  if (choice == 4) player_skip(-SKIP_SECONDS);
  if (choice == 5) player_set_speed(FAST);
  if (choice == 6) player_set_speed(-FAST);
  if (choice == 7) player_set_speed(1);
}

static void test_opens_again_when_the_feed_does_not_fit(void) {
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 1, 0, 0}, GROWING, 0);
  pass(55 * SECOND);
  expect(look().truth.opens == 1, "it plays the first part");
  const struct sight late = pass(120 * SECOND);
  expect(late.truth.place_ms > 160 * SECOND, "it goes on past the first length");
  expect(late.truth.opens >= 2 && late.truth.opens <= 4, "with few openings");
}

static void test_opens_the_last_part_when_the_feed_does_not_fit(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 11 * SECOND,
    1, 1, 0, 0}, GROWING, 0);
  const struct sight end = pass(60 * SECOND);
  expect(ended_at(&end, 30 * SECOND), "the last seconds play too");
  expect(end.truth.opens == 2, "with one more opening");
}

static void test_left_after_the_real_end(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, FINISHED,
    PRETEND_LENGTH_MS - 10 * SECOND);
  expect(pass_to_the_last_picture().truth.over, "a finished recording ends");
  player_skip(-10);
  const struct sight left = pass(3 * SECOND);
  expect(plays(&left) && left.truth.place_ms < PRETEND_LENGTH_MS - 5 * SECOND, "Left plays again");
}

static void test_a_finished_recording_opens_once(void) {
  begin((struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, FINISHED,
    PRETEND_LENGTH_MS - 10 * SECOND);
  const struct sight end = pass(60 * SECOND);
  expect(ended_at(&end, PRETEND_LENGTH_MS), "it ends at its last picture");
  expect(end.truth.opens == 1, "with one opening");
}

static void test_the_old_end_is_told_as_the_cause(void) {
  listen();
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 1, 0, 0}, GROWING, 0);
  pass(70 * SECOND);
  expect(heard("CAUSE=old_end\n"), "the old end");
  expect(!heard("CAUSE=key") && !heard("CAUSE=ad_skip"), "is no skip");
}

static void test_a_key_or_an_ad_skip_is_told_as_the_cause(void) {
  listen();
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  pass(100 * SECOND);
  player_skip(-10);
  pass(5 * SECOND);
  expect(heard("CAUSE=key\n") && !heard("CAUSE=ad_skip"), "a key past the first length");
  pass(100 * SECOND);
  player_skip_ads(-10);
  pass(5 * SECOND);
  expect(heard("CAUSE=ad_skip\n"), "an ad skip past the first length");
}

static void test_fast_forward_is_told_as_the_cause(void) {
  listen();
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  player_set_paused(1);
  pass(300 * SECOND);
  player_set_paused(0);
  player_set_speed(FAST);
  pass(30 * SECOND);
  expect(heard("CAUSE=fast_forward\n"), "fast-forward past the first length");
}

static void test_an_early_end_is_told_as_the_cause(void) {
  listen();
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 0, 0, 0, 0}, GROWING, 0);
  player_stop();
  pass(2 * SECOND);
  pretend_end_openings(1);
  player_play_recording(GROWING, 40 * SECOND);
  pass(8 * SECOND);
  expect(heard("CAUSE=early_end\n"), "an opening that ends by itself");
}

static void test_the_log_tells_when_and_with_which_library(void) {
  listen();
  begin((struct pretend_growth){60 * SECOND, SECOND, 0, 0, 1, 0, 0, 0}, GROWING, 0);
  pass(5 * SECOND);
  expect(heard("GROWING LENGTH_MS=") && heard(" WRITTEN=1 FED=1 AT_MS="), "the time of the opening");
  expect(heard(" LIBRARY=none\n"), "and the library, which has no code here");
}

static void listen(void) {
  if (!freopen(LOG_PATH, "w+", stdout)) abort();
  setvbuf(stdout, NULL, _IOLBF, 0);
}

static int heard(const char *words) {
  static char text[1 << 20];
  FILE *log = fopen(LOG_PATH, "r");
  const size_t got = log ? fread(text, 1, sizeof text - 1, log) : 0;
  text[got] = 0;
  if (log) fclose(log);
  return strstr(text, words) != NULL;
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
  if (!failures) fprintf(stderr, "FAIL %s at %lld\n", what, (long long)pretend_now_ms());
  failures++;
}
