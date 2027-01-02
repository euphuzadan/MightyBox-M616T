#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "monotonic.h"

static void pass_ms(int64_t milliseconds);

#define usleep(microseconds) pass_ms((microseconds) / 1000)
#include "tv_cec.c"
#undef usleep

#define SECOND_MS INT64_C(1000)
#define MINUTE_MS (60 * SECOND_MS)
#define BOX_AT_MS (30 * MINUTE_MS)
#define SAID_OFF_WITHIN_MS (35 * SECOND_MS)
#define PATH_COUNT (sizeof paths / sizeof paths[0])
#define SEND_REFUSED -2
#define RECEIVER 0x5
#define PLAYER 0x4
#define NO_ANSWER -1
#define LIFE_COUNT (sizeof life / sizeof life[0])

struct heard {
  uint8_t source;
  uint8_t destination;
  uint8_t bytes[6];
  unsigned length;
};

static const uint8_t box_logical = 0x8;
static const struct heard standby_frame = {0, 0xf, {0x36}, 1};
static const struct heard maker = {0, 0xf, {0x87, 0x00, 0x00, 0xf0}, 4};
static const struct heard ours_chosen = {0, 0xf, {0x86, 0x31, 0x00}, 3};

static const struct heard return_to_box[] = {
  {0, 0xf, {0x87, 0x00, 0x00, 0xf0}, 4},
  {0, 0xf, {0x80, 0x00, 0x00, 0x30, 0x00}, 5},
  {RECEIVER, 0xf, {0x81, 0x31, 0x00}, 3},
  {0, 0xf, {0x86, 0x30, 0x00}, 3},
};

static const struct heard return_to_player[] = {
  {0, 0xf, {0x87, 0x00, 0x00, 0xf0}, 4},
  {0, 0xf, {0x80, 0x00, 0x00, 0x33, 0x00}, 5},
  {0, 0xf, {0x86, 0x33, 0x00}, 3},
  {PLAYER, 0xf, {0x82, 0x33, 0x00}, 3},
  {0, 0x8, {0x46}, 1},
  {0, 0x8, {0x83}, 1},
};

static const struct heard life[] = {
  {0, 0x8, {0x90, 0x00}, 2},
  {0, 0x8, {0x90, 0x02}, 2},
  {0, 0x8, {0x44, 0x01}, 2},
  {0, 0x8, {0x8f}, 1},
  {0, 0x8, {0x83}, 1},
  {0, 0x8, {0x46}, 1},
  {0, 0x8, {0x8c}, 1},
  {0, 0x8, {0x9f}, 1},
  {0, 0xf, {0x82, 0x00, 0x00}, 3},
  {PLAYER, 0xf, {0x82, 0x33, 0x00}, 3},
};

static const struct heard paths[] = {
  {0, 0xf, {0x86, 0x31, 0x00}, 3},
  {0, 0xf, {0x80, 0x30, 0x00, 0x31, 0x00}, 5},
  {0, 0xf, {0x86, 0x33, 0x00}, 3},
  {0, 0xf, {0x85}, 1},
  {0, 0xf, {0x32, 'e', 'n', 'g'}, 4},
};

static int failures;
static int connected;
static int follows;
static int tv_answers;
static int send_result;
static int countdown_first;
static int countdown_ticks;
static int off_requests;
static int wake_requests;
static int sent_standbys;
static int64_t off_requested_ms;

static void test_silent_tv_after_box_start(void);
static void test_silent_tv_later(void);
static void test_no_hdmi_change(void);
static void test_hdmi_change_alone(void);
static void test_monitor(void);
static void test_answers_standby_from_unknown(void);
static void test_answers_on(void);
static void test_each_sign_of_life(void);
static void test_replies_are_no_sign(void);
static void test_use_of_the_box(void);
static void test_directed_standby(void);
static void test_other_device_standby(void);
static void test_setting_off(void);
static void test_setting_off_during_the_wait(void);
static void test_late_frame_after_wake(void);
static void test_off_soon_after_wake(void);
static void test_standby_of_the_box_first(void);
static void test_bedtime_question(void);
static void test_tv_restart(void);
static void test_slow_tv_restart(void);
static void test_path_soon_after_the_frame(void);
static void test_path_to_the_box_later(void);
static void test_path_to_another_input_later(void);
static void test_second_standby_frame(void);
static void test_path_with_a_silent_tv_in_use(void);
static void test_path_just_after_the_off(void);
static void test_path_after_a_standby_frame_in_standby(void);
static void test_real_return_at_once(void);
static void test_failed_sends(void);
static void test_sends_that_work_again(void);
static void test_use_after_the_request(void);
static void test_tv_on_after_the_request(void);
static void test_countdown_for_a_tv_that_stays_on(void);
static void test_real_off_within_the_late_time(void);
static void test_return(void);
static void test_return_to_other_input(void);
static void test_return_after_power_key(void);
static void begin(int64_t now_ms);
static void begin_awake(void);
static void hear(const struct heard *message);
static void hear_all(const struct heard *messages, unsigned count);
static void wait_ms(int64_t milliseconds);
static void wait_for_off(void);
static void note_countdown(void);
static void bounce_hdmi(void);
static void follow_into_standby(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_silent_tv_after_box_start();
  test_silent_tv_later();
  test_no_hdmi_change();
  test_hdmi_change_alone();
  test_monitor();
  test_answers_standby_from_unknown();
  test_answers_on();
  test_each_sign_of_life();
  test_replies_are_no_sign();
  test_use_of_the_box();
  test_directed_standby();
  test_other_device_standby();
  test_setting_off();
  test_setting_off_during_the_wait();
  test_late_frame_after_wake();
  test_off_soon_after_wake();
  test_standby_of_the_box_first();
  test_bedtime_question();
  test_tv_restart();
  test_slow_tv_restart();
  test_path_soon_after_the_frame();
  test_path_to_the_box_later();
  test_path_to_another_input_later();
  test_second_standby_frame();
  test_path_with_a_silent_tv_in_use();
  test_path_just_after_the_off();
  test_path_after_a_standby_frame_in_standby();
  test_real_return_at_once();
  test_failed_sends();
  test_sends_that_work_again();
  test_use_after_the_request();
  test_tv_on_after_the_request();
  test_countdown_for_a_tv_that_stays_on();
  test_real_off_within_the_late_time();
  test_return();
  test_return_to_other_input();
  test_return_after_power_key();
  if (failures) {
    printf("tv_silent_off_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("tv_silent_off_test: all passed\n");
  return 0;
}

static void test_silent_tv_after_box_start(void) {
  const char *test = "silent TV off in the first minute of the box";
  begin(30 * SECOND_MS);
  wait_ms(15 * SECOND_MS);
  hear(&standby_frame);
  bounce_hdmi();
  hear(&maker);
  wait_ms(10 * MINUTE_MS);
  expect(off_requests == 1, test, "the box follows");
  expect(off_requested_ms >= TV_FOLLOW_GUARD_MS &&
    off_requested_ms <= TV_FOLLOW_GUARD_MS + 2 * SECOND_MS, test, "at the end of the guard");
}

static void test_silent_tv_later(void) {
  const char *test = "silent TV off while the box is awake";
  begin_awake();
  const int64_t said_ms = monotonic_ms();
  hear(&standby_frame);
  bounce_hdmi();
  hear(&maker);
  wait_ms(10 * MINUTE_MS);
  expect(off_requests == 1, test, "the box follows once");
  expect(off_requested_ms - said_ms >= TV_FOLLOW_SILENCE_MS &&
    off_requested_ms - said_ms <= SAID_OFF_WITHIN_MS, test, "after the wait and not much later");
  expect(!sent_standbys, test, "the box sends no standby of its own");
}

static void test_no_hdmi_change(void) {
  const char *test = "silent TV off with the HDMI connection kept";
  begin_awake();
  const int64_t said_ms = monotonic_ms();
  hear(&standby_frame);
  wait_ms(10 * MINUTE_MS);
  expect(off_requests == 1 && off_requested_ms - said_ms <= SAID_OFF_WITHIN_MS, test,
    "the box follows in the same time");
}

static void test_hdmi_change_alone(void) {
  const char *test = "HDMI connection that drops and returns";
  begin_awake();
  bounce_hdmi();
  hear(&maker);
  wait_ms(10 * MINUTE_MS);
  expect(!off_requests, test, "the box stays awake");
}

static void test_monitor(void) {
  const char *test = "monitor with no HDMI-CEC";
  begin_awake();
  connected = 0;
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "the box stays awake");
}

static void test_answers_standby_from_unknown(void) {
  const char *test = "TV that says standby, first answer ever";
  begin_awake();
  const struct heard in_standby = {0, 0x8, {0x90, 0x01}, 2};
  hear(&in_standby);
  expect(!off_requests, test, "the answer alone changes nothing");
  hear(&standby_frame);
  hear(&in_standby);
  expect(off_requests == 1, test, "after the standby message it confirms");
}

static void test_answers_on(void) {
  const char *test = "TV that sends standby and stays on";
  begin_awake();
  tv_answers = 0x00;
  wait_ms(2 * MINUTE_MS);
  hear(&standby_frame);
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "its answer keeps the box awake");
}

static void test_each_sign_of_life(void) {
  for (unsigned i = 0; i < LIFE_COUNT; i++) {
    char test[64];
    snprintf(test, sizeof test, "sign of life %02x from %x", life[i].bytes[0], life[i].source);
    begin_awake();
    hear(&standby_frame);
    wait_ms(TV_FOLLOW_SILENCE_MS - 5 * SECOND_MS);
    hear(&life[i]);
    wait_ms(10 * MINUTE_MS);
    expect(!off_requests, test, "keeps the box awake");
    hear(&standby_frame);
    wait_ms(10 * MINUTE_MS);
    expect(off_requests == 1, test, "a later standby message counts again");
  }
}

static void test_replies_are_no_sign(void) {
  const char *test = "replies of a TV in standby";
  const struct heard name = {0, 0x8, {0x47, 'T', 'V'}, 3};
  const struct heard refusal = {0, 0x8, {0x00, 0x8f, 0x01}, 3};
  begin_awake();
  hear(&standby_frame);
  wait_ms(5 * SECOND_MS);
  hear(&maker);
  hear(&name);
  hear(&refusal);
  hear(&standby_frame);
  wait_ms(MINUTE_MS);
  expect(off_requests == 1, test, "the box still follows");
}

static void test_use_of_the_box(void) {
  const char *test = "key on the box remote after the standby message";
  begin_awake();
  hear(&standby_frame);
  wait_ms(20 * SECOND_MS);
  tv_cec_note_use();
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "the box stays awake");
}

static void test_directed_standby(void) {
  const char *test = "standby to the box alone, as at an input change";
  const struct heard directed = {0, 0x8, {0x36}, 1};
  begin_awake();
  hear(&directed);
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "silence is not enough");
}

static void test_other_device_standby(void) {
  const char *test = "standby from the receiver or the player";
  const struct heard receiver = {RECEIVER, 0xf, {0x36}, 1};
  const struct heard player = {PLAYER, 0xf, {0x36}, 1};
  begin_awake();
  hear(&receiver);
  hear(&player);
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "the box stays awake");
}

static void test_setting_off(void) {
  const char *test = "Standby with the TV is off";
  begin_awake();
  follows = 0;
  hear(&standby_frame);
  bounce_hdmi();
  wait_ms(30 * MINUTE_MS);
  follows = 1;
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "nothing, also when it goes on later");
}

static void test_setting_off_during_the_wait(void) {
  const char *test = "Standby with the TV goes off during the wait";
  begin_awake();
  hear(&standby_frame);
  wait_ms(10 * SECOND_MS);
  follows = 0;
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "nothing");
}

static void test_late_frame_after_wake(void) {
  const char *test = "standby message left from before the wake";
  const struct heard question = {0, 0x8, {0x8f}, 1};
  begin_awake();
  tv_cec_note_standby(STANDBY_CAUSE_BOX);
  wait_ms(3 * SECOND_MS);
  tv_cec_note_awake();
  wait_ms(4 * SECOND_MS);
  hear(&standby_frame);
  wait_ms(4 * SECOND_MS);
  hear(&question);
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "a TV that comes on keeps the box awake");
}

static void test_real_off_within_the_late_time(void) {
  const char *test = "TV off 5 seconds after the box wakes";
  begin_awake();
  tv_cec_note_awake();
  const int64_t woken_ms = monotonic_ms();
  wait_ms(5 * SECOND_MS);
  hear(&standby_frame);
  bounce_hdmi();
  hear(&maker);
  wait_ms(10 * MINUTE_MS);
  expect(off_requests == 1 && off_requested_ms - woken_ms >= TV_FOLLOW_GUARD_MS &&
    off_requested_ms - woken_ms <= TV_FOLLOW_GUARD_MS + 2 * SECOND_MS, test,
    "the box follows when the two minutes are over");
}

static void test_path_soon_after_the_frame(void) {
  for (unsigned i = 0; i < PATH_COUNT; i++) {
    for (int seconds = 0; seconds <= 4; seconds++) {
      char test[64];
      snprintf(test, sizeof test, "message %02x, %d seconds after standby", paths[i].bytes[0],
        seconds);
      begin_awake();
      hear(&standby_frame);
      wait_ms(seconds * SECOND_MS);
      hear(&paths[i]);
      const int64_t path_ms = monotonic_ms();
      wait_ms(TV_FOLLOW_SILENCE_MS - SECOND_MS);
      expect(!off_requests, test, "the wait starts again");
      wait_ms(10 * MINUTE_MS);
      expect(off_requests == 1 && off_requested_ms - path_ms <= SAID_OFF_WITHIN_MS, test,
        "and the box follows");
    }
  }
}

static void test_path_to_the_box_later(void) {
  static const int seconds_after[] = {6, 19};
  for (unsigned i = 0; i < 2; i++) {
    for (int path = 0; path < 2; path++) {
      for (int early_path = 0; early_path < 2; early_path++) {
        char test[80];
        snprintf(test, sizeof test, "path %02x to the box, %d seconds after standby, early %d",
          paths[path].bytes[0], seconds_after[i], early_path);
        begin_awake();
        hear(&standby_frame);
        wait_ms(SECOND_MS);
        if (early_path) hear(&ours_chosen);
        wait_ms((seconds_after[i] - 1) * SECOND_MS);
        hear(&paths[path]);
        wait_ms(30 * MINUTE_MS);
        expect(!off_requests, test, "the box stays awake");
      }
    }
  }
}

static void test_path_to_another_input_later(void) {
  const char *test = "path to another input, 6 seconds after standby";
  const struct heard other_route = {0, 0xf, {0x80, 0x31, 0x00, 0x33, 0x00}, 5};
  const struct heard other_path = {0, 0xf, {0x86, 0x33, 0x00}, 3};
  begin_awake();
  hear(&standby_frame);
  wait_ms(6 * SECOND_MS);
  hear(&other_route);
  hear(&other_path);
  wait_ms(10 * MINUTE_MS);
  expect(off_requests == 1, test, "the box still follows");
}

static void test_second_standby_frame(void) {
  const char *test = "second standby message with its path";
  begin_awake();
  hear(&standby_frame);
  wait_ms(20 * SECOND_MS);
  hear(&standby_frame);
  wait_ms(SECOND_MS);
  hear(&ours_chosen);
  wait_ms(10 * MINUTE_MS);
  expect(off_requests == 1, test, "the box still follows");
}

static void test_path_with_a_silent_tv_in_use(void) {
  const char *test = "path without a standby message";
  begin_awake();
  for (unsigned i = 0; i < PATH_COUNT; i++) hear(&paths[i]);
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "the box stays awake");
}

static void test_path_just_after_the_off(void) {
  for (int seconds = 0; seconds <= 5; seconds++) {
    const char *test = "path just after the off";
    begin_awake();
    tv_cec_note_standby(STANDBY_CAUSE_TV_OFF);
    pass_ms(seconds * SECOND_MS);
    hear(&ours_chosen);
    expect(wake_requests == (seconds >= 5), test, "wakes from the fifth second only");
  }
}

static void test_path_after_a_standby_frame_in_standby(void) {
  const char *test = "standby message and path while the box is off";
  begin_awake();
  tv_cec_note_standby(STANDBY_CAUSE_TV_OFF);
  wait_ms(10 * MINUTE_MS);
  hear(&standby_frame);
  hear(&ours_chosen);
  expect(!wake_requests, test, "the box stays in standby");
  pass_ms(TV_FOLLOW_PATH_AFTER_OFF_MS);
  hear(&ours_chosen);
  expect(wake_requests == 1, test, "a later path wakes");
}

static void test_real_return_at_once(void) {
  const char *test = "return that starts as the box goes off";
  begin_awake();
  tv_cec_note_standby(STANDBY_CAUSE_TV_OFF);
  hear_all(return_to_box, sizeof return_to_box / sizeof return_to_box[0]);
  for (int i = 0; i < 3; i++) {
    hear(&ours_chosen);
    pass_ms(SECOND_MS);
  }
  expect(wake_requests >= 1, test, "one of the repeated paths wakes");
}

static void test_failed_sends(void) {
  const char *test = "questions that never go out";
  begin_awake();
  send_result = SEND_REFUSED;
  hear(&standby_frame);
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "no silence to count");
  expect(!follow.standby_frame.heard, test, "the box gives up");
}

static void test_sends_that_work_again(void) {
  const char *test = "questions that go out after a minute";
  begin_awake();
  send_result = SEND_REFUSED;
  hear(&standby_frame);
  wait_ms(MINUTE_MS);
  expect(!off_requests, test, "nothing yet");
  send_result = 0;
  wait_ms(MINUTE_MS);
  expect(off_requests == 1, test, "the box follows");
}

static void test_use_after_the_request(void) {
  const char *test = "key between the request and the standby";
  begin_awake();
  hear(&standby_frame);
  wait_for_off();
  tv_cec_note_use();
  expect(!tv_cec_take_off(), test, "the request no longer counts");
  begin_awake();
  hear(&standby_frame);
  wait_for_off();
  expect(tv_cec_take_off() && !tv_cec_take_off(), test, "without a key it counts once");
}

static void test_tv_on_after_the_request(void) {
  const char *test = "TV question between the request and the standby";
  begin_awake();
  hear(&standby_frame);
  wait_for_off();
  hear(&life[0]);
  expect(!tv_cec_take_off(), test, "the request no longer counts");
}

static void test_countdown_for_a_tv_that_stays_on(void) {
  const char *test = "silent TV that says standby and stays on";
  begin_awake();
  expect(!tv_cec_off_seconds_left(), test, "no countdown before");
  hear(&standby_frame);
  wait_ms(MINUTE_MS);
  expect(countdown_first == TV_FOLLOW_COUNTDOWN_MS / SECOND_MS, test, "it starts at 10 seconds");
  expect(countdown_ticks >= 10 && countdown_ticks <= 11, test, "and shows each second");
  begin_awake();
  hear(&standby_frame);
  wait_ms(TV_FOLLOW_SILENCE_MS - 5 * SECOND_MS);
  expect(tv_cec_off_seconds_left() > 0, test, "the countdown shows");
  tv_cec_note_use();
  expect(!tv_cec_off_seconds_left(), test, "a key ends it");
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "and the box stays on");
}

static void test_off_soon_after_wake(void) {
  const char *test = "TV off a minute after the box wakes";
  begin_awake();
  tv_cec_note_awake();
  const int64_t woken_ms = monotonic_ms();
  wait_ms(MINUTE_MS);
  hear(&standby_frame);
  wait_ms(10 * MINUTE_MS);
  expect(off_requests == 1 && off_requested_ms - woken_ms >= TV_FOLLOW_GUARD_MS, test,
    "the box follows when the two minutes are over");
}

static void test_standby_of_the_box_first(void) {
  const char *test = "Power key, sleep timer or bedtime during the wait";
  begin_awake();
  hear(&standby_frame);
  wait_ms(10 * SECOND_MS);
  tv_cec_note_standby(STANDBY_CAUSE_BOX);
  hear(&standby_frame);
  wait_ms(10 * MINUTE_MS);
  expect(!off_requests && follow.cause == STANDBY_CAUSE_BOX, test, "the cause stays the box");
  tv_cec_note_awake();
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "nothing is left after the wake");
}

static void test_bedtime_question(void) {
  const char *test = "bedtime question to a silent TV";
  begin_awake();
  hear(&ours_chosen);
  tv_cec_ask_input();
  wait_ms(10 * MINUTE_MS);
  expect(!off_requests, test, "no answer alone changes nothing");
  expect(tv_cec_shows_box(), test, "the TV still shows the box");
  hear(&standby_frame);
  expect(!tv_cec_shows_box(), test, "a TV that said standby gets no standby");
  hear(&ours_chosen);
  expect(tv_cec_shows_box(), test, "a silent TV in use again does");
}

static void test_tv_restart(void) {
  const char *test = "TV restart";
  begin_awake();
  hear(&standby_frame);
  bounce_hdmi();
  wait_ms(20 * SECOND_MS);
  hear_all(return_to_player, sizeof return_to_player / sizeof return_to_player[0]);
  hear(&ours_chosen);
  wait_ms(30 * MINUTE_MS);
  expect(!off_requests, test, "the box stays awake");
}

static void test_slow_tv_restart(void) {
  const char *test = "slow TV restart";
  begin_awake();
  hear(&standby_frame);
  wait_ms(50 * SECOND_MS);
  expect(off_requests == 1, test, "the box follows");
  tv_cec_note_standby(STANDBY_CAUSE_TV_OFF);
  wait_ms(TV_FOLLOW_PATH_AFTER_OFF_MS);
  hear(&ours_chosen);
  expect(wake_requests == 1, test, "and wakes with the TV");
}

static void test_return(void) {
  const char *test = "TV and receiver return to the box";
  begin_awake();
  follow_into_standby();
  hear_all(return_to_box, sizeof return_to_box / sizeof return_to_box[0]);
  expect(!wake_requests, test, "the receiver's own address does not wake");
  hear(&ours_chosen);
  expect(wake_requests == 1, test, "the path to the box wakes");
}

static void test_return_to_other_input(void) {
  const char *test = "TV returns to the player";
  begin_awake();
  follow_into_standby();
  hear_all(return_to_player, sizeof return_to_player / sizeof return_to_player[0]);
  wait_ms(10 * MINUTE_MS);
  expect(!wake_requests, test, "the box stays in standby");
}

static void test_return_after_power_key(void) {
  const char *test = "TV returns after a Power key standby";
  begin_awake();
  tv_cec_note_standby(STANDBY_CAUSE_BOX);
  hear_all(return_to_box, sizeof return_to_box / sizeof return_to_box[0]);
  hear(&ours_chosen);
  expect(!wake_requests, test, "the box stays in standby");
}

static void begin(int64_t now_ms) {
  monotonic_start_at_ms(now_ms);
  ready = 1;
  connected = 1;
  follows = 1;
  tv_answers = NO_ANSWER;
  off_requests = wake_requests = sent_standbys = 0;
  off_requested_ms = 0;
  send_result = countdown_first = countdown_ticks = 0;
  outbox_head = outbox_tail = 0;
  follow = (struct tv_follow){0};
  power_report = (struct tv_power_report){0};
  ask_plan = (struct tv_ask_plan){.awake = 1};
  box = (struct cec_box){.logical = box_logical, .device_type = CEC_DEVICE_TYPE_PLAYBACK,
    .physical = {0x31, 0x00}, .awake = 1, .active = 1};
}

static void begin_awake(void) {
  begin(BOX_AT_MS);
  wait_ms(10 * MINUTE_MS);
}

static void hear(const struct heard *message) {
  uint8_t wire[2 + sizeof message->bytes] = {message->source, message->destination};
  memcpy(wire + 2, message->bytes, message->length);
  receive_message(wire + 2, message->length, NULL, box_logical);
  outbox_head = outbox_tail = 0;
}

static void hear_all(const struct heard *messages, unsigned count) {
  for (unsigned i = 0; i < count; i++) {
    hear(&messages[i]);
    wait_ms(SECOND_MS);
  }
}

static void wait_ms(int64_t milliseconds) {
  const int64_t end_ms = monotonic_ms() + milliseconds;
  while (monotonic_ms() < end_ms) {
    query_tick();
    note_countdown();
    pass_ms(SECOND_MS);
  }
}

static void wait_for_off(void) {
  for (int i = 0; i < 60 && !off_requests; i++) wait_ms(SECOND_MS);
}

static void note_countdown(void) {
  const int seconds = tv_cec_off_seconds_left();
  if (!seconds) return;
  if (!countdown_ticks++) countdown_first = seconds;
}

static void bounce_hdmi(void) {
  wait_ms(SECOND_MS);
  connected = 0;
  wait_ms(2 * SECOND_MS);
  connected = 1;
  wait_ms(2 * SECOND_MS);
}

static void follow_into_standby(void) {
  hear(&standby_frame);
  bounce_hdmi();
  hear(&maker);
  wait_ms(MINUTE_MS);
  tv_cec_note_standby(STANDBY_CAUSE_TV_OFF);
  wait_ms(10 * MINUTE_MS);
}

static void pass_ms(int64_t milliseconds) {
  monotonic_start_at_ms(monotonic_ms() + milliseconds);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

int yhw_vout_setHdmiCecInit(void) { return 0; }
int yhw_vout_setHdmiCecDisable(void) { return 0; }
int yhw_vout_setHdmiCecCallback(cec_received_fn callback) { return !callback; }
int yhw_vout_getStbHdmiCecInfo(uint8_t *info) {
  info[0] = 0x31;
  info[1] = 0x00;
  return 0;
}
int yhw_vout_getHdmiConnectStatus(int *is_connected, int *powered) {
  *is_connected = *powered = connected;
  return 0;
}
int yhw_vout_sendHdmiCecMessage(int destination, int opcode, int length,
  const uint8_t *operands) {
  (void)destination, (void)length, (void)operands;
  if (send_result) return send_result;
  sent_standbys += opcode == CEC_STANDBY;
  if (opcode != CEC_GIVE_POWER_STATUS || tv_answers == NO_ANSWER) return 0;
  const struct heard answer = {0, box_logical, {CEC_REPORT_POWER_STATUS, (uint8_t)tv_answers}, 2};
  hear(&answer);
  return 0;
}
void NEXUS_Platform_GetConfiguration(void *configuration) { (void)configuration; }
void NEXUS_Cec_GetSettings(void *cec, void *settings) { (void)cec, (void)settings; }
int NEXUS_Cec_SetSettings(void *cec, const void *settings) { return !cec || !settings; }
int NEXUS_Cec_GetStatus(void *cec, void *status) { return !cec || !status; }
int maker_can(enum maker_feature feature) { return (int)feature < 0; }
int nexus_size_fits(enum nexus_size size, void *handle) { return (int)size >= 0 && handle; }
int settings_tv_control(void) { return 1; }
int settings_tv_remote(void) { return 1; }
int volume_box_first(enum volume_order order) { return !order; }
int settings_follow_tv(void) { return follows; }
void display_request_tv_off_standby(void) {
  off_requests++;
  off_requested_ms = monotonic_ms();
}
void display_request_tv_wake(void) { wake_requests++; }
