#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include "player.h"
#include "pretend_player.h"

#define GROWING "/recordings/new-0.ts"
#define FINISHED "/recordings/old-0.ts"
#define DAMAGED "/recordings/old-1.ts"
#define CHILD_SECONDS 60
#define SECOND 1000
#define LOOK_MS 100
#define FAST 8
#define ROUNDS 2
#define WALKS 200
#define WALK_KEYS 12
#define END_LIMIT_MS (400 * SECOND)
#define SEED 20261228ULL
#define MIDDLE (PRETEND_LENGTH_MS / 2)
#define ONE_LOOK_MS 900
#define SEEK_LOOK_MS 1400
#define TWO_LOOKS_MS 2200
#define NEAR_END (PRETEND_LENGTH_MS - 20 * SECOND)

struct sight {
  struct player_view view;
  struct pretend_truth truth;
};

static int failures;
static int ends;
static enum ui_player_state last_state;
static unsigned playing;
static uint64_t walk_seed;

static void run(void (*test)(void), const char *name);
static void test_plays_to_the_end(void);
static void test_each_speed(void);
static void test_a_pause_near_the_end(void);
static void test_skips_near_the_end(void);
static void test_left_in_the_last_moment(void);
static void test_right_in_the_last_moment(void);
static void test_one_look_at_mode_zero(void);
static void test_mode_zero_during_skips(void);
static void test_mode_zero_at_each_speed(void);
static void test_the_end_comes_one_tick_later_at_most(void);
static void test_live_television_after_the_end(void);
static void test_a_recorder_that_goes_on(void);
static void test_a_recorder_that_goes_on_with_another_library(void);
static void never_ends_while_it_records(int other_library);
static void test_a_recorder_that_stops(void);
static void test_a_look_that_takes_time_at_the_end(void);
static void test_a_short_recording(void);
static void test_a_slow_opening(void);
static void test_an_end_that_nobody_saw(void);
static void test_a_file_that_never_opens(void);
static void test_a_file_that_never_opens_while_it_records(void);
static void test_stop_in_the_last_moment(void);
static void test_mixed_keys(void);
static void press_any_key(uint64_t *state);
static void begin(unsigned traits, struct pretend_growth growth);
static void play(const char *path, unsigned start_ms);
static struct sight pass(int64_t milliseconds);
static struct sight pass_to_the_last_picture(void);
static struct sight pass_to_the_end(void);
static struct sight look(void);
static void expect_it_goes_on(const char *what);
static int ended(const struct sight *sight);
static int plays(const struct sight *sight);
static uint64_t next_random(uint64_t *state);
static void expect(int condition, const char *what);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  run(test_plays_to_the_end, "plays to the end");
  run(test_each_speed, "each speed");
  run(test_a_pause_near_the_end, "a pause near the end");
  run(test_skips_near_the_end, "skips near the end");
  run(test_left_in_the_last_moment, "Left in the last moment");
  run(test_right_in_the_last_moment, "Right in the last moment");
  run(test_one_look_at_mode_zero, "one look at mode 0");
  run(test_mode_zero_during_skips, "mode 0 during skips");
  run(test_mode_zero_at_each_speed, "mode 0 at each speed");
  run(test_the_end_comes_one_tick_later_at_most, "one tick later at most");
  run(test_live_television_after_the_end, "live TV after the end");
  run(test_a_recorder_that_goes_on, "a recorder that goes on");
  run(test_a_recorder_that_goes_on_with_another_library, "the same, another library");
  run(test_a_recorder_that_stops, "a recorder that stops");
  run(test_a_look_that_takes_time_at_the_end, "a slow look at the end, another library");
  run(test_a_short_recording, "a short recording");
  run(test_a_slow_opening, "a slow opening");
  run(test_an_end_that_nobody_saw, "an end that nobody saw");
  run(test_a_file_that_never_opens, "a file that never opens");
  run(test_a_file_that_never_opens_while_it_records, "a file that never opens, still recording");
  run(test_stop_in_the_last_moment, "Stop in the last moment");
  for (int i = 0; i < WALKS; i++) {
    walk_seed = SEED + (uint64_t)i;
    run(test_mixed_keys, "mixed keys");
  }
  if (failures) return 1;
  printf("player end: all passed\n");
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
  printf("FAIL in: %s, seed %llu\n", name, (unsigned long long)walk_seed);
}

static void test_plays_to_the_end(void) {
  begin(0, (struct pretend_growth){0});
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, NEAR_END);
    const struct sight before = pass(15 * SECOND);
    expect(plays(&before) && before.view.ended_request != playing, "it plays until the last picture");
    const struct sight end = pass(8 * SECOND);
    expect(ended(&end), "it ends by itself");
    expect(!end.view.message[0], "with no message");
    expect(end.view.position_request == playing, "the last place belongs to this recording");
    expect(end.view.position_ms > PRETEND_LENGTH_MS - 2 * SECOND, "and is at its end");
    const struct sight later = pass(60 * SECOND);
    expect(ended(&later), "it stays ended");
  }
}

static void test_each_speed(void) {
  begin(0, (struct pretend_growth){0});
  static const int tempos[] = {80, 125, 150};
  for (int i = 0; i < ROUNDS * 3; i++) {
    play(FINISHED, PRETEND_LENGTH_MS - 60 * SECOND);
    player_set_tempo(tempos[i % 3]);
    const struct sight end = pass_to_the_end();
    expect(ended(&end), "a slower or faster speed ends");
  }
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, PRETEND_LENGTH_MS - 120 * SECOND);
    player_set_speed(FAST);
    const struct sight end = pass_to_the_end();
    expect(ended(&end), "fast-forward ends");
    expect(end.view.wanted_speed == 1 && !end.view.wanted_paused, "and leaves no speed behind");
  }
}

static void test_a_pause_near_the_end(void) {
  begin(0, (struct pretend_growth){0});
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, NEAR_END);
    pass(18 * SECOND);
    player_set_paused(1);
    const struct sight paused = pass(600 * SECOND);
    expect(paused.view.state == UI_PLAYER_PAUSED, "a pause near the end holds");
    player_set_paused(0);
    pass(SECOND);
    player_set_paused(1);
    expect(pass(60 * SECOND).view.state == UI_PLAYER_PAUSED, "and so does the next one");
    player_set_paused(0);
    const struct sight end = pass_to_the_end();
    expect(ended(&end), "Play goes to the end");
  }
}

static void test_skips_near_the_end(void) {
  begin(0, (struct pretend_growth){0});
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, NEAR_END);
    pass(12 * SECOND);
    player_skip(60);
    const struct sight right = pass(2 * SECOND);
    expect(plays(&right), "Right close to the end plays the last seconds");
    player_skip(-30);
    pass(2 * SECOND);
    player_skip(60);
    player_skip(60);
    const struct sight end = pass_to_the_end();
    expect(ended(&end), "and then it ends");
  }
}

static void test_left_in_the_last_moment(void) {
  begin(0, (struct pretend_growth){0});
  play(FINISHED, NEAR_END);
  for (int round = 0; round < ROUNDS; round++) {
    pass_to_the_last_picture();
    player_skip(-10);
    const struct sight left = pass(3 * SECOND);
    expect(plays(&left) && !ended(&left), "Left on the last picture plays again");
  }
  const struct sight end = pass_to_the_end();
  expect(ended(&end), "and it ends again");
  player_skip(-10);
  player_set_paused(1);
  const struct sight after = pass(5 * SECOND);
  expect(ended(&after), "keys after the end start nothing");
}

static void test_right_in_the_last_moment(void) {
  begin(0, (struct pretend_growth){0});
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, NEAR_END);
    pass_to_the_last_picture();
    player_skip(60);
    player_set_paused(1);
    const struct sight end = pass(6 * SECOND);
    expect(ended(&end), "Right and Pause on the last picture do not hold the end back");
  }
}

static void test_one_look_at_mode_zero(void) {
  begin(0, (struct pretend_growth){0});
  for (int64_t offset_ms = 0; offset_ms < SECOND; offset_ms += 50) {
    play(FINISHED, MIDDLE);
    pass(3 * SECOND + offset_ms);
    for (int looks = 0; looks < 4; looks++) {
      pretend_say_opening(ONE_LOOK_MS);
      pass(2 * SECOND);
      expect_it_goes_on("one look at mode 0 does not end a recording");
    }
  }
}

static void test_mode_zero_during_skips(void) {
  static const int skips[] = {30, -10, 60};
  begin(0, (struct pretend_growth){0});
  pretend_say_opening_at_each_seek(SEEK_LOOK_MS);
  for (int64_t gap_ms = 100; gap_ms < 2 * SECOND; gap_ms += 100) {
    play(FINISHED, MIDDLE);
    for (int i = 0; i < 9; i++) {
      player_skip(skips[i % 3]);
      pass(gap_ms);
    }
    pass(8 * SECOND);
    expect_it_goes_on("mode 0 during skips does not end a recording");
  }
}

static void test_mode_zero_at_each_speed(void) {
  static const int speeds[] = {-FAST, 2, FAST};
  static const int tempos[] = {80, 125, 150};
  begin(0, (struct pretend_growth){0});
  for (int64_t offset_ms = 0; offset_ms < SECOND; offset_ms += 50) {
    for (int i = 0; i < 6; i++) {
      play(FINISHED, MIDDLE);
      if (i < 3) player_set_speed(speeds[i]);
      else player_set_tempo(tempos[i - 3]);
      pass(offset_ms);
      pretend_say_opening(ONE_LOOK_MS);
      pass(3 * SECOND);
      expect_it_goes_on("one look at mode 0 does not end a recording at a speed");
    }
  }
}

static void test_the_end_comes_one_tick_later_at_most(void) {
  begin(0, (struct pretend_growth){0});
  for (int64_t offset_ms = 0; offset_ms < SECOND; offset_ms += 50) {
    play(FINISHED, NEAR_END + (unsigned)offset_ms);
    pass_to_the_last_picture();
    const struct sight end = pass(TWO_LOOKS_MS);
    expect(ended(&end) && ends == 1, "it ends at the second look, once");
  }
}

static void test_live_television_after_the_end(void) {
  begin(0, (struct pretend_growth){0});
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, NEAR_END);
    pass_to_the_end();
    player_play(PLAYER_LIVE, "tv-0");
    const struct sight live = pass(10 * SECOND);
    expect(live.view.state == UI_PLAYER_PLAYING && live.truth.medium == PRETEND_LIVE,
      "live TV plays after the end");
    expect(live.view.request != live.view.ended_request, "and the old end is not its end");
  }
}

static void test_a_recorder_that_goes_on(void) {
  never_ends_while_it_records(0);
}

static void test_a_recorder_that_goes_on_with_another_library(void) {
  never_ends_while_it_records(1);
}

static void never_ends_while_it_records(int other_library) {
  begin(0, (struct pretend_growth){20 * SECOND, SECOND, 0, 0, other_library, 0, 0, 0});
  play(GROWING, 0);
  for (int second = 0; second < 300; second++) {
    const struct sight now = pass(SECOND);
    expect(now.view.state != UI_PLAYER_IDLE && !now.view.ended_request, "it never ends");
  }
}

static void test_a_recorder_that_stops(void) {
  begin(0, (struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 90 * SECOND, 0, 0, 0, 0});
  play(GROWING, 0);
  const struct sight waits = pass(80 * SECOND);
  expect(waits.view.state == UI_PLAYER_PLAYING, "it waits for a recorder that is still at work");
  const struct sight end = pass(30 * SECOND);
  expect(ended(&end), "it ends after the recorder closed the file");
  play(GROWING, 0);
  const struct sight again = pass(40 * SECOND);
  expect(ended(&again), "and it ends when played again");
}

static void test_a_look_that_takes_time_at_the_end(void) {
  begin(0, (struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 11 * SECOND, 1, 0, 0, 0});
  play(GROWING, 0);
  pass(60 * SECOND);
  expect(ends == 1, "a refused growth ends once");
  for (int64_t look_ms = 50; look_ms < SECOND; look_ms += 50) {
    pretend_grow((struct pretend_growth){20 * SECOND, SECOND, 10 * SECOND, 11 * SECOND, 1, 0, 0, 0});
    pretend_look_slowly(look_ms);
    pretend_player_begin(0);
    play(GROWING, 0);
    const struct sight end = pass(90 * SECOND);
    expect(ended(&end) && ends == 1, "it ends once");
    expect(end.view.position_ms > 29 * SECOND, "after the part that was written later");
  }
}

static void test_a_short_recording(void) {
  begin(0, (struct pretend_growth){3 * SECOND, SECOND, 1, 1, 0, 0, 0, 0});
  for (int round = 0; round < ROUNDS; round++) {
    play(GROWING, 0);
    const struct sight end = pass(8 * SECOND);
    expect(ended(&end) && ends == 1, "a short recording ends once");
  }
}

static void test_a_slow_opening(void) {
  begin(0, (struct pretend_growth){0});
  for (int64_t opening_ms = 9500; opening_ms < 12500; opening_ms += 20) {
    pretend_open((struct pretend_opening){opening_ms, 0});
    play(FINISHED, 0);
    const struct sight now = pass(14 * SECOND);
    expect(plays(&now) && !ends, "a recording that opens late plays");
  }
}

static void test_an_end_that_nobody_saw(void) {
  begin(0, (struct pretend_growth){0});
  pretend_open((struct pretend_opening){200, 1});
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, 0);
    const struct sight waits = pass(8 * SECOND);
    expect(!ended(&waits), "it gets its ten seconds");
    const struct sight end = pass(3 * SECOND);
    expect(ended(&end) && ends == 1, "it ends once, with one second more at most");
  }
}

static void test_a_file_that_never_opens(void) {
  begin(PRETEND_SILENT_SOURCE, (struct pretend_growth){0});
  for (int round = 0; round < ROUNDS; round++) {
    play(DAMAGED, 0);
    const struct sight waits = pass(20 * SECOND);
    expect(waits.view.state == UI_PLAYER_PLAYING, "a slow file gets its time");
    const struct sight gone = pass(20 * SECOND);
    expect(gone.view.state == UI_PLAYER_FAILED && !gone.truth.sources, "then it is given up");
    expect(!strcmp(gone.view.message, "This recording can't be played"), "with a message");
  }
}

static void test_a_file_that_never_opens_while_it_records(void) {
  begin(PRETEND_SILENT_SOURCE, (struct pretend_growth){20 * SECOND, SECOND, 0, 0, 0, 0, 0, 0});
  play("/recordings/new-1.ts", 0);
  const struct sight waits = pass(120 * SECOND);
  expect(waits.view.state == UI_PLAYER_PLAYING, "a file in progress is not given up");
}

static void test_stop_in_the_last_moment(void) {
  begin(0, (struct pretend_growth){0});
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, NEAR_END);
    pass_to_the_last_picture();
    const unsigned stopped = player_stop();
    const struct sight after = pass(3 * SECOND);
    expect(after.view.state == UI_PLAYER_IDLE && after.view.request == stopped, "Stop is Stop");
    expect(after.view.ended_request != stopped, "and is not told as an end");
  }
}

static void test_mixed_keys(void) {
  uint64_t state = walk_seed;
  begin(0, (struct pretend_growth){0});
  for (int round = 0; round < ROUNDS; round++) {
    play(FINISHED, NEAR_END);
    for (int i = 0; i < WALK_KEYS; i++) press_any_key(&state);
    player_set_paused(0);
    player_set_speed(1);
    const struct sight end = pass_to_the_end();
    expect(ended(&end), "after any keys the recording ends");
  }
}

static void press_any_key(uint64_t *state) {
  static const int speeds[] = {-FAST, 1, 2, FAST};
  static const int tempos[] = {80, 100, 125, 150};
  switch (next_random(state) % 6) {
    case 0: player_skip(-10); break;
    case 1: player_skip(30); break;
    case 2: player_set_paused(1); break;
    case 3: player_set_paused(0); break;
    case 4: player_set_speed(speeds[next_random(state) % 4]); break;
    default: player_set_tempo(tempos[next_random(state) % 4]);
  }
  pass((int64_t)(next_random(state) % 4000));
}

static void begin(unsigned traits, struct pretend_growth growth) {
  pretend_time_begin();
  pretend_grow(growth);
  pretend_player_begin(traits);
  if (player_start()) abort();
}

static void play(const char *path, unsigned start_ms) {
  playing = player_play_recording(path, start_ms);
  ends = 0;
  pass(SECOND);
}

static struct sight pass(int64_t milliseconds) {
  for (int64_t left_ms = milliseconds; left_ms > 0; left_ms -= LOOK_MS) {
    pretend_sleep_ms(left_ms < LOOK_MS ? left_ms : LOOK_MS);
    look();
  }
  return look();
}

static struct sight pass_to_the_last_picture(void) {
  struct sight now = look();
  for (int64_t left_ms = END_LIMIT_MS; left_ms > 0 && !now.truth.over; left_ms -= LOOK_MS) {
    now = pass(LOOK_MS);
  }
  expect(now.truth.over, "it reaches the last picture");
  return now;
}

static struct sight pass_to_the_end(void) {
  struct sight now = look();
  for (int64_t left_ms = END_LIMIT_MS; left_ms > 0 && !ended(&now); left_ms -= LOOK_MS) {
    now = pass(LOOK_MS);
  }
  return now;
}

static struct sight look(void) {
  struct sight sight;
  player_read(&sight.view);
  pretend_player_look(&sight.truth);
  expect(!sight.truth.fault, sight.truth.fault);
  ends += sight.view.state == UI_PLAYER_IDLE && last_state != UI_PLAYER_IDLE;
  last_state = sight.view.state;
  return sight;
}

static void expect_it_goes_on(const char *what) {
  const struct sight now = look();
  expect(plays(&now) && !ends && now.view.ended_request != playing, what);
}

static int ended(const struct sight *sight) {
  return sight->view.state == UI_PLAYER_IDLE && sight->view.request == playing &&
    sight->view.ended_request == playing && !sight->truth.sources;
}

static int plays(const struct sight *sight) {
  return sight->view.state == UI_PLAYER_PLAYING && sight->truth.moving && !sight->truth.over;
}

static uint64_t next_random(uint64_t *state) {
  uint64_t value = (*state += 0x9e3779b97f4a7c15ULL);
  value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
  value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
  return value ^ (value >> 31);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  if (!failures) printf("FAIL %s at %lld\n", what, (long long)pretend_now_ms());
  failures++;
}
