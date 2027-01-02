#ifndef FREETVBOX_TV_VOLUME_H
#define FREETVBOX_TV_VOLUME_H

#include <stdint.h>

#define TV_VOLUME_PRESSES 16
#define TV_VOLUME_KEYS 3
#define TV_VOLUME_ANSWER_MS 1000
#define TV_VOLUME_LATE_ANSWER_MS 3000
#define TV_VOLUME_RECENT_REFUSAL_MS 2000
#define TV_VOLUME_SENDING_MS 2000
#define TV_VOLUME_QUEUED_MS 4000
#define TV_VOLUME_TURN_MS 30000

enum volume_order {
  VOLUME_ORDER_NONE,
  VOLUME_ORDER_UP,
  VOLUME_ORDER_DOWN,
  VOLUME_ORDER_MUTE,
  VOLUME_ORDER_UNMUTE,
};

enum volume_device {
  VOLUME_DEVICE_AMPLIFIER,
  VOLUME_DEVICE_TV,
  VOLUME_DEVICE_BOX,
};

enum tv_volume_answer {
  TV_VOLUME_WAITING,
  TV_VOLUME_NOT_REFUSED,
  TV_VOLUME_REFUSED,
  TV_VOLUME_NOT_REACHED,
  TV_VOLUME_NOT_QUEUED,
  TV_VOLUME_ON_BOX,
};

enum volume_press_state {
  VOLUME_PRESS_EMPTY,
  VOLUME_PRESS_NEW,
  VOLUME_PRESS_QUEUED,
  VOLUME_PRESS_SENDING,
  VOLUME_PRESS_SENT,
  VOLUME_PRESS_TAKEN,
  VOLUME_PRESS_LOST,
  VOLUME_PRESS_NO_ROOM,
  VOLUME_PRESS_REFUSED,
  VOLUME_PRESS_FOR_BOX,
  VOLUME_PRESS_DONE_BY_BOX,
};

struct volume_press {
  unsigned id;
  enum volume_order order;
  enum volume_device device;
  enum volume_press_state state;
  int64_t since_ms;
  int not_for_box;
};

struct tv_volume {
  struct volume_press presses[TV_VOLUME_PRESSES];
  unsigned last_id;
  int64_t refused_ms;
  int64_t release_due_ms[VOLUME_DEVICE_BOX];
  enum volume_device turns[TV_VOLUME_KEYS];
  int64_t turn_ms;
  unsigned proved_by[VOLUME_DEVICE_BOX];
  int key_taken[VOLUME_DEVICE_BOX][TV_VOLUME_KEYS];
  int amplifier_on;
  int amplifier_wanted;
  int box_can;
};

uint8_t tv_volume_code(enum volume_order order);
unsigned tv_volume_press(struct tv_volume *volume, enum volume_order order, int box_first,
  int64_t now_ms);
unsigned tv_volume_press_box_only(struct tv_volume *volume, enum volume_order order,
  int64_t now_ms);
int tv_volume_take_new(struct tv_volume *volume, struct volume_press *out);
int tv_volume_take_amplifier_question(struct tv_volume *volume);
void tv_volume_note_no_room(struct tv_volume *volume, unsigned id);
void tv_volume_note_unreachable(struct tv_volume *volume, unsigned id, int64_t now_ms);
int tv_volume_note_sending(struct tv_volume *volume, enum volume_device device, uint8_t code,
  int64_t now_ms);
void tv_volume_note_sent(struct tv_volume *volume, enum volume_device device, int acknowledged,
  int64_t now_ms);
int tv_volume_note_refusal(struct tv_volume *volume, enum volume_device device, int64_t now_ms);
int tv_volume_note_release_refusal(struct tv_volume *volume, enum volume_device device,
  int64_t now_ms);
void tv_volume_note_amplifier(struct tv_volume *volume, int on);
void tv_volume_pass_time(struct tv_volume *volume, int64_t now_ms);
void tv_volume_keep_from_box(struct tv_volume *volume);
void tv_volume_let_box(struct tv_volume *volume, int can);
enum volume_order tv_volume_take_box_order(struct tv_volume *volume);
enum tv_volume_answer tv_volume_answer(const struct tv_volume *volume, unsigned id);
int tv_volume_refused_lately(const struct tv_volume *volume, int64_t now_ms);
void tv_volume_forget(struct tv_volume *volume);

#endif
