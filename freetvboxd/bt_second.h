#pragma once
#include "bt_pad.h"
void bt_second_init(const char *run_directory, const char *data_directory,
  bt_pad_address_test *is_remote, const struct bt_pad_sinks *sinks);
int bt_second_owns(const uint8_t *address);
int bt_second_pairing_busy(void);
void bt_second_restore(void);
int bt_second_is_command(const char *command);
void bt_second_command(const char *command, int bluetooth_available, int remote_pairing);
void bt_second_publish(void);
void bt_second_stop_scan(const char *reason);
void bt_second_security_event(int event, void *message);
int bt_second_hid_event(int event, void *message);
int bt_second_is_open(void);
int bt_second_is_busy(void);
int bt_second_claims_report(uint8_t handle, const uint8_t address[BT_ADDRESS_BYTES]);
void bt_second_report(const uint8_t *header, const uint8_t *report, uint16_t length);
void bt_second_note_remote_key(const char *name);
void bt_second_tick(long long now);
