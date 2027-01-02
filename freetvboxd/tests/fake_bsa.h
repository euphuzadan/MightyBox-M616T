#ifndef FREETVBOX_FAKE_BSA_H
#define FREETVBOX_FAKE_BSA_H

#define FAKE_SLOTS 7
#define FAKE_STACK_DEVICES 11
#define FAKE_NO_HANDLE 0xff
#define FAKE_ALREADY_OPEN 1703
#define FAKE_BAD_HANDLE 13
#define FAKE_ALLOCATION_FAILED 206
#define FAKE_CLOSE_REFUSED 405
#define FAKE_KEYS 8
#define FAKE_NOT_THERE 408
#define FAKE_LINKS 4
#define FAKE_LINK_TABLE_FULL 9
#define FAKE_HANDLES 256
#define FAKE_SUBCOMMAND_AT 10
#define FAKE_LIGHTS_SUBCOMMAND 0x30

struct fake_slot {
  int used;
  uint8_t handle;
  uint8_t address[BT_ADDRESS_BYTES];
  int open;
  int added;
};

struct fake_stack_device {
  int used;
  uint8_t handle;
  uint8_t address[BT_ADDRESS_BYTES];
  int background;
  int classic;
};

struct fake_key {
  uint8_t address[BT_ADDRESS_BYTES];
  int kept;
  int linked;
  int heard;
  int record;
  int bredr;
};

static struct {
  struct fake_key keys[FAKE_KEYS];
  struct fake_slot slots[FAKE_SLOTS];
  struct fake_stack_device devices[FAKE_STACK_DEVICES];
  uint16_t open_always;
  int opens;
  int scans;
  int aborts;
  int searching;
  int search_stopped;
  int early_opens;
  int update;
  bsa_event_fn *scan_callback;
  void (*during_add)(void);
  int closes_come_later;
  uint8_t late_closes[FAKE_SLOTS];
  int late_close_count;
  int descriptors_asked;
  int sends;
  uint8_t lights[FAKE_HANDLES];
} fake;

static const uint8_t fake_no_address[BT_ADDRESS_BYTES];

static struct fake_key *fake_key_of(const uint8_t *address) {
  for (int i = 0; i < FAKE_KEYS; i++) {
    struct fake_key *key = &fake.keys[i];
    if (!memcmp(key->address, address, BT_ADDRESS_BYTES)) return key;
    if (key->kept || key->linked || key->heard || key->record || key->bredr) continue;
    memcpy(key->address, address, BT_ADDRESS_BYTES);
    return key;
  }
  return &fake.keys[0];
}

static struct fake_slot *fake_slot_of_address(const uint8_t *address) {
  for (int i = 0; i < FAKE_SLOTS; i++) {
    struct fake_slot *slot = &fake.slots[i];
    if (slot->used && !memcmp(slot->address, address, BT_ADDRESS_BYTES)) return slot;
  }
  return NULL;
}

static struct fake_slot *fake_slot_of_handle(uint8_t handle) {
  for (int i = 0; i < FAKE_SLOTS; i++) {
    if (fake.slots[i].used && fake.slots[i].handle == handle) return &fake.slots[i];
  }
  return NULL;
}

static struct fake_slot *fake_new_slot(const uint8_t *address, uint8_t handle) {
  for (int i = 0; i < FAKE_SLOTS; i++) {
    struct fake_slot *slot = &fake.slots[i];
    if (slot->used) continue;
    memset(slot, 0, sizeof *slot);
    slot->used = 1;
    slot->handle = handle;
    memcpy(slot->address, address, BT_ADDRESS_BYTES);
    return slot;
  }
  return NULL;
}

static struct fake_stack_device *fake_device_of_handle(uint8_t handle) {
  for (int i = 0; i < FAKE_STACK_DEVICES; i++) {
    if (fake.devices[i].used && fake.devices[i].handle == handle) return &fake.devices[i];
  }
  return NULL;
}

static int fake_is_known(const uint8_t *address) {
  for (int i = 0; i < FAKE_STACK_DEVICES; i++) {
    const struct fake_stack_device *device = &fake.devices[i];
    if (device->used && !memcmp(device->address, address, BT_ADDRESS_BYTES)) return 1;
  }
  return 0;
}

static struct fake_stack_device *fake_device_of_address(const uint8_t *address) {
  int vacant = -1;
  for (int i = 0; i < FAKE_STACK_DEVICES; i++) {
    struct fake_stack_device *device = &fake.devices[i];
    if (device->used && !memcmp(device->address, address, BT_ADDRESS_BYTES)) return device;
    if (!device->used && vacant < 0) vacant = i;
  }
  struct fake_stack_device *device = &fake.devices[vacant];
  memset(device, 0, sizeof *device);
  device->used = 1;
  const int bredr = fake_key_of(address)->bredr;
  device->handle = (uint8_t)(bredr ? vacant : (vacant + 1) << 4);
  memcpy(device->address, address, BT_ADDRESS_BYTES);
  return device;
}

static void fake_send_close(uint8_t handle) {
  union bsa_hh_msg message;
  memset(&message, 0, sizeof message);
  message.close.handle = handle;
  hid_event(BSA_HH_CLOSE_EVT, &message);
}

static void fake_link_fails(const uint8_t *address, uint16_t status) {
  const struct fake_stack_device *device = fake_device_of_address(address);
  struct fake_slot *slot = fake_slot_of_address(address);
  if (slot && !slot->added) memset(slot, 0, sizeof *slot);
  union bsa_hh_msg message;
  memset(&message, 0, sizeof message);
  memcpy(message.open.bd_addr, address, BT_ADDRESS_BYTES);
  message.open.handle = device->handle;
  message.open.status = status;
  hid_event(BSA_HH_OPEN_EVT, &message);
}

static uint8_t fake_link_opens(const uint8_t *address) {
  struct fake_stack_device *device = fake_device_of_address(address);
  if (device->classic) {
    fake_link_fails(address, FAKE_NOT_THERE);
    return FAKE_NO_HANDLE;
  }
  fake_key_of(address)->record = 1;
  if (!fake_slot_of_handle(device->handle)) fake_new_slot(fake_no_address, device->handle);
  struct fake_slot *slot = fake_slot_of_address(address);
  if (slot) slot->open = 1;
  union bsa_hh_msg message;
  memset(&message, 0, sizeof message);
  memcpy(message.open.bd_addr, address, BT_ADDRESS_BYTES);
  message.open.handle = device->handle;
  message.open.le_hid = 1;
  hid_event(BSA_HH_OPEN_EVT, &message);
  return device->handle;
}

static int fake_open_links(void) {
  int open = 0;
  for (int i = 0; i < FAKE_SLOTS; i++) open += fake.slots[i].used && fake.slots[i].open;
  return open;
}

__attribute__((unused)) static uint8_t fake_classic_link_opens(const uint8_t *address) {
  fake_key_of(address)->bredr = 1;
  struct fake_stack_device *device = fake_device_of_address(address);
  device->classic = 0;
  if (fake_open_links() >= FAKE_LINKS) {
    fake_link_fails(address, FAKE_LINK_TABLE_FULL);
    return FAKE_NO_HANDLE;
  }
  return fake_link_opens(address);
}

__attribute__((unused)) static void fake_late_closes(void) {
  const int count = fake.late_close_count;
  fake.late_close_count = 0;
  for (int i = 0; i < count; i++) fake_send_close(fake.late_closes[i]);
}

static void fake_link_closes(uint8_t handle) {
  struct fake_slot *slot = fake_slot_of_handle(handle);
  if (slot) slot->open = 0;
  fake_send_close(handle);
}

uint16_t BSA_HhOpenInit(struct bsa_hh_open *request) {
  memset(request, 0, sizeof *request);
  return BSA_OK;
}

uint16_t BSA_HhOpen(struct bsa_hh_open *request) {
  fake.opens++;
  fake.early_opens += fake.searching || fake.search_stopped;
  if (fake.open_always) return fake.open_always;
  const struct fake_slot *slot = fake_slot_of_address(request->bd_addr);
  if (slot && slot->open) return FAKE_ALREADY_OPEN;
  if (!slot && !fake_new_slot(request->bd_addr, 0)) return FAKE_ALLOCATION_FAILED;
  const struct fake_key *key = fake_key_of(request->bd_addr);
  fake_device_of_address(request->bd_addr)->classic = !key->heard && !key->record && !key->bredr;
  return BSA_OK;
}

uint16_t BSA_HhAddDevInit(struct bsa_hh_add_dev *request) {
  memset(request, 0, sizeof *request);
  return BSA_OK;
}

uint16_t BSA_HhAddDev(struct bsa_hh_add_dev *request) {
  void (*during_add)(void) = fake.during_add;
  fake.during_add = NULL;
  if (during_add) during_add();
  struct fake_slot *slot = fake_slot_of_address(request->bd_addr);
  if (!slot) slot = fake_new_slot(request->bd_addr, 0);
  if (!slot) return FAKE_ALLOCATION_FAILED;
  if (!slot->added) {
    const int fresh = !fake_is_known(request->bd_addr);
    struct fake_stack_device *device = fake_device_of_address(request->bd_addr);
    if (fresh) device->background = 1;
    slot->handle = device->handle;
  }
  slot->added = 1;
  request->handle = slot->handle;
  return BSA_OK;
}

uint16_t BSA_HhRemoveDevInit(struct bsa_hh_remove_dev *request) {
  memset(request, 0, sizeof *request);
  return BSA_OK;
}

uint16_t BSA_HhRemoveDev(struct bsa_hh_remove_dev *request) {
  const struct fake_slot *asked = fake_slot_of_address(request->bd_addr);
  if (!asked) return 406;
  struct fake_stack_device *device = fake_device_of_handle(asked->handle);
  if (!device) return FAKE_BAD_HANDLE;
  const uint8_t handle = device->handle;
  struct fake_slot *slot = fake_slot_of_address(device->address);
  memset(device, 0, sizeof *device);
  if (!slot) return BSA_OK;
  const int was_open = slot->open;
  memset(slot, 0, sizeof *slot);
  if (was_open) fake_send_close(handle);
  return BSA_OK;
}

uint16_t BSA_HhCloseInit(struct bsa_hh_handle *request) {
  request->handle = 0;
  return BSA_OK;
}

uint16_t BSA_HhClose(struct bsa_hh_handle *request) {
  struct fake_slot *slot = fake_slot_of_handle(request->handle);
  if (!slot || !slot->open) return FAKE_CLOSE_REFUSED;
  if (fake.closes_come_later) {
    slot->open = 0;
    fake.late_closes[fake.late_close_count++] = request->handle;
  }
  return BSA_OK;
}

uint16_t BSA_SecRemoveDevice(struct bsa_sec_remove_dev *request) {
  for (int i = 0; i < FAKE_KEYS; i++) {
    struct fake_key *key = &fake.keys[i];
    const int asked = !memcmp(key->address, request->bd_addr, BT_ADDRESS_BYTES);
    if (asked && !key->linked) {
      key->kept = key->record = 0;
    }
  }
  return BSA_OK;
}

uint16_t BSA_SecAddDevice(struct bsa_sec_add_dev *request) {
  fake_key_of(request->bd_addr)->record = 1;
  return BSA_OK;
}

uint16_t BSA_DiscStartInit(struct bsa_disc_start *request) {
  memset(request, 0, sizeof *request);
  return BSA_OK;
}

uint16_t BSA_DiscStart(struct bsa_disc_start *request) {
  fake.scans++;
  fake.searching = 1;
  fake.scan_callback = request->callback;
  for (int i = 0; i < FAKE_KEYS; i++) fake.keys[i].heard = 0;
  fake.update = request->update;
  return BSA_OK;
}

__attribute__((unused)) static void fake_search_ends(void) {
  fake.searching = 0;
  fake.search_stopped = 0;
  fake.scan_callback(BSA_DISC_CMPL_EVT, NULL);
}

uint16_t BSA_DiscAbort(struct bsa_dummy *request) {
  (void)request;
  fake.aborts++;
  fake.search_stopped |= fake.searching;
  fake.searching = 0;
  return BSA_OK;
}

#define FAKE_CALL(name, type) \
  uint16_t name(type *request) { \
    (void)request; \
    return BSA_OK; \
  }
#define FAKE_INIT(name, type) \
  uint16_t name##Init(type *request) { \
    memset(request, 0, sizeof *request); \
    return BSA_OK; \
  }
#define FAKE_PAIR(name, type) \
  FAKE_INIT(name, type) \
  FAKE_CALL(name, type)

FAKE_CALL(BSA_DiscAbortInit, struct bsa_dummy)
FAKE_PAIR(BSA_MgtOpen, struct bsa_mgt_open)
FAKE_PAIR(BSA_SecSetSecurity, struct bsa_sec_set_security)
FAKE_PAIR(BSA_SecSpCfmReply, struct bsa_sec_cfm_reply)
FAKE_CALL(BSA_SecAddDeviceInit, struct bsa_sec_add_dev)
FAKE_CALL(BSA_SecRemoveDeviceInit, struct bsa_sec_remove_dev)
FAKE_PAIR(BSA_DmSetConfig, struct bsa_dm_set_config)
FAKE_PAIR(BSA_HhEnable, struct bsa_hh_enable)
FAKE_INIT(BSA_HhGetDscpInfo, struct bsa_hh_handle)
FAKE_INIT(BSA_HhSendData, struct bsa_hh_send_data)
FAKE_PAIR(BSA_HhSetReport, struct bsa_hh_set_report)
FAKE_PAIR(BSA_SecPinCodeReply, struct bsa_sec_pin_code_reply)
FAKE_PAIR(BSA_SecAuthorizeReply, struct bsa_sec_auth_reply)
FAKE_PAIR(BSA_BleEnable, struct bsa_dummy)
FAKE_PAIR(BSA_BleClAppRegister, struct bsa_ble_cl_register)
FAKE_PAIR(BSA_BleClCacheLoad, struct bsa_ble_cl_cache_load)
FAKE_PAIR(BSA_BleClConnect, struct bsa_ble_cl_connect)
FAKE_PAIR(BSA_BleClRead, struct bsa_ble_cl_read)
FAKE_PAIR(BSA_BleClClose, struct bsa_ble_cl_close)

uint16_t BSA_HhGetDscpInfo(struct bsa_hh_handle *request) {
  (void)request;
  fake.descriptors_asked++;
  return BSA_OK;
}

uint16_t BSA_HhSendData(struct bsa_hh_send_data *request) {
  fake.sends++;
  const uint8_t *sent = request->data.data;
  if (sent[FAKE_SUBCOMMAND_AT] == FAKE_LIGHTS_SUBCOMMAND) {
    fake.lights[request->handle] = sent[FAKE_SUBCOMMAND_AT + 1];
  }
  return BSA_OK;
}

#endif
