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
#include "xbox_start.h"
#include "bt_pad_report.h"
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
#define BOND_FILE_BYTES 1040
#define NO_PLACE (-1)
#define NO_HANDLE 0xff
#define NO_ANSWER 414

enum scan_plan { SCAN_NONE, SCAN_CLASSIC_THEN_BLE, SCAN_CLASSIC, SCAN_BLE, SCAN_BOTH };
enum pair_phase { PAIR_IDLE, PAIR_WAITING, PAIR_OPENING, PAIR_READING };
enum send_path { SEND_DATA, SEND_SET_REPORT };
enum bond_file { BOND_FILE_MISSING, BOND_FILE_BROKEN, BOND_FILE_GOOD };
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

_Static_assert(sizeof(struct pad_bond) == BOND_FILE_BYTES,
  "A saved pad of an earlier version still loads");

struct pad_place {
  int bonded;
  int file;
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
  int window_reports;
  int window_gap;
  int window_presses;
  uint32_t keys_down;
  uint32_t keys_sent;
  uint32_t buttons_held;
  uint32_t buttons_sent;
  uint32_t stick;
  int buttons_unsent;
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
};

struct leaving_pad {
  int wanted;
  int open;
  uint8_t handle;
  uint8_t address[BT_ADDRESS_BYTES];
};

struct pad_state {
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
  int cancelled_set;
  uint8_t cancelled[BT_ADDRESS_BYTES];
  enum pair_phase phase;
  int pair_place;
  uint8_t chosen[BT_ADDRESS_BYTES];
  int calls;
  int repeat_calls;
  long long pair_deadline;
  struct pad_bond pending;
  struct leaving_pad leaving;
  int swapped;
  struct pad_place places[BT_PAD_PLACES];
  long long second_started;
  long long reports_until;
  long long coexist_until;
  long long reconnect_until;
  long long reconnect_started;
  int remote_keys;
  char result[RESULT_BYTES];
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t delivery = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t files = PTHREAD_MUTEX_INITIALIZER;
static struct pad_state pad;
static const char *const bond_files[BT_PAD_PLACES] = {BT_PAD_BOND_FILE, BT_PAD_SECOND_BOND_FILE};
static bt_pad_key_sink *key_sink;
static bt_pad_buttons_sink *buttons_sink;
static bt_pad_message_sink *message_sink;
static const char *const outcome_names[] = {"none", "paired", "failed", "not_found", "remote_busy"};

static int switch_on(void);
static void repair_bond_files(void);
static void restore_place(int place, const struct pad_bond *bond);
static void run_test_command(const char *command, const char *argument);
static void start_search(void);
static void cancel_search(void);
static int close_cancelled_link(const struct bsa_hh_open_msg *open);
static int abort_scan(void);
static int controller_count(void);
static int listed(const struct seen *seen);
static void start_scan_plan(enum scan_plan plan);
static void start_scan_stage(int classic, int both);
static void pair(const char *argument);
static void open_choice(void);
static void open_pairing(const uint8_t address[BT_ADDRESS_BYTES], int place, int again,
  uint8_t device_type);
static int place_to_pair(const uint8_t address[BT_ADDRESS_BYTES]);
static void describe_pending(const uint8_t address[BT_ADDRESS_BYTES]);
static int drop_choice(enum outcome outcome);
static void end_pairing(enum outcome outcome);
static void end_call(enum pair_phase next, enum outcome outcome);
static void run_leaving(void);
static void start_window(const char *argument, int fallback, long long *until, const char *name);
static void start_reconnect_wait(const char *argument);
static void queue_init(const char *argument);
static void load_switch_init_steps(int place, enum send_path path);
static void load_light_step(int place, int player, enum send_path path);
static void ask_for_full_reports(int place, long long now);
static void queue_lights(const char *argument);
static void light_players(void);
static void forget(const char *argument);
static int place_to_forget(const char *text, uint8_t address[BT_ADDRESS_BYTES]);
static void forget_place(int place);
static void remove_bond_file(int file, int second_moves);
static int vacant_file(void);
static void swap_players(void);
static void finish_pairing(const struct bsa_hh_dscpinfo_msg *info);
static void load_layout(int place, const struct pad_bond *bond);
static void add_bond_to_stack(const struct pad_bond *bond, uint16_t *security, uint16_t *hid);
static void remove_from_stack(const uint8_t address[BT_ADDRESS_BYTES]);
static void discovery_event(int event, void *message);
static void keep_seen(const struct bsa_disc_new *found);
static void note_key(const struct bsa_sec_auth_cmpl *done, const char *address);
static void note_open(const struct bsa_hh_open_msg *open);
static void note_close(int place, const struct bsa_hh_close_msg *close);
static void note_input(int place, const uint8_t *report, uint16_t length, long long now);
static void note_reply(int place, const uint8_t *report, uint16_t length);
static void let_go(struct pad_place *here);
static void deliver(int place);
static void deliver_keys(int place, uint32_t before, uint32_t after);
static void resend_held_buttons(void);
static void count_report(int place, long long now);
static void run_second(long long now);
static void run_windows(long long now);
static void run_steps(int place, long long now);
static void run_pair_timeout(long long now);
static void send_step(int place, const struct step *step);
static void answer_pin(const struct bsa_sec_pin_req *request);
static void answer_authorize(const struct bsa_sec_authorize *request);
static int is_pad_address(const uint8_t address[BT_ADDRESS_BYTES]);
static int place_of_address(const uint8_t address[BT_ADDRESS_BYTES]);
static int place_of_handle(uint8_t handle);
static int pairs_here(int place);
static int saved_count(void);
static int player_of(int place);
static int same_address(const uint8_t *a, const uint8_t *b);
static int place_argument(const char *argument);
static enum bond_file read_bond(int file, struct pad_bond *bond);
static int write_bond(int place, const struct pad_bond *bond);
static int file_there(const char *name);
static void remove_file(const char *name);
static void write_raw(int place, const uint8_t *report, uint16_t length, long long now);
static int read_seconds(const char *argument, const char *name, int fallback);
static int read_word(const char *argument, const char *name, char *out, size_t size);
static void set_result(const char *format, ...);
static void write_status(void);
static const char *kind_name(enum bt_pad_kind kind);
static void hex(const uint8_t *bytes, size_t length, char *out, size_t size);
static void data_path(char *out, const char *name);
static void run_path(char *out, const char *name);
static void say(const char *format, ...);

void bt_pad_init(const char *run_directory, const char *data_directory,
  bt_pad_address_test *is_remote, const struct bt_pad_sinks *sinks) {
  key_sink = sinks->send_key;
  buttons_sink = sinks->send_buttons;
  message_sink = sinks->send_message;
  memset(&pad, 0, sizeof pad);
  pad.pair_place = NO_PLACE;
  for (int place = 0; place < BT_PAD_PLACES; place++) pad.places[place].handle = NO_HANDLE;
  snprintf(pad.result, sizeof pad.result, "idle");
  snprintf(pad.run_directory, sizeof pad.run_directory, "%s", run_directory);
  snprintf(pad.data_directory, sizeof pad.data_directory, "%s", data_directory);
  pad.is_remote = is_remote;
}

void bt_pad_restore(void) {
  static struct pad_bond bond;
  repair_bond_files();
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    if (read_bond(place, &bond) == BOND_FILE_GOOD) restore_place(place, &bond);
  }
  pthread_mutex_lock(&lock);
  const int saved = saved_count();
  pad.swapped = saved == BT_PAD_PLACES && file_there(BT_PAD_SWAPPED_FILE);
  pthread_mutex_unlock(&lock);
  if (!saved) {
    say("PAD_BOND none");
    return;
  }
  write_status();
}

static void repair_bond_files(void) {
  static struct pad_bond first;
  static struct pad_bond second;
  const enum bond_file first_file = read_bond(0, &first);
  const enum bond_file second_file = read_bond(1, &second);
  const int both = first_file == BOND_FILE_GOOD && second_file == BOND_FILE_GOOD;
  const int same_pad = both && same_address(first.device.address, second.device.address);
  if ((!both || same_pad) && file_there(BT_PAD_SWAPPED_FILE)) remove_file(BT_PAD_SWAPPED_FILE);
  if (same_pad) {
    remove_file(BT_PAD_SECOND_BOND_FILE);
    say("PAD_FILES_REPAIRED same_pad_twice");
  }
  if (first_file == BOND_FILE_MISSING && second_file == BOND_FILE_GOOD) {
    remove_bond_file(0, 1);
    say("PAD_FILES_REPAIRED second_file_moved");
  }
}

static void restore_place(int place, const struct pad_bond *bond) {
  uint16_t security = 0;
  uint16_t hid = 0;
  add_bond_to_stack(bond, &security, &hid);
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  here->bond = *bond;
  here->bonded = 1;
  here->file = place;
  here->restore_security = security;
  here->restore_hid = hid;
  pthread_mutex_unlock(&lock);
  load_layout(place, bond);
  char address[18];
  bt_address_format(bond->device.address, address, sizeof address);
  say("PAD_BOND_RESTORED %s pad=%d name=%s security=%u hid=%u link_key=%u key_type=%u", address,
    place + 1, bond->device.name, security, hid, bond->link_key_present, bond->key_type);
}

int bt_pad_is_command(const char *command) {
  return !strncmp(command, "pad-", 4);
}

void bt_pad_command(const char *command, int bluetooth_available, int remote_pairing) {
  const char *argument = strchr(command, ' ');
  argument = argument ? argument + 1 : "";
  run_leaving();
  if (!bluetooth_available) {
    set_result("refused reason=bluetooth_unavailable");
  } else if (!strncmp(command, "pad-status", 10)) {
    write_status();
    return;
  } else if (!strncmp(command, "pad-cancel", 10)) {
    cancel_search();
  } else if (remote_pairing) {
    pthread_mutex_lock(&lock);
    pad.outcome = OUTCOME_REMOTE_BUSY;
    pthread_mutex_unlock(&lock);
    set_result("refused reason=remote_pairing");
  } else if (!strncmp(command, "pad-search", 10)) {
    start_search();
  } else if (!strncmp(command, "pad-pair", 8)) {
    pair(argument);
  } else if (!strncmp(command, "pad-forget", 10)) {
    forget(argument);
  } else if (!strncmp(command, "pad-swap", 8)) {
    swap_players();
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
  static char messages[SEEN_LIMIT + BT_PAD_PLACES + 1][MESSAGE_BYTES];
  static pthread_mutex_t publishing = PTHREAD_MUTEX_INITIALIZER;
  pthread_mutex_lock(&publishing);
  int count = 0;
  int found = 0;
  char address[18];
  char links[BT_PAD_PLACES + 1] = "";
  char numbers[BT_PAD_PLACES + 1] = "";
  pthread_mutex_lock(&lock);
  for (int i = 0; i < pad.seen_count; i++) {
    const struct seen *seen = &pad.seen[i];
    if (!listed(seen)) continue;
    bt_address_format(seen->address, address, sizeof address);
    snprintf(messages[count++], MESSAGE_BYTES, "%s%d %s name=%s", BT_PAD_FOUND_MESSAGE, found++,
      address, seen->name);
  }
  const int saved = saved_count();
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    const struct pad_place *here = &pad.places[place];
    links[place] = (char)('0' + (here->bonded && here->open));
    numbers[place] = (char)('0' + (here->bonded ? player_of(place) : 0));
    if (!here->bonded) continue;
    bt_address_format(here->bond.device.address, address, sizeof address);
    snprintf(messages[count++], MESSAGE_BYTES, "%s%d %s connected=%d name=%s",
      BT_PAD_SAVED_MESSAGE, player_of(place) - 1, address, here->open, here->bond.device.name);
  }
  snprintf(messages[count++], MESSAGE_BYTES,
    "%ssearching=%d pairing=%d saved=%d links=%s numbers=%s result=%s found=%d",
    BT_PAD_STATE_MESSAGE, pad.scanning || pad.next_scan, pad.phase != PAIR_IDLE, saved, links,
    numbers, outcome_names[pad.outcome], found);
  pthread_mutex_unlock(&lock);
  for (int i = 0; i < count; i++) message_sink(messages[i]);
  pthread_mutex_unlock(&publishing);
}

static void run_test_command(const char *command, const char *argument) {
  if (!strncmp(command, "pad-scan", 8)) {
    const enum scan_plan plan = !strcmp(argument, "classic") ? SCAN_CLASSIC
      : !strcmp(argument, "ble") ? SCAN_BLE
      : !strcmp(argument, "both") ? SCAN_BOTH
      : SCAN_CLASSIC_THEN_BLE;
    pthread_mutex_lock(&lock);
    pad.search_until = 0;
    pthread_mutex_unlock(&lock);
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
  const int waited = drop_choice(OUTCOME_NONE);
  pthread_mutex_lock(&lock);
  pad.repeat_calls = 0;
  pthread_mutex_unlock(&lock);
  if (!abort_scan() && !waited) return;
  pthread_mutex_lock(&lock);
  if (!strcmp(reason, "remote_pairing")) pad.outcome = OUTCOME_REMOTE_BUSY;
  pthread_mutex_unlock(&lock);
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
    note_key(&security->auth_cmpl, address);
    return;
  }
  if (event == BSA_SEC_BLE_KEY_EVT) {
    pthread_mutex_lock(&lock);
    if (pairs_here(place_of_address(security->ble_key.bd_addr))) {
      bt_bond_add_key(&pad.pending.device, security->ble_key.key_type,
        security->ble_key.key_value);
    }
    pthread_mutex_unlock(&lock);
    say("PAD_BLE_KEY %s type=%u", address, security->ble_key.key_type);
  }
}

static void note_key(const struct bsa_sec_auth_cmpl *done, const char *address) {
  static struct pad_bond updated;
  pthread_mutex_lock(&lock);
  const int place = place_of_address(done->bd_addr);
  const int pairing = pairs_here(place);
  const int fresh_key = done->success && done->key_present;
  const int update_saved = fresh_key && !pairing && place != NO_PLACE;
  struct pad_bond *bond = pairing ? &pad.pending : update_saved ? &pad.places[place].bond : NULL;
  if (bond && fresh_key) {
    memcpy(bond->link_key, done->key, LINK_KEY_BYTES);
    bond->link_key_present = 1;
    bond->key_type = done->key_type;
  }
  if (update_saved) updated = *bond;
  pthread_mutex_unlock(&lock);
  if (update_saved) {
    say("PAD_LINK_KEY_SAVED pad=%d write=%d", place + 1, write_bond(place, &updated));
  }
  say("PAD_AUTH %s success=%u reason=%u link_key=%u key_type=%u pairing=%d", address,
    done->success, done->fail_reason, done->key_present, done->key_type, pairing);
}

int bt_pad_hid_event(int event, void *message) {
  union bsa_hh_msg *hid = message;
  if (event == BSA_HH_OPEN_EVT) {
    if (close_cancelled_link(&hid->open)) return 1;
    if (!is_pad_address(hid->open.bd_addr)) return 0;
    note_open(&hid->open);
    return 1;
  }
  pthread_mutex_lock(&lock);
  const int place = place_of_handle(hid->close.handle);
  const int reading = pairs_here(place) && pad.phase == PAIR_READING;
  pthread_mutex_unlock(&lock);
  if (place == NO_PLACE) return 0;
  if (event == BSA_HH_GET_DSCPINFO_EVT) {
    say("PAD_DESCRIPTOR status=%u length=%u vendor=0x%04x product=0x%04x version=0x%04x",
      hid->dscpinfo.status, hid->dscpinfo.dscpdata.length, hid->dscpinfo.peerinfo.vendor_id,
      hid->dscpinfo.peerinfo.product_id, hid->dscpinfo.peerinfo.version);
    if (reading) finish_pairing(&hid->dscpinfo);
    return 1;
  }
  if (event == BSA_HH_CLOSE_EVT || event == BSA_HH_VC_UNPLUG_EVT) {
    note_close(place, &hid->close);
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
  pthread_mutex_lock(&lock);
  int open = 0;
  for (int place = 0; place < BT_PAD_PLACES; place++) open |= pad.places[place].open;
  pthread_mutex_unlock(&lock);
  return open;
}

int bt_pad_is_busy(void) {
  const int open = bt_pad_is_open();
  pthread_mutex_lock(&lock);
  const int busy = open || pad.scanning || pad.next_scan || pad.phase != PAIR_IDLE;
  pthread_mutex_unlock(&lock);
  return busy;
}

int bt_pad_place_of_report(uint8_t handle, const uint8_t address[BT_ADDRESS_BYTES]) {
  pthread_mutex_lock(&lock);
  int place = place_of_handle(handle);
  if (place == NO_PLACE) place = place_of_address(address);
  const int claimed = place != NO_PLACE && pad.places[place].open;
  pthread_mutex_unlock(&lock);
  return claimed ? place : NO_PLACE;
}

void bt_pad_report(int place, const uint8_t *header, const uint8_t *report, uint16_t length) {
  const long long now = monotonic_ms();
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const int first = here->first_report_pending;
  here->first_report_pending = 0;
  const long long after_open = now - here->opened_at;
  const int recording = now < pad.reports_until;
  pthread_mutex_unlock(&lock);
  if (first) {
    char head[2 * HEADER_LOG_BYTES + 1];
    char bytes[2 * LOG_BYTES + 1];
    hex(header, HEADER_LOG_BYTES, head, sizeof head);
    hex(report, length, bytes, sizeof bytes);
    say("PAD_FIRST_REPORT pad=%d after_open=%lldms header=%s length=%u bytes=%s", place + 1,
      after_open, head, length, bytes);
  }
  count_report(place, now);
  if (recording) write_raw(place, report, length, now);
  note_reply(place, report, length);
  note_input(place, report, length, now);
}

void bt_pad_note_remote_key(const char *name) {
  const long long now = monotonic_ms();
  pthread_mutex_lock(&lock);
  const int counting = now < pad.coexist_until;
  if (counting) pad.remote_keys++;
  pthread_mutex_unlock(&lock);
  if (counting) say("COEXIST_REMOTE_KEY %s", name);
}

void bt_pad_tick(long long now) {
  pthread_mutex_lock(&lock);
  const int next_scan = pad.next_scan && !pad.scanning;
  const int classic = pad.next_scan_classic;
  if (next_scan) pad.next_scan = 0;
  pthread_mutex_unlock(&lock);
  if (next_scan) start_scan_stage(classic, 0);
  run_pair_timeout(now);
  run_leaving();
  open_choice();
  for (int place = 0; place < BT_PAD_PLACES; place++) run_steps(place, now);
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
  pthread_mutex_lock(&lock);
  const int full = saved_count() == BT_PAD_PLACES;
  if (!full) {
    pad.outcome = OUTCOME_NONE;
    pad.search_until = monotonic_ms() + SEARCH_MS;
  }
  pthread_mutex_unlock(&lock);
  if (full) {
    set_result("search_refused reason=two_pads_saved (forget a saved pad first)");
    return;
  }
  start_scan_plan(SCAN_CLASSIC_THEN_BLE);
}

static void cancel_search(void) {
  if (drop_choice(OUTCOME_NONE)) {
    set_result("pairing_cancelled");
    return;
  }
  end_pairing(OUTCOME_NONE);
  run_leaving();
  const int stopped = abort_scan();
  pthread_mutex_lock(&lock);
  if (pad.outcome == OUTCOME_NOT_FOUND || pad.outcome == OUTCOME_REMOTE_BUSY) {
    pad.outcome = OUTCOME_NONE;
  }
  pthread_mutex_unlock(&lock);
  say("PAD_SEARCH_CANCELLED stopped=%d", stopped);
  set_result("search_cancelled");
}

static int drop_choice(enum outcome outcome) {
  pthread_mutex_lock(&lock);
  const int waiting = pad.phase == PAIR_WAITING;
  if (waiting) {
    pad.phase = PAIR_IDLE;
    pad.outcome = outcome;
  }
  pthread_mutex_unlock(&lock);
  if (waiting) say("PAD_CHOICE_DROPPED outcome=%s", outcome_names[outcome]);
  return waiting;
}

static void end_pairing(enum outcome outcome) {
  end_call(PAIR_IDLE, outcome);
}

static void end_call(enum pair_phase next, enum outcome outcome) {
  static struct pad_bond updated;
  pthread_mutex_lock(&lock);
  const int place = pad.pair_place;
  if (place == NO_PLACE) {
    if (next == PAIR_IDLE && pad.phase == PAIR_WAITING) {
      pad.phase = PAIR_IDLE;
      pad.outcome = outcome;
    }
    pthread_mutex_unlock(&lock);
    return;
  }
  struct pad_place *here = &pad.places[place];
  const int fresh_link_key = here->bonded && pad.pending.link_key_present;
  const int fresh_ble_keys = here->bonded && (pad.pending.device.key_mask & BT_KEY_PENC);
  pad.phase = next;
  pad.pair_place = NO_PLACE;
  pad.outcome = outcome;
  pad.leaving = (struct leaving_pad){.wanted = 1, .open = here->open, .handle = here->handle};
  memcpy(pad.leaving.address, pad.pending.device.address, BT_ADDRESS_BYTES);
  pad.cancelled_set = !here->open && !here->bonded;
  memcpy(pad.cancelled, pad.pending.device.address, BT_ADDRESS_BYTES);
  if (fresh_link_key) {
    memcpy(here->bond.link_key, pad.pending.link_key, LINK_KEY_BYTES);
    here->bond.link_key_present = 1;
    here->bond.key_type = pad.pending.key_type;
  }
  if (fresh_ble_keys) bt_bond_take_keys(&here->bond.device, &pad.pending.device);
  updated = here->bond;
  let_go(here);
  char shown[18];
  bt_address_format(pad.leaving.address, shown, sizeof shown);
  const int open = pad.leaving.open;
  pthread_mutex_unlock(&lock);
  deliver(place);
  if (fresh_link_key || fresh_ble_keys) {
    say("PAD_NEW_KEY_KEPT pad=%d write=%d", place + 1, write_bond(place, &updated));
  }
  if (next == PAIR_WAITING) return;
  say("PAD_PAIR_ENDED %s pad=%d open=%d outcome=%s", shown, place + 1, open,
    outcome_names[outcome]);
}

static void run_leaving(void) {
  static struct pad_bond kept;
  pthread_mutex_lock(&lock);
  const struct leaving_pad leaving = pad.leaving;
  pad.leaving.wanted = 0;
  const int place = leaving.wanted ? place_of_address(leaving.address) : NO_PLACE;
  if (place != NO_PLACE) kept = pad.places[place].bond;
  pthread_mutex_unlock(&lock);
  if (!leaving.wanted) return;
  if (leaving.open) {
    struct bsa_hh_handle close;
    BSA_HhCloseInit(&close);
    close.handle = leaving.handle;
    say("PAD_CLOSE status=%u", BSA_HhClose(&close));
  } else {
    say("PAD_HANDLE_GIVEN status=%u", bt_hid_add_address(leaving.address));
  }
  remove_from_stack(leaving.address);
  if (place == NO_PLACE) return;
  uint16_t security = 0;
  uint16_t hid = 0;
  add_bond_to_stack(&kept, &security, &hid);
  say("PAD_BOND_BACK pad=%d security=%u hid=%u", place + 1, security, hid);
}

static int close_cancelled_link(const struct bsa_hh_open_msg *open) {
  pthread_mutex_lock(&lock);
  const int cancelled = pad.cancelled_set &&
    !memcmp(open->bd_addr, pad.cancelled, BT_ADDRESS_BYTES);
  if (cancelled) pad.cancelled_set = 0;
  pthread_mutex_unlock(&lock);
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
  pthread_mutex_lock(&lock);
  const int scanning = pad.scanning;
  const int searching = scanning || pad.next_scan;
  pad.scanning = 0;
  pad.next_scan = 0;
  pad.plan = SCAN_NONE;
  pad.search_until = 0;
  pthread_mutex_unlock(&lock);
  if (!scanning) return searching;
  struct bsa_dummy request;
  BSA_DiscAbortInit(&request);
  say("PAD_SCAN_ABORT status=%u", BSA_DiscAbort(&request));
  return searching;
}

static int controller_count(void) {
  int count = 0;
  for (int i = 0; i < pad.seen_count; i++) count += listed(&pad.seen[i]);
  return count;
}

static int listed(const struct seen *seen) {
  const int place = place_of_address(seen->address);
  return seen->controller && !seen->remote && (place == NO_PLACE || !pad.places[place].open);
}

static void start_scan_plan(enum scan_plan plan) {
  pthread_mutex_lock(&lock);
  const int busy = pad.scanning || pad.phase != PAIR_IDLE;
  if (!busy) {
    pad.plan = plan;
    pad.seen_count = 0;
    pad.next_scan = 0;
  }
  pthread_mutex_unlock(&lock);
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
  pthread_mutex_lock(&lock);
  pad.scanning = 1;
  pthread_mutex_unlock(&lock);
  const uint16_t status = BSA_DiscStart(&request);
  const char *stage = both ? "both" : classic ? "classic" : "ble";
  say("PAD_SCAN_START stage=%s mode=0x%02x status=%u", stage, request.mode, status);
  if (status == BSA_OK) {
    set_result("scanning stage=%s", stage);
    return;
  }
  pthread_mutex_lock(&lock);
  pad.scanning = 0;
  pad.plan = SCAN_NONE;
  pthread_mutex_unlock(&lock);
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
  pthread_mutex_lock(&lock);
  const int busy = pad.phase != PAIR_IDLE;
  const int scanning = pad.scanning;
  if (!busy) {
    memcpy(pad.chosen, address, BT_ADDRESS_BYTES);
    pad.phase = PAIR_WAITING;
    pad.calls = 0;
    pad.repeat_calls = 1;
    pad.pair_deadline = monotonic_ms() + PAIR_TIMEOUT_MS;
    pad.outcome = OUTCOME_NONE;
  }
  pthread_mutex_unlock(&lock);
  if (busy) {
    set_result("pair_refused reason=busy (pairing running)");
    return;
  }
  if (scanning) {
    say("PAD_PAIR_WAITS %s", text);
    set_result("pairing_waits %s (until the scan ends)", text);
  }
  open_choice();
}

static void open_choice(void) {
  pthread_mutex_lock(&lock);
  const int stopped = pad.phase == PAIR_WAITING && !pad.repeat_calls;
  const int due = pad.phase == PAIR_WAITING && !pad.scanning && !pad.leaving.wanted;
  if (stopped || !due) {
    pthread_mutex_unlock(&lock);
    if (stopped && drop_choice(OUTCOME_REMOTE_BUSY)) write_status();
    return;
  }
  uint8_t address[BT_ADDRESS_BYTES];
  memcpy(address, pad.chosen, BT_ADDRESS_BYTES);
  const int saved = place_of_address(address);
  const int connected = saved != NO_PLACE && pad.places[saved].open;
  const int place = place_to_pair(address);
  pad.next_scan = 0;
  pad.plan = SCAN_NONE;
  pad.search_until = 0;
  pad.phase = PAIR_IDLE;
  pad.outcome = connected ? OUTCOME_PAIRED : place == NO_PLACE ? OUTCOME_FAILED : OUTCOME_NONE;
  const int again = place != NO_PLACE && pad.places[place].bonded;
  if (place != NO_PLACE) {
    if (!again) {
      pad.places[place] = (struct pad_place){.handle = NO_HANDLE, .file = vacant_file()};
    }
    describe_pending(address);
    pad.cancelled_set = 0;
    pad.pair_place = place;
    pad.phase = PAIR_OPENING;
    if (!pad.calls++) pad.pair_deadline = monotonic_ms() + PAIR_TIMEOUT_MS;
  }
  const uint8_t device_type = pad.pending.device.device_type;
  pthread_mutex_unlock(&lock);
  if (connected) set_result("paired already_connected");
  else if (place == NO_PLACE) set_result("pair_refused reason=no_place (two other pads saved)");
  else open_pairing(address, place, again, device_type);
  write_status();
}

static void open_pairing(const uint8_t address[BT_ADDRESS_BYTES], int place, int again,
  uint8_t device_type) {
  char text[18];
  bt_address_format(address, text, sizeof text);
  if (again) remove_from_stack(address);
  else if (device_type == BT_DEVICE_TYPE_BLE) {
    say("PAD_OLD_KEY_REMOVED status=%u", bt_hid_remove_key(address));
  }
  const struct bt_hid_open_status opening = bt_hid_open(address);
  const uint16_t status = opening.last;
  say("PAD_PAIR_START %s pad=%d again=%d device_type=%u status=%u first=%u", text, place + 1, again,
    device_type, status, opening.first);
  if (status == BSA_OK) {
    set_result("pairing %s", text);
    return;
  }
  end_pairing(OUTCOME_FAILED);
  run_leaving();
  set_result("pair_failed status=%u", status);
}

static int place_to_pair(const uint8_t address[BT_ADDRESS_BYTES]) {
  const int saved = place_of_address(address);
  if (saved != NO_PLACE) return pad.places[saved].open ? NO_PLACE : saved;
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    if (!pad.places[place].bonded) return place;
  }
  return NO_PLACE;
}

static void describe_pending(const uint8_t address[BT_ADDRESS_BYTES]) {
  memset(&pad.pending, 0, sizeof pad.pending);
  memcpy(pad.pending.device.address, address, BT_ADDRESS_BYTES);
  pad.pending.device.device_type = BSA_DEVICE_TYPE_BREDR;
  for (int i = 0; i < pad.seen_count; i++) {
    const struct seen *seen = &pad.seen[i];
    if (!same_address(seen->address, address)) continue;
    if (seen->device_type) pad.pending.device.device_type = seen->device_type;
    pad.pending.device.address_type = seen->address_type;
    snprintf(pad.pending.device.name, sizeof pad.pending.device.name, "%s", seen->name);
    memcpy(pad.pending.class_of_device, seen->class_of_device, BT_CLASS_BYTES);
  }
}

static void start_window(const char *argument, int fallback, long long *until, const char *name) {
  const int seconds = read_seconds(argument, "", fallback);
  const int open = bt_pad_is_open();
  pthread_mutex_lock(&lock);
  if (open) {
    *until = monotonic_ms() + (long long)seconds * SECOND_MS;
    pad.remote_keys = 0;
    for (int place = 0; place < BT_PAD_PLACES; place++) {
      struct pad_place *here = &pad.places[place];
      here->window_reports = 0;
      here->window_gap = 0;
      here->window_presses = 0;
      here->have_last = 0;
    }
  }
  pthread_mutex_unlock(&lock);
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
  pthread_mutex_lock(&lock);
  const int bonded = saved_count();
  int open = 0;
  for (int place = 0; place < BT_PAD_PLACES; place++) open += pad.places[place].open;
  const int all_open = open >= bonded;
  if (bonded && !all_open) {
    pad.reconnect_until = now + (long long)seconds * SECOND_MS;
    pad.reconnect_started = now;
  }
  pthread_mutex_unlock(&lock);
  if (!bonded) set_result("reconnect_refused reason=no_saved_pad (pair first)");
  else if (all_open) set_result("reconnected already_open=%d", open);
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
  const int place = place_argument(argument);
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  if (!strcmp(kind_text, "switch")) here->kind = BT_PAD_SWITCH;
  const int open = here->open;
  const enum bt_pad_kind kind = here->kind;
  const int busy = here->step_index < here->step_count;
  if (open && kind == BT_PAD_SWITCH && !busy)
    load_switch_init_steps(place, !strcmp(via, "set") ? SEND_SET_REPORT : SEND_DATA);
  pthread_mutex_unlock(&lock);
  if (!open) set_result("init_refused reason=no_pad_connected");
  else if (kind != BT_PAD_SWITCH) set_result("init_not_needed kind=hid (plain HID sends reports)");
  else if (busy) set_result("init_refused reason=busy");
  else set_result("init_running via=%s", !strcmp(via, "set") ? "set" : "data");
}

static void load_switch_init_steps(int place, enum send_path path) {
  load_light_step(place, player_of(place), path);
  struct pad_place *here = &pad.places[place];
  here->steps[2] = here->steps[0];
  here->steps[0] = (struct step){BT_SWITCH_SUBCOMMAND_DEVICE_INFO, 0, 0};
  here->steps[1] = (struct step){BT_SWITCH_SUBCOMMAND_REPORT_MODE, BT_SWITCH_REPORT_FULL, 1};
  here->step_count = 3;
}

static void load_light_step(int place, int player, enum send_path path) {
  struct pad_place *here = &pad.places[place];
  const uint8_t lights = bt_switch_player_lights(player);
  here->steps[0] = (struct step){BT_SWITCH_SUBCOMMAND_PLAYER_LIGHTS, lights, 1};
  here->step_count = 1;
  here->step_index = 0;
  here->step_tries = 0;
  here->step_sent_at = 0;
  here->acks = 0;
  here->replies_logged = 0;
  here->path = path;
}

static void ask_for_full_reports(int place, long long now) {
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const int busy = here->step_index < here->step_count;
  const int asked_lately = now - here->full_reports_asked_at < FULL_REPORTS_RETRY_MS;
  const int asking = here->open && here->kind == BT_PAD_SWITCH && !busy && !asked_lately;
  if (asking) {
    here->full_reports_asked_at = now;
    load_switch_init_steps(place, SEND_DATA);
  }
  pthread_mutex_unlock(&lock);
  if (asking) say("PAD_FULL_REPORTS_ASKED pad=%d", place + 1);
}

static void queue_lights(const char *argument) {
  char via[8] = "";
  char kind_text[8] = "";
  read_word(argument, "via=", via, sizeof via);
  read_word(argument, "kind=", kind_text, sizeof kind_text);
  const int place = place_argument(argument);
  const int player = read_seconds(argument, "player=", place + 1);
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  if (!strcmp(kind_text, "switch")) here->kind = BT_PAD_SWITCH;
  const int open = here->open;
  const enum bt_pad_kind kind = here->kind;
  const int busy = here->step_index < here->step_count;
  if (open && kind == BT_PAD_SWITCH && !busy)
    load_light_step(place, player, !strcmp(via, "set") ? SEND_SET_REPORT : SEND_DATA);
  pthread_mutex_unlock(&lock);
  if (!open) set_result("lights_refused reason=no_pad_connected");
  else if (kind != BT_PAD_SWITCH) set_result("lights_unsupported kind=hid");
  else if (busy) set_result("lights_refused reason=busy");
  else set_result("lights_running player=%d", player);
}

static void light_players(void) {
  pthread_mutex_lock(&lock);
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    const struct pad_place *here = &pad.places[place];
    const int busy = here->step_index < here->step_count;
    if (!here->open || here->kind != BT_PAD_SWITCH) continue;
    if (busy) load_switch_init_steps(place, here->path);
    else load_light_step(place, player_of(place), SEND_DATA);
  }
  pthread_mutex_unlock(&lock);
}

static void swap_players(void) {
  pthread_mutex_lock(&lock);
  const int both = saved_count() == BT_PAD_PLACES;
  const int swapped = both && !pad.swapped;
  pthread_mutex_unlock(&lock);
  if (!both) {
    set_result("swap_refused reason=one_pad");
    return;
  }
  if (swapped) {
    char path[PATH_BYTES * 2];
    data_path(path, BT_PAD_SWAPPED_FILE);
    FILE *file = fopen(path, "w");
    if (!file || fclose(file)) {
      set_result("swap_failed errno=%d", errno);
      return;
    }
    disk_flush(path);
  } else {
    remove_file(BT_PAD_SWAPPED_FILE);
  }
  pthread_mutex_lock(&lock);
  pad.swapped = swapped;
  pthread_mutex_unlock(&lock);
  light_players();
  say("PAD_SWAPPED swapped=%d", swapped);
  set_result("swapped=%d", swapped);
}

static void forget(const char *argument) {
  uint8_t address[BT_ADDRESS_BYTES];
  char text[24] = "";
  read_word(argument, "", text, sizeof text);
  pthread_mutex_lock(&lock);
  const int place = place_to_forget(text, address);
  const int given = text[0] && !bt_address_parse(text, address);
  const int pairing = pairs_here(place);
  const int waiting = pad.phase == PAIR_WAITING && (place != NO_PLACE || given) &&
    same_address(address, pad.chosen);
  pthread_mutex_unlock(&lock);
  if (place == NO_PLACE && !given) {
    set_result("forget_refused reason=no_pad (give an address)");
    return;
  }
  if ((pad.is_remote && pad.is_remote(address)) || bt_audio_owns_address(address)) {
    set_result("forget_refused reason=address_belongs_to_remote_or_headphones");
    return;
  }
  if (waiting) drop_choice(OUTCOME_NONE);
  if (pairing) {
    end_pairing(OUTCOME_NONE);
    run_leaving();
  }
  if (place != NO_PLACE) forget_place(place);
  else remove_from_stack(address);
  char shown[18];
  bt_address_format(address, shown, sizeof shown);
  say("PAD_FORGOTTEN %s pad=%d", shown, place + 1);
  set_result("forgotten %s", shown);
}

static int place_to_forget(const char *text, uint8_t address[BT_ADDRESS_BYTES]) {
  if (text[0]) return bt_address_parse(text, address) ? NO_PLACE : place_of_address(address);
  if (saved_count() != 1) return NO_PLACE;
  const int place = pad.places[0].bonded ? 0 : 1;
  memcpy(address, pad.places[place].bond.device.address, BT_ADDRESS_BYTES);
  return place;
}

static void forget_place(int place) {
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const int bonded = here->bonded;
  const int open = here->open;
  const uint8_t handle = here->handle;
  uint8_t address[BT_ADDRESS_BYTES];
  memcpy(address, here->bond.device.address, BT_ADDRESS_BYTES);
  let_go(here);
  pthread_mutex_unlock(&lock);
  if (!bonded) return;
  deliver(place);
  if (open) {
    struct bsa_hh_handle close;
    BSA_HhCloseInit(&close);
    close.handle = handle;
    say("PAD_CLOSE status=%u", BSA_HhClose(&close));
  }
  remove_from_stack(address);
  pthread_mutex_lock(&files);
  pthread_mutex_lock(&lock);
  struct pad_place *other = &pad.places[!place];
  const int file = here->file;
  const int second_moves = other->bonded && file == 0;
  pad.places[place] = (struct pad_place){.handle = NO_HANDLE};
  pad.swapped = 0;
  if (pad.phase == PAIR_IDLE) pad.outcome = OUTCOME_NONE;
  pthread_mutex_unlock(&lock);
  if (file_there(BT_PAD_SWAPPED_FILE)) remove_file(BT_PAD_SWAPPED_FILE);
  remove_bond_file(file, second_moves);
  pthread_mutex_lock(&lock);
  if (file == 0) other->file = 0;
  pthread_mutex_unlock(&lock);
  pthread_mutex_unlock(&files);
  light_players();
}

static void remove_bond_file(int file, int second_moves) {
  if (!second_moves) {
    remove_file(bond_files[file]);
    return;
  }
  char from[PATH_BYTES * 2];
  char to[PATH_BYTES * 2];
  data_path(from, BT_PAD_SECOND_BOND_FILE);
  data_path(to, BT_PAD_BOND_FILE);
  if (rename(from, to)) say("PAD_FILE_MOVE_FAILED errno=%d", errno);
  disk_flush(to);
}

static void finish_pairing(const struct bsa_hh_dscpinfo_msg *info) {
  static struct pad_bond fresh;
  pthread_mutex_lock(&lock);
  if (pad.phase != PAIR_READING) {
    pthread_mutex_unlock(&lock);
    return;
  }
  const int place = pad.pair_place;
  struct pad_place *here = &pad.places[place];
  const uint16_t length = info->dscpdata.length <= BT_DESCRIPTOR_BYTES
    ? info->dscpdata.length
    : 0;
  memcpy(pad.pending.device.descriptor, info->dscpdata.data, length);
  pad.pending.device.descriptor_length = length;
  pad.pending.peer = info->peerinfo;
  pad.pending.magic = BOND_MAGIC;
  pad.pending.version = BOND_VERSION;
  fresh = pad.pending;
  here->bond = fresh;
  here->bonded = 1;
  pad.phase = PAIR_IDLE;
  pad.pair_place = NO_PLACE;
  pad.outcome = OUTCOME_PAIRED;
  pthread_mutex_unlock(&lock);
  const int saved = write_bond(place, &fresh) == 0;
  load_layout(place, &fresh);
  const char *kind = kind_name(here->kind);
  say("PAD_PAIRED pad=%d name=%s descriptor=%u link_key=%u key_type=%u saved=%d kind=%s", place + 1,
    fresh.device.name, length, fresh.link_key_present, fresh.key_type, saved, kind);
  set_result("paired kind=%s link_key=%u saved=%d", kind, fresh.link_key_present, saved);
  write_status();
}

static void load_layout(int place, const struct pad_bond *bond) {
  const int nintendo = bond->peer.vendor_id == BT_SWITCH_VENDOR;
  static struct bt_hid_layout layout;
  const int parsed = bt_hid_layout_parse(bond->device.descriptor,
    bond->device.descriptor_length, &layout) == 0;
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  here->kind = nintendo ? BT_PAD_SWITCH : parsed ? BT_PAD_HID : BT_PAD_UNKNOWN;
  if (parsed) here->layout = layout;
  pthread_mutex_unlock(&lock);
  say("PAD_LAYOUT pad=%d vendor=0x%04x product=0x%04x fields=%d report_ids=%d kind=%s family=%s",
    place + 1, bond->peer.vendor_id, bond->peer.product_id, parsed ? layout.field_count : 0,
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
  pthread_mutex_lock(&lock);
  if (!pad.scanning) {
    pthread_mutex_unlock(&lock);
    return;
  }
  const int waiting = pad.phase == PAIR_WAITING;
  const int had_classic = !waiting && pad.plan == SCAN_CLASSIC_THEN_BLE;
  const int controllers = controller_count();
  const int searching = !waiting && pad.search_until != 0;
  const int another_round = !had_classic && searching && !controllers &&
    monotonic_ms() < pad.search_until;
  const int finished = !had_classic && !another_round;
  pad.scanning = 0;
  pad.next_scan = had_classic || another_round;
  pad.next_scan_classic = another_round;
  pad.plan = had_classic ? SCAN_BLE : another_round ? SCAN_CLASSIC_THEN_BLE : SCAN_NONE;
  if (finished) pad.search_until = 0;
  if (finished && searching && !controllers) pad.outcome = OUTCOME_NOT_FOUND;
  const int count = pad.seen_count;
  pthread_mutex_unlock(&lock);
  const char *next = had_classic ? "ble" : another_round ? "classic" : "none";
  say("PAD_SCAN_DONE found=%d controllers=%d next=%s", count, controllers, next);
  if (finished && !waiting) set_result("scan_done found=%d controllers=%d", count, controllers);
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
  pthread_mutex_lock(&lock);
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
  pthread_mutex_unlock(&lock);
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
  pthread_mutex_lock(&lock);
  const int place = place_of_address(open->bd_addr);
  if (place == NO_PLACE) {
    pthread_mutex_unlock(&lock);
    return;
  }
  struct pad_place *here = &pad.places[place];
  const int pairing = pairs_here(place) && pad.phase == PAIR_OPENING;
  const int call = pad.calls;
  const int repeats = pairing && open->status == NO_ANSWER && pad.repeat_calls;
  const int waiting = pad.reconnect_until != 0;
  const long long waited = now - pad.reconnect_started;
  if (opened) {
    here->open = 1;
    here->handle = open->handle;
    here->opens++;
    here->opened_at = now;
    here->first_report_pending = 1;
    here->have_last = 0;
    here->last_report_at = 0;
    if (pairing) {
      pad.phase = PAIR_READING;
      pad.pending.device.sub_class = open->sub_class;
      pad.pending.device.attr_mask = open->attr_mask;
    } else {
      pad.reconnect_until = 0;
    }
  }
  pthread_mutex_unlock(&lock);
  if (repeats) end_call(PAIR_WAITING, OUTCOME_NONE);
  else if (!opened && pairing) end_pairing(OUTCOME_FAILED);
  say("PAD_HID_OPEN %s pad=%d status=%u handle=%u le=%u sub_class=0x%02x attr=0x%04x pairing=%d",
    address, place + 1, open->status, open->handle, open->le_hid, open->sub_class, open->attr_mask,
    pairing);
  if (repeats) {
    say("PAD_PAIR_NO_ANSWER %s call=%d", address, call);
    return;
  }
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
  say("PAD_RECONNECTED %s pad=%d handle=%u", address, place + 1, open->handle);
  if (waiting) set_result("reconnected after=%lldms", waited);
  else set_result("connected (pad opened the link)");
  write_status();
}

static void note_close(int place, const struct bsa_hh_close_msg *close) {
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const long long open_for = here->open ? monotonic_ms() - here->opened_at : 0;
  const int pairing = pairs_here(place);
  let_go(here);
  pthread_mutex_unlock(&lock);
  if (pairing) end_pairing(OUTCOME_FAILED);
  deliver(place);
  say("PAD_HID_CLOSE pad=%d status=%u handle=%u open_for=%lldms", place + 1, close->status,
    close->handle, open_for);
  set_result("disconnected");
  write_status();
}

static void let_go(struct pad_place *here) {
  here->open = 0;
  here->handle = NO_HANDLE;
  here->step_count = 0;
  here->step_index = 0;
  here->keys_down = 0;
  here->buttons_held = 0;
  here->stick = 0;
}

static void note_input(int place, const uint8_t *report, uint16_t length, long long now) {
  static struct bt_pad_state state;
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  if (!here->open) {
    pthread_mutex_unlock(&lock);
    return;
  }
  const uint16_t vendor = pairs_here(place) ? pad.pending.peer.vendor_id
    : here->bond.peer.vendor_id;
  const int switch_report = length && (report[0] == BT_SWITCH_REPORT_SIMPLE ||
    report[0] == BT_SWITCH_REPORT_FULL || report[0] == BT_SWITCH_REPORT_REPLY);
  const int guess_switch = here->kind != BT_PAD_SWITCH && switch_report && vendor == 0;
  if (guess_switch) here->kind = BT_PAD_SWITCH;
  const enum bt_pad_kind kind = here->kind;
  const int decoded = kind == BT_PAD_SWITCH
    ? bt_pad_decode_switch(report, length, &state) == 0
    : kind == BT_PAD_HID && bt_pad_decode_hid(&here->layout, report, length, &state) == 0;
  const int watching = now < pad.reports_until || now < pad.coexist_until;
  const int changed = decoded && (!here->have_last || bt_pad_changed(&here->last, &state));
  const int raw_change = !decoded && (!here->have_last || here->last.report_id != report[0]);
  if (decoded && changed) here->last = state;
  if (decoded) {
    const uint32_t buttons_before = here->buttons_held;
    state.stick_before = here->stick;
    here->stick = bt_pad_stick(&state);
    here->keys_down = bt_pad_keys(&state);
    here->buttons_held = bt_pad_held(&state);
      here->buttons_held = xbox_shortcuts(here->bond.peer.vendor_id,
        here->bond.peer.product_id, here->buttons_held);
    if (watching) {
      here->window_presses += __builtin_popcount(here->buttons_held & ~buttons_before);
    }
  }
  if (raw_change) here->last.report_id = length ? report[0] : 0;
  if (changed || raw_change) here->have_last = 1;
  const long long after_open = now - here->opened_at;
  pthread_mutex_unlock(&lock);
  if (decoded) deliver(place);
  if (guess_switch) {
    say("PAD_KIND pad=%d switch (vendor_id missing; report id 0x%02x)", place + 1, report[0]);
  }
  if (kind == BT_PAD_SWITCH && length && report[0] == BT_SWITCH_REPORT_SIMPLE) {
    ask_for_full_reports(place, now);
  }
  if (!watching || !(changed || raw_change)) return;
  char bytes[2 * LOG_BYTES + 1];
  hex(report, length, bytes, sizeof bytes);
  if (!decoded) {
    say("PAD_RAW pad=%d +%lldms id=0x%02x length=%u bytes=%s", place + 1, after_open,
      length ? report[0] : 0, length, bytes);
    return;
  }
  char text[LINE_BYTES];
  bt_pad_describe(&state, text, sizeof text);
  say("PAD_INPUT pad=%d +%lldms %s bytes=%s", place + 1, after_open, text, bytes);
}

static void deliver(int place) {
  pthread_mutex_lock(&delivery);
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const uint32_t keys_before = here->keys_sent;
  const uint32_t keys = here->keys_down;
  const uint32_t buttons = here->buttons_held;
  const int sending = here->buttons_unsent || buttons != here->buttons_sent;
  here->keys_sent = keys;
  here->buttons_sent = buttons;
  pthread_mutex_unlock(&lock);
  deliver_keys(place, keys_before, keys);
  if (sending && buttons_sink) {
    const int sent = buttons_sink(place, buttons);
    pthread_mutex_lock(&lock);
    here->buttons_unsent = !sent;
    pthread_mutex_unlock(&lock);
  }
  pthread_mutex_unlock(&delivery);
}

static void deliver_keys(int place, uint32_t before, uint32_t after) {
  if (!key_sink) return;
  for (int key = 0; key < BT_PAD_KEY_COUNT; key++) {
    const uint32_t bit = 1u << key;
    if (!((before ^ after) & bit)) continue;
    key_sink(place, bt_pad_key_name((enum bt_pad_key)key), (after & bit) != 0);
  }
}

static void resend_held_buttons(void) {
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    pthread_mutex_lock(&lock);
    const int unsent = pad.places[place].buttons_unsent;
    pthread_mutex_unlock(&lock);
    if (unsent) deliver(place);
  }
}

static void note_reply(int place, const uint8_t *report, uint16_t length) {
  int acknowledged = 0;
  uint8_t subcommand = 0;
  if (bt_switch_reply(report, length, &acknowledged, &subcommand)) return;
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const int waiting = here->step_index < here->step_count && here->step_sent_at &&
    here->steps[here->step_index].subcommand == subcommand;
  if (waiting) {
    here->step_acknowledged = 1;
    here->acks += acknowledged;
  }
  const int shown = waiting || here->replies_logged < REPLY_LOG_LIMIT;
  if (shown) here->replies_logged++;
  pthread_mutex_unlock(&lock);
  if (!shown) return;
  char bytes[2 * LOG_BYTES + 1];
  hex(report + 13, length - 13, bytes, sizeof bytes);
  say("PAD_REPLY pad=%d subcommand=0x%02x ack=%d expected=%d data=%s", place + 1, subcommand,
    acknowledged, waiting, bytes);
}

static void count_report(int place, long long now) {
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const int gap = here->last_report_at ? (int)(now - here->last_report_at) : 0;
  here->last_report_at = now;
  here->second_reports++;
  if (gap > here->second_gap) here->second_gap = gap;
  if (now < pad.reports_until || now < pad.coexist_until) {
    here->window_reports++;
    if (gap > here->window_gap) here->window_gap = gap;
  }
  pthread_mutex_unlock(&lock);
}

static void run_second(long long now) {
  int reports[BT_PAD_PLACES] = {0};
  int gaps[BT_PAD_PLACES] = {0};
  int shown[BT_PAD_PLACES] = {0};
  pthread_mutex_lock(&lock);
  const int due = now - pad.second_started >= SECOND_MS;
  const int watching = now < pad.reports_until || now < pad.coexist_until;
  if (due) pad.second_started = now;
  for (int place = 0; due && place < BT_PAD_PLACES; place++) {
    struct pad_place *here = &pad.places[place];
    reports[place] = here->second_reports;
    gaps[place] = here->second_gap;
    shown[place] = watching && here->open;
    here->second_reports = 0;
    here->second_gap = 0;
  }
  pthread_mutex_unlock(&lock);
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    if (!shown[place]) continue;
    say("PAD_RATE pad=%d reports=%d max_gap=%dms", place + 1, reports[place], gaps[place]);
  }
}

static void run_windows(long long now) {
  char counts[RESULT_BYTES / 2] = "";
  size_t used = 0;
  pthread_mutex_lock(&lock);
  const int reports_done = pad.reports_until && now >= pad.reports_until;
  const int coexist_done = pad.coexist_until && now >= pad.coexist_until;
  const int reconnect_missed = pad.reconnect_until && now >= pad.reconnect_until;
  if (reports_done) pad.reports_until = 0;
  if (coexist_done) pad.coexist_until = 0;
  if (reconnect_missed) pad.reconnect_until = 0;
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    const struct pad_place *here = &pad.places[place];
    used += (size_t)snprintf(counts + used, sizeof counts - used, " %d:%d/%dms/%d", place + 1,
      here->window_reports, here->window_gap, here->window_presses);
  }
  const int keys = pad.remote_keys;
  pthread_mutex_unlock(&lock);
  if (reports_done) {
    say("PAD_REPORTS_DONE pad:reports/max_gap/presses%s", counts);
    set_result("reports_done pad:reports/max_gap/presses%s", counts);
  }
  if (coexist_done) {
    say("PAD_COEXIST_DONE pad:reports/max_gap/presses%s remote_keys=%d", counts, keys);
    set_result("coexist_done pad:reports/max_gap/presses%s remote_keys=%d", counts, keys);
  }
  if (reconnect_missed) {
    say("PAD_RECONNECT_TIMEOUT");
    set_result("reconnect_timeout (no link from the pad)");
  }
  if (reports_done || coexist_done || reconnect_missed) write_status();
}

static void run_steps(int place, long long now) {
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const int active = here->step_index < here->step_count;
  struct step step = active ? here->steps[here->step_index] : (struct step){0, 0, 0};
  int send = 0;
  int finished = 0;
  if (active && here->step_sent_at && here->step_acknowledged) {
    here->step_index++;
    here->step_sent_at = 0;
    here->step_tries = 0;
  } else if (active && here->step_sent_at && now - here->step_sent_at >= STEP_WAIT_MS) {
    here->step_sent_at = 0;
    if (here->step_tries >= STEP_TRIES) {
      here->step_index++;
      here->step_tries = 0;
    }
  }
  if (here->step_index < here->step_count && !here->step_sent_at) {
    step = here->steps[here->step_index];
    here->step_sent_at = now;
    here->step_acknowledged = 0;
    here->step_tries++;
    send = 1;
  }
  if (active && here->step_index >= here->step_count) {
    finished = 1;
    here->step_count = 0;
    here->step_index = 0;
  }
  const int acks = here->acks;
  pthread_mutex_unlock(&lock);
  if (send) send_step(place, &step);
  if (!finished) return;
  say("PAD_STEPS_DONE pad=%d acks=%d", place + 1, acks);
  set_result("steps_done acks=%d", acks);
  write_status();
}

static void run_pair_timeout(long long now) {
  pthread_mutex_lock(&lock);
  const int timed_out = pad.phase != PAIR_IDLE && now >= pad.pair_deadline;
  pthread_mutex_unlock(&lock);
  if (!timed_out) return;
  if (drop_choice(OUTCOME_FAILED)) abort_scan();
  else end_pairing(OUTCOME_FAILED);
  say("PAD_PAIR_TIMEOUT");
  set_result("pair_failed reason=timeout (put the pad in pairing mode, then pair again)");
  write_status();
}

static void send_step(int place, const struct step *step) {
  pthread_mutex_lock(&lock);
  struct pad_place *here = &pad.places[place];
  const uint8_t handle = here->handle;
  const uint8_t counter = here->counter++;
  const enum send_path path = here->path;
  pthread_mutex_unlock(&lock);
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
  say("PAD_SEND pad=%d subcommand=0x%02x argument=0x%02x via=%s status=%u", place + 1,
    step->subcommand, step->argument, path == SEND_SET_REPORT ? "set" : "data", status);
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
  pthread_mutex_lock(&lock);
  const int ours = place_of_address(address) != NO_PLACE;
  pthread_mutex_unlock(&lock);
  return ours;
}

static int place_of_address(const uint8_t address[BT_ADDRESS_BYTES]) {
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    const struct pad_place *here = &pad.places[place];
    if (here->bonded && same_address(address, here->bond.device.address)) return place;
    if (pairs_here(place) && same_address(address, pad.pending.device.address)) return place;
  }
  return NO_PLACE;
}

static int place_of_handle(uint8_t handle) {
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    if (pad.places[place].open && pad.places[place].handle == handle) return place;
  }
  return NO_PLACE;
}

static int pairs_here(int place) {
  return pad.phase != PAIR_IDLE && place != NO_PLACE && place == pad.pair_place;
}

static int saved_count(void) {
  int saved = 0;
  for (int place = 0; place < BT_PAD_PLACES; place++) saved += pad.places[place].bonded;
  return saved;
}

static int player_of(int place) {
  const struct pad_place *here = &pad.places[place];
  const struct pad_place *other = &pad.places[!place];
  if (!other->bonded) return 1;
  return (here->file ^ (here->bonded && pad.swapped)) + 1;
}

static int vacant_file(void) {
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    if (pad.places[place].bonded && pad.places[place].file == 0) return 1;
  }
  return 0;
}

static int same_address(const uint8_t *a, const uint8_t *b) {
  return !memcmp(a, b, BT_ADDRESS_BYTES);
}

static int place_argument(const char *argument) {
  char text[4] = "";
  read_word(argument, "pad=", text, sizeof text);
  if (text[0]) return atoi(text) == BT_PAD_PLACES ? BT_PAD_PLACES - 1 : 0;
  pthread_mutex_lock(&lock);
  const int second_only = !pad.places[0].open && pad.places[1].open;
  pthread_mutex_unlock(&lock);
  return second_only;
}

static enum bond_file read_bond(int file, struct pad_bond *bond) {
  char path[PATH_BYTES * 2];
  data_path(path, bond_files[file]);
  FILE *stream = fopen(path, "rb");
  if (!stream) return BOND_FILE_MISSING;
  const size_t got = fread(bond, 1, sizeof *bond, stream);
  fclose(stream);
  const int valid = got == sizeof *bond && bond->magic == BOND_MAGIC &&
    bond->version == BOND_VERSION && bond->device.descriptor_length <= BT_DESCRIPTOR_BYTES;
  return valid ? BOND_FILE_GOOD : BOND_FILE_BROKEN;
}

static int write_bond(int place, const struct pad_bond *bond) {
  char path[PATH_BYTES * 2];
  char temporary[PATH_BYTES * 2 + 8];
  pthread_mutex_lock(&files);
  pthread_mutex_lock(&lock);
  const int file = pad.places[place].file;
  const int still_saved = pad.places[place].bonded;
  pthread_mutex_unlock(&lock);
  data_path(path, bond_files[file]);
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *stream = still_saved ? fopen(temporary, "wb") : NULL;
  const int written = stream && fwrite(bond, sizeof *bond, 1, stream) == 1;
  const int closed = stream && !fclose(stream);
  const int kept = written && closed && !rename(temporary, path);
  if (kept) disk_flush(path);
  pthread_mutex_unlock(&files);
  return kept ? 0 : -1;
}

static int file_there(const char *name) {
  char path[PATH_BYTES * 2];
  data_path(path, name);
  return access(path, F_OK) == 0;
}

static void remove_file(const char *name) {
  char path[PATH_BYTES * 2];
  data_path(path, name);
  unlink(path);
  disk_flush(path);
}

static void write_raw(int place, const uint8_t *report, uint16_t length, long long now) {
  char path[PATH_BYTES * 2];
  run_path(path, BT_PAD_RAW_FILE);
  FILE *file = fopen(path, "ab");
  if (!file) return;
  const uint32_t at_ms = (uint32_t)now;
  const uint16_t number = (uint16_t)(place + 1);
  fwrite(&at_ms, sizeof at_ms, 1, file);
  fwrite(&number, sizeof number, 1, file);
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
  pthread_mutex_lock(&lock);
  snprintf(pad.result, sizeof pad.result, "%s", text);
  pthread_mutex_unlock(&lock);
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
  pthread_mutex_lock(&lock);
  fprintf(file, "result=%s\n", pad.result);
  fprintf(file, "switch=%d scanning=%d seen=%d pairing=%d saved=%d swapped=%d\n", switch_on(),
    pad.scanning, pad.seen_count, pad.phase != PAIR_IDLE, saved_count(), pad.swapped);
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    const struct pad_place *here = &pad.places[place];
    char address[18] = "none";
    if (here->bonded) bt_address_format(here->bond.device.address, address, sizeof address);
    fprintf(file, "pad=%d address=%s saved=%d player=%d connected=%d handle=%d opens=%d kind=%s\n",
      place + 1, address, here->bonded, player_of(place), here->open,
      here->open ? here->handle : -1, here->opens, kind_name(here->kind));
    fprintf(file, "  name=%s vendor=0x%04x product=0x%04x link_key=%u key_type=%u security=%d "
      "hid=%d\n", here->bond.device.name, here->bond.peer.vendor_id, here->bond.peer.product_id,
      here->bond.link_key_present, here->bond.key_type, here->restore_security,
      here->restore_hid);
  }
  for (int i = 0; i < pad.seen_count; i++) {
    const struct seen *seen = &pad.seen[i];
    char address[18];
    bt_address_format(seen->address, address, sizeof address);
    fprintf(file, "seen %s controller=%d class=%02x%02x%02x appearance=0x%04x type=%u rssi=%d "
      "name=%s\n", address, seen->controller, seen->class_of_device[0], seen->class_of_device[1],
      seen->class_of_device[2], seen->appearance, seen->device_type, seen->rssi, seen->name);
  }
  pthread_mutex_unlock(&lock);
  if (fclose(file) == 0) rename(temporary, path);
  bt_pad_publish();
}

static const char *kind_name(enum bt_pad_kind kind) {
  return kind == BT_PAD_SWITCH ? "switch" : kind == BT_PAD_HID ? "hid" : "unknown";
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
