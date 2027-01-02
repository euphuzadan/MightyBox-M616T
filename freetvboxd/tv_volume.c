#include <stddef.h>
#include "cec_messages.h"
#include "tv_volume.h"

static void forget_device(struct tv_volume *volume, int device);
static void restart_turns(struct tv_volume *volume);
static enum volume_device device_of_turn(const struct tv_volume *volume, enum volume_order order);
static void give_up(struct tv_volume *volume, struct volume_press *press,
  enum volume_press_state outcome, int64_t now_ms);
static void move_turn(struct tv_volume *volume, enum volume_device from, int key, int64_t now_ms);
static void pass_on(struct tv_volume *volume, struct volume_press *press,
  enum volume_press_state outcome, int64_t now_ms);
static void note_taken(struct tv_volume *volume, struct volume_press *press);
static int refuse(struct tv_volume *volume, struct volume_press *press, int64_t now_ms);
static struct volume_press *unanswered_press(struct tv_volume *volume,
  enum volume_device device);
static struct volume_press *press_of(struct tv_volume *volume, unsigned id);
static struct volume_press *oldest(struct tv_volume *volume, enum volume_press_state state,
  enum volume_device device);
static int waits_to_go_out(const struct volume_press *press);
static int key_of(enum volume_order order);

uint8_t tv_volume_code(enum volume_order order) {
  if (order == VOLUME_ORDER_UP) return CEC_UI_VOLUME_UP;
  if (order == VOLUME_ORDER_DOWN) return CEC_UI_VOLUME_DOWN;
  return CEC_UI_MUTE;
}

unsigned tv_volume_press(struct tv_volume *volume, enum volume_order order, int box_first,
  int64_t now_ms) {
  tv_volume_pass_time(volume, now_ms);
  if (now_ms - volume->turn_ms > TV_VOLUME_TURN_MS) restart_turns(volume);
  volume->turn_ms = now_ms;
  const enum volume_device device = box_first && volume->box_can
    ? VOLUME_DEVICE_BOX
    : device_of_turn(volume, order);
  const unsigned id = ++volume->last_id;
  volume->presses[id % TV_VOLUME_PRESSES] = (struct volume_press){.id = id, .order = order,
    .device = device, .since_ms = now_ms,
    .state = device == VOLUME_DEVICE_BOX ? VOLUME_PRESS_FOR_BOX : VOLUME_PRESS_NEW};
  return id;
}

unsigned tv_volume_press_box_only(struct tv_volume *volume, enum volume_order order,
  int64_t now_ms) {
  const unsigned id = tv_volume_press(volume, order, 1, now_ms);
  if (!volume->box_can) press_of(volume, id)->state = VOLUME_PRESS_LOST;
  return id;
}

int tv_volume_take_new(struct tv_volume *volume, struct volume_press *out) {
  struct volume_press *press = NULL;
  for (int device = 0; device < VOLUME_DEVICE_BOX; device++) {
    struct volume_press *found = oldest(volume, VOLUME_PRESS_NEW, (enum volume_device)device);
    if (found && (!press || found->id < press->id)) press = found;
  }
  if (!press) return 0;
  press->state = VOLUME_PRESS_QUEUED;
  *out = *press;
  return 1;
}

int tv_volume_take_amplifier_question(struct tv_volume *volume) {
  const int wanted = volume->amplifier_wanted;
  volume->amplifier_wanted = 0;
  return wanted;
}

void tv_volume_note_no_room(struct tv_volume *volume, unsigned id) {
  struct volume_press *press = press_of(volume, id);
  if (press && waits_to_go_out(press)) press->state = VOLUME_PRESS_NO_ROOM;
}

void tv_volume_note_unreachable(struct tv_volume *volume, unsigned id, int64_t now_ms) {
  struct volume_press *press = press_of(volume, id);
  if (press && waits_to_go_out(press)) give_up(volume, press, VOLUME_PRESS_LOST, now_ms);
}

int tv_volume_note_sending(struct tv_volume *volume, enum volume_device device, uint8_t code,
  int64_t now_ms) {
  struct volume_press *due = NULL;
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    if (press->state != VOLUME_PRESS_QUEUED || press->device != device) continue;
    if (tv_volume_code(press->order) != code) continue;
    if (!due || press->id < due->id) due = press;
  }
  if (!due) return 0;
  due->state = VOLUME_PRESS_SENDING;
  due->since_ms = now_ms;
  return 1;
}

void tv_volume_note_sent(struct tv_volume *volume, enum volume_device device, int acknowledged,
  int64_t now_ms) {
  struct volume_press *press = oldest(volume, VOLUME_PRESS_SENDING, device);
  if (!press) return;
  if (!acknowledged) {
    give_up(volume, press, VOLUME_PRESS_LOST, now_ms);
    return;
  }
  press->state = VOLUME_PRESS_SENT;
  press->since_ms = now_ms;
}

int tv_volume_note_refusal(struct tv_volume *volume, enum volume_device device, int64_t now_ms) {
  volume->release_due_ms[device] = now_ms;
  tv_volume_pass_time(volume, now_ms);
  struct volume_press *press = unanswered_press(volume, device);
  if (!press) press = oldest(volume, VOLUME_PRESS_SENDING, device);
  if (!press) press = oldest(volume, VOLUME_PRESS_TAKEN, device);
  return refuse(volume, press, now_ms);
}

int tv_volume_note_release_refusal(struct tv_volume *volume, enum volume_device device,
  int64_t now_ms) {
  const int64_t due_ms = volume->release_due_ms[device];
  volume->release_due_ms[device] = 0;
  if (due_ms && now_ms - due_ms < TV_VOLUME_ANSWER_MS) return 0;
  tv_volume_pass_time(volume, now_ms);
  struct volume_press *press = unanswered_press(volume, device);
  if (!press) press = oldest(volume, VOLUME_PRESS_TAKEN, device);
  return refuse(volume, press, now_ms);
}

void tv_volume_note_amplifier(struct tv_volume *volume, int on) {
  if (on && !volume->amplifier_on) {
    restart_turns(volume);
    forget_device(volume, VOLUME_DEVICE_AMPLIFIER);
  }
  volume->amplifier_on = on;
}

void tv_volume_pass_time(struct tv_volume *volume, int64_t now_ms) {
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    const int64_t waited_ms = now_ms - press->since_ms;
    if (press->state == VOLUME_PRESS_SENT && waited_ms >= TV_VOLUME_ANSWER_MS) {
      note_taken(volume, press);
    }
    if (press->state == VOLUME_PRESS_TAKEN && waited_ms > TV_VOLUME_LATE_ANSWER_MS) {
      press->state = VOLUME_PRESS_EMPTY;
    }
    if (press->state == VOLUME_PRESS_SENDING && waited_ms >= TV_VOLUME_SENDING_MS) {
      give_up(volume, press, VOLUME_PRESS_LOST, now_ms);
    }
    if (waits_to_go_out(press) && waited_ms >= TV_VOLUME_QUEUED_MS) {
      if (volume->proved_by[press->device]) press->state = VOLUME_PRESS_LOST;
      else give_up(volume, press, VOLUME_PRESS_LOST, now_ms);
    }
  }
}

void tv_volume_keep_from_box(struct tv_volume *volume) {
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    press->not_for_box = 1;
    if (press->state == VOLUME_PRESS_FOR_BOX) press->state = VOLUME_PRESS_LOST;
  }
}

void tv_volume_let_box(struct tv_volume *volume, int can) {
  volume->box_can = can;
  if (can) return;
  restart_turns(volume);
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    if (press->state == VOLUME_PRESS_FOR_BOX) press->state = VOLUME_PRESS_LOST;
  }
}

enum volume_order tv_volume_take_box_order(struct tv_volume *volume) {
  struct volume_press *first = NULL;
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    const int open = waits_to_go_out(press) || press->state == VOLUME_PRESS_SENDING ||
      press->state == VOLUME_PRESS_SENT || press->state == VOLUME_PRESS_FOR_BOX;
    if (open && (!first || press->id < first->id)) first = press;
  }
  if (!first || first->state != VOLUME_PRESS_FOR_BOX) return VOLUME_ORDER_NONE;
  first->state = VOLUME_PRESS_DONE_BY_BOX;
  return first->order;
}

enum tv_volume_answer tv_volume_answer(const struct tv_volume *volume, unsigned id) {
  const struct volume_press *press = &volume->presses[id % TV_VOLUME_PRESSES];
  if (press->id != id) return TV_VOLUME_NOT_REFUSED;
  switch (press->state) {
    case VOLUME_PRESS_NEW:
    case VOLUME_PRESS_QUEUED:
    case VOLUME_PRESS_SENDING:
    case VOLUME_PRESS_SENT:
      return TV_VOLUME_WAITING;
    case VOLUME_PRESS_LOST:
      return TV_VOLUME_NOT_REACHED;
    case VOLUME_PRESS_NO_ROOM:
      return TV_VOLUME_NOT_QUEUED;
    case VOLUME_PRESS_REFUSED:
      return TV_VOLUME_REFUSED;
    case VOLUME_PRESS_FOR_BOX:
    case VOLUME_PRESS_DONE_BY_BOX:
      return TV_VOLUME_ON_BOX;
    case VOLUME_PRESS_EMPTY:
    case VOLUME_PRESS_TAKEN:
    default:
      return TV_VOLUME_NOT_REFUSED;
  }
}

int tv_volume_refused_lately(const struct tv_volume *volume, int64_t now_ms) {
  return volume->refused_ms && now_ms - volume->refused_ms < TV_VOLUME_RECENT_REFUSAL_MS;
}

void tv_volume_forget(struct tv_volume *volume) {
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    if (!waits_to_go_out(press)) continue;
    const int box_does_it = volume->box_can && !press->not_for_box &&
      !volume->proved_by[press->device];
    press->state = box_does_it ? VOLUME_PRESS_FOR_BOX : VOLUME_PRESS_LOST;
  }
  for (int device = 0; device < VOLUME_DEVICE_BOX; device++) forget_device(volume, device);
  restart_turns(volume);
}

static void forget_device(struct tv_volume *volume, int device) {
  volume->proved_by[device] = 0;
  volume->release_due_ms[device] = 0;
  for (int key = 0; key < TV_VOLUME_KEYS; key++) volume->key_taken[device][key] = 0;
}

static void restart_turns(struct tv_volume *volume) {
  for (int key = 0; key < TV_VOLUME_KEYS; key++) volume->turns[key] = VOLUME_DEVICE_AMPLIFIER;
}

static enum volume_device device_of_turn(const struct tv_volume *volume, enum volume_order order) {
  const enum volume_device turn = volume->turns[key_of(order)];
  return turn == VOLUME_DEVICE_AMPLIFIER && !volume->amplifier_on ? VOLUME_DEVICE_TV : turn;
}

static void give_up(struct tv_volume *volume, struct volume_press *press,
  enum volume_press_state outcome, int64_t now_ms) {
  const enum volume_device device = press->device;
  const unsigned proved_by = volume->proved_by[device];
  const int proved = proved_by && proved_by != press->id;
  volume->proved_by[device] = 0;
  if (outcome == VOLUME_PRESS_REFUSED) volume->key_taken[device][key_of(press->order)] = 0;
  if (proved && outcome == VOLUME_PRESS_LOST) {
    press->state = VOLUME_PRESS_LOST;
    return;
  }
  if (!proved && outcome == VOLUME_PRESS_LOST && device == VOLUME_DEVICE_AMPLIFIER) {
    volume->amplifier_on = 0;
  }
  for (int key = 0; !proved && key < TV_VOLUME_KEYS; key++) {
    if (outcome == VOLUME_PRESS_LOST || key == key_of(press->order)) {
      move_turn(volume, device, key, now_ms);
    }
  }
  pass_on(volume, press, outcome, now_ms);
}

static void move_turn(struct tv_volume *volume, enum volume_device from, int key,
  int64_t now_ms) {
  const enum volume_device next = (enum volume_device)(from + 1);
  if (next == VOLUME_DEVICE_BOX && !volume->amplifier_on) volume->amplifier_wanted = 1;
  if (next == VOLUME_DEVICE_BOX && !volume->box_can) return;
  if (volume->turns[key] < next) volume->turns[key] = next;
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    if (press->device != from || key_of(press->order) != key || !waits_to_go_out(press)) continue;
    pass_on(volume, press, VOLUME_PRESS_LOST, now_ms);
  }
}

static void pass_on(struct tv_volume *volume, struct volume_press *press,
  enum volume_press_state outcome, int64_t now_ms) {
  const int to_tv = press->device == VOLUME_DEVICE_AMPLIFIER &&
    volume->turns[key_of(press->order)] != VOLUME_DEVICE_BOX;
  press->since_ms = now_ms;
  if (to_tv) {
    press->device = VOLUME_DEVICE_TV;
    press->state = VOLUME_PRESS_NEW;
    return;
  }
  press->state = volume->box_can && !press->not_for_box ? VOLUME_PRESS_FOR_BOX : outcome;
  if (press->state == VOLUME_PRESS_REFUSED) volume->refused_ms = now_ms;
}

static void note_taken(struct tv_volume *volume, struct volume_press *press) {
  const int key = key_of(press->order);
  press->state = VOLUME_PRESS_TAKEN;
  volume->proved_by[press->device] = press->id;
  volume->key_taken[press->device][key] = 1;
  if (volume->turns[key] > press->device) volume->turns[key] = press->device;
}

static int refuse(struct tv_volume *volume, struct volume_press *press, int64_t now_ms) {
  if (press) give_up(volume, press, VOLUME_PRESS_REFUSED, now_ms);
  return press != NULL;
}

static struct volume_press *unanswered_press(struct tv_volume *volume,
  enum volume_device device) {
  struct volume_press *found = oldest(volume, VOLUME_PRESS_SENT, device);
  for (int i = 0; found && volume->proved_by[device] && i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    if (press->state != VOLUME_PRESS_SENT || press->device != device) continue;
    const int taken = volume->key_taken[device][key_of(press->order)];
    const int found_taken = volume->key_taken[device][key_of(found->order)];
    if (taken < found_taken || (taken == found_taken && press->id > found->id)) found = press;
  }
  return found;
}

static struct volume_press *press_of(struct tv_volume *volume, unsigned id) {
  struct volume_press *press = &volume->presses[id % TV_VOLUME_PRESSES];
  return press->id == id ? press : NULL;
}

static struct volume_press *oldest(struct tv_volume *volume, enum volume_press_state state,
  enum volume_device device) {
  struct volume_press *first = NULL;
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct volume_press *press = &volume->presses[i];
    if (press->state != state || press->device != device) continue;
    if (!first || press->id < first->id) first = press;
  }
  return first;
}

static int waits_to_go_out(const struct volume_press *press) {
  return press->state == VOLUME_PRESS_NEW || press->state == VOLUME_PRESS_QUEUED;
}

static int key_of(enum volume_order order) {
  return tv_volume_code(order) - CEC_UI_VOLUME_UP;
}
