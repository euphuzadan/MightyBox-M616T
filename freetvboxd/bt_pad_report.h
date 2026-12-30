#ifndef FREETVBOX_BT_PAD_REPORT_H
#define FREETVBOX_BT_PAD_REPORT_H

#include <stddef.h>
#include <stdint.h>

#define BT_PAD_AXES 6
#define BT_PAD_NO_HAT (-1)
#define BT_PAD_NO_BATTERY (-1)
#define BT_PAD_AXIS_CENTRE 128
#define BT_PAD_DEAD_ZONE_PERCENT 15
#define BT_PAD_STICK_BACK_PERCENT 12
#define BT_HID_FIELD_LIMIT 48
#define BT_HID_USAGE_LIMIT 16
#define BT_SWITCH_VENDOR 0x057e
#define BT_SWITCH_PRO_PRODUCT 0x2009
#define BT_SWITCH_REPORT_FULL 0x30
#define BT_SWITCH_REPORT_REPLY 0x21
#define BT_SWITCH_REPORT_SIMPLE 0x3f
#define BT_SWITCH_OUTPUT_SUBCOMMAND 0x01
#define BT_SWITCH_OUTPUT_BYTES 49
#define BT_SWITCH_SUBCOMMAND_DEVICE_INFO 0x02
#define BT_SWITCH_SUBCOMMAND_REPORT_MODE 0x03
#define BT_SWITCH_SUBCOMMAND_PLAYER_LIGHTS 0x30

enum bt_pad_kind { BT_PAD_UNKNOWN, BT_PAD_SWITCH, BT_PAD_HID };

enum bt_hid_family { BT_HID_PLAIN, BT_HID_ANDROID, BT_HID_XBOX_ONE, BT_HID_PLAYSTATION };

enum bt_pad_button {
  BT_PAD_SOUTH, BT_PAD_EAST, BT_PAD_WEST, BT_PAD_NORTH,
  BT_PAD_L1, BT_PAD_R1, BT_PAD_L2, BT_PAD_R2,
  BT_PAD_SELECT, BT_PAD_START, BT_PAD_HOME, BT_PAD_CAPTURE,
  BT_PAD_L3, BT_PAD_R3,
  BT_PAD_UP, BT_PAD_DOWN, BT_PAD_LEFT, BT_PAD_RIGHT,
  BT_PAD_BUTTON_COUNT,
};

enum bt_pad_axis { BT_PAD_LX, BT_PAD_LY, BT_PAD_RX, BT_PAD_RY, BT_PAD_LT, BT_PAD_RT };

enum bt_pad_key {
  BT_PAD_KEY_UP, BT_PAD_KEY_DOWN, BT_PAD_KEY_LEFT, BT_PAD_KEY_RIGHT, BT_PAD_KEY_OK, BT_PAD_KEY_BACK,
  BT_PAD_KEY_MENU, BT_PAD_KEY_OPTIONS,
  BT_PAD_KEY_COUNT,
};

struct bt_pad_state {
  enum bt_pad_kind kind;
  uint8_t report_id;
  uint32_t buttons;
  uint32_t numbers;
  int hat;
  int has_axes;
  int axes[BT_PAD_AXES];
  uint32_t stick_before;
  int battery;
};

struct bt_hid_field {
  uint8_t report_id;
  uint16_t bit_offset;
  uint8_t bit_size;
  uint8_t count;
  uint8_t variable;
  uint16_t page;
  uint8_t usage_count;
  uint16_t usages[BT_HID_USAGE_LIMIT];
  uint16_t usage_min;
  uint16_t usage_max;
  int32_t logical_min;
  int32_t logical_max;
};

struct bt_hid_layout {
  int uses_report_ids;
  enum bt_hid_family family;
  int field_count;
  struct bt_hid_field fields[BT_HID_FIELD_LIMIT];
};

int bt_pad_decode_switch(const uint8_t *report, size_t length, struct bt_pad_state *out);
int bt_hid_layout_parse(const uint8_t *descriptor, size_t length, struct bt_hid_layout *out);
const char *bt_hid_family_name(enum bt_hid_family family);
int bt_pad_decode_hid(const struct bt_hid_layout *layout, const uint8_t *report, size_t length,
  struct bt_pad_state *out);
int bt_pad_changed(const struct bt_pad_state *before, const struct bt_pad_state *after);
uint32_t bt_pad_keys(const struct bt_pad_state *state);
uint32_t bt_pad_held(const struct bt_pad_state *state);
uint32_t bt_pad_stick(const struct bt_pad_state *state);
const char *bt_pad_key_name(enum bt_pad_key key);
void bt_pad_describe(const struct bt_pad_state *state, char *out, size_t size);
size_t bt_switch_subcommand(uint8_t counter, uint8_t subcommand, const uint8_t *arguments,
  size_t argument_length, uint8_t *out, size_t size);
int bt_switch_reply(const uint8_t *report, size_t length, int *acknowledged, uint8_t *subcommand);
uint8_t bt_switch_player_lights(int player);

#endif
