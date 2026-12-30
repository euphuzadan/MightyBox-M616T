#ifndef FREETVBOX_INFRARED_HOLD_H
#define FREETVBOX_INFRARED_HOLD_H

#include <stdint.h>
#include "remote.h"
#include "ui.h"

#define INFRARED_REPEAT_DELAY_MS 500
#define INFRARED_FRAME_GAP_MS 130
#define INFRARED_HOLD_GAP_MS 1000
#define INFRARED_SECOND_START_MS 690
#define INFRARED_SECOND_START_END_MS 740
#define INFRARED_SECOND_WAIT_MS 90

struct infrared_hold {
  enum ui_key key;
  int64_t pressed_ms;
  int64_t seen_ms;
  int64_t waits_since_ms;
  int held;
  int marked;
  int waits;
};

int infrared_hold_accept(struct infrared_hold *hold, enum ui_key key,
  const struct remote_signal *signal);
void infrared_hold_press_now(struct infrared_hold *hold);
enum ui_key infrared_hold_late_press(struct infrared_hold *hold, int64_t now_ms);

#endif
