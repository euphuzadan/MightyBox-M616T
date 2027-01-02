#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define sleep(seconds) pretend_sleep_ms((int64_t)(seconds) * 1000)
#include "tv_cec.c"
#undef sleep

#define SECOND_MS INT64_C(1000)
#define MINUTE_MS (60 * SECOND_MS)
#define VENDOR_CONNECT_TRIES 10
#define VENDOR_CONNECT_STEP_US 400
#define VENDOR_WAIT_TRIES 10
#define VENDOR_WAIT_STEP_US 5000
#define VENDOR_FAILED -100
#define SEARCHED_ADDRESS 0x3
#define CLAIMED_ADDRESS 0x8
#define NO_ADDRESS 0xff
#define FIRST_OUTPUT 0x30
#define SECOND_OUTPUT 0x20
#define NEVER_MS (INT64_C(1) << 40)
#define FAST_SEARCH_MS 20
#define SLOW_SEARCH_MS 130

struct vendor {
  int connected;
  int names_missing;
  int stuck;
  int64_t search_ms;
  int64_t found_ms;
  uint8_t address;
  uint8_t output;
  int enabled;
  int ready_byte;
  int polling_off;
  int searches;
  int inits;
  int frames;
  int wake_frames;
  int address_reports;
  uint8_t reported[2];
  cec_received_fn callback;
};

static struct vendor vendor;
static int settings_on = 1;
static int remote_only;
static int failures;

static void test_slow_search(void);
static void test_slow_search_without_names(void);
static void test_tv_later_than_the_box(void);
static void test_bus_held_for_a_long_time(void);
static void test_hotplug_ends_a_long_gap(void);
static void test_cable_moved(void);
static void test_stuck_frame(void);
static void test_no_wake_in_standby(void);
static void test_quiet_without_a_tv(void);
static void test_settings_off_from_the_start(void);
static void test_settings_off_later(void);
static void test_settings_off_without_names(void);
static void test_settings_off_in_a_gap(void);
static void test_settings_on_again(void);
static void test_one_setting_is_enough(void);
static void test_tv_on_another_input(void);
static void hear(uint8_t source, uint8_t destination, const uint8_t *bytes, unsigned length);
static void begin(struct vendor wanted);
static void run_search(void);
static int64_t ms_until_ready(int64_t limit_ms);
static void expect(int condition, const char *test, const char *what);

int main(int count, char **words) {
  static void (*const tests[])(void) = {
    test_slow_search, test_slow_search_without_names, test_tv_later_than_the_box,
    test_bus_held_for_a_long_time, test_hotplug_ends_a_long_gap, test_cable_moved,
    test_stuck_frame, test_no_wake_in_standby, test_quiet_without_a_tv,
    test_settings_off_from_the_start, test_settings_off_later, test_settings_off_without_names,
    test_settings_off_in_a_gap, test_settings_on_again, test_one_setting_is_enough,
    test_tv_on_another_input,
  };
  const int test_count = (int)(sizeof tests / sizeof tests[0]);
  if (count > 1) {
    pretend_time_begin();
    tests[atoi(words[1])]();
    printf("FINISHED\n");
    fflush(stdout);
    _exit(failures != 0);
  }
  for (int i = 0; i < test_count; i++) {
    char command[512];
    snprintf(command, sizeof command, "%s %d | grep -v '^FREETVBOXD' ; true", words[0], i);
    FILE *run = popen(command, "r");
    char line[256];
    int finished = 0;
    while (run && fgets(line, sizeof line, run)) {
      if (!strncmp(line, "FINISHED", 8)) finished = 1;
      else {
        fputs(line, stdout);
        failures++;
      }
    }
    if (run) pclose(run);
    if (finished) continue;
    printf("FAIL test %d did not finish\n", i);
    failures++;
  }
  if (failures) return 1;
  printf("tv_cec_open_test: all passed\n");
  return 0;
}

static void test_slow_search(void) {
  const char *test = "address found after the vendor's wait";
  begin((struct vendor){.connected = 1, .search_ms = SLOW_SEARCH_MS, .output = FIRST_OUTPUT});
  expect(ms_until_ready(MINUTE_MS) < 5 * SECOND_MS, test, "works within 5 seconds");
  pretend_sleep_ms(SECOND_MS);
  expect(vendor.inits == 1, test, "the search is not started again");
  expect(vendor.callback == receive_message, test, "messages of the TV arrive");
  expect(vendor.address == CLAIMED_ADDRESS, test, "the box has its own address");
  expect(vendor.address_reports && vendor.reported[0] == FIRST_OUTPUT, test, "HDMI input told");
  pretend_sleep_ms(MINUTE_MS);
  expect(!tv_cec_down_seconds(), test, "not shown as down");
  expect(vendor.frames > vendor.address_reports, test, "the TV is asked");
}

static void test_slow_search_without_names(void) {
  const char *test = "late address without the maker's names";
  begin((struct vendor){.connected = 1, .names_missing = 1, .search_ms = SLOW_SEARCH_MS,
    .output = FIRST_OUTPUT});
  expect(ms_until_ready(MINUTE_MS) < 5 * SECOND_MS, test, "works within 5 seconds");
  expect(vendor.inits == 1, test, "the search is not started again");
}

static void test_tv_later_than_the_box(void) {
  const char *test = "TV later than the box";
  begin((struct vendor){.search_ms = SLOW_SEARCH_MS, .output = FIRST_OUTPUT});
  expect(ms_until_ready(20 * MINUTE_MS) == NEVER_MS, test, "waits for the TV");
  expect(!tv_cec_down_seconds(), test, "no TV is not a fault");
  vendor.connected = 1;
  tv_cec_note_hotplug();
  expect(ms_until_ready(MINUTE_MS) < 10 * SECOND_MS, test, "works within 10 seconds");
}

static void test_bus_held_for_a_long_time(void) {
  const char *test = "no address for a long time";
  begin((struct vendor){.connected = 1, .search_ms = NEVER_MS, .output = FIRST_OUTPUT});
  expect(ms_until_ready(60 * MINUTE_MS) == NEVER_MS, test, "not ready");
  expect(vendor.inits > 10 && vendor.inits < 70, test, "one start a minute at most");
  expect(vendor.frames == 0, test, "no message goes out");
  const long down = tv_cec_down_seconds();
  expect(down > 59 * 60 && down <= 60 * 60, test, "the time down is known");
  vendor.search_ms = SLOW_SEARCH_MS;
  expect(ms_until_ready(5 * MINUTE_MS) < 65 * SECOND_MS, test, "works at the next start");
  expect(!tv_cec_down_seconds(), test, "not shown as down after that");
}

static void test_hotplug_ends_a_long_gap(void) {
  const char *test = "TV turned off and on in a long gap";
  begin((struct vendor){.connected = 1, .search_ms = NEVER_MS, .output = FIRST_OUTPUT});
  ms_until_ready(30 * MINUTE_MS);
  vendor.search_ms = SLOW_SEARCH_MS;
  vendor.output = SECOND_OUTPUT;
  tv_cec_note_hotplug();
  expect(ms_until_ready(5 * MINUTE_MS) < 10 * SECOND_MS, test, "works within 10 seconds");
  pretend_sleep_ms(SECOND_MS);
  expect(vendor.reported[0] == SECOND_OUTPUT, test, "the new HDMI input is told");
}

static void test_cable_moved(void) {
  const char *test = "cable moved";
  begin((struct vendor){.connected = 1, .search_ms = FAST_SEARCH_MS, .output = FIRST_OUTPUT});
  ms_until_ready(MINUTE_MS);
  pretend_sleep_ms(5 * MINUTE_MS);
  vendor.connected = 0;
  tv_cec_note_hotplug();
  pretend_sleep_ms(3 * SECOND_MS);
  vendor.connected = 1;
  vendor.output = SECOND_OUTPUT;
  tv_cec_note_hotplug();
  pretend_sleep_ms(10 * SECOND_MS);
  expect(vendor.reported[0] == SECOND_OUTPUT, test, "the new HDMI input is told");
  expect(vendor.inits == 1, test, "no new start");
}

static void test_stuck_frame(void) {
  const char *test = "a message that never ends";
  begin((struct vendor){.connected = 1, .search_ms = FAST_SEARCH_MS, .output = FIRST_OUTPUT});
  ms_until_ready(MINUTE_MS);
  pretend_sleep_ms(MINUTE_MS);
  vendor.stuck = 1;
  pretend_sleep_ms(10 * MINUTE_MS);
  expect(!vendor.stuck, test, "messages go out again");
  expect(!tv_cec_down_seconds(), test, "not shown as down after that");
}

static void test_no_wake_in_standby(void) {
  const char *test = "standby";
  tv_cec_note_standby(STANDBY_CAUSE_BOX);
  begin((struct vendor){.connected = 1, .search_ms = NEVER_MS, .output = FIRST_OUTPUT});
  ms_until_ready(30 * MINUTE_MS);
  vendor.search_ms = SLOW_SEARCH_MS;
  expect(ms_until_ready(5 * MINUTE_MS) < NEVER_MS, test, "works again");
  pretend_sleep_ms(30 * MINUTE_MS);
  expect(vendor.wake_frames == 0, test, "nothing turns the TV on");
}

static void test_quiet_without_a_tv(void) {
  const char *test = "no TV";
  begin((struct vendor){.search_ms = SLOW_SEARCH_MS, .output = FIRST_OUTPUT});
  ms_until_ready(12 * 60 * MINUTE_MS);
  expect(vendor.inits == 1, test, "one start only");
  expect(vendor.frames == 0, test, "no message goes out");
}

static void test_settings_off_from_the_start(void) {
  const char *test = "all three settings off from the start";
  settings_on = 0;
  begin((struct vendor){.connected = 1, .search_ms = SLOW_SEARCH_MS, .output = FIRST_OUTPUT});
  pretend_sleep_ms(12 * 60 * MINUTE_MS);
  expect(vendor.inits == 0, test, "HDMI control does not start");
  expect(!vendor.enabled && vendor.address == NO_ADDRESS, test, "no address");
  expect(vendor.frames == 0, test, "no message goes out");
  enum ui_cec_reply reply = UI_CEC_NOT_CHECKED;
  char name[32];
  tv_cec_copy_reply(&reply, name, sizeof name);
  expect(reply == UI_CEC_OFF, test, "Status says that it is off");
}

static void test_settings_off_later(void) {
  const char *test = "all three settings turned off later";
  begin((struct vendor){.connected = 1, .search_ms = FAST_SEARCH_MS, .output = FIRST_OUTPUT});
  ms_until_ready(MINUTE_MS);
  pretend_sleep_ms(5 * MINUTE_MS);
  settings_on = 0;
  pretend_sleep_ms(2 * SECOND_MS);
  expect(!vendor.enabled, test, "the maker's library is off");
  const int frames = vendor.frames;
  const uint8_t asks_power[] = {CEC_GIVE_POWER_STATUS};
  const uint8_t asks_source[] = {CEC_REQUEST_ACTIVE_SOURCE};
  hear(0, CLAIMED_ADDRESS, asks_power, sizeof asks_power);
  hear(0, CEC_ADDRESS_BROADCAST, asks_source, sizeof asks_source);
  tv_cec_turn_on();
  tv_cec_turn_off(TV_CEC_OFF_BEFORE_MUTE);
  tv_cec_note_own_key();
  tv_cec_ask_input();
  tv_cec_change_volume(VOLUME_ORDER_UP);
  tv_cec_note_hotplug();
  tv_cec_note_standby(STANDBY_CAUSE_BOX);
  pretend_sleep_ms(6 * 60 * MINUTE_MS);
  tv_cec_note_awake();
  pretend_sleep_ms(6 * 60 * MINUTE_MS);
  expect(vendor.frames == frames, test, "no message goes out");
  expect(vendor.inits == 1, test, "no new start");
}

static void test_settings_off_without_names(void) {
  const char *test = "settings off without the maker's names";
  begin((struct vendor){.connected = 1, .names_missing = 1, .search_ms = FAST_SEARCH_MS,
    .output = FIRST_OUTPUT});
  ms_until_ready(MINUTE_MS);
  settings_on = 0;
  pretend_sleep_ms(3 * SECOND_MS);
  expect(!vendor.enabled, test, "the maker's library is off");
}

static void test_settings_off_in_a_gap(void) {
  const char *test = "settings off while the box waits for an address";
  begin((struct vendor){.connected = 1, .search_ms = NEVER_MS, .output = FIRST_OUTPUT});
  ms_until_ready(10 * MINUTE_MS);
  settings_on = 0;
  pretend_sleep_ms(5 * SECOND_MS);
  const int inits = vendor.inits;
  pretend_sleep_ms(60 * MINUTE_MS);
  expect(vendor.inits == inits, test, "no more starts");
  expect(!vendor.enabled, test, "the maker's library is off");
  expect(!tv_cec_down_seconds(), test, "not shown as down");
}

static void test_settings_on_again(void) {
  const char *test = "a setting turned on again";
  begin((struct vendor){.connected = 1, .search_ms = SLOW_SEARCH_MS, .output = FIRST_OUTPUT});
  ms_until_ready(MINUTE_MS);
  pretend_sleep_ms(MINUTE_MS);
  settings_on = 0;
  pretend_sleep_ms(MINUTE_MS);
  settings_on = 1;
  vendor.output = SECOND_OUTPUT;
  const int frames = vendor.frames;
  expect(ms_until_ready(MINUTE_MS) < 6 * SECOND_MS, test, "works within 6 seconds");
  pretend_sleep_ms(MINUTE_MS);
  expect(vendor.enabled && vendor.address == CLAIMED_ADDRESS, test, "the box has its address");
  expect(vendor.searches == 2, test, "a full new search");
  expect(vendor.reported[0] == SECOND_OUTPUT, test, "HDMI input told");
  expect(vendor.frames > frames + 1, test, "the TV is asked again");
}

static void test_one_setting_is_enough(void) {
  const char *test = "only the TV remote is on";
  settings_on = 0;
  remote_only = 1;
  begin((struct vendor){.connected = 1, .search_ms = FAST_SEARCH_MS, .output = FIRST_OUTPUT});
  expect(ms_until_ready(MINUTE_MS) < 5 * SECOND_MS, test, "HDMI control works");
}

static void test_tv_on_another_input(void) {
  const char *test = "TV on another input";
  const uint8_t other_player[] = {CEC_ACTIVE_SOURCE, SECOND_OUTPUT, 0};
  const uint8_t ours[] = {CEC_SET_STREAM_PATH, FIRST_OUTPUT, 0};
  const uint8_t standby[] = {CEC_STANDBY};
  begin((struct vendor){.connected = 1, .search_ms = FAST_SEARCH_MS, .output = FIRST_OUTPUT});
  ms_until_ready(MINUTE_MS);
  pretend_sleep_ms(SECOND_MS);
  expect(!tv_cec_tv_busy_elsewhere(), test, "an unknown input is no other input");
  hear(4, CEC_ADDRESS_BROADCAST, other_player, sizeof other_player);
  expect(tv_cec_tv_busy_elsewhere(), test, "another player is on the screen");
  hear(0, CEC_ADDRESS_BROADCAST, ours, sizeof ours);
  expect(!tv_cec_tv_busy_elsewhere(), test, "the box is on the screen");
  hear(0, CEC_ADDRESS_BROADCAST, standby, sizeof standby);
  expect(tv_cec_tv_busy_elsewhere(), test, "a TV in standby is left alone");
}

static void hear(uint8_t source, uint8_t destination, const uint8_t *bytes, unsigned length) {
  uint8_t frame[2 + CEC_OPERAND_LIMIT] = {source, destination};
  memcpy(frame + 2, bytes, length);
  receive_message(frame + 2, length, NULL, CLAIMED_ADDRESS);
}

static void begin(struct vendor wanted) {
  vendor = wanted;
  vendor.address = NO_ADDRESS;
  vendor.found_ms = NEVER_MS;
  tv_cec_start();
}

static int64_t ms_until_ready(int64_t limit_ms) {
  const int64_t start_ms = pretend_now_ms();
  while (pretend_now_ms() - start_ms < limit_ms) {
    if (ready) return pretend_now_ms() - start_ms;
    pretend_sleep_ms(100);
  }
  return NEVER_MS;
}

static void run_search(void) {
  if (!vendor.enabled || pretend_now_ms() < vendor.found_ms) return;
  vendor.address = SEARCHED_ADDRESS;
  vendor.ready_byte = 1;
  vendor.found_ms = NEVER_MS;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

int yhw_vout_setHdmiCecInit(void) {
  vendor.inits++;
  for (int i = 0; i < VENDOR_CONNECT_TRIES && !vendor.connected; i++) {
    pretend_usleep(VENDOR_CONNECT_STEP_US);
  }
  if (!vendor.connected) return VENDOR_FAILED;
  vendor.enabled = 1;
  if (!vendor.polling_off) {
    vendor.searches++;
    vendor.address = NO_ADDRESS;
    vendor.found_ms = pretend_now_ms() + vendor.search_ms;
  }
  for (int i = 0; i < VENDOR_WAIT_TRIES && vendor.address == NO_ADDRESS; i++) {
    pretend_usleep(VENDOR_WAIT_STEP_US);
    run_search();
  }
  for (int i = 0; i < VENDOR_WAIT_TRIES && !vendor.ready_byte; i++) {
    pretend_usleep(VENDOR_WAIT_STEP_US);
    run_search();
  }
  return vendor.address == NO_ADDRESS ? VENDOR_FAILED : 0;
}

int yhw_vout_setHdmiCecDisable(void) {
  if (!vendor.connected) return VENDOR_FAILED;
  vendor.enabled = 0;
  return 0;
}

int yhw_vout_setHdmiCecCallback(cec_received_fn callback) {
  vendor.callback = callback;
  return 0;
}

int yhw_vout_getStbHdmiCecInfo(uint8_t *info) {
  if (!vendor.connected) return VENDOR_FAILED;
  info[0] = vendor.output;
  info[1] = 0;
  return 0;
}

int yhw_vout_getHdmiConnectStatus(int *connected, int *powered) {
  *connected = *powered = vendor.connected;
  return 0;
}

int yhw_vout_sendHdmiCecMessage(int destination, int opcode, int length,
  const uint8_t *operands) {
  (void)destination, (void)length;
  run_search();
  if (vendor.address == NO_ADDRESS || !vendor.enabled) return VENDOR_FAILED;
  if (vendor.stuck && opcode != CEC_REPORT_PHYSICAL_ADDRESS) return VENDOR_FAILED;
  vendor.stuck = 0;
  vendor.frames++;
  vendor.wake_frames += opcode == CEC_IMAGE_VIEW_ON || opcode == CEC_TEXT_VIEW_ON ||
    opcode == CEC_ACTIVE_SOURCE || opcode == CEC_USER_CONTROL_PRESSED;
  if (opcode != CEC_REPORT_PHYSICAL_ADDRESS) return 0;
  vendor.address_reports++;
  memcpy(vendor.reported, operands, sizeof vendor.reported);
  return 0;
}

void NEXUS_Platform_GetConfiguration(void *configuration) {
  void *cec = &vendor;
  memcpy((uint8_t *)configuration + NEXUS_CONFIGURATION_CEC_OFFSET, &cec, sizeof cec);
}

void NEXUS_Cec_GetSettings(void *cec, void *settings) {
  (void)cec;
  ((uint8_t *)settings)[0] = (uint8_t)vendor.enabled;
}

int NEXUS_Cec_SetSettings(void *cec, const void *settings) {
  (void)cec;
  const uint8_t *bytes = settings;
  vendor.enabled = bytes[0];
  vendor.polling_off = bytes[NEXUS_CEC_POLLING_OFF_BYTE];
  if (vendor.polling_off) vendor.address = bytes[NEXUS_CEC_LOGICAL_BYTE];
  return 0;
}

int NEXUS_Cec_GetStatus(void *cec, void *status) {
  (void)cec;
  run_search();
  ((uint8_t *)status)[NEXUS_CEC_STATUS_LOGICAL_BYTE] = vendor.address;
  return 0;
}

int maker_can(enum maker_feature feature) {
  return feature == MAKER_TV_NAME && !vendor.names_missing;
}
int nexus_size_fits(enum nexus_size size, void *handle) { return (int)size >= 0 && handle; }
int settings_tv_control(void) { return settings_on; }
int settings_tv_remote(void) { return settings_on || remote_only; }
int volume_box_first(enum volume_order order) { return !order; }
int settings_follow_tv(void) { return settings_on; }
void display_request_tv_off_standby(void) {}
void display_request_tv_wake(void) {}
void *pretend_dlsym(void *library, const char *name) { return library && name ? library : NULL; }
