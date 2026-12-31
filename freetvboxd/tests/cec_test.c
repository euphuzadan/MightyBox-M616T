#include <stdio.h>
#include <string.h>
#include "cec_messages.h"
#include "remote.h"
#include "wrap_points.h"

#define BOX_LOGICAL 0x3
#define OTHER_LOGICAL 0x4

static int failures;

static void test_code_mapping(void);
static void test_frame_read(void);
static void test_queries_answered(void);
static void test_unknown_directed_opcode_aborted(void);
static void test_active_source_routing(void);
static void test_hold_repeats_arrows_only(void);
static void test_hold_ends_without_release(void);
static void test_hold_across_wraps(void);
static void test_hold_press_release_press(void);
static void test_hold_new_key_without_release(void);
static void test_tv_keys_never_learned(void);
static void test_panasonic_tv_detected(void);
static void test_viera_handshake(void);
static void test_viera_power_up(void);
static void test_other_tv_unchanged(void);
static void test_device_claim(void);
static void test_reboot_while_shown(void);
static void test_tv_power_followed(void);
static void test_viera_power_report_after_standby(void);
static void test_own_key_switches_tv(void);
static void test_tv_shows_box(void);
static void test_tv_off_ways_named(void);
static void test_tv_off_frames(void);
static int answer(struct cec_box *box, const struct cec_frame *frame, struct cec_reply *out);
static int has_opcode(const struct cec_reply *out, int count, uint8_t opcode);
static struct cec_box panasonic_box(void);
static struct cec_frame frame_of(uint8_t source, uint8_t destination, const uint8_t *bytes,
  unsigned length);
static struct cec_box awake_box(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_code_mapping();
  test_frame_read();
  test_queries_answered();
  test_unknown_directed_opcode_aborted();
  test_active_source_routing();
  test_tv_shows_box();
  test_hold_repeats_arrows_only();
  test_hold_ends_without_release();
  test_hold_across_wraps();
  test_hold_press_release_press();
  test_hold_new_key_without_release();
  test_tv_keys_never_learned();
  test_panasonic_tv_detected();
  test_viera_handshake();
  test_viera_power_up();
  test_other_tv_unchanged();
  test_device_claim();
  test_reboot_while_shown();
  test_tv_power_followed();
  test_viera_power_report_after_standby();
  test_own_key_switches_tv();
  test_tv_off_ways_named();
  test_tv_off_frames();
  if (failures) {
    printf("cec_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("cec_test: all passed\n");
  return 0;
}

static void test_code_mapping(void) {
  const char *test = "UI command codes";
  const struct {
    uint8_t code;
    enum ui_key key;
  } cases[] = {
    {0x00, UI_KEY_OK}, {0x01, UI_KEY_UP}, {0x02, UI_KEY_DOWN}, {0x03, UI_KEY_LEFT},
    {0x04, UI_KEY_RIGHT}, {0x09, UI_KEY_MENU}, {0x0a, UI_KEY_MENU}, {0x0b, UI_KEY_MENU},
    {0x0d, UI_KEY_BACK}, {0x20, UI_KEY_DIGIT_0}, {0x25, UI_KEY_DIGIT_5}, {0x29, UI_KEY_DIGIT_9},
    {0x30, UI_KEY_CHANNEL_UP}, {0x31, UI_KEY_CHANNEL_DOWN}, {0x35, UI_KEY_INFO},
    {0x44, UI_KEY_PLAY_PAUSE}, {0x45, UI_KEY_STOP}, {0x46, UI_KEY_PLAY_PAUSE},
    {0x47, UI_KEY_RECORD}, {0x48, UI_KEY_REWIND}, {0x49, UI_KEY_FAST_FORWARD},
    {0x53, UI_KEY_GUIDE}, {0x71, UI_KEY_BLUE}, {0x72, UI_KEY_RED}, {0x73, UI_KEY_GREEN},
    {0x74, UI_KEY_YELLOW}, {0x40, UI_KEY_POWER}, {0x6b, UI_KEY_POWER},
    {0x6c, UI_KEY_NONE}, {0x6d, UI_KEY_NONE}, {0x05, UI_KEY_NONE}, {0xff, UI_KEY_NONE},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    char what[64];
    snprintf(what, sizeof what, "code 0x%02x", cases[i].code);
    expect(cec_key_of_code(cases[i].code) == cases[i].key, test, what);
  }
}

static void test_frame_read(void) {
  const char *test = "frame read";
  struct cec_frame frame;
  const uint8_t from_tv[] = {0x00, BOX_LOGICAL, 0x44, 0x01};
  expect(cec_frame_read(from_tv + 2, 2, from_tv, BOX_LOGICAL, &frame), test, "TV frame read");
  expect(frame.source == 0 && frame.destination == BOX_LOGICAL, test, "addresses kept");
  expect(frame.opcode == 0x44 && frame.operand_count == 1 && frame.operands[0] == 0x01, test,
    "opcode and operand");
  const uint8_t own[] = {BOX_LOGICAL, 0x0f, 0x82, 0x10, 0x00};
  expect(!cec_frame_read(own + 2, 3, own, BOX_LOGICAL, &frame), test, "own frame dropped");
  const uint8_t odd[] = {0x7a, 0x99, 0x8f};
  expect(cec_frame_read(odd + 2, 1, odd, BOX_LOGICAL, &frame), test, "odd addresses still read");
  expect(frame.source == CEC_ADDRESS_TV && frame.destination == CEC_ADDRESS_UNKNOWN, test,
    "odd addresses fall back to the TV, destination unknown");
  expect(!cec_frame_read(odd + 2, 0, odd, BOX_LOGICAL, &frame), test, "empty frame dropped");
}

static void test_queries_answered(void) {
  const char *test = "queries answered";
  struct cec_box box = awake_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  const uint8_t vendor[] = {CEC_GIVE_DEVICE_VENDOR_ID};
  struct cec_frame frame = frame_of(0, BOX_LOGICAL, vendor, 1);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].opcode == CEC_DEVICE_VENDOR_ID &&
    out[0].destination == CEC_ADDRESS_BROADCAST && out[0].operand_count == 3, test,
    "vendor id broadcast");
  const uint8_t name[] = {CEC_GIVE_OSD_NAME};
  frame = frame_of(0, BOX_LOGICAL, name, 1);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].opcode == CEC_SET_OSD_NAME &&
    out[0].operand_count == 9 && !memcmp(out[0].operands, "MightyBox", 9), test, "OSD name");
  const uint8_t power[] = {CEC_GIVE_POWER_STATUS};
  frame = frame_of(0, BOX_LOGICAL, power, 1);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].operands[0] == 0x00, test, "power on");
  box.awake = 0;
  expect(cec_replies(&box, &frame, out) == 1 && out[0].operands[0] == 0x01, test,
    "power standby");
  box.awake = 1;
  const uint8_t physical[] = {CEC_GIVE_PHYSICAL_ADDRESS};
  frame = frame_of(0, BOX_LOGICAL, physical, 1);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].opcode == CEC_REPORT_PHYSICAL_ADDRESS &&
    out[0].operands[0] == 0x10 && out[0].operands[1] == 0x00 && out[0].operands[2] == 0x04, test,
    "physical address as a playback device");
  box.device_type = CEC_DEVICE_TYPE_TUNER;
  expect(cec_replies(&box, &frame, out) == 1 && out[0].operands[2] == 0x03, test,
    "physical address as a tuner");
  box.device_type = CEC_DEVICE_TYPE_PLAYBACK;
  const uint8_t menu[] = {CEC_MENU_REQUEST, 0x02};
  frame = frame_of(0, BOX_LOGICAL, menu, 2);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].opcode == CEC_MENU_STATUS &&
    out[0].operands[0] == 0x00, test, "menu activated");
  const uint8_t version[] = {CEC_GET_CEC_VERSION};
  frame = frame_of(0, BOX_LOGICAL, version, 1);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].operands[0] == 0x05, test, "version 1.4");
}

static void test_unknown_directed_opcode_aborted(void) {
  const char *test = "feature abort";
  struct cec_box box = awake_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  const uint8_t deck[] = {0x1a, 0x01};
  struct cec_frame frame = frame_of(0, BOX_LOGICAL, deck, 2);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].opcode == CEC_FEATURE_ABORT &&
    out[0].operands[0] == 0x1a && out[0].destination == 0, test, "directed unknown aborted");
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, deck, 2);
  expect(cec_replies(&box, &frame, out) == 0, test, "broadcast never aborted");
  frame = frame_of(0, CEC_ADDRESS_UNKNOWN, deck, 2);
  expect(cec_replies(&box, &frame, out) == 0, test, "unknown destination never aborted");
  const uint8_t key[] = {CEC_USER_CONTROL_PRESSED, 0x01};
  frame = frame_of(0, BOX_LOGICAL, key, 2);
  expect(cec_replies(&box, &frame, out) == 0, test, "key press never aborted");
  const uint8_t abort[] = {CEC_FEATURE_ABORT, 0x46, 0x00};
  frame = frame_of(0, BOX_LOGICAL, abort, 3);
  expect(cec_replies(&box, &frame, out) == 0, test, "feature abort never aborted");
}

static void test_active_source_routing(void) {
  const char *test = "active source";
  struct cec_box box = awake_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  const uint8_t request[] = {CEC_REQUEST_ACTIVE_SOURCE};
  struct cec_frame frame = frame_of(0, CEC_ADDRESS_BROADCAST, request, 1);
  expect(cec_replies(&box, &frame, out) == 0, test, "not active: request not answered");
  const uint8_t path_to_box[] = {CEC_SET_STREAM_PATH, 0x10, 0x00};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, path_to_box, 3);
  cec_follow_route(&box, &frame);
  expect(box.active, test, "stream path to the box makes it active");
  int count = cec_replies(&box, &frame, out);
  expect(count == 2 && out[0].opcode == CEC_ACTIVE_SOURCE, test,
    "stream path answered with active source");
  expect(count == 2 && out[1].opcode == CEC_MENU_STATUS && out[1].destination == CEC_ADDRESS_TV &&
    out[1].operand_count == 1 && out[1].operands[0] == 0x00, test,
    "active source followed by menu activated to the TV");
  box.awake = 0;
  expect(cec_replies(&box, &frame, out) == 0, test, "standby: stream path not answered");
  box.awake = 1;
  const uint8_t other[] = {CEC_ACTIVE_SOURCE, 0x20, 0x00};
  frame = frame_of(OTHER_LOGICAL, CEC_ADDRESS_BROADCAST, other, 3);
  cec_follow_route(&box, &frame);
  expect(!box.active, test, "another active source clears it");
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, request, 1);
  expect(cec_replies(&box, &frame, out) == 0, test, "TV on another input: no active source");
  const uint8_t routing[] = {CEC_ROUTING_CHANGE, 0x20, 0x00, 0x10, 0x00};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, routing, 5);
  cec_follow_route(&box, &frame);
  expect(box.active, test, "routing change to the box makes it active");
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, request, 1);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].opcode == CEC_ACTIVE_SOURCE, test,
    "active: request answered with active source alone");
}

static void test_hold_repeats_arrows_only(void) {
  const char *test = "hold repeats";
  struct cec_hold hold = {0};
  expect(cec_hold_press(&hold, 0x02, 1000) == UI_KEY_DOWN, test, "Down fires");
  expect(cec_hold_press(&hold, 0x02, 1300) == UI_KEY_NONE, test, "no repeat before 500 ms");
  expect(cec_hold_press(&hold, 0x02, 1600) == UI_KEY_DOWN, test, "Down repeats after 500 ms");
  expect(cec_hold_press(&hold, 0x02, 1700) == UI_KEY_NONE, test, "repeat waits 150 ms");
  expect(cec_hold_press(&hold, 0x02, 1900) == UI_KEY_DOWN, test, "Down repeats again");
  cec_hold_release(&hold);
  expect(cec_hold_press(&hold, 0x00, 3000) == UI_KEY_OK, test, "OK fires");
  for (uint32_t at = 3400; at <= 5000; at += 400) {
    expect(cec_hold_press(&hold, 0x00, at) == UI_KEY_NONE, test, "held OK fires once");
  }
  cec_hold_release(&hold);
  expect(cec_hold_press(&hold, 0x25, 6000) == UI_KEY_DIGIT_5, test, "digit fires");
  expect(cec_hold_press(&hold, 0x25, 6400) == UI_KEY_NONE, test, "held digit fires once");
}

static void test_hold_across_wraps(void) {
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    const char *test = wrap_points[i].name;
    const int64_t at = wrap_points[i].ms;
    struct cec_hold hold = {0};
    expect(cec_hold_press(&hold, 0x02, at - 300) == UI_KEY_DOWN, test, "Down fires");
    expect(cec_hold_press(&hold, 0x02, at) == UI_KEY_NONE, test, "no repeat across the wrap");
    expect(cec_hold_press(&hold, 0x02, at + 300) == UI_KEY_DOWN, test, "repeat across the wrap");
    expect(cec_hold_press(&hold, 0x02, at + 400) == UI_KEY_NONE, test, "repeat waits");
  }
}

static void test_hold_ends_without_release(void) {
  const char *test = "hold without release";
  struct cec_hold hold = {0};
  expect(cec_hold_press(&hold, 0x01, 1000) == UI_KEY_UP, test, "Up fires");
  expect(cec_hold_press(&hold, 0x01, 1700) == UI_KEY_UP, test,
    "a press after a 700 ms gap is a new press");
  expect(cec_hold_press(&hold, 0x01, 1900) == UI_KEY_NONE, test, "new hold waits again");
  uint32_t at = 2000;
  int fired = 0;
  for (; at <= 40000; at += 400) fired += cec_hold_press(&hold, 0x01, at) == UI_KEY_UP;
  expect(fired < 80, test, "repeats stop after the limit");
  expect(cec_hold_press(&hold, 0x01, at) == UI_KEY_NONE, test, "still nothing past the limit");
}

static void test_hold_press_release_press(void) {
  const char *test = "press, release, press";
  struct cec_hold hold = {0};
  expect(cec_hold_press(&hold, 0x00, 1000) == UI_KEY_OK, test, "first OK");
  cec_hold_release(&hold);
  expect(cec_hold_press(&hold, 0x00, 1100) == UI_KEY_OK, test, "second OK");
}

static void test_hold_new_key_without_release(void) {
  const char *test = "new key without release";
  struct cec_hold hold = {0};
  expect(cec_hold_press(&hold, 0x01, 1000) == UI_KEY_UP, test, "Up");
  expect(cec_hold_press(&hold, 0x00, 1100) == UI_KEY_OK, test, "OK straight after");
  expect(cec_hold_press(&hold, 0x01, 1200) == UI_KEY_UP, test, "Up again");
}

static void test_tv_keys_never_learned(void) {
  const char *test = "TV keys never learned";
  remote_load("build/tests/cec-remote-keys-missing");
  remote_learning_restart();
  const uint32_t up = REMOTE_TV_KEY_TAG | UI_KEY_UP;
  expect(remote_code_is_key(up) && remote_code_is_tv_key(up), test, "TV tag is a key tag");
  expect(!remote_code_is_tv_key(REMOTE_KEY_TAG | UI_KEY_UP), test, "Bluetooth tag is not TV");
  expect(remote_translate(up) == UI_KEY_UP, test, "TV key translates");
  expect(remote_learn_code(up) == 0 && remote_learning_wanted() == UI_KEY_UP, test,
    "setting up again refuses a TV key");
  expect(remote_learning_cancels(REMOTE_TV_KEY_TAG | UI_KEY_EXIT), test, "TV Exit cancels");
  remote_learning_cancel();
}

static void test_panasonic_tv_detected(void) {
  const char *test = "Panasonic TV detected";
  struct cec_box box = awake_box();
  const uint8_t vendor[] = {CEC_DEVICE_VENDOR_ID, 0x00, 0x80, 0x45};
  struct cec_frame frame = frame_of(0, CEC_ADDRESS_BROADCAST, vendor, 4);
  cec_follow_tv(&box, &frame);
  expect(box.tv_panasonic, test, "TV vendor id 00 80 45");
  const uint8_t apple[] = {CEC_DEVICE_VENDOR_ID, 0x00, 0x10, 0xfa};
  frame = frame_of(OTHER_LOGICAL, CEC_ADDRESS_BROADCAST, apple, 4);
  cec_follow_tv(&box, &frame);
  expect(box.tv_panasonic, test, "another device's vendor id ignored");
  box = awake_box();
  const uint8_t viera[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x00, 0x00};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, viera, 7);
  cec_follow_tv(&box, &frame);
  expect(box.tv_panasonic, test, "VIERA Link vendor command");
  box.capabilities_sent = 1;
  const uint8_t down[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x01, 0x10};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, down, 7);
  cec_follow_tv(&box, &frame);
  expect(!box.capabilities_sent, test, "TV power down resets capabilities");
  box.capabilities_sent = 1;
  const uint8_t standby[] = {CEC_STANDBY};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, standby, 1);
  cec_follow_tv(&box, &frame);
  expect(!box.capabilities_sent, test, "TV standby resets capabilities");
}

static void test_viera_handshake(void) {
  const char *test = "VIERA Link handshake";
  struct cec_box box = panasonic_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  const uint8_t vendor[] = {CEC_GIVE_DEVICE_VENDOR_ID};
  struct cec_frame frame = frame_of(0, BOX_LOGICAL, vendor, 1);
  int count = cec_replies(&box, &frame, out);
  expect(count == 2 && out[0].opcode == CEC_DEVICE_VENDOR_ID && out[0].operands[0] == 0x00 &&
    out[0].operands[1] == 0x80 && out[0].operands[2] == 0x45, test, "Panasonic vendor id");
  expect(count == 2 && out[1].opcode == CEC_VENDOR_COMMAND && out[1].destination == 0 &&
    out[1].operand_count == 12 && out[1].operands[0] == 0x10 && out[1].operands[1] == 0x02 &&
    out[1].operands[11] == 0x32, test, "capabilities after the vendor id");
  const uint8_t physical[] = {CEC_GIVE_PHYSICAL_ADDRESS};
  frame = frame_of(0, BOX_LOGICAL, physical, 1);
  count = cec_replies(&box, &frame, out);
  expect(count == 2 && out[0].opcode == CEC_REPORT_PHYSICAL_ADDRESS &&
    out[0].operands[2] == 0x04 && out[1].opcode == CEC_VENDOR_COMMAND, test,
    "physical address as a playback device, then capabilities");
  box.capabilities_sent = 1;
  expect(cec_replies(&box, &frame, out) == 1, test, "capabilities sent once per power up");
  const uint8_t check[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x06, 0x05};
  frame = frame_of(0, BOX_LOGICAL, check, 6);
  expect(cec_replies(&box, &frame, out) == 0, test, "source check not aborted");
  box.active = 1;
  count = cec_replies(&box, &frame, out);
  expect(count == 2 && out[0].opcode == CEC_ACTIVE_SOURCE && out[0].operands[0] == 0x10 &&
    out[1].opcode == CEC_MENU_STATUS && out[1].operands[0] == 0x00, test,
    "source check answered with active source and menu activated");
  const uint8_t ask[] = {CEC_VENDOR_COMMAND, 0x10, 0x01, 0x05};
  frame = frame_of(0, BOX_LOGICAL, ask, 4);
  count = cec_replies(&box, &frame, out);
  expect(count == 3 && out[0].opcode == CEC_VENDOR_COMMAND &&
    out[1].opcode == CEC_ACTIVE_SOURCE && out[2].opcode == CEC_MENU_STATUS, test,
    "capabilities query answered");
  const uint8_t other[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x30};
  frame = frame_of(0, BOX_LOGICAL, other, 5);
  expect(cec_replies(&box, &frame, out) == 0, test, "other VIERA command not aborted");
  box.capabilities_sent = 0;
  const uint8_t power_on[] = {CEC_REPORT_POWER_STATUS, 0x00};
  frame = frame_of(0, BOX_LOGICAL, power_on, 2);
  count = cec_replies(&box, &frame, out);
  expect(count == 1 && out[0].opcode == CEC_VENDOR_COMMAND, test,
    "TV already on: capabilities sent");
  box.active = 0;
  const uint8_t tv_vendor[] = {CEC_DEVICE_VENDOR_ID, 0x00, 0x80, 0x45};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, tv_vendor, 4);
  count = cec_replies(&box, &frame, out);
  expect(count == 1 && out[0].opcode == CEC_VENDOR_COMMAND, test,
    "TV vendor id broadcast: capabilities sent");
  box.capabilities_sent = 1;
  expect(cec_replies(&box, &frame, out) == 0, test, "TV vendor id again: nothing sent");
  box.active = 1;
  expect(cec_replies(&box, &frame, out) == 0, test,
    "TV vendor id after a poll never sends Active Source");
  box.active = 0;
  const uint8_t power_off[] = {CEC_REPORT_POWER_STATUS, 0x01};
  frame = frame_of(0, BOX_LOGICAL, power_off, 2);
  expect(cec_replies(&box, &frame, out) == 0, test, "TV in standby: nothing sent");
}

static void test_viera_power_up(void) {
  const char *test = "VIERA Link power up";
  struct cec_box box = panasonic_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  const uint8_t up[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x00, 0x00};
  struct cec_frame frame = frame_of(0, CEC_ADDRESS_BROADCAST, up, 7);
  int count = cec_replies(&box, &frame, out);
  expect(count == 1 && out[0].opcode == CEC_VENDOR_COMMAND, test, "capabilities on power up");
  box.active = 1;
  count = cec_replies(&box, &frame, out);
  expect(count == 3 && has_opcode(out, count, CEC_ACTIVE_SOURCE) &&
    has_opcode(out, count, CEC_MENU_STATUS), test, "activation again on power up");
  box.awake = 0;
  count = cec_replies(&box, &frame, out);
  expect(count == 1 && !has_opcode(out, count, CEC_ACTIVE_SOURCE), test,
    "standby box never claims the TV");
  const uint8_t down[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x01, 0x10};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, down, 7);
  expect(cec_replies(&box, &frame, out) == 0, test, "power down sends nothing");
}

static void test_other_tv_unchanged(void) {
  const char *test = "other TV unchanged";
  struct cec_box box = awake_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  const uint8_t vendor[] = {CEC_GIVE_DEVICE_VENDOR_ID};
  struct cec_frame frame = frame_of(0, BOX_LOGICAL, vendor, 1);
  expect(cec_replies(&box, &frame, out) == 1 && out[0].operands[1] == 0x10 &&
    out[0].operands[2] == 0x18, test, "own vendor id, no capabilities");
  const uint8_t physical[] = {CEC_GIVE_PHYSICAL_ADDRESS};
  frame = frame_of(0, BOX_LOGICAL, physical, 1);
  expect(cec_replies(&box, &frame, out) == 1, test, "physical address alone");
  const uint8_t up[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x00, 0x00};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, up, 7);
  expect(cec_replies(&box, &frame, out) == 0, test, "broadcast vendor command ignored");
  const uint8_t power_on[] = {CEC_REPORT_POWER_STATUS, 0x00};
  frame = frame_of(0, BOX_LOGICAL, power_on, 2);
  expect(cec_replies(&box, &frame, out) == 0, test, "power status sends nothing");
}

static void test_device_claim(void) {
  const char *test = "device claim";
  struct cec_claim claim = cec_claim_of_name(NULL);
  expect(claim.device_type == 0x04 && claim.logical == 0x8, test, "default is playback 2");
  claim = cec_claim_of_name("playback");
  expect(claim.device_type == 0x04 && claim.logical == 0x8, test, "playback is playback 2");
  claim = cec_claim_of_name("recorder");
  expect(claim.device_type == 0x01 && claim.logical == 0x1, test, "recorder is recorder 1");
  claim = cec_claim_of_name("tuner");
  expect(claim.device_type == 0x03 && claim.logical == CEC_ADDRESS_UNKNOWN, test,
    "tuner keeps the polled address");
  claim = cec_claim_of_name("nonsense");
  expect(claim.device_type == 0x04 && claim.logical == 0x8, test, "unknown name is playback 2");
}

static void test_reboot_while_shown(void) {
  const char *test = "reboot while shown";
  struct cec_box box = awake_box();
  box.active = 1;
  struct cec_reply out[CEC_REPLY_LIMIT];
  const uint8_t check[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x06, 0x05};
  struct cec_frame frame = frame_of(0, BOX_LOGICAL, check, 6);
  const int count = answer(&box, &frame, out);
  expect(box.tv_panasonic, test, "source check marks the TV as Panasonic");
  expect(count == 2 && out[0].opcode == CEC_ACTIVE_SOURCE && out[1].opcode == CEC_MENU_STATUS,
    test, "first source check after a reboot answered with activation");
  box.active = 0;
  expect(answer(&box, &frame, out) == 0, test, "not shown: source check not answered");
}

static void test_tv_power_followed(void) {
  const char *test = "TV power followed";
  struct cec_box box = awake_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  expect(box.tv_power == CEC_TV_POWER_UNKNOWN, test, "unknown at start");
  const uint8_t power_on[] = {CEC_REPORT_POWER_STATUS, 0x00};
  struct cec_frame frame = frame_of(0, BOX_LOGICAL, power_on, 2);
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_ON, test, "first power report");
  const uint8_t turning_on[] = {CEC_REPORT_POWER_STATUS, 0x02};
  frame = frame_of(0, BOX_LOGICAL, turning_on, 2);
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_ON, test, "turning on keeps the last state");
  const uint8_t standby[] = {CEC_STANDBY};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, standby, 1);
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_STANDBY, test, "TV standby broadcast");
  const uint8_t up[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x00, 0x00};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, up, 7);
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_ON, test, "VIERA power up");
  const uint8_t down[] = {CEC_VENDOR_COMMAND_WITH_ID, 0x00, 0x80, 0x45, 0x20, 0x01, 0x10};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, down, 7);
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_STANDBY, test, "VIERA power down");
  const uint8_t power_off[] = {CEC_REPORT_POWER_STATUS, 0x01};
  frame = frame_of(0, BOX_LOGICAL, power_off, 2);
  box.tv_power = CEC_TV_POWER_ON;
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_STANDBY, test, "standby power report");
  frame = frame_of(4, BOX_LOGICAL, power_on, 2);
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_STANDBY, test, "other devices' power ignored");
  const uint8_t vendor[] = {CEC_DEVICE_VENDOR_ID, 0x00, 0x00, 0xf0};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, vendor, 4);
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_STANDBY, test, "a maker number is not a sign of use");
  const uint8_t path[] = {CEC_SET_STREAM_PATH, box.physical[0], box.physical[1]};
  frame = frame_of(0, CEC_ADDRESS_BROADCAST, path, 3);
  answer(&box, &frame, out);
  expect(box.tv_power == CEC_TV_POWER_UNKNOWN && cec_tv_shows_box(&box), test,
    "a silent TV that chooses the box again is no longer in standby");
}

static void test_viera_power_report_after_standby(void) {
  const char *test = "VIERA power report after standby";
  struct cec_box box = panasonic_box();
  box.active = 1;
  box.capabilities_sent = 1;
  struct cec_reply out[CEC_REPLY_LIMIT];
  const uint8_t power_on[] = {CEC_REPORT_POWER_STATUS, 0x00};
  struct cec_frame frame = frame_of(0, BOX_LOGICAL, power_on, 2);
  expect(answer(&box, &frame, out) == 0, test,
    "first power on report after start sends no Active Source");
  const uint8_t power_off[] = {CEC_REPORT_POWER_STATUS, 0x01};
  frame = frame_of(0, BOX_LOGICAL, power_off, 2);
  answer(&box, &frame, out);
  frame = frame_of(0, BOX_LOGICAL, power_on, 2);
  const int count = answer(&box, &frame, out);
  expect(!has_opcode(out, count, CEC_ACTIVE_SOURCE), test,
    "power on report after standby sends no Active Source");
  box = awake_box();
  box.active = 1;
  frame = frame_of(0, BOX_LOGICAL, power_on, 2);
  expect(answer(&box, &frame, out) == 0, test, "other TV: power report sends nothing");
}

static void test_tv_shows_box(void) {
  struct cec_box box = awake_box();
  box.active = 1;
  box.route_heard = 0;
  expect(!cec_tv_shows_box(&box), "shows box", "an input read from the saved file is not trusted");
  const uint8_t ours[] = {CEC_ACTIVE_SOURCE, box.physical[0], box.physical[1]};
  const uint8_t console[] = {CEC_ACTIVE_SOURCE, 0x30, 0x00};
  const uint8_t tuner[] = {CEC_ACTIVE_SOURCE, 0x00, 0x00};
  const struct cec_frame ours_frame = frame_of(4, CEC_ADDRESS_BROADCAST, ours, sizeof ours);
  const struct cec_frame console_frame = frame_of(8, CEC_ADDRESS_BROADCAST, console,
    sizeof console);
  const struct cec_frame tuner_frame = frame_of(CEC_ADDRESS_TV, CEC_ADDRESS_BROADCAST, tuner,
    sizeof tuner);
  cec_follow_route(&box, &ours_frame);
  expect(cec_tv_shows_box(&box), "shows box", "the TV shows the box");
  cec_follow_route(&box, &console_frame);
  expect(!cec_tv_shows_box(&box), "shows box", "the TV shows a games console");
  cec_follow_route(&box, &ours_frame);
  cec_follow_route(&box, &tuner_frame);
  expect(!cec_tv_shows_box(&box), "shows box", "the TV shows its own tuner");
  const struct cec_reply question = cec_ask_active_source();
  expect(question.opcode == CEC_REQUEST_ACTIVE_SOURCE &&
    question.destination == CEC_ADDRESS_BROADCAST && !question.operand_count, "shows box",
    "the question goes to every device");
}

static void test_own_key_switches_tv(void) {
  const char *test = "own key switches TV";
  struct cec_box box = awake_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  int count = cec_own_key_replies(&box, out);
  expect(count == 2 && out[0].opcode == CEC_ACTIVE_SOURCE &&
    out[0].destination == CEC_ADDRESS_BROADCAST && out[0].operands[0] == 0x10 &&
    out[1].opcode == CEC_MENU_STATUS && out[1].destination == CEC_ADDRESS_TV, test,
    "TV power unknown: activation sent");
  expect(box.active, test, "box becomes active");
  expect(cec_own_key_replies(&box, out) == 0, test, "already active: nothing resent");
  box.active = 0;
  box.tv_power = CEC_TV_POWER_STANDBY;
  expect(cec_own_key_replies(&box, out) == 0 && !box.active, test, "TV in standby: nothing sent");
  box.tv_power = CEC_TV_POWER_ON;
  box.awake = 0;
  expect(cec_own_key_replies(&box, out) == 0 && !box.active, test,
    "box in standby: nothing sent");
  box.awake = 1;
  box.tv_panasonic = 1;
  count = cec_own_key_replies(&box, out);
  expect(count == 2 && box.active, test, "Panasonic TV on: activation sent");
}

static void test_tv_off_ways_named(void) {
  const char *test = "TV off ways named";
  const struct cec_tv_off_way way = cec_tv_off_default();
  expect(!strcmp(way.name, "broadcast") && way.frames == CEC_TV_OFF_BROADCAST && !way.after_mute,
    test, "default is a broadcast Standby before the picture mute");
  const struct cec_tv_off_way *old = cec_tv_off_way_of_name("direct-after-mute");
  expect(old && old->frames == CEC_TV_OFF_DIRECT && old->after_mute, test,
    "old behaviour kept as direct after the mute");
  const char *names[] = {"broadcast", "inactive-then-direct", "active-then-direct",
    "power-off-key"};
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    const struct cec_tv_off_way *found = cec_tv_off_way_of_name(names[i]);
    expect(found && !strcmp(found->name, names[i]) && !found->after_mute, test, names[i]);
  }
  expect(!cec_tv_off_way_of_name("nonsense"), test, "unknown name refused");
  expect(!cec_tv_off_way_of_name(""), test, "empty name refused");
  expect(!cec_tv_off_way_of_name(NULL), test, "missing name refused");
}

static void test_tv_off_frames(void) {
  const char *test = "TV off frames";
  const struct cec_box box = awake_box();
  struct cec_reply out[CEC_REPLY_LIMIT];
  int count = cec_tv_off_replies(CEC_TV_OFF_DIRECT, &box, out);
  expect(count == 1 && out[0].destination == CEC_ADDRESS_TV && out[0].opcode == CEC_STANDBY &&
    out[0].operand_count == 0, test, "direct Standby to the TV");
  count = cec_tv_off_replies(CEC_TV_OFF_BROADCAST, &box, out);
  expect(count == 1 && out[0].destination == CEC_ADDRESS_BROADCAST &&
    out[0].opcode == CEC_STANDBY, test, "broadcast Standby");
  count = cec_tv_off_replies(CEC_TV_OFF_INACTIVE_THEN_DIRECT, &box, out);
  expect(count == 2 && out[0].opcode == CEC_INACTIVE_SOURCE &&
    out[0].destination == CEC_ADDRESS_TV && out[0].operand_count == 2 &&
    out[0].operands[0] == 0x10 && out[0].operands[1] == 0x00 && out[1].opcode == CEC_STANDBY &&
    out[1].destination == CEC_ADDRESS_TV, test, "Inactive Source with our address, then Standby");
  count = cec_tv_off_replies(CEC_TV_OFF_ACTIVE_THEN_DIRECT, &box, out);
  expect(count == 2 && out[0].opcode == CEC_ACTIVE_SOURCE &&
    out[0].destination == CEC_ADDRESS_BROADCAST && out[0].operands[0] == 0x10 &&
    out[1].opcode == CEC_STANDBY && out[1].destination == CEC_ADDRESS_TV, test,
    "Active Source broadcast, then Standby");
  count = cec_tv_off_replies(CEC_TV_OFF_POWER_OFF_KEY, &box, out);
  expect(count == 2 && out[0].opcode == CEC_USER_CONTROL_PRESSED &&
    out[0].operand_count == 1 && out[0].operands[0] == 0x6c &&
    out[1].opcode == CEC_USER_CONTROL_RELEASED && out[1].operand_count == 0, test,
    "Power Off Function key press and release");
}

static int answer(struct cec_box *box, const struct cec_frame *frame, struct cec_reply *out) {
  cec_follow_route(box, frame);
  cec_follow_tv(box, frame);
  return cec_replies(box, frame, out);
}

static int has_opcode(const struct cec_reply *out, int count, uint8_t opcode) {
  for (int i = 0; i < count; i++) {
    if (out[i].opcode == opcode) return 1;
  }
  return 0;
}

static struct cec_box panasonic_box(void) {
  struct cec_box box = awake_box();
  box.tv_panasonic = 1;
  return box;
}

static struct cec_frame frame_of(uint8_t source, uint8_t destination, const uint8_t *bytes,
  unsigned length) {
  struct cec_frame frame = {source, destination, bytes[0], {0}, length - 1};
  memcpy(frame.operands, bytes + 1, length - 1);
  return frame;
}

static struct cec_box awake_box(void) {
  return (struct cec_box){.logical = BOX_LOGICAL, .device_type = CEC_DEVICE_TYPE_PLAYBACK,
    .physical = {0x10, 0x00}, .awake = 1};
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
