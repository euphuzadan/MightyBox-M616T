#include "ui_internal.h"

#define KEY_GUARD_MS 500

static int always_acts(enum ui_key key);
static int message_holds_keys(void);

int ui_message_holds_key(enum ui_key key) {
  return !always_acts(key) && message_holds_keys();
}

int ui_key_guard_running(uint32_t shown_at) {
  return lv_tick_elaps(shown_at) < KEY_GUARD_MS;
}

static int always_acts(enum ui_key key) {
  return key == UI_KEY_POWER || key == UI_KEY_VOLUME_UP || key == UI_KEY_VOLUME_DOWN ||
    key == UI_KEY_MUTE;
}

static int message_holds_keys(void) {
  return ui_notice_holds_keys() || ui_clash_prompt_holds_keys() ||
    ui_live_clash_holds_keys() || ui_update_prompt_holds_keys() || ui_pair_holds_keys() ||
    ui_up_next_holds_keys() || ui_resolution_confirm_holds_keys();
}
