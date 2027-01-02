#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "bt_bond.h"

#define CAPTURE_HEADER_BYTES 8
#define CAPTURE_SECURITY_BYTES 276
#define CAPTURE_KEY_TYPE 6
#define CAPTURE_KEY_VALUE 8
#define CAPTURE_AUTH_SUCCESS 273
#define CAPTURE_DESCRIPTOR_LENGTH 16
#define CAPTURE_DESCRIPTOR_DATA 18
#define PID_ADDRESS_TYPE 16
#define LINE_BYTES (2 * BT_DESCRIPTOR_BYTES + 64)
#define FORMAT_VERSION 1

struct key_slot {
  uint8_t type;
  const char *name;
  size_t offset;
  size_t size;
};

static const struct key_slot key_slots[] = {
  {BT_KEY_PENC, "penc", offsetof(struct bt_bond, penc), BT_PENC_BYTES},
  {BT_KEY_PID, "pid", offsetof(struct bt_bond, pid), BT_PID_BYTES},
  {BT_KEY_PCSRK, "pcsrk", offsetof(struct bt_bond, pcsrk), BT_PCSRK_BYTES},
  {BT_KEY_LCSRK, "lcsrk", offsetof(struct bt_bond, lcsrk), BT_LCSRK_BYTES},
  {BT_KEY_LENC, "lenc", offsetof(struct bt_bond, lenc), BT_LENC_BYTES},
};
#define KEY_SLOT_COUNT (sizeof key_slots / sizeof key_slots[0])

static const struct key_slot *slot_of_type(uint8_t type);
static const struct key_slot *slot_of_name(const char *name);
static void write_hex(FILE *file, const char *name, const uint8_t *bytes, size_t size);
static int read_hex(const char *text, uint8_t *out, size_t size);
static int read_line(struct bt_bond *bond, const char *name, const char *value, int *version);
static int hex_digit(int c);
static uint32_t read_u32(const uint8_t *bytes);
static int read_capture_security(const uint8_t *capture, size_t size, struct bt_bond *bond);
static int read_capture_descriptor(const uint8_t *capture, size_t size, struct bt_bond *bond);

void bt_bond_add_key(struct bt_bond *bond, uint8_t type, const uint8_t value[BT_KEY_VALUE_BYTES]) {
  bond->key_mask |= type;
  const struct key_slot *slot = slot_of_type(type);
  if (slot) memcpy((uint8_t *)bond + slot->offset, value, slot->size);
  if (type == BT_KEY_PID) bond->address_type = value[PID_ADDRESS_TYPE];
}

void bt_bond_take_keys(struct bt_bond *bond, const struct bt_bond *fresh) {
  for (size_t i = 0; i < KEY_SLOT_COUNT; i++) {
    const struct key_slot *slot = &key_slots[i];
    if (!(fresh->key_mask & slot->type)) continue;
    memcpy((uint8_t *)bond + slot->offset, (const uint8_t *)fresh + slot->offset, slot->size);
  }
  if (fresh->key_mask & BT_KEY_PID) bond->address_type = fresh->address_type;
  bond->key_mask |= fresh->key_mask;
}

int bt_bond_usable(const struct bt_bond *bond) {
  static const uint8_t empty[BT_ADDRESS_BYTES];
  return memcmp(bond->address, empty, sizeof empty) && (bond->key_mask & BT_KEY_PENC) &&
    bond->device_type == BT_DEVICE_TYPE_BLE;
}

int bt_bond_write(const char *path, const struct bt_bond *bond) {
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  char address[18];
  bt_address_format(bond->address, address, sizeof address);
  fprintf(file, "version %d\naddress %s\naddress_type %u\ndevice_type %u\nname %s\n",
    FORMAT_VERSION, address, bond->address_type, bond->device_type, bond->name);
  fprintf(file, "keys %02x\n", bond->key_mask);
  for (size_t i = 0; i < KEY_SLOT_COUNT; i++) {
    if (!(bond->key_mask & key_slots[i].type)) continue;
    write_hex(file, key_slots[i].name, (const uint8_t *)bond + key_slots[i].offset,
      key_slots[i].size);
  }
  fprintf(file, "sub_class %u\nattr_mask %u\n", bond->sub_class, bond->attr_mask);
  write_hex(file, "descriptor", bond->descriptor, bond->descriptor_length);
  fflush(file);
  const int synced = fsync(fileno(file)) == 0;
  if (fclose(file) || !synced) return 1;
  return rename(temporary, path) ? 1 : 0;
}

int bt_bond_read(const char *path, struct bt_bond *bond) {
  memset(bond, 0, sizeof *bond);
  FILE *file = fopen(path, "r");
  if (!file) return 1;
  static char line[LINE_BYTES];
  int version = 0;
  int failed = 0;
  while (!failed && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\r\n")] = 0;
    char *space = strchr(line, ' ');
    if (!space) continue;
    *space = 0;
    failed = read_line(bond, line, space + 1, &version);
  }
  fclose(file);
  if (failed || version != FORMAT_VERSION || !bt_bond_usable(bond)) {
    memset(bond, 0, sizeof *bond);
    return 1;
  }
  return 0;
}

int bt_bond_from_capture(const uint8_t *security, size_t security_size, const uint8_t *descriptor,
  size_t descriptor_size, struct bt_bond *bond) {
  memset(bond, 0, sizeof *bond);
  bond->device_type = BT_DEVICE_TYPE_BLE;
  if (read_capture_security(security, security_size, bond)) return 1;
  if (descriptor && read_capture_descriptor(descriptor, descriptor_size, bond)) return 1;
  snprintf(bond->name, sizeof bond->name, "Bluetooth remote");
  return bt_bond_usable(bond) ? 0 : 1;
}

int bt_address_parse(const char *text, uint8_t out[BT_ADDRESS_BYTES]) {
  unsigned parts[BT_ADDRESS_BYTES];
  char tail;
  if (sscanf(text, "%2x:%2x:%2x:%2x:%2x:%2x%c", &parts[0], &parts[1], &parts[2], &parts[3],
    &parts[4], &parts[5], &tail) != BT_ADDRESS_BYTES) return 1;
  for (int i = 0; i < BT_ADDRESS_BYTES; i++) out[i] = (uint8_t)parts[i];
  return 0;
}

void bt_address_format(const uint8_t address[BT_ADDRESS_BYTES], char *out, size_t size) {
  snprintf(out, size, "%02x:%02x:%02x:%02x:%02x:%02x", address[0], address[1], address[2],
    address[3], address[4], address[5]);
}

static int read_line(struct bt_bond *bond, const char *name, const char *value, int *version) {
  unsigned number = 0;
  if (!strcmp(name, "version")) return sscanf(value, "%d", version) != 1;
  if (!strcmp(name, "address")) return bt_address_parse(value, bond->address);
  if (!strcmp(name, "name")) {
    snprintf(bond->name, sizeof bond->name, "%s", value);
    return 0;
  }
  if (!strcmp(name, "descriptor")) {
    const size_t length = strlen(value) / 2;
    if (length > BT_DESCRIPTOR_BYTES || read_hex(value, bond->descriptor, length)) return 1;
    bond->descriptor_length = (uint16_t)length;
    return 0;
  }
  const struct key_slot *slot = slot_of_name(name);
  if (slot) {
    if (strlen(value) != 2 * slot->size) return 1;
    return read_hex(value, (uint8_t *)bond + slot->offset, slot->size);
  }
  const int is_hex = !strcmp(name, "keys");
  if (sscanf(value, is_hex ? "%x" : "%u", &number) != 1) return 1;
  if (is_hex) bond->key_mask = (uint8_t)number;
  else if (!strcmp(name, "address_type")) bond->address_type = (uint8_t)number;
  else if (!strcmp(name, "device_type")) bond->device_type = (uint8_t)number;
  else if (!strcmp(name, "sub_class")) bond->sub_class = (uint8_t)number;
  else if (!strcmp(name, "attr_mask")) bond->attr_mask = (uint16_t)number;
  return 0;
}

static int read_capture_security(const uint8_t *capture, size_t size, struct bt_bond *bond) {
  size_t offset = 0;
  int authenticated = 0;
  while (offset + CAPTURE_HEADER_BYTES <= size) {
    const uint32_t event = read_u32(capture + offset);
    const uint32_t length = read_u32(capture + offset + 4);
    const uint8_t *message = capture + offset + CAPTURE_HEADER_BYTES;
    if (length < CAPTURE_SECURITY_BYTES || offset + CAPTURE_HEADER_BYTES + length > size) return 1;
    if (event == BT_CAPTURE_BLE_KEY) {
      memcpy(bond->address, message, BT_ADDRESS_BYTES);
      bt_bond_add_key(bond, message[CAPTURE_KEY_TYPE], message + CAPTURE_KEY_VALUE);
    }
    if (event == BT_CAPTURE_AUTH_DONE && message[CAPTURE_AUTH_SUCCESS]) authenticated = 1;
    offset += CAPTURE_HEADER_BYTES + length;
  }
  return authenticated ? 0 : 1;
}

static int read_capture_descriptor(const uint8_t *capture, size_t size, struct bt_bond *bond) {
  if (size < CAPTURE_HEADER_BYTES + CAPTURE_DESCRIPTOR_DATA) return 1;
  if (read_u32(capture) != BT_CAPTURE_DESCRIPTOR) return 1;
  const uint8_t *message = capture + CAPTURE_HEADER_BYTES;
  const uint16_t length = (uint16_t)(message[CAPTURE_DESCRIPTOR_LENGTH] |
    message[CAPTURE_DESCRIPTOR_LENGTH + 1] << 8);
  if (length > BT_DESCRIPTOR_BYTES) return 1;
  if (CAPTURE_HEADER_BYTES + CAPTURE_DESCRIPTOR_DATA + (size_t)length > size) return 1;
  memcpy(bond->descriptor, message + CAPTURE_DESCRIPTOR_DATA, length);
  bond->descriptor_length = length;
  return 0;
}

static const struct key_slot *slot_of_type(uint8_t type) {
  for (size_t i = 0; i < KEY_SLOT_COUNT; i++) if (key_slots[i].type == type) return &key_slots[i];
  return NULL;
}

static const struct key_slot *slot_of_name(const char *name) {
  for (size_t i = 0; i < KEY_SLOT_COUNT; i++) {
    if (!strcmp(key_slots[i].name, name)) return &key_slots[i];
  }
  return NULL;
}

static void write_hex(FILE *file, const char *name, const uint8_t *bytes, size_t size) {
  fprintf(file, "%s ", name);
  for (size_t i = 0; i < size; i++) fprintf(file, "%02x", bytes[i]);
  fputc('\n', file);
}

static int read_hex(const char *text, uint8_t *out, size_t size) {
  for (size_t i = 0; i < size; i++) {
    const int high = hex_digit(text[2 * i]);
    const int low = high < 0 ? -1 : hex_digit(text[2 * i + 1]);
    if (low < 0) return 1;
    out[i] = (uint8_t)(high << 4 | low);
  }
  return 0;
}

static int hex_digit(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static uint32_t read_u32(const uint8_t *bytes) {
  return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
    (uint32_t)bytes[3] << 24;
}

int bt_descriptor_has_voice(const uint8_t *descriptor, size_t length) {
  uint32_t usage_page = 0;
  uint32_t report_id = 0;
  uint32_t report_size = 0;
  uint32_t report_count = 0;
  for (size_t at = 0; at < length;) {
    const uint8_t prefix = descriptor[at];
    if (prefix == 0xfe) {
      at += at + 1 < length ? 3u + descriptor[at + 1] : length;
      continue;
    }
    const size_t size = (prefix & 3) == 3 ? 4 : prefix & 3;
    if (at + 1 + size > length) break;
    uint32_t value = 0;
    for (size_t i = 0; i < size; i++) value |= (uint32_t)descriptor[at + 1 + i] << (8 * i);
    const uint8_t item = prefix & 0xfc;
    if (item == 0x04) usage_page = value;
    if (item == 0x84) report_id = value;
    if (item == 0x74) report_size = value;
    if (item == 0x94) report_count = value;
    const int vendor = usage_page >= 0xff00 && usage_page <= 0xffff;
    if (item == 0x80 && report_id == BT_VOICE_REPORT_ID && vendor &&
      report_size * report_count >= BT_VOICE_REPORT_BITS) return 1;
    at += 1 + size;
  }
  return 0;
}
