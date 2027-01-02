#include <stdio.h>
#include "pip_rules.h"
#include "ui_pip_rules.h"

static int failures;

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static int rect_is(struct pip_rect rect, int x, int y, int width, int height) {
  return rect.x == x && rect.y == y && rect.width == width && rect.height == height;
}

static int looks(struct pip_arrival *arrival, uint32_t displayed, uint32_t pts, int64_t now_ms) {
  return pip_arrival_look(arrival, &(struct pip_look){1, displayed, pts}, now_ms);
}

static void test_calm(void) {
  const char *test = "calm";
  struct pip_arrival arrival;
  int64_t now_ms = 0;
  uint32_t shown = 0;
  pip_arrival_begin(&arrival, PIP_NEW_DECODER);
  pip_arrival_wait_for_calm(&arrival, PIP_CALM_LIMIT_MS);
  for (; now_ms < 500; now_ms += 20) looks(&arrival, ++shown, 0, now_ms);
  expect(!looks(&arrival, shown, 0, now_ms + 200), test, "half a second of calm is too short");
  now_ms += 220;
  const int64_t again_ms = now_ms;
  while (!looks(&arrival, ++shown, 0, now_ms)) now_ms += 20;
  expect(now_ms - again_ms == PIP_CALM_MS, test, "the wait begins again after a stand");
  pip_arrival_begin(&arrival, PIP_NEW_DECODER);
  pip_arrival_wait_for_calm(&arrival, 20000);
  for (now_ms = 10000; now_ms < 13000; now_ms += 20) {
    pip_arrival_hold_calm(&arrival, now_ms);
    expect(!looks(&arrival, ++shown, 0, now_ms), test, "it waits for the main decoder");
  }
  for (; now_ms < 13500; now_ms += 20) looks(&arrival, ++shown, 0, now_ms);
  const int64_t fell_ms = now_ms;
  shown = 0;
  while (!looks(&arrival, ++shown, 0, now_ms)) now_ms += 20;
  expect(now_ms - fell_ms == PIP_CALM_MS, test, "a counter that falls begins the wait again");
  pip_arrival_begin(&arrival, PIP_NEW_DECODER);
  pip_arrival_wait_for_calm(&arrival, 30000);
  for (now_ms = 25000; now_ms < 30000; now_ms += 200) {
    expect(!looks(&arrival, ++shown, 0, now_ms), test, "a picture with stands waits");
  }
  expect(looks(&arrival, ++shown, 0, 30000), test, "but not without end");
}

static void test_arrivals(void) {
  const char *test = "arrivals";
  struct pip_arrival arrival;
  pip_arrival_begin(&arrival, PIP_NEW_DECODER);
  expect(!looks(&arrival, 0, 500, 10), test, "a time stamp alone is no picture");
  expect(!looks(&arrival, 0, 500, 9000), test, "one time stamp never becomes a picture");
  expect(!looks(&arrival, PIP_DISPLAYED_ENOUGH - 1, 500, 9020), test, "the first refreshes wait");
  expect(looks(&arrival, PIP_DISPLAYED_ENOUGH, 500, 9040), test, "enough refreshes are a picture");
  expect(looks(&arrival, 0, 0, 9060), test, "a picture that came stays");
  pip_arrival_begin(&arrival, 3000);
  expect(!looks(&arrival, 3004, 700, 10), test, "the count of the old channel is no picture");
  expect(looks(&arrival, 40, 700, 30), test, "a count that began again is the new channel");
  pip_arrival_begin(&arrival, 3000);
  for (int i = 0; i < 40; i++) looks(&arrival, 3010 + (uint32_t)i, 100 + (uint32_t)i, 10 + i * 20);
  expect(!arrival.proof, test, "0.8 seconds of movement are too few without a count");
  for (int i = 40; i < 60; i++) looks(&arrival, 3010, 100 + (uint32_t)i, 10 + i * 20);
  expect(arrival.proof == PIP_PROOF_MOVING, test, "a second of movement shows the picture");
  pip_arrival_begin(&arrival, PIP_NEW_DECODER);
  const struct pip_look unreadable = {0};
  expect(!pip_arrival_look(&arrival, &unreadable, 100), test, "one failed look waits");
  expect(!looks(&arrival, 0, 0, 900), test, "a good look starts the doubt again");
  expect(!pip_arrival_look(&arrival, &unreadable, 1200), test, "the doubt began again");
  expect(pip_arrival_look(&arrival, &unreadable, 2200), test, "a second with no answer shows it");
}

static void test_window_rects(void) {
  const char *test = "window rects";
  expect(rect_is(pip_window_rect(PIP_TOP_RIGHT, 1920, 1080), 1254, 90, 576, 324), test,
    "top right at 1080 matches the spike");
  expect(rect_is(pip_window_rect(PIP_TOP_LEFT, 1280, 720), 60, 60, 384, 216), test, "top left");
  expect(rect_is(pip_window_rect(PIP_BOTTOM_RIGHT, 1280, 720), 836, 444, 384, 216), test,
    "bottom right");
  expect(rect_is(pip_window_rect(PIP_BOTTOM_LEFT, 1920, 1080), 90, 666, 576, 324), test,
    "bottom left at 1080");
  expect(rect_is(pip_window_rect(9, 1280, 720), 836, 60, 384, 216), test,
    "unknown corner is top right");
  expect(rect_is(pip_full_rect(1920, 1080), 0, 0, 1920, 1080), test, "full screen");
}

static void test_separate_windows(void) {
  const char *test = "separate windows";
  expect(pip_needs_separate_windows(3840) && !pip_needs_separate_windows(1920), test, "only in 4K");
  expect(rect_is(pip_window_rect(PIP_TOP_RIGHT, 3840, 2160), 2700, 180, 960, 540), test,
    "top right in 4K");
  expect(rect_is(pip_window_rect(PIP_BOTTOM_LEFT, 3840, 2160), 180, 1440, 960, 540), test,
    "bottom left in 4K");
}

static void test_sizes(void) {
  const char *test = "decode sizes";
  const struct pip_size sd = pip_decode_size("MPEG2VIDEO");
  const struct pip_size hd = pip_decode_size("H264");
  expect(sd.width == 720 && sd.height == 576, test, "SD");
  expect(hd.width == 1920 && hd.height == 1088, test, "HD");
  expect(pip_decode_size("").width == 1920, test, "unknown is HD");
  expect(pip_size_holds(hd, sd), test, "HD holds SD");
  expect(!pip_size_holds(sd, hd), test, "SD does not hold HD");
  expect(pip_vendor_video_codec("HEVC") == 14 && !pip_vendor_video_codec("x"), test, "codecs");
  expect(pip_vendor_audio_codec("AC3") == 5 && !pip_vendor_audio_codec(""), test, "audio");
}

static void test_tuners(void) {
  const char *test = "tuner plan";
  const struct pip_tuners opening = {{177500000, 0}, {1, 0}};
  struct pip_tuner_plan plan = pip_plan_tuner(&opening, 1, 177500000);
  expect(!plan.claim && plan.tag == 1 && !plan.release, test, "window shares a multiplex");
  plan = pip_plan_tuner(&opening, 1, 191500000);
  expect(plan.claim && !plan.release, test, "window claims its own tuner");
  const struct pip_tuners apart = {{177500000, 191500000}, {1, 2}};
  plan = pip_plan_tuner(&apart, 1, 219500000);
  expect(plan.claim && plan.release == 2, test, "window moves to a third multiplex");
  plan = pip_plan_tuner(&apart, 1, 191500000);
  expect(!plan.claim && plan.tag == 2 && !plan.release, test, "same multiplex keeps the tuner");
  plan = pip_plan_tuner(&apart, 0, 191500000);
  expect(!plan.claim && plan.tag == 2 && plan.release == 1, test,
    "big picture joins the window tuner and frees its own");
  const struct pip_tuners shared = {{177500000, 177500000}, {1, 1}};
  plan = pip_plan_tuner(&shared, 0, 191500000);
  expect(plan.claim && !plan.release, test, "shared tuner stays with the other picture");
  expect(pip_tag_held_alone(&apart, 1) == 2, test, "window holds its own tuner");
  expect(!pip_tag_held_alone(&shared, 1), test, "shared window holds no tuner alone");
  expect(pip_window_zorder(1, 0) == 1 && pip_window_zorder(0, 0) == 0, test, "window on top");
  expect(pip_window_zorder(0, 1) == 1, test, "window on top after a swap");
}

static void test_ui_rules(void) {
  const char *test = "ui rules";
  expect(ui_pip_corner_turn(0, 1) == 1 && ui_pip_corner_turn(3, 1) == 0, test, "clockwise");
  expect(ui_pip_corner_turn(0, -1) == 3 && ui_pip_corner_turn(2, -1) == 1, test,
    "anticlockwise");
  expect(ui_pip_corner_checked(-1) == 1 && ui_pip_corner_checked(4) == 1, test,
    "missing corner is top right");
  expect(ui_pip_key_action(UI_KEY_OK, 0) == UI_PIP_ACTION_FOCUS, test, "OK focuses");
  expect(ui_pip_key_action(UI_KEY_GREEN, 0) == UI_PIP_ACTION_SWAP, test, "Green swaps");
  expect(ui_pip_key_action(UI_KEY_RIGHT, 0) == UI_PIP_ACTION_CORNER_CLOCKWISE, test, "right");
  expect(ui_pip_key_action(UI_KEY_LEFT, 0) == UI_PIP_ACTION_CORNER_ANTICLOCKWISE, test, "left");
  expect(ui_pip_key_action(UI_KEY_EXIT, 0) == UI_PIP_ACTION_CLOSE, test, "Exit closes");
  expect(ui_pip_key_action(UI_KEY_REWIND, 0) == UI_PIP_ACTION_PAUSE_MESSAGE, test, "rewind");
  expect(ui_pip_key_action(UI_KEY_UP, 0) == UI_PIP_ACTION_NONE, test, "Up changes channel");
  expect(ui_pip_key_action(UI_KEY_GREEN, 1) == UI_PIP_ACTION_SWAP, test,
    "Green swaps with the details panel open");
  expect(ui_pip_key_action(UI_KEY_OK, 1) == UI_PIP_ACTION_IGNORE &&
    ui_pip_key_action(UI_KEY_LEFT, 1) == UI_PIP_ACTION_IGNORE &&
    ui_pip_key_action(UI_KEY_RIGHT, 1) == UI_PIP_ACTION_IGNORE, test,
    "details panel blocks OK, Left and Right");
  expect(ui_pip_key_action(UI_KEY_EXIT, 1) == UI_PIP_ACTION_NONE, test,
    "details panel keeps Exit");
  expect(!ui_pip_marks_on_right(UI_PIP_TOP_LEFT) && !ui_pip_marks_on_right(UI_PIP_TOP_RIGHT) &&
    !ui_pip_marks_on_right(UI_PIP_BOTTOM_RIGHT), test, "sound icon at the left");
  expect(ui_pip_marks_on_right(UI_PIP_BOTTOM_LEFT), test,
    "sound icon at the right of a small picture at the bottom left");
  expect(ui_pip_step_past(5, 5, 2) && !ui_pip_step_past(5, 5, 5) && !ui_pip_step_past(4, 5, 2),
    test, "channel step passes the other picture");
}

int main(void) {
  test_window_rects();
  test_separate_windows();
  test_arrivals();
  test_calm();
  test_sizes();
  test_tuners();
  test_ui_rules();
  printf("%s\n", failures ? "PIP RULES TEST FAILED" : "PIP RULES TEST PASSED");
  return failures != 0;
}
