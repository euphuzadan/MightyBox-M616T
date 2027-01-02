#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "bluetooth.h"
#include "bt_bond.h"
#include "bt_connect_scan.h"
#include "bt_gatt_cache.h"
#include "bt_keymap.h"
#include "key_dedupe.h"
#include "wrap_points.h"
#include "remote.h"

#define BOND_PATH test_file_path(bond_path, "remote.bond")
#define GATT_PATH test_file_path(gatt_path, "remote.gatt")
#define SERVER_IMAGE_PATH test_file_path(server_image_path, "bsa_server.mem")
#define SERVER_PATH "vendor-harvest/home/hybroad/bin/bsa_server"
#define SERVER_LOAD_ADDRESS 0x10000
#define CAPTURE_HEADER 8
#define CAPTURE_MESSAGE 276
#define CAPTURE_DESCRIPTOR_MESSAGE 818

static int failures;
static char bond_path[64];
static char gatt_path[64];
static char server_image_path[64];

static const char *test_file_path(char path[64], const char *name) {
  if (!path[0]) snprintf(path, 64, "build/tests/%d-%s", (int)getpid(), name);
  return path;
}

static void test_consumer_keys(void);
static void test_keyboard_digits(void);
static void test_unknown_and_voice_reports(void);
static void test_key_names(void);
static void test_bond_round_trip(void);
static void test_bond_rejects_bad_files(void);
static void test_bond_from_capture(void);
static void test_dedupe(void);
static void test_one_press_by_both_ways(void);
static void test_held_key_beside_another(void);
static void test_same_key_from_each_source(void);
static void test_no_digits_in_the_log(void);
static int used_presses(enum ui_key key);
static const struct remote_signal *press_at(int64_t at_ms);
static void test_remote_tagged_keys(void);
static void test_state_message(void);
static void test_game_pad_messages(void);
static void test_gatt_cache_chunks(void);
static void test_gatt_cache_capture(void);
static void test_gatt_cache_file(void);
static void test_connect_scan(void);
static void test_voice_descriptor(void);
static int make_server_image(void);
static void put_u16(const char *path, uint32_t address, uint16_t value);
static void fill_attrs(uint8_t *attrs, int count, int first);
static void write_text(const char *path, const char *text);
static size_t add_capture(uint8_t *out, size_t used, uint32_t event, uint32_t size,
  const uint8_t *message);
static enum ui_key pressed_key(const uint8_t *report, size_t length, struct bt_key_state *state);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_voice_descriptor();
  test_consumer_keys();
  test_keyboard_digits();
  test_unknown_and_voice_reports();
  test_key_names();
  test_bond_round_trip();
  test_bond_rejects_bad_files();
  test_bond_from_capture();
  test_dedupe();
  test_one_press_by_both_ways();
  test_held_key_beside_another();
  test_same_key_from_each_source();
  test_no_digits_in_the_log();
  test_remote_tagged_keys();
  test_state_message();
  test_game_pad_messages();
  test_gatt_cache_chunks();
  test_gatt_cache_capture();
  test_gatt_cache_file();
  test_connect_scan();
  remove(BOND_PATH);
  if (failures) {
    printf("bluetooth_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("bluetooth_test: all passed\n");
  return 0;
}

static void test_consumer_keys(void) {
  const char *test = "consumer keys from the capture";
  struct bt_key_state state = {0};
  const struct {
    uint8_t low;
    uint8_t high;
    enum ui_key key;
  } presses[] = {
    {0x42, 0, UI_KEY_UP}, {0x43, 0, UI_KEY_DOWN}, {0x44, 0, UI_KEY_LEFT},
    {0x45, 0, UI_KEY_RIGHT}, {0x41, 0, UI_KEY_OK}, {0x24, 0x02, UI_KEY_BACK},
    {0x94, 0, UI_KEY_EXIT}, {0x69, 0, UI_KEY_RED}, {0x6a, 0, UI_KEY_GREEN},
    {0x6c, 0, UI_KEY_YELLOW}, {0x6b, 0, UI_KEY_BLUE}, {0x8d, 0, UI_KEY_GUIDE},
    {0x9c, 0, UI_KEY_CHANNEL_UP}, {0xe9, 0, UI_KEY_VOLUME_UP}, {0x30, 0, UI_KEY_POWER},
  };
  for (size_t i = 0; i < sizeof presses / sizeof presses[0]; i++) {
    const uint8_t press[] = {BT_REPORT_CONSUMER, presses[i].low, presses[i].high};
    expect(pressed_key(press, sizeof press, &state) == presses[i].key, test, "press maps");
    const uint8_t release[] = {BT_REPORT_CONSUMER, 0, 0};
    struct bt_key_change changes[BT_CHANGE_LIMIT];
    const int count = bt_keymap_report(&state, release, sizeof release, changes, BT_CHANGE_LIMIT);
    expect(count == 1 && !changes[0].pressed, test, "release reported once");
  }
  const uint8_t held[] = {BT_REPORT_CONSUMER, 0x42, 0};
  pressed_key(held, sizeof held, &state);
  struct bt_key_change changes[BT_CHANGE_LIMIT];
  expect(bt_keymap_report(&state, held, sizeof held, changes, BT_CHANGE_LIMIT) == 0, test,
    "a repeated report is not a new press");
}

static void test_keyboard_digits(void) {
  const char *test = "keyboard digits";
  struct bt_key_state state = {0};
  const uint8_t one[] = {BT_REPORT_KEYBOARD, 0, 0, 0x1e, 0, 0, 0, 0, 0};
  expect(pressed_key(one, sizeof one, &state) == UI_KEY_DIGIT_1, test, "1 is 0x1e");
  const uint8_t two[] = {BT_REPORT_KEYBOARD, 0, 0, 0x1f, 0, 0, 0, 0, 0};
  struct bt_key_change changes[BT_CHANGE_LIMIT];
  const int count = bt_keymap_report(&state, two, sizeof two, changes, BT_CHANGE_LIMIT);
  expect(count == 2 && !changes[0].pressed && changes[1].pressed, test,
    "rolling 1 to 2 releases 1 then presses 2");
  expect(bt_keymap_key(changes[1].page, changes[1].usage) == UI_KEY_DIGIT_2, test, "2 is 0x1f");
  expect(bt_keymap_key(BT_USAGE_PAGE_KEYBOARD, 0x27) == UI_KEY_DIGIT_0, test, "0 is 0x27");
  expect(bt_keymap_key(BT_USAGE_PAGE_KEYBOARD, 0x71) == UI_KEY_TEXT, test, "Text is 0x71");
  expect(bt_keymap_key(BT_USAGE_PAGE_KEYBOARD, 0x83) == UI_KEY_NUMBER_MODE, test,
    "123 is 0x83");
  const uint8_t rollover[] = {BT_REPORT_KEYBOARD, 0, 0, 1, 1, 1, 1, 1, 1};
  expect(bt_keymap_report(&state, rollover, sizeof rollover, changes, BT_CHANGE_LIMIT) == 0, test,
    "roll-over error reports are ignored");
}

static void test_unknown_and_voice_reports(void) {
  const char *test = "unknown and voice reports";
  struct bt_key_state state = {0};
  const uint8_t unknown[] = {BT_REPORT_KEYBOARD, 0, 0, 0x73, 0, 0, 0, 0, 0};
  struct bt_key_change changes[BT_CHANGE_LIMIT];
  const int count = bt_keymap_report(&state, unknown, sizeof unknown, changes, BT_CHANGE_LIMIT);
  expect(count == 1 && changes[0].usage == 0x73, test, "unknown usage is still reported");
  expect(bt_keymap_key(changes[0].page, changes[0].usage) == UI_KEY_NONE, test,
    "unknown usage has no key");
  const uint8_t voice[] = {BT_REPORT_VOICE, 0xaa, 0x55, 0xff, 0};
  expect(bt_keymap_report(&state, voice, sizeof voice, changes, BT_CHANGE_LIMIT) == 0, test,
    "voice frames are not keys");
}

static void test_key_names(void) {
  const char *test = "key names";
  for (int key = UI_KEY_NONE + 1; key < UI_KEY_COUNT; key++) {
    const char *name = bt_keymap_name((enum ui_key)key);
    expect(name[0] != 0, test, "every key has a name");
    expect(bt_keymap_key_by_name(name) == (enum ui_key)key, test, "names round trip");
  }
  expect(bt_keymap_key_by_name("nonsense") == UI_KEY_NONE, test, "unknown name");
  expect(bt_keymap_repeats(UI_KEY_DOWN) && bt_keymap_repeats(UI_KEY_CHANNEL_UP), test,
    "arrows and channel keys repeat while held");
  expect(!bt_keymap_repeats(UI_KEY_POWER) && !bt_keymap_repeats(UI_KEY_OK) &&
    !bt_keymap_repeats(UI_KEY_RECORD) && !bt_keymap_repeats(UI_KEY_DIGIT_1), test,
    "Power, OK, Record and digits fire once");
}

static void test_bond_round_trip(void) {
  const char *test = "bond round trip";
  struct bt_bond bond = {0};
  bt_address_parse("12:34:56:78:9a:bc", bond.address);
  bond.device_type = BT_DEVICE_TYPE_BLE;
  snprintf(bond.name, sizeof bond.name, "Test remote");
  uint8_t value[BT_KEY_VALUE_BYTES];
  for (int i = 0; i < BT_KEY_VALUE_BYTES; i++) value[i] = (uint8_t)(i + 1);
  bt_bond_add_key(&bond, BT_KEY_PENC, value);
  bt_bond_add_key(&bond, BT_KEY_LENC, value);
  bond.sub_class = 0x80;
  bond.attr_mask = 0x1234;
  bond.descriptor_length = 3;
  memcpy(bond.descriptor, "\x05\x0c\x09", 3);
  expect(bt_bond_write(BOND_PATH, &bond) == 0, test, "writes");
  struct bt_bond read;
  expect(bt_bond_read(BOND_PATH, &read) == 0, test, "reads");
  expect(!memcmp(&read, &bond, sizeof bond), test, "every field survives");
}

static void test_bond_rejects_bad_files(void) {
  const char *test = "bond rejects bad files";
  struct bt_bond bond;
  remove(BOND_PATH);
  expect(bt_bond_read(BOND_PATH, &bond) != 0, test, "missing file");
  write_text(BOND_PATH, "version 1\naddress 12:34:56:78:9a:bc\ndevice_type 2\nkeys 01\n"
    "penc 00\n");
  expect(bt_bond_read(BOND_PATH, &bond) != 0, test, "short key");
  write_text(BOND_PATH, "version 2\naddress 12:34:56:78:9a:bc\ndevice_type 2\nkeys 01\n");
  expect(bt_bond_read(BOND_PATH, &bond) != 0, test, "unknown version");
  write_text(BOND_PATH, "version 1\naddress 12:34:56:78:9a:bc\ndevice_type 2\nkeys 00\n");
  expect(bt_bond_read(BOND_PATH, &bond) != 0, test, "no encryption key");
  expect(bond.key_mask == 0 && bond.address[0] == 0, test, "failed read leaves an empty bond");
}

static void test_bond_from_capture(void) {
  const char *test = "bond from capture";
  static uint8_t capture[8 * (CAPTURE_HEADER + CAPTURE_MESSAGE)];
  uint8_t message[CAPTURE_MESSAGE] = {0};
  const uint8_t address[] = {0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
  size_t used = 0;
  const uint8_t types[] = {BT_KEY_PENC, BT_KEY_PID, BT_KEY_PCSRK, BT_KEY_LENC, BT_KEY_LCSRK};
  for (size_t i = 0; i < sizeof types; i++) {
    memset(message, 0, sizeof message);
    memcpy(message, address, sizeof address);
    message[6] = types[i];
    memset(message + 8, 0x40 + (int)i, BT_KEY_VALUE_BYTES);
    if (types[i] == BT_KEY_PID) message[8 + 16] = 1;
    used = add_capture(capture, used, BT_CAPTURE_BLE_KEY, CAPTURE_MESSAGE, message);
  }
  struct bt_bond bond;
  expect(bt_bond_from_capture(capture, used, NULL, 0, &bond) != 0, test,
    "no successful pairing, no bond");
  memset(message, 0, sizeof message);
  memcpy(message, address, sizeof address);
  message[273] = 1;
  used = add_capture(capture, used, BT_CAPTURE_AUTH_DONE, CAPTURE_MESSAGE, message);
  static uint8_t descriptor[CAPTURE_HEADER + CAPTURE_DESCRIPTOR_MESSAGE];
  uint8_t descriptor_message[CAPTURE_DESCRIPTOR_MESSAGE] = {0};
  descriptor_message[16] = 4;
  memcpy(descriptor_message + 18, "\x05\x01\x09\x06\xde\xad", 6);
  const size_t descriptor_size = add_capture(descriptor, 0, BT_CAPTURE_DESCRIPTOR,
    CAPTURE_DESCRIPTOR_MESSAGE, descriptor_message);
  expect(bt_bond_from_capture(capture, used, descriptor, descriptor_size, &bond) == 0, test,
    "reads a capture");
  expect(!memcmp(bond.address, address, sizeof address), test, "address");
  expect(bond.key_mask == 0x57, test, "key mask");
  expect(bond.penc[0] == 0x40 && bond.lcsrk[0] == 0x44, test, "keys land in their slots");
  expect(bond.address_type == 1, test, "address type from the identity key");
  expect(bond.descriptor_length == 4 && bond.descriptor[3] == 0x06, test,
    "descriptor keeps only its length");
}

static void test_dedupe(void) {
  const char *test = "infrared and Bluetooth dedupe";
  struct key_dedupe last = {0};
  expect(key_dedupe_accept(&last, UI_KEY_UP, KEY_SOURCE_BLUETOOTH, press_at(1000)), test,
    "first press");
  expect(!key_dedupe_accept(&last, UI_KEY_UP, KEY_SOURCE_INFRARED, press_at(1100)), test,
    "infrared echo of the same key is dropped");
  expect(key_dedupe_accept(&last, UI_KEY_UP, KEY_SOURCE_BLUETOOTH, press_at(1150)), test,
    "Bluetooth repeat passes");
  expect(key_dedupe_accept(&last, UI_KEY_DOWN, KEY_SOURCE_INFRARED, press_at(1200)), test,
    "a different key passes");
  expect(key_dedupe_accept(&last, UI_KEY_DOWN, KEY_SOURCE_BLUETOOTH, press_at(1200 +
    KEY_DEDUPE_WINDOW_MS)), test, "the same key after the window passes");
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    const int64_t at = wrap_points[i].ms;
    struct key_dedupe wrapped = {0};
    key_dedupe_accept(&wrapped, UI_KEY_UP, KEY_SOURCE_BLUETOOTH, press_at(at - 100));
    expect(!key_dedupe_accept(&wrapped, UI_KEY_UP, KEY_SOURCE_INFRARED, press_at(at + 100)),
      wrap_points[i].name, "echo across the wrap is dropped");
    expect(key_dedupe_accept(&wrapped, UI_KEY_UP, KEY_SOURCE_INFRARED,
      press_at(at - 100 + KEY_DEDUPE_WINDOW_MS)), wrap_points[i].name,
      "the window ends across the wrap");
  }
}

static void test_no_digits_in_the_log(void) {
  const char *test = "log names";
  for (int key = UI_KEY_DIGIT_0; key <= UI_KEY_DIGIT_9; key++) {
    expect(!strcmp(bt_keymap_log_name((enum ui_key)key), "digit"), test, "a digit has no number");
  }
  expect(!strcmp(bt_keymap_log_name(UI_KEY_OK), "ok"), test, "other keys have their names");
}

static void test_one_press_by_both_ways(void) {
  const char *test = "one press by both ways";
  remote_push_input(0x1004, 0x10384664, 0);
  remote_push_input(0xa5, 0x10a54664, 0);
  remote_push_bluetooth_key(UI_KEY_OK, 0, REMOTE_NO_PAD);
  expect(used_presses(UI_KEY_OK) == 1, test, "OK, its extra code, then Bluetooth");
  usleep(300000);
  remote_push_bluetooth_key(UI_KEY_OK, 0, REMOTE_NO_PAD);
  remote_push_input(0x1004, 0x10384664, 0);
  remote_push_input(0xa5, 0x10a54664, 0);
  expect(used_presses(UI_KEY_OK) == 1, test, "Bluetooth, then OK and its extra code");
  usleep(300000);
  remote_push_input(0x1004, 0x10384664, 0);
  remote_push_input(0x77, 0x10774664, 0);
  remote_push_bluetooth_key(UI_KEY_OK, 0, REMOTE_NO_PAD);
  expect(used_presses(UI_KEY_OK) == 1, test, "an unknown code between the two changes nothing");
  struct key_dedupe last = {0};
  const struct remote_signal first = {.at_ms = 1000};
  const struct remote_signal held = {.at_ms = 1400, .repeated = 1};
  key_dedupe_accept(&last, UI_KEY_OK, KEY_SOURCE_BLUETOOTH, &first);
  expect(!key_dedupe_accept(&last, UI_KEY_OK, KEY_SOURCE_INFRARED, &held), test,
    "infrared that repeats a held button is no new press");
  for (int64_t at = 1510; at < 6000; at += 110) {
    const struct remote_signal repeat = {.at_ms = at, .repeated = 1};
    if (key_dedupe_accept(&last, UI_KEY_OK, KEY_SOURCE_INFRARED, &repeat)) {
      expect(0, test, "a long hold is no new press");
    }
  }
  const struct remote_signal late = {.at_ms = 60000, .repeated = 1};
  expect(key_dedupe_accept(&last, UI_KEY_OK, KEY_SOURCE_INFRARED, &late), test,
    "a button held much later counts, also when its first code was missed");
}

static void test_same_key_from_each_source(void) {
  const char *test = "same key from each source";
  struct remote_signal signal;
  remote_push_bluetooth_key(UI_KEY_RIGHT, 1, 0);
  while (remote_pop_signal(&signal)) {}
  static const struct {
    enum ui_key key;
    int released;
    int pad;
    int repeated;
  } steps[] = {
    {UI_KEY_RIGHT, 0, 0, 0}, {UI_KEY_RIGHT, 0, 1, 0}, {UI_KEY_RIGHT, 0, REMOTE_NO_PAD, 0},
    {UI_KEY_RIGHT, 0, 0, 1}, {UI_KEY_OK, 0, 1, 0}, {UI_KEY_RIGHT, 0, 0, 1},
    {UI_KEY_OK, 1, 1, 0}, {UI_KEY_RIGHT, 0, 0, 1}, {UI_KEY_RIGHT, 0, REMOTE_NO_PAD, 1},
    {UI_KEY_RIGHT, 1, 0, 0}, {UI_KEY_RIGHT, 0, REMOTE_NO_PAD, 1}, {UI_KEY_RIGHT, 0, 0, 0},
  };
  for (size_t i = 0; i < sizeof steps / sizeof steps[0]; i++) {
    remote_push_bluetooth_key(steps[i].key, steps[i].released, steps[i].pad);
    expect(remote_pop_signal(&signal) && signal.repeated == steps[i].repeated, test,
      "a hold belongs to its own source");
  }
}

static void test_held_key_beside_another(void) {
  const char *test = "held key beside another";
  struct remote_signal signal;
  while (remote_pop_signal(&signal)) {}
  remote_push_bluetooth_key(UI_KEY_UP, 0, 0);
  remote_push_bluetooth_key(UI_KEY_RIGHT, 0, 0);
  remote_push_bluetooth_key(UI_KEY_UP, 1, 0);
  remote_push_bluetooth_key(UI_KEY_RIGHT, 0, 0);
  remote_push_bluetooth_key(UI_KEY_RIGHT, 1, 0);
  remote_push_bluetooth_key(UI_KEY_RIGHT, 0, 0);
  const int repeated[] = {0, 0, 0, 1, 0, 0};
  int right = 1;
  for (int i = 0; i < 6; i++) right &= remote_pop_signal(&signal) && signal.repeated == repeated[i];
  expect(right, test, "Right stays held after Up goes up, and a quick second tap is a new press");
}

static int used_presses(enum ui_key key) {
  static struct key_dedupe last;
  struct remote_signal signal;
  int used = 0;
  while (remote_pop_signal(&signal)) {
    const enum key_source source = remote_code_is_key(signal.code)
      ? KEY_SOURCE_BLUETOOTH
      : KEY_SOURCE_INFRARED;
    const enum ui_key pressed = remote_translate(signal.code);
    used += key_dedupe_accept(&last, pressed, source, &signal) && pressed == key;
    if (used) usleep(300000);
  }
  return used;
}

static const struct remote_signal *press_at(int64_t at_ms) {
  static struct remote_signal signal;
  signal = (struct remote_signal){.at_ms = at_ms};
  return &signal;
}

static void test_remote_tagged_keys(void) {
  const char *test = "remote tagged keys";
  remote_push_key(UI_KEY_GUIDE);
  uint32_t code = 0;
  expect(remote_pop_code(&code), test, "queued");
  expect(remote_code_is_key(code), test, "tagged");
  expect(remote_translate(code) == UI_KEY_GUIDE, test, "translates");
  expect(!remote_code_is_key(0xc200), test, "infrared code is not tagged");
  expect(remote_fetch_code(UI_KEY_UP) == 0xc200, test, "Fetch code for Up");
  remote_learning_start();
  expect(remote_learn_code(REMOTE_KEY_TAG | UI_KEY_UP) != 0, test,
    "a first-run Bluetooth key sets up the Fetch remote");
  expect(!remote_learning(), test, "learning stops");
  expect(remote_translate(0xc200) == UI_KEY_UP, test, "Fetch Up is the learned Up");
  expect(bluetooth_queue_key("keyup left") && remote_pop_code(&code), test, "a release queues");
  expect(remote_code_is_release(code) && remote_code_pad(code) == REMOTE_NO_PAD, test, "a release is tagged");
  expect(remote_translate(code) == UI_KEY_LEFT, test, "a release keeps its key");
  expect(bluetooth_queue_key("key ok pad1") && remote_pop_code(&code), test, "a pad key queues");
  expect(remote_code_pad(code) == 0 && !remote_code_is_release(code), test, "a pad key is tagged");
  expect(remote_translate(code) == UI_KEY_OK && remote_code_is_key(code), test,
    "a pad key is a Bluetooth key");
  expect(bluetooth_queue_key("keyup ok pad2") && remote_pop_code(&code), test, "pad 2 queues");
  expect(remote_code_pad(code) == 1 && remote_code_is_release(code) &&
    remote_translate(code) == UI_KEY_OK, test, "a release of pad 2 is tagged");
  expect(!bluetooth_queue_key("state available=1"), test, "a state message is not a key");
  expect(!bluetooth_queue_key("pad buttons=1 12"), test, "held pad buttons are not a key");
  struct pad_links links;
  bluetooth_note_pad_buttons("pad buttons=1 4012");
  bluetooth_note_pad_buttons("pad buttons=2 20");
  bluetooth_pad_links(&links);
  expect(links.held[0] == 0x4012 && links.held[1] == 0x20, test, "each pad has its buttons");
  bluetooth_note_pad_buttons("pad buttons=1 0");
  bluetooth_note_pad_buttons("pad buttons=3 1");
  bluetooth_pad_links(&links);
  expect(links.held[0] == 0 && links.held[1] == 0x20, test, "a release clears its own pad");
  expect(!bluetooth_note_pad_buttons("key ok pad"), test, "a key is not held pad buttons");
}

static void test_state_message(void) {
  const char *test = "state message";
  struct ui_bluetooth state;
  expect(bluetooth_parse_state("state available=1 pairing=0 result=paired paired=1 connected=1 "
    "battery=72 voice=1 address=12:34:56:78:9a:bc name=Living room remote", &state) == 0, test,
    "parses");
  expect(state.voice, test, "voice remote");
  expect(state.running && state.available && !state.pairing, test, "flags");
  expect(state.result == UI_BLUETOOTH_RESULT_PAIRED, test, "result");
  expect(state.paired && state.connected && state.battery == 72, test, "link");
  expect(!strcmp(state.name, "Living room remote"), test, "name keeps spaces");
  expect(!state.connecting, test, "not connecting");
  expect(bluetooth_parse_state("state available=1 pairing=1 connecting=1 result=none paired=0 "
    "connected=0 battery=-1 voice=0 address= name=", &state) == 0 && state.pairing &&
    state.connecting, test, "a remote that was seen is connecting");
  expect(bluetooth_parse_state("key up", &state) != 0, test, "keys are not state");
}

static void test_game_pad_messages(void) {
  const char *test = "game pad messages";
  struct ui_game_pad pad = {0};
  expect(bluetooth_parse_game_pad("pad state searching=1 pairing=0 saved=0 connected=0 "
    "result=none found=2 name=", &pad) == 0, test, "parses the state");
  expect(pad.searching && !pad.pairing && !pad.saved && pad.found_count == 2, test, "state fields");
  expect(bluetooth_parse_game_pad("pad found 0 e4:17:d8:00:00:f1 name=Pro Controller", &pad) == 0,
    test, "parses a found pad");
  expect(!strcmp(pad.found[0].address, "e4:17:d8:00:00:f1"), test, "found address");
  expect(!strcmp(pad.found[0].name, "Pro Controller"), test, "found name with a space");
  expect(bluetooth_parse_game_pad("pad found 9 e4:17:d8:00:00:f2 name=Extra", &pad) == 0, test,
    "a found pad past the limit is ignored");
  expect(bluetooth_parse_game_pad("pad state searching=0 pairing=0 saved=1 connected=1 "
    "result=paired found=9 name=Pro Controller", &pad) == 0, test, "parses a saved pad");
  expect(pad.saved == 1 && pad.result == UI_GAME_PAD_RESULT_PAIRED, test,
    "saved and paired");
  expect(pad.found_count == UI_GAME_PAD_FOUND_LIMIT, test, "found count is capped");
  expect(bluetooth_parse_game_pad("pad saved 1 e4:17:d8:00:00:f2 connected=1 name=Pro Controller",
    &pad) == 0 && pad.pads[1].connected && !strcmp(pad.pads[1].name, "Pro Controller") &&
    !strcmp(pad.pads[1].address, "e4:17:d8:00:00:f2"), test, "a saved pad has its row");
  expect(bluetooth_parse_game_pad("pad saved 2 e4:17:d8:00:00:f3 connected=1 name=Extra",
    &pad) == 0, test, "a third saved pad is ignored");
  struct pad_links links = {0};
  expect(!bluetooth_parse_pad_links("pad state searching=0 pairing=0 saved=2 links=01 numbers=21 "
    "result=none found=0", &links) && !links.connected[0] && links.connected[1] &&
    links.saved_number[0] == 2 && links.saved_number[1] == 1, test, "links and numbers");
  expect(bluetooth_parse_game_pad("pad state searching=0 pairing=0 saved=0 connected=0 "
    "result=not_found found=0 name=", &pad) == 0 && pad.result == UI_GAME_PAD_RESULT_NOT_FOUND,
    test, "not found");
  expect(bluetooth_parse_game_pad("pad state searching=0 pairing=0 saved=0 connected=0 "
    "result=remote_busy found=0 name=", &pad) == 0 &&
    pad.result == UI_GAME_PAD_RESULT_REMOTE_BUSY, test, "remote busy");
  expect(bluetooth_parse_game_pad("pad buttons=1 1f", &pad) != 0, test, "buttons are not state");
  expect(bluetooth_parse_game_pad("state available=1", &pad) != 0, test,
    "remote state is not pad state");
}

static void test_gatt_cache_chunks(void) {
  const char *test = "gatt cache chunks";
  static struct bt_gatt_cache cache;
  const uint8_t address[BT_ADDRESS_BYTES] = {0xbc, 0x6d, 0x05, 0x2e, 0xdd, 0x52};
  uint8_t attrs[BT_GATT_CHUNK_ATTRS * BT_GATT_ATTR_BYTES];
  memset(&cache, 0, sizeof cache);
  for (int first = 0; first < 20; first += 10) {
    fill_attrs(attrs, 10, first);
    bt_gatt_cache_add(&cache, address, (uint16_t)first, 10, attrs);
  }
  fill_attrs(attrs, 3, 20);
  bt_gatt_cache_add(&cache, address, 20, 3, attrs);
  expect(bt_gatt_cache_complete(&cache, address) && cache.count == 23, test, "23 attrs kept");
  uint16_t cursor = 0;
  int rounds = 0;
  int ordered = 1;
  struct bt_gatt_chunk chunk;
  do {
    chunk = bt_gatt_cache_chunk(&cache, cursor);
    if (chunk.count && chunk.attrs[0] != (uint8_t)cursor) ordered = 0;
    cursor = (uint16_t)(cursor + chunk.count);
    rounds++;
  } while (chunk.more && rounds < 10);
  expect(rounds == 3 && cursor == 23 && !chunk.more && chunk.count == 3, test,
    "served as 10, 10 and 3 with more on all but the last");
  expect(ordered, test, "each chunk starts at its cursor");
  chunk = bt_gatt_cache_chunk(&cache, 23);
  expect(chunk.count == 0 && !chunk.more, test, "nothing after the end");
  fill_attrs(attrs, 10, 20);
  bt_gatt_cache_add(&cache, address, 20, 10, attrs);
  expect(cache.broken && cache.count == 23 && !bt_gatt_cache_complete(&cache, address), test,
    "a repeated index breaks the set instead of growing it");
}

static void test_gatt_cache_capture(void) {
  const char *test = "gatt cache capture";
  static struct bt_gatt_cache cache;
  const uint8_t address[BT_ADDRESS_BYTES] = {0xbc, 0x6d, 0x05, 0x2e, 0xdd, 0x52};
  const uint8_t other[BT_ADDRESS_BYTES] = {1, 2, 3, 4, 5, 6};
  uint8_t attrs[BT_GATT_CHUNK_ATTRS * BT_GATT_ATTR_BYTES];
  fill_attrs(attrs, 10, 0);
  memset(&cache, 0, sizeof cache);
  bt_gatt_cache_add(&cache, address, 10, 10, attrs);
  expect(!bt_gatt_cache_complete(&cache, address), test, "a set not starting at 0 is refused");
  bt_gatt_cache_add(&cache, address, 0, 10, attrs);
  expect(bt_gatt_cache_complete(&cache, address), test, "a new set at index 0 starts over");
  bt_gatt_cache_add(&cache, address, 20, 10, attrs);
  expect(!bt_gatt_cache_complete(&cache, address), test, "a gap marks the set broken");
  bt_gatt_cache_add(&cache, address, 0, 10, attrs);
  expect(!bt_gatt_cache_complete(&cache, other), test, "another address is not complete");
  bt_gatt_cache_add(&cache, address, 0, 11, attrs);
  expect(!bt_gatt_cache_complete(&cache, address), test, "more than one chunk is refused");
  memset(&cache, 0, sizeof cache);
  expect(!bt_gatt_cache_complete(&cache, address), test, "an empty set is not complete");
}

static void test_gatt_cache_file(void) {
  const char *test = "gatt cache file";
  static struct bt_gatt_cache cache;
  static struct bt_gatt_cache back;
  const uint8_t address[BT_ADDRESS_BYTES] = {0xbc, 0x6d, 0x05, 0x2e, 0xdd, 0x52};
  uint8_t attrs[BT_GATT_CHUNK_ATTRS * BT_GATT_ATTR_BYTES];
  memset(&cache, 0, sizeof cache);
  fill_attrs(attrs, 10, 0);
  bt_gatt_cache_add(&cache, address, 0, 10, attrs);
  fill_attrs(attrs, 4, 10);
  bt_gatt_cache_add(&cache, address, 10, 4, attrs);
  expect(bt_gatt_cache_write(GATT_PATH, &cache) == 0, test, "write");
  expect(bt_gatt_cache_read(GATT_PATH, &back) == 0, test, "read");
  expect(back.count == 14 && !memcmp(back.attrs, cache.attrs, sizeof back.attrs) &&
    bt_gatt_cache_complete(&back, address), test, "round trip keeps every byte");
  write_text(GATT_PATH, "version 1\naddress 12:34:56:78:9a:bc\ncount 2\nattr 00\n");
  expect(bt_gatt_cache_read(GATT_PATH, &back) != 0, test, "a short attr is refused");
  write_text(GATT_PATH, "version 1\naddress 12:34:56:78:9a:bc\ncount 3\n");
  expect(bt_gatt_cache_read(GATT_PATH, &back) != 0, test, "a wrong count is refused");
  unlink(GATT_PATH);
  expect(bt_gatt_cache_read(GATT_PATH, &back) != 0, test, "no file reads as no cache");
}

static void test_connect_scan(void) {
  const char *test = "connect scan";
  struct bt_connect_scan now;
  const struct bt_connect_scan wanted = {48, 48};
  expect(bt_connect_scan_set("build/tests/no-such-mem", wanted, &now) == BT_CONNECT_SCAN_NO_MEMORY,
    test, "no memory file");
  if (make_server_image()) {
    printf("bluetooth_test: connect scan skipped, no %s\n", SERVER_PATH);
    return;
  }
  put_u16(SERVER_IMAGE_PATH, BT_CONNECT_SCAN_INTERVAL_ADDRESS, BT_CONNECT_SCAN_UNSET);
  put_u16(SERVER_IMAGE_PATH, BT_CONNECT_SCAN_WINDOW_ADDRESS, BT_CONNECT_SCAN_UNSET);
  expect(bt_connect_scan_set(SERVER_IMAGE_PATH, wanted, &now) == BT_CONNECT_SCAN_SET &&
    now.interval == 48 && now.window == 48, test, "stock defaults replaced");
  expect(bt_connect_scan_set(SERVER_IMAGE_PATH, wanted, &now) == BT_CONNECT_SCAN_SET, test,
    "a second run finds the values already set");
  put_u16(SERVER_IMAGE_PATH, BT_CONNECT_SCAN_INTERVAL_ADDRESS, 96);
  expect(bt_connect_scan_set(SERVER_IMAGE_PATH, wanted, &now) == BT_CONNECT_SCAN_NOT_DEFAULT &&
    now.interval == 96, test, "values set by something else are left alone");
  put_u16(SERVER_IMAGE_PATH, BT_CONNECT_SCAN_INTERVAL_ADDRESS, BT_CONNECT_SCAN_UNSET);
  put_u16(SERVER_IMAGE_PATH, BT_CONNECT_SCAN_WINDOW_ADDRESS, BT_CONNECT_SCAN_UNSET);
  put_u16(SERVER_IMAGE_PATH, 0x60594, 0);
  expect(bt_connect_scan_set(SERVER_IMAGE_PATH, wanted, &now) ==
    BT_CONNECT_SCAN_UNKNOWN_SERVER, test, "a different server build is not written");
  struct bt_connect_scan after;
  FILE *file = fopen(SERVER_IMAGE_PATH, "rb");
  uint8_t bytes[2] = {0, 0};
  if (file && !fseek(file, BT_CONNECT_SCAN_INTERVAL_ADDRESS, SEEK_SET)) {
    if (fread(bytes, 1, sizeof bytes, file) != sizeof bytes) bytes[0] = 0;
  }
  if (file) fclose(file);
  after.interval = (uint16_t)(bytes[0] | bytes[1] << 8);
  expect(after.interval == BT_CONNECT_SCAN_UNSET, test, "the unknown build keeps its default");
  unlink(SERVER_IMAGE_PATH);
}

static int make_server_image(void) {
  FILE *server = fopen(SERVER_PATH, "rb");
  if (!server) return 1;
  FILE *image = fopen(SERVER_IMAGE_PATH, "wb");
  if (!image) {
    fclose(server);
    return 1;
  }
  static uint8_t buffer[64 * 1024];
  fseek(image, SERVER_LOAD_ADDRESS, SEEK_SET);
  size_t got;
  while ((got = fread(buffer, 1, sizeof buffer, server)) > 0) fwrite(buffer, 1, got, image);
  fclose(server);
  fseek(image, BT_CONNECT_SCAN_WINDOW_ADDRESS + 2, SEEK_SET);
  fputc(0, image);
  fclose(image);
  return 0;
}

static void put_u16(const char *path, uint32_t address, uint16_t value) {
  FILE *file = fopen(path, "r+b");
  if (!file) return;
  if (!fseek(file, address, SEEK_SET)) {
    fputc(value & 0xff, file);
    fputc(value >> 8, file);
  }
  fclose(file);
}

static void fill_attrs(uint8_t *attrs, int count, int first) {
  for (int i = 0; i < count; i++) {
    memset(attrs + i * BT_GATT_ATTR_BYTES, 0, BT_GATT_ATTR_BYTES);
    attrs[i * BT_GATT_ATTR_BYTES] = (uint8_t)(first + i);
    attrs[i * BT_GATT_ATTR_BYTES + 20] = (uint8_t)(0x40 + i);
  }
}

static void write_text(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static size_t add_capture(uint8_t *out, size_t used, uint32_t event, uint32_t size,
  const uint8_t *message) {
  const uint32_t header[2] = {event, size};
  memcpy(out + used, header, sizeof header);
  memcpy(out + used + sizeof header, message, size);
  return used + sizeof header + size;
}

static enum ui_key pressed_key(const uint8_t *report, size_t length, struct bt_key_state *state) {
  struct bt_key_change changes[BT_CHANGE_LIMIT];
  const int count = bt_keymap_report(state, report, length, changes, BT_CHANGE_LIMIT);
  for (int i = 0; i < count; i++) {
    if (changes[i].pressed) return bt_keymap_key(changes[i].page, changes[i].usage);
  }
  return UI_KEY_NONE;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void test_voice_descriptor(void) {
  const char *test = "voice descriptor";
  static const uint8_t fetch_remote[] = {
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x03, 0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15,
    0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x03,
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0xff, 0x05, 0x07, 0x19, 0x00, 0x29, 0xff, 0x81,
    0x00, 0xc0, 0x06, 0x01, 0xff, 0x09, 0x02, 0xa1, 0x01, 0xa1, 0x02, 0x85, 0x1e, 0x09, 0x14,
    0x15, 0x80, 0x25, 0x7f, 0x75, 0x10, 0x95, 0x0a, 0x81, 0x22, 0xc0, 0xc0, 0x05, 0x0c, 0x09,
    0x01, 0xa1, 0x01, 0x85, 0x01, 0x19, 0x00, 0x2a, 0x9c, 0x02, 0x15, 0x00, 0x26, 0x9c, 0x02,
    0x95, 0x02, 0x75, 0x10, 0x81, 0x00, 0xc0,
  };
  expect(bt_descriptor_has_voice(fetch_remote, sizeof fetch_remote), test,
    "the Fetch remote's 0x1e vendor report");
  expect(!bt_descriptor_has_voice(fetch_remote, 47), test, "keyboard part only");
  static const uint8_t short_vendor[] = {0x06, 0x01, 0xff, 0x85, 0x1e, 0x75, 0x08, 0x95, 0x02,
    0x81, 0x02};
  expect(!bt_descriptor_has_voice(short_vendor, sizeof short_vendor), test,
    "a small vendor report is not audio");
  expect(!bt_descriptor_has_voice(NULL, 0), test, "no descriptor");
}
