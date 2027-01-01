#include "button_capture.h"
#include "remote_buttons.h"

#define WAIT_MS (BUTTON_CAPTURE_SECONDS * 1000)

static int active;
static int64_t started_ms;
static int64_t waiting_since_ms;
static enum ui_key key_in_use;

static struct button_capture_result learn(const struct button_press *press);

void button_capture_start(int64_t now_ms) {
  active = !remote_buttons_full();
  started_ms = now_ms;
  waiting_since_ms = now_ms;
  key_in_use = UI_KEY_NONE;
}

void button_capture_stop(void) {
  active = 0;
}

int button_capture_active(void) {
  return active;
}

int button_capture_seconds_left(int64_t now_ms) {
  const int64_t left_ms = WAIT_MS - (now_ms - waiting_since_ms);
  return left_ms > 0 ? (int)((left_ms + 999) / 1000) : 0;
}

enum ui_key button_capture_key_in_use(void) {
  return key_in_use;
}

struct button_capture_result button_capture_take(const struct button_press *press) {
  const struct button_capture_result ignored = {BUTTON_CAPTURE_IGNORED, REMOTE_BUTTON_NONE};
  if (!active || press->repeated) return ignored;
  if (press->key == UI_KEY_BACK || press->key == UI_KEY_EXIT) {
    active = 0;
    return (struct button_capture_result){BUTTON_CAPTURE_CANCELLED, REMOTE_BUTTON_NONE};
  }
  if (press->at_ms - started_ms < BUTTON_CAPTURE_SETTLE_MS) return ignored;
  if (press->key != UI_KEY_NONE) {
    key_in_use = press->key;
    waiting_since_ms = press->at_ms;
    return (struct button_capture_result){BUTTON_CAPTURE_IN_USE, REMOTE_BUTTON_NONE};
  }
  if (!press->infrared || !remote_button_code_usable(press->code)) return ignored;
  return learn(press);
}

static struct button_capture_result learn(const struct button_press *press) {
  active = 0;
  const int button = remote_button_learn(press->code);
  if (button == REMOTE_BUTTON_NONE) {
    return (struct button_capture_result){BUTTON_CAPTURE_FAILED, button};
  }
  remote_button_wait_for_end(remote_button_extra_key(press->code), press->at_ms);
  return (struct button_capture_result){BUTTON_CAPTURE_LEARNT, button};
}
