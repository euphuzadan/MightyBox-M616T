#include <stdio.h>
#include <string.h>
#include "bt_pad_report.h"
#include "xbox_series_map.h"
#include "xbox_start.h"

static int failures;

static void test_switch_full_report(void);
static void test_switch_simple_report(void);
static void test_switch_short_reports(void);
static void test_switch_subcommand_and_reply(void);
static void test_hid_gamepad_descriptor(void);
static void test_hid_short_report(void);
static void test_xbox_series(void);
static void test_xbox_one_android(void);
static void test_xbox_one_first(void);
static void test_playstation(void);
static void test_change_detection(void);
static void test_menu_keys(void);
static void test_stick_pushes(void);
static void test_held_buttons(void);
static int has(const struct bt_pad_state *state, enum bt_pad_button button);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_switch_full_report();
  test_switch_simple_report();
  test_switch_short_reports();
  test_switch_subcommand_and_reply();
  test_hid_gamepad_descriptor();
  test_hid_short_report();
  test_xbox_series();
  test_xbox_one_android();
  test_xbox_one_first();
  test_playstation();
  test_change_detection();
  test_menu_keys();
  test_stick_pushes();
  test_held_buttons();
  if (failures) {
    printf("bt_pad_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("bt_pad_test: all passed\n");
  return 0;
}

static void test_switch_full_report(void) {
  const char *test = "Switch full report";
  uint8_t report[49] = {0x30, 0x5a, 0x91, 0x0c, 0x12, 0x42, 0x00, 0x08, 0x80, 0xff, 0x0f, 0x00};
  struct bt_pad_state state;
  expect(bt_pad_decode_switch(report, sizeof report, &state) == 0, test, "decodes");
  expect(has(&state, BT_PAD_SOUTH) && has(&state, BT_PAD_EAST), test, "B and A");
  expect(has(&state, BT_PAD_START) && has(&state, BT_PAD_HOME), test, "Plus and Home");
  expect(has(&state, BT_PAD_UP) && has(&state, BT_PAD_L1), test, "Up and L");
  expect(!has(&state, BT_PAD_WEST) && !has(&state, BT_PAD_DOWN), test, "nothing else");
  expect(state.battery == 9, test, "battery nibble");
  expect(state.axes[BT_PAD_LX] == 0x80 && state.axes[BT_PAD_LY] == 0x80, test, "left centred");
  expect(state.axes[BT_PAD_RX] == 0xff && state.axes[BT_PAD_RY] == 0x00, test, "right corner");
  char text[160];
  bt_pad_describe(&state, text, sizeof text);
  expect(strstr(text, "buttons=B/south,A/east,L,Plus,Home,Up") != NULL, test, "description");
}

static void test_switch_simple_report(void) {
  const char *test = "Switch simple report";
  const uint8_t report[12] = {0x3f, 0x21, 0x10, 0x02, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x00,
    0x80};
  struct bt_pad_state state;
  expect(bt_pad_decode_switch(report, sizeof report, &state) == 0, test, "decodes");
  expect(has(&state, BT_PAD_SOUTH) && has(&state, BT_PAD_R1), test, "B and R");
  expect(has(&state, BT_PAD_HOME), test, "Home");
  expect(state.hat == 2 && has(&state, BT_PAD_RIGHT), test, "hat right");
  expect(state.axes[BT_PAD_LX] == 0x80, test, "stick high byte");
  const uint8_t pushed_up[12] = {0x3f, 0x00, 0x00, 0x08, 0xff, 0x7f, 0xff, 0x00, 0xff, 0x7f,
    0xff, 0x80};
  bt_pad_decode_switch(pushed_up, sizeof pushed_up, &state);
  expect(bt_pad_keys(&state) == 1u << BT_PAD_KEY_UP, test, "stick pushed up is Up");
  const uint8_t pushed_down[12] = {0x3f, 0x00, 0x00, 0x08, 0xff, 0x7f, 0xff, 0xff, 0xff, 0x7f,
    0xff, 0x80};
  bt_pad_decode_switch(pushed_down, sizeof pushed_down, &state);
  expect(bt_pad_keys(&state) == 1u << BT_PAD_KEY_DOWN, test, "stick pushed down is Down");
  const uint8_t neutral[12] = {0x3f, 0x00, 0x00, 0x08};
  bt_pad_decode_switch(neutral, sizeof neutral, &state);
  expect(state.hat == BT_PAD_NO_HAT && !state.buttons, test, "neutral hat");
}

static void test_menu_keys(void) {
  const char *test = "menu keys";
  struct bt_pad_state state = {.kind = BT_PAD_SWITCH, .hat = 4, .has_axes = 1};
  for (int axis = 0; axis < BT_PAD_AXES; axis++) state.axes[axis] = BT_PAD_AXIS_CENTRE;
  state.buttons = 1u << BT_PAD_EAST;
  const uint32_t keys = bt_pad_keys(&state);
  expect(keys == ((1u << BT_PAD_KEY_DOWN) | (1u << BT_PAD_KEY_OK)), test,
    "hat down and Nintendo A");
  state.kind = BT_PAD_HID;
  state.hat = BT_PAD_NO_HAT;
  expect(bt_pad_keys(&state) == 1u << BT_PAD_KEY_BACK, test, "east is B on a plain pad");
  state.buttons = 0;
  state.axes[BT_PAD_LX] = BT_PAD_AXIS_CENTRE + 18;
  state.axes[BT_PAD_LY] = BT_PAD_AXIS_CENTRE - 18;
  expect(bt_pad_keys(&state) == 0, test, "the dead zone holds a small push");
  state.axes[BT_PAD_LX] = BT_PAD_AXIS_CENTRE + 40;
  state.axes[BT_PAD_LY] = BT_PAD_AXIS_CENTRE - 40;
  expect(bt_pad_keys(&state) == ((1u << BT_PAD_KEY_RIGHT) | (1u << BT_PAD_KEY_UP)), test,
    "the stick past the dead zone is an arrow");
  expect(!strcmp(bt_pad_key_name(BT_PAD_KEY_OK), "ok"), test, "key names match the remote");
}

static int right_pushes(const int *across, int count) {
  struct bt_pad_state state = {.kind = BT_PAD_HID, .hat = BT_PAD_NO_HAT, .has_axes = 1};
  for (int axis = 0; axis < BT_PAD_AXES; axis++) state.axes[axis] = BT_PAD_AXIS_CENTRE;
  uint32_t before = 0;
  int pushes = 0;
  for (int i = 0; i < count; i++) {
    state.axes[BT_PAD_LX] = BT_PAD_AXIS_CENTRE + across[i];
    state.stick_before = before;
    const uint32_t stick = bt_pad_stick(&state);
    pushes += (stick & ~before & 1u << BT_PAD_RIGHT) != 0;
    before = stick;
  }
  return pushes;
}

static void test_stick_pushes(void) {
  const char *test = "stick pushes";
  static const int held[] = {0, 10, 22, 18, 20, 17, 21, 100, 127, 90, 18, 20};
  static const int twice[] = {0, 60, 127, 60, 12, 0, 60, 127};
  expect(right_pushes(held, 12) == 1, test, "a stick that shakes at the edge is one push");
  expect(right_pushes(twice, 8) == 2, test, "back to the middle and out again is a second push");
}

static void test_held_buttons(void) {
  const char *test = "held buttons";
  struct bt_pad_state state = {.kind = BT_PAD_SWITCH, .hat = 2, .has_axes = 1};
  for (int axis = 0; axis < BT_PAD_AXES; axis++) state.axes[axis] = BT_PAD_AXIS_CENTRE;
  state.axes[BT_PAD_LY] = BT_PAD_AXIS_CENTRE + 40;
  state.buttons = (1u << BT_PAD_SOUTH) | (1u << BT_PAD_L2);
  const uint32_t held = bt_pad_held(&state);
  expect(held == ((1u << BT_PAD_SOUTH) | (1u << BT_PAD_L2) | (1u << BT_PAD_RIGHT) |
    (1u << BT_PAD_UP)), test, "buttons, hat and left stick fold into one set");
  state.buttons = 1u << BT_PAD_HOME;
  expect(bt_pad_keys(&state) & (1u << BT_PAD_KEY_MENU), test, "Home is the Menu key");
  expect(!strcmp(bt_pad_key_name(BT_PAD_KEY_MENU), "menu"), test, "Menu key name");
  state.buttons = 1u << BT_PAD_SELECT;
  expect(bt_pad_keys(&state) & (1u << BT_PAD_KEY_OPTIONS), test, "Select is the Options key");
  expect(!strcmp(bt_pad_key_name(BT_PAD_KEY_OPTIONS), "yellow"), test, "Options sends Yellow");
}

static void test_switch_short_reports(void) {
  const char *test = "Switch short reports";
  const uint8_t short_full[6] = {0x30, 0, 0, 0xff, 0xff, 0xff};
  struct bt_pad_state state;
  expect(bt_pad_decode_switch(short_full, sizeof short_full, &state) != 0, test, "short 0x30");
  const uint8_t other[12] = {0x01};
  expect(bt_pad_decode_switch(other, sizeof other, &state) != 0, test, "other id");
  int acknowledged = 0;
  uint8_t subcommand = 0;
  expect(bt_switch_reply(short_full, sizeof short_full, &acknowledged, &subcommand) != 0, test,
    "short reply");
}

static void test_switch_subcommand_and_reply(void) {
  const char *test = "Switch subcommand";
  uint8_t out[64];
  const uint8_t mode = BT_SWITCH_REPORT_FULL;
  const size_t length = bt_switch_subcommand(17, BT_SWITCH_SUBCOMMAND_REPORT_MODE, &mode, 1, out,
    sizeof out);
  expect(length == BT_SWITCH_OUTPUT_BYTES, test, "output length");
  expect(out[0] == 0x01 && out[1] == 0x01, test, "report id and wrapped counter");
  expect(out[2] == 0x00 && out[3] == 0x01 && out[4] == 0x40 && out[9] == 0x40, test,
    "neutral rumble");
  expect(out[10] == 0x03 && out[11] == 0x30 && out[12] == 0, test, "subcommand and argument");
  expect(bt_switch_subcommand(0, 0x30, out, 40, out, sizeof out) == 0, test, "oversized refused");
  expect(bt_switch_player_lights(1) == 0x01 && bt_switch_player_lights(2) == 0x03 &&
    bt_switch_player_lights(4) == 0x0f, test, "player lights");
  uint8_t reply[49] = {0x21};
  reply[13] = 0x80;
  reply[14] = 0x03;
  int acknowledged = 0;
  uint8_t subcommand = 0;
  expect(bt_switch_reply(reply, sizeof reply, &acknowledged, &subcommand) == 0 && acknowledged &&
    subcommand == 0x03, test, "acknowledged reply");
}

static const uint8_t gamepad_descriptor[] = {
  0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x03,
  0x05, 0x09, 0x19, 0x01, 0x29, 0x10, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x10, 0x81, 0x02,
  0x05, 0x01, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42,
  0x75, 0x04, 0x95, 0x01, 0x81, 0x03,
  0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08,
  0x95, 0x04, 0x81, 0x02,
  0xc0,
};

static void test_hid_gamepad_descriptor(void) {
  const char *test = "plain HID gamepad";
  static struct bt_hid_layout layout;
  expect(bt_hid_layout_parse(gamepad_descriptor, sizeof gamepad_descriptor, &layout) == 0, test,
    "parses");
  expect(layout.uses_report_ids && layout.field_count == 3, test, "three input fields");
  const uint8_t report[] = {0x03, 0x05, 0x80, 0x06, 0x00, 0xff, 0x80, 0x80};
  struct bt_pad_state state;
  expect(bt_pad_decode_hid(&layout, report, sizeof report, &state) == 0, test, "decodes");
  expect(state.numbers == ((1u << 0) | (1u << 2) | (1u << 15)), test, "buttons 1, 3 and 16");
  expect(state.buttons == 1u << BT_PAD_SOUTH, test, "only button 1 has a position");
  expect(state.hat == 6, test, "hat left");
  expect(state.axes[BT_PAD_LX] == 0 && state.axes[BT_PAD_LY] == 255, test, "left stick");
  char text[160];
  bt_pad_describe(&state, text, sizeof text);
  expect(strstr(text, "buttons=1,3,16 hat=left") != NULL, test, "description");
  const uint8_t other_id[] = {0x04, 0xff};
  expect(bt_pad_decode_hid(&layout, other_id, sizeof other_id, &state) != 0, test,
    "unknown report id");
  const uint8_t broken[] = {0x05, 0x01, 0x27, 0xff};
  expect(bt_hid_layout_parse(broken, sizeof broken, &layout) != 0, test, "truncated descriptor");
}

static void test_hid_short_report(void) {
  const char *test = "plain HID short report";
  static struct bt_hid_layout layout;
  bt_hid_layout_parse(gamepad_descriptor, sizeof gamepad_descriptor, &layout);
  const uint8_t report[] = {0x03, 0x01, 0x00};
  struct bt_pad_state state;
  expect(bt_pad_decode_hid(&layout, report, sizeof report, &state) == 0, test, "decodes");
  expect(state.buttons == 1u && state.hat == BT_PAD_NO_HAT, test, "only the bytes present");
  expect(state.axes[BT_PAD_LX] == BT_PAD_AXIS_CENTRE, test, "missing axes stay centred");
}

static const uint8_t xbox_one_android_map[] = {
  0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x01, 0xa1, 0x00, 0x09, 0x30, 0x09, 0x31,
  0x15, 0x00, 0x27, 0xff, 0xff, 0x00, 0x00, 0x95, 0x02, 0x75, 0x10, 0x81, 0x02, 0xc0, 0x09, 0x01,
  0xa1, 0x00, 0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x27, 0xff, 0xff, 0x00, 0x00, 0x95, 0x02, 0x75,
  0x10, 0x81, 0x02, 0xc0, 0x05, 0x02, 0x09, 0xc5, 0x15, 0x00, 0x26, 0xff, 0x03, 0x95, 0x01, 0x75,
  0x0a, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x06, 0x95, 0x01, 0x81, 0x03, 0x05, 0x02, 0x09,
  0xc4, 0x15, 0x00, 0x26, 0xff, 0x03, 0x95, 0x01, 0x75, 0x0a, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00,
  0x75, 0x06, 0x95, 0x01, 0x81, 0x03, 0x05, 0x01, 0x09, 0x39, 0x15, 0x01, 0x25, 0x08, 0x35, 0x00,
  0x46, 0x3b, 0x01, 0x66, 0x14, 0x00, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x75, 0x04, 0x95, 0x01,
  0x15, 0x00, 0x25, 0x00, 0x35, 0x00, 0x45, 0x00, 0x65, 0x00, 0x81, 0x03, 0x05, 0x09, 0x19, 0x01,
  0x29, 0x0f, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0f, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00,
  0x75, 0x01, 0x95, 0x01, 0x81, 0x03, 0x05, 0x0c, 0x0a, 0x24, 0x02, 0x15, 0x00, 0x25, 0x01, 0x95,
  0x01, 0x75, 0x01, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x07, 0x95, 0x01, 0x81, 0x03, 0x05,
  0x0c, 0x09, 0x01, 0x85, 0x02, 0xa1, 0x01, 0x05, 0x0c, 0x0a, 0x23, 0x02, 0x15, 0x00, 0x25, 0x01,
  0x95, 0x01, 0x75, 0x01, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x07, 0x95, 0x01, 0x81, 0x03,
  0xc0, 0x05, 0x0f, 0x09, 0x21, 0x85, 0x03, 0xa1, 0x02, 0x09, 0x97, 0x15, 0x00, 0x25, 0x01, 0x75,
  0x04, 0x95, 0x01, 0x91, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x04, 0x95, 0x01, 0x91, 0x03, 0x09,
  0x70, 0x15, 0x00, 0x25, 0x64, 0x75, 0x08, 0x95, 0x04, 0x91, 0x02, 0x09, 0x50, 0x66, 0x01, 0x10,
  0x55, 0x0e, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91, 0x02, 0x09, 0xa7, 0x15,
  0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91, 0x02, 0x65, 0x00, 0x55, 0x00, 0x09, 0x7c,
  0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91, 0x02, 0xc0, 0x05, 0x06, 0x09, 0x20,
  0x85, 0x04, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02, 0xc0, 0x00,
};

static const uint8_t xbox_one_first_map[] = {
  0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x01, 0xa1, 0x00, 0x09, 0x30, 0x09, 0x31,
  0x15, 0x00, 0x27, 0xff, 0xff, 0x00, 0x00, 0x95, 0x02, 0x75, 0x10, 0x81, 0x02, 0xc0, 0x09, 0x01,
  0xa1, 0x00, 0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x27, 0xff, 0xff, 0x00, 0x00, 0x95, 0x02, 0x75,
  0x10, 0x81, 0x02, 0xc0, 0x05, 0x01, 0x09, 0x32, 0x15, 0x00, 0x26, 0xff, 0x03, 0x95, 0x01, 0x75,
  0x0a, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x06, 0x95, 0x01, 0x81, 0x03, 0x05, 0x01, 0x09,
  0x35, 0x15, 0x00, 0x26, 0xff, 0x03, 0x95, 0x01, 0x75, 0x0a, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00,
  0x75, 0x06, 0x95, 0x01, 0x81, 0x03, 0x05, 0x01, 0x09, 0x39, 0x15, 0x01, 0x25, 0x08, 0x35, 0x00,
  0x46, 0x3b, 0x01, 0x66, 0x14, 0x00, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x75, 0x04, 0x95, 0x01,
  0x15, 0x00, 0x25, 0x00, 0x35, 0x00, 0x45, 0x00, 0x65, 0x00, 0x81, 0x03, 0x05, 0x09, 0x19, 0x01,
  0x29, 0x0a, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0a, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00,
  0x75, 0x06, 0x95, 0x01, 0x81, 0x03, 0x05, 0x01, 0x09, 0x80, 0x85, 0x02, 0xa1, 0x00, 0x09, 0x85,
  0x15, 0x00, 0x25, 0x01, 0x95, 0x01, 0x75, 0x01, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x07,
  0x95, 0x01, 0x81, 0x03, 0xc0, 0x05, 0x0f, 0x09, 0x21, 0x85, 0x03, 0xa1, 0x02, 0x09, 0x97, 0x15,
  0x00, 0x25, 0x01, 0x75, 0x04, 0x95, 0x01, 0x91, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x04, 0x95,
  0x01, 0x91, 0x03, 0x09, 0x70, 0x15, 0x00, 0x25, 0x64, 0x75, 0x08, 0x95, 0x04, 0x91, 0x02, 0x09,
  0x50, 0x66, 0x01, 0x10, 0x55, 0x0e, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91,
  0x02, 0x09, 0xa7, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91, 0x02, 0x65, 0x00,
  0x55, 0x00, 0x09, 0x7c, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91, 0x02, 0xc0,
  0x85, 0x04, 0x05, 0x06, 0x09, 0x20, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x81,
  0x02, 0xc0, 0x00,
};

static const uint8_t playstation_map[] = {
  0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35,
  0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x04, 0x81, 0x02, 0x09, 0x39, 0x15, 0x00, 0x25,
  0x07, 0x35, 0x00, 0x46, 0x3b, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x65, 0x00,
  0x05, 0x09, 0x19, 0x01, 0x29, 0x0e, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0e, 0x81, 0x02,
  0x75, 0x06, 0x95, 0x01, 0x81, 0x01, 0x05, 0x01, 0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x26, 0xff,
  0x00, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02, 0x06, 0x00, 0xff, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75,
  0x08, 0x95, 0x4d, 0x85, 0x31, 0x09, 0x31, 0x91, 0x02, 0x09, 0x3b, 0x81, 0x02, 0xc0,
};

struct number_button {
  int number;
  enum bt_pad_button button;
};

static const struct number_button android_numbers[] = {
  {1, BT_PAD_SOUTH}, {2, BT_PAD_EAST}, {4, BT_PAD_WEST}, {5, BT_PAD_NORTH}, {7, BT_PAD_L1},
  {8, BT_PAD_R1}, {9, BT_PAD_L2}, {10, BT_PAD_R2}, {11, BT_PAD_SELECT}, {12, BT_PAD_START},
  {13, BT_PAD_HOME}, {14, BT_PAD_L3}, {15, BT_PAD_R3},
};

static const struct number_button xbox_one_first_numbers[] = {
  {1, BT_PAD_SOUTH}, {2, BT_PAD_EAST}, {3, BT_PAD_WEST}, {4, BT_PAD_NORTH}, {5, BT_PAD_L1},
  {6, BT_PAD_R1}, {7, BT_PAD_SELECT}, {8, BT_PAD_START}, {9, BT_PAD_L3}, {10, BT_PAD_R3},
};

static const struct number_button playstation_numbers[] = {
  {1, BT_PAD_WEST}, {2, BT_PAD_SOUTH}, {3, BT_PAD_EAST}, {4, BT_PAD_NORTH}, {5, BT_PAD_L1},
  {6, BT_PAD_R1}, {7, BT_PAD_L2}, {8, BT_PAD_R2}, {9, BT_PAD_SELECT}, {10, BT_PAD_START},
  {11, BT_PAD_L3}, {12, BT_PAD_R3}, {13, BT_PAD_HOME}, {14, BT_PAD_CAPTURE},
};
#define COUNT_OF(list) (sizeof list / sizeof list[0])

static void expect_numbers(const char *test, const struct bt_hid_layout *layout,
  const uint8_t *rest, size_t length, size_t first_bit, const struct number_button *numbers,
  size_t count) {
  for (size_t i = 0; i < count; i++) {
    uint8_t report[32];
    char what[48];
    struct bt_pad_state state;
    const size_t bit = first_bit + (size_t)numbers[i].number - 1;
    memcpy(report, rest, length);
    report[bit / 8] |= (uint8_t)(1u << (bit % 8));
    snprintf(what, sizeof what, "button number %d", numbers[i].number);
    expect(bt_pad_decode_hid(layout, report, length, &state) == 0, test, what);
    expect(state.buttons == 1u << numbers[i].button, test, what);
  }
}

static void test_xbox_series(void) {
  const char *test = "Xbox Series";
  static struct bt_hid_layout layout;
  struct bt_pad_state state;
  expect(bt_hid_layout_parse(xbox_series_map, sizeof xbox_series_map, &layout) == 0, test,
    "parses");
  expect(layout.family == BT_HID_ANDROID, test, "family");
  const uint8_t rest[17] = {0x01, 0xeb, 0x7e, 0x5f, 0x80, 0xeb, 0x7f, 0x85, 0x80};
  expect_numbers(test, &layout, rest, sizeof rest, 14 * 8, android_numbers,
    COUNT_OF(android_numbers));
  const uint8_t menu[17] = {0x01, 0xeb, 0x7e, 0x5f, 0x80, 0xeb, 0x7f, 0x85, 0x80, 0, 0, 0, 0, 0, 0,
    0x08, 0};
  expect(bt_pad_decode_hid(&layout, menu, sizeof menu, &state) == 0, test, "Menu report");
  expect(bt_pad_held(&state) == 1u << BT_PAD_START, test, "Menu is Start");
  uint8_t logo[sizeof rest];
  memcpy(logo, rest, sizeof logo);
  logo[15] = 0x10;
  expect(bt_pad_decode_hid(&layout, logo, sizeof logo, &state) == 0, test, "logo report");
  expect(bt_pad_keys(&state) == (1u << BT_PAD_KEY_MENU), test, "logo opens pause menu");
  expect(!xbox_options_pressed(xbox_shortcuts(0x045e, 0x0b13, bt_pad_held(&state))),
    test, "logo alone does not trigger Options");
  expect(bt_pad_decode_hid(&layout, rest, sizeof rest, &state) == 0 &&
    bt_pad_keys(&state) == 0, test, "logo releases cleanly");
  uint8_t chord[sizeof menu];
  memcpy(chord, menu, sizeof chord);
  chord[15] |= 0x40; // R3 + Menu
  expect(bt_pad_decode_hid(&layout, chord, sizeof chord, &state) == 0, test, "options report");
  expect(!(bt_pad_keys(&state) & (1u << BT_PAD_KEY_MENU)), test, "options does not also pause");
  expect(xbox_options_pressed(xbox_shortcuts(0x045e, 0x0b13, bt_pad_held(&state))),
    test, "R3 + Menu opens options");
  chord[15] = 0x40;
  const uint8_t faces[] = {1, 2, 8, 16}; // A, B, X, Y
  for (unsigned i = 0; i < COUNT_OF(faces); ++i) {
    chord[14] = faces[i];
    expect(bt_pad_decode_hid(&layout, chord, sizeof chord, &state) == 0, test, "slot report");
    expect((xbox_shortcuts(0x045e, 0x0b13, bt_pad_held(&state)) >> 22) == (1u << i),
      test, "R3 + face selects the expected slot action");
  }
  const uint8_t view[17] = {0x01, 0xeb, 0x7e, 0x5f, 0x80, 0xeb, 0x7f, 0x85, 0x80, 0, 0, 0, 0, 0, 0,
    0x04, 0};
  bt_pad_decode_hid(&layout, view, sizeof view, &state);
  expect(bt_pad_held(&state) == 1u << BT_PAD_SELECT, test, "View is Select");
  expect(bt_pad_keys(&state) == 1u << BT_PAD_KEY_OPTIONS, test, "View is the Options key");
  const uint8_t share[17] = {0x01, 0xeb, 0x7e, 0x5f, 0x80, 0xeb, 0x7f, 0x85, 0x80, 0, 0, 0, 0, 0, 0,
    0, 0x01};
  bt_pad_decode_hid(&layout, share, sizeof share, &state);
  expect(bt_pad_held(&state) == 1u << BT_PAD_CAPTURE, test, "Share is Capture");
  const uint8_t triggers[17] = {0x01, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80, 0xff, 0x03, 0x10, 0x00,
    0x03, 0, 0, 0};
  bt_pad_decode_hid(&layout, triggers, sizeof triggers, &state);
  expect(state.buttons == 1u << BT_PAD_L2, test, "only a full trigger is a press");
  expect(state.hat == 2, test, "cross pad right");
  bt_pad_decode_hid(&layout, rest, 16, &state);
  expect(state.buttons == 0, test, "a report without the Share byte");
}

static void test_xbox_one_android(void) {
  const char *test = "Xbox One, 15 buttons";
  static struct bt_hid_layout layout;
  struct bt_pad_state state;
  expect(bt_hid_layout_parse(xbox_one_android_map, sizeof xbox_one_android_map, &layout) == 0, test,
    "parses");
  expect(layout.family == BT_HID_ANDROID, test, "family");
  const uint8_t rest[17] = {0x01, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80};
  expect_numbers(test, &layout, rest, sizeof rest, 14 * 8, android_numbers,
    COUNT_OF(android_numbers));
  const uint8_t back[17] = {0x01, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0, 0, 0, 0, 0, 0, 0x01};
  bt_pad_decode_hid(&layout, back, sizeof back, &state);
  expect(bt_pad_held(&state) == 1u << BT_PAD_SELECT, test, "AC Back is Select");
  const uint8_t home[2] = {0x02, 0x01};
  expect(bt_pad_decode_hid(&layout, home, sizeof home, &state) != 0, test,
    "a Home report releases nothing");
  const uint8_t battery[2] = {0x04, 0x87};
  expect(bt_pad_decode_hid(&layout, battery, sizeof battery, &state) != 0, test,
    "a battery report releases nothing");
}

static void test_xbox_one_first(void) {
  const char *test = "Xbox One, 10 buttons";
  static struct bt_hid_layout layout;
  struct bt_pad_state state;
  expect(bt_hid_layout_parse(xbox_one_first_map, sizeof xbox_one_first_map, &layout) == 0, test,
    "parses");
  expect(layout.family == BT_HID_XBOX_ONE, test, "family");
  const uint8_t rest[16] = {0x01, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80};
  expect_numbers(test, &layout, rest, sizeof rest, 14 * 8, xbox_one_first_numbers,
    COUNT_OF(xbox_one_first_numbers));
  const uint8_t right[16] = {0x01, 0, 0x80, 0, 0x80, 0xff, 0xff, 0, 0x80, 0, 0, 0xff, 0x03};
  bt_pad_decode_hid(&layout, right, sizeof right, &state);
  expect(state.axes[BT_PAD_RX] == 255 && state.axes[BT_PAD_LT] == 0, test, "right stick");
  expect(state.buttons == 1u << BT_PAD_R2, test, "right trigger is R2");
}

static void test_playstation(void) {
  const char *test = "PlayStation";
  static struct bt_hid_layout layout;
  struct bt_pad_state state;
  expect(bt_hid_layout_parse(playstation_map, sizeof playstation_map, &layout) == 0, test,
    "parses");
  expect(layout.family == BT_HID_PLAYSTATION, test, "family");
  const uint8_t rest[10] = {0x01, 0x80, 0x80, 0x80, 0x80, 0x08};
  expect_numbers(test, &layout, rest, sizeof rest, 5 * 8 + 4, playstation_numbers,
    COUNT_OF(playstation_numbers));
  const uint8_t cross[10] = {0x01, 0x80, 0x80, 0x80, 0x80, 0x28};
  bt_pad_decode_hid(&layout, cross, sizeof cross, &state);
  expect(bt_pad_keys(&state) == 1u << BT_PAD_KEY_OK, test, "Cross is OK");
  const uint8_t vendor[78] = {0x31, 0x01};
  expect(bt_pad_decode_hid(&layout, vendor, sizeof vendor, &state) != 0, test,
    "a vendor report releases nothing");
}

static void test_change_detection(void) {
  const char *test = "change detection";
  uint8_t report[49] = {0x30, 0x00, 0x90, 0x00, 0x00, 0x00, 0x00, 0x08, 0x80, 0x00, 0x08, 0x80};
  struct bt_pad_state before;
  struct bt_pad_state after;
  bt_pad_decode_switch(report, sizeof report, &before);
  report[1] = 0x77;
  report[6] = 0x40;
  bt_pad_decode_switch(report, sizeof report, &after);
  expect(!bt_pad_changed(&before, &after), test, "timer and stick noise ignored");
  report[3] = 0x08;
  bt_pad_decode_switch(report, sizeof report, &after);
  expect(bt_pad_changed(&before, &after), test, "button press is a change");
}

static int has(const struct bt_pad_state *state, enum bt_pad_button button) {
  return (state->buttons & (1u << button)) != 0;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
