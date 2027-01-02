#ifndef FREETVBOX_CEC_MESSAGES_H
#define FREETVBOX_CEC_MESSAGES_H

#include <stdint.h>
#include "ui.h"

#define CEC_ADDRESS_TV 0x0
#define CEC_ADDRESS_AMPLIFIER 0x5
#define CEC_ADDRESS_BROADCAST 0xf
#define CEC_ADDRESS_UNKNOWN 0xff
#define CEC_OPERAND_LIMIT 15
#define CEC_REPLY_LIMIT 3
#define CEC_HOLD_RELEASE_MS 550
#define CEC_REPEAT_DELAY_MS 500
#define CEC_REPEAT_INTERVAL_MS 150
#define CEC_REPEAT_LIMIT_MS 30000
#define CEC_DEVICE_TYPE_RECORDER 0x01
#define CEC_DEVICE_TYPE_TUNER 0x03
#define CEC_DEVICE_TYPE_PLAYBACK 0x04

#define CEC_FEATURE_ABORT 0x00
#define CEC_IMAGE_VIEW_ON 0x04
#define CEC_TEXT_VIEW_ON 0x0d
#define CEC_STANDBY 0x36
#define CEC_USER_CONTROL_PRESSED 0x44
#define CEC_USER_CONTROL_RELEASED 0x45
#define CEC_GIVE_OSD_NAME 0x46
#define CEC_SET_OSD_NAME 0x47
#define CEC_SET_SYSTEM_AUDIO_MODE 0x72
#define CEC_GIVE_SYSTEM_AUDIO_MODE_STATUS 0x7d
#define CEC_SYSTEM_AUDIO_MODE_STATUS 0x7e
#define CEC_ROUTING_CHANGE 0x80
#define CEC_ROUTING_INFORMATION 0x81
#define CEC_ACTIVE_SOURCE 0x82
#define CEC_GIVE_PHYSICAL_ADDRESS 0x83
#define CEC_REPORT_PHYSICAL_ADDRESS 0x84
#define CEC_REQUEST_ACTIVE_SOURCE 0x85
#define CEC_SET_STREAM_PATH 0x86
#define CEC_DEVICE_VENDOR_ID 0x87
#define CEC_GIVE_DEVICE_VENDOR_ID 0x8c
#define CEC_MENU_REQUEST 0x8d
#define CEC_MENU_STATUS 0x8e
#define CEC_GIVE_POWER_STATUS 0x8f
#define CEC_REPORT_POWER_STATUS 0x90
#define CEC_VENDOR_COMMAND 0x89
#define CEC_INACTIVE_SOURCE 0x9d
#define CEC_CEC_VERSION 0x9e
#define CEC_GET_CEC_VERSION 0x9f
#define CEC_VENDOR_COMMAND_WITH_ID 0xa0

#define CEC_ABORT_UNRECOGNISED 0x00
#define CEC_ABORT_WRONG_MODE 0x01
#define CEC_UI_VOLUME_UP 0x41
#define CEC_UI_VOLUME_DOWN 0x42
#define CEC_UI_MUTE 0x43

struct cec_frame {
  uint8_t source;
  uint8_t destination;
  uint8_t opcode;
  uint8_t operands[CEC_OPERAND_LIMIT];
  unsigned operand_count;
};

struct cec_claim {
  uint8_t device_type;
  uint8_t logical;
};

enum cec_tv_power {
  CEC_TV_POWER_UNKNOWN,
  CEC_TV_POWER_ON,
  CEC_TV_POWER_STANDBY,
};

struct cec_box {
  uint8_t logical;
  uint8_t device_type;
  uint8_t physical[2];
  int awake;
  int active;
  int route_heard;
  int tv_panasonic;
  int capabilities_sent;
  enum cec_tv_power tv_power;
};

struct cec_reply {
  const char *name;
  uint8_t destination;
  uint8_t opcode;
  uint8_t operands[CEC_OPERAND_LIMIT];
  unsigned operand_count;
};

enum cec_tv_off_frames {
  CEC_TV_OFF_DIRECT,
  CEC_TV_OFF_BROADCAST,
  CEC_TV_OFF_INACTIVE_THEN_DIRECT,
  CEC_TV_OFF_ACTIVE_THEN_DIRECT,
  CEC_TV_OFF_POWER_OFF_KEY,
};

struct cec_tv_off_way {
  const char *name;
  enum cec_tv_off_frames frames;
  int after_mute;
};

struct cec_hold {
  enum ui_key key;
  int64_t pressed_ms;
  int64_t seen_ms;
  int64_t sent_ms;
};

int cec_frame_read(const uint8_t *buffer, unsigned length, const uint8_t addresses[2],
  uint8_t own_logical, struct cec_frame *frame);
void cec_follow_route(struct cec_box *box, const struct cec_frame *frame);
int cec_tv_shows_box(const struct cec_box *box);
struct cec_reply cec_ask_active_source(void);
void cec_follow_tv(struct cec_box *box, const struct cec_frame *frame);
struct cec_reply cec_panasonic_capabilities(void);
struct cec_reply cec_menu_activated(void);
struct cec_claim cec_claim_of_name(const char *name);
int cec_replies(const struct cec_box *box, const struct cec_frame *frame, struct cec_reply *out);
int cec_own_key_replies(struct cec_box *box, struct cec_reply *out);
enum ui_key cec_key_of_code(uint8_t code);
extern const struct cec_tv_off_way cec_tv_off_ways[];
extern const unsigned cec_tv_off_way_count;
struct cec_tv_off_way cec_tv_off_default(void);
const struct cec_tv_off_way *cec_tv_off_way_of_name(const char *name);
int cec_tv_off_replies(enum cec_tv_off_frames frames, const struct cec_box *box,
  struct cec_reply *out);
enum ui_key cec_hold_press(struct cec_hold *hold, uint8_t code, int64_t now_ms);
void cec_hold_release(struct cec_hold *hold);

#endif
