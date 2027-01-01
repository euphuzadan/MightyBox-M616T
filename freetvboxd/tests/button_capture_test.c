#include <stdio.h>
#include <unistd.h>
#include "button_capture.h"
#include "remote.h"
#include "remote_buttons.h"

#define SPARE 0xd000
#define START_MS 50000
#define SETTLED_MS (START_MS + BUTTON_CAPTURE_SETTLE_MS)

static int failures;
static char path[256];

static void test_learns_a_spare_button(void);
static void test_button_in_use(void);
static void test_leaves_with_back_and_exit(void);
static void test_ignores_everything_else(void);
static void test_time_runs_out(void);
static void test_no_room(void);
static void start_empty(void);
static enum button_capture_step take(struct button_press press);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/button-capture-%d.txt", (int)getpid());
  test_learns_a_spare_button();
  test_button_in_use();
  test_leaves_with_back_and_exit();
  test_ignores_everything_else();
  test_time_runs_out();
  test_no_room();
  unlink(path);
  if (failures) {
    fprintf(stderr, "button_capture_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("button_capture_test: ok\n");
  return 0;
}

static void test_learns_a_spare_button(void) {
  const char *test = "learn";
  start_empty();
  const struct button_capture_result result = button_capture_take(
    &(struct button_press){.code = SPARE, .infrared = 1, .at_ms = SETTLED_MS});
  expect(result.step == BUTTON_CAPTURE_LEARNT && result.button == UI_BUTTON_EXTRA, test,
    "a spare button is learnt");
  expect(!button_capture_active(), test, "the capture ends");
  expect(remote_button_held(UI_KEY_EXTRA_1, &(struct remote_signal){.infrared = 1,
    .at_ms = SETTLED_MS + 713}), test,
    "the rest of the same press does not open its place");
  start_empty();
  expect(take((struct button_press){.code = REMOTE_OTHER_TAG | 0x15bf00, .infrared = 1,
    .at_ms = SETTLED_MS}) == BUTTON_CAPTURE_LEARNT, test, "another remote is learnt");
}

static void test_button_in_use(void) {
  const char *test = "in use";
  start_empty();
  const int64_t late_ms = START_MS + 9000;
  expect(take((struct button_press){.code = 0xe0, .key = UI_KEY_GUIDE, .infrared = 1,
    .at_ms = late_ms}) == BUTTON_CAPTURE_IN_USE, test, "Guide is in use");
  expect(button_capture_key_in_use() == UI_KEY_GUIDE, test, "the key is named");
  expect(button_capture_seconds_left(late_ms) == BUTTON_CAPTURE_SECONDS, test,
    "the wait starts again");
  expect(take((struct button_press){.code = 0xd700, .key = UI_KEY_EXTRA_1, .infrared = 1,
    .at_ms = late_ms}) == BUTTON_CAPTURE_IN_USE, test, "a learnt button is in use");
  expect(!remote_button_available(UI_BUTTON_EXTRA) && button_capture_active(), test,
    "nothing is learnt and the capture goes on");
}

static void test_leaves_with_back_and_exit(void) {
  const char *test = "leave";
  start_empty();
  expect(take((struct button_press){.key = UI_KEY_EXIT, .at_ms = START_MS + 5}) ==
    BUTTON_CAPTURE_CANCELLED && !button_capture_active(), test, "Exit leaves at once");
  start_empty();
  expect(take((struct button_press){.key = UI_KEY_BACK, .infrared = 1, .at_ms = SETTLED_MS}) ==
    BUTTON_CAPTURE_CANCELLED && !button_capture_active(), test, "Back leaves");
}

static void test_ignores_everything_else(void) {
  const char *test = "ignore";
  start_empty();
  const struct button_press ignored[] = {
    {.code = 0xc700, .key = UI_KEY_YELLOW, .infrared = 1, .at_ms = START_MS + 200},
    {.code = 0xc700, .key = UI_KEY_YELLOW, .infrared = 1, .repeated = 1, .at_ms = SETTLED_MS},
    {.code = SPARE, .infrared = 1, .repeated = 1, .at_ms = SETTLED_MS},
    {.code = 0x2f, .at_ms = SETTLED_MS},
    {.code = 0, .infrared = 1, .at_ms = SETTLED_MS},
    {.code = 0xffff, .infrared = 1, .at_ms = SETTLED_MS},
  };
  for (size_t i = 0; i < sizeof ignored / sizeof ignored[0]; i++) {
    expect(take(ignored[i]) == BUTTON_CAPTURE_IGNORED, test, "the signal is ignored");
  }
  expect(button_capture_active() && button_capture_key_in_use() == UI_KEY_NONE, test,
    "the capture goes on");
  expect(button_capture_seconds_left(SETTLED_MS) == BUTTON_CAPTURE_SECONDS - 1, test,
    "an ignored signal does not restart the wait");
}

static void test_time_runs_out(void) {
  const char *test = "time";
  start_empty();
  expect(button_capture_seconds_left(START_MS) == BUTTON_CAPTURE_SECONDS, test, "full at first");
  expect(button_capture_seconds_left(START_MS + 9999) == 1, test, "one second at the end");
  expect(button_capture_seconds_left(START_MS + 10000) == 0, test, "then none");
  button_capture_stop();
  expect(take((struct button_press){.code = SPARE, .infrared = 1, .at_ms = SETTLED_MS}) ==
    BUTTON_CAPTURE_IGNORED, test, "a late press is not learnt");
}

static void test_no_room(void) {
  const char *test = "no room";
  start_empty();
  for (uint32_t i = 0; i < UI_EXTRA_BUTTON_LIMIT; i++) remote_button_learn(0x5000 + i);
  button_capture_start(START_MS);
  expect(!button_capture_active(), test, "the capture does not start");
}

static void start_empty(void) {
  unlink(path);
  remote_buttons_load(path);
  button_capture_start(START_MS);
}

static enum button_capture_step take(struct button_press press) {
  return button_capture_take(&press).step;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "button_capture_test %s: %s\n", test, what);
}
