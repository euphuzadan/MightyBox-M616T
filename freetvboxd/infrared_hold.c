#include "bt_keymap.h"
#include "infrared_hold.h"

static int may_be_second_start(const struct infrared_hold *hold, enum ui_key key,
  const struct remote_signal *signal);

int infrared_hold_accept(struct infrared_hold *hold, enum ui_key key,
  const struct remote_signal *signal) {
  if (may_be_second_start(hold, key, signal)) {
    hold->waits = 1;
    hold->waits_since_ms = signal->at_ms;
    hold->seen_ms = signal->at_ms;
    return 0;
  }
  const int64_t gap_ms = signal->at_ms - hold->seen_ms;
  const int64_t longest_gap_ms = signal->repeated ? INFRARED_HOLD_GAP_MS : INFRARED_FRAME_GAP_MS;
  const int new_start = signal->fresh || (hold->marked && !signal->repeated);
  const int held = !new_start && key != UI_KEY_NONE && key == hold->key && gap_ms < longest_gap_ms;
  if (!held) {
    *hold = (struct infrared_hold){.key = key, .pressed_ms = signal->at_ms,
      .seen_ms = signal->at_ms};
    return 1;
  }
  hold->waits = 0;
  hold->seen_ms = signal->at_ms;
  hold->held = 1;
  hold->marked |= signal->repeated;
  return bt_keymap_repeats(key) && signal->at_ms - hold->pressed_ms >= INFRARED_REPEAT_DELAY_MS;
}

enum ui_key infrared_hold_late_press(struct infrared_hold *hold, int64_t now_ms) {
  if (!hold->waits || now_ms - hold->waits_since_ms < INFRARED_SECOND_WAIT_MS) return UI_KEY_NONE;
  infrared_hold_press_now(hold);
  return hold->key;
}

void infrared_hold_press_now(struct infrared_hold *hold) {
  *hold = (struct infrared_hold){.key = hold->key, .pressed_ms = hold->waits_since_ms,
    .seen_ms = hold->waits_since_ms};
}

static int may_be_second_start(const struct infrared_hold *hold, enum ui_key key,
  const struct remote_signal *signal) {
  const int64_t after_ms = signal->at_ms - hold->pressed_ms;
  return !signal->repeated && !signal->fresh && key != UI_KEY_NONE && key == hold->key &&
    hold->seen_ms == hold->pressed_ms && after_ms >= INFRARED_SECOND_START_MS &&
    after_ms <= INFRARED_SECOND_START_END_MS;
}
