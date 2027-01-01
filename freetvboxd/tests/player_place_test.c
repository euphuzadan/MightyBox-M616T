#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include "player.h"
#include "pretend_player.h"

#define CHILD_SECONDS 60
#define SECOND 1000
#define LOOK_MS 20
#define TOLD_LIMIT_MS 300
#define WATCH_MS 4000
#define ROUNDING_MS 3000
#define FAST 8
#define FASTEST 16

struct place {
  int64_t behind_ms;
  int speed;
};

static int failures;

static void run(void (*test)(void), const char *name);
static void test_skips(void);
static void test_skip_to_live(void);
static void test_skip_to_live_from_the_first_pause(void);
static void test_return_to_live_after_a_long_pause(void);
static void test_return_to_live_at_speed(void);
static void test_rewind_taken_back_at_live(void);
static void test_play_after_the_first_pause(void);
static void test_rewind_from_live(void);
static void test_normal_speed(void);
static void test_rewind_to_the_oldest_part(void);
static void test_fast_forward_to_live(void);
static void test_skip_then_speed(void);
static void test_stop_and_channel(void);
static void test_recording_after_its_end(void);
static void test_recording_at_normal_speed(void);
static void watch_channel(int item);
static void fall_behind(void);
static void play_recording(unsigned start_ms);
static void pass(int64_t milliseconds);
static void expect_told(struct place wanted, const char *what);
static void expect_end_of_speed_told(int64_t milliseconds, const char *what);
static int tells(const struct player_view *view, struct place wanted);
static struct player_view look(void);
static int64_t behind_now(void);
static int near(int64_t left, int64_t right);
static void expect(int condition, const char *what);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  run(test_skips, "skips");
  run(test_skip_to_live, "skip to live");
  run(test_skip_to_live_from_the_first_pause, "skip to live from the first pause");
  run(test_return_to_live_after_a_long_pause, "return to live after a long pause");
  run(test_return_to_live_at_speed, "return to live while it rewinds and fast forwards");
  run(test_rewind_taken_back_at_live, "a rewind taken back at live");
  run(test_play_after_the_first_pause, "Play after the first pause");
  run(test_rewind_from_live, "rewind from live");
  run(test_normal_speed, "normal speed");
  run(test_rewind_to_the_oldest_part, "rewind to the oldest part");
  run(test_fast_forward_to_live, "fast-forward to live");
  run(test_skip_then_speed, "a skip, then a speed key");
  run(test_stop_and_channel, "Stop and another channel");
  run(test_recording_after_its_end, "a recording after its end");
  run(test_recording_at_normal_speed, "a recording at normal speed");
  if (failures) return 1;
  printf("player place: all passed\n");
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

static void test_skips(void) {
  fall_behind();
  const int64_t behind_ms = behind_now();
  player_skip(-10);
  expect_told((struct place){behind_ms + 10 * SECOND, 1}, "a skip back tells its place at once");
  player_skip(30);
  expect_told((struct place){behind_ms - 20 * SECOND, 1}, "a skip forward tells its place at once");
}

static void test_skip_to_live(void) {
  fall_behind();
  player_skip(120);
  expect_told((struct place){0, 1}, "a skip past the end tells live at once");
}

static void test_skip_to_live_from_the_first_pause(void) {
  watch_channel(1);
  player_set_paused(1);
  pass(5 * SECOND);
  player_skip(30);
  expect_told((struct place){0, 1}, "a skip in the first pause tells live at once");
}

static void test_return_to_live_after_a_long_pause(void) {
  fall_behind();
  player_set_paused(1);
  const int behind = look().timeshift.behind_seconds;
  pass(1800 * SECOND);
  expect(look().timeshift.behind_seconds >= behind + 1799, "a long pause keeps its place told");
  player_skip(look().timeshift.behind_seconds + UI_LIVE_RETURN_MARGIN_SECONDS);
  expect_told((struct place){0, 1}, "live is told at once after a long pause");
  expect(!look().timeshift.shifted && !look().timeshift.paused, "live TV plays after a long pause");
}

static void test_return_to_live_at_speed(void) {
  const int speeds[] = {-FAST, 2};
  for (int i = 0; i < 2; i++) {
    fall_behind();
    player_set_speed(speeds[i]);
    pass(5 * SECOND);
    expect(look().timeshift.speed == speeds[i], "the speed runs before the return to live");
    player_skip(look().timeshift.behind_seconds + UI_LIVE_RETURN_MARGIN_SECONDS);
    expect_told((struct place){0, 1}, "live is told at once from a speed");
    expect(!look().timeshift.shifted && look().wanted_speed == 1, "normal speed at live");
  }
}

static void test_rewind_taken_back_at_live(void) {
  watch_channel(1);
  player_set_speed(-2);
  player_set_speed(1);
  player_skip(UI_LIVE_RETURN_MARGIN_SECONDS);
  int left = 0;
  for (int64_t gone_ms = 0; gone_ms < WATCH_MS; gone_ms += LOOK_MS) {
    pass(LOOK_MS);
    left |= look().timeshift.shifted;
  }
  expect(!left && look().wanted_speed == 1, "live TV stays at live");
}

static void test_play_after_the_first_pause(void) {
  watch_channel(1);
  player_set_paused(1);
  pass(20 * SECOND);
  player_set_paused(0);
  expect_told((struct place){20 * SECOND, 1}, "Play after the first pause tells its place at once");
}

static void test_rewind_from_live(void) {
  watch_channel(1);
  player_set_speed(-2);
  pass(TOLD_LIMIT_MS);
  const struct player_view view = look();
  expect(view.timeshift.shifted && view.timeshift.speed == -2, "rewind from live is told at once");
}

static void test_normal_speed(void) {
  fall_behind();
  player_set_speed(-2);
  pass(5 * SECOND);
  const int64_t behind_ms = behind_now();
  player_set_speed(1);
  expect_told((struct place){behind_ms, 1}, "normal speed after rewind is told at once");
}

static void test_rewind_to_the_oldest_part(void) {
  fall_behind();
  player_set_speed(-FAST);
  expect_end_of_speed_told(100 * SECOND, "the oldest part is told at once");
  const struct player_view view = look();
  expect(view.timeshift.shifted && view.timeshift.speed == 1, "it plays from the oldest part");
}

static void test_fast_forward_to_live(void) {
  fall_behind();
  player_set_speed(FAST);
  expect_end_of_speed_told(30 * SECOND, "live is told at once");
  expect(!look().timeshift.shifted, "it ends at live TV");
}

static void test_skip_then_speed(void) {
  fall_behind();
  player_skip(-10);
  player_set_speed(FAST);
  int kept = 1;
  for (int64_t gone_ms = 0; gone_ms < WATCH_MS; gone_ms += LOOK_MS) {
    pass(LOOK_MS);
    kept &= look().wanted_speed == FAST;
  }
  expect(kept, "the wanted speed stays through the wait of the skip");
  expect(look().timeshift.speed == FAST, "and the speed comes after the skip");
}

static void test_stop_and_channel(void) {
  fall_behind();
  watch_channel(0);
  expect(!look().timeshift.shifted, "another channel is live");
  player_set_paused(1);
  pass(5 * SECOND);
  player_stop();
  pass(TOLD_LIMIT_MS);
  expect(!look().timeshift.shifted, "Stop ends live pause at once");
}

static void test_recording_after_its_end(void) {
  play_recording(PRETEND_LENGTH_MS - 5 * SECOND);
  struct pretend_truth truth = {0};
  for (int looks = 0; !truth.over && looks < 20 * SECOND / LOOK_MS; looks++) {
    pass(LOOK_MS);
    pretend_player_look(&truth);
  }
  expect(truth.over, "the recording reaches its last picture");
  player_skip(-60);
  pass(TOLD_LIMIT_MS);
  const int64_t wanted_ms = PRETEND_LENGTH_MS - 60 * SECOND;
  expect(near(look().position_ms, wanted_ms), "Left after the end tells its place at once");
}

static void test_recording_at_normal_speed(void) {
  play_recording(600 * SECOND);
  player_set_speed(FASTEST);
  pass(5 * SECOND + SECOND / 2);
  struct pretend_truth truth;
  pretend_player_look(&truth);
  player_set_speed(1);
  pass(TOLD_LIMIT_MS);
  expect(near(look().position_ms, truth.place_ms), "normal speed tells its place at once");
}

static void watch_channel(int item) {
  static int started;
  if (!started) {
    pretend_time_begin();
    pretend_player_begin(0);
    if (player_start()) abort();
  }
  started = 1;
  char name[PRETEND_ID_TEXT];
  pretend_name(PRETEND_LIVE, item, name);
  player_play(PLAYER_LIVE, name);
  pass(30 * SECOND);
}

static void fall_behind(void) {
  watch_channel(1);
  player_set_paused(1);
  pass(60 * SECOND);
  player_set_paused(0);
  pass(10 * SECOND);
  expect(look().timeshift.shifted, "Pause and Play leave live TV behind");
}

static void play_recording(unsigned start_ms) {
  pretend_time_begin();
  pretend_player_begin(0);
  if (player_start()) abort();
  char name[PRETEND_ID_TEXT];
  pretend_name(PRETEND_RECORDING, 1, name);
  player_play_recording(name, start_ms);
  pass(3 * SECOND);
}

static void pass(int64_t milliseconds) {
  for (int64_t left_ms = milliseconds; left_ms > 0; left_ms -= LOOK_MS) pretend_sleep_ms(LOOK_MS);
}

static void expect_told(struct place wanted, const char *what) {
  int64_t false_ms = 0;
  for (int64_t gone_ms = LOOK_MS; gone_ms <= WATCH_MS; gone_ms += LOOK_MS) {
    pass(LOOK_MS);
    const struct player_view view = look();
    if (!tells(&view, wanted)) false_ms = gone_ms;
  }
  expect(false_ms <= TOLD_LIMIT_MS, what);
}

static void expect_end_of_speed_told(int64_t milliseconds, const char *what) {
  int64_t false_ms = 0;
  int64_t longest_ms = 0;
  int ran = 0;
  int agree = 1;
  for (int64_t gone_ms = 0; gone_ms < milliseconds; gone_ms += LOOK_MS) {
    pass(LOOK_MS);
    struct pretend_truth truth;
    pretend_player_look(&truth);
    ran |= truth.speed != 1;
    const struct player_view view = look();
    const int late = ran && truth.speed == 1 && view.timeshift.speed != 1;
    agree &= !ran || view.timeshift.speed == view.wanted_speed;
    false_ms = late ? false_ms + LOOK_MS : 0;
    if (false_ms > longest_ms) longest_ms = false_ms;
  }
  expect(ran && longest_ms <= TOLD_LIMIT_MS, what);
  expect(agree, "the wanted speed changes together with the told speed");
}

static int tells(const struct player_view *view, struct place wanted) {
  const int64_t told_ms = view->timeshift.behind_seconds * SECOND;
  return view->state == UI_PLAYER_PLAYING && view->timeshift.shifted == (wanted.behind_ms > 0) &&
    view->timeshift.speed == wanted.speed && near(told_ms, wanted.behind_ms);
}

static struct player_view look(void) {
  struct player_view view;
  player_read(&view);
  return view;
}

static int64_t behind_now(void) {
  return look().timeshift.behind_seconds * SECOND;
}

static int near(int64_t left, int64_t right) {
  return llabs(left - right) <= ROUNDING_MS;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  if (!failures) printf("FAIL %s at %lld\n", what, (long long)pretend_now_ms());
  failures++;
}
