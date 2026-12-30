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
#define BIG 0
#define WINDOW 1
#define FROZEN_LIMIT_MS (12 * SECOND)
#define RETURN_LIMIT_MS (20 * SECOND)

struct sight {
  struct player_view view;
  struct pretend_truth truth;
};

static int failures;

static void run(void (*test)(void), const char *name);
static void test_a_quarter_of_an_hour(void);
static void test_the_big_picture_stops(void);
static void test_the_small_picture_stops(void);
static void test_the_big_picture_stops_after_a_swap(void);
static void test_live_television_that_stays_dead(void);
static void test_live_television_dead_after_a_plain_close(void);
static void test_live_television_that_never_returns(void);
static void test_a_pause_after_the_close(void);
static void test_the_panel_waits_for_the_first_picture(void);
static void test_the_panel_at_a_new_channel(void);
static void test_the_panel_at_a_swap(void);
static void test_the_panel_at_a_move(void);
static void test_the_panel_without_a_picture(void);
static void test_the_panel_without_a_count(void);
static void test_the_panel_without_an_answer(void);
static void test_the_panel_at_a_close(void);
static void test_the_panel_after_a_short_stop(void);
static void show_window(void);
static int picture_after_ms(int64_t limit_ms);
static int picture_now(void);
static void draw_covers(int64_t milliseconds);
static void closes_when_stopped(int tile, const char *channel);
static void open_window(void);
static struct sight pass(int64_t milliseconds);
static void expect(int condition, const char *what);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  run(test_a_quarter_of_an_hour, "a quarter of an hour");
  run(test_the_big_picture_stops, "the big picture stops");
  run(test_the_small_picture_stops, "the small picture stops");
  run(test_the_big_picture_stops_after_a_swap, "the big picture stops after a swap");
  run(test_live_television_that_stays_dead, "live TV that stays dead");
  run(test_live_television_dead_after_a_plain_close, "live TV dead after a plain close");
  run(test_live_television_that_never_returns, "live TV that never returns");
  run(test_a_pause_after_the_close, "a pause after the close");
  run(test_the_panel_waits_for_the_first_picture, "the panel waits for the first picture");
  run(test_the_panel_at_a_new_channel, "the panel at a new channel");
  run(test_the_panel_at_a_swap, "the panel at a swap");
  run(test_the_panel_at_a_move, "the panel at a move");
  run(test_the_panel_without_a_picture, "the panel without a picture");
  run(test_the_panel_without_a_count, "the panel without a count");
  run(test_the_panel_without_an_answer, "the panel without an answer");
  run(test_the_panel_at_a_close, "the panel at a close");
  run(test_the_panel_after_a_short_stop, "the panel after a short stop");
  if (!failures) puts("pip_freeze_test OK");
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

static void test_a_quarter_of_an_hour(void) {
  open_window();
  const struct sight sight = pass(900 * SECOND);
  expect(sight.view.pip.open && sight.truth.tiles, "both pictures stay for 15 minutes");
}

static void test_the_big_picture_stops(void) {
  open_window();
  closes_when_stopped(BIG, "tv-0");
}

static void test_the_small_picture_stops(void) {
  open_window();
  closes_when_stopped(WINDOW, "tv-0");
}

static void test_the_big_picture_stops_after_a_swap(void) {
  open_window();
  player_pip_swap();
  expect(!strcmp(pass(2 * SECOND).view.pip.big_service, "tv-2"), "the pictures change places");
  closes_when_stopped(WINDOW, "tv-2");
}

static void closes_when_stopped(int tile, const char *channel) {
  const unsigned notices = pass(5 * SECOND).view.pip.notices;
  pretend_stop_tile(tile);
  expect(pass(6 * SECOND).view.pip.open, "a short stop does not close the small picture");
  const struct sight closed = pass(FROZEN_LIMIT_MS - 6 * SECOND);
  expect(!closed.view.pip.open && !closed.truth.tiles, "the small picture closes");
  expect(closed.view.pip.notices == notices + 1, "the person gets one message");
  const struct sight later = pass(60 * SECOND);
  expect(later.view.state == UI_PLAYER_PLAYING && later.truth.moving, "live TV moves again");
  expect(later.truth.item == atoi(channel + 3), "live TV shows the big channel");
  expect(later.truth.tuners_held == 1 && !later.truth.fault, "one tuner stays in use");
  expect(!pretend_decoder_reopenings(), "live TV starts once");
}

static void test_live_television_that_stays_dead(void) {
  open_window();
  pretend_stop_tile(BIG);
  pretend_stop_live_picture(1);
  pass(FROZEN_LIMIT_MS + RETURN_LIMIT_MS);
  const struct sight sight = pass(30 * SECOND);
  expect(pretend_decoder_reopenings() == 1, "the decoder opens again once");
  expect(sight.view.state == UI_PLAYER_PLAYING && sight.truth.tuners_held == 1 &&
    !sight.truth.fault, "live TV starts again on one tuner");
}

static void test_live_television_dead_after_a_plain_close(void) {
  open_window();
  pretend_stop_live_picture(1);
  player_pip_close("");
  pass(RETURN_LIMIT_MS);
  expect(pretend_decoder_reopenings() == 1, "the decoder opens again after a plain close");
}

static void test_live_television_that_never_returns(void) {
  open_window();
  pretend_stop_live_picture(100);
  player_pip_close("");
  pass(300 * SECOND);
  expect(pretend_decoder_reopenings() == 1, "live TV does not start again and again");
}

static void test_a_pause_after_the_close(void) {
  open_window();
  player_pip_close("");
  pass(2 * SECOND);
  player_set_paused(1);
  const struct sight sight = pass(120 * SECOND);
  expect(sight.view.state == UI_PLAYER_PAUSED, "a pause stays a pause");
  expect(!pretend_decoder_reopenings(), "a pause is no dead picture");
}

static void test_the_panel_waits_for_the_first_picture(void) {
  show_window();
  expect(!picture_now(), "no picture at the press");
  pretend_sleep_ms(1000);
  expect(!picture_now(), "no picture while the decoder waits");
  const int after_ms = picture_after_ms(2 * SECOND);
  expect(after_ms > 0 && after_ms < 800, "the picture is told as soon as it is counted");
}

static void test_the_panel_at_a_new_channel(void) {
  open_window();
  expect(picture_now(), "the first channel shows");
  player_pip_focus(1);
  pass(SECOND);
  player_pip_tune("tv-3");
  draw_covers(500);
  expect(!picture_now(), "no picture right after the change");
  expect(!pretend_bare_tile_changes(), "the panel is there before the old picture goes");
  expect(picture_after_ms(4 * SECOND) > 500, "the new channel shows later");
  player_pip_tune("tv-4");
  pretend_sleep_ms(500);
  expect(!picture_now(), "the change goes on with a screen that never draws the panel");
}

static void test_the_panel_at_a_swap(void) {
  open_window();
  player_pip_swap();
  pass(200);
  expect(picture_now(), "a swap of two running pictures keeps the picture");
  pretend_tile_starts_after(4 * SECOND);
  player_pip_focus(1);
  pass(SECOND);
  player_pip_tune("tv-3");
  pass(SECOND);
  expect(!picture_now(), "the new channel is not there yet");
  player_pip_swap();
  pass(300);
  expect(picture_now(), "the running picture shows in the small place");
  player_pip_swap();
  pass(300);
  expect(!picture_now(), "the waiting picture goes back under the panel");
  expect(picture_after_ms(5 * SECOND) > 0, "it shows when it comes");
}

static void test_the_panel_at_a_move(void) {
  show_window();
  pretend_sleep_ms(1000);
  player_pip_corner(2);
  pretend_sleep_ms(100);
  expect(!picture_now(), "a move does not end the wait");
  expect(picture_after_ms(2 * SECOND) > 0, "the picture comes at the new place");
  player_pip_corner(3);
  pass(200);
  expect(picture_now(), "a move keeps the picture");
}

static void test_the_panel_without_a_picture(void) {
  pretend_tile_starts_after(900 * SECOND);
  show_window();
  pretend_stop_tile(WINDOW);
  expect(picture_after_ms(10 * SECOND) < 0, "no picture is told while none comes");
  const struct sight closed = pass(10 * SECOND);
  expect(!closed.view.pip.open && closed.view.pip.message[0], "the window closes with a message");
}

static void test_the_panel_without_a_count(void) {
  pretend_tile_counter(PRETEND_COUNTS_NOTHING);
  show_window();
  const int after_ms = picture_after_ms(6 * SECOND);
  expect(after_ms > 0 && after_ms < 3500, "a picture that moves shows with no count");
}

static void test_the_panel_without_an_answer(void) {
  pretend_tile_counter(PRETEND_UNREADABLE);
  show_window();
  const int after_ms = picture_after_ms(6 * SECOND);
  expect(after_ms > 0 && after_ms < 1500, "a decoder that cannot be read shows its picture");
}

static void test_the_panel_at_a_close(void) {
  show_window();
  pretend_sleep_ms(500);
  player_pip_close("");
  const struct sight closed = pass(5 * SECOND);
  expect(!closed.view.pip.open && !closed.view.pip.window_picture, "a close ends the wait");
  expect(closed.truth.moving && !closed.truth.fault, "live TV plays after it");
  player_pip_show("tv-2", 1);
  pretend_sleep_ms(500);
  expect(!picture_now(), "the next window starts with the panel");
}

static void test_the_panel_after_a_short_stop(void) {
  open_window();
  pretend_stop_tile(WINDOW);
  pass(4 * SECOND);
  expect(picture_now(), "a picture that stands still for a moment stays");
}

static void show_window(void) {
  player_play(PLAYER_LIVE, "tv-0");
  expect(pass(10 * SECOND).truth.moving, "live TV plays");
  player_pip_show("tv-2", 1);
  for (int waited_ms = 0; waited_ms < 2 * SECOND; waited_ms += 10) {
    struct player_view view;
    player_read(&view);
    if (view.pip.open) return;
    pretend_sleep_ms(10);
  }
  expect(0, "the small picture opens");
}

static int picture_after_ms(int64_t limit_ms) {
  for (int waited_ms = 10; waited_ms <= limit_ms; waited_ms += 10) {
    pretend_sleep_ms(10);
    if (picture_now()) return waited_ms;
  }
  return -1;
}

static int picture_now(void) {
  struct player_view view;
  player_read(&view);
  return view.pip.window_picture;
}

static void draw_covers(int64_t milliseconds) {
  for (int64_t spent_ms = 0; spent_ms < milliseconds; spent_ms += 20) {
    pretend_sleep_ms(20);
    if (!picture_now()) player_pip_window_covered();
  }
}

static void open_window(void) {
  player_play(PLAYER_LIVE, "tv-0");
  expect(pass(10 * SECOND).truth.moving, "live TV plays");
  player_pip_show("tv-2", 1);
  expect(pass(5 * SECOND).view.pip.open, "the small picture opens");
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
