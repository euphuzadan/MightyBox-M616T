#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../bt_service.c"
#include "bluetooth.h"
#include "bt_pad_report.h"
#include "fake_bsa.h"
#include "fake_bt_box.h"
#include "xbox_series_map.h"

#define REPORT_BYTES 64
#define BOX_BOND_BYTES 1040
#define MIXED_REPORTS 1000
#define FILE_ACTIONS 200
#define SWITCH_DESCRIPTOR_BYTES 4
#define PAD_WAIT_MS 45000
#define PAD_LIMIT_MS 40000
#define NO_ANSWER 414
#define WAIT_BEFORE_END_US 200000
#define XBOX_VENDOR 0x045e
#define XBOX_PRODUCT 0x0b13
#define XBOX_NAME "Xbox Wireless Controller"
#define SEND_HELD_US 50000

enum { A = 1u << BT_PAD_EAST, RIGHT = 1u << BT_PAD_RIGHT, L = 1u << BT_PAD_L1 };

struct pad_kit {
  const char *text;
  uint8_t address[BT_ADDRESS_BYTES];
  uint8_t key[16];
};

struct heard {
  uint32_t buttons[BT_PAD_PLACES];
  int keys[BT_PAD_PLACES][UI_KEY_COUNT];
};

static int failures;
static struct heard heard;
static uint32_t random_state = 20261231;
static pthread_t closer;
static int close_at_send;
static int sends_fail;
static int pads_found;
static char state_message[256];
static int messages_without_pairing;
static const uint8_t pad_class[BT_CLASS_BYTES] = {0x00, 0x05, 0x08};
static uint8_t handle_to_close;
static char *arguments[] = {"/box/freetvbox-bt", NULL};
static const uint8_t remote[BT_ADDRESS_BYTES] = {0xbc, 0x6d, 0x05, 0x2e, 0xdd, 0x52};
static const struct pad_kit first = {"E4:17:D8:00:00:F1", {0xe4, 0x17, 0xd8, 0, 0, 0xf1}, {1, 2}};
static const struct pad_kit second = {"E4:17:D8:00:00:F2", {0xe4, 0x17, 0xd8, 0, 0, 0xf2}, {3, 4}};
static const struct pad_kit third = {"E4:17:D8:00:00:F3", {0xe4, 0x17, 0xd8, 0, 0, 0xf3}, {5, 6}};

static const struct pad_kit xbox_one = {"44:16:22:00:00:0A",
  {0x44, 0x16, 0x22, 0, 0, 0x0a}, {7, 1}};
static const struct pad_kit xbox_two = {"44:16:22:00:00:0B",
  {0x44, 0x16, 0x22, 0, 0, 0x0b}, {7, 2}};

static void test_two_pads_pair(void);
static void test_mixed_reports(void);
static void test_same_key_on_both(void);
static void test_first_connects_while_second_pairs(void);
static void test_failed_pairings_leave_nothing(void);
static void test_saved_pad_pairs_again(void);
static void test_new_key_is_kept(void);
static void test_handle_used_again(void);
static void test_forget(void);
static void test_forget_while_the_other_pairs(void);
static void test_new_ble_keys_are_kept(void);
static void test_real_messages(void);
static void test_a_failed_send_is_repeated(void);
static void test_player_lights(void);
static void test_connected_pad_is_not_found(void);
static void test_swap(void);
static void test_restart(void);
static void test_files_of_an_older_version(void);
static void test_random_files(void);
static void test_steps_of_both(void);
static void test_close_during_a_send(void);
static void test_messages_fit(void);
static void test_headphones_and_limit(void);
static void test_two_xbox_pads(void);
static void test_choice_waits_for_the_stage(void);
static void test_choice_after_the_stage(void);
static void test_pairing_time_counts_from_the_open(void);
static void test_end_that_never_comes(void);
static void test_back_during_the_wait(void);
static void test_second_choice_during_the_wait(void);
static void test_forget_during_the_wait(void);
static void test_remote_pairs_during_the_wait(void);
static void test_saved_pad_connects_during_the_wait(void);
static void test_other_pad_during_the_wait(void);
static void test_third_pad_after_the_wait(void);
static void test_restart_during_the_wait(void);
static void test_refused_link_after_the_wait(void);
static void test_ble_pad_after_the_wait(void);
static void test_exits_between_the_end_and_the_tick(void);
static void test_only_listed_pad_connects_by_itself(void);
static void test_limit_with_a_saved_pad(void);
static void test_unanswered_call_is_repeated(void);
static void test_calls_end_at_the_limit(void);
static void test_other_errors_are_not_repeated(void);
static void test_exits_of_repeated_calls(void);
static void test_others_during_repeated_calls(void);
static void test_saved_pad_connects_between_calls(void);
static void test_same_pad_again_after_back(void);
static void test_ble_call_is_repeated(void);
static void test_every_order_of_the_wait(void);
static void search_as_far_as(int ble);
static void tick(void);
static int told(const char *field);
static FILE *open_test_flag(void);
static void remove_test_flag(void);
static void see_pad(const struct pad_kit *pad, uint8_t device_type, const char *name);
static uint8_t pair_xbox(const struct pad_kit *pad);
static void find_pad(const struct pad_kit *pad, uint8_t device_type, const char *name);
static void give_ble_key(const struct pad_kit *pad, uint8_t type, uint8_t mark);
static void finish_pairing_of(const struct pad_kit *pad, uint8_t handle);
static int listen_as_the_tv(void);
static void hear_the_tv(int tv);
static int key_heard(enum ui_key key, int released, int place);
static void press_xbox(uint8_t handle, const struct pad_kit *pad, int south);
static void begin(void);
static void start_again(void);
static void connect_remote(void);
static uint8_t pair_pad(const struct pad_kit *pad);
static void start_pair(const struct pad_kit *pad);
static void give_key(const struct pad_kit *pad);
static void read_descriptor(uint8_t handle);
static void send_report(uint8_t handle, const uint8_t *address, const uint8_t *report,
  uint16_t length);
static void press(uint8_t handle, const uint8_t *address, uint32_t buttons);
static void press_remote(uint8_t usage);
static void command(const char *format, const char *text);
static int bond_address_is(const char *file, const struct pad_kit *pad);
static int bond_key_is(const char *file, const uint8_t *key);
static int there(const char *file);
static void remove_files(void);
static void copy_bond(const char *from, const char *to);
static int number_of(const struct pad_kit *pad);
static int is_open(const struct pad_kit *pad);
static int status_has(const char *text);
static uint32_t next_random(uint32_t limit);
static void expect(int condition, const char *test, const char *what);
static void close_before_this_send(void);
static int hearing_buttons(int place, uint32_t buttons);
static void hearing_key(int place, const char *name, int pressed);
static int hearing_message(const char *message);

int main(void) {
  program_arguments = arguments;
  test_two_pads_pair();
  test_mixed_reports();
  test_same_key_on_both();
  test_first_connects_while_second_pairs();
  test_failed_pairings_leave_nothing();
  test_saved_pad_pairs_again();
  test_new_key_is_kept();
  test_handle_used_again();
  test_forget();
  test_forget_while_the_other_pairs();
  test_new_ble_keys_are_kept();
  test_real_messages();
  test_a_failed_send_is_repeated();
  test_player_lights();
  test_connected_pad_is_not_found();
  test_swap();
  test_restart();
  test_files_of_an_older_version();
  test_random_files();
  test_steps_of_both();
  test_close_during_a_send();
  test_messages_fit();
  test_headphones_and_limit();
  test_two_xbox_pads();
  test_choice_waits_for_the_stage();
  test_choice_after_the_stage();
  test_pairing_time_counts_from_the_open();
  test_end_that_never_comes();
  test_back_during_the_wait();
  test_second_choice_during_the_wait();
  test_forget_during_the_wait();
  test_remote_pairs_during_the_wait();
  test_saved_pad_connects_during_the_wait();
  test_other_pad_during_the_wait();
  test_third_pad_after_the_wait();
  test_restart_during_the_wait();
  test_refused_link_after_the_wait();
  test_ble_pad_after_the_wait();
  test_exits_between_the_end_and_the_tick();
  test_only_listed_pad_connects_by_itself();
  test_limit_with_a_saved_pad();
  test_unanswered_call_is_repeated();
  test_calls_end_at_the_limit();
  test_other_errors_are_not_repeated();
  test_exits_of_repeated_calls();
  test_others_during_repeated_calls();
  test_saved_pad_connects_between_calls();
  test_same_pad_again_after_back();
  test_ble_call_is_repeated();
  test_every_order_of_the_wait();
  remove_files();
  if (failures) {
    printf("bt_two_pads_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("bt_two_pads_test: all passed\n");
  return 0;
}

static void test_two_pads_pair(void) {
  const char *test = "two pads";
  begin();
  connect_remote();
  const uint8_t one = pair_pad(&first);
  expect(number_of(&first) == 1 && is_open(&first), test, "the first pad is Player 1");
  const uint8_t two = pair_pad(&second);
  expect(one != two, test, "each has a handle");
  expect(number_of(&first) == 1 && number_of(&second) == 2, test, "the second pad is Player 2");
  expect(is_open(&first) && is_open(&second), test, "both stay connected");
  expect(bond_address_is(BT_PAD_BOND_FILE, &first) &&
    bond_address_is(BT_PAD_SECOND_BOND_FILE, &second), test, "each has its file");
  struct stat info;
  char path[PATH_BYTES];
  data_path(path, BT_PAD_BOND_FILE);
  expect(!stat(path, &info) && info.st_size == BOX_BOND_BYTES, test, "the size of a file stays");
  command("pad-search", "");
  expect(status_has("two_pads_saved"), test, "a third pad is refused");
  start_pair(&third);
  expect(!fake_slot_of_address(third.address), test, "also by its address");
  press_remote(0x42);
  expect(bt.held[FROM_REMOTE].key == UI_KEY_UP, test, "the remote works");
}

static void test_mixed_reports(void) {
  const char *test = "mixed reports";
  begin();
  connect_remote();
  const uint8_t one = pair_pad(&first);
  const uint8_t two = pair_pad(&second);
  uint32_t model[BT_PAD_PLACES] = {0};
  static const uint32_t some[] = {0, A, RIGHT, L, A | RIGHT, L | A};
  int wrong = 0;
  for (int i = 0; i < MIXED_REPORTS; i++) {
    const uint32_t who = next_random(3);
    if (who == 2) {
      press_remote(i % 2 ? 0x42 : 0);
      wrong += (bt.held[FROM_REMOTE].key == UI_KEY_UP) != i % 2;
      continue;
    }
    model[who] = some[next_random(6)];
    press(who ? two : one, who ? second.address : first.address, model[who]);
    wrong += heard.buttons[0] != model[0] || heard.buttons[1] != model[1];
    wrong += heard.keys[0][UI_KEY_RIGHT] != !!(model[0] & RIGHT);
    wrong += heard.keys[1][UI_KEY_RIGHT] != !!(model[1] & RIGHT);
  }
  expect(!wrong, test, "each report counts for its own pad");
}

static void test_same_key_on_both(void) {
  const char *test = "same key";
  begin();
  connect_remote();
  const uint8_t one = pair_pad(&first);
  const uint8_t two = pair_pad(&second);
  press(one, first.address, RIGHT);
  press(two, second.address, RIGHT);
  press(two, second.address, 0);
  expect(bt.held[FROM_FIRST_PAD].key == UI_KEY_RIGHT, test, "Right of pad 1 repeats");
  expect(bt.held[FROM_FIRST_PAD + 1].key == UI_KEY_NONE, test, "Right of pad 2 has ended");
  press(two, second.address, A);
  expect(bt.held[FROM_FIRST_PAD].key == UI_KEY_RIGHT, test, "A of pad 2 changes nothing on pad 1");
  press_remote(0x44);
  expect(bt.held[FROM_REMOTE].key == UI_KEY_LEFT && bt.held[FROM_FIRST_PAD].key == UI_KEY_RIGHT,
    test, "the remote and pad 1 hold their own keys");
  const long long now = monotonic_ms() + REPEAT_DELAY_MS + 1;
  run_repeat(now);
  expect(bt.held[FROM_REMOTE].next_repeat > now && bt.held[FROM_FIRST_PAD].next_repeat > now, test,
    "both repeat");
}

static void test_first_connects_while_second_pairs(void) {
  const char *test = "first pad during a pairing";
  for (int reading = 0; reading < 2; reading++) {
    for (int fails = 0; fails < 2; fails++) {
      begin();
      fake_link_closes(pair_pad(&first));
      start_pair(&second);
      uint8_t two = FAKE_NO_HANDLE;
      if (reading) two = fake_classic_link_opens(second.address);
      const int asked = fake.descriptors_asked;
      if (fails) fake_link_fails(first.address, FAKE_NOT_THERE);
      const uint8_t one = fake_classic_link_opens(first.address);
      expect(is_open(&first), test, "it connects");
      expect(fake.descriptors_asked == asked, test, "its descriptor is not read for the other");
      press(one, first.address, A);
      expect(heard.buttons[0] == A, test, "its buttons count");
      fake_link_closes(one);
      expect(heard.buttons[0] == 0 && !is_open(&first), test, "it closes");
      give_key(&first);
      if (!reading) two = fake_classic_link_opens(second.address);
      give_key(&second);
      struct pad_kit fresh = first;
      fresh.key[5] = 77;
      give_key(&fresh);
      read_descriptor(two);
      expect(number_of(&second) == 2 && is_open(&second), test, "the second pad pairs");
      expect(bond_key_is(BT_PAD_BOND_FILE, fresh.key) &&
        bond_key_is(BT_PAD_SECOND_BOND_FILE, second.key), test, "each keeps its own key");
      expect(fake_slot_of_address(first.address) != NULL, test, "the stack keeps the first pad");
    }
  }
}

static void test_failed_pairings_leave_nothing(void) {
  const char *test = "failed pairing";
  for (int reading = 0; reading < 2; reading++) {
    for (int way = 0; way < 4; way++) {
      begin();
      fake.closes_come_later = 1;
      const uint8_t one = pair_pad(&first);
      start_pair(&second);
      uint8_t two = FAKE_NO_HANDLE;
      if (reading) two = fake_classic_link_opens(second.address);
      if (way == 0) command("pad-cancel", "");
      if (way == 1) bt_pad_tick(monotonic_ms() + PAD_WAIT_MS);
      if (way == 2 && reading) fake_link_closes(two);
      if (way == 2 && !reading) fake_link_fails(second.address, FAKE_NOT_THERE);
      if (way == 3) command("pad-forget %s", second.text);
      bt_pad_tick(monotonic_ms());
      fake_late_closes();
      expect(!fake_slot_of_address(second.address), test, "no device is left");
      expect(fake_open_links() == 1, test, "no link is left");
      expect(!number_of(&second) && !there(BT_PAD_SECOND_BOND_FILE), test, "nothing is saved");
      press(one, first.address, A);
      expect(heard.buttons[0] == A && is_open(&first), test, "the first pad goes on");
      pair_pad(&second);
      expect(number_of(&second) == 2, test, "the next pairing works");
    }
  }
}

static void test_saved_pad_pairs_again(void) {
  const char *test = "pair again";
  static const uint8_t new_key[16] = {9, 9};
  begin();
  fake_link_closes(pair_pad(&first));
  struct fake_key *key = fake_key_of(first.address);
  key->kept = 1;
  start_pair(&first);
  expect(!key->kept, test, "the old key goes first");
  struct pad_kit fresh = first;
  memcpy(fresh.key, new_key, sizeof new_key);
  const uint8_t handle = fake_classic_link_opens(first.address);
  give_key(&fresh);
  read_descriptor(handle);
  expect(bond_key_is(BT_PAD_BOND_FILE, new_key) && number_of(&first) == 1, test,
    "the same place gets the new key");
  expect(!there(BT_PAD_SECOND_BOND_FILE), test, "and no second file");
  for (int way = 0; way < 2; way++) {
    begin();
    fake_link_closes(pair_pad(&first));
    start_pair(&first);
    if (way) command("pad-cancel", "");
    else bt_pad_tick(monotonic_ms() + PAD_WAIT_MS);
    expect(fake_slot_of_address(first.address) && number_of(&first) == 1, test,
      "after a failure the saved pad is back");
    expect(bond_key_is(BT_PAD_BOND_FILE, first.key), test, "with its old key");
    fake_classic_link_opens(first.address);
    expect(is_open(&first) && fake_slot_of_address(first.address), test, "a late link is used");
  }
}

static void test_new_key_is_kept(void) {
  const char *test = "new key before a failure";
  begin();
  fake_link_closes(pair_pad(&first));
  start_pair(&first);
  struct pad_kit fresh = first;
  fresh.key[0] = 7;
  fake_classic_link_opens(first.address);
  give_key(&fresh);
  command("pad-cancel", "");
  expect(bond_key_is(BT_PAD_BOND_FILE, fresh.key), test, "the file has the new key");
  expect(number_of(&first) == 1 && fake_slot_of_address(first.address), test,
    "the pad stays saved");
}

static void test_handle_used_again(void) {
  const char *test = "handle";
  begin();
  const uint8_t one = pair_pad(&first);
  press(one, first.address, A | RIGHT);
  fake_link_closes(one);
  expect(heard.buttons[0] == 0 && !heard.keys[0][UI_KEY_RIGHT], test, "a close ends each press");
  fake_device_of_address(first.address)->used = 0;
  memset(fake_slot_of_address(first.address), 0, sizeof(struct fake_slot));
  const uint8_t two = pair_pad(&second);
  expect(one == two, test, "the second pad has the same handle");
  press(two, second.address, L);
  expect(heard.buttons[0] == 0 && heard.buttons[1] == L, test, "it counts for the second pad");
}

static void test_forget(void) {
  const char *test = "forget";
  for (int which = 0; which < 2; which++) {
    begin();
    const uint8_t one = pair_pad(&first);
    const uint8_t two = pair_pad(&second);
    const struct pad_kit *gone = which ? &second : &first;
    const struct pad_kit *kept = which ? &first : &second;
    press(which ? two : one, gone->address, A | RIGHT);
    command("pad-forget %s", gone->text);
    expect(heard.buttons[which] == 0 && !heard.keys[which][UI_KEY_RIGHT], test,
      "its buttons are released");
    command("pad-forget %s", gone->text);
    expect(!number_of(gone) && !fake_slot_of_address(gone->address), test, "it is gone");
    expect(number_of(kept) == 1 && is_open(kept), test, "the other pad is Player 1");
    press(which ? one : two, kept->address, L);
    expect(heard.buttons[!which] == L, test, "and it works");
    expect(bond_address_is(BT_PAD_BOND_FILE, kept) && !there(BT_PAD_SECOND_BOND_FILE), test,
      "its file is the first one");
    pair_pad(gone);
    expect(number_of(kept) == 1 && number_of(gone) == 2, test, "a new pad is Player 2");
    expect(bond_address_is(BT_PAD_SECOND_BOND_FILE, gone), test, "with the second file");
    start_again();
    expect(number_of(kept) == 1 && number_of(gone) == 2, test, "also after a restart");
  }
}

static void test_forget_while_the_other_pairs(void) {
  const char *test = "forget during a pairing";
  for (int reading = 0; reading < 2; reading++) {
    begin();
    pair_pad(&first);
    start_pair(&second);
    uint8_t two = FAKE_NO_HANDLE;
    if (reading) two = fake_classic_link_opens(second.address);
    command("pad-forget %s", first.text);
    expect(!number_of(&first) && !fake_slot_of_address(first.address), test, "the first is gone");
    if (!reading) two = fake_classic_link_opens(second.address);
    finish_pairing_of(&second, two);
    expect(number_of(&second) == 1 && is_open(&second), test, "the other pad pairs as Player 1");
    expect(bond_address_is(BT_PAD_BOND_FILE, &second) && !there(BT_PAD_SECOND_BOND_FILE), test,
      "in the first file, which an older version reads");
    pair_pad(&third);
    expect(number_of(&second) == 1 && number_of(&third) == 2, test, "a third pad is Player 2");
    start_again();
    expect(number_of(&second) == 1 && number_of(&third) == 2, test, "also after a restart");
  }
}

static void test_new_ble_keys_are_kept(void) {
  const char *test = "new Low Energy key before a failure";
  static const uint8_t old_mark = 0;
  static const uint8_t new_mark = 0x5a;
  for (int whole = 0; whole < 2; whole++) {
    begin();
    fake_link_closes(pair_xbox(&xbox_one));
    find_pad(&xbox_one, BT_DEVICE_TYPE_BLE, XBOX_NAME);
    command("pad-pair %s", xbox_one.text);
    give_ble_key(&xbox_one, BT_KEY_LENC, new_mark);
    if (whole) give_ble_key(&xbox_one, BT_KEY_PENC, new_mark);
    command("pad-cancel", "");
    struct pad_kit expected = xbox_one;
    expected.key[15] = whole ? new_mark : old_mark;
    expect(bond_key_is(BT_PAD_BOND_FILE, expected.key), test,
      whole ? "the file has the new key" : "half of the keys change nothing");
    struct pad_kit half = xbox_one;
    half.key[0] = BT_KEY_LENC;
    half.key[15] = new_mark;
    expect(bond_key_is(BT_PAD_BOND_FILE, half.key) == whole, test, "the keys stay together");
    expect(number_of(&xbox_one) == 1 && fake_slot_of_address(xbox_one.address), test,
      "the pad stays saved");
  }
}

static void test_real_messages(void) {
  const char *test = "real messages";
  begin();
  connect_remote();
  const uint8_t handles[] = {pair_pad(&first), pair_pad(&second)};
  const uint8_t *const addresses[] = {first.address, second.address};
  const int tv = listen_as_the_tv();
  expect(tv >= 0, test, "the TV program listens");
  const struct bt_pad_sinks real = {send_pad_key, send_pad_buttons, send_ui};
  bt_pad_init(run_directory, data_directory, remote_owns_link, &real);
  bt_pad_restore();
  fake_classic_link_opens(first.address);
  fake_classic_link_opens(second.address);
  hear_the_tv(tv);
  for (int place = 0; place < BT_PAD_PLACES; place++) {
    struct pad_links links;
    press(handles[place], addresses[place], RIGHT | L);
    hear_the_tv(tv);
    bluetooth_pad_links(&links);
    expect(links.held[place] == (RIGHT | L) && !links.held[!place], test,
      "held buttons have the number of their pad");
    expect(key_heard(UI_KEY_RIGHT, 0, place), test, "a key has the number of its pad");
    run_repeat(monotonic_ms() + REPEAT_DELAY_MS + 1);
    hear_the_tv(tv);
    expect(key_heard(UI_KEY_RIGHT, 0, place), test, "a repeat too");
    run_repeat(monotonic_ms() + REPEAT_LIMIT_MS + REPEAT_DELAY_MS);
    hear_the_tv(tv);
    expect(key_heard(UI_KEY_RIGHT, 1, place), test, "a hold ends at the limit");
    run_repeat(monotonic_ms() + 2 * REPEAT_LIMIT_MS);
    hear_the_tv(tv);
    expect(!key_heard(UI_KEY_RIGHT, 0, place), test, "and does not start again");
    press(handles[place], addresses[place], 0);
    hear_the_tv(tv);
    expect(key_heard(UI_KEY_RIGHT, 1, place), test, "a release has the number of its pad");
    bluetooth_pad_links(&links);
    expect(!links.held[0] && !links.held[1], test, "and clears the held buttons");
  }
  press_remote(0x42);
  hear_the_tv(tv);
  expect(key_heard(UI_KEY_UP, 0, REMOTE_NO_PAD), test, "a key of the remote has no pad number");
  close(tv);
  begin();
}

static void test_a_failed_send_is_repeated(void) {
  const char *test = "failed send";
  begin();
  const uint8_t one = pair_pad(&first);
  sends_fail = 1;
  press(one, first.address, L);
  bt_pad_tick(monotonic_ms());
  sends_fail = 0;
  expect(heard.buttons[0] == 0, test, "the TV program did not hear it");
  bt_pad_tick(monotonic_ms());
  expect(heard.buttons[0] == L, test, "the next tick sends it again");
}

static void test_player_lights(void) {
  const char *test = "player lights";
  begin();
  const uint8_t one = pair_pad(&first);
  const uint8_t two = pair_pad(&second);
  command("pad-swap", "");
  bt_pad_tick(monotonic_ms());
  expect(fake.lights[one] == bt_switch_player_lights(2) &&
    fake.lights[two] == bt_switch_player_lights(1), test, "each pad shows its player number");
}

static void test_connected_pad_is_not_found(void) {
  const char *test = "search with a connected pad";
  begin();
  const uint8_t one = pair_pad(&first);
  find_pad(&first, BSA_DEVICE_TYPE_BREDR, "Pro Controller");
  pads_found = 0;
  bt_pad_publish();
  expect(!pads_found, test, "a connected pad is not in the list");
  find_pad(&second, BSA_DEVICE_TYPE_BREDR, "Pro Controller");
  pads_found = 0;
  bt_pad_publish();
  expect(pads_found == 1, test, "another pad is");
  start_pair(&first);
  expect(is_open(&first), test, "a connected pad does not pair again");
  press(one, first.address, A);
  expect(heard.buttons[0] == A, test, "and goes on");
  fake_link_closes(one);
  find_pad(&first, BSA_DEVICE_TYPE_BREDR, "Pro Controller");
  pads_found = 0;
  bt_pad_publish();
  expect(pads_found == 1, test, "a saved pad that is off is in the list");
}

static void test_swap(void) {
  const char *test = "swap";
  begin();
  pair_pad(&first);
  command("pad-swap", "");
  expect(!there(BT_PAD_SWAPPED_FILE), test, "one pad has no swap");
  pair_pad(&second);
  command("pad-swap", "");
  expect(number_of(&first) == 2 && number_of(&second) == 1, test, "the numbers change");
  start_again();
  expect(number_of(&first) == 2 && number_of(&second) == 1, test, "and stay after a restart");
  command("pad-swap", "");
  expect(number_of(&first) == 1 && number_of(&second) == 2, test,
    "a second swap changes them back");
  command("pad-swap", "");
  command("pad-forget %s", first.text);
  pair_pad(&first);
  expect(number_of(&second) == 1 && number_of(&first) == 2, test, "Forget ends the swap");
}

static void test_restart(void) {
  const char *test = "restart";
  for (int order = 0; order < 2; order++) {
    begin();
    pair_pad(&first);
    pair_pad(&second);
    start_again();
    expect(!is_open(&first) && !is_open(&second), test, "no pad is connected");
    fake_classic_link_opens(order ? second.address : first.address);
    fake_classic_link_opens(order ? first.address : second.address);
    expect(is_open(&first) && is_open(&second), test, "both connect in any order");
    expect(number_of(&first) == 1 && number_of(&second) == 2, test, "with their numbers");
  }
}

static void test_files_of_an_older_version(void) {
  const char *test = "older version";
  begin();
  pair_pad(&first);
  pair_pad(&second);
  command("pad-swap", "");
  copy_bond(BT_PAD_SECOND_BOND_FILE, BT_PAD_BOND_FILE);
  start_again();
  expect(number_of(&second) == 1 && !number_of(&first), test, "one pad in both files is one pad");
  expect(!there(BT_PAD_SECOND_BOND_FILE) && !there(BT_PAD_SWAPPED_FILE), test, "files repaired");
  begin();
  pair_pad(&first);
  pair_pad(&second);
  command("pad-swap", "");
  char path[PATH_BYTES];
  data_path(path, BT_PAD_BOND_FILE);
  unlink(path);
  start_again();
  expect(number_of(&second) == 1 && bond_address_is(BT_PAD_BOND_FILE, &second), test,
    "a second file alone moves to the first place");
  expect(!there(BT_PAD_SWAPPED_FILE), test, "a swap of one pad goes");
  begin();
  pair_pad(&first);
  pair_pad(&second);
  if (truncate(path, 10)) expect(0, test, "a broken file");
  start_again();
  expect(number_of(&second) == 1 && there(BT_PAD_BOND_FILE), test, "a broken file stays for now");
  pair_pad(&third);
  expect(bond_address_is(BT_PAD_BOND_FILE, &third) &&
    bond_address_is(BT_PAD_SECOND_BOND_FILE, &second), test, "a new pairing takes its place");
}

static void test_random_files(void) {
  const char *test = "files";
  begin();
  int wrong = 0;
  static const struct pad_kit *const kits[] = {&first, &second, &third};
  for (int i = 0; i < FILE_ACTIONS; i++) {
    const struct pad_kit *kit = kits[next_random(3)];
    const uint32_t action = next_random(4);
    if (action == 0 && !number_of(kit)) pair_pad(kit);
    if (action == 1) command("pad-forget %s", kit->text);
    if (action == 2) command("pad-swap", "");
    int numbers[3];
    for (int k = 0; k < 3; k++) numbers[k] = number_of(kits[k]);
    if (action == 3) start_again();
    for (int k = 0; k < 3; k++) wrong += numbers[k] != number_of(kits[k]);
    int ones = 0;
    int saved = 0;
    for (int k = 0; k < 3; k++) ones += numbers[k] == 1;
    for (int k = 0; k < 3; k++) saved += numbers[k] > 0;
    wrong += ones != (saved > 0);
  }
  expect(!wrong, test, "one Player 1 at all times, and a restart changes no number");
}

static void test_steps_of_both(void) {
  const char *test = "set-up steps";
  begin();
  const uint8_t one = pair_pad(&first);
  const uint8_t two = pair_pad(&second);
  uint8_t simple[12] = {0x3f, 0, 0, 8};
  send_report(one, first.address, simple, sizeof simple);
  send_report(two, second.address, simple, sizeof simple);
  bt_pad_tick(monotonic_ms());
  uint8_t reply[49] = {0x21, 0, 0x90};
  reply[13] = 0x80;
  reply[14] = BT_SWITCH_SUBCOMMAND_DEVICE_INFO;
  const int before = fake.sends;
  send_report(one, first.address, reply, sizeof reply);
  bt_pad_tick(monotonic_ms());
  bt_pad_tick(monotonic_ms());
  expect(fake.sends == before + 1, test, "a reply moves its own pad on, not the other");
}

static void *close_the_link(void *argument) {
  (void)argument;
  fake_link_closes(handle_to_close);
  return NULL;
}

static void close_before_this_send(void) {
  if (!close_at_send) return;
  close_at_send = 0;
  pthread_create(&closer, NULL, close_the_link, NULL);
  usleep(SEND_HELD_US);
}

static void test_close_during_a_send(void) {
  const char *test = "close during a send";
  begin();
  const uint8_t one = pair_pad(&first);
  const uint8_t two = pair_pad(&second);
  handle_to_close = one;
  close_at_send = 1;
  press(one, first.address, A | RIGHT);
  pthread_join(closer, NULL);
  expect(heard.buttons[0] == 0 && !heard.keys[0][UI_KEY_RIGHT], test,
    "nothing stays down after the close");
  fake_classic_link_opens(first.address);
  press(two, second.address, L);
  handle_to_close = two;
  close_at_send = 1;
  press(one, first.address, A);
  pthread_join(closer, NULL);
  expect(heard.buttons[1] == 0 && heard.buttons[0] == A, test,
    "a report of one pad brings back no button of the other");
}

static void test_messages_fit(void) {
  const char *test = "messages";
  char names[2][BT_NAME_BYTES];
  memset(names[0], 'x', sizeof names[0]);
  names[0][BT_NAME_BYTES - 1] = 0;
  begin();
  pair_pad(&first);
  pair_pad(&second);
  start_again();
  expect(status_has("saved=2"), test, "the status has both");
  char message[BT_MESSAGE_BYTES * 2];
  const int length = snprintf(message, sizeof message,
    "%s1 %s place=2 number=2 connected=1 name=%s", BT_PAD_SAVED_MESSAGE, first.text, names[0]);
  expect(length < BT_MESSAGE_BYTES, test, "the longest name fits");
}

static void test_headphones_and_limit(void) {
  const char *test = "links";
  begin();
  connect_remote();
  pair_pad(&first);
  pair_pad(&second);
  expect(fake_open_links() == FAKE_LINKS - 1, test, "the remote and two pads leave one link free");
}

static void test_two_xbox_pads(void) {
  const char *test = "two Xbox pads";
  const uint32_t south = 1u << BT_PAD_SOUTH;
  begin();
  connect_remote();
  uint8_t one = pair_xbox(&xbox_one);
  uint8_t two = pair_xbox(&xbox_two);
  expect(is_open(&xbox_one) && is_open(&xbox_two) && one != two, test, "both are connected");
  expect(number_of(&xbox_one) == 1 && number_of(&xbox_two) == 2, test, "each has its number");
  expect(bond_key_is(BT_PAD_BOND_FILE, xbox_one.key) &&
    bond_key_is(BT_PAD_SECOND_BOND_FILE, xbox_two.key), test, "each file has its own key");
  for (int round = 0; round < 2; round++) {
    press_xbox(one, &xbox_one, 1);
    expect(heard.buttons[0] == south && heard.buttons[1] == 0, test, "A on the first pad");
    press_xbox(two, &xbox_two, 1);
    press_xbox(one, &xbox_one, 0);
    expect(heard.buttons[0] == 0 && heard.buttons[1] == south, test, "A on the second pad");
    press_xbox(two, &xbox_two, 0);
    if (round) break;
    start_again();
    connect_remote();
    expect(fake_device_of_address(xbox_one.address)->background &&
      fake_device_of_address(xbox_two.address)->background, test,
      "after a restart the stack listens for both");
    two = fake_link_opens(xbox_two.address);
    one = fake_link_opens(xbox_one.address);
  }
  press_remote(0x42);
  expect(bt.held[FROM_REMOTE].key == UI_KEY_UP, test, "the remote works beside them");
  command("pad-forget %s", xbox_one.text);
  expect(is_open(&xbox_two) && fake_slot_of_address(remote), test,
    "Forget leaves the other pad and the remote");
}

static void test_choice_waits_for_the_stage(void) {
  const char *test = "choice during a search";
  for (int ble = 0; ble < 2; ble++) {
    begin();
    search_as_far_as(ble);
    const int scans = fake.scans;
    start_pair(&first);
    expect(!fake.aborts && !fake.opens, test, "the stage goes on and no link opens");
    expect(told("pairing=1") && told("result=none"), test, "the TV shows the pairing");
    expect(bt_pad_is_busy(), test, "no repair restart can come between");
    tick();
    expect(!fake.opens, test, "a tick before the end opens nothing");
    fake_search_ends();
    expect(!fake.opens && told("pairing=1"), test, "the event itself opens nothing");
    tick();
    expect(fake.opens == 1 && !fake.early_opens && !fake.aborts, test, "the next tick opens");
    tick();
    expect(fake.scans == scans && fake.opens == 1, test, "no next stage starts");
    finish_pairing_of(&first, fake_classic_link_opens(first.address));
    expect(number_of(&first) == 1 && is_open(&first) && told("pairing=0") &&
      told("result=paired"), test, "the pad pairs");
  }
}

static void test_choice_after_the_stage(void) {
  const char *test = "choice after a stage";
  for (int ble = 0; ble < 2; ble++) {
    begin();
    search_as_far_as(ble);
    fake_search_ends();
    const int scans = fake.scans;
    start_pair(&first);
    expect(fake.opens == 1 && !fake.aborts && !fake.early_opens, test, "it opens at once");
    tick();
    expect(fake.scans == scans, test, "a stage that was due does not start");
    expect(told("searching=0") && told("pairing=1"), test, "the TV shows the pairing only");
  }
}

static void test_pairing_time_counts_from_the_open(void) {
  const char *test = "40 s from the open";
  begin();
  search_as_far_as(1);
  const long long chosen = monotonic_ms();
  start_pair(&first);
  usleep(WAIT_BEFORE_END_US);
  fake_search_ends();
  tick();
  bt_pad_tick(chosen + PAD_LIMIT_MS + 20);
  expect(told("pairing=1"), test, "the wait takes nothing from it");
  bt_pad_tick(monotonic_ms() + PAD_WAIT_MS);
  bt_pad_publish();
  expect(told("pairing=0") && told("result=failed"), test, "then it ends");
}

static void test_end_that_never_comes(void) {
  const char *test = "no end event";
  begin();
  search_as_far_as(1);
  start_pair(&first);
  bt_pad_tick(monotonic_ms() + PAD_WAIT_MS);
  expect(!fake.opens && fake.aborts == 1, test, "no link opens and the search stops");
  expect(told("pairing=0") && told("searching=0") && told("result=failed"), test,
    "the TV hears it with no further command");
  fake_search_ends();
  tick();
  expect(!fake.opens && told("result=failed"), test, "a late end changes nothing");
  search_as_far_as(1);
  start_pair(&first);
  fake_search_ends();
  tick();
  expect(fake.opens == 1 && !fake.early_opens, test, "a new search and choice work");
}

static void test_back_during_the_wait(void) {
  const char *test = "Back during the wait";
  for (int ble = 0; ble < 2; ble++) {
    for (int saved = 0; saved < 2; saved++) {
      begin();
      if (saved) fake_link_closes(pair_pad(&first));
      const int opens = fake.opens;
      search_as_far_as(ble);
      struct fake_key *key = fake_key_of(first.address);
      key->kept = 1;
      const int scans = fake.scans;
      start_pair(&first);
      command("pad-cancel", "");
      expect(!fake.aborts && told("pairing=0") && told("searching=1") && told("result=none"),
        test, "the search goes on");
      expect(key->kept && number_of(&first) == saved, test, "nothing is removed");
      if (saved) expect(bond_key_is(BT_PAD_BOND_FILE, first.key), test, "the file stays");
      fake_search_ends();
      tick();
      expect(fake.opens == opens, test, "no link opens");
      expect(fake.scans == scans + !ble, test, "the BLE stage follows the classic one");
      start_pair(&first);
      if (!ble) fake_search_ends();
      tick();
      expect(fake.opens == opens + 1 && !fake.early_opens, test, "a second choice works");
    }
  }
  begin();
  search_as_far_as(1);
  start_pair(&first);
  command("pad-cancel", "");
  command("pad-cancel", "");
  expect(fake.aborts == 1 && told("searching=0"), test, "the second Back stops the search");
  fake_search_ends();
  tick();
  expect(!fake.opens, test, "and nothing opens after it");
}

static void test_second_choice_during_the_wait(void) {
  const char *test = "second choice";
  begin();
  search_as_far_as(1);
  start_pair(&first);
  start_pair(&second);
  start_pair(&first);
  const int scans = fake.scans;
  command("pad-search", "");
  expect(!fake.aborts && fake.scans == scans && told("pairing=1"), test, "it changes nothing");
  fake_search_ends();
  command("pad-search", "");
  expect(fake.scans == scans, test, "no search starts between the end and the open");
  tick();
  expect(fake.opens == 1 && fake_slot_of_address(first.address) &&
    !fake_slot_of_address(second.address), test, "the first choice opens");
}

static void test_forget_during_the_wait(void) {
  const char *test = "forget during the wait";
  for (int chosen = 0; chosen < 2; chosen++) {
    begin();
    fake_link_closes(pair_pad(&first));
    const int opens = fake.opens;
    search_as_far_as(1);
    const struct pad_kit *wanted = chosen ? &first : &second;
    start_pair(wanted);
    command("pad-forget %s", first.text);
    expect(!number_of(&first) && !fake.aborts, test, "the saved pad goes");
    fake_search_ends();
    tick();
    expect(fake.opens == opens + !chosen, test, "only the other choice opens");
    if (chosen) continue;
    finish_pairing_of(&second, fake_classic_link_opens(second.address));
    expect(number_of(&second) == 1 && bond_address_is(BT_PAD_BOND_FILE, &second), test,
      "it takes the first place");
  }
}

static void test_remote_pairs_during_the_wait(void) {
  const char *test = "remote during the wait";
  for (int ended = 0; ended < 2; ended++) {
    begin();
    search_as_far_as(1);
    bsa_event_fn *pad_search = fake.scan_callback;
    start_pair(&first);
    if (ended) fake_search_ends();
    handle_command("pair");
    expect(fake.aborts == !ended && told("pairing=0") && told("result=remote_busy"), test,
      "the choice goes");
    pad_search(BSA_DISC_CMPL_EVT, NULL);
    tick();
    expect(!fake.opens && told("result=remote_busy"), test, "no link opens later");
    handle_command("cancel");
  }
}

static void test_saved_pad_connects_during_the_wait(void) {
  const char *test = "the chosen pad connects by itself";
  for (int leaves = 0; leaves < 2; leaves++) {
    begin();
    fake_link_closes(pair_pad(&first));
    const int opens = fake.opens;
    search_as_far_as(1);
    start_pair(&first);
    const uint8_t handle = fake_classic_link_opens(first.address);
    press(handle, first.address, A);
    expect(heard.buttons[0] == A, test, "its buttons count");
    if (leaves) fake_link_closes(handle);
    fake_search_ends();
    tick();
    expect(fake.opens == opens + leaves, test, "it opens only when the pad is off again");
    if (leaves) continue;
    expect(is_open(&first) && told("pairing=0") && told("result=paired"), test, "it is paired");
    expect(bond_key_is(BT_PAD_BOND_FILE, first.key), test, "with its key");
  }
}

static void test_other_pad_during_the_wait(void) {
  const char *test = "the other pad during the wait";
  begin();
  const uint8_t one = pair_pad(&first);
  search_as_far_as(1);
  start_pair(&second);
  fake_link_closes(one);
  fake_classic_link_opens(first.address);
  fake_search_ends();
  tick();
  finish_pairing_of(&second, fake_classic_link_opens(second.address));
  expect(number_of(&first) == 1 && number_of(&second) == 2 && is_open(&first) &&
    is_open(&second), test, "both work");
}

static void test_third_pad_after_the_wait(void) {
  const char *test = "no place after the wait";
  begin();
  pair_pad(&first);
  fake_link_closes(pair_pad(&second));
  const int opens = fake.opens;
  FILE *flag = open_test_flag();
  if (flag) fclose(flag);
  command("pad-scan", "");
  start_pair(&third);
  fake_search_ends();
  tick();
  expect(fake.opens == opens && told("pairing=0") && told("result=failed"), test, "it is refused");
  expect(number_of(&first) == 1 && number_of(&second) == 2, test, "both saved pads stay");
  remove_test_flag();
}

static void test_restart_during_the_wait(void) {
  const char *test = "restart during the wait";
  begin();
  fake_link_closes(pair_pad(&first));
  search_as_far_as(1);
  start_pair(&first);
  start_again();
  bt_pad_publish();
  tick();
  expect(!fake.opens && told("pairing=0") && told("searching=0"), test, "the choice is gone");
  expect(number_of(&first) == 1 && bond_key_is(BT_PAD_BOND_FILE, first.key), test,
    "the saved pad stays");
}

static void test_refused_link_after_the_wait(void) {
  const char *test = "pad that is off after the wait";
  begin();
  search_as_far_as(1);
  start_pair(&first);
  fake_search_ends();
  tick();
  fake_link_fails(first.address, FAKE_NOT_THERE);
  expect(told("pairing=0") && told("result=failed"), test, "the usual failure");
  begin();
  search_as_far_as(1);
  start_pair(&first);
  fake_search_ends();
  fake.open_always = FAKE_ALLOCATION_FAILED;
  tick();
  expect(told("pairing=0") && told("result=failed"), test, "a refused open reaches the TV");
}

static void test_ble_pad_after_the_wait(void) {
  const char *test = "Low Energy pad in a wait";
  begin();
  command("pad-search", "");
  fake_search_ends();
  tick();
  see_pad(&xbox_one, BT_DEVICE_TYPE_BLE, XBOX_NAME);
  command("pad-pair %s", xbox_one.text);
  fake_search_ends();
  tick();
  tick();
  expect(fake.opens == 1 && !fake.early_opens &&
    fake_link_opens(xbox_one.address) != FAKE_NO_HANDLE, test, "it still opens as Low Energy");
}

static void test_exits_between_the_end_and_the_tick(void) {
  const char *test = "between the end and the tick";
  for (int way = 0; way < 2; way++) {
    begin();
    fake_link_closes(pair_pad(&first));
    const int opens = fake.opens;
    search_as_far_as(0);
    start_pair(&first);
    const int scans = fake.scans;
    fake_search_ends();
    command(way ? "pad-forget %s" : "pad-cancel", way ? first.text : "");
    tick();
    expect(fake.opens == opens && fake.scans == scans && told("pairing=0"), test,
      "nothing opens and no stage starts");
    expect(number_of(&first) == !way, test, "only Forget removes the pad");
  }
}

static void test_only_listed_pad_connects_by_itself(void) {
  const char *test = "the only pad on the list connects";
  begin();
  fake_link_closes(pair_pad(&first));
  command("pad-search", "");
  see_pad(&first, BSA_DEVICE_TYPE_BREDR, "Pro Controller");
  const int scans = fake.scans;
  start_pair(&first);
  fake_classic_link_opens(first.address);
  fake_search_ends();
  expect(!told("result=not_found"), test, "the end does not say that none was found");
  tick();
  tick();
  expect(told("result=paired") && fake.scans == scans, test, "it is paired with no more search");
}

static void test_limit_with_a_saved_pad(void) {
  const char *test = "no end event with a saved pad";
  begin();
  fake_link_closes(pair_pad(&first));
  search_as_far_as(1);
  struct fake_key *key = fake_key_of(first.address);
  key->kept = 1;
  start_pair(&first);
  bt_pad_tick(monotonic_ms() + PAD_WAIT_MS);
  expect(key->kept && fake_slot_of_address(first.address) && number_of(&first) == 1 &&
    bond_key_is(BT_PAD_BOND_FILE, first.key), test, "the pad and its key stay");
  fake_classic_link_opens(first.address);
  expect(is_open(&first), test, "and it connects");
}

static void test_unanswered_call_is_repeated(void) {
  const char *test = "call with no answer";
  for (int saved = 0; saved < 2; saved++) {
    for (int answered_call = 2; answered_call < 5; answered_call++) {
      begin();
      if (saved) fake_link_closes(pair_pad(&first));
      const int opens = fake.opens;
      search_as_far_as(1);
      const int scans = fake.scans;
      start_pair(&first);
      fake_search_ends();
      tick();
      messages_without_pairing = 0;
      for (int call = 1; call < answered_call; call++) {
        fake_link_fails(first.address, NO_ANSWER);
        expect(fake.opens == opens + call, test, "the event itself calls nothing");
        tick();
        expect(fake.opens == opens + call + 1, test, "the next tick calls again");
      }
      expect(!messages_without_pairing && told("result=none"), test, "the TV page stays");
      expect(fake.scans == scans && !fake.aborts && bt_pad_is_busy(), test, "no search runs");
      struct pad_kit fresh = first;
      fresh.key[3] = 55;
      finish_pairing_of(&fresh, fake_classic_link_opens(first.address));
      expect(is_open(&first) && number_of(&first) == 1 && told("result=paired") &&
        bond_key_is(BT_PAD_BOND_FILE, fresh.key), test, "a later call pairs");
      tick();
      expect(fake.opens == opens + answered_call, test, "and no call follows");
    }
  }
}

static void test_calls_end_at_the_limit(void) {
  const char *test = "limit of the calls";
  for (int between = 0; between < 2; between++) {
    begin();
    fake_link_closes(pair_pad(&first));
    const int opens = fake.opens;
    const long long began = monotonic_ms();
    start_pair(&first);
    usleep(WAIT_BEFORE_END_US);
    fake_link_fails(first.address, NO_ANSWER);
    tick();
    bt_pad_tick(began + PAD_LIMIT_MS - 10);
    expect(told("pairing=1") && fake.opens == opens + 2, test, "before it the calls go on");
    if (between) fake_link_fails(first.address, NO_ANSWER);
    bt_pad_tick(began + PAD_LIMIT_MS + WAIT_BEFORE_END_US / 2000);
    expect(told("pairing=0") && told("result=failed"), test, "it counts from the first call");
    tick();
    expect(fake.opens == opens + 2, test, "no call starts after it");
    expect(number_of(&first) == 1 && fake_slot_of_address(first.address) &&
      bond_key_is(BT_PAD_BOND_FILE, first.key), test, "the saved pad and its key are back");
    fake_classic_link_opens(first.address);
    expect(is_open(&first), test, "and it connects");
  }
}

static void test_other_errors_are_not_repeated(void) {
  const char *test = "another error";
  static const uint16_t errors[] = {FAKE_NOT_THERE, HID_SECURITY_FAILED, FAKE_LINK_TABLE_FULL};
  for (size_t i = 0; i < sizeof errors / sizeof errors[0]; i++) {
    begin();
    start_pair(&first);
    fake_link_fails(first.address, NO_ANSWER);
    tick();
    fake_link_fails(first.address, errors[i]);
    expect(told("pairing=0") && told("result=failed"), test, "it ends the pairing");
    tick();
    expect(fake.opens == 2, test, "no call follows");
  }
  begin();
  start_pair(&first);
  fake_link_fails(first.address, NO_ANSWER);
  fake.open_always = FAKE_ALLOCATION_FAILED;
  tick();
  expect(told("pairing=0") && told("result=failed"), test, "a refused repeat ends it too");
}

static void test_exits_of_repeated_calls(void) {
  const char *test = "exit of the calls";
  static const char *const ways[] = {"pad-cancel", "pad-forget E4:17:D8:00:00:F1", "pair"};
  for (int way = 0; way < 3; way++) {
    for (int saved = 0; saved < 2; saved++) {
      for (int between = 0; between < 2; between++) {
        begin();
        if (saved) fake_link_closes(pair_pad(&first));
        start_pair(&first);
        fake_link_fails(first.address, NO_ANSWER);
        tick();
        const int opens = fake.opens;
        if (between) fake_link_fails(first.address, NO_ANSWER);
        handle_command(ways[way]);
        if (!between) fake_link_fails(first.address, NO_ANSWER);
        tick();
        tick();
        expect(fake.opens == opens && told("pairing=0"), test, "no call follows");
        expect(number_of(&first) == (saved && way != 1), test, "only Forget removes a saved pad");
        expect(!!fake_slot_of_address(first.address) == (saved && way != 1), test,
          "the library has the same pads as the box");
        handle_command("cancel");
      }
    }
  }
}

static void test_others_during_repeated_calls(void) {
  const char *test = "others during the calls";
  for (int between = 0; between < 2; between++) {
    begin();
    const uint8_t one = pair_pad(&first);
    const int opens = fake.opens;
    start_pair(&second);
    fake_link_fails(second.address, NO_ANSWER);
    if (!between) tick();
    const int scans = fake.scans;
    start_pair(&third);
    command("pad-search", "");
    tick();
    expect(fake.scans == scans && fake.opens == opens + 2 &&
      !fake_slot_of_address(third.address), test, "a second choice and a search change nothing");
    press(one, first.address, A);
    expect(heard.buttons[0] == A && is_open(&first), test, "the connected pad goes on");
    finish_pairing_of(&second, fake_classic_link_opens(second.address));
    expect(number_of(&second) == 2, test, "the chosen pad pairs");
  }
}

static void test_saved_pad_connects_between_calls(void) {
  const char *test = "own connection between two calls";
  begin();
  fake_link_closes(pair_pad(&first));
  start_pair(&first);
  const int opens = fake.opens;
  fake_link_fails(first.address, NO_ANSWER);
  fake_classic_link_opens(first.address);
  tick();
  expect(is_open(&first) && told("result=paired") && fake.opens == opens, test,
    "it is paired with no further call");
  press(fake_slot_of_address(first.address)->handle, first.address, A);
  expect(heard.buttons[0] == A, test, "its buttons count");
}

static void test_same_pad_again_after_back(void) {
  const char *test = "the same pad after Back";
  begin();
  start_pair(&first);
  command("pad-cancel", "");
  start_pair(&first);
  const int opens = fake.opens;
  fake_link_fails(first.address, NO_ANSWER);
  tick();
  expect(fake.opens == opens + 1 && told("pairing=1"), test, "a late answer is no failure");
}

static void test_ble_call_is_repeated(void) {
  const char *test = "Low Energy call with no answer";
  begin();
  find_pad(&xbox_one, BT_DEVICE_TYPE_BLE, XBOX_NAME);
  command("pad-pair %s", xbox_one.text);
  fake_link_fails(xbox_one.address, NO_ANSWER);
  tick();
  expect(fake.opens == 2 && fake_link_opens(xbox_one.address) != FAKE_NO_HANDLE, test,
    "the second call is a Low Energy one too");
}

static void test_every_order_of_the_wait(void) {
  enum { END, TICK, BACK, CHOOSE, CHOOSE_OTHER, LINK, STEPS };
  int order[STEPS] = {END, TICK, BACK, CHOOSE, CHOOSE_OTHER, LINK};
  int counts[STEPS] = {0};
  int wrong = 0;
  for (int at = 0; at < STEPS;) {
    begin();
    fake_link_closes(pair_pad(&first));
    search_as_far_as(1);
    start_pair(&first);
    const int opens = fake.opens;
    for (int i = 0; i < STEPS; i++) {
      if (order[i] == END && fake.searching) fake_search_ends();
      if (order[i] == TICK) tick();
      if (order[i] == BACK) command("pad-cancel", "");
      if (order[i] == CHOOSE) start_pair(&first);
      if (order[i] == CHOOSE_OTHER) start_pair(&second);
      if (order[i] == LINK && !is_open(&first)) fake_classic_link_opens(first.address);
    }
    if (fake.searching) fake_search_ends();
    tick();
    command("pad-cancel", "");
    bt_pad_publish();
    wrong += fake.early_opens || fake.opens > opens + 2 || !told("pairing=0") ||
      !told("searching=0") || number_of(&first) != 1 || !there(BT_PAD_BOND_FILE);
    while (at < STEPS && counts[at] >= at) counts[at++] = 0;
    if (at == STEPS) break;
    const int from = at % 2 ? counts[at] : 0;
    const int kept = order[from];
    order[from] = order[at];
    order[at] = kept;
    counts[at]++;
    at = 0;
  }
  expect(!wrong, "every order", "no link opens early and the saved pad stays");
}

static void search_as_far_as(int ble) {
  command("pad-search", "");
  see_pad(&first, BSA_DEVICE_TYPE_BREDR, "Pro Controller");
  see_pad(&second, BSA_DEVICE_TYPE_BREDR, "Pro Controller");
  if (!ble) return;
  fake_search_ends();
  tick();
}

static void tick(void) {
  bt_pad_tick(monotonic_ms());
}

static int told(const char *field) {
  return strstr(state_message, field) != NULL;
}

static FILE *open_test_flag(void) {
  char path[PATH_BYTES];
  data_path(path, BT_PAD_FLAG_FILE);
  return fopen(path, "w");
}

static void remove_test_flag(void) {
  char path[PATH_BYTES];
  data_path(path, BT_PAD_FLAG_FILE);
  unlink(path);
}

static void find_pad(const struct pad_kit *pad, uint8_t device_type, const char *name) {
  command("pad-cancel", "");
  command("pad-search", "");
  see_pad(pad, device_type, name);
  fake_search_ends();
}

static void see_pad(const struct pad_kit *pad, uint8_t device_type, const char *name) {
  struct bsa_disc_new found;
  memset(&found, 0, sizeof found);
  memcpy(found.bd_addr, pad->address, BT_ADDRESS_BYTES);
  memcpy(found.class_of_device, pad_class, BT_CLASS_BYTES);
  found.device_type = device_type;
  snprintf(found.name, sizeof found.name, "%s", name);
  fake_key_of(pad->address)->heard = 1;
  fake.scan_callback(BSA_DISC_NEW_EVT, &found);
}

static void give_ble_key(const struct pad_kit *pad, uint8_t type, uint8_t mark) {
  union bsa_sec_msg key;
  memset(&key, 0, sizeof key);
  memcpy(key.ble_key.bd_addr, pad->address, BT_ADDRESS_BYTES);
  key.ble_key.key_type = type;
  memcpy(key.ble_key.key_value, pad->key, sizeof pad->key);
  if (type != BT_KEY_PENC) key.ble_key.key_value[0] = type;
  key.ble_key.key_value[15] = mark;
  security_event(BSA_SEC_BLE_KEY_EVT, &key);
}

static uint8_t pair_xbox(const struct pad_kit *pad) {
  find_pad(pad, BT_DEVICE_TYPE_BLE, XBOX_NAME);
  command("pad-pair %s", pad->text);
  give_ble_key(pad, BT_KEY_PENC, pad->key[15]);
  const uint8_t handle = fake_link_opens(pad->address);
  union bsa_hh_msg descriptor;
  memset(&descriptor, 0, sizeof descriptor);
  descriptor.dscpinfo.handle = handle;
  descriptor.dscpinfo.dscpdata.length = sizeof xbox_series_map;
  memcpy(descriptor.dscpinfo.dscpdata.data, xbox_series_map, sizeof xbox_series_map);
  descriptor.dscpinfo.peerinfo.vendor_id = XBOX_VENDOR;
  descriptor.dscpinfo.peerinfo.product_id = XBOX_PRODUCT;
  hid_event(BSA_HH_GET_DSCPINFO_EVT, &descriptor);
  return handle;
}

static void press_xbox(uint8_t handle, const struct pad_kit *pad, int south) {
  const uint8_t report[17] = {0x01, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0, 0, 0, 0,
    south ? 0x01 : 0};
  send_report(handle, pad->address, report, sizeof report);
}

static int hearing_buttons(int place, uint32_t buttons) {
  close_before_this_send();
  if (sends_fail) return 0;
  heard.buttons[place] = buttons;
  return 1;
}

static void hearing_key(int place, const char *name, int pressed) {
  close_before_this_send();
  heard.keys[place][bt_keymap_key_by_name(name)] = pressed;
  send_pad_key(place, name, pressed);
}

static int hearing_message(const char *message) {
  pads_found += !strncmp(message, BT_PAD_FOUND_MESSAGE, strlen(BT_PAD_FOUND_MESSAGE));
  if (!strncmp(message, BT_PAD_STATE_MESSAGE, strlen(BT_PAD_STATE_MESSAGE))) {
    snprintf(state_message, sizeof state_message, "%s", message);
    messages_without_pairing += !told("pairing=1");
  }
  return 1;
}

static int listen_as_the_tv(void) {
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  snprintf(address.sun_path, sizeof address.sun_path, "%s/%s", run_directory, BT_UI_SOCKET);
  unlink(address.sun_path);
  const int tv = socket(AF_UNIX, SOCK_DGRAM, 0);
  if (tv < 0 || bind(tv, (struct sockaddr *)&address, sizeof address)) return -1;
  return tv;
}

static void hear_the_tv(int tv) {
  uint32_t code;
  while (remote_pop_code(&code)) {}
  char message[BT_MESSAGE_BYTES];
  for (;;) {
    const ssize_t got = recv(tv, message, sizeof message - 1, MSG_DONTWAIT);
    if (got <= 0) return;
    message[got] = 0;
    if (!bluetooth_queue_key(message)) bluetooth_note_pad_buttons(message);
  }
}

static int key_heard(enum ui_key key, int released, int place) {
  uint32_t code;
  int found = 0;
  while (remote_pop_code(&code)) {
    found |= remote_translate(code) == key && remote_code_is_release(code) == released &&
      remote_code_pad(code) == place;
  }
  return found;
}

static void begin(void) {
  memset(&fake, 0, sizeof fake);
  snprintf(run_directory, sizeof run_directory, "build/tests/two-pads");
  snprintf(data_directory, sizeof data_directory, "build/tests/two-pads");
  mkdir(run_directory, 0755);
  remove_files();
  start_again();
}

static void start_again(void) {
  struct fake_key keys[FAKE_KEYS];
  memcpy(keys, fake.keys, sizeof keys);
  const int later = fake.closes_come_later;
  memset(&fake, 0, sizeof fake);
  memcpy(fake.keys, keys, sizeof keys);
  fake.closes_come_later = later;
  memset(&heard, 0, sizeof heard);
  bt = (struct service){.lock = PTHREAD_MUTEX_INITIALIZER, .available = 1, .result = "none",
    .battery = -1};
  const struct bt_pad_sinks sinks = {hearing_key, hearing_buttons, hearing_message};
  bt_pad_init(run_directory, data_directory, remote_owns_link, &sinks);
  bt_pad_restore();
}

static void connect_remote(void) {
  bt.paired = 1;
  memcpy(bt.bond.address, remote, BT_ADDRESS_BYTES);
  bt.bond.device_type = BT_DEVICE_TYPE_BLE;
  add_bonded_device(&bt.bond);
  fake_link_opens(remote);
}

static uint8_t pair_pad(const struct pad_kit *pad) {
  start_pair(pad);
  const uint8_t handle = fake_classic_link_opens(pad->address);
  finish_pairing_of(pad, handle);
  return handle;
}

static void finish_pairing_of(const struct pad_kit *pad, uint8_t handle) {
  give_key(pad);
  read_descriptor(handle);
}

static void start_pair(const struct pad_kit *pad) {
  fake_key_of(pad->address)->bredr = 1;
  command("pad-pair %s", pad->text);
}

static void give_key(const struct pad_kit *pad) {
  union bsa_sec_msg message;
  memset(&message, 0, sizeof message);
  memcpy(message.auth_cmpl.bd_addr, pad->address, BT_ADDRESS_BYTES);
  message.auth_cmpl.success = 1;
  message.auth_cmpl.key_present = 1;
  memcpy(message.auth_cmpl.key, pad->key, sizeof pad->key);
  security_event(BSA_SEC_AUTH_CMPL_EVT, &message);
}

static void read_descriptor(uint8_t handle) {
  union bsa_hh_msg message;
  memset(&message, 0, sizeof message);
  message.dscpinfo.handle = handle;
  message.dscpinfo.dscpdata.length = SWITCH_DESCRIPTOR_BYTES;
  message.dscpinfo.peerinfo.vendor_id = BT_SWITCH_VENDOR;
  message.dscpinfo.peerinfo.product_id = BT_SWITCH_PRO_PRODUCT;
  hid_event(BSA_HH_GET_DSCPINFO_EVT, &message);
}

static void send_report(uint8_t handle, const uint8_t *address, const uint8_t *report,
  uint16_t length) {
  uint8_t bytes[8 + 14 + REPORT_BYTES] = {0};
  bytes[8 + 2] = handle;
  memcpy(bytes + 8 + 3, address, BT_ADDRESS_BYTES);
  bytes[8 + 12] = (uint8_t)length;
  bytes[8 + 13] = (uint8_t)(length >> 8);
  memcpy(bytes + 8 + 14, report, length);
  hid_report(bytes);
}

static void press(uint8_t handle, const uint8_t *address, uint32_t buttons) {
  uint8_t report[49] = {0x30, 0, 0x90, 0, 0, 0, 0x00, 0x08, 0x80, 0x00, 0x08, 0x80};
  if (buttons & A) report[3] |= 0x08;
  if (buttons & RIGHT) report[5] |= 0x04;
  if (buttons & L) report[5] |= 0x40;
  send_report(handle, address, report, sizeof report);
}

static void press_remote(uint8_t usage) {
  const uint8_t report[] = {BT_REPORT_CONSUMER, usage, 0, 0, 0, 0, 0, 0, 0};
  send_report(fake_device_of_address(remote)->handle, remote, report, sizeof report);
}

static void command(const char *format, const char *text) {
  char line[BT_MESSAGE_BYTES];
  if (*text) snprintf(line, sizeof line, format, text);
  else snprintf(line, sizeof line, "%s", format);
  bt_pad_command(line, 1, 0);
}

static size_t read_file(const char *file, uint8_t *bytes, size_t size) {
  char path[PATH_BYTES];
  data_path(path, file);
  FILE *stream = fopen(path, "rb");
  const size_t got = stream ? fread(bytes, 1, size, stream) : 0;
  if (stream) fclose(stream);
  return got;
}

static int bond_address_is(const char *file, const struct pad_kit *pad) {
  uint8_t bytes[BOX_BOND_BYTES + 1];
  return read_file(file, bytes, sizeof bytes) == BOX_BOND_BYTES &&
    !memcmp(bytes + 8, pad->address, BT_ADDRESS_BYTES);
}

static int bond_key_is(const char *file, const uint8_t *key) {
  uint8_t bytes[BOX_BOND_BYTES + 1];
  const size_t got = read_file(file, bytes, sizeof bytes);
  for (size_t at = 0; at + 16 <= got; at++) {
    if (!memcmp(bytes + at, key, 16)) return 1;
  }
  return 0;
}

static int there(const char *file) {
  char path[PATH_BYTES];
  data_path(path, file);
  return access(path, F_OK) == 0;
}

static void remove_files(void) {
  static const char *const names[] = {BT_PAD_BOND_FILE, BT_PAD_SECOND_BOND_FILE,
    BT_PAD_SWAPPED_FILE, BT_PAD_STATUS_FILE};
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    char path[PATH_BYTES];
    data_path(path, names[i]);
    unlink(path);
  }
}

static void copy_bond(const char *from, const char *to) {
  uint8_t bytes[BOX_BOND_BYTES];
  const size_t got = read_file(from, bytes, sizeof bytes);
  char path[PATH_BYTES];
  data_path(path, to);
  FILE *stream = fopen(path, "wb");
  if (!stream) return;
  fwrite(bytes, 1, got, stream);
  fclose(stream);
}

static int status_line(const struct pad_kit *pad, char *line, size_t size) {
  char lower[18];
  bt_address_format(pad->address, lower, sizeof lower);
  bt_pad_command("pad-status", 1, 0);
  char path[PATH_BYTES];
  run_path(path, BT_PAD_STATUS_FILE);
  FILE *file = fopen(path, "r");
  int found = 0;
  while (file && !found && fgets(line, (int)size, file)) {
    found = !strncmp(line, "pad=", 4) && strstr(line, lower) != NULL;
  }
  if (file) fclose(file);
  return found;
}

static int number_of(const struct pad_kit *pad) {
  char line[256];
  if (!status_line(pad, line, sizeof line)) return 0;
  return atoi(strstr(line, "player=") + 7);
}

static int is_open(const struct pad_kit *pad) {
  char line[256];
  return status_line(pad, line, sizeof line) && strstr(line, "connected=1") != NULL;
}

static int status_has(const char *text) {
  char line[256];
  char path[PATH_BYTES];
  bt_pad_command("pad-status", 1, 0);
  run_path(path, BT_PAD_STATUS_FILE);
  FILE *file = fopen(path, "r");
  int found = 0;
  while (file && !found && fgets(line, sizeof line, file)) found = strstr(line, text) != NULL;
  if (file) fclose(file);
  return found;
}

static uint32_t next_random(uint32_t limit) {
  random_state = random_state * 1664525u + 1013904223u;
  return (random_state >> 16) % limit;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("bt_two_pads_test: %s: %s\n", test, what);
}
