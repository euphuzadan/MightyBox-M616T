#include <string.h>
#include "bt_keymap.h"

#define KEYBOARD_FIRST_KEY 3
#define KEYBOARD_ERROR_ROLL_OVER 0x01

struct usage_key {
  uint16_t page;
  uint16_t usage;
  enum ui_key key;
};

static const struct usage_key usage_keys[] = {
  {BT_USAGE_PAGE_CONSUMER, 0x0041, UI_KEY_OK},
  {BT_USAGE_PAGE_CONSUMER, 0x0042, UI_KEY_UP},
  {BT_USAGE_PAGE_CONSUMER, 0x0043, UI_KEY_DOWN},
  {BT_USAGE_PAGE_CONSUMER, 0x0044, UI_KEY_LEFT},
  {BT_USAGE_PAGE_CONSUMER, 0x0045, UI_KEY_RIGHT},
  {BT_USAGE_PAGE_CONSUMER, 0x0224, UI_KEY_BACK},
  {BT_USAGE_PAGE_CONSUMER, 0x0094, UI_KEY_EXIT},
  {BT_USAGE_PAGE_CONSUMER, 0x0040, UI_KEY_MENU},
  {BT_USAGE_PAGE_CONSUMER, 0x0223, UI_KEY_MENU},
  {BT_USAGE_PAGE_CONSUMER, 0x0069, UI_KEY_RED},
  {BT_USAGE_PAGE_CONSUMER, 0x006a, UI_KEY_GREEN},
  {BT_USAGE_PAGE_CONSUMER, 0x006b, UI_KEY_BLUE},
  {BT_USAGE_PAGE_CONSUMER, 0x006c, UI_KEY_YELLOW},
  {BT_USAGE_PAGE_CONSUMER, 0x008d, UI_KEY_GUIDE},
  {BT_USAGE_PAGE_CONSUMER, 0x0060, UI_KEY_INFO},
  {BT_USAGE_PAGE_CONSUMER, 0x01bd, UI_KEY_INFO},
  {BT_USAGE_PAGE_CONSUMER, 0x0061, UI_KEY_TEXT},
  {BT_USAGE_PAGE_CONSUMER, 0x00cd, UI_KEY_PLAY_PAUSE},
  {BT_USAGE_PAGE_CONSUMER, 0x00b0, UI_KEY_PLAY_PAUSE},
  {BT_USAGE_PAGE_CONSUMER, 0x00b1, UI_KEY_PLAY_PAUSE},
  {BT_USAGE_PAGE_CONSUMER, 0x00b7, UI_KEY_STOP},
  {BT_USAGE_PAGE_CONSUMER, 0x00b4, UI_KEY_REWIND},
  {BT_USAGE_PAGE_CONSUMER, 0x00b3, UI_KEY_FAST_FORWARD},
  {BT_USAGE_PAGE_CONSUMER, 0x00b2, UI_KEY_RECORD},
  {BT_USAGE_PAGE_CONSUMER, 0x009c, UI_KEY_CHANNEL_UP},
  {BT_USAGE_PAGE_CONSUMER, 0x009d, UI_KEY_CHANNEL_DOWN},
  {BT_USAGE_PAGE_CONSUMER, 0x00e9, UI_KEY_VOLUME_UP},
  {BT_USAGE_PAGE_CONSUMER, 0x00ea, UI_KEY_VOLUME_DOWN},
  {BT_USAGE_PAGE_CONSUMER, 0x00e2, UI_KEY_MUTE},
  {BT_USAGE_PAGE_CONSUMER, 0x0030, UI_KEY_POWER},
  {BT_USAGE_PAGE_CONSUMER, 0x00cf, UI_KEY_MIC},
  {BT_USAGE_PAGE_CONSUMER, 0x0221, UI_KEY_MIC},
  {BT_USAGE_PAGE_KEYBOARD, 0x71, UI_KEY_TEXT},
  {BT_USAGE_PAGE_KEYBOARD, 0x1e, UI_KEY_DIGIT_1},
  {BT_USAGE_PAGE_KEYBOARD, 0x1f, UI_KEY_DIGIT_2},
  {BT_USAGE_PAGE_KEYBOARD, 0x20, UI_KEY_DIGIT_3},
  {BT_USAGE_PAGE_KEYBOARD, 0x21, UI_KEY_DIGIT_4},
  {BT_USAGE_PAGE_KEYBOARD, 0x22, UI_KEY_DIGIT_5},
  {BT_USAGE_PAGE_KEYBOARD, 0x23, UI_KEY_DIGIT_6},
  {BT_USAGE_PAGE_KEYBOARD, 0x24, UI_KEY_DIGIT_7},
  {BT_USAGE_PAGE_KEYBOARD, 0x25, UI_KEY_DIGIT_8},
  {BT_USAGE_PAGE_KEYBOARD, 0x26, UI_KEY_DIGIT_9},
  {BT_USAGE_PAGE_KEYBOARD, 0x27, UI_KEY_DIGIT_0},
  {BT_USAGE_PAGE_KEYBOARD, 0x28, UI_KEY_OK},
  {BT_USAGE_PAGE_KEYBOARD, 0x29, UI_KEY_BACK},
  {BT_USAGE_PAGE_KEYBOARD, 0x2a, UI_KEY_CLEAR},
  {BT_USAGE_PAGE_KEYBOARD, 0x83, UI_KEY_NUMBER_MODE},
  {BT_USAGE_PAGE_KEYBOARD, 0x4f, UI_KEY_RIGHT},
  {BT_USAGE_PAGE_KEYBOARD, 0x50, UI_KEY_LEFT},
  {BT_USAGE_PAGE_KEYBOARD, 0x51, UI_KEY_DOWN},
  {BT_USAGE_PAGE_KEYBOARD, 0x52, UI_KEY_UP},
};
#define USAGE_KEY_COUNT (sizeof usage_keys / sizeof usage_keys[0])

static const char *const key_names[UI_KEY_COUNT] = {
  [UI_KEY_UP] = "up", [UI_KEY_DOWN] = "down", [UI_KEY_LEFT] = "left", [UI_KEY_RIGHT] = "right",
  [UI_KEY_OK] = "ok", [UI_KEY_BACK] = "back", [UI_KEY_VOLUME_UP] = "volup",
  [UI_KEY_VOLUME_DOWN] = "voldown", [UI_KEY_MUTE] = "mute", [UI_KEY_MENU] = "menu",
  [UI_KEY_EXIT] = "exit", [UI_KEY_GUIDE] = "guide", [UI_KEY_INFO] = "info",
  [UI_KEY_CHANNEL_UP] = "chup", [UI_KEY_CHANNEL_DOWN] = "chdown",
  [UI_KEY_PLAY_PAUSE] = "playpause", [UI_KEY_STOP] = "stop", [UI_KEY_REWIND] = "rewind",
  [UI_KEY_FAST_FORWARD] = "forward", [UI_KEY_RECORD] = "record", [UI_KEY_RED] = "red",
  [UI_KEY_GREEN] = "green", [UI_KEY_YELLOW] = "yellow", [UI_KEY_BLUE] = "blue",
  [UI_KEY_DIGIT_0] = "0", [UI_KEY_DIGIT_1] = "1", [UI_KEY_DIGIT_2] = "2", [UI_KEY_DIGIT_3] = "3",
  [UI_KEY_DIGIT_4] = "4", [UI_KEY_DIGIT_5] = "5", [UI_KEY_DIGIT_6] = "6", [UI_KEY_DIGIT_7] = "7",
  [UI_KEY_DIGIT_8] = "8", [UI_KEY_DIGIT_9] = "9", [UI_KEY_CLEAR] = "clear",
  [UI_KEY_POWER] = "power", [UI_KEY_APPS] = "apps", [UI_KEY_NETFLIX] = "netflix",
  [UI_KEY_MIC] = "mic", [UI_KEY_NUMBER_MODE] = "numbers", [UI_KEY_TEXT] = "text",
  [UI_KEY_EXTRA_1] = "extra1", [UI_KEY_EXTRA_2] = "extra2", [UI_KEY_EXTRA_3] = "extra3",
  [UI_KEY_EXTRA_4] = "extra4", [UI_KEY_EXTRA_5] = "extra5", [UI_KEY_EXTRA_6] = "extra6",
  [UI_KEY_EXTRA_7] = "extra7", [UI_KEY_EXTRA_8] = "extra8",
};

int bt_keymap_repeats(enum ui_key key) {
  return key == UI_KEY_UP || key == UI_KEY_DOWN || key == UI_KEY_LEFT || key == UI_KEY_RIGHT ||
    key == UI_KEY_CHANNEL_UP || key == UI_KEY_CHANNEL_DOWN || key == UI_KEY_VOLUME_UP ||
    key == UI_KEY_VOLUME_DOWN;
}

static int read_consumer(const uint8_t *report, size_t length, uint16_t *out);
static int read_keyboard(const uint8_t *report, size_t length, uint8_t *out);
static int contains16(const uint16_t *list, int count, uint16_t value);
static int contains8(const uint8_t *list, int count, uint8_t value);
static int add_change(struct bt_key_change *changes, int used, int limit, uint16_t page,
  uint16_t usage, int pressed);

int bt_keymap_report(struct bt_key_state *state, const uint8_t *report, size_t length,
  struct bt_key_change *changes, int limit) {
  if (!length) return 0;
  int used = 0;
  if (report[0] == BT_REPORT_CONSUMER) {
    uint16_t now[BT_CONSUMER_SLOTS] = {0};
    if (read_consumer(report, length, now)) return 0;
    for (int i = 0; i < BT_CONSUMER_SLOTS; i++) {
      const uint16_t old = state->consumer[i];
      if (old && !contains16(now, BT_CONSUMER_SLOTS, old)) {
        used = add_change(changes, used, limit, BT_USAGE_PAGE_CONSUMER, old, 0);
      }
    }
    for (int i = 0; i < BT_CONSUMER_SLOTS; i++) {
      if (now[i] && !contains16(state->consumer, BT_CONSUMER_SLOTS, now[i])) {
        used = add_change(changes, used, limit, BT_USAGE_PAGE_CONSUMER, now[i], 1);
      }
    }
    memcpy(state->consumer, now, sizeof now);
    return used;
  }
  if (report[0] != BT_REPORT_KEYBOARD) return 0;
  uint8_t now[BT_KEYBOARD_SLOTS] = {0};
  if (read_keyboard(report, length, now)) return 0;
  for (int i = 0; i < BT_KEYBOARD_SLOTS; i++) {
    const uint8_t old = state->keyboard[i];
    if (old && !contains8(now, BT_KEYBOARD_SLOTS, old)) {
      used = add_change(changes, used, limit, BT_USAGE_PAGE_KEYBOARD, old, 0);
    }
  }
  for (int i = 0; i < BT_KEYBOARD_SLOTS; i++) {
    if (now[i] && !contains8(state->keyboard, BT_KEYBOARD_SLOTS, now[i])) {
      used = add_change(changes, used, limit, BT_USAGE_PAGE_KEYBOARD, now[i], 1);
    }
  }
  memcpy(state->keyboard, now, sizeof now);
  return used;
}

int bt_keymap_release_all(struct bt_key_state *state, struct bt_key_change *changes, int limit) {
  int used = 0;
  for (int i = 0; i < BT_CONSUMER_SLOTS; i++) {
    const uint16_t usage = state->consumer[i];
    if (usage) used = add_change(changes, used, limit, BT_USAGE_PAGE_CONSUMER, usage, 0);
  }
  for (int i = 0; i < BT_KEYBOARD_SLOTS; i++) {
    const uint8_t usage = state->keyboard[i];
    if (usage) used = add_change(changes, used, limit, BT_USAGE_PAGE_KEYBOARD, usage, 0);
  }
  memset(state, 0, sizeof *state);
  return used;
}

enum ui_key bt_keymap_key(uint16_t page, uint16_t usage) {
  for (size_t i = 0; i < USAGE_KEY_COUNT; i++) {
    if (usage_keys[i].page == page && usage_keys[i].usage == usage) return usage_keys[i].key;
  }
  return UI_KEY_NONE;
}

const char *bt_keymap_name(enum ui_key key) {
  if (key <= UI_KEY_NONE || key >= UI_KEY_COUNT || !key_names[key]) return "";
  return key_names[key];
}

const char *bt_keymap_log_name(enum ui_key key) {
  return key >= UI_KEY_DIGIT_0 && key <= UI_KEY_DIGIT_9 ? "digit" : bt_keymap_name(key);
}

enum ui_key bt_keymap_key_by_name(const char *name) {
  for (int key = UI_KEY_NONE + 1; key < UI_KEY_COUNT; key++) {
    if (key_names[key] && !strcmp(key_names[key], name)) return (enum ui_key)key;
  }
  return UI_KEY_NONE;
}

static int read_consumer(const uint8_t *report, size_t length, uint16_t *out) {
  const size_t slots = (length - 1) / 2;
  for (size_t i = 0; i < slots && i < BT_CONSUMER_SLOTS; i++) {
    out[i] = (uint16_t)(report[1 + 2 * i] | report[2 + 2 * i] << 8);
  }
  return 0;
}

static int read_keyboard(const uint8_t *report, size_t length, uint8_t *out) {
  for (size_t i = 0; i < BT_KEYBOARD_SLOTS && KEYBOARD_FIRST_KEY + i < length; i++) {
    const uint8_t usage = report[KEYBOARD_FIRST_KEY + i];
    if (usage == KEYBOARD_ERROR_ROLL_OVER) return 1;
    out[i] = usage;
  }
  return 0;
}

static int contains16(const uint16_t *list, int count, uint16_t value) {
  for (int i = 0; i < count; i++) if (list[i] == value) return 1;
  return 0;
}

static int contains8(const uint8_t *list, int count, uint8_t value) {
  for (int i = 0; i < count; i++) if (list[i] == value) return 1;
  return 0;
}

static int add_change(struct bt_key_change *changes, int used, int limit, uint16_t page,
  uint16_t usage, int pressed) {
  if (used >= limit) return used;
  changes[used] = (struct bt_key_change){page, usage, pressed};
  return used + 1;
}
