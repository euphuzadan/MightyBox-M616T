#include "key_presses.h"
#include "remote_buttons.h"

struct key_press key_presses_hear(struct key_presses *presses, const struct remote_signal *signal) {
  struct key_press press = {.key = key_presses_key(signal),
    .source = key_presses_source(signal->code)};
  press.accepted = key_dedupe_accept(&presses->last, press.key, press.source, signal);
  if (!press.accepted || signal->still_down) return press;
  const int starts = !signal->infrared ||
    infrared_hold_accept(&presses->infrared, press.key, signal);
  const int held = remote_button_held(press.key, signal);
  press.starts = starts && !held;
  return press;
}

enum ui_key key_presses_key(const struct remote_signal *signal) {
  const enum ui_key key = remote_translate(signal->code);
  if (key != UI_KEY_NONE || !signal->infrared) return key;
  return remote_button_extra_key(signal->code);
}

enum key_source key_presses_source(uint32_t code) {
  if (remote_code_is_tv_key(code)) return KEY_SOURCE_TV_REMOTE;
  return remote_code_is_key(code) ? KEY_SOURCE_BLUETOOTH : KEY_SOURCE_INFRARED;
}
