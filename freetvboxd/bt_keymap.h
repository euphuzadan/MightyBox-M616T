#ifndef FREETVBOX_BT_KEYMAP_H
#define FREETVBOX_BT_KEYMAP_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

#define BT_REPORT_CONSUMER 0x01
#define BT_REPORT_KEYBOARD 0x03
#define BT_REPORT_VOICE 0x1e
#define BT_USAGE_PAGE_KEYBOARD 0x07
#define BT_USAGE_PAGE_CONSUMER 0x0c
#define BT_CONSUMER_SLOTS 4
#define BT_KEYBOARD_SLOTS 6
#define BT_CHANGE_LIMIT (2 * (BT_CONSUMER_SLOTS + BT_KEYBOARD_SLOTS))

struct bt_key_state {
  uint16_t consumer[BT_CONSUMER_SLOTS];
  uint8_t keyboard[BT_KEYBOARD_SLOTS];
};

struct bt_key_change {
  uint16_t page;
  uint16_t usage;
  int pressed;
};

int bt_keymap_report(struct bt_key_state *state, const uint8_t *report, size_t length,
  struct bt_key_change *changes, int limit);
int bt_keymap_release_all(struct bt_key_state *state, struct bt_key_change *changes, int limit);
enum ui_key bt_keymap_key(uint16_t page, uint16_t usage);
const char *bt_keymap_name(enum ui_key key);
const char *bt_keymap_log_name(enum ui_key key);
enum ui_key bt_keymap_key_by_name(const char *name);
int bt_keymap_repeats(enum ui_key key);

#endif
