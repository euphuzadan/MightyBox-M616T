#ifndef FREETVBOX_BT_PAD_H
#define FREETVBOX_BT_PAD_H

#include <stdint.h>
#include "bt_bond.h"

typedef int bt_pad_address_test(const uint8_t address[BT_ADDRESS_BYTES]);
typedef void bt_pad_key_sink(const char *name, int pressed);
typedef int bt_pad_buttons_sink(uint32_t buttons);
typedef int bt_pad_message_sink(const char *message);

struct bt_pad_sinks {
  bt_pad_key_sink *send_key;
  bt_pad_buttons_sink *send_buttons;
  bt_pad_message_sink *send_message;
};

void bt_pad_init(const char *run_directory, const char *data_directory,
  bt_pad_address_test *is_remote, const struct bt_pad_sinks *sinks);
int bt_pad_owns(const uint8_t *address);
int bt_pad_pairing_busy(void);
void bt_pad_restore(void);
int bt_pad_is_command(const char *command);
void bt_pad_command(const char *command, int bluetooth_available, int remote_pairing);
void bt_pad_publish(void);
void bt_pad_stop_scan(const char *reason);
void bt_pad_security_event(int event, void *message);
int bt_pad_hid_event(int event, void *message);
int bt_pad_is_open(void);
int bt_pad_is_busy(void);
int bt_pad_claims_report(uint8_t handle, const uint8_t address[BT_ADDRESS_BYTES]);
void bt_pad_report(const uint8_t *header, const uint8_t *report, uint16_t length);
void bt_pad_note_remote_key(const char *name);
void bt_pad_tick(long long now);

#endif
