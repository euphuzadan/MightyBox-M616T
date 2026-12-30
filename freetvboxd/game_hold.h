#ifndef FREETVBOX_GAME_HOLD_H
#define FREETVBOX_GAME_HOLD_H

#include <stdint.h>
#include "remote.h"
#include "ui.h"

#define GAME_HOLD_INFRARED_MS 160
#define GAME_HOLD_SILENCE_MS 760
#define GAME_HOLD_TV_REMOTE_MS 700
#define GAME_HOLD_TV_LEAST_MS 250
#define GAME_HOLD_TV_ONE_SIGNAL_MS 10000
#define GAME_HOLD_BLUETOOTH_MS 30000
#define GAME_HOLD_SHORTEST_MS 80

struct game_held_key {
  int down;
  int releases;
  int from_tv;
  int64_t pressed_ms;
  int64_t seen_ms;
  int64_t until_ms;
};

struct game_hold {
  struct game_held_key keys[UI_KEY_COUNT];
  enum ui_key started_key;
  int64_t started_ms;
  int second_start;
  int remote_falls_silent;
  int tv_sends_release;
  int tv_sends_one_signal;
};

void game_hold_learn_remote(struct game_hold *hold, enum ui_key key,
  const struct remote_signal *signal);
int64_t game_hold_press(struct game_hold *hold, enum ui_key key,
  const struct remote_signal *signal, int covers_silence);
int64_t game_hold_keep(struct game_hold *hold, enum ui_key key,
  const struct remote_signal *signal);
int64_t game_hold_release(struct game_hold *hold, enum ui_key key, int64_t now_ms);
enum ui_key game_hold_end_other_arrow(struct game_hold *hold, enum ui_key key);
int game_hold_end_known(const struct game_hold *hold, enum ui_key key);
int game_hold_down(const struct game_hold *hold, enum ui_key key);
enum ui_key game_hold_ended(struct game_hold *hold, int64_t now_ms);
enum ui_key game_hold_drop(struct game_hold *hold);

#endif
