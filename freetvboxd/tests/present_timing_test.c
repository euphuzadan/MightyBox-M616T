#include <stdio.h>
#include <string.h>
#include "present_timing.h"

static int failures;

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static struct present_clock double_buffered_at(uint32_t since_vsync_us) {
  const struct present_clock clock = {
    .framebuffers = 2,
    .period_us = 20000,
    .since_vsync_us = since_vsync_us,
    .refresh = 100,
    .presented = 1,
    .last_present_refresh = 99,
    .blit_us = 4500,
  };
  return clock;
}

static void test_single_buffer(void) {
  const char *test = "single buffer";
  struct present_clock clock = double_buffered_at(18000);
  clock.framebuffers = 1;
  expect(!present_waits_for_refresh(&clock), test, "late blit goes now");
  clock.last_present_refresh = clock.refresh;
  expect(!present_waits_for_refresh(&clock), test, "second blit in a refresh goes now");
}

static void test_no_vsync(void) {
  const char *test = "no vsync";
  struct present_clock clock = double_buffered_at(18000);
  clock.period_us = 0;
  expect(!present_waits_for_refresh(&clock), test, "never waits without a vsync");
}

static void test_blit_finishes_before_flip(void) {
  const char *test = "blit before flip";
  struct present_clock clock = double_buffered_at(2000);
  expect(!present_waits_for_refresh(&clock), test, "early in the refresh");
  clock = double_buffered_at(12000);
  expect(!present_waits_for_refresh(&clock), test, "old 12 ms phase");
  clock = double_buffered_at(14500);
  expect(present_waits_for_refresh(&clock), test, "blit would end within the margin");
  clock = double_buffered_at(17000);
  expect(present_waits_for_refresh(&clock), test, "blit would cross the vsync");
  clock = double_buffered_at(2000);
  clock.blit_us = 19000;
  expect(present_waits_for_refresh(&clock), test, "slow blit");
}

static void test_one_present_per_refresh(void) {
  const char *test = "one present a refresh";
  struct present_clock clock = double_buffered_at(3000);
  clock.last_present_refresh = clock.refresh;
  expect(present_waits_for_refresh(&clock), test, "second present waits");
  clock.presented = 0;
  expect(!present_waits_for_refresh(&clock), test, "first present ever goes now");
}

static void test_60hz(void) {
  const char *test = "60 Hz";
  struct present_clock clock = double_buffered_at(10000);
  clock.period_us = 16667;
  expect(!present_waits_for_refresh(&clock), test, "fits");
  clock.since_vsync_us = 11000;
  expect(present_waits_for_refresh(&clock), test, "too late");
}

static void test_scene_follows_refresh(void) {
  const char *test = "scene follows refresh";
  expect(scene_follows_refresh("panel", 12000, 20000), test, "a panel frame that fits");
  expect(!scene_follows_refresh("panel", 19000, 20000), test, "a panel frame that is too slow");
  expect(!scene_follows_refresh("panel", 12000, 0), test, "a panel frame without a vsync");
  expect(scene_follows_refresh("game:snake", 19000, 20000), test, "every game frame");
  expect(scene_follows_refresh("cover-entrance", 19000, 20000), test, "the entrance of a cover");
  expect(scene_follows_refresh("cover", 5000, 20000), test, "the open cover");
  expect(!scene_follows_refresh(NULL, 5000, 20000), test, "not a still screen");
  expect(!scene_holds_lists("panel"), test, "the panel does not hold the lists");
}

static void test_framebuffers_in_use(void) {
  const char *test = "framebuffers in use";
  static int surfaces[5];
  struct framebuffer_set set = {
    .count = 2,
    .hd = {&surfaces[0], &surfaces[1]},
    .sd = {&surfaces[2], &surfaces[3]},
    .sd_display = &surfaces[4],
  };
  expect(framebuffers_in_use(&set) == 2, test, "all four buffers");
  set.sd[1] = 0;
  expect(framebuffers_in_use(&set) == 1, test, "missing SD buffer with an SD display");
  set.sd_display = 0;
  expect(framebuffers_in_use(&set) == 2, test, "missing SD buffer without an SD display");
  set.hd[1] = 0;
  expect(framebuffers_in_use(&set) == 1, test, "missing HD buffer");
  set.hd[1] = &surfaces[1];
  set.count = 1;
  expect(framebuffers_in_use(&set) == 1, test, "vendor count of one");
  const struct framebuffer_set empty = {0};
  expect(framebuffers_in_use(&empty) == 1, test, "no settop");
}

static void test_index_moved(void) {
  const char *test = "index moved";
  expect(framebuffer_index_moved(1, 0, 2), test, "0 to 1");
  expect(framebuffer_index_moved(0, 1, 2), test, "1 to 0");
  expect(!framebuffer_index_moved(1, 1, 2), test, "same index");
  expect(!framebuffer_index_moved(2, 1, 2), test, "index briefly equal to count");
  expect(!framebuffer_index_moved(-1, 1, 2), test, "negative index");
}

static void test_present_health(void) {
  const char *test = "present health";
  struct present_health health = {0};
  expect(!present_failed(0, 4500), test, "normal blit");
  expect(present_failed(-100, 4500), test, "vendor error");
  expect(present_failed(0, PRESENT_FAILED_BLIT_US + 1), test, "checkpoint timeout");
  expect(present_health_ok(&health, 1000), test, "no presents yet");
  present_health_note(&health, 1, 1000);
  expect(present_health_ok(&health, 3000), test, "short failure");
  present_health_note(&health, 1, 2000);
  expect(!present_health_ok(&health, 1000 + PRESENT_FAILING_MS), test, "failing for 3 s");
  present_health_note(&health, 0, 4500);
  expect(present_health_ok(&health, 9000), test, "recovered");
  present_health_note(&health, 1, 0);
  expect(!present_health_ok(&health, PRESENT_FAILING_MS + 5), test, "failure from clock zero");
  present_health_note(&health, 0, 10);
  present_health_note(&health, 1, UINT32_MAX - 1000);
  expect(present_health_ok(&health, 500), test, "short failure across clock wrap");
  expect(!present_health_ok(&health, 2500), test, "long failure across clock wrap");
}

static void test_ui_loop_state(void) {
  const char *test = "ui loop state";
  expect(!strcmp(ui_loop_state(0, 0, 999999), "off"), test, "UI off is never stalled");
  expect(!strcmp(ui_loop_state(1, 0, 999999), "starting"), test, "no loop pass yet");
  expect(!strcmp(ui_loop_state(1, 1000, 1000 + UI_LOOP_STALLED_MS - 1), "ok"), test,
    "a pass inside 60 s");
  expect(!strcmp(ui_loop_state(1, 1000, 1000 + UI_LOOP_STALLED_MS), "stalled"), test,
    "no pass for 60 s");
  expect(!strcmp(ui_loop_state(1, UINT32_MAX - 1000, 500), "ok"), test, "across clock wrap");
}

static void test_scene_holds_lists(void) {
  const char *test = "scene holds lists";
  expect(scene_holds_lists("intro"), test, "the intro holds list rebuilds");
  expect(scene_holds_lists("game:racer-sprites"), test, "a sprite board in play holds them");
  expect(scene_holds_lists("game:snake"), test, "an LVGL game in play holds them");
  expect(scene_holds_lists("emulator"), test, "an emulator game in play holds them");
  expect(!scene_holds_lists(NULL), test, "menus and paused games rebuild at once");
  expect(!scene_holds_lists("cover"), test, "a game cover rebuilds at once");
  expect(scene_holds_lists("cover-entrance"), test, "the entrance of a cover holds them");
  expect(!scene_holds_lists("screensaver"), test, "the screensaver rebuilds at once");
}

static void test_list_refresh_held(void) {
  const char *test = "list refresh held";
  const uint32_t now = 5000000;
  const struct list_hold_clock playing = {now, now - 1000, now - 1000};
  expect(list_refresh_held("game:racer-sprites", &playing), test, "a game with recent keys holds");
  expect(!list_refresh_held(NULL, &playing), test, "no game never holds");
  const struct list_hold_clock never_pressed = {now, 0, now - 1000};
  expect(!list_refresh_held("emulator", &never_pressed), test, "no key yet releases");
  const struct list_hold_clock idle = {now, now - LIST_HOLD_IDLE_MS, now - 1000};
  expect(!list_refresh_held("emulator", &idle), test, "an unattended game releases");
  const struct list_hold_clock nearly_idle = {now, now - LIST_HOLD_IDLE_MS + 1, now - 1000};
  expect(list_refresh_held("emulator", &nearly_idle), test, "keys just inside the window hold");
  const struct list_hold_clock overdue = {now, now - 1000, now - LIST_HOLD_LONGEST_MS};
  expect(!list_refresh_held("game:snake", &overdue), test, "a long hold releases once");
  const struct list_hold_clock wrapped = {500, UINT32_MAX - 1000, UINT32_MAX - 1000};
  expect(list_refresh_held("game:snake", &wrapped), test, "holds across clock wrap");
}

int main(void) {
  test_ui_loop_state();
  test_scene_holds_lists();
  test_list_refresh_held();
  test_scene_follows_refresh();
  test_framebuffers_in_use();
  test_index_moved();
  test_present_health();
  test_single_buffer();
  test_no_vsync();
  test_blit_finishes_before_flip();
  test_one_present_per_refresh();
  test_60hz();
  printf("%s\n", failures ? "PRESENT TIMING TEST FAILED" : "PRESENT TIMING TEST PASSED");
  return failures != 0;
}
