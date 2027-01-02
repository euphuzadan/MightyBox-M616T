#include <string.h>
#include "bt_keymap.h"
#include "cec_messages.h"

#define CEC_VERSION_1_4 0x05
#define CEC_POWER_ON 0x00
#define CEC_POWER_STANDBY 0x01
#define CEC_POWER_TURNING_OFF 0x03
#define CEC_MENU_ACTIVATED 0x00
#define CEC_MENU_DEACTIVATED 0x01
#define VIERA_POWER_CHANGE 0x20
#define VIERA_POWERED_UP 0x00
#define VIERA_POWERED_DOWN 0x01
#define VIERA_SOURCE_CHECK 0x06
#define VIERA_SOURCE_CHECK_READY 0x05
#define VIERA_CAPABILITIES_ASK 0x10
#define VIERA_CAPABILITIES_ASK_QUERY 0x01
#define OSD_NAME "Freetvbox"
#define CEC_UI_POWER_OFF_FUNCTION 0x6c
#define CEC_ADDRESS_RECORDER_1 0x1
#define CEC_ADDRESS_PLAYBACK_2 0x8

struct code_key {
  uint8_t code;
  enum ui_key key;
};

static const struct code_key code_keys[] = {
  {0x00, UI_KEY_OK}, {0x01, UI_KEY_UP}, {0x02, UI_KEY_DOWN}, {0x03, UI_KEY_LEFT},
  {0x04, UI_KEY_RIGHT}, {0x09, UI_KEY_MENU}, {0x0a, UI_KEY_MENU}, {0x0b, UI_KEY_MENU},
  {0x0d, UI_KEY_BACK}, {0x10, UI_KEY_MENU}, {0x1d, UI_KEY_NUMBER_MODE},
  {0x20, UI_KEY_DIGIT_0}, {0x21, UI_KEY_DIGIT_1}, {0x22, UI_KEY_DIGIT_2},
  {0x23, UI_KEY_DIGIT_3}, {0x24, UI_KEY_DIGIT_4}, {0x25, UI_KEY_DIGIT_5},
  {0x26, UI_KEY_DIGIT_6}, {0x27, UI_KEY_DIGIT_7}, {0x28, UI_KEY_DIGIT_8},
  {0x29, UI_KEY_DIGIT_9}, {0x2b, UI_KEY_OK}, {0x2c, UI_KEY_CLEAR},
  {0x30, UI_KEY_CHANNEL_UP}, {0x31, UI_KEY_CHANNEL_DOWN}, {0x35, UI_KEY_INFO},
  {0x37, UI_KEY_CHANNEL_UP}, {0x38, UI_KEY_CHANNEL_DOWN}, {0x40, UI_KEY_POWER},
  {0x41, UI_KEY_VOLUME_UP}, {0x42, UI_KEY_VOLUME_DOWN}, {0x43, UI_KEY_MUTE},
  {0x44, UI_KEY_PLAY_PAUSE}, {0x45, UI_KEY_STOP}, {0x46, UI_KEY_PLAY_PAUSE},
  {0x47, UI_KEY_RECORD}, {0x48, UI_KEY_REWIND}, {0x49, UI_KEY_FAST_FORWARD},
  {0x51, UI_KEY_TEXT}, {0x53, UI_KEY_GUIDE}, {0x60, UI_KEY_PLAY_PAUSE},
  {0x61, UI_KEY_PLAY_PAUSE}, {0x62, UI_KEY_RECORD}, {0x64, UI_KEY_STOP}, {0x65, UI_KEY_MUTE},
  {0x6b, UI_KEY_POWER}, {0x71, UI_KEY_BLUE}, {0x72, UI_KEY_RED}, {0x73, UI_KEY_GREEN},
  {0x74, UI_KEY_YELLOW}, {0x76, UI_KEY_TEXT},
};
#define CODE_KEY_COUNT (sizeof code_keys / sizeof code_keys[0])

const struct cec_tv_off_way cec_tv_off_ways[] = {
  {"direct", CEC_TV_OFF_DIRECT, 0},
  {"direct-after-mute", CEC_TV_OFF_DIRECT, 1},
  {"broadcast", CEC_TV_OFF_BROADCAST, 0},
  {"inactive-then-direct", CEC_TV_OFF_INACTIVE_THEN_DIRECT, 0},
  {"active-then-direct", CEC_TV_OFF_ACTIVE_THEN_DIRECT, 0},
  {"power-off-key", CEC_TV_OFF_POWER_OFF_KEY, 0},
};
const unsigned cec_tv_off_way_count = sizeof cec_tv_off_ways / sizeof cec_tv_off_ways[0];

static const uint8_t silent_opcodes[] = {
  CEC_FEATURE_ABORT, CEC_IMAGE_VIEW_ON, CEC_TEXT_VIEW_ON, CEC_STANDBY,
  CEC_USER_CONTROL_PRESSED, CEC_USER_CONTROL_RELEASED, CEC_SET_OSD_NAME, CEC_ROUTING_CHANGE,
  CEC_ROUTING_INFORMATION, CEC_ACTIVE_SOURCE, CEC_REPORT_PHYSICAL_ADDRESS,
  CEC_REQUEST_ACTIVE_SOURCE, CEC_SET_STREAM_PATH, CEC_DEVICE_VENDOR_ID, CEC_MENU_STATUS,
  CEC_REPORT_POWER_STATUS, CEC_INACTIVE_SOURCE, CEC_CEC_VERSION, CEC_SET_SYSTEM_AUDIO_MODE,
  CEC_SYSTEM_AUDIO_MODE_STATUS,
};
#define SILENT_OPCODE_COUNT (sizeof silent_opcodes / sizeof silent_opcodes[0])

static const uint8_t broadcom_vendor[3] = {0x00, 0x10, 0x18};
static const uint8_t panasonic_vendor[3] = {0x00, 0x80, 0x45};
static const uint8_t panasonic_capabilities[] = {
  0x10, 0x02, 0xff, 0xff, 0x00, 0x05, 0x05, 0x45, 0x55, 0x5c, 0x58, 0x32,
};

static int addresses_plausible(const uint8_t addresses[2], uint8_t own_logical);
static enum cec_tv_power tv_power_of(const struct cec_box *box, const struct cec_frame *frame);
static int shows_tv_in_use(const struct cec_frame *frame);
static enum cec_tv_power reported_power(uint8_t power, enum cec_tv_power before);
static int names_box(const struct cec_box *box, const struct cec_frame *frame, unsigned at);
static int add_reply(struct cec_reply *out, int used, struct cec_reply reply);
static int add_pair(struct cec_reply *out, struct cec_reply first, struct cec_reply second);
static struct cec_reply reply_of(const char *name, uint8_t destination, uint8_t opcode,
  const uint8_t *operands, unsigned count);
static int is_silent(uint8_t opcode);
static int is_panasonic_vendor_command(const struct cec_frame *frame);
static int asks_panasonic_capabilities(const struct cec_box *box, const struct cec_frame *frame);
static int viera_replies(const struct cec_box *box, const struct cec_frame *frame,
  struct cec_reply *out);
static int add_capabilities_once(const struct cec_box *box, struct cec_reply *out, int used);
static int add_active_source_if_shown(const struct cec_box *box, struct cec_reply *out, int used);
static int add_activation_if_shown(const struct cec_box *box, struct cec_reply *out, int used);
static struct cec_reply physical_address_of(const struct cec_box *box);

int cec_frame_read(const uint8_t *buffer, unsigned length, const uint8_t addresses[2],
  uint8_t own_logical, struct cec_frame *frame) {
  if (!buffer || !length) return 0;
  const int plausible = addresses_plausible(addresses, own_logical);
  if (plausible && addresses[0] == own_logical) return 0;
  frame->source = plausible ? addresses[0] : CEC_ADDRESS_TV;
  frame->destination = plausible ? addresses[1] : CEC_ADDRESS_UNKNOWN;
  frame->opcode = buffer[0];
  frame->operand_count = length - 1 < CEC_OPERAND_LIMIT ? length - 1 : CEC_OPERAND_LIMIT;
  memcpy(frame->operands, buffer + 1, frame->operand_count);
  return 1;
}

void cec_follow_route(struct cec_box *box, const struct cec_frame *frame) {
  const uint8_t opcode = frame->opcode;
  const int names_path = opcode == CEC_ACTIVE_SOURCE || opcode == CEC_ROUTING_INFORMATION ||
    opcode == CEC_SET_STREAM_PATH;
  if (names_path && frame->operand_count >= 2) {
    box->active = names_box(box, frame, 0);
    box->route_heard = 1;
  }
  if (opcode == CEC_ROUTING_CHANGE && frame->operand_count >= 4) {
    box->active = names_box(box, frame, 2);
    box->route_heard = 1;
  }
}

int cec_tv_shows_box(const struct cec_box *box) {
  return box->active && box->route_heard && box->tv_power != CEC_TV_POWER_STANDBY;
}

struct cec_reply cec_ask_active_source(void) {
  return reply_of("REQUEST_ACTIVE_SOURCE", CEC_ADDRESS_BROADCAST, CEC_REQUEST_ACTIVE_SOURCE,
    NULL, 0);
}

void cec_follow_tv(struct cec_box *box, const struct cec_frame *frame) {
  if (frame->source != CEC_ADDRESS_TV) return;
  if (frame->opcode == CEC_DEVICE_VENDOR_ID && frame->operand_count >= 3) {
    box->tv_panasonic = !memcmp(frame->operands, panasonic_vendor, 3);
  }
  if (is_panasonic_vendor_command(frame)) box->tv_panasonic = 1;
  const int powered_down = is_panasonic_vendor_command(frame) && frame->operand_count >= 5 &&
    frame->operands[3] == VIERA_POWER_CHANGE && frame->operands[4] == VIERA_POWERED_DOWN;
  if (frame->opcode == CEC_STANDBY || powered_down) box->capabilities_sent = 0;
  box->tv_power = tv_power_of(box, frame);
}

int cec_own_key_replies(struct cec_box *box, struct cec_reply *out) {
  if (box->active || !box->awake || box->tv_power == CEC_TV_POWER_STANDBY) return 0;
  box->active = 1;
  box->route_heard = 1;
  return add_activation_if_shown(box, out, 0);
}

struct cec_reply cec_panasonic_capabilities(void) {
  return reply_of("VIERA_CAPABILITIES", CEC_ADDRESS_TV, CEC_VENDOR_COMMAND,
    panasonic_capabilities, sizeof panasonic_capabilities);
}

struct cec_reply cec_menu_activated(void) {
  const uint8_t menu = CEC_MENU_ACTIVATED;
  return reply_of("MENU_STATUS", CEC_ADDRESS_TV, CEC_MENU_STATUS, &menu, 1);
}

struct cec_claim cec_claim_of_name(const char *name) {
  if (name && !strcmp(name, "tuner")) {
    return (struct cec_claim){CEC_DEVICE_TYPE_TUNER, CEC_ADDRESS_UNKNOWN};
  }
  if (name && !strcmp(name, "recorder")) {
    return (struct cec_claim){CEC_DEVICE_TYPE_RECORDER, CEC_ADDRESS_RECORDER_1};
  }
  return (struct cec_claim){CEC_DEVICE_TYPE_PLAYBACK, CEC_ADDRESS_PLAYBACK_2};
}

int cec_replies(const struct cec_box *box, const struct cec_frame *frame, struct cec_reply *out) {
  if (box->tv_panasonic && frame->source == CEC_ADDRESS_TV) {
    const int handled = viera_replies(box, frame, out);
    if (handled >= 0) return handled;
  }
  const int asks_source = frame->opcode == CEC_REQUEST_ACTIVE_SOURCE ||
    frame->opcode == CEC_SET_STREAM_PATH;
  if (frame->destination == CEC_ADDRESS_BROADCAST && !asks_source) return 0;
  const uint8_t to = frame->source;
  const uint8_t power = box->awake ? CEC_POWER_ON : CEC_POWER_STANDBY;
  const uint8_t menu = box->awake ? CEC_MENU_ACTIVATED : CEC_MENU_DEACTIVATED;
  const uint8_t *vendor = box->tv_panasonic ? panasonic_vendor : broadcom_vendor;
  const uint8_t version = CEC_VERSION_1_4;
  const uint8_t abort[2] = {frame->opcode, CEC_ABORT_UNRECOGNISED};
  switch (frame->opcode) {
  case CEC_GIVE_DEVICE_VENDOR_ID:
    return add_reply(out, 0, reply_of("DEVICE_VENDOR_ID", CEC_ADDRESS_BROADCAST,
      CEC_DEVICE_VENDOR_ID, vendor, 3));
  case CEC_GIVE_OSD_NAME:
    return add_reply(out, 0, reply_of("SET_OSD_NAME", to, CEC_SET_OSD_NAME,
      (const uint8_t *)OSD_NAME, sizeof OSD_NAME - 1));
  case CEC_GIVE_POWER_STATUS:
    return add_reply(out, 0, reply_of("REPORT_POWER_STATUS", to, CEC_REPORT_POWER_STATUS,
      &power, 1));
  case CEC_GIVE_PHYSICAL_ADDRESS:
    return add_reply(out, 0, physical_address_of(box));
  case CEC_GET_CEC_VERSION:
    return add_reply(out, 0, reply_of("CEC_VERSION", to, CEC_CEC_VERSION, &version, 1));
  case CEC_MENU_REQUEST:
    return add_reply(out, 0, reply_of("MENU_STATUS", to, CEC_MENU_STATUS, &menu, 1));
  case CEC_SET_STREAM_PATH:
    return add_activation_if_shown(box, out, 0);
  case CEC_REQUEST_ACTIVE_SOURCE:
    return add_active_source_if_shown(box, out, 0);
  default:
    if (frame->destination != box->logical || is_silent(frame->opcode)) return 0;
    return add_reply(out, 0, reply_of("FEATURE_ABORT", to, CEC_FEATURE_ABORT, abort, 2));
  }
}

struct cec_tv_off_way cec_tv_off_default(void) {
  return *cec_tv_off_way_of_name("broadcast");
}

const struct cec_tv_off_way *cec_tv_off_way_of_name(const char *name) {
  if (!name) return NULL;
  for (unsigned i = 0; i < cec_tv_off_way_count; i++) {
    if (!strcmp(name, cec_tv_off_ways[i].name)) return &cec_tv_off_ways[i];
  }
  return NULL;
}

int cec_tv_off_replies(enum cec_tv_off_frames frames, const struct cec_box *box,
  struct cec_reply *out) {
  const struct cec_reply standby = reply_of("TV_OFF", CEC_ADDRESS_TV, CEC_STANDBY, NULL, 0);
  const uint8_t power_off = CEC_UI_POWER_OFF_FUNCTION;
  switch (frames) {
  case CEC_TV_OFF_BROADCAST:
    return add_reply(out, 0, reply_of("TV_OFF_BROADCAST", CEC_ADDRESS_BROADCAST, CEC_STANDBY,
      NULL, 0));
  case CEC_TV_OFF_INACTIVE_THEN_DIRECT:
    return add_pair(out, reply_of("INACTIVE_SOURCE", CEC_ADDRESS_TV, CEC_INACTIVE_SOURCE,
      box->physical, 2), standby);
  case CEC_TV_OFF_ACTIVE_THEN_DIRECT:
    return add_pair(out, reply_of("ACTIVE_SOURCE", CEC_ADDRESS_BROADCAST, CEC_ACTIVE_SOURCE,
      box->physical, 2), standby);
  case CEC_TV_OFF_POWER_OFF_KEY:
    return add_pair(out, reply_of("POWER_OFF_FUNCTION", CEC_ADDRESS_TV,
      CEC_USER_CONTROL_PRESSED, &power_off, 1), reply_of("USER_CONTROL_RELEASED",
      CEC_ADDRESS_TV, CEC_USER_CONTROL_RELEASED, NULL, 0));
  case CEC_TV_OFF_DIRECT:
  default:
    return add_reply(out, 0, standby);
  }
}

enum ui_key cec_key_of_code(uint8_t code) {
  for (size_t i = 0; i < CODE_KEY_COUNT; i++) {
    if (code_keys[i].code == code) return code_keys[i].key;
  }
  return UI_KEY_NONE;
}

enum ui_key cec_hold_press(struct cec_hold *hold, uint8_t code, int64_t now_ms) {
  const enum ui_key key = cec_key_of_code(code);
  const int still_held = key != UI_KEY_NONE && key == hold->key &&
    now_ms - hold->seen_ms <= CEC_HOLD_RELEASE_MS;
  hold->seen_ms = now_ms;
  if (!still_held) {
    *hold = (struct cec_hold){key, now_ms, now_ms, now_ms};
    return key;
  }
  const int repeat_due = bt_keymap_repeats(key) &&
    now_ms - hold->pressed_ms >= CEC_REPEAT_DELAY_MS &&
    now_ms - hold->pressed_ms <= CEC_REPEAT_LIMIT_MS &&
    now_ms - hold->sent_ms >= CEC_REPEAT_INTERVAL_MS;
  if (!repeat_due) return UI_KEY_NONE;
  hold->sent_ms = now_ms;
  return key;
}

void cec_hold_release(struct cec_hold *hold) {
  hold->key = UI_KEY_NONE;
}

static int addresses_plausible(const uint8_t addresses[2], uint8_t own_logical) {
  const uint8_t destination = addresses[1];
  const int addressed = destination == own_logical || destination == CEC_ADDRESS_BROADCAST;
  return addresses[0] <= CEC_ADDRESS_BROADCAST && addressed;
}

static enum cec_tv_power tv_power_of(const struct cec_box *box, const struct cec_frame *frame) {
  if (frame->opcode == CEC_STANDBY) return CEC_TV_POWER_STANDBY;
  if (frame->opcode == CEC_REPORT_POWER_STATUS && frame->operand_count >= 1) {
    return reported_power(frame->operands[0], box->tv_power);
  }
  if (box->tv_power == CEC_TV_POWER_STANDBY && shows_tv_in_use(frame)) return CEC_TV_POWER_UNKNOWN;
  if (!is_panasonic_vendor_command(frame)) return box->tv_power;
  const uint8_t command = frame->operands[3];
  const uint8_t detail = frame->operand_count >= 5 ? frame->operands[4] : 0xff;
  if (command == VIERA_POWER_CHANGE && detail == VIERA_POWERED_UP) return CEC_TV_POWER_ON;
  if (command == VIERA_POWER_CHANGE && detail == VIERA_POWERED_DOWN) return CEC_TV_POWER_STANDBY;
  if (command == VIERA_SOURCE_CHECK) return CEC_TV_POWER_ON;
  return box->tv_power;
}

static int shows_tv_in_use(const struct cec_frame *frame) {
  switch (frame->opcode) {
  case CEC_ROUTING_CHANGE:
  case CEC_SET_STREAM_PATH:
  case CEC_ACTIVE_SOURCE:
  case CEC_REQUEST_ACTIVE_SOURCE:
  case CEC_USER_CONTROL_PRESSED:
    return 1;
  default:
    return 0;
  }
}

static enum cec_tv_power reported_power(uint8_t power, enum cec_tv_power before) {
  if (power == CEC_POWER_ON) return CEC_TV_POWER_ON;
  if (power == CEC_POWER_STANDBY || power == CEC_POWER_TURNING_OFF) return CEC_TV_POWER_STANDBY;
  return before;
}

static int names_box(const struct cec_box *box, const struct cec_frame *frame, unsigned at) {
  return frame->operands[at] == box->physical[0] && frame->operands[at + 1] == box->physical[1];
}

static int add_reply(struct cec_reply *out, int used, struct cec_reply reply) {
  if (used >= CEC_REPLY_LIMIT) return used;
  out[used] = reply;
  return used + 1;
}

static int add_pair(struct cec_reply *out, struct cec_reply first, struct cec_reply second) {
  return add_reply(out, add_reply(out, 0, first), second);
}

static struct cec_reply reply_of(const char *name, uint8_t destination, uint8_t opcode,
  const uint8_t *operands, unsigned count) {
  struct cec_reply reply = {name, destination, opcode, {0}, 0};
  reply.operand_count = count < CEC_OPERAND_LIMIT ? count : CEC_OPERAND_LIMIT;
  if (operands) memcpy(reply.operands, operands, reply.operand_count);
  return reply;
}

static int is_silent(uint8_t opcode) {
  for (size_t i = 0; i < SILENT_OPCODE_COUNT; i++) {
    if (silent_opcodes[i] == opcode) return 1;
  }
  return 0;
}

static int is_panasonic_vendor_command(const struct cec_frame *frame) {
  return frame->opcode == CEC_VENDOR_COMMAND_WITH_ID && frame->operand_count >= 4 &&
    !memcmp(frame->operands, panasonic_vendor, 3);
}

static int asks_panasonic_capabilities(const struct cec_box *box, const struct cec_frame *frame) {
  return frame->opcode == CEC_VENDOR_COMMAND && frame->destination == box->logical &&
    frame->operand_count >= 3 && frame->operands[0] == VIERA_CAPABILITIES_ASK &&
    frame->operands[1] == VIERA_CAPABILITIES_ASK_QUERY;
}

static int viera_replies(const struct cec_box *box, const struct cec_frame *frame,
  struct cec_reply *out) {
  const int directed = frame->destination == box->logical;
  if (directed && frame->opcode == CEC_GIVE_DEVICE_VENDOR_ID) {
    const int used = add_reply(out, 0, reply_of("DEVICE_VENDOR_ID", CEC_ADDRESS_BROADCAST,
      CEC_DEVICE_VENDOR_ID, panasonic_vendor, 3));
    return add_reply(out, used, cec_panasonic_capabilities());
  }
  if (directed && frame->opcode == CEC_GIVE_PHYSICAL_ADDRESS) {
    const int used = add_reply(out, 0, physical_address_of(box));
    return add_capabilities_once(box, out, used);
  }
  if (directed && frame->opcode == CEC_REPORT_POWER_STATUS && frame->operand_count >= 1 &&
    frame->operands[0] == CEC_POWER_ON) {
    return add_capabilities_once(box, out, 0);
  }
  if (frame->opcode == CEC_DEVICE_VENDOR_ID) return add_capabilities_once(box, out, 0);
  if (asks_panasonic_capabilities(box, frame)) {
    const int used = add_reply(out, 0, cec_panasonic_capabilities());
    return add_activation_if_shown(box, out, used);
  }
  if (!is_panasonic_vendor_command(frame)) return -1;
  const uint8_t command = frame->operands[3];
  const uint8_t detail = frame->operand_count >= 5 ? frame->operands[4] : 0xff;
  const int powered_up = command == VIERA_POWER_CHANGE && detail == VIERA_POWERED_UP;
  const int source_check = directed && command == VIERA_SOURCE_CHECK &&
    detail == VIERA_SOURCE_CHECK_READY;
  if (powered_up) {
    const int used = add_reply(out, 0, cec_panasonic_capabilities());
    return add_activation_if_shown(box, out, used);
  }
  if (source_check) return add_activation_if_shown(box, out, 0);
  return 0;
}

static int add_capabilities_once(const struct cec_box *box, struct cec_reply *out, int used) {
  if (box->capabilities_sent) return used;
  return add_reply(out, used, cec_panasonic_capabilities());
}

static int add_active_source_if_shown(const struct cec_box *box, struct cec_reply *out, int used) {
  if (!box->active || !box->awake) return used;
  return add_reply(out, used, reply_of("ACTIVE_SOURCE", CEC_ADDRESS_BROADCAST, CEC_ACTIVE_SOURCE,
    box->physical, 2));
}

static int add_activation_if_shown(const struct cec_box *box, struct cec_reply *out, int used) {
  const int with_source = add_active_source_if_shown(box, out, used);
  if (with_source == used) return used;
  return add_reply(out, with_source, cec_menu_activated());
}

static struct cec_reply physical_address_of(const struct cec_box *box) {
  const uint8_t physical[3] = {box->physical[0], box->physical[1], box->device_type};
  return reply_of("REPORT_PHYSICAL_ADDRESS", CEC_ADDRESS_BROADCAST, CEC_REPORT_PHYSICAL_ADDRESS,
    physical, 3);
}
