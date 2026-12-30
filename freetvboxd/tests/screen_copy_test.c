#include <stdio.h>
#include <string.h>
#include "screen_copy.h"

#define COPY_US 9300
#define QUEUED 0x1010002

static int failures;
static int64_t clock_us;
static int64_t copy_ends_us;
static int event_set;
static int signals_waiting;
static int off;
static int stuck;
static int refused_calls;

static void expect(int passed, const char *what) {
  if (passed) return;
  failures++;
  printf("FAIL screen_copy_test: %s\n", what);
}

static int64_t now_us(void) {
  return clock_us;
}

static void finish_copies(void) {
  if (stuck || clock_us < copy_ends_us || !signals_waiting) return;
  signals_waiting = 0;
  event_set = 1;
}

static void pause_us(unsigned microseconds) {
  clock_us += microseconds;
  finish_copies();
}

static int checkpoint(void *graphics) {
  (void)graphics;
  finish_copies();
  refused_calls += signals_waiting;
  if (!stuck && clock_us >= copy_ends_us) return 0;
  signals_waiting = 1;
  return QUEUED;
}

static void set_event(void *event) {
  (void)event;
  event_set = 1;
}

static int take_event(void *event) {
  (void)event;
  finish_copies();
  const int was_set = event_set;
  event_set = 0;
  return was_set;
}

static void wait_for_event(void) {
  while (!event_set) pause_us(100);
  event_set = 0;
}

static int update_screen(void) {
  if (checkpoint(NULL)) wait_for_event();
  clock_us += 600;
  copy_ends_us = clock_us + COPY_US;
  if (checkpoint(NULL)) wait_for_event();
  return 0;
}

static int switched_off(void) {
  return off;
}

static int64_t show_us(void) {
  const int64_t started = clock_us;
  screen_copy_show();
  return clock_us - started;
}

static void open_copy(int same_callbacks, int two_framebuffers) {
  static uint32_t settings[64];
  settings[3] = 0x1000;
  settings[4] = 0x2000;
  settings[6] = same_callbacks ? 0x1000 : 0;
  screen_copy_open((const uint8_t *)settings, two_framebuffers);
}

static void measure(void) {
  for (int i = 0; i < SCREEN_COPY_MEASURES; i++) show_us();
}

int main(void) {
  const struct screen_copy_vendor vendor = {set_event, take_event, update_screen,
    now_us, pause_us, switched_off};
  screen_copy_use(&vendor);
  open_copy(1, 1);
  for (int i = 0; i < SCREEN_COPY_MEASURES; i++) {
    expect(show_us() > COPY_US, "the first copies wait, for the measure");
  }
  expect(screen_copy_us(600) > COPY_US, "the measured time guards the refresh");
  for (int i = 0; i < 50; i++) {
    clock_us += i % 2 ? 20000 : 11000;
    expect(show_us() < 1000, "a copy after that never holds the thread");
    expect(!screen_copy_idle(), "the copy still runs after the call");
    screen_copy_wait();
    expect(clock_us >= copy_ends_us, "a wait lasts until the copy ends");
  }
  show_us();
  expect(show_us() > COPY_US - 1000, "a second copy at once waits for the first one");
  for (int i = 0; i < 5; i++) {
    screen_copy_hold_engine();
    expect(clock_us >= copy_ends_us, "a video capture starts when the copy has ended");
    copy_ends_us = clock_us + 2000;
    expect(checkpoint(NULL) == QUEUED && !screen_copy_wait_for_engine(),
      "and waits for its own work");
    expect(clock_us >= copy_ends_us, "until that work ends");
    screen_copy_release_engine();
    expect(show_us() < 1000, "the next copy still runs beside the drawing");
  }
  expect(!refused_calls, "nothing asks the engine while a question to it is open");
  screen_copy_settle();
  expect(!event_set && screen_copy_idle(), "settle leaves no copy and no old signal");
  off = 1;
  expect(show_us() > COPY_US, "the switch brings the wait back");
  expect(screen_copy_us(600) == 600, "with the switch the time of the call counts");
  off = 0;
  screen_copy_measure_again();
  measure();
  event_set = 1;
  screen_copy_measure_again();
  expect(show_us() > COPY_US, "a signal that something else left does not spoil the measure");
  measure();
  show_us();
  stuck = 1;
  for (int i = 0; i < 3; i++) {
    screen_copy_wait();
    stuck = 0;
    pause_us(20000);
    show_us();
    stuck = 1;
  }
  stuck = 0;
  expect(!screen_copy_overlaps(), "three waits that run out bring the old way back");
  open_copy(0, 1);
  expect(show_us() > COPY_US && !screen_copy_overlaps(), "unknown settings keep the old way");
  open_copy(1, 0);
  measure();
  expect(!screen_copy_overlaps(), "one framebuffer keeps the old way");
  if (!failures) printf("screen_copy_test: ok\n");
  return failures != 0;
}
