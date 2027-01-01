#ifndef FREETVBOX_TV_CEC_H
#define FREETVBOX_TV_CEC_H

#include <stddef.h>
#include <stdint.h>
#include "tv_follow.h"
#include "tv_volume.h"
#include "ui.h"

enum tv_cec_off_moment {
  TV_CEC_OFF_BEFORE_MUTE,
  TV_CEC_OFF_AFTER_MUTE,
};

void tv_cec_start(void);
void tv_cec_turn_off(enum tv_cec_off_moment moment);
int tv_cec_try_turn_off(const char *way_name, char *out, size_t size);
void tv_cec_turn_on(void);
void tv_cec_ask_input(void);
int tv_cec_shows_box(void);
int tv_cec_tv_busy_elsewhere(void);
void tv_cec_note_standby(enum standby_cause cause);
void tv_cec_note_awake(void);
void tv_cec_note_use(void);
int tv_cec_off_seconds_left(void);
int tv_cec_take_off(void);
void tv_cec_note_screensaver(void);
void tv_cec_note_hotplug(void);
void tv_cec_answer_tv_wake(void);
void tv_cec_note_own_key(void);
unsigned tv_cec_press_tv_key(uint8_t code);
enum tv_volume_answer tv_cec_volume_answer(unsigned press);
enum tv_volume_answer tv_cec_await_volume_answer(unsigned press);
enum tv_volume_answer tv_cec_newest_volume_answer(void);

#define TV_CEC_VOLUME_UP 0x41
#define TV_CEC_VOLUME_DOWN 0x42
#define TV_CEC_MUTE 0x43
long tv_cec_down_seconds(void);
void tv_cec_copy_reply(enum ui_cec_reply *reply, char *name, size_t size);

#endif
