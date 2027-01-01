#include <stddef.h>
#include "tv_volume.h"

static struct tv_volume_press *oldest(struct tv_volume *volume, enum tv_volume_state state,
  int64_t from_ms);

unsigned tv_volume_press(struct tv_volume *volume, uint8_t code, int64_t now_ms) {
  const unsigned id = ++volume->last_id;
  volume->presses[id % TV_VOLUME_PRESSES] = (struct tv_volume_press){id, code, TV_VOLUME_QUEUED,
    now_ms};
  return id;
}

void tv_volume_drop(struct tv_volume *volume, unsigned id, enum tv_volume_state state) {
  struct tv_volume_press *press = &volume->presses[id % TV_VOLUME_PRESSES];
  if (press->id == id) press->state = state;
}

void tv_volume_note_sending(struct tv_volume *volume, uint8_t code) {
  struct tv_volume_press *press = oldest(volume, TV_VOLUME_QUEUED, INT64_MIN);
  if (press && press->code == code) press->state = TV_VOLUME_SENDING;
}

void tv_volume_note_sent(struct tv_volume *volume, int acknowledged, int64_t now_ms) {
  struct tv_volume_press *press = oldest(volume, TV_VOLUME_SENDING, INT64_MIN);
  if (!press) return;
  press->state = acknowledged ? TV_VOLUME_SENT : TV_VOLUME_LOST;
  press->since_ms = now_ms;
}

void tv_volume_note_abort(struct tv_volume *volume, int64_t now_ms) {
  volume->refused_ms = now_ms;
  struct tv_volume_press *press = oldest(volume, TV_VOLUME_SENT, now_ms - TV_VOLUME_ANSWER_MS);
  if (!press) press = oldest(volume, TV_VOLUME_SENDING, INT64_MIN);
  if (!press) press = oldest(volume, TV_VOLUME_SENT, now_ms - TV_VOLUME_LATE_ANSWER_MS);
  if (press) press->state = TV_VOLUME_ABORTED;
}

enum tv_volume_answer tv_volume_answer(const struct tv_volume *volume, unsigned id,
  int64_t now_ms) {
  const struct tv_volume_press *press = &volume->presses[id % TV_VOLUME_PRESSES];
  if (press->id != id) return TV_VOLUME_NOT_REFUSED;
  const int64_t waited_ms = now_ms - press->since_ms;
  switch (press->state) {
    case TV_VOLUME_QUEUED:
    case TV_VOLUME_SENDING:
      return waited_ms < TV_VOLUME_UNSENT_MS ? TV_VOLUME_WAITING : TV_VOLUME_NOT_REACHED;
    case TV_VOLUME_SENT:
      return waited_ms < TV_VOLUME_ANSWER_MS ? TV_VOLUME_WAITING : TV_VOLUME_NOT_REFUSED;
    case TV_VOLUME_LOST:
      return TV_VOLUME_NOT_REACHED;
    case TV_VOLUME_NO_ROOM:
      return TV_VOLUME_NOT_QUEUED;
    case TV_VOLUME_ABORTED:
      return TV_VOLUME_REFUSED;
    case TV_VOLUME_EMPTY:
    default:
      return TV_VOLUME_NOT_REFUSED;
  }
}

enum tv_volume_answer tv_volume_recent_answer(const struct tv_volume *volume, int64_t now_ms) {
  const int refused = volume->refused_ms &&
    now_ms - volume->refused_ms < TV_VOLUME_RECENT_REFUSAL_MS;
  return refused ? TV_VOLUME_REFUSED : tv_volume_answer(volume, volume->last_id, now_ms);
}

static struct tv_volume_press *oldest(struct tv_volume *volume, enum tv_volume_state state,
  int64_t from_ms) {
  struct tv_volume_press *first = NULL;
  for (int i = 0; i < TV_VOLUME_PRESSES; i++) {
    struct tv_volume_press *press = &volume->presses[i];
    if (press->state != state || press->since_ms < from_ms) continue;
    if (!first || press->id < first->id) first = press;
  }
  return first;
}
