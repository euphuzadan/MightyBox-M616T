#include <stdio.h>
#include <unistd.h>
#include "bt_keymap.h"
#include "cec_messages.h"
#include "key_presses.h"
#include "monotonic.h"
#include "remote_buttons.h"

#define NETFLIX_CODE 0xa0u
#define FETCH_RAW 0x10384664u
#define OTHER_RAW 0xbf40ff00u
#define TV_GUIDE_CODE 0x53
#define FRAME_MS 108
#define FRAMES_MAX 40

struct frame {
  int at_ms;
  int repeated;
};

static int failures;
static int64_t now_ms = 100000;
static struct key_presses presses;
static int press_count;
static char path[128];

static void test_fetch_remote(void);
static void test_silent_remote(void);
static void test_other_remote(void);
static void test_bluetooth(void);
static void test_tv_remote(void);
static void test_phone(void);
static void test_two_sources(void);
static void begin(void);
static void pass(int milliseconds);
static void hear(void);
static int no_capture(void);
static int infrared_presses(const struct frame *frames, int count);
static void other_remote_frames(int held_ms, int lost_every);
static void tv_key(struct cec_hold *hold);
static void expect(int seen, int wanted, const char *what);

int64_t monotonic_ms(void) {
  return now_ms;
}

int main(void) {
  snprintf(path, sizeof path, "build/tests/key-presses-%d.txt", (int)getpid());
  test_fetch_remote();
  test_silent_remote();
  test_other_remote();
  test_bluetooth();
  test_tv_remote();
  test_phone();
  test_two_sources();
  unlink(path);
  if (failures) return 1;
  printf("key presses: all passed\n");
  return 0;
}

static void test_fetch_remote(void) {
  static const struct frame quick[] = {{0, 0}, {108, 1}, {300, 0}, {408, 1}};
  static const struct frame half_a_second[] = {{0, 0}, {500, 0}};
  static const struct frame second_start[] = {{0, 0}, {713, 0}};
  static const struct frame a_second[] = {{0, 0}, {108, 1}, {1000, 0}, {1108, 1}};
  expect(infrared_presses(quick, 4), 2, "two presses in 0.3 s");
  expect(infrared_presses(half_a_second, 2), 2, "two presses in 0.5 s");
  expect(infrared_presses(second_start, 2), 2, "two presses with the gap of a second start");
  expect(infrared_presses(a_second, 4), 2, "two presses in 1 s");
  struct frame held[FRAMES_MAX];
  for (int i = 0; i < FRAMES_MAX; i++) held[i] = (struct frame){i * FRAME_MS, i > 0};
  expect(infrared_presses(held, 20), 1, "held for 2 s");
  expect(infrared_presses(held, FRAMES_MAX), 1, "held for 4 s");
}

static void test_silent_remote(void) {
  struct frame held[FRAMES_MAX] = {{0, 0}, {713, 0}};
  for (int i = 2; i < 16; i++) held[i] = (struct frame){766 + (i - 2) * FRAME_MS, 1};
  expect(infrared_presses(held, 16), 1, "held on the remote that falls silent");
}

static void test_other_remote(void) {
  begin();
  const int button = remote_button_learn(REMOTE_OTHER_TAG | (OTHER_RAW & 0x00ffffffu));
  expect(button, UI_BUTTON_EXTRA, "a button of another remote is learnt");
  other_remote_frames(2000, 0);
  expect(press_count, 1, "another remote held for 2 s");
  pass(300);
  other_remote_frames(2000, 5);
  expect(press_count, 2, "held with lost frames");
  pass(300);
  other_remote_frames(FRAME_MS, 0);
  pass(300);
  other_remote_frames(FRAME_MS, 0);
  expect(press_count, 4, "two quick presses on another remote");
}

static void test_bluetooth(void) {
  begin();
  for (int turn = 0; turn < 2; turn++) {
    remote_push_bluetooth_key(UI_KEY_NETFLIX, 0, REMOTE_NO_PAD);
    pass(80);
    remote_push_bluetooth_key(UI_KEY_NETFLIX, 1, REMOTE_NO_PAD);
    pass(120);
  }
  expect(press_count, 2, "two Bluetooth presses in 0.2 s");
  begin();
  for (int at = 0; at < 2000; at += 100) {
    remote_push_bluetooth_key(UI_KEY_NETFLIX, 0, REMOTE_NO_PAD);
    pass(100);
  }
  remote_push_bluetooth_key(UI_KEY_NETFLIX, 1, REMOTE_NO_PAD);
  pass(100);
  expect(press_count, 1, "a Bluetooth button held for 2 s");
  remote_push_bluetooth_key(UI_KEY_NETFLIX, 0, REMOTE_NO_PAD);
  pass(100);
  expect(press_count, 2, "a Bluetooth press after it");
}

static void test_tv_remote(void) {
  struct cec_hold hold = {0};
  begin();
  for (int at = 0; at < 2000; at += 200) {
    tv_key(&hold);
    pass(200);
  }
  expect(press_count, 1, "a button of the TV remote held for 2 s");
  for (int turn = 0; turn < 2; turn++) {
    remote_push_tv_release(hold.key);
    cec_hold_release(&hold);
    pass(100);
    tv_key(&hold);
    pass(100);
  }
  expect(press_count, 3, "two quick presses on the TV remote");
}

static void test_phone(void) {
  begin();
  remote_push_pad_code(NETFLIX_CODE, 0);
  for (int at = 0; at < 2000; at += 250) {
    pass(250);
    remote_push_pad_code(NETFLIX_CODE, 1);
  }
  pass(200);
  expect(press_count, 1, "a phone button held for 2 s");
  remote_push_pad_code(NETFLIX_CODE, 0);
  pass(100);
  remote_push_pad_code(NETFLIX_CODE, 0);
  pass(100);
  expect(press_count, 3, "two quick taps on a phone button");
  pass(300);
  remote_push_code(NETFLIX_CODE);
  pass(300);
  remote_push_code(NETFLIX_CODE);
  pass(300);
  expect(press_count, 5, "two clicks in the web app");
}

static void test_two_sources(void) {
  begin();
  remote_push_input(NETFLIX_CODE, FETCH_RAW, 0);
  pass(60);
  remote_push_bluetooth_key(UI_KEY_NETFLIX, 0, REMOTE_NO_PAD);
  pass(60);
  remote_push_bluetooth_key(UI_KEY_NETFLIX, 1, REMOTE_NO_PAD);
  pass(300);
  expect(press_count, 1, "one press that arrives by infrared and Bluetooth");
}

static void begin(void) {
  pass(5000);
  unlink(path);
  remote_buttons_load(path);
  presses = (struct key_presses){0};
  press_count = 0;
}

static void pass(int milliseconds) {
  hear();
  for (int gone = 0; gone < milliseconds; gone += 10) {
    now_ms += 10;
    hear();
  }
}

static void hear(void) {
  struct remote_signal signal;
  while (remote_pop_button(&signal, no_capture)) {
    if (remote_code_is_release(signal.code)) continue;
    press_count += key_presses_hear(&presses, &signal).starts;
  }
  press_count += infrared_hold_late_press(&presses.infrared, now_ms) != UI_KEY_NONE;
}

static int no_capture(void) {
  return 0;
}

static int infrared_presses(const struct frame *frames, int count) {
  begin();
  for (int i = 0; i < count; i++) {
    pass(i ? frames[i].at_ms - frames[i - 1].at_ms : 0);
    remote_push_input(NETFLIX_CODE, FETCH_RAW, frames[i].repeated);
  }
  pass(500);
  return press_count;
}

static void other_remote_frames(int held_ms, int lost_every) {
  for (int i = 0; i * FRAME_MS <= held_ms; i++) {
    if (!lost_every || i % lost_every != lost_every - 1) remote_push_other_remote(OTHER_RAW);
    pass(FRAME_MS);
  }
}

static void tv_key(struct cec_hold *hold) {
  const enum ui_key key = cec_hold_press(hold, TV_GUIDE_CODE, now_ms);
  if (key != UI_KEY_NONE) remote_push_tv_key(key, hold->pressed_ms != now_ms);
  else remote_push_tv_still_down(hold->key);
}

static void expect(int seen, int wanted, const char *what) {
  if (seen == wanted) return;
  failures++;
  printf("FAIL: key presses: %s: %d, not %d\n", what, seen, wanted);
}
