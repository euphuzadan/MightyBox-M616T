#include "game_hold.h"
#include "infrared_hold.h"
#include "key_dedupe.h"

#define SECOND_START_REPEAT_MS 80

static int key_known(enum ui_key key);
static int is_arrow(enum ui_key key);
static int in_second_start_window(int64_t after_ms);
static int same_press(const struct game_hold *hold, const struct game_held_key *held,
  const struct remote_signal *signal);
static int just_kept(const struct game_held_key *held, const struct remote_signal *signal);
static int64_t hold_ms_of(const struct game_hold *hold, const struct remote_signal *signal);
static int64_t kept_ms_of(const struct game_hold *hold, const struct remote_signal *signal,
  int64_t gap_ms);
static void learn_tv_release(struct game_hold *hold, const struct game_held_key *held,
  int64_t now_ms);
static int64_t extend(struct game_held_key *held, int64_t until_ms);

void game_hold_learn_remote(struct game_hold *hold, enum ui_key key,
  const struct remote_signal *signal) {
  const int64_t after_ms = signal->at_ms - hold->started_ms;
  const int same_key = key != UI_KEY_NONE && key == hold->started_key;
  if (!signal->repeated) {
    hold->second_start = same_key && in_second_start_window(after_ms);
    hold->started_key = key;
    hold->started_ms = signal->at_ms;
    return;
  }
  if (!same_key || after_ms >= INFRARED_FRAME_GAP_MS) return;
  hold->remote_falls_silent = hold->second_start && after_ms < SECOND_START_REPEAT_MS;
  hold->started_key = UI_KEY_NONE;
}

int64_t game_hold_press(struct game_hold *hold, enum ui_key key,
  const struct remote_signal *signal, int covers_silence) {
  if (!key_known(key)) return signal->at_ms;
  if (just_kept(&hold->keys[key], signal)) return hold->keys[key].until_ms;
  const int silent = covers_silence && signal->infrared && hold->remote_falls_silent &&
    is_arrow(key);
  const int64_t hold_ms = silent ? GAME_HOLD_SILENCE_MS : hold_ms_of(hold, signal);
  hold->keys[key] = (struct game_held_key){1, signal->releases,
    remote_code_is_tv_key(signal->code), signal->at_ms, signal->at_ms, signal->at_ms + hold_ms};
  return hold->keys[key].until_ms;
}

int64_t game_hold_keep(struct game_hold *hold, enum ui_key key,
  const struct remote_signal *signal) {
  if (!key_known(key) || !same_press(hold, &hold->keys[key], signal)) return 0;
  struct game_held_key *held = &hold->keys[key];
  const int64_t gap_ms = signal->at_ms - held->seen_ms;
  held->seen_ms = signal->at_ms;
  held->down = 1;
  if (signal->releases) held->releases = 1;
  return extend(held, signal->at_ms + kept_ms_of(hold, signal, gap_ms));
}

int64_t game_hold_release(struct game_hold *hold, enum ui_key key, int64_t now_ms) {
  if (!key_known(key) || !hold->keys[key].pressed_ms) return 0;
  struct game_held_key *held = &hold->keys[key];
  if (held->from_tv) learn_tv_release(hold, held, now_ms);
  const int64_t shortest_ms = held->pressed_ms + GAME_HOLD_SHORTEST_MS;
  held->until_ms = now_ms > shortest_ms ? now_ms : shortest_ms;
  held->pressed_ms = 0;
  return held->until_ms;
}

enum ui_key game_hold_end_other_arrow(struct game_hold *hold, enum ui_key key) {
  if (!is_arrow(key)) return UI_KEY_NONE;
  for (int other = UI_KEY_NONE + 1; other < UI_KEY_COUNT; other++) {
    if (other == (int)key || !is_arrow((enum ui_key)other) || !hold->keys[other].down) continue;
    hold->keys[other] = (struct game_held_key){0};
    return (enum ui_key)other;
  }
  return UI_KEY_NONE;
}

int game_hold_end_known(const struct game_hold *hold, enum ui_key key) {
  if (!game_hold_down(hold, key)) return 0;
  return hold->keys[key].releases || (hold->keys[key].from_tv && hold->tv_sends_release);
}

int game_hold_down(const struct game_hold *hold, enum ui_key key) {
  return key_known(key) && hold->keys[key].down;
}

enum ui_key game_hold_ended(struct game_hold *hold, int64_t now_ms) {
  for (int key = UI_KEY_NONE + 1; key < UI_KEY_COUNT; key++) {
    struct game_held_key *held = &hold->keys[key];
    if (!held->down || now_ms < held->until_ms) continue;
    held->down = 0;
    return (enum ui_key)key;
  }
  return UI_KEY_NONE;
}

enum ui_key game_hold_drop(struct game_hold *hold) {
  enum ui_key dropped = UI_KEY_NONE;
  for (int key = UI_KEY_NONE + 1; key < UI_KEY_COUNT && dropped == UI_KEY_NONE; key++) {
    if (hold->keys[key].down) dropped = (enum ui_key)key;
    hold->keys[key] = (struct game_held_key){0};
  }
  return dropped;
}

static int key_known(enum ui_key key) {
  return key > UI_KEY_NONE && key < UI_KEY_COUNT;
}

static int is_arrow(enum ui_key key) {
  return key == UI_KEY_UP || key == UI_KEY_DOWN || key == UI_KEY_LEFT || key == UI_KEY_RIGHT;
}

static int in_second_start_window(int64_t after_ms) {
  return after_ms >= INFRARED_SECOND_START_MS && after_ms <= INFRARED_SECOND_START_END_MS;
}

static int same_press(const struct game_hold *hold, const struct game_held_key *held,
  const struct remote_signal *signal) {
  if (!held->pressed_ms) return 0;
  const int64_t gap_ms = signal->at_ms - held->seen_ms;
  if (signal->repeated) return held->releases || gap_ms < INFRARED_HOLD_GAP_MS;
  if (signal->releases) return !held->releases && gap_ms < KEY_DEDUPE_WINDOW_MS;
  if (!signal->infrared) return 0;
  if (gap_ms < GAME_HOLD_INFRARED_MS) return 1;
  return hold->remote_falls_silent && held->down && held->seen_ms == held->pressed_ms &&
    in_second_start_window(gap_ms);
}

static int just_kept(const struct game_held_key *held, const struct remote_signal *signal) {
  return signal->repeated && held->down && held->seen_ms == signal->at_ms;
}

static int64_t hold_ms_of(const struct game_hold *hold, const struct remote_signal *signal) {
  if (signal->infrared) return GAME_HOLD_INFRARED_MS;
  if (!remote_code_is_tv_key(signal->code)) return GAME_HOLD_BLUETOOTH_MS;
  return hold->tv_sends_one_signal ? GAME_HOLD_TV_ONE_SIGNAL_MS : GAME_HOLD_TV_REMOTE_MS;
}

static int64_t kept_ms_of(const struct game_hold *hold, const struct remote_signal *signal,
  int64_t gap_ms) {
  if (!remote_code_is_tv_key(signal->code)) return hold_ms_of(hold, signal);
  if (hold->tv_sends_release) return GAME_HOLD_TV_REMOTE_MS;
  const int64_t usual_ms = gap_ms * 3 / 2;
  if (usual_ms < GAME_HOLD_TV_LEAST_MS) return GAME_HOLD_TV_LEAST_MS;
  return usual_ms < GAME_HOLD_TV_REMOTE_MS ? usual_ms : GAME_HOLD_TV_REMOTE_MS;
}

static void learn_tv_release(struct game_hold *hold, const struct game_held_key *held,
  int64_t now_ms) {
  hold->tv_sends_release = 1;
  if (held->seen_ms != held->pressed_ms) hold->tv_sends_one_signal = 0;
  else if (now_ms - held->seen_ms > GAME_HOLD_TV_REMOTE_MS) hold->tv_sends_one_signal = 1;
}

static int64_t extend(struct game_held_key *held, int64_t until_ms) {
  if (until_ms > held->until_ms) held->until_ms = until_ms;
  return held->until_ms;
}
