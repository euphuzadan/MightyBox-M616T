#include "../recording_light.c"

#define IR 0x00000040U
#define RED 0x00000400U
#define LIT 0x00010000U
#define OTHER_BITS 0x80000001U

static uint32_t front_register;
static int network_calls;
static int read_fails;
static int failures;

static const struct ui_network no_link = {.kind = UI_NETWORK_NONE};
static const struct ui_network cable = {.kind = UI_NETWORK_ETHERNET, .address = "192.168.1.20"};
static const struct ui_network wifi = {.kind = UI_NETWORK_WIFI, .address = "192.168.1.21"};
static const struct ui_network wifi_no_address = {.kind = UI_NETWORK_WIFI, .ssid = "Home"};
static const struct ui_network cable_no_address = {.kind = UI_NETWORK_ETHERNET};
static const struct ui_network old_address = {.kind = UI_NETWORK_NONE, .address = "192.168.1.20"};

static void test_awake_with_address(void);
static void test_awake_without_address(void);
static void test_network_lost_and_back(void);
static void test_standby_starts(void);
static void test_changes_in_standby(void);
static void test_wake(void);
static void test_standby_and_wake_between_passes(void);
static void test_program_start(void);
static void test_start_into_standby(void);
static void test_lost_write(void);
static void test_recording_beside_network(void);
static void test_red_left_on(void);
static void test_failed_read(void);
static void pass_from(uint32_t start, const struct ui_network *network, int standing_by);
static void pass(const struct ui_network *network, int standing_by);
static void expect_light(uint32_t light, int calls, const char *test, const char *what);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_awake_with_address();
  test_awake_without_address();
  test_network_lost_and_back();
  test_standby_starts();
  test_changes_in_standby();
  test_wake();
  test_standby_and_wake_between_passes();
  test_program_start();
  test_start_into_standby();
  test_lost_write();
  test_recording_beside_network();
  test_red_left_on();
  test_failed_read();
  if (failures) {
    fprintf(stderr, "network_light_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("network_light_test: ok\n");
  return 0;
}

static void test_awake_with_address(void) {
  const char *test = "L1 awake with an address";
  pass_from(0, &cable, 0);
  expect_light(LIT, 1, test, "on by cable with one call");
  pass(&cable, 0);
  expect_light(LIT, 0, test, "no call while the light is right");
  pass(&wifi, 0);
  expect_light(LIT, 0, test, "no call when Wi-Fi takes over from the cable");
  pass_from(0, &wifi, 0);
  expect_light(LIT, 1, test, "on by Wi-Fi with one call");
}

static void test_awake_without_address(void) {
  const char *test = "L2 awake without an address";
  const struct ui_network *const networks[] = {
    &no_link, &wifi_no_address, &cable_no_address, &old_address,
  };
  for (size_t i = 0; i < sizeof networks / sizeof networks[0]; i++) {
    pass_from(LIT, networks[i], 0);
    expect_light(0, 1, test, "off with one call");
    pass(networks[i], 0);
    expect_light(0, 0, test, "no call while the light is off");
  }
}

static void test_network_lost_and_back(void) {
  const char *test = "L3 network lost and back";
  pass_from(0, &cable, 0);
  pass(&no_link, 0);
  expect_light(0, 1, test, "off when the cable is out");
  pass(&wifi_no_address, 0);
  expect_light(0, 0, test, "still off while Wi-Fi has no address");
  pass(&wifi, 0);
  expect_light(LIT, 1, test, "on when Wi-Fi has an address");
}

static void test_standby_starts(void) {
  const char *test = "L5 standby starts";
  pass_from(LIT, &cable, 1);
  expect_light(0, 1, test, "off at the next pass");
  yhw_M616T_NET_ON_LED(0);
  pass(&cable, 1);
  expect_light(0, 0, test, "no call after the vendor standby call");
}

static void test_changes_in_standby(void) {
  const char *test = "L6 changes in standby";
  const struct ui_network *const networks[] = {&cable, &no_link, &wifi_no_address, &wifi};
  pass_from(0, &cable, 1);
  for (size_t i = 0; i < sizeof networks / sizeof networks[0]; i++) {
    for (int recording = 1; recording >= 0; recording--) {
      recording_light_update(recording, 1);
      pass(networks[i], 1);
      expect_light(0, 0, test, "stays off with no call");
    }
  }
}

static void test_wake(void) {
  const char *test = "L7 wake";
  pass_from(0, &wifi, 1);
  pass(&wifi, 0);
  expect_light(LIT, 1, test, "on at the next pass");
}

static void test_standby_and_wake_between_passes(void) {
  const char *test = "L8 standby and wake between two passes";
  pass_from(LIT, &cable, 0);
  yhw_M616T_NET_ON_LED(0);
  pass(&cable, 0);
  expect_light(LIT, 1, test, "on again with the same inputs");
}

static void test_program_start(void) {
  const char *test = "L9 program start";
  const uint32_t left_over[] = {0, LIT, RED, LIT | RED};
  for (size_t i = 0; i < sizeof left_over / sizeof left_over[0]; i++) {
    pass_from(left_over[i], &no_link, 0);
    expect_light(0, left_over[i] != 0, test, "off before the first measure");
    pass(&wifi, 0);
    expect_light(LIT, 1, test, "on after the first measure");
  }
}

static void test_start_into_standby(void) {
  const char *test = "L10 start into standby";
  const uint32_t left_over[] = {0, LIT, RED, LIT | RED};
  for (size_t i = 0; i < sizeof left_over / sizeof left_over[0]; i++) {
    pass_from(left_over[i], &no_link, 1);
    expect_light(0, left_over[i] != 0, test, "off before the first measure");
    pass(&cable, 1);
    expect_light(0, 0, test, "off after the first measure");
  }
}

static void test_lost_write(void) {
  const char *test = "L12 lost write";
  pass_from(0, &cable, 0);
  front_register = OTHER_BITS | IR;
  pass(&cable, 0);
  expect_light(LIT, 1, test, "a lost on is repaired");
  pass(&cable, 1);
  front_register = OTHER_BITS | LIT;
  pass(&cable, 1);
  expect_light(0, 1, test, "a lost off is repaired");
}

static void test_recording_beside_network(void) {
  const char *test = "L13 recording beside the network light";
  for (int network_first = 0; network_first <= 1; network_first++) {
    for (int recording = 1; recording >= 0; recording--) {
      for (int connected = 1; connected >= 0; connected--) {
        front_register = OTHER_BITS | (connected ? 0 : LIT);
        recording_light_update(!recording, 0);
        if (network_first) pass(connected ? &cable : &no_link, 0);
        recording_light_update(recording, 0);
        if (!network_first) pass(connected ? &cable : &no_link, 0);
        expect_light(connected ? LIT : 0, 1, test, "network light right");
        expect(!!(front_register & IR) == recording, test, "recording light right");
      }
    }
  }
}

static void test_red_left_on(void) {
  const char *test = "red left on";
  pass_from(RED, &cable, 0);
  expect_light(LIT, 1, test, "awake with an address");
  pass_from(RED, &no_link, 0);
  expect_light(0, 1, test, "awake without a network");
  pass_from(RED, &cable, 1);
  expect_light(0, 1, test, "standby");
}

static void test_failed_read(void) {
  const char *test = "failed read";
  read_fails = 1;
  pass_from(RED, &cable, 0);
  expect_light(RED, 0, test, "no call");
  read_fails = 0;
  pass(&cable, 0);
  expect_light(LIT, 1, test, "right at the next good read");
}

static void pass_from(uint32_t start, const struct ui_network *network, int standing_by) {
  front_register = OTHER_BITS | start;
  pass(network, standing_by);
}

static void pass(const struct ui_network *network, int standing_by) {
  network_calls = 0;
  network_light_update(network, standing_by);
}

static void expect_light(uint32_t light, int calls, const char *test, const char *what) {
  expect((front_register & (LIT | RED)) == light, test, what);
  expect(network_calls == calls, test, "number of vendor calls");
  expect((front_register & OTHER_BITS) == OTHER_BITS, test, "other bits unchanged");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "network_light_test %s: %s\n", test, what);
}

int yhw_M616T_NET_ON_LED(int state) {
  network_calls++;
  front_register = (front_register & ~(LIT | RED)) | (state ? LIT : 0);
  return 0;
}

int yhw_M616T_NET_OFF_LED(int state) {
  network_calls++;
  front_register = (front_register & ~(LIT | RED)) | (state ? RED : 0);
  return 0;
}

int yhw_M616T_IR_LED(int state) {
  front_register = (front_register & ~IR) | (state ? IR : 0);
  return 0;
}

int yhw_M616T_Pwr_ON_LED(int state) {
  (void)state;
  return 0;
}

int yhw_M616T_Standby_LED(int state) {
  (void)state;
  return 0;
}

int yhw_board_readRegister(uint32_t address, uint32_t *value) {
  if (read_fails) return -100;
  *value = address == GPIO_DATA_REGISTER ? front_register : 0;
  return 0;
}
