#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "bt_keymap.h"
#include "cec_messages.h"
#include "display.h"
#include "maker_library.h"
#include "monotonic.h"
#include "nexus_sizes.h"
#include "remote.h"
#include "settings.h"
#include "tv_ask_plan.h"
#include "tv_cec.h"
#include "tv_follow.h"
#include "tv_power_report.h"
#include "volume.h"

int yhw_vout_setHdmiCecInit(void);
int yhw_vout_setHdmiCecDisable(void);
int yhw_vout_sendHdmiCecMessage(int destination, int opcode, int length, const uint8_t *operands);
int yhw_vout_getStbHdmiCecInfo(uint8_t *info);
int yhw_vout_getHdmiConnectStatus(int *connected, int *powered);
typedef void (*cec_received_fn)(const uint8_t *buffer, unsigned length, const uint8_t *physical,
  uint8_t logical);
int yhw_vout_setHdmiCecCallback(cec_received_fn callback);
void NEXUS_Platform_GetConfiguration(void *configuration);
void NEXUS_Cec_GetSettings(void *cec, void *settings);
int NEXUS_Cec_SetSettings(void *cec, const void *settings);
int NEXUS_Cec_GetStatus(void *cec, void *status);

#define CEC_INFO_BYTES 16
#define CEC_RETRY_US 200000
#define CEC_GAP_US 400000
#define CEC_MESSAGE_LIMIT 16
#define CEC_FIRST_QUERY_SECONDS 20
#define CEC_QUERY_TICK_SECONDS 1
#define CEC_OPEN_RETRY_SECONDS 5
#define CEC_OPEN_RETRY_LIMIT_SECONDS 60
#define CEC_OPEN_LOG_LIMIT 5
#define CEC_ADDRESS_WAIT_US 3000000
#define CEC_ADDRESS_STEP_US 100000
#define CEC_FAILED_SENDS_LIMIT 3
#define CEC_NAME_LIMIT 14
#define CEC_OUTBOX_SIZE 16
#define CEC_KEY_PAIR 2
#define CEC_KEY_ATTEMPTS 3
#define CEC_ANSWER_LOOK_US 20000
#define CEC_KEY_FRAME_LIMIT 8
#define CEC_ADDRESS_BYTES_BEFORE_OPCODE 2
#define CEC_DEVICE_FILE "/tmp/sda1/freetvbox/cec-device.txt"
#define CEC_DEVICE_NAME_LIMIT 16
#define CEC_TV_OFF_FILE "/tmp/sda1/freetvbox/tv-off.txt"
#define CEC_TV_OFF_NAME_LIMIT 32
#define CEC_TV_OFF_CHECK_SECONDS 5
#define CEC_ACTIVE_FILE "/tmp/sda1/freetvbox/cec-active"
#define CEC_ACTIVE_TEMP_FILE CEC_ACTIVE_FILE ".new"
#define NEXUS_CONFIGURATION_BYTES 4096
#define NEXUS_CONFIGURATION_CEC_OFFSET 0x104
#define NEXUS_CEC_SETTINGS_WORDS 256
#define NEXUS_CEC_ENABLED_BYTE 0
#define NEXUS_CEC_POLLING_OFF_BYTE 40
#define NEXUS_CEC_LOGICAL_BYTE 41
#define NEXUS_CEC_DEVICE_TYPE_WORD 11
#define NEXUS_CEC_STATUS_WORDS 256
#define NEXUS_CEC_STATUS_LOGICAL_BYTE 3

static volatile int ready;
static pthread_mutex_t send_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t reply_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t box_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t outbox_filled = PTHREAD_COND_INITIALIZER;
static volatile int hotplug_noted;
static struct tv_follow follow;
static struct tv_power_report power_report;
static struct tv_volume tv_volume;
static struct tv_ask_plan ask_plan = {.awake = 1};
static char osd_name[CEC_NAME_LIMIT + 1];
static struct cec_box box = {
  .logical = CEC_ADDRESS_BROADCAST, .device_type = CEC_DEVICE_TYPE_TUNER, .awake = 1,
};
static struct cec_hold hold;
static struct cec_reply outbox[CEC_OUTBOX_SIZE];
static unsigned outbox_head;
static unsigned outbox_tail;
static int active_unsaved;
static int failed_sends;
static int64_t down_since_ms;

static void *start_thread(void *argument);
static void *turn_on_thread(void *argument);
static void *outbox_thread(void *argument);
static void *query_thread(void *argument);
static void *try_turn_off_thread(void *argument);
static struct cec_tv_off_way chosen_tv_off_way(void);
static void list_tv_off_ways(char *out, size_t size);
static void send_tv_off(enum cec_tv_off_frames frames);
static int read_physical_address(void);
static int address_usable(const uint8_t physical[2]);
static void load_active(void);
static void save_active(int active);
static void note_active_change(int was_active);
static void claim_device(void);
static const char *read_first_word(const char *path, char *word, size_t size);
static void *nexus_cec_handle(void);
static int set_nexus_claim(void *cec, struct cec_claim claim);
static uint8_t nexus_logical(void *cec);
static void announce_device(void);
static void announce_active_source(void);
static int send_message(const char *name, int destination, int opcode, int length,
  const uint8_t *operands);
static int send_within(int attempts, const char *name, int destination, int opcode, int length,
  const uint8_t *operands);
static void send_reply(const struct cec_reply *reply);
static void send_capabilities_if_panasonic(void);
static void set_capabilities_sent(int sent);
static void log_sent(const char *name, int destination, int opcode, int length,
  const uint8_t *operands, int attempt, int rc);
static void query_tick(void);
static void query_power(void);
static void follow_silent_tv(void);
static void query_names(void);
static int cec_wanted(void);
static void run_control(int first);
static void go_quiet(void);
static void silence_bus(int started);
static void forget_tv(void);
static int open_once_connected(void);
static int address_arrives(void);
static int address_taken(void *cec);
static int wait_to_open_again(int failures);
static int open_gap_seconds(int failures);
static void log_open(int rc, int failures, int connected, int64_t started_ms);
static void note_control_down(int down);
static void count_send(int rc);
static void free_stuck_sends(void);
static void note_display_connection(void);
static int display_connected(void);
static int display_seen_connected(void);
static int power_query_due(void);
static unsigned names_due(void);
static int doubt_standby_report(const char *reason);
static void ask_after(const char *reason);
static void note_key_used(const char *reason);
static void check_power_now(void);
static void ask_names_again(void);
static void note_tv_message(const struct cec_frame *frame);
static int tells_of_wake(uint8_t opcode);
static void note_name_answers(const struct cec_frame *frame);
static void act_on_follow(enum tv_follow_action action);
static void log_follow_change(enum cec_tv_power power, enum tv_input input);
static void *answer_wake_thread(void *argument);
static void receive_message(const uint8_t *buffer, unsigned length, const uint8_t *physical,
  uint8_t logical);
static void log_frame(const struct cec_frame *frame);
static void answer_frame(const struct cec_frame *frame, uint8_t logical);
static void post_replies(const struct cec_reply *replies, int count);
static int post_volume_key(uint8_t address, uint8_t code);
static void settle_volume(void);
static void post_volume_presses(void);
static int take_new_press(struct volume_press *press);
static void ask_amplifier(void);
static uint8_t volume_address(enum volume_device device);
static enum volume_device volume_device_at(uint8_t address);
static int takes_turn_as_key(const struct cec_reply *reply);
static int send_volume_press(const struct cec_reply *press);
static void hear_volume_message(const struct cec_frame *frame);
static void hear_volume_refusal(const struct cec_frame *frame);
static void hear_amplifier(const struct cec_frame *frame);
static void set_amplifier(int on);
static void forget_volume(void);
static int post_key_pair(const struct cec_reply pair[CEC_KEY_PAIR]);
static int key_pair_fits(void);
static void add_to_outbox(const struct cec_reply *reply);
static unsigned outbox_room(void);
static unsigned key_frames_waiting(void);
static void handle_key_frame(const struct cec_frame *frame);
static void read_reply(const struct cec_frame *frame);

void tv_cec_start(void) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, start_thread, NULL)) return;
  pthread_detach(thread);
}

void tv_cec_copy_reply(enum ui_cec_reply *reply, char *name, size_t size) {
  pthread_mutex_lock(&reply_lock);
  *reply = cec_wanted() ? tv_power_report_reply(&power_report, monotonic_ms()) : UI_CEC_OFF;
  snprintf(name, size, "%s", osd_name);
  pthread_mutex_unlock(&reply_lock);
}

long tv_cec_down_seconds(void) {
  pthread_mutex_lock(&reply_lock);
  const int64_t since_ms = down_since_ms;
  pthread_mutex_unlock(&reply_lock);
  return since_ms ? (long)((monotonic_ms() - since_ms) / 1000) : 0;
}

void tv_cec_turn_off(enum tv_cec_off_moment moment) {
  if (!ready) return;
  const struct cec_tv_off_way way = chosen_tv_off_way();
  const enum tv_cec_off_moment way_moment = way.after_mute
    ? TV_CEC_OFF_AFTER_MUTE
    : TV_CEC_OFF_BEFORE_MUTE;
  if (moment != way_moment) return;
  printf("FREETVBOXD CEC TV_OFF WAY=%s\n", way.name);
  send_tv_off(way.frames);
  set_capabilities_sent(0);
}

int tv_cec_try_turn_off(const char *way_name, char *out, size_t size) {
  if (!ready) {
    snprintf(out, size, "CEC not ready\n");
    return -1;
  }
  const struct cec_tv_off_way *way = cec_tv_off_way_of_name(way_name);
  if (!way) {
    list_tv_off_ways(out, size);
    return -1;
  }
  pthread_t thread;
  if (pthread_create(&thread, NULL, try_turn_off_thread, (void *)way)) {
    snprintf(out, size, "Thread failed\n");
    return -1;
  }
  pthread_detach(thread);
  snprintf(out, size, "SENDING %s; TV power check in %d s\n", way->name, CEC_TV_OFF_CHECK_SECONDS);
  return 0;
}

void tv_cec_turn_on(void) {
  if (!ready) return;
  pthread_t thread;
  if (pthread_create(&thread, NULL, turn_on_thread, NULL)) return;
  pthread_detach(thread);
}

void tv_cec_ask_input(void) {
  if (!ready) return;
  ask_after("bedtime");
  const struct cec_reply question = cec_ask_active_source();
  post_replies(&question, 1);
}

int tv_cec_shows_box(void) {
  pthread_mutex_lock(&box_lock);
  const int shows = ready && cec_tv_shows_box(&box);
  pthread_mutex_unlock(&box_lock);
  return shows;
}

int tv_cec_tv_busy_elsewhere(void) {
  pthread_mutex_lock(&box_lock);
  const int other_input = box.route_heard && !box.active;
  const int busy = other_input || box.tv_power == CEC_TV_POWER_STANDBY;
  pthread_mutex_unlock(&box_lock);
  return busy;
}

unsigned tv_cec_change_volume(enum volume_order order) {
  const int asks = cec_wanted();
  const int box_first = volume_box_first(order);
  pthread_mutex_lock(&reply_lock);
  const unsigned press = asks
    ? tv_volume_press(&tv_volume, order, box_first, monotonic_ms())
    : tv_volume_press_box_only(&tv_volume, order, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  post_volume_presses();
  return press;
}

void tv_cec_let_box_change_volume(int can) {
  pthread_mutex_lock(&reply_lock);
  tv_volume_let_box(&tv_volume, can);
  pthread_mutex_unlock(&reply_lock);
}

void tv_cec_keep_volume_from_box(void) {
  pthread_mutex_lock(&reply_lock);
  tv_volume_keep_from_box(&tv_volume);
  pthread_mutex_unlock(&reply_lock);
}

enum volume_order tv_cec_take_box_volume(void) {
  settle_volume();
  pthread_mutex_lock(&reply_lock);
  const enum volume_order order = tv_volume_take_box_order(&tv_volume);
  pthread_mutex_unlock(&reply_lock);
  return order;
}

enum tv_volume_answer tv_cec_volume_answer(unsigned press) {
  settle_volume();
  pthread_mutex_lock(&reply_lock);
  const enum tv_volume_answer answer = tv_volume_answer(&tv_volume, press);
  pthread_mutex_unlock(&reply_lock);
  return answer;
}

enum tv_volume_answer tv_cec_newest_volume_answer(void) {
  pthread_mutex_lock(&reply_lock);
  const unsigned newest = tv_volume.last_id;
  const int refused = tv_volume_refused_lately(&tv_volume, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  return refused ? TV_VOLUME_REFUSED : tv_cec_volume_answer(newest);
}

enum tv_volume_answer tv_cec_await_volume_answer(unsigned press) {
  enum tv_volume_answer answer = tv_cec_volume_answer(press);
  while (answer == TV_VOLUME_WAITING) {
    usleep(CEC_ANSWER_LOOK_US);
    answer = tv_cec_volume_answer(press);
  }
  return answer;
}

void tv_cec_note_own_key(void) {
  if (!ready || !settings_tv_control()) return;
  struct cec_reply replies[CEC_REPLY_LIMIT];
  pthread_mutex_lock(&box_lock);
  const int was_active = box.active;
  const int count = cec_own_key_replies(&box, replies);
  note_active_change(was_active);
  pthread_mutex_unlock(&box_lock);
  if (count) printf("FREETVBOXD CEC ONE_TOUCH_PLAY\n");
  post_replies(replies, count);
}

void tv_cec_note_standby(enum standby_cause cause) {
  pthread_mutex_lock(&box_lock);
  box.awake = 0;
  tv_follow_enter_standby(&follow, cause, monotonic_ms());
  pthread_mutex_unlock(&box_lock);
  pthread_mutex_lock(&reply_lock);
  tv_ask_note_standby(&ask_plan, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  printf("FREETVBOXD CEC STANDBY CAUSE=%s\n", cause == STANDBY_CAUSE_TV_OFF ? "tv-off" : "box");
}

void tv_cec_note_awake(void) {
  pthread_mutex_lock(&box_lock);
  box.awake = 1;
  tv_follow_wake(&follow, monotonic_ms());
  pthread_mutex_unlock(&box_lock);
  doubt_standby_report("wake");
  pthread_mutex_lock(&reply_lock);
  tv_ask_note_awake(&ask_plan, monotonic_ms());
  tv_volume_keep_from_box(&tv_volume);
  pthread_mutex_unlock(&reply_lock);
}

void tv_cec_note_use(void) {
  pthread_mutex_lock(&box_lock);
  tv_follow_note_use(&follow);
  pthread_mutex_unlock(&box_lock);
  note_key_used("use");
}

int tv_cec_off_seconds_left(void) {
  pthread_mutex_lock(&box_lock);
  const int seconds = tv_follow_seconds_left(&follow, monotonic_ms());
  pthread_mutex_unlock(&box_lock);
  return seconds;
}

int tv_cec_take_off(void) {
  pthread_mutex_lock(&box_lock);
  const int wanted = tv_follow_take_off(&follow);
  pthread_mutex_unlock(&box_lock);
  return wanted;
}

void tv_cec_note_screensaver(void) {
  ask_after("screensaver");
}

void tv_cec_note_hotplug(void) {
  hotplug_noted = 1;
}

void tv_cec_answer_tv_wake(void) {
  if (!ready) return;
  pthread_t thread;
  if (pthread_create(&thread, NULL, answer_wake_thread, NULL)) return;
  pthread_detach(thread);
}

static void *start_thread(void *argument) {
  (void)argument;
  silence_bus(0);
  for (int first = 1;;) {
    while (!cec_wanted()) sleep(1);
    if (open_once_connected()) {
      run_control(first);
      first = 0;
    }
    go_quiet();
  }
  return NULL;
}

static int cec_wanted(void) {
  return settings_tv_control() || settings_tv_remote() || settings_follow_tv();
}

static void run_control(int first) {
  ready = 1;
  read_physical_address();
  if (first) load_active();
  claim_device();
  printf("FREETVBOXD CEC CALLBACK RC=%d\n", yhw_vout_setHdmiCecCallback(receive_message));
  pthread_t thread;
  if (first && !pthread_create(&thread, NULL, outbox_thread, NULL)) pthread_detach(thread);
  announce_device();
  if (first && !pthread_create(&thread, NULL, query_thread, NULL)) pthread_detach(thread);
  while (cec_wanted()) sleep(1);
}

static void go_quiet(void) {
  ready = 0;
  usleep(CEC_GAP_US);
  pthread_mutex_lock(&send_lock);
  silence_bus(1);
  pthread_mutex_unlock(&send_lock);
  forget_tv();
  printf("FREETVBOXD CEC QUIET\n");
}

static void silence_bus(int started) {
  void *cec = nexus_cec_handle();
  if (!cec) {
    if (started) yhw_vout_setHdmiCecDisable();
    return;
  }
  uint32_t settings[NEXUS_CEC_SETTINGS_WORDS] = {0};
  NEXUS_Cec_GetSettings(cec, settings);
  uint8_t *bytes = (uint8_t *)settings;
  if (!bytes[NEXUS_CEC_ENABLED_BYTE]) return;
  bytes[NEXUS_CEC_ENABLED_BYTE] = 0;
  bytes[NEXUS_CEC_POLLING_OFF_BYTE] = 0;
  bytes[NEXUS_CEC_LOGICAL_BYTE] = CEC_ADDRESS_UNKNOWN;
  const int rc = NEXUS_Cec_SetSettings(cec, settings);
  if (rc) printf("FREETVBOXD CEC QUIET_FAILED RC=%d\n", rc);
}

static void forget_volume(void) {
  pthread_mutex_lock(&reply_lock);
  tv_volume_forget(&tv_volume);
  const int amplifier_on = tv_volume.amplifier_on;
  pthread_mutex_unlock(&reply_lock);
  if (amplifier_on) ask_amplifier();
}

static void forget_tv(void) {
  forget_volume();
  pthread_mutex_lock(&box_lock);
  outbox_tail = outbox_head;
  box.route_heard = 0;
  box.capabilities_sent = 0;
  box.tv_power = CEC_TV_POWER_UNKNOWN;
  follow.power = CEC_TV_POWER_UNKNOWN;
  follow.input = TV_INPUT_UNKNOWN;
  tv_follow_note_use(&follow);
  pthread_mutex_unlock(&box_lock);
  pthread_mutex_lock(&reply_lock);
  power_report = (struct tv_power_report){0};
  ask_plan = (struct tv_ask_plan){.awake = ask_plan.awake};
  failed_sends = 0;
  osd_name[0] = 0;
  pthread_mutex_unlock(&reply_lock);
  note_control_down(0);
}

static int open_once_connected(void) {
  int failures = 0;
  for (;;) {
    hotplug_noted = 0;
    const int connected = display_seen_connected();
    const int64_t started_ms = monotonic_ms();
    const int rc = yhw_vout_setHdmiCecInit();
    const int opened = !rc || (connected && address_arrives());
    if (!rc || failures < CEC_OPEN_LOG_LIMIT) log_open(rc, failures, connected, started_ms);
    if (opened && rc) printf("FREETVBOXD CEC INIT ADDRESS_LATE\n");
    note_control_down(!opened && display_connected());
    if (opened) return 1;
    failures = wait_to_open_again(failures + 1);
    if (!cec_wanted()) return 0;
  }
}

static int address_arrives(void) {
  void *cec = nexus_cec_handle();
  if (!cec) {
    usleep(CEC_ADDRESS_WAIT_US);
    return address_taken(NULL);
  }
  for (int waited_us = 0; waited_us < CEC_ADDRESS_WAIT_US; waited_us += CEC_ADDRESS_STEP_US) {
    if (address_taken(cec)) return 1;
    usleep(CEC_ADDRESS_STEP_US);
  }
  return address_taken(cec);
}

static int address_taken(void *cec) {
  if (cec) return nexus_logical(cec) != CEC_ADDRESS_UNKNOWN;
  read_physical_address();
  pthread_mutex_lock(&box_lock);
  const uint8_t report[3] = {box.physical[0], box.physical[1], box.device_type};
  pthread_mutex_unlock(&box_lock);
  return !yhw_vout_sendHdmiCecMessage(CEC_ADDRESS_BROADCAST, CEC_REPORT_PHYSICAL_ADDRESS,
    sizeof report + 1, report);
}

static int wait_to_open_again(int failures) {
  int was_connected = display_connected();
  for (int waited = 0;; waited++) {
    const int connected = display_connected();
    if (hotplug_noted || connected != was_connected) failures = 0;
    hotplug_noted = 0;
    was_connected = connected;
    note_control_down(connected);
    const int due = connected && waited >= open_gap_seconds(failures);
    if (due || !cec_wanted()) return failures;
    sleep(1);
  }
}

static int open_gap_seconds(int failures) {
  int gap = CEC_OPEN_RETRY_SECONDS;
  for (int i = 1; i < failures && gap < CEC_OPEN_RETRY_LIMIT_SECONDS; i++) gap *= 2;
  return gap < CEC_OPEN_RETRY_LIMIT_SECONDS ? gap : CEC_OPEN_RETRY_LIMIT_SECONDS;
}

static void log_open(int rc, int failures, int connected, int64_t started_ms) {
  printf("FREETVBOXD CEC INIT RC=%d FAILED_BEFORE=%d CONNECTED=%d MS=%lld\n", rc, failures,
    connected, (long long)(monotonic_ms() - started_ms));
}

static void note_control_down(int down) {
  pthread_mutex_lock(&reply_lock);
  const int64_t since_ms = down_since_ms;
  if (!down) down_since_ms = 0;
  else if (!since_ms) down_since_ms = monotonic_ms();
  pthread_mutex_unlock(&reply_lock);
  if (!down && since_ms) {
    printf("FREETVBOXD CEC CONTROL_DOWN ENDED AFTER_S=%lld\n",
      (long long)((monotonic_ms() - since_ms) / 1000));
  }
  if (down && !since_ms) printf("FREETVBOXD CEC CONTROL_DOWN\n");
}

static void *turn_on_thread(void *argument) {
  (void)argument;
  if (!send_message("IMAGE_VIEW_ON", CEC_ADDRESS_TV, CEC_IMAGE_VIEW_ON, 1, NULL)) {
    ask_after("image-view-on");
  }
  usleep(CEC_GAP_US);
  send_message("TEXT_VIEW_ON", CEC_ADDRESS_TV, CEC_TEXT_VIEW_ON, 1, NULL);
  usleep(CEC_GAP_US);
  announce_active_source();
  usleep(CEC_GAP_US);
  send_capabilities_if_panasonic();
  return NULL;
}

static void *answer_wake_thread(void *argument) {
  (void)argument;
  announce_active_source();
  usleep(CEC_GAP_US);
  send_capabilities_if_panasonic();
  return NULL;
}

static void *outbox_thread(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&box_lock);
    while (outbox_head == outbox_tail && !active_unsaved) {
      pthread_cond_wait(&outbox_filled, &box_lock);
    }
    if (outbox_head == outbox_tail) {
      active_unsaved = 0;
      const int active = box.active;
      pthread_mutex_unlock(&box_lock);
      save_active(active);
      continue;
    }
    const struct cec_reply reply = outbox[outbox_tail];
    outbox_tail = (outbox_tail + 1) % CEC_OUTBOX_SIZE;
    pthread_mutex_unlock(&box_lock);
    if (takes_turn_as_key(&reply)) continue;
    send_reply(&reply);
  }
  return NULL;
}

static int takes_turn_as_key(const struct cec_reply *reply) {
  static int press_went_out;
  if (reply->opcode == CEC_USER_CONTROL_RELEASED) return !press_went_out;
  if (reply->opcode != CEC_USER_CONTROL_PRESSED) return 0;
  press_went_out = send_volume_press(reply);
  return 1;
}

static int send_volume_press(const struct cec_reply *press) {
  const enum volume_device device = volume_device_at(press->destination);
  pthread_mutex_lock(&reply_lock);
  const int due = tv_volume_note_sending(&tv_volume, device, press->operands[0], monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  if (!due) return 0;
  const int sent = !send_within(CEC_KEY_ATTEMPTS, press->name, press->destination, press->opcode,
    (int)press->operand_count + 1, press->operands);
  pthread_mutex_lock(&reply_lock);
  tv_volume_note_sent(&tv_volume, device, sent, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  if (!sent) printf("FREETVBOXD CEC VOLUME NO_ANSWER FROM=%x\n", press->destination);
  post_volume_presses();
  return sent;
}

static void *query_thread(void *argument) {
  (void)argument;
  sleep(CEC_FIRST_QUERY_SECONDS);
  for (;;) {
    query_tick();
    sleep(CEC_QUERY_TICK_SECONDS);
  }
  return NULL;
}

static void query_tick(void) {
  if (!ready) return;
  note_display_connection();
  if (power_query_due()) query_power();
  if (names_due()) query_names();
  follow_silent_tv();
}

static void follow_silent_tv(void) {
  const int enabled = settings_follow_tv();
  pthread_mutex_lock(&box_lock);
  const enum tv_follow_action action = tv_follow_silence(&follow, enabled, monotonic_ms());
  pthread_mutex_unlock(&box_lock);
  if (action == TV_FOLLOW_GO_TO_STANDBY) printf("FREETVBOXD CEC TV_SILENT\n");
  act_on_follow(action);
}

static void *try_turn_off_thread(void *argument) {
  const struct cec_tv_off_way *way = argument;
  printf("FREETVBOXD CEC TV_OFF_EXPERIMENT WAY=%s\n", way->name);
  send_tv_off(way->frames);
  sleep(CEC_TV_OFF_CHECK_SECONDS);
  check_power_now();
  return NULL;
}

static struct cec_tv_off_way chosen_tv_off_way(void) {
  char name[CEC_TV_OFF_NAME_LIMIT] = {0};
  if (!read_first_word(CEC_TV_OFF_FILE, name, sizeof name)) return cec_tv_off_default();
  const struct cec_tv_off_way *way = cec_tv_off_way_of_name(name);
  if (way) return *way;
  printf("FREETVBOXD CEC TV_OFF_UNKNOWN NAME=%s\n", name);
  return cec_tv_off_default();
}

static void list_tv_off_ways(char *out, size_t size) {
  size_t used = (size_t)snprintf(out, size, "Unknown variant. Use one of:");
  for (unsigned i = 0; i < cec_tv_off_way_count && used < size; i++) {
    used += (size_t)snprintf(out + used, size - used, " %s", cec_tv_off_ways[i].name);
  }
  if (used < size) snprintf(out + used, size - used, "\n");
}

static void send_tv_off(enum cec_tv_off_frames frames) {
  struct cec_reply replies[CEC_REPLY_LIMIT];
  pthread_mutex_lock(&box_lock);
  const int count = cec_tv_off_replies(frames, &box, replies);
  pthread_mutex_unlock(&box_lock);
  for (int i = 0; i < count; i++) {
    if (i) usleep(CEC_GAP_US);
    send_reply(&replies[i]);
  }
  if (frames != CEC_TV_OFF_INACTIVE_THEN_DIRECT) return;
  pthread_mutex_lock(&box_lock);
  const int was_active = box.active;
  box.active = 0;
  note_active_change(was_active);
  pthread_mutex_unlock(&box_lock);
  post_replies(NULL, 0);
}

static void note_display_connection(void) {
  const int connected = display_connected();
  const int hotplug = hotplug_noted;
  if (hotplug) hotplug_noted = 0;
  const int64_t now = monotonic_ms();
  pthread_mutex_lock(&reply_lock);
  const int was_connected = ask_plan.connected;
  if (hotplug) tv_ask_note_hotplug(&ask_plan, connected, now);
  else tv_ask_note_connection(&ask_plan, connected, now);
  pthread_mutex_unlock(&reply_lock);
  if (!connected) note_control_down(0);
  if (!hotplug && connected == was_connected) return;
  forget_volume();
  printf("FREETVBOXD CEC DISPLAY CONNECTED=%d HOTPLUG=%d\n", connected, hotplug);
}

static int display_seen_connected(void) {
  int connected = 0;
  int powered = 0;
  return !yhw_vout_getHdmiConnectStatus(&connected, &powered) && connected;
}

static int display_connected(void) {
  int connected = 0;
  int powered = 0;
  return yhw_vout_getHdmiConnectStatus(&connected, &powered) != 0 || connected;
}

static int power_query_due(void) {
  const int64_t now = monotonic_ms();
  const int follows = settings_follow_tv();
  pthread_mutex_lock(&reply_lock);
  const enum ui_cec_reply reply = tv_power_report_reply(&power_report, now);
  const int due = tv_ask_power_due(&ask_plan, reply, follows, now);
  pthread_mutex_unlock(&reply_lock);
  return due;
}

static unsigned names_due(void) {
  pthread_mutex_lock(&reply_lock);
  const unsigned due = tv_ask_names_due(&ask_plan, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  return due;
}

static int doubt_standby_report(const char *reason) {
  pthread_mutex_lock(&reply_lock);
  const int doubted = tv_power_report_doubt_standby(&power_report, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  if (doubted) printf("FREETVBOXD CEC STANDBY_REPORT_DOUBTED CAUSE=%s\n", reason);
  return doubted;
}

static void ask_after(const char *reason) {
  doubt_standby_report(reason);
  pthread_mutex_lock(&reply_lock);
  tv_ask_note_event(&ask_plan, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
}

static void note_key_used(const char *reason) {
  const int doubted = doubt_standby_report(reason);
  const int64_t now = monotonic_ms();
  pthread_mutex_lock(&reply_lock);
  tv_ask_note_key(&ask_plan, doubted, tv_power_report_reply(&power_report, now), now);
  pthread_mutex_unlock(&reply_lock);
}

static void check_power_now(void) {
  pthread_mutex_lock(&reply_lock);
  tv_ask_note_tv_sign(&ask_plan, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
}

static void ask_names_again(void) {
  pthread_mutex_lock(&reply_lock);
  tv_ask_names_again(&ask_plan);
  pthread_mutex_unlock(&reply_lock);
}

static void note_tv_message(const struct cec_frame *frame) {
  if (frame->source != CEC_ADDRESS_TV || !tells_of_wake(frame->opcode)) return;
  const int64_t now = monotonic_ms();
  pthread_mutex_lock(&reply_lock);
  tv_ask_note_tv_message(&ask_plan, tv_power_report_reply(&power_report, now), now);
  pthread_mutex_unlock(&reply_lock);
}

static int tells_of_wake(uint8_t opcode) {
  switch (opcode) {
  case CEC_FEATURE_ABORT:
  case CEC_STANDBY:
  case CEC_SET_OSD_NAME:
  case CEC_DEVICE_VENDOR_ID:
  case CEC_GIVE_POWER_STATUS:
  case CEC_REPORT_POWER_STATUS:
  case CEC_USER_CONTROL_PRESSED:
  case CEC_USER_CONTROL_RELEASED:
    return 0;
  default:
    return 1;
  }
}

static int read_physical_address(void) {
  uint8_t info[CEC_INFO_BYTES] = {0};
  const int info_rc = yhw_vout_getStbHdmiCecInfo(info);
  if (info_rc) {
    printf("FREETVBOXD CEC ADDRESS_FAILED RC=%d\n", info_rc);
    return 0;
  }
  pthread_mutex_lock(&box_lock);
  const int kept = address_usable(box.physical) && !address_usable(info);
  const int changed = !kept && (box.physical[0] != info[0] || box.physical[1] != info[1]);
  if (changed) memcpy(box.physical, info, sizeof box.physical);
  pthread_mutex_unlock(&box_lock);
  printf("FREETVBOXD CEC ADDRESS=%02x%02x%s\n", info[0], info[1], kept ? " KEPT_LAST" : "");
  return changed;
}

static int address_usable(const uint8_t physical[2]) {
  const int unset = !physical[0] && !physical[1];
  const int invalid = physical[0] == 0xff && physical[1] == 0xff;
  return !unset && !invalid;
}

static void load_active(void) {
  FILE *file = fopen(CEC_ACTIVE_FILE, "r");
  if (!file) return;
  const int active = fgetc(file) == '1';
  fclose(file);
  pthread_mutex_lock(&box_lock);
  box.active = active;
  pthread_mutex_unlock(&box_lock);
  printf("FREETVBOXD CEC ACTIVE=%d LOADED\n", active);
}

static void save_active(int active) {
  FILE *file = fopen(CEC_ACTIVE_TEMP_FILE, "w");
  if (!file) return;
  const int printed = fprintf(file, "%d\n", active) > 0;
  const int flushed = !fflush(file) && !fsync(fileno(file));
  const int closed = !fclose(file);
  if (printed && flushed && closed && !rename(CEC_ACTIVE_TEMP_FILE, CEC_ACTIVE_FILE)) return;
  unlink(CEC_ACTIVE_TEMP_FILE);
  printf("FREETVBOXD CEC ACTIVE_SAVE_FAILED\n");
}

static void note_active_change(int was_active) {
  if (box.active == was_active) return;
  printf("FREETVBOXD CEC ACTIVE=%d\n", box.active);
  active_unsaved = 1;
}

static void claim_device(void) {
  char name[CEC_DEVICE_NAME_LIMIT] = {0};
  const struct cec_claim claim = cec_claim_of_name(read_first_word(CEC_DEVICE_FILE, name,
    sizeof name));
  void *cec = nexus_cec_handle();
  const int keeps_polled = claim.logical == CEC_ADDRESS_UNKNOWN;
  const int rc = !cec ? -1 : keeps_polled ? 0 : set_nexus_claim(cec, claim);
  const uint8_t logical = cec ? nexus_logical(cec) : CEC_ADDRESS_UNKNOWN;
  const int claimed = rc == 0 && (keeps_polled || logical == claim.logical);
  pthread_mutex_lock(&box_lock);
  box.device_type = claimed ? claim.device_type : CEC_DEVICE_TYPE_TUNER;
  const uint8_t device_type = box.device_type;
  pthread_mutex_unlock(&box_lock);
  printf("FREETVBOXD CEC CLAIM NAME=%s TYPE=%x LOGICAL=%x RC=%d\n", name[0] ? name : "default",
    device_type, logical, rc);
}

static const char *read_first_word(const char *path, char *word, size_t size) {
  FILE *file = fopen(path, "r");
  if (!file) return NULL;
  const int read = fgets(word, (int)size, file) != NULL;
  fclose(file);
  if (!read) return NULL;
  word[strcspn(word, " \t\r\n")] = 0;
  return word;
}

static void *nexus_cec_handle(void) {
  static uint8_t configuration[NEXUS_CONFIGURATION_BYTES] __attribute__((aligned(8)));
  if (!maker_can(MAKER_TV_NAME)) return NULL;
  NEXUS_Platform_GetConfiguration(configuration);
  void *cec = NULL;
  memcpy(&cec, configuration + NEXUS_CONFIGURATION_CEC_OFFSET, sizeof cec);
  return nexus_size_fits(NEXUS_SIZE_CEC, cec) ? cec : NULL;
}

static int set_nexus_claim(void *cec, struct cec_claim claim) {
  uint32_t settings[NEXUS_CEC_SETTINGS_WORDS] = {0};
  NEXUS_Cec_GetSettings(cec, settings);
  uint8_t *bytes = (uint8_t *)settings;
  bytes[NEXUS_CEC_POLLING_OFF_BYTE] = 1;
  bytes[NEXUS_CEC_LOGICAL_BYTE] = claim.logical;
  settings[NEXUS_CEC_DEVICE_TYPE_WORD] = claim.device_type;
  return NEXUS_Cec_SetSettings(cec, settings);
}

static uint8_t nexus_logical(void *cec) {
  uint32_t status[NEXUS_CEC_STATUS_WORDS] = {0};
  if (NEXUS_Cec_GetStatus(cec, status)) return CEC_ADDRESS_UNKNOWN;
  const uint8_t logical = ((const uint8_t *)status)[NEXUS_CEC_STATUS_LOGICAL_BYTE];
  return logical <= CEC_ADDRESS_BROADCAST ? logical : CEC_ADDRESS_UNKNOWN;
}

static void announce_device(void) {
  pthread_mutex_lock(&box_lock);
  const struct cec_reply report = {"REPORT_PHYSICAL_ADDRESS", CEC_ADDRESS_BROADCAST,
    CEC_REPORT_PHYSICAL_ADDRESS, {box.physical[0], box.physical[1], box.device_type}, 3};
  pthread_mutex_unlock(&box_lock);
  post_replies(&report, 1);
}

static void announce_active_source(void) {
  read_physical_address();
  pthread_mutex_lock(&box_lock);
  const uint8_t address[2] = {box.physical[0], box.physical[1]};
  pthread_mutex_unlock(&box_lock);
  if (send_message("ACTIVE_SOURCE", CEC_ADDRESS_BROADCAST, CEC_ACTIVE_SOURCE, 3, address)) return;
  pthread_mutex_lock(&box_lock);
  const int was_active = box.active;
  box.active = 1;
  box.route_heard = 1;
  note_active_change(was_active);
  pthread_mutex_unlock(&box_lock);
  const struct cec_reply menu = cec_menu_activated();
  post_replies(&menu, 1);
}

static int send_message(const char *name, int destination, int opcode, int length,
  const uint8_t *operands) {
  return send_within(TV_ASK_SEND_ATTEMPTS, name, destination, opcode, length, operands);
}

static int send_within(int attempts, const char *name, int destination, int opcode, int length,
  const uint8_t *operands) {
  int rc = -1;
  for (int attempt = 1; attempt <= attempts; attempt++) {
    pthread_mutex_lock(&send_lock);
    if (!ready) {
      pthread_mutex_unlock(&send_lock);
      return -1;
    }
    rc = yhw_vout_sendHdmiCecMessage(destination, opcode, length, operands);
    pthread_mutex_unlock(&send_lock);
    log_sent(name, destination, opcode, length, operands, attempt, rc);
    if (rc == 0) break;
    usleep(CEC_RETRY_US);
  }
  if (destination != CEC_ADDRESS_AMPLIFIER) count_send(rc);
  return rc;
}

static void count_send(int rc) {
  pthread_mutex_lock(&reply_lock);
  failed_sends = rc ? failed_sends + 1 : 0;
  const int stuck = ask_plan.connected && failed_sends >= CEC_FAILED_SENDS_LIMIT;
  pthread_mutex_unlock(&reply_lock);
  if (!rc || stuck) note_control_down(stuck);
}

static void free_stuck_sends(void) {
  pthread_mutex_lock(&reply_lock);
  const int stuck = ask_plan.connected && failed_sends >= CEC_FAILED_SENDS_LIMIT;
  pthread_mutex_unlock(&reply_lock);
  if (!stuck) return;
  read_physical_address();
  announce_device();
}

static void send_reply(const struct cec_reply *reply) {
  const int to_amplifier = reply->destination == CEC_ADDRESS_AMPLIFIER;
  pthread_mutex_lock(&reply_lock);
  const int can_be_absent = to_amplifier && !tv_volume.amplifier_on;
  pthread_mutex_unlock(&reply_lock);
  const int rc = send_within(can_be_absent ? 1 : TV_ASK_SEND_ATTEMPTS, reply->name,
    reply->destination, reply->opcode, (int)reply->operand_count + 1, reply->operands);
  if (rc && to_amplifier) set_amplifier(0);
  if (rc == 0 && reply->opcode == CEC_VENDOR_COMMAND) set_capabilities_sent(1);
}

static void send_capabilities_if_panasonic(void) {
  pthread_mutex_lock(&box_lock);
  const int wanted = box.tv_panasonic && !box.capabilities_sent;
  pthread_mutex_unlock(&box_lock);
  if (!wanted) return;
  const struct cec_reply capabilities = cec_panasonic_capabilities();
  send_reply(&capabilities);
}

static void set_capabilities_sent(int sent) {
  pthread_mutex_lock(&box_lock);
  box.capabilities_sent = sent;
  pthread_mutex_unlock(&box_lock);
}

static void log_sent(const char *name, int destination, int opcode, int length,
  const uint8_t *operands, int attempt, int rc) {
  const int key_frame = opcode == CEC_USER_CONTROL_PRESSED;
  const int shown = operands && !key_frame && length > 1 ? length - 1 : 0;
  char bytes[CEC_MESSAGE_LIMIT * 3 + 1] = {0};
  for (int i = 0; i < shown && i < CEC_MESSAGE_LIMIT; i++) {
    sprintf(bytes + i * 3, "%02x ", operands[i]);
  }
  printf("FREETVBOXD CEC SENT %s DST=%x OPCODE=%02x OPERANDS=%sATTEMPT=%d RC=%d\n", name,
    destination, opcode, bytes, attempt, rc);
}

static void query_power(void) {
  const int64_t now = monotonic_ms();
  pthread_mutex_lock(&reply_lock);
  const int attempts = tv_ask_power_attempts(&ask_plan);
  tv_power_report_ask(&power_report, now);
  tv_ask_note_power_asked(&ask_plan, now);
  pthread_mutex_unlock(&reply_lock);
  const int rc = send_within(attempts, "GIVE_POWER_STATUS", CEC_ADDRESS_TV,
    CEC_GIVE_POWER_STATUS, 1, NULL);
  pthread_mutex_lock(&reply_lock);
  tv_ask_note_power_sent(&ask_plan, rc == 0);
  pthread_mutex_unlock(&reply_lock);
  pthread_mutex_lock(&box_lock);
  tv_follow_note_asked(&follow, rc == 0, monotonic_ms());
  pthread_mutex_unlock(&box_lock);
  if (rc) free_stuck_sends();
}

static void query_names(void) {
  if (read_physical_address()) announce_device();
  const int64_t now = monotonic_ms();
  pthread_mutex_lock(&reply_lock);
  const unsigned due = tv_ask_names_due(&ask_plan, now);
  tv_ask_note_names_asked(&ask_plan, now);
  pthread_mutex_unlock(&reply_lock);
  if (due & TV_NAME_OSD) {
    usleep(CEC_GAP_US);
    send_message("GIVE_OSD_NAME", CEC_ADDRESS_TV, CEC_GIVE_OSD_NAME, 1, NULL);
  }
  if (!(due & TV_NAME_VENDOR)) return;
  usleep(CEC_GAP_US);
  send_message("GIVE_VENDOR_ID", CEC_ADDRESS_TV, CEC_GIVE_DEVICE_VENDOR_ID, 1, NULL);
}

static void receive_message(const uint8_t *buffer, unsigned length, const uint8_t *physical,
  uint8_t logical) {
  (void)physical;
  if (!buffer || length == 0) return;
  const uint8_t *addresses = buffer - CEC_ADDRESS_BYTES_BEFORE_OPCODE;
  struct cec_frame frame;
  if (!cec_frame_read(buffer, length, addresses, logical, &frame)) {
    printf("FREETVBOXD CEC IGNORED_OWN OPCODE=%02x\n", buffer[0]);
    return;
  }
  log_frame(&frame);
  read_reply(&frame);
  hear_volume_message(&frame);
  answer_frame(&frame, logical);
  handle_key_frame(&frame);
}

static void log_frame(const struct cec_frame *frame) {
  const int key_frame = frame->opcode == CEC_USER_CONTROL_PRESSED ||
    frame->opcode == CEC_USER_CONTROL_RELEASED;
  const unsigned shown = key_frame ? 0 : frame->operand_count;
  char bytes[CEC_MESSAGE_LIMIT * 3 + 1] = {0};
  for (unsigned i = 0; i < shown; i++) sprintf(bytes + i * 3, "%02x ", frame->operands[i]);
  printf("FREETVBOXD CEC RECEIVED SRC=%x DST=%x OPCODE=%02x OPERANDS=%s\n", frame->source,
    frame->destination, frame->opcode, bytes);
}

static void answer_frame(const struct cec_frame *frame, uint8_t logical) {
  struct cec_reply replies[CEC_REPLY_LIMIT];
  pthread_mutex_lock(&box_lock);
  box.logical = logical;
  const int was_active = box.active;
  const int was_panasonic = box.tv_panasonic;
  cec_follow_route(&box, frame);
  cec_follow_tv(&box, frame);
  if (box.tv_panasonic != was_panasonic) {
    printf("FREETVBOXD CEC TV_PANASONIC=%d\n", box.tv_panasonic);
  }
  note_active_change(was_active);
  const int count = cec_replies(&box, frame, replies);
  const enum cec_tv_power power_before = follow.power;
  const enum tv_input input_before = follow.input;
  const enum tv_follow_action action = tv_follow_frame(&follow, frame, box.physical,
    settings_follow_tv(), monotonic_ms());
  if (follow.power != power_before || follow.input != input_before) {
    log_follow_change(follow.power, follow.input);
  }
  const int tv_turned_on = follow.power == CEC_TV_POWER_ON && power_before != CEC_TV_POWER_ON;
  pthread_mutex_unlock(&box_lock);
  const int told_unasked = frame->opcode != CEC_REPORT_POWER_STATUS;
  if (tv_turned_on && told_unasked) {
    doubt_standby_report("tv-on");
    check_power_now();
  }
  if (tv_turned_on) ask_names_again();
  if (!tv_turned_on) note_tv_message(frame);
  post_replies(replies, count);
  act_on_follow(action);
}

static void act_on_follow(enum tv_follow_action action) {
  if (action == TV_FOLLOW_CHECK_POWER) {
    printf("FREETVBOXD CEC TV_STANDBY_FRAME CHECKING_POWER\n");
    check_power_now();
  }
  if (action == TV_FOLLOW_GO_TO_STANDBY) {
    printf("FREETVBOXD CEC TV_TURNED_OFF FOLLOWING\n");
    display_request_tv_off_standby();
  }
  if (action == TV_FOLLOW_WAKE) {
    printf("FREETVBOXD CEC TV_CHOSE_FREETVBOX WAKING\n");
    display_request_tv_wake();
  }
}

static void log_follow_change(enum cec_tv_power power, enum tv_input input) {
  static const char *const powers[] = {"unknown", "on", "standby"};
  printf("FREETVBOXD CEC TV_STATE POWER=%s INPUT=%s\n", powers[power],
    tv_follow_input_name(input));
}

static void post_replies(const struct cec_reply *replies, int count) {
  pthread_mutex_lock(&box_lock);
  for (int i = 0; i < count; i++) {
    if (!outbox_room()) {
      printf("FREETVBOXD CEC OUTBOX_FULL DROPPED=%s\n", replies[i].name);
      break;
    }
    add_to_outbox(&replies[i]);
  }
  if (count || active_unsaved) pthread_cond_signal(&outbox_filled);
  pthread_mutex_unlock(&box_lock);
}

static int post_volume_key(uint8_t address, uint8_t code) {
  const struct cec_reply press[CEC_KEY_PAIR] = {
    {"USER_CONTROL_PRESSED", address, CEC_USER_CONTROL_PRESSED, {code}, 1},
    {"USER_CONTROL_RELEASED", address, CEC_USER_CONTROL_RELEASED, {0}, 0},
  };
  return post_key_pair(press);
}

static int post_key_pair(const struct cec_reply pair[CEC_KEY_PAIR]) {
  pthread_mutex_lock(&box_lock);
  const int fits = key_pair_fits();
  for (int i = 0; fits && i < CEC_KEY_PAIR; i++) add_to_outbox(&pair[i]);
  if (fits) pthread_cond_signal(&outbox_filled);
  pthread_mutex_unlock(&box_lock);
  if (!fits) printf("FREETVBOXD CEC KEY_NOT_QUEUED\n");
  return fits;
}

static int key_pair_fits(void) {
  return outbox_room() >= CEC_KEY_PAIR &&
    key_frames_waiting() + CEC_KEY_PAIR <= CEC_KEY_FRAME_LIMIT;
}

static void add_to_outbox(const struct cec_reply *reply) {
  outbox[outbox_head] = *reply;
  outbox_head = (outbox_head + 1) % CEC_OUTBOX_SIZE;
}

static unsigned outbox_room(void) {
  return (outbox_tail + CEC_OUTBOX_SIZE - outbox_head - 1) % CEC_OUTBOX_SIZE;
}

static unsigned key_frames_waiting(void) {
  unsigned waiting = 0;
  for (unsigned at = outbox_tail; at != outbox_head; at = (at + 1) % CEC_OUTBOX_SIZE) {
    waiting += outbox[at].opcode == CEC_USER_CONTROL_PRESSED ||
      outbox[at].opcode == CEC_USER_CONTROL_RELEASED;
  }
  return waiting;
}

static void handle_key_frame(const struct cec_frame *frame) {
  if (frame->opcode == CEC_USER_CONTROL_RELEASED) {
    if (settings_tv_remote()) remote_push_tv_release(hold.key);
    cec_hold_release(&hold);
    return;
  }
  if (frame->opcode != CEC_USER_CONTROL_PRESSED || frame->operand_count < 1) return;
  note_key_used("tv-key");
  const uint8_t code = frame->operands[0];
  const int64_t now = monotonic_ms();
  const enum ui_key key = cec_hold_press(&hold, code, now);
  const int first_press = hold.pressed_ms == now;
  if (first_press && key == UI_KEY_NONE) printf("FREETVBOXD CEC KEY UNKNOWN CODE=%02x\n", code);
  else if (first_press) {
    const char *use = settings_tv_remote() ? "USED" : "SETTING_OFF";
    printf("FREETVBOXD CEC KEY %s %s\n", bt_keymap_log_name(key), use);
  }
  if (!settings_tv_remote()) return;
  if (key != UI_KEY_NONE) remote_push_tv_key(key, !first_press);
  else remote_push_tv_still_down(hold.key);
}

static void hear_volume_message(const struct cec_frame *frame) {
  if (frame->source == CEC_ADDRESS_AMPLIFIER) hear_amplifier(frame);
  const int from_device = frame->source == CEC_ADDRESS_TV ||
    frame->source == CEC_ADDRESS_AMPLIFIER;
  const int refuses = from_device && frame->opcode == CEC_FEATURE_ABORT &&
    frame->operand_count >= 1;
  const int of_press = refuses && frame->operands[0] == CEC_USER_CONTROL_PRESSED;
  const int of_release = refuses && frame->operands[0] == CEC_USER_CONTROL_RELEASED &&
    frame->operand_count >= 2 && frame->operands[1] == CEC_ABORT_UNRECOGNISED;
  if (of_press || of_release) hear_volume_refusal(frame);
}

static void hear_volume_refusal(const struct cec_frame *frame) {
  const enum volume_device device = volume_device_at(frame->source);
  const int of_release = frame->operands[0] == CEC_USER_CONTROL_RELEASED;
  pthread_mutex_lock(&reply_lock);
  const int refused = of_release
    ? tv_volume_note_release_refusal(&tv_volume, device, monotonic_ms())
    : tv_volume_note_refusal(&tv_volume, device, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  if (!refused) return;
  printf("FREETVBOXD CEC VOLUME REFUSED FROM=%x OPCODE=%02x REASON=%d\n", frame->source,
    frame->operands[0], frame->operand_count >= 2 ? frame->operands[1] : -1);
  post_volume_presses();
}

static void hear_amplifier(const struct cec_frame *frame) {
  const int tells_mode = frame->operand_count >= 1 &&
    (frame->opcode == CEC_SET_SYSTEM_AUDIO_MODE || frame->opcode == CEC_SYSTEM_AUDIO_MODE_STATUS);
  if (tells_mode) set_amplifier(frame->operands[0] == 1);
  if (frame->opcode == CEC_STANDBY) set_amplifier(0);
}

static void set_amplifier(int on) {
  pthread_mutex_lock(&reply_lock);
  const int was_on = tv_volume.amplifier_on;
  tv_volume_note_amplifier(&tv_volume, on);
  pthread_mutex_unlock(&reply_lock);
  if (on != was_on) printf("FREETVBOXD CEC VOLUME AMPLIFIER=%d\n", on);
}

static void settle_volume(void) {
  pthread_mutex_lock(&reply_lock);
  tv_volume_pass_time(&tv_volume, monotonic_ms());
  pthread_mutex_unlock(&reply_lock);
  post_volume_presses();
}

static void post_volume_presses(void) {
  struct volume_press press;
  while (take_new_press(&press)) {
    const int reachable = ready;
    if (reachable && post_volume_key(volume_address(press.device), tv_volume_code(press.order))) {
      continue;
    }
    pthread_mutex_lock(&reply_lock);
    if (reachable) tv_volume_note_no_room(&tv_volume, press.id);
    else tv_volume_note_unreachable(&tv_volume, press.id, monotonic_ms());
    pthread_mutex_unlock(&reply_lock);
  }
  pthread_mutex_lock(&reply_lock);
  const int asks = tv_volume_take_amplifier_question(&tv_volume);
  pthread_mutex_unlock(&reply_lock);
  if (asks) ask_amplifier();
}

static int take_new_press(struct volume_press *press) {
  pthread_mutex_lock(&reply_lock);
  const int found = tv_volume_take_new(&tv_volume, press);
  pthread_mutex_unlock(&reply_lock);
  return found;
}

static void ask_amplifier(void) {
  const struct cec_reply question = {"GIVE_SYSTEM_AUDIO_MODE_STATUS", CEC_ADDRESS_AMPLIFIER,
    CEC_GIVE_SYSTEM_AUDIO_MODE_STATUS, {0}, 0};
  if (ready) post_replies(&question, 1);
}

static enum volume_device volume_device_at(uint8_t address) {
  return address == CEC_ADDRESS_AMPLIFIER ? VOLUME_DEVICE_AMPLIFIER : VOLUME_DEVICE_TV;
}

static uint8_t volume_address(enum volume_device device) {
  return device == VOLUME_DEVICE_AMPLIFIER ? CEC_ADDRESS_AMPLIFIER : CEC_ADDRESS_TV;
}

static void read_reply(const struct cec_frame *frame) {
  pthread_mutex_lock(&reply_lock);
  if (frame->opcode == CEC_REPORT_POWER_STATUS && frame->operand_count >= 1) {
    const int64_t now = monotonic_ms();
    tv_power_report_hear(&power_report, frame->operands[0], now);
    if (tv_power_report_reply(&power_report, now) == UI_CEC_TV_ON) tv_ask_note_tv_on(&ask_plan);
  }
  note_name_answers(frame);
  if (frame->opcode == CEC_SET_OSD_NAME && frame->operand_count >= 1) {
    const unsigned name_length = frame->operand_count < CEC_NAME_LIMIT
      ? frame->operand_count
      : CEC_NAME_LIMIT;
    for (unsigned i = 0; i < name_length; i++) {
      const uint8_t letter = frame->operands[i];
      const int plain = letter >= ' ' && letter < 0x7f && letter != '"' && letter != '\\';
      osd_name[i] = plain ? (char)letter : ' ';
    }
    osd_name[name_length] = 0;
  }
  pthread_mutex_unlock(&reply_lock);
}

static void note_name_answers(const struct cec_frame *frame) {
  if (frame->source != CEC_ADDRESS_TV) return;
  if (frame->opcode == CEC_SET_OSD_NAME) tv_ask_note_name_answered(&ask_plan, TV_NAME_OSD);
  if (frame->opcode == CEC_DEVICE_VENDOR_ID) {
    tv_ask_note_name_answered(&ask_plan, TV_NAME_VENDOR);
  }
  const int refused = frame->opcode == CEC_FEATURE_ABORT && frame->operand_count >= 1 &&
    (frame->operand_count < 2 || frame->operands[1] != CEC_ABORT_WRONG_MODE);
  if (!refused) return;
  if (frame->operands[0] == CEC_GIVE_OSD_NAME) tv_ask_note_name_answered(&ask_plan, TV_NAME_OSD);
  if (frame->operands[0] == CEC_GIVE_DEVICE_VENDOR_ID) {
    tv_ask_note_name_answered(&ask_plan, TV_NAME_VENDOR);
  }
}
