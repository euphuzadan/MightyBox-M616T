#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "bt_audio.h"
#include "bt_bsa.h"
#include "bt_device_kind.h"
#include "bt_hid_device.h"
#include "bt_pad.h"
#include "bt_pad_report.h"
#include "xbox_start.h"

#ifndef BT_PAD_PLAYER
#define BT_PAD_PLAYER 1
#endif
#include "bt_service.h"
#include "disk_flush.h"
#include "monotonic.h"

#define PATH_BYTES 256
#define RESULT_BYTES 128
#define SEEN_LIMIT 24
#define EIR_BYTES 240
#define BOND_MAGIC 0x50414431u
#define BOND_VERSION 1
#define LINK_KEY_BYTES 16
#define CLASSIC_SCAN_DURATION 8
#define BLE_SCAN_DURATION 6
#define PAIR_TIMEOUT_MS 40000
#define FULL_REPORTS_RETRY_MS 3000
#define STEP_LIMIT 4
#define STEP_WAIT_MS 1000
#define STEP_TRIES 2
#define DEFAULT_REPORT_SECONDS 20
#define DEFAULT_COEXIST_SECONDS 60
#define DEFAULT_RECONNECT_SECONDS 60
#define LONGEST_SECONDS 300
#define SECOND_MS 1000
#define LOG_BYTES 24
#define HEADER_LOG_BYTES (BSA_BT_HDR_BYTES + BSA_HH_REPORT_DATA)
#define DROP_LOG_LIMIT 5
#define REPLY_LOG_LIMIT 20
#define LINE_BYTES 320
#define PIN_TEXT "0000"
#define SEARCH_MS 60000
#define MESSAGE_BYTES 256

enum scan_plan { SCAN_NONE, SCAN_CLASSIC_THEN_BLE, SCAN_CLASSIC, SCAN_BLE, SCAN_BOTH };
enum pair_phase { PAIR_IDLE, PAIR_OPENING, PAIR_READING };
enum send_path { SEND_DATA, SEND_SET_REPORT };
enum outcome { OUTCOME_NONE, OUTCOME_PAIRED, OUTCOME_FAILED, OUTCOME_NOT_FOUND, OUTCOME_REMOTE_BUSY };

struct seen {
  uint8_t address[BT_ADDRESS_BYTES];
  char name[BT_NAME_BYTES];
  uint8_t class_of_device[BT_CLASS_BYTES];
  int has_appearance;
  uint16_t appearance;
  uint8_t device_type;
  uint8_t address_type;
  int rssi;
  int controller;
  int remote;
};

struct pad_bond {
  uint32_t magic;
  uint32_t version;
  struct bt_bond device;
  uint8_t class_of_device[BT_CLASS_BYTES];
  uint8_t link_key_present;
  uint8_t link_key[LINK_KEY_BYTES];
  uint8_t key_type;
  struct bsa_hh_peerinfo peer;
};

struct step {
  uint8_t subcommand;
  uint8_t argument;
  uint8_t has_argument;
};

struct pad_state {
  pthread_mutex_t lock;
  char run_directory[PATH_BYTES];
  char data_directory[PATH_BYTES];
  bt_pad_address_test *is_remote;
  enum scan_plan plan;
  int scanning;
  int next_scan;
  int next_scan_classic;
  long long search_until;
  enum outcome outcome;
  struct seen seen[SEEN_LIMIT];
  int seen_count;
  int target_set;
  uint8_t target[BT_ADDRESS_BYTES];
  int cancelled_set;
  uint8_t cancelled[BT_ADDRESS_BYTES];
  enum pair_phase phase;
  long long pair_deadline;
  struct pad_bond pending;
  int bonded;
  struct pad_bond bond;
  int restore_security;
  int restore_hid;
  int open;
  uint8_t handle;
  int opens;
  long long opened_at;
  enum bt_pad_kind kind;
  struct bt_hid_layout layout;
  int have_last;
  struct bt_pad_state last;
  int first_report_pending;
  long long last_report_at;
  int second_reports;
  int second_gap;
  long long second_started;
  long long reports_until;
  long long coexist_until;
  long long reconnect_until;
  long long reconnect_started;
  int window_reports;
  int window_gap;
  int remote_keys;
  uint32_t keys_down;
  uint32_t buttons_held;
  uint32_t stick;
  int buttons_unsent;
  int drops;
  int replies_logged;
  struct step steps[STEP_LIMIT];
  int step_count;
  int step_index;
  int step_tries;
  long long step_sent_at;
  long long full_reports_asked_at;
  int step_acknowledged;
  int acks;
  enum send_path path;
  uint8_t counter;
  char result[RESULT_BYTES];
};

static struct pad_state pad = {
  .lock = PTHREAD_MUTEX_INITIALIZER, .result = "idle", .handle = 0xff,
};
static bt_pad_key_sink *key_sink;
static bt_pad_buttons_sink *buttons_sink;
static bt_pad_message_sink *message_sink;
static const char *const outcome_names[] = {"none", "paired", "failed", "not_found", "remote_busy"};

static int switch_on(void);
static void run_test_command(const char *command, const char *argument);
static void start_search(void);
static void cancel_search(void);
static void cancel_pairing(void);
static int close_cancelled_link(const struct bsa_hh_open_msg *open);
static int abort_scan(void);
static void forget_target(int pairing_failed);
static int controller_count(void);
static int listed(const struct seen *seen);
static void start_scan_plan(enum scan_plan plan);
static void start_scan_stage(int classic, int both);
static void pair(const char *argument);
static void start_window(const char *argument, int fallback, long long *until, const char *name);
static void start_reconnect_wait(const char *argument);
static void queue_init(const char *argument);
static void load_switch_init_steps(enum send_path path);
static void ask_for_full_reports(long long now);
static void queue_lights(const char *argument);
static void forget(const char *argument);
static void finish_pairing(const struct bsa_hh_dscpinfo_msg *info);
static void load_layout(const struct pad_bond *bond);
static void add_bond_to_stack(const struct pad_bond *bond, uint16_t *security, uint16_t *hid);
static void remove_from_stack(const uint8_t address[BT_ADDRESS_BYTES]);
static void discovery_event(int event, void *message);
static void keep_seen(const struct bsa_disc_new *found);
static void note_open(const struct bsa_hh_open_msg *open);
static void note_close(const struct bsa_hh_close_msg *close);
static void note_input(const uint8_t *report, uint16_t length, long long now);
static void note_reply(const uint8_t *report, uint16_t length);
static void send_key_changes(uint32_t before, uint32_t after);
static void send_held_buttons(uint32_t before, uint32_t after);
static void deliver_held_buttons(uint32_t buttons);
static void resend_held_buttons(void);
static void count_report(long long now);
static void run_second(long long now);
static void run_windows(long long now);
static void run_steps(long long now);
static void run_pair_timeout(long long now);
static void send_step(const struct step *step);
static void answer_pin(const struct bsa_sec_pin_req *request);
static void answer_authorize(const struct bsa_sec_authorize *request);
static int is_pad_address(const uint8_t address[BT_ADDRESS_BYTES]);
static int read_bond(struct pad_bond *bond);
static int write_bond(const struct pad_bond *bond);
static void write_raw(const uint8_t *report, uint16_t length, long long now);
static int read_seconds(const char *argument, const char *name, int fallback);
static int read_word(const char *argument, const char *name, char *out, size_t size);
static void set_result(const char *format, ...);
static void write_status(void);
static void hex(const uint8_t *bytes, size_t length, char *out, size_t size);
static void data_path(char *out, const char *name);
static void run_path(char *out, const char *name);
static void say(const char *format, ...);

void bt_pad_init(const char *run_directory, const char *data_directory,
  bt_pad_address_test *is_remote, const struct bt_pad_sinks *sinks) {
  key_sink = sinks->send_key;
  buttons_sink = sinks->send_buttons;
  message_sink = sinks->send_message;
  snprintf(pad.run_directory, sizeof pad.run_directory, "%s", run_directory);
  snprintf(pad.data_directory, sizeof pad.data_directory, "%s", data_directory);
  pad.is_remote = is_remote;
}

void bt_pad_restore(void) {
  static struct pad_bond bond;
  if (read_bond(&bond)) {
    say("PAD_BOND none");
    return;
  }
  uint16_t security = 0;
  uint16_t hid = 0;
  add_bond_to_stack(&bond, &security, &hid);
  pthread_mutex_lock(&pad.lock);
  pad.bond = bond;
  pad.bonded = 1;
  memcpy(pad.target, bond.device.address, BT_ADDRESS_BYTES);
  pad.target_set = 1;
  pad.restore_security = security;
  pad.restore_hid = hid;
  pthread_mutex_unlock(&pad.lock);
  load_layout(&bond);
  char address[18];
  bt_address_format(bond.device.address, address, sizeof address);
  say("PAD_BOND_RESTORED %s name=%s security=%u hid=%u link_key=%u key_type=%u", address,
    bond.device.name, security, hid, bond.link_key_present, bond.key_type);
  write_status();
}

int bt_pad_is_command(const char *command) {
  return !strncmp(command, "pad-", 4);
}

void bt_pad_command(const char *command, int bluetooth_available, int remote_pairing) {
  const char *argument = strchr(command, ' ');
  argument = argument ? argument + 1 : "";
  if (!bluetooth_available) {
    set_result("refused reason=bluetooth_unavailable");
  } else if (!strncmp(command, "pad-status", 10)) {
    write_status();
    return;
  } else if (!strncmp(command, "pad-cancel", 10)) {
    cancel_search();
  } else if (remote_pairing) {
    pthread_mutex_lock(&pad.lock);
    pad.outcome = OUTCOME_REMOTE_BUSY;
    pthread_mutex_unlock(&pad.lock);
    set_result("refused reason=remote_pairing");
  } else if (!strncmp(command, "pad-search", 10)) {
    start_search();
  } else if (!strncmp(command, "pad-pair", 8)) {
    pair(argument);
  } else if (!strncmp(command, "pad-forget", 10)) {
    forget(argument);
  } else if (!switch_on()) {
    set_result("switch_off: create %s/%s to allow controller tests", pad.data_directory,
      BT_PAD_FLAG_FILE);
  } else {
    run_test_command(command, argument);
  }
  write_status();
}

void bt_pad_publish(void) {
  if (!message_sink) return;
  static char messages[SEEN_LIMIT + 1][MESSAGE_BYTES];
  static pthread_mutex_t publishing = PTHREAD_MUTEX_INITIALIZER;
  pthread_mutex_lock(&publishing);
  int count = 1;
  pthread_mutex_lock(&pad.lock);
  for (int i = 0; i < pad.seen_count; i++) {
    const struct seen *seen = &pad.seen[i];
    if (!listed(seen)) continue;
    char address[18];
    bt_address_format(seen->address, address, sizeof address);
    snprintf(messages[count], MESSAGE_BYTES, "%s%d %s name=%s", BT_PAD_FOUND_MESSAGE, count - 1,
      address, seen->name);
    count++;
  }
  snprintf(messages[0], MESSAGE_BYTES,
    "%ssearching=%d pairing=%d saved=%d connected=%d result=%s found=%d name=%s",
    BT_PAD_STATE_MESSAGE, pad.scanning || pad.next_scan, pad.phase != PAIR_IDLE, pad.bonded,
    pad.open, outcome_names[pad.outcome], count - 1, pad.bonded ? pad.bond.device.name : "");
  pthread_mutex_unlock(&pad.lock);
  for (int i = 1; i < count; i++) message_sink(messages[i]);
  message_sink(messages[0]);
  pthread_mutex_unlock(&publishing);
}

static void run_test_command(const char *command, const char *argument) {
  if (!strncmp(command, "pad-scan", 8)) {
    const enum scan_plan plan = !strcmp(argument, "classic") ? SCAN_CLASSIC
      : !strcmp(argument, "ble") ? SCAN_BLE
      : !strcmp(argument, "both") ? SCAN_BOTH
      : SCAN_CLASSIC_THEN_BLE;
    pthread_mutex_lock(&pad.lock);
    pad.search_until = 0;
    pthread_mutex_unlock(&pad.lock);
    start_scan_plan(plan);
  } else if (!strncmp(command, "pad-reports", 11)) {
    start_window(argument, DEFAULT_REPORT_SECONDS, &pad.reports_until, "reports");
  } else if (!strncmp(command, "pad-coexist", 11)) {
    start_window(argument, DEFAULT_COEXIST_SECONDS, &pad.coexist_until, "coexist");
  } else if (!strncmp(command, "pad-reconnect", 13)) {
    start_reconnect_wait(argument);
  } else if (!strncmp(command, "pad-init", 8)) {
    queue_init(argument);
  } else if (!strncmp(command, "pad-lights", 10)) {
    queue_lights(argument);
  } else {
    set_result("unknown_command");
  }
}

void bt_pad_stop_scan(const char *reason) {
  if (!abort_scan()) return;
  pthread_mutex_lock(&pad.lock);
  if (!strcmp(reason, "remote_pairing")) pad.outcome = OUTCOME_REMOTE_BUSY;
  pthread_mutex_unlock(&pad.lock);
  say("PAD_SCAN_STOPPED reason=%s", reason);
  set_result("scan_stopped reason=%s", reason);
  write_status();
}

void bt_pad_security_event(int event, void *message) {
  union bsa_sec_msg *security = message;
  if (!is_pad_address(security->link.bd_addr)) return;
  char address[18];
  bt_address_format(security->link.bd_addr, address, sizeof address);
  if (event == BSA_SEC_PIN_REQ_EVT) {
    answer_pin(&security->pin_req);
    return;
  }
  if (event == BSA_SEC_AUTHORIZE_EVT) {
    answer_authorize(&security->authorize);
    return;
  }
  if (event == BSA_SEC_AUTH_CMPL_EVT) {
    const struct bsa_sec_auth_cmpl *done = &security->auth_cmpl;
    pthread_mutex_lock(&pad.lock);
    const int pairing = pad.phase != PAIR_IDLE;
    const int fresh_key = done->success && done->key_present;
    if (pairing && fresh_key) {
      memcpy(pad.pending.link_key, done->key, LINK_KEY_BYTES);
      pad.pending.link_key_present = 1;
      pad.pending.key_type = done->key_type;
    }
    const int update_saved = !pairing && fresh_key && pad.bonded &&
      !memcmp(done->bd_addr, pad.bond.device.address, BT_ADDRESS_BYTES);
    static struct pad_bond updated;
    if (update_saved) {
      memcpy(pad.bond.link_key, done->key, LINK_KEY_BYTES);
      pad.bond.link_key_present = 1;
      pad.bond.key_type = done->key_type;
      updated = pad.bond;
    }
    pthread_mutex_unlock(&pad.lock);
    if (update_saved) say("PAD_LINK_KEY_SAVED write=%d", write_bond(&updated));
    say("PAD_AUTH %s success=%u reason=%u link_key=%u key_type=%u pairing=%d", address,
      done->success, done->fail_reason, done->key_present, done->key_type, pairing);
    return;
  }
  if (event == BSA_SEC_BLE_KEY_EVT) {
    pthread_mutex_lock(&pad.lock);
    if (pad.phase != PAIR_IDLE) {
      bt_bond_add_key(&pad.pending.device, security->ble_key.key_type,
        security->ble_key.key_value);
    }
    pthread_mutex_unlock(&pad.lock);
    say("PAD_BLE_KEY %s type=%u", address, security->ble_key.key_type);
  }
}

int bt_pad_hid_event(int event, void *message) {
  union bsa_hh_msg *hid = message;
  if (event == BSA_HH_OPEN_EVT) {
    if (close_cancelled_link(&hid->open)) return 1;
    if (!is_pad_address(hid->open.bd_addr)) return 0;
    note_open(&hid->open);
    return 1;
  }
  pthread_mutex_lock(&pad.lock);
  const int ours = pad.handle != 0xff && hid->close.handle == pad.handle;
  const int reading = ours && pad.phase == PAIR_READING;
  pthread_mutex_unlock(&pad.lock);
  if (!ours) return 0;
  if (event == BSA_HH_GET_DSCPINFO_EVT) {
    say("PAD_DESCRIPTOR status=%u length=%u vendor=0x%04x product=0x%04x version=0x%04x",
      hid->dscpinfo.status, hid->dscpinfo.dscpdata.length, hid->dscpinfo.peerinfo.vendor_id,
      hid->dscpinfo.peerinfo.product_id, hid->dscpinfo.peerinfo.version);
    if (reading) finish_pairing(&hid->dscpinfo);
    return 1;
  }
  if (event == BSA_HH_CLOSE_EVT || event == BSA_HH_VC_UNPLUG_EVT) {
    note_close(&hid->close);
    return 1;
  }
  if (event == BSA_HH_SET_REPORT_EVT) {
    say("PAD_SET_REPORT_DONE status=%u", hid->set_report.status);
    return 1;
  }
  if (event == BSA_HH_GET_REPORT_EVT) {
    char bytes[2 * LOG_BYTES + 1];
    hex(hid->get_report.report.data, hid->get_report.report.length, bytes, sizeof bytes);
    say("PAD_GET_REPORT_DONE status=%u length=%u bytes=%s", hid->get_report.status,
      hid->get_report.report.length, bytes);
    return 1;
  }
  say("PAD_HID_EVENT id=%d", event);
  return 1;
}

int bt_pad_is_open(void) {
  pthread_mutex_lock(&pad.lock);
  const int open = pad.open;
  pthread_mutex_unlock(&pad.lock);
  return open;
}

int bt_pad_is_busy(void) {
  pthread_mutex_lock(&pad.lock);
  const int busy = pad.open || pad.scanning || pad.next_scan || pad.phase != PAIR_IDLE;
  pthread_mutex_unlock(&pad.lock);
  return busy;
}

int bt_pad_claims_report(uint8_t handle, const uint8_t address[BT_ADDRESS_BYTES]) {
  pthread_mutex_lock(&pad.lock);
  const int claimed = pad.open && (handle == pad.handle ||
    (pad.target_set && !memcmp(address, pad.target, BT_ADDRESS_BYTES)));
  pthread_mutex_unlock(&pad.lock);
  return claimed;
}

void bt_pad_report(const uint8_t *header, const uint8_t *report, uint16_t length) {
  const long long now = monotonic_ms();
  pthread_mutex_lock(&pad.lock);
  const int first = pad.first_report_pending;
  pad.first_report_pending = 0;
  const long long after_open = now - pad.opened_at;
  const int recording = now < pad.reports_until;
  pthread_mutex_unlock(&pad.lock);
  if (first) {
    char head[2 * HEADER_LOG_BYTES + 1];
    char bytes[2 * LOG_BYTES + 1];
    hex(header, HEADER_LOG_BYTES, head, sizeof head);
    hex(report, length, bytes, sizeof bytes);
    say("PAD_FIRST_REPORT after_open=%lldms header=%s length=%u bytes=%s", after_open, head,
      length, bytes);
  }
  count_report(now);
  if (recording) write_raw(report, length, now);
  note_reply(report, length);
  note_input(report, length, now);
}

void bt_pad_note_remote_key(const char *name) {
  const long long now = monotonic_ms();
  pthread_mutex_lock(&pad.lock);
  const int counting = now < pad.coexist_until;
  if (counting) pad.remote_keys++;
  pthread_mutex_unlock(&pad.lock);
  if (counting) say("COEXIST_REMOTE_KEY %s", name);
}

void bt_pad_tick(long long now) {
  pthread_mutex_lock(&pad.lock);
  const int next_scan = pad.next_scan && !pad.scanning;
  const int classic = pad.next_scan_classic;
  if (next_scan) pad.next_scan = 0;
  pthread_mutex_unlock(&pad.lock);
  if (next_scan) start_scan_stage(classic, 0);
  run_pair_timeout(now);
  run_steps(now);
  run_second(now);
  run_windows(now);
  resend_held_buttons();
}

static int switch_on(void) {
  char path[PATH_BYTES * 2];
  data_path(path, BT_PAD_FLAG_FILE);
  return access(path, F_OK) == 0;
}

static void start_search(void) {
  pthread_mutex_lock(&pad.lock);
  const int saved = pad.bonded;
  if (!saved) {
    pad.outcome = OUTCOME_NONE;
    pad.search_until = monotonic_ms() + SEARCH_MS;
  }
  pthread_mutex_unlock(&pad.lock);
  if (saved) {
    set_result("search_refused reason=pad_saved (forget the saved pad first)");
    return;
  }
  start_scan_plan(SCAN_CLASSIC_THEN_BLE);
}

static void cancel_search(void) {
  cancel_pairing();
  const int stopped = abort_scan();
  pthread_mutex_lock(&pad.lock);
  if (pad.outcome == OUTCOME_NOT_FOUND || pad.outcome == OUTCOME_REMOTE_BUSY) {
    pad.outcome = OUTCOME_NONE;
  }
  pthread_mutex_unlock(&pad.lock);
  say("PAD_SEARCH_CANCELLED stopped=%d", stopped);
  set_result("search_cancelled");
}

static void cancel_pairing(void) {
  pthread_mutex_lock(&pad.lock);
  const int pairing = pad.phase != PAIR_IDLE;
  const int open = pad.open;
  const uint8_t handle = pad.handle;
  uint8_t address[BT_ADDRESS_BYTES];
  memcpy(address, pad.target, BT_ADDRESS_BYTES);
  if (pairing) {
    pad.phase = PAIR_IDLE;
    pad.cancelled_set = !open;
    memcpy(pad.cancelled, address, BT_ADDRESS_BYTES);
    pad.open = 0;
    pad.handle = 0xff;
    pad.outcome = OUTCOME_NONE;
    forget_target(0);
  }
  pthread_mutex_unlock(&pad.lock);
  if (!pairing) return;
  if (open) {
    struct bsa_hh_handle close;
    BSA_HhCloseInit(&close);
    close.handle = handle;
    say("PAD_CLOSE status=%u", BSA_HhClose(&close));
  }
  remove_from_stack(address);
  char shown[18];
  bt_address_format(address, shown, sizeof shown);
  say("PAD_PAIR_CANCELLED %s open=%d", shown, open);
}

static int close_cancelled_link(const struct bsa_hh_open_msg *open) {
  pthread_mutex_lock(&pad.lock);
  const int cancelled = pad.cancelled_set &&
    !memcmp(open->bd_addr, pad.cancelled, BT_ADDRESS_BYTES);
  if (cancelled) pad.cancelled_set = 0;
  pthread_mutex_unlock(&pad.lock);
  if (!cancelled) return 0;
  if (open->status == BSA_OK) {
    bt_hid_add_address(open->bd_addr);
    struct bsa_hh_handle close;
    BSA_HhCloseInit(&close);
    close.handle = open->handle;
    say("PAD_CANCELLED_LINK_CLOSE status=%u", BSA_HhClose(&close));
  }
  remove_from_stack(open->bd_addr);
  return 1;
}

static int abort_scan(void) {
  pthread_mutex_lock(&pad.lock);
  const int scanning = pad.scanning;
  const int searching = scanning || pad.next_scan;
  pad.scanning = 0;
  pad.next_scan = 0;
  pad.plan = SCAN_NONE;
  pad.search_until = 0;
  pthread_mutex_unlock(&pad.lock);
  if (!scanning) return searching;
  struct bsa_dummy request;
  BSA_DiscAbortInit(&request);
  say("PAD_SCAN_ABORT status=%u", BSA_DiscAbort(&request));
  return searching;
}

static void forget_target(int pairing_failed) {
  if (pairing_failed) pad.outcome = OUTCOME_FAILED;
  if (pad.bonded) memcpy(pad.target, pad.bond.device.address, BT_ADDRESS_BYTES);
  else pad.target_set = 0;
}

static int controller_count(void) {
  int count = 0;
  for (int i = 0; i < pad.seen_count; i++) count += listed(&pad.seen[i]);
  return count;
}

static int listed(const struct seen *seen) {
  return seen->controller && !seen->remote;
}

static void start_scan_plan(enum scan_plan plan) {
  pthread_mutex_lock(&pad.lock);
  const int busy = pad.scanning || pad.phase != PAIR_IDLE;
  if (!busy) {
    pad.plan = plan;
    pad.seen_count = 0;
    pad.next_scan = 0;
  }
  pthread_mutex_unlock(&pad.lock);
  if (busy) {
    set_result("scan_refused reason=busy");
    return;
  }
  if (plan == SCAN_BLE) start_scan_stage(0, 0);
  else start_scan_stage(1, plan == SCAN_BOTH);
}

static void start_scan_stage(int classic, int both) {
  struct bsa_disc_start request;
  BSA_DiscStartInit(&request);
  request.callback = discovery_event;
  request.nb_devices = 0;
  request.duration = classic ? CLASSIC_SCAN_DURATION : BLE_SCAN_DURATION;
  request.mode = both ? BSA_BR_EDR_GENERAL_INQUIRY | BSA_BLE_GENERAL_INQUIRY
    : classic ? BSA_BR_EDR_GENERAL_INQUIRY
    : BSA_BLE_GENERAL_INQUIRY;
  request.skip_name_request = classic ? 0 : 1;
  pthread_mutex_lock(&pad.lock);
  pad.scanning = 1;
  pthread_mutex_unlock(&pad.lock);
  const uint16_t status = BSA_DiscStart(&request);
  const char *stage = both ? "both" : classic ? "classic" : "ble";
  say("PAD_SCAN_START stage=%s mode=0x%02x status=%u", stage, request.mode, status);
  if (status == BSA_OK) {
    set_result("scanning stage=%s", stage);
    return;
  }
  pthread_mutex_lock(&pad.lock);
  pad.scanning = 0;
  pad.plan = SCAN_NONE;
  pthread_mutex_unlock(&pad.lock);
  set_result("scan_failed stage=%s status=%u", stage, status);
}

static void pair(const char *argument) {
  uint8_t address[BT_ADDRESS_BYTES];
  char text[24] = "";
  read_word(argument, "", text, sizeof text);
  if (bt_address_parse(text, address)) {
    set_result("pair_refused reason=bad_address (give AA:BB:CC:DD:EE:FF from the scan)");
    return;
  }
  if ((pad.is_remote && pad.is_remote(address)) || bt_audio_owns_address(address)) {
    set_result("pair_refused reason=address_belongs_to_remote_or_headphones");
    return;
  }
  abort_scan();
  pthread_mutex_lock(&pad.lock);
  const int saved = pad.bonded;
  const int busy = saved || pad.phase != PAIR_IDLE;
  if (saved) pad.outcome = OUTCOME_FAILED;
  if (!busy) {
    pad.outcome = OUTCOME_NONE;
    pad.cancelled_set = 0;
    memset(&pad.pending, 0, sizeof pad.pending);
    memcpy(pad.pending.device.address, address, BT_ADDRESS_BYTES);
    pad.pending.device.device_type = BSA_DEVICE_TYPE_BREDR;
    for (int i = 0; i < pad.seen_count; i++) {
      const struct seen *seen = &pad.seen[i];
      if (memcmp(seen->address, address, BT_ADDRESS_BYTES)) continue;
      pad.pending.device.device_type = seen->device_type ? seen->device_type
        : BSA_DEVICE_TYPE_BREDR;
      pad.pending.device.address_type = seen->address_type;
      snprintf(pad.pending.device.name, sizeof pad.pending.device.name, "%s", seen->name);
      memcpy(pad.pending.class_of_device, seen->class_of_device, BT_CLASS_BYTES);
    }
    memcpy(pad.target, address, BT_ADDRESS_BYTES);
    pad.target_set = 1;
    pad.phase = PAIR_OPENING;
    pad.pair_deadline = monotonic_ms() + PAIR_TIMEOUT_MS;
  }
  const uint8_t device_type = pad.pending.device.device_type;
  pthread_mutex_unlock(&pad.lock);
  if (saved) {
    set_result("pair_refused reason=pad_saved (forget the saved pad first)");
    return;
  }
  if (busy) {
    set_result("pair_refused reason=busy (pairing running)");
    return;
  }
  if (device_type == BT_DEVICE_TYPE_BLE) {
    say("PAD_OLD_KEY_REMOVED status=%u", bt_hid_remove_key(address));
  }
  const struct bt_hid_open_status opening = bt_hid_open(address);
  const uint16_t status = opening.last;
  say("PAD_PAIR_START %s device_type=%u status=%u first=%u", text, device_type, status,
    opening.first);
  if (status == BSA_OK) {
    set_result("pairing %s", text);
    return;
  }
  pthread_mutex_lock(&pad.lock);
  pad.phase = PAIR_IDLE;
  forget_target(1);
  pthread_mutex_unlock(&pad.lock);
  set_result("pair_failed status=%u", status);
}

static void start_window(const char *argument, int fallback, long long *until, const char *name) {
  const int seconds = read_seconds(argument, "", fallback);
  pthread_mutex_lock(&pad.lock);
  const int open = pad.open;
  if (open) {
    *until = monotonic_ms() + (long long)seconds * SECOND_MS;
    pad.window_reports = 0;
    pad.window_gap = 0;
    pad.remote_keys = 0;
    pad.have_last = 0;
  }
  pthread_mutex_unlock(&pad.lock);
  if (!open) {
    set_result("%s_refused reason=no_pad_connected", name);
    return;
  }
  if (until == &pad.reports_until) {
    char path[PATH_BYTES * 2];
    run_path(path, BT_PAD_RAW_FILE);
    unlink(path);
  }
  say("PAD_%s_START seconds=%d", !strcmp(name, "reports") ? "REPORTS" : "COEXIST", seconds);
  set_result("%s_running seconds=%d", name, seconds);
}

static void start_reconnect_wait(const char *argument) {
  const int seconds = read_seconds(argument, "", DEFAULT_RECONNECT_SECONDS);
  const long long now = monotonic_ms();
  pthread_mutex_lock(&pad.lock);
  const int bonded = pad.bonded;
  const int open = pad.open;
  if (bonded && !open) {
    pad.reconnect_until = now + (long long)seconds * SECOND_MS;
    pad.reconnect_started = now;
  }
  pthread_mutex_unlock(&pad.lock);
  if (!bonded) set_result("reconnect_refused reason=no_saved_pad (pair first)");
  else if (open) set_result("reconnected already_open=1");
  else {
    say("PAD_RECONNECT_WAIT seconds=%d", seconds);
    set_result("waiting_for_pad seconds=%d (press Home on the pad)", seconds);
  }
}

static void queue_init(const char *argument) {
  char via[8] = "";
  char kind_text[8] = "";
  read_word(argument, "via=", via, sizeof via);
  read_word(argument, "kind=", kind_text, sizeof kind_text);
  pthread_mutex_lock(&pad.lock);
  if (!strcmp(kind_text, "switch")) pad.kind = BT_PAD_SWITCH;
  const int open = pad.open;
  const enum bt_pad_kind kind = pad.kind;
  const int busy = pad.step_index < pad.step_count;
  if (open && kind == BT_PAD_SWITCH && !busy)
    load_switch_init_steps(!strcmp(via, "set") ? SEND_SET_REPORT : SEND_DATA);
  pthread_mutex_unlock(&pad.lock);
  if (!open) set_result("init_refused reason=no_pad_connected");
  else if (kind != BT_PAD_SWITCH) set_result("init_not_needed kind=hid (plain HID sends reports)");
  else if (busy) set_result("init_refused reason=busy");
  else set_result("init_running via=%s", !strcmp(via, "set") ? "set" : "data");
}

static void load_switch_init_steps(enum send_path path) {
  pad.steps[0] = (struct step){BT_SWITCH_SUBCOMMAND_DEVICE_INFO, 0, 0};
  pad.steps[1] = (struct step){BT_SWITCH_SUBCOMMAND_REPORT_MODE, BT_SWITCH_REPORT_FULL, 1};
  pad.steps[2] = (struct step){BT_SWITCH_SUBCOMMAND_PLAYER_LIGHTS,
    bt_switch_player_lights(BT_PAD_PLAYER), 1};
  pad.step_count = 3;
  pad.step_index = 0;
  pad.step_tries = 0;
  pad.step_sent_at = 0;
  pad.acks = 0;
  pad.replies_logged = 0;
  pad.path = path;
}

static void ask_for_full_reports(long long now) {
  pthread_mutex_lock(&pad.lock);
  const int busy = pad.step_index < pad.step_count;
  const int asked_lately = now - pad.full_reports_asked_at < FULL_REPORTS_RETRY_MS;
  const int asking = pad.open && pad.kind == BT_PAD_SWITCH && !busy && !asked_lately;
  if (asking) {
    pad.full_reports_asked_at = now;
    load_switch_init_steps(SEND_DATA);
  }
  pthread_mutex_unlock(&pad.lock);
  if (asking) say("PAD_FULL_REPORTS_ASKED");
}

static void queue_lights(const char *argument) {
  char via[8] = "";
  char kind_text[8] = "";
  read_word(argument, "via=", via, sizeof via);
  read_word(argument, "kind=", kind_text, sizeof kind_text);
  const int player = read_seconds(argument, "player=", BT_PAD_PLAYER);
  pthread_mutex_lock(&pad.lock);
  if (!strcmp(kind_text, "switch")) pad.kind = BT_PAD_SWITCH;
  const int open = pad.open;
  const enum bt_pad_kind kind = pad.kind;
  const int busy = pad.step_index < pad.step_count;
  if (open && kind == BT_PAD_SWITCH && !busy) {
    pad.steps[0] = (struct step){BT_SWITCH_SUBCOMMAND_PLAYER_LIGHTS,
      bt_switch_player_lights(player), 1};
    pad.step_count = 1;
    pad.step_index = 0;
    pad.step_tries = 0;
    pad.step_sent_at = 0;
    pad.acks = 0;
    pad.replies_logged = 0;
    pad.path = !strcmp(via, "set") ? SEND_SET_REPORT : SEND_DATA;
  }
  pthread_mutex_unlock(&pad.lock);
  if (!open) set_result("lights_refused reason=no_pad_connected");
  else if (kind != BT_PAD_SWITCH) set_result("lights_unsupported kind=hid");
  else if (busy) set_result("lights_refused reason=busy");
  else set_result("lights_running player=%d", player);
}

static void forget(const char *argument) {
  uint8_t address[BT_ADDRESS_BYTES];
  char text[24] = "";
  read_word(argument, "", text, sizeof text);
  pthread_mutex_lock(&pad.lock);
  const int given = text[0] && !bt_address_parse(text, address);
  if (!given && pad.bonded) memcpy(address, pad.bond.device.address, BT_ADDRESS_BYTES);
  else if (!given && pad.target_set) memcpy(address, pad.target, BT_ADDRESS_BYTES);
  const int known = given || pad.bonded || pad.target_set;
  const int open = pad.open;
  const uint8_t handle = pad.handle;
  pthread_mutex_unlock(&pad.lock);
  if (!known) {
    set_result("forget_refused reason=no_pad (give an address)");
    return;
  }
  if ((pad.is_remote && pad.is_remote(address)) || bt_audio_owns_address(address)) {
    set_result("forget_refused reason=address_belongs_to_remote_or_headphones");
    return;
  }
  if (open) {
    struct bsa_hh_handle close;
    BSA_HhCloseInit(&close);
    close.handle = handle;
    say("PAD_CLOSE status=%u", BSA_HhClose(&close));
  }
  remove_from_stack(address);
  char path[PATH_BYTES * 2];
  data_path(path, BT_PAD_BOND_FILE);
  const int removed = unlink(path) == 0;
  disk_flush(path);
  pthread_mutex_lock(&pad.lock);
  pad.bonded = 0;
  pad.target_set = 0;
  pad.outcome = OUTCOME_NONE;
  pad.open = 0;
  pad.handle = 0xff;
  pad.phase = PAIR_IDLE;
  pad.step_count = 0;
  pad.step_index = 0;
  pthread_mutex_unlock(&pad.lock);
  char shown[18];
  bt_address_format(address, shown, sizeof shown);
  say("PAD_FORGOTTEN %s bond_file_removed=%d", shown, removed);
  set_result("forgotten %s", shown);
}

static void finish_pairing(const struct bsa_hh_dscpinfo_msg *info) {
  static struct pad_bond fresh;
  pthread_mutex_lock(&pad.lock);
  const uint16_t length = info->dscpdata.length <= BT_DESCRIPTOR_BYTES
    ? info->dscpdata.length
    : 0;
  memcpy(pad.pending.device.descriptor, info->dscpdata.data, length);
  pad.pending.device.descriptor_length = length;
  pad.pending.peer = info->peerinfo;
  pad.pending.magic = BOND_MAGIC;
  pad.pending.version = BOND_VERSION;
  fresh = pad.pending;
  pad.bond = fresh;
  pad.bonded = 1;
  pad.phase = PAIR_IDLE;
  pad.outcome = OUTCOME_PAIRED;
  pthread_mutex_unlock(&pad.lock);
  const int saved = write_bond(&fresh) == 0;
  load_layout(&fresh);
  say("PAD_PAIRED name=%s descriptor=%u link_key=%u key_type=%u saved=%d kind=%s", fresh.device.name,
    length, fresh.link_key_present, fresh.key_type, saved,
    pad.kind == BT_PAD_SWITCH ? "switch" : "hid");
  set_result("paired kind=%s link_key=%u saved=%d", pad.kind == BT_PAD_SWITCH ? "switch" : "hid",
    fresh.link_key_present, saved);
  write_status();
}

static void load_layout(const struct pad_bond *bond) {
  const int nintendo = bond->peer.vendor_id == BT_SWITCH_VENDOR;
  static struct bt_hid_layout layout;
  const int parsed = bt_hid_layout_parse(bond->device.descriptor,
    bond->device.descriptor_length, &layout) == 0;
  pthread_mutex_lock(&pad.lock);
  pad.kind = nintendo ? BT_PAD_SWITCH : parsed ? BT_PAD_HID : BT_PAD_UNKNOWN;
  if (parsed) pad.layout = layout;
  pthread_mutex_unlock(&pad.lock);
  say("PAD_LAYOUT vendor=0x%04x product=0x%04x fields=%d report_ids=%d kind=%s family=%s",
    bond->peer.vendor_id, bond->peer.product_id, parsed ? layout.field_count : 0,
    parsed ? layout.uses_report_ids : 0,
    nintendo ? "switch" : parsed ? "hid" : "unknown",
    parsed && !nintendo ? bt_hid_family_name(layout.family) : "none");
}

static void add_bond_to_stack(const struct pad_bond *bond, uint16_t *security, uint16_t *hid) {
  static struct bsa_sec_add_dev add;
  BSA_SecAddDeviceInit(&add);
  memcpy(add.bd_addr, bond->device.address, BT_ADDRESS_BYTES);
  memcpy(add.class_of_device, bond->class_of_device, BT_CLASS_BYTES);
  snprintf(add.bd_name, sizeof add.bd_name, "%s", bond->device.name);
  add.is_trusted = 1;
  add.io_cap = BSA_IO_CAP_NONE;
  add.device_type = bond->device.device_type;
  add.ble_addr_type = bond->device.address_type;
  if (bond->link_key_present) {
    memcpy(add.link_key, bond->link_key, LINK_KEY_BYTES);
    add.link_key_present = 1;
    add.key_type = bond->key_type;
  }
  if (bond->device.key_mask) {
    add.ble_link_key_present = 1;
    memcpy(add.le_penc_key, bond->device.penc, sizeof bond->device.penc);
    memcpy(add.le_pcsrk_key, bond->device.pcsrk, sizeof bond->device.pcsrk);
    memcpy(add.le_lcsrk_key, bond->device.lcsrk, sizeof bond->device.lcsrk);
    memcpy(add.le_pid_key, bond->device.pid, sizeof bond->device.pid);
    memcpy(add.le_lenc_key, bond->device.lenc, sizeof bond->device.lenc);
  }
  *security = BSA_SecAddDevice(&add);
  *hid = bt_hid_add(&bond->device, &bond->peer, NULL);
}

static void remove_from_stack(const uint8_t address[BT_ADDRESS_BYTES]) {
  const uint16_t hid_status = bt_hid_remove(address);
  struct bsa_sec_remove_dev security;
  BSA_SecRemoveDeviceInit(&security);
  memcpy(security.bd_addr, address, BT_ADDRESS_BYTES);
  say("PAD_REMOVED hid=%u security=%u", hid_status, BSA_SecRemoveDevice(&security));
}

static void discovery_event(int event, void *message) {
  if (event == BSA_DISC_NEW_EVT) {
    keep_seen(message);
    return;
  }
  if (event != BSA_DISC_CMPL_EVT) return;
  pthread_mutex_lock(&pad.lock);
  if (!pad.scanning) {
    pthread_mutex_unlock(&pad.lock);
    return;
  }
  const int had_classic = pad.plan == SCAN_CLASSIC_THEN_BLE;
  const int controllers = controller_count();
  const int searching = pad.search_until != 0;
  const int another_round = !had_classic && searching && !controllers &&
    monotonic_ms() < pad.search_until;
  const int finished = !had_classic && !another_round;
  pad.scanning = 0;
  pad.next_scan = had_classic || another_round;
  pad.next_scan_classic = another_round;
  pad.plan = had_classic ? SCAN_BLE : another_round ? SCAN_CLASSIC_THEN_BLE : SCAN_NONE;
  if (finished && searching) {
    pad.search_until = 0;
    if (!controllers) pad.outcome = OUTCOME_NOT_FOUND;
  }
  const int count = pad.seen_count;
  pthread_mutex_unlock(&pad.lock);
  const char *next = had_classic ? "ble" : another_round ? "classic" : "none";
  say("PAD_SCAN_DONE found=%d controllers=%d next=%s", count, controllers, next);
  if (finished) set_result("scan_done found=%d controllers=%d", count, controllers);
  write_status();
}

static void keep_seen(const struct bsa_disc_new *found) {
  struct bt_eir_info eir;
  bt_eir_read(found->eir_data, EIR_BYTES, &eir);
  struct seen fresh = {0};
  memcpy(fresh.address, found->bd_addr, BT_ADDRESS_BYTES);
  snprintf(fresh.name, sizeof fresh.name, "%s", found->name[0] ? found->name : eir.name);
  memcpy(fresh.class_of_device, found->class_of_device, BT_CLASS_BYTES);
  fresh.has_appearance = eir.has_appearance;
  fresh.appearance = eir.appearance;
  fresh.device_type = found->device_type;
  fresh.address_type = found->ble_addr_type;
  fresh.rssi = found->rssi;
  fresh.controller = bt_class_is_game_controller(found->class_of_device) ||
    (eir.has_appearance && bt_appearance_is_game_controller(eir.appearance));
  fresh.remote = pad.is_remote && pad.is_remote(fresh.address);
  pthread_mutex_lock(&pad.lock);
  int slot = 0;
  while (slot < pad.seen_count && memcmp(pad.seen[slot].address, fresh.address, BT_ADDRESS_BYTES)) {
    slot++;
  }
  const int known = slot < pad.seen_count;
  const int renamed = known && fresh.name[0] && strcmp(pad.seen[slot].name, fresh.name);
  if (known && !fresh.name[0]) snprintf(fresh.name, sizeof fresh.name, "%s", pad.seen[slot].name);
  if (slot < SEEN_LIMIT) {
    pad.seen[slot] = fresh;
    if (!known) pad.seen_count++;
  }
  pthread_mutex_unlock(&pad.lock);
  if (known && !renamed) return;
  if (listed(&fresh)) bt_pad_publish();
  const int remote = fresh.remote;
  char address[18];
  bt_address_format(fresh.address, address, sizeof address);
  say("PAD_SEEN %s class=%02x%02x%02x appearance=0x%04x type=%u rssi=%d controller=%d remote=%d "
    "name=%s", address, fresh.class_of_device[0], fresh.class_of_device[1],
    fresh.class_of_device[2], fresh.appearance, fresh.device_type, fresh.rssi, fresh.controller,
    remote, fresh.name);
}

static void note_open(const struct bsa_hh_open_msg *open) {
  char address[18];
  bt_address_format(open->bd_addr, address, sizeof address);
  const int opened = open->status == BSA_OK;
  const long long now = monotonic_ms();
  pthread_mutex_lock(&pad.lock);
  const int pairing = pad.phase == PAIR_OPENING;
  const int waiting = pad.reconnect_until != 0;
  const long long waited = now - pad.reconnect_started;
  if (opened) {
    pad.open = 1;
    pad.handle = open->handle;
    pad.opens++;
    pad.opened_at = now;
    pad.first_report_pending = 1;
    pad.have_last = 0;
    pad.last_report_at = 0;
    pad.reconnect_until = 0;
    if (pairing) {
      pad.phase = PAIR_READING;
      pad.pending.device.sub_class = open->sub_class;
      pad.pending.device.attr_mask = open->attr_mask;
    }
  } else if (pairing) {
    pad.phase = PAIR_IDLE;
    forget_target(1);
  }
  pthread_mutex_unlock(&pad.lock);
  say("PAD_HID_OPEN %s status=%u handle=%u le=%u sub_class=0x%02x attr=0x%04x pairing=%d",
    address, open->status, open->handle, open->le_hid, open->sub_class, open->attr_mask, pairing);
  if (!opened) {
    if (pairing) set_result("pair_failed open_status=%u", open->status);
    write_status();
    return;
  }
  if (pairing) {
    say("PAD_HID_KEPT status=%u", bt_hid_add_address(open->bd_addr));
    struct bsa_hh_handle request;
    BSA_HhGetDscpInfoInit(&request);
    request.handle = open->handle;
    say("PAD_DESCRIPTOR_REQUEST status=%u", BSA_HhGetDscpInfo(&request));
    return;
  }
  say("PAD_RECONNECTED %s handle=%u", address, open->handle);
  if (waiting) set_result("reconnected after=%lldms", waited);
  else set_result("connected (pad opened the link)");
  write_status();
}

static void note_close(const struct bsa_hh_close_msg *close) {
  pthread_mutex_lock(&pad.lock);
  const long long open_for = pad.open ? monotonic_ms() - pad.opened_at : 0;
  pad.open = 0;
  pad.handle = 0xff;
  pad.step_count = 0;
  pad.step_index = 0;
  if (pad.phase != PAIR_IDLE) {
    pad.phase = PAIR_IDLE;
    forget_target(1);
  }
  const uint32_t keys_down = pad.keys_down;
  const uint32_t buttons_held = pad.buttons_held;
  pad.keys_down = 0;
  pad.buttons_held = 0;
  pad.stick = 0;
  pthread_mutex_unlock(&pad.lock);
  send_key_changes(keys_down, 0);
  send_held_buttons(buttons_held, 0);
  say("PAD_HID_CLOSE status=%u handle=%u open_for=%lldms", close->status, close->handle, open_for);
  set_result("disconnected");
  write_status();
}

static void note_input(const uint8_t *report, uint16_t length, long long now) {
  static struct bt_pad_state state;
  pthread_mutex_lock(&pad.lock);
  const int switch_report = length && (report[0] == BT_SWITCH_REPORT_SIMPLE ||
    report[0] == BT_SWITCH_REPORT_FULL || report[0] == BT_SWITCH_REPORT_REPLY);
  const int guess_switch = pad.kind != BT_PAD_SWITCH && switch_report &&
    pad.bond.peer.vendor_id == 0 && pad.pending.peer.vendor_id == 0;
  if (guess_switch) pad.kind = BT_PAD_SWITCH;
  const enum bt_pad_kind kind = pad.kind;
  const int decoded = kind == BT_PAD_SWITCH
    ? bt_pad_decode_switch(report, length, &state) == 0
    : kind == BT_PAD_HID && bt_pad_decode_hid(&pad.layout, report, length, &state) == 0;
  const int watching = now < pad.reports_until || now < pad.coexist_until;
  const int changed = decoded && (!pad.have_last || bt_pad_changed(&pad.last, &state));
  const int raw_change = !decoded && (!pad.have_last || pad.last.report_id != report[0]);
  if (decoded && changed) pad.last = state;
  const uint32_t keys_before = pad.keys_down;
  const uint32_t buttons_before = pad.buttons_held;
  if (decoded) state.stick_before = pad.stick;
  if (decoded) pad.stick = bt_pad_stick(&state);
  if (decoded) pad.keys_down = bt_pad_keys(&state);
  if (decoded) {
    pad.buttons_held = bt_pad_held(&state);
    if (BT_PAD_PLAYER == 1 && kind == BT_PAD_HID)
      pad.buttons_held = xbox_shortcuts(pad.bond.peer.vendor_id, pad.bond.peer.product_id,
        pad.buttons_held);
  }
  const uint32_t keys_after = pad.keys_down;
  const uint32_t buttons_after = pad.buttons_held;
  if (raw_change) pad.last.report_id = length ? report[0] : 0;
  if (changed || raw_change) pad.have_last = 1;
  const long long after_open = now - pad.opened_at;
  pthread_mutex_unlock(&pad.lock);
  send_key_changes(keys_before, keys_after);
  send_held_buttons(buttons_before, buttons_after);
  if (guess_switch) say("PAD_KIND switch (vendor_id missing; report id 0x%02x)", report[0]);
  if (kind == BT_PAD_SWITCH && report[0] == BT_SWITCH_REPORT_SIMPLE) ask_for_full_reports(now);
  if (!watching || !(changed || raw_change)) return;
  char bytes[2 * LOG_BYTES + 1];
  hex(report, length, bytes, sizeof bytes);
  if (!decoded) {
    say("PAD_RAW +%lldms id=0x%02x length=%u bytes=%s", after_open, length ? report[0] : 0,
      length, bytes);
    return;
  }
  char text[LINE_BYTES];
  bt_pad_describe(&state, text, sizeof text);
  say("PAD_INPUT +%lldms %s bytes=%s", after_open, text, bytes);
}

static void send_key_changes(uint32_t before, uint32_t after) {
  if (!key_sink || before == after) return;
  for (int key = 0; key < BT_PAD_KEY_COUNT; key++) {
    const uint32_t bit = 1u << key;
    if ((before ^ after) & bit) key_sink(bt_pad_key_name((enum bt_pad_key)key), (after & bit) != 0);
  }
}

static void send_held_buttons(uint32_t before, uint32_t after) {
  if (before != after) deliver_held_buttons(after);
}

static void deliver_held_buttons(uint32_t buttons) {
  if (!buttons_sink) return;
  const int sent = buttons_sink(buttons);
  pthread_mutex_lock(&pad.lock);
  pad.buttons_unsent = !sent;
  pthread_mutex_unlock(&pad.lock);
}

static void resend_held_buttons(void) {
  pthread_mutex_lock(&pad.lock);
  const int unsent = pad.buttons_unsent;
  const uint32_t buttons = pad.buttons_held;
  pthread_mutex_unlock(&pad.lock);
  if (unsent) deliver_held_buttons(buttons);
}

static void note_reply(const uint8_t *report, uint16_t length) {
  int acknowledged = 0;
  uint8_t subcommand = 0;
  if (bt_switch_reply(report, length, &acknowledged, &subcommand)) return;
  pthread_mutex_lock(&pad.lock);
  const int waiting = pad.step_index < pad.step_count && pad.step_sent_at &&
    pad.steps[pad.step_index].subcommand == subcommand;
  if (waiting) {
    pad.step_acknowledged = 1;
    pad.acks += acknowledged;
  }
  const int shown = waiting || pad.replies_logged < REPLY_LOG_LIMIT;
  if (shown) pad.replies_logged++;
  pthread_mutex_unlock(&pad.lock);
  if (!shown) return;
  char bytes[2 * LOG_BYTES + 1];
  hex(report + 13, length - 13, bytes, sizeof bytes);
  say("PAD_REPLY subcommand=0x%02x ack=%d expected=%d data=%s", subcommand, acknowledged, waiting,
    bytes);
}

static void count_report(long long now) {
  pthread_mutex_lock(&pad.lock);
  const int gap = pad.last_report_at ? (int)(now - pad.last_report_at) : 0;
  pad.last_report_at = now;
  pad.second_reports++;
  if (gap > pad.second_gap) pad.second_gap = gap;
  if (now < pad.reports_until || now < pad.coexist_until) {
    pad.window_reports++;
    if (gap > pad.window_gap) pad.window_gap = gap;
  }
  pthread_mutex_unlock(&pad.lock);
}

static void run_second(long long now) {
  pthread_mutex_lock(&pad.lock);
  const int due = now - pad.second_started >= SECOND_MS;
  const int reports = pad.second_reports;
  const int gap = pad.second_gap;
  const int watching = now < pad.reports_until || now < pad.coexist_until;
  if (due) {
    pad.second_started = now;
    pad.second_reports = 0;
    pad.second_gap = 0;
  }
  pthread_mutex_unlock(&pad.lock);
  if (due && watching) say("PAD_RATE reports=%d max_gap=%dms", reports, gap);
}

static void run_windows(long long now) {
  pthread_mutex_lock(&pad.lock);
  const int reports_done = pad.reports_until && now >= pad.reports_until;
  const int coexist_done = pad.coexist_until && now >= pad.coexist_until;
  const int reconnect_missed = pad.reconnect_until && now >= pad.reconnect_until;
  if (reports_done) pad.reports_until = 0;
  if (coexist_done) pad.coexist_until = 0;
  if (reconnect_missed) pad.reconnect_until = 0;
  const int count = pad.window_reports;
  const int gap = pad.window_gap;
  const int keys = pad.remote_keys;
  pthread_mutex_unlock(&pad.lock);
  if (reports_done) {
    say("PAD_REPORTS_DONE reports=%d max_gap=%dms", count, gap);
    set_result("reports_done reports=%d max_gap=%dms", count, gap);
  }
  if (coexist_done) {
    say("PAD_COEXIST_DONE pad_reports=%d max_gap=%dms remote_keys=%d", count, gap, keys);
    set_result("coexist_done pad_reports=%d max_gap=%dms remote_keys=%d", count, gap, keys);
  }
  if (reconnect_missed) {
    say("PAD_RECONNECT_TIMEOUT");
    set_result("reconnect_timeout (no link from the pad)");
  }
  if (reports_done || coexist_done || reconnect_missed) write_status();
}

static void run_steps(long long now) {
  pthread_mutex_lock(&pad.lock);
  const int active = pad.step_index < pad.step_count;
  struct step step = active ? pad.steps[pad.step_index] : (struct step){0, 0, 0};
  int send = 0;
  int finished = 0;
  if (active && pad.step_sent_at && pad.step_acknowledged) {
    pad.step_index++;
    pad.step_sent_at = 0;
    pad.step_tries = 0;
  } else if (active && pad.step_sent_at && now - pad.step_sent_at >= STEP_WAIT_MS) {
    pad.step_sent_at = 0;
    if (pad.step_tries >= STEP_TRIES) {
      pad.step_index++;
      pad.step_tries = 0;
    }
  }
  if (pad.step_index < pad.step_count && !pad.step_sent_at) {
    step = pad.steps[pad.step_index];
    pad.step_sent_at = now;
    pad.step_acknowledged = 0;
    pad.step_tries++;
    send = 1;
  }
  if (active && pad.step_index >= pad.step_count) {
    finished = 1;
    pad.step_count = 0;
    pad.step_index = 0;
  }
  const int acks = pad.acks;
  pthread_mutex_unlock(&pad.lock);
  if (send) send_step(&step);
  if (!finished) return;
  say("PAD_STEPS_DONE acks=%d", acks);
  set_result("steps_done acks=%d", acks);
  write_status();
}

static void run_pair_timeout(long long now) {
  pthread_mutex_lock(&pad.lock);
  const int timed_out = pad.phase != PAIR_IDLE && now >= pad.pair_deadline;
  if (timed_out) {
    pad.phase = PAIR_IDLE;
    forget_target(1);
  }
  pthread_mutex_unlock(&pad.lock);
  if (!timed_out) return;
  say("PAD_PAIR_TIMEOUT");
  set_result("pair_failed reason=timeout (put the pad in pairing mode, then pair again)");
  write_status();
}

static void send_step(const struct step *step) {
  pthread_mutex_lock(&pad.lock);
  const uint8_t handle = pad.handle;
  const uint8_t counter = pad.counter++;
  const enum send_path path = pad.path;
  pthread_mutex_unlock(&pad.lock);
  uint8_t output[BT_SWITCH_OUTPUT_BYTES];
  const size_t length = bt_switch_subcommand(counter, step->subcommand, &step->argument,
    step->has_argument ? 1 : 0, output, sizeof output);
  uint16_t status;
  if (path == SEND_SET_REPORT) {
    static struct bsa_hh_set_report request;
    BSA_HhSetReportInit(&request);
    request.handle = handle;
    request.report_type = BSA_HH_RPTT_OUTPUT;
    request.report.length = (uint16_t)length;
    memcpy(request.report.data, output, length);
    status = BSA_HhSetReport(&request);
  } else {
    static struct bsa_hh_send_data request;
    BSA_HhSendDataInit(&request);
    request.handle = handle;
    request.report_type = BSA_HH_RPTT_OUTPUT;
    request.data.length = (uint16_t)length;
    memcpy(request.data.data, output, length);
    status = BSA_HhSendData(&request);
  }
  say("PAD_SEND subcommand=0x%02x argument=0x%02x via=%s status=%u", step->subcommand,
    step->argument, path == SEND_SET_REPORT ? "set" : "data", status);
}

static void answer_pin(const struct bsa_sec_pin_req *request) {
  struct bsa_sec_pin_code_reply reply;
  BSA_SecPinCodeReplyInit(&reply);
  memcpy(reply.bd_addr, request->bd_addr, BT_ADDRESS_BYTES);
  memcpy(reply.pin_code, PIN_TEXT, sizeof PIN_TEXT - 1);
  reply.pin_len = sizeof PIN_TEXT - 1;
  say("PAD_PIN_REPLY pin=%s status=%u", PIN_TEXT, BSA_SecPinCodeReply(&reply));
}

static void answer_authorize(const struct bsa_sec_authorize *request) {
  struct bsa_sec_auth_reply reply;
  BSA_SecAuthorizeReplyInit(&reply);
  memcpy(reply.bd_addr, request->bd_addr, BT_ADDRESS_BYTES);
  reply.trusted_service = request->service;
  reply.auth = BSA_SEC_AUTH_TEMP;
  say("PAD_AUTHORIZE service=%u status=%u", request->service, BSA_SecAuthorizeReply(&reply));
}

static int is_pad_address(const uint8_t address[BT_ADDRESS_BYTES]) {
  pthread_mutex_lock(&pad.lock);
  const int ours = pad.target_set && !memcmp(address, pad.target, BT_ADDRESS_BYTES);
  pthread_mutex_unlock(&pad.lock);
  return ours;
}

int bt_pad_owns(const uint8_t *address) { return is_pad_address(address); }
int bt_pad_pairing_busy(void) {
  pthread_mutex_lock(&pad.lock);
  int busy = pad.scanning || pad.next_scan || pad.phase != PAIR_IDLE;
  pthread_mutex_unlock(&pad.lock);
  return busy;
}

static int read_bond(struct pad_bond *bond) {
  char path[PATH_BYTES * 2];
  data_path(path, BT_PAD_BOND_FILE);
  FILE *file = fopen(path, "rb");
  if (!file) return -1;
  const size_t got = fread(bond, 1, sizeof *bond, file);
  fclose(file);
  const int valid = got == sizeof *bond && bond->magic == BOND_MAGIC &&
    bond->version == BOND_VERSION && bond->device.descriptor_length <= BT_DESCRIPTOR_BYTES;
  return valid ? 0 : -1;
}

static int write_bond(const struct pad_bond *bond) {
  char path[PATH_BYTES * 2];
  char temporary[PATH_BYTES * 2 + 8];
  data_path(path, BT_PAD_BOND_FILE);
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "wb");
  if (!file) return -1;
  const int written = fwrite(bond, sizeof *bond, 1, file) == 1;
  if (fclose(file) || !written || rename(temporary, path)) return -1;
  disk_flush(path);
  return 0;
}

static void write_raw(const uint8_t *report, uint16_t length, long long now) {
  char path[PATH_BYTES * 2];
  run_path(path, BT_PAD_RAW_FILE);
  FILE *file = fopen(path, "ab");
  if (!file) return;
  const uint32_t at_ms = (uint32_t)now;
  fwrite(&at_ms, sizeof at_ms, 1, file);
  fwrite(&length, sizeof length, 1, file);
  fwrite(report, length, 1, file);
  fclose(file);
}

static int read_seconds(const char *argument, const char *name, int fallback) {
  char text[16] = "";
  if (read_word(argument, name, text, sizeof text)) return fallback;
  const int value = atoi(text);
  return value > 0 && value <= LONGEST_SECONDS ? value : fallback;
}

static int read_word(const char *argument, const char *name, char *out, size_t size) {
  const char *start = *name ? strstr(argument, name) : argument;
  if (!start) return -1;
  start += strlen(name);
  size_t length = strcspn(start, " ");
  if (!length) return -1;
  if (length >= size) length = size - 1;
  memcpy(out, start, length);
  out[length] = 0;
  return 0;
}

static void set_result(const char *format, ...) {
  char text[RESULT_BYTES];
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(text, sizeof text, format, arguments);
  va_end(arguments);
  pthread_mutex_lock(&pad.lock);
  snprintf(pad.result, sizeof pad.result, "%s", text);
  pthread_mutex_unlock(&pad.lock);
}

static void write_status(void) {
  char path[PATH_BYTES * 2];
  char temporary[PATH_BYTES * 2 + 8];
  run_path(path, BT_PAD_STATUS_FILE);
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "w");
  if (!file) {
    bt_pad_publish();
    return;
  }
  pthread_mutex_lock(&pad.lock);
  char target[18] = "none";
  if (pad.target_set) bt_address_format(pad.target, target, sizeof target);
  fprintf(file, "result=%s\n", pad.result);
  fprintf(file, "switch=%d scanning=%d seen=%d pairing=%d\n", switch_on(), pad.scanning,
    pad.seen_count, pad.phase != PAIR_IDLE);
  fprintf(file, "pad=%s saved=%d name=%s vendor=0x%04x product=0x%04x link_key=%u key_type=%u\n",
    target, pad.bonded, pad.bonded ? pad.bond.device.name : "", pad.bond.peer.vendor_id,
    pad.bond.peer.product_id, pad.bond.link_key_present, pad.bond.key_type);
  fprintf(file, "restored security=%d hid=%d\n", pad.restore_security, pad.restore_hid);
  fprintf(file, "connected=%d handle=%d opens=%d kind=%s\n", pad.open,
    pad.open ? pad.handle : -1, pad.opens,
    pad.kind == BT_PAD_SWITCH ? "switch" : pad.kind == BT_PAD_HID ? "hid" : "unknown");
  for (int i = 0; i < pad.seen_count; i++) {
    const struct seen *seen = &pad.seen[i];
    char address[18];
    bt_address_format(seen->address, address, sizeof address);
    fprintf(file, "seen %s controller=%d class=%02x%02x%02x appearance=0x%04x type=%u rssi=%d "
      "name=%s\n", address, seen->controller, seen->class_of_device[0], seen->class_of_device[1],
      seen->class_of_device[2], seen->appearance, seen->device_type, seen->rssi, seen->name);
  }
  pthread_mutex_unlock(&pad.lock);
  if (fclose(file) == 0) rename(temporary, path);
  bt_pad_publish();
}

static void hex(const uint8_t *bytes, size_t length, char *out, size_t size) {
  out[0] = 0;
  size_t used = 0;
  for (size_t i = 0; i < length && used + 3 <= size; i++) {
    snprintf(out + used, size - used, "%02x", bytes[i]);
    used += 2;
  }
}

static void data_path(char *out, const char *name) {
  snprintf(out, PATH_BYTES * 2, "%s/%s", pad.data_directory, name);
}

static void run_path(char *out, const char *name) {
  snprintf(out, PATH_BYTES * 2, "%s/%s", pad.run_directory, name);
}

static void say(const char *format, ...) {
  char text[LINE_BYTES];
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(text, sizeof text, format, arguments);
  va_end(arguments);
  struct timespec now;
  clock_gettime(CLOCK_REALTIME, &now);
  struct tm local;
  localtime_r(&now.tv_sec, &local);
  printf("%02d:%02d:%02d.%03ld FREETVBOX_BT %s\n", local.tm_hour, local.tm_min, local.tm_sec,
    now.tv_nsec / 1000000, text);
}
