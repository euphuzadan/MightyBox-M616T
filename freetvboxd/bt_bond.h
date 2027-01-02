#ifndef FREETVBOX_BT_BOND_H
#define FREETVBOX_BT_BOND_H

#include <stddef.h>
#include <stdint.h>

#define BT_ADDRESS_BYTES 6
#define BT_NAME_BYTES 64
#define BT_DESCRIPTOR_BYTES 800
#define BT_KEY_VALUE_BYTES 28
#define BT_PENC_BYTES 28
#define BT_PID_BYTES 23
#define BT_PCSRK_BYTES 24
#define BT_LCSRK_BYTES 24
#define BT_LENC_BYTES 20
#define BT_KEY_PENC 0x01
#define BT_KEY_PID 0x02
#define BT_KEY_PCSRK 0x04
#define BT_KEY_LENC 0x10
#define BT_KEY_LID 0x20
#define BT_KEY_LCSRK 0x40
#define BT_DEVICE_TYPE_BLE 2
#define BT_CAPTURE_AUTH_DONE 3
#define BT_CAPTURE_BLE_KEY 12
#define BT_CAPTURE_DESCRIPTOR 10

struct bt_bond {
  uint8_t address[BT_ADDRESS_BYTES];
  uint8_t address_type;
  uint8_t device_type;
  char name[BT_NAME_BYTES];
  uint8_t key_mask;
  uint8_t penc[BT_PENC_BYTES];
  uint8_t pid[BT_PID_BYTES];
  uint8_t pcsrk[BT_PCSRK_BYTES];
  uint8_t lcsrk[BT_LCSRK_BYTES];
  uint8_t lenc[BT_LENC_BYTES];
  uint8_t sub_class;
  uint16_t attr_mask;
  uint16_t descriptor_length;
  uint8_t descriptor[BT_DESCRIPTOR_BYTES];
};

void bt_bond_add_key(struct bt_bond *bond, uint8_t type, const uint8_t value[BT_KEY_VALUE_BYTES]);
void bt_bond_take_keys(struct bt_bond *bond, const struct bt_bond *fresh);
int bt_bond_usable(const struct bt_bond *bond);
#define BT_VOICE_REPORT_ID 0x1e
#define BT_VOICE_REPORT_BITS 160

int bt_descriptor_has_voice(const uint8_t *descriptor, size_t length);
int bt_bond_write(const char *path, const struct bt_bond *bond);
int bt_bond_read(const char *path, struct bt_bond *bond);
int bt_bond_from_capture(const uint8_t *security, size_t security_size, const uint8_t *descriptor,
  size_t descriptor_size, struct bt_bond *bond);
int bt_address_parse(const char *text, uint8_t out[BT_ADDRESS_BYTES]);
void bt_address_format(const uint8_t address[BT_ADDRESS_BYTES], char *out, size_t size);

#endif
