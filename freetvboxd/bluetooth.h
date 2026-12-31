#ifndef FREETVBOX_BLUETOOTH_H
#define FREETVBOX_BLUETOOTH_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

typedef int (*bluetooth_message_fn)(const char *message);

void bluetooth_start(void);
void bluetooth_set_message_handler(bluetooth_message_fn handler);
int bluetooth_queue_key(const char *message);
int bluetooth_note_pad_buttons(const char *message);
uint32_t bluetooth_pad_buttons(void);
uint32_t bluetooth_second_buttons(void);
void bluetooth_select_pad(int second, struct ui_game_pad *out);
void bluetooth_pair(void);
void bluetooth_cancel_pairing(void);
void bluetooth_forget(void);
void bluetooth_send_audio_command(const char *command);
void bluetooth_send_pad_command(const char *command);
unsigned bluetooth_copy(struct ui_bluetooth *out);
void bluetooth_search_game_pads(void);
void bluetooth_pair_game_pad(const char *address);
void bluetooth_cancel_game_pad_search(void);
void bluetooth_forget_game_pad(void);
unsigned bluetooth_game_pad_copy(struct ui_game_pad *out);
int bluetooth_parse_game_pad(const char *message, struct ui_game_pad *pad);
void bluetooth_status_json(char *out, size_t size);
int bluetooth_parse_state(const char *message, struct ui_bluetooth *out);

#endif
