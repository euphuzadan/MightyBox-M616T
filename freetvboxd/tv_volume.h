#ifndef FREETVBOX_TV_VOLUME_H
#define FREETVBOX_TV_VOLUME_H

#include <stdint.h>

#define TV_VOLUME_PRESSES 8
#define TV_VOLUME_ANSWER_MS 1000
#define TV_VOLUME_LATE_ANSWER_MS 3000
#define TV_VOLUME_UNSENT_MS 2000
#define TV_VOLUME_RECENT_REFUSAL_MS 2000

enum tv_volume_answer {
  TV_VOLUME_WAITING,
  TV_VOLUME_NOT_REFUSED,
  TV_VOLUME_REFUSED,
  TV_VOLUME_NOT_REACHED,
  TV_VOLUME_NOT_QUEUED,
};

enum tv_volume_state {
  TV_VOLUME_EMPTY,
  TV_VOLUME_QUEUED,
  TV_VOLUME_SENDING,
  TV_VOLUME_SENT,
  TV_VOLUME_LOST,
  TV_VOLUME_NO_ROOM,
  TV_VOLUME_ABORTED,
};

struct tv_volume_press {
  unsigned id;
  uint8_t code;
  enum tv_volume_state state;
  int64_t since_ms;
};

struct tv_volume {
  struct tv_volume_press presses[TV_VOLUME_PRESSES];
  unsigned last_id;
  int64_t refused_ms;
};

unsigned tv_volume_press(struct tv_volume *volume, uint8_t code, int64_t now_ms);
void tv_volume_drop(struct tv_volume *volume, unsigned id, enum tv_volume_state state);
void tv_volume_note_sending(struct tv_volume *volume, uint8_t code);
void tv_volume_note_sent(struct tv_volume *volume, int acknowledged, int64_t now_ms);
void tv_volume_note_abort(struct tv_volume *volume, int64_t now_ms);
enum tv_volume_answer tv_volume_answer(const struct tv_volume *volume, unsigned id,
  int64_t now_ms);
enum tv_volume_answer tv_volume_recent_answer(const struct tv_volume *volume, int64_t now_ms);

#endif
