#include <stdio.h>
#include "infrared_hold.h"

#define FRAME_MS 108

static int failures;

static int presses_of(enum ui_key key, int64_t from_ms, int64_t held_ms, int marked);
static int tap(struct infrared_hold *hold, enum ui_key key, int64_t at_ms, int repeated);
static int recorded_presses(enum ui_key key, const int *at_ms, int count, int first_repeat);
static int lane_changes(const struct remote_signal *signals, int count);
static void expect(int condition, const char *what);

int main(void) {
  for (int marked = 0; marked <= 1; marked++) {
    expect(presses_of(UI_KEY_DOWN, 1000, 0, marked) == 1, "a short tap is one press");
    expect(presses_of(UI_KEY_DOWN, 1000, 2 * FRAME_MS, marked) == 1, "a normal press is one press");
    expect(presses_of(UI_KEY_DOWN, 1000, 4 * FRAME_MS, marked) == 1, "a slow press is one press");
    expect(presses_of(UI_KEY_DOWN, 1000, 10 * FRAME_MS, marked) == 7,
      "a held arrow repeats after half a second");
    expect(presses_of(UI_KEY_OK, 1000, 30 * FRAME_MS, marked) == 1, "a held OK is one press");
    expect(presses_of(UI_KEY_POWER, 1000, 40 * FRAME_MS, marked) == 1,
      "a held Power is one press, also after two seconds");
    expect(presses_of(UI_KEY_DIGIT_1, 1000, 10 * FRAME_MS, marked) == 1, "a held digit is one press");
    expect(presses_of(UI_KEY_DOWN, 3000000000LL, 2 * FRAME_MS, marked) == 1,
      "a normal press after weeks of uptime");
  }
  static const int owner_hold[] = {64072, 64785, 64838, 64946, 65054, 65162, 65270, 65378, 65486,
    65594, 65702, 65810, 65918, 66026};
  static const int owner_taps[] = {82654, 82811, 82979};
  static const int paced_taps[] = {82654, 82654 + 713, 82654 + 2 * 713};
  expect(recorded_presses(UI_KEY_OK, owner_hold, 14, 2) == 1,
    "a held OK of the remote with a mic button is one press");
  expect(recorded_presses(UI_KEY_DOWN, owner_hold, 14, 2) == 13,
    "a held arrow of that remote scrolls from its second start");
  expect(recorded_presses(UI_KEY_OK, owner_taps, 3, 3) == 3, "three quick taps are three presses");
  expect(recorded_presses(UI_KEY_OK, paced_taps, 3, 3) == 3,
    "taps with the gap of a second start are all counted");
  struct infrared_hold hold = {0};
  expect(tap(&hold, UI_KEY_OK, 1000, 0), "a first tap");
  expect(tap(&hold, UI_KEY_OK, 1200, 0), "a quick second tap counts");
  expect(hold.held == 0, "and is not a held button");
  expect(tap(&hold, UI_KEY_BACK, 1250, 0), "another button counts at once");
  expect(!tap(&hold, UI_KEY_BACK, 1358, 1), "the first repeat signal does not");
  expect(hold.held == 1, "and is a held button");
  expect(tap(&hold, UI_KEY_BACK, 9000, 1), "a repeat signal much later is a press that was missed");
  expect(tap(&hold, UI_KEY_NONE, 9050, 1), "an unknown button is left to the caller");
  static const struct remote_signal long_tap_then_tap[] = {{.at_ms = 1000},
    {.at_ms = 1108, .repeated = 1}, {.at_ms = 1190}};
  expect(lane_changes(long_tap_then_tap, 3) == 2,
    "a new start right after a repeat signal is a new press");
  static const struct remote_signal marked_hold[] = {{.at_ms = 1000}, {.at_ms = 1108, .repeated = 1},
    {.at_ms = 1216, .repeated = 1}, {.at_ms = 1324, .repeated = 1}, {.at_ms = 1432, .repeated = 1},
    {.at_ms = 1540, .repeated = 1}, {.at_ms = 1648, .repeated = 1}, {.at_ms = 1756, .repeated = 1}};
  expect(lane_changes(marked_hold, 8) == 1, "a held arrow gives one press that is not held");
  static const struct remote_signal unmarked_hold[] = {{.at_ms = 1000}, {.at_ms = 1108},
    {.at_ms = 1216}, {.at_ms = 1324}, {.at_ms = 1432}, {.at_ms = 1540}, {.at_ms = 1648}};
  expect(lane_changes(unmarked_hold, 7) == 1, "also when the frames carry no repeat mark");
  static const struct remote_signal silent_hold[] = {{.at_ms = 1000}, {.at_ms = 1713},
    {.at_ms = 1766, .repeated = 1}, {.at_ms = 1874, .repeated = 1}, {.at_ms = 1982, .repeated = 1}};
  expect(lane_changes(silent_hold, 5) == 1, "also from the remote that falls silent");
  static const struct remote_signal owner_double_tap[] = {{.at_ms = 1000}, {.at_ms = 1157},
    {.at_ms = 1325}};
  expect(lane_changes(owner_double_tap, 3) == 3, "three quick taps are three presses that are not held");
  static const struct remote_signal pad_taps[] = {{.at_ms = 1000, .fresh = 1},
    {.at_ms = 1090, .fresh = 1}, {.at_ms = 1800, .fresh = 1}};
  expect(lane_changes(pad_taps, 3) == 3, "each tap of the phone game pad counts");
  static const struct remote_signal pad_hold[] = {{.at_ms = 1000, .fresh = 1},
    {.at_ms = 1100, .repeated = 1}, {.at_ms = 1340, .repeated = 1}, {.at_ms = 1400, .repeated = 1},
    {.at_ms = 1590, .repeated = 1}, {.at_ms = 1700, .repeated = 1}};
  expect(lane_changes(pad_hold, 6) == 1, "a held phone button is one press, also with uneven gaps");
  if (failures) return 1;
  printf("infrared hold: all passed\n");
  return 0;
}

static int presses_of(enum ui_key key, int64_t from_ms, int64_t held_ms, int marked) {
  struct infrared_hold hold = {0};
  int presses = 0;
  for (int64_t at = 0; at <= held_ms; at += FRAME_MS) {
    presses += tap(&hold, key, from_ms + at, marked && at > 0);
  }
  return presses;
}

static int recorded_presses(enum ui_key key, const int *at_ms, int count, int first_repeat) {
  struct infrared_hold hold = {0};
  int presses = 0;
  int next = 0;
  for (int64_t now = at_ms[0]; now < at_ms[count - 1] + 500; now++) {
    if (next < count && at_ms[next] == now) {
      presses += tap(&hold, key, now, next >= first_repeat);
      next++;
    }
    presses += infrared_hold_late_press(&hold, now) == key;
  }
  return presses;
}

static int lane_changes(const struct remote_signal *signals, int count) {
  struct infrared_hold hold = {0};
  int changes = 0;
  int next = 0;
  for (int64_t now = signals[0].at_ms; now < signals[count - 1].at_ms + 500; now++) {
    if (next < count && signals[next].at_ms == now) {
      changes += infrared_hold_accept(&hold, UI_KEY_LEFT, &signals[next]) && !hold.held;
      next++;
    }
    changes += infrared_hold_late_press(&hold, now) == UI_KEY_LEFT;
  }
  return changes;
}

static int tap(struct infrared_hold *hold, enum ui_key key, int64_t at_ms, int repeated) {
  const struct remote_signal signal = {.infrared = 1, .repeated = repeated, .at_ms = at_ms};
  return infrared_hold_accept(hold, key, &signal);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
