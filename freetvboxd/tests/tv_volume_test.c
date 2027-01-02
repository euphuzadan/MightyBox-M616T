#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "durable_save.h"
#include "tv_cec.c"

#define STEP_MS 20
#define USUAL_DELAY_MS 80
#define SENDS_LIMIT 256
#define WEB_STEPS 5
#define WEB_STEP_MS 150
#define VENDOR_FAILED -100
#define FIRST_LEVEL 70
#define MANY_TAPS 20
#define QUICK_TAP_MS 300
#define SLOW_TAP_MS 1600
#define LOOK_MS 1200

struct pretend_tv {
  int refuses;
  int reason;
  int delay_ms;
  int refuses_only;
  int absent;
  int amplifier;
  int amplifier_refuses;
  int send_ms;
  int lost_refusals;
  int first_try_fails;
};

struct sent_frame {
  int destination;
  int opcode;
  int operand;
};

struct abort_due {
  int64_t at_ms;
  uint8_t source;
  uint8_t bytes[3];
};

static struct pretend_tv tv;
static struct sent_frame sends[SENDS_LIMIT];
static int send_count;
static struct abort_due aborts[SENDS_LIMIT];
static int abort_count;
static int abort_told;
static int frame_tries;
static int64_t first_told_ms;
static int control_on = 1;
static int remote_on = 1;
static int box_changes;
static int64_t box_changed_ms;
static int failures;
static int slow_sound_calls;
static int hardware_muted;

static const enum volume_order spoken_orders[] = {VOLUME_ORDER_MUTE, VOLUME_ORDER_UNMUTE,
  VOLUME_ORDER_UP, VOLUME_ORDER_DOWN};
#define SPOKEN_ORDERS (int)(sizeof spoken_orders / sizeof *spoken_orders)

static struct spoken {
  const char *test;
  enum volume_order order;
  unsigned waits;
  int panel;
  int undone;
  int words;
} spoken;

static void test_tv_takes_the_volume(void);
static void test_tv_refuses(void);
static void test_second_press_has_no_delay(void);
static void test_both_aborts_change_the_box_once(void);
static void test_five_web_steps(void);
static void test_late_refusal(void);
static void test_refusal_far_too_late(void);
static void test_refusal_of_another_message(void);
static void test_wrong_moment_is_not_remembered(void);
static void test_only_mute_refused(void);
static void test_no_answer_on_the_wire(void);
static void test_tv_that_starts_to_answer(void);
static void test_other_tv(void);
static void test_control_off(void);
static void test_control_off_with_the_tv_remote(void);
static void test_box_mute_ends_with_a_tv_that_takes_volume(void);
static void test_muted_box_and_any_press(void);
static void test_unmute_never_mutes(void);
static void test_amplifier_owns_the_sound(void);
static void test_amplifier_found_after_a_refusal(void);
static void test_amplifier_unplugged(void);
static void test_lost_message_keeps_taken_presses(void);
static void test_waiting_presses_follow_a_lost_one(void);
static void test_level_comes_back_before_the_tv(void);
static void test_silent_level_comes_back(void);
static void test_five_evenings_with_a_soundbar(void);
static void test_volume_file_of_1_0_16(void);
static void test_start_ends_the_silence(void);
static void test_mute_at_level_zero(void);
static void test_amplifier_refuses_and_the_tv_takes(void);
static void test_amplifier_in_standby(void);
static void test_one_refusal_of_a_tv_that_takes(void);
static void test_one_refusal_in_a_quick_run(void);
static void test_two_lost_messages_in_a_row(void);
static void test_standby_leaves_the_box_alone(void);
static void test_amplifier_tv_and_box(void);
static void test_mixed_orders_keep_their_order(void);
static void test_slow_library_call(void);
static void test_restart_of_hdmi_cec(void);
static void test_long_use_with_a_tv_that_refuses(void);
static void test_remote_of_the_box_moves_the_usual_level(void);
static void test_lone_presses_with_no_answer(void);
static void test_standby_with_control_off(void);
static void test_low_level_ends_at_a_wake_and_a_start(void);
static void test_remote_of_the_box_keeps_its_level(void);
static void test_remote_of_the_box_through_zero(void);
static void test_hotplug_with_waiting_presses(void);
static void test_refused_mute_before_a_taken_up(void);
static void test_player_and_unmute_at_once(void);
static void test_game_and_locked_kids_end_a_mute(void);
static void test_game_and_locked_kids_end_level_zero(void);
static void test_place_keeps_a_lower_level(void);
static void test_mute_on_its_way_into_a_game(void);
static void test_late_refusal_in_a_game(void);
static void test_mute_in_a_game_stays(void);
static void test_mixed_keys_and_places(void);
static void test_mute_hotplug_and_game(void);
static void test_press_before_a_wake(void);
static void test_mixed_keys_before_a_wake(void);
static void test_press_after_a_wake(void);
static void test_downs_on_their_way_into_a_game(void);
static void test_press_after_a_game_opens(void);
static void test_mixed_keys_and_wakes(void);
static void test_quiet_level_of_the_own_remote(void);
static void test_quiet_level_of_1_0_16(void);
static void test_quiet_level_has_no_jump(void);
static void test_mixed_keys_at_a_quiet_level(void);
static void test_raised_level_with_a_tv_that_refuses(void);
static void test_raised_level_with_a_tv_that_takes(void);
static void test_downs_after_a_raise_to_40_with_a_tv_that_takes(void);
static void test_downs_after_a_raise_to_40_with_a_tv_that_refuses(void);
static void test_mixed_orders_at_a_raised_level(void);
static void test_raised_level_after_a_start(void);
static void test_dropped_press_is_not_called_refused(void);
static void test_press_dropped_at_standby(void);
static void enter(int in_game, int in_locked_kids);
static void standby(void);
static void wake(void);
static void raise_to_40_then_downs_and_a_wake(const char *test);
static void own_remote(enum ui_key key, int times);
static void *end_player_silence(void *argument);
static void order(enum volume_order wanted, int ms);
static void tv_speaks(void);
static void load_volume(const char *saved);
static void test_many_taps_on_a_box_that_helps(void);
static void test_many_taps_in_standby(void);
static void test_many_taps_on_a_tv_that_takes_the_key(void);
static void test_old_refusal_is_forgotten(void);
static void test_press_refused_only(void);
static void test_release_refused_only(void);
static void test_release_refused_only_then_lost(void);
static void test_both_refusals_in_both_orders(void);
static void test_late_release_refusal(void);
static void test_release_refusal_after_three_seconds(void);
static void test_lost_press_without_and_with_proof(void);
static void test_three_slow_presses_with_the_first_refusal_lost(void);
static void test_release_refusal_while_the_next_press_goes_out(void);
static void test_run_of_the_owners_log(void);
static void test_release_refusal_after_an_old_proof(void);
static void test_release_refusals_of_an_amplifier(void);
static void test_tv_that_refuses_each_release(void);
static void test_lone_presses_of_the_owners_log(void);
static void test_seven_lone_downs_of_the_owners_tv(void);
static void test_release_refusals_in_every_order(void);
static void test_mute_refused_and_up_taken_at_once(void);
static void test_amplifier_that_refuses_only_the_release(void);
static void test_release_refused_in_standby(void);
static void test_release_refused_after_a_game_or_a_wake(void);
static void test_reason_of_a_refusal(void);
static void test_release_refused_without_a_reason(void);
static void test_tv_that_refuses_each_release_with_another_reason(void);
static void test_amplifier_that_refuses_the_release_with_another_reason(void);
static void test_release_refusal_after_another_tv(void);
static void test_old_refusal_does_not_hide_a_new_one(void);
static void test_undo_before_and_after_a_refusal(void);
static void test_undo_in_the_turn_of_the_refusal(void);
static void test_undo_on_a_tv_that_takes_the_key(void);
static void test_undo_with_no_answer(void);
static void test_undo_with_control_off(void);
static void test_second_command_after_an_undo(void);
static void start_spoken(const char *test, struct pretend_tv wanted);
static void say(enum volume_order wanted);
static void voice_turn(int back);
static void undo_spoken(void);
static void spoken_turns(int ms);
static enum volume_order other_way(enum volume_order wanted);
static void expect_spoken(int box_did, const char *when);
static void tv_sound(int *level_steps, int *mute_keys);
static void refuse_as(uint8_t source, uint8_t opcode, uint8_t reason);
static void refuse(uint8_t source, uint8_t opcode);
static int tv_has_proof(void);
static int64_t first_press_refusal_ms(void);
static int refused_looks(int taps, int gap_ms);
static void begin(struct pretend_tv wanted);
static void *tv_thread(void *argument);
static void hear(uint8_t source, const uint8_t *bytes, unsigned length);
static void pass(int ms);
static void take_box_orders(void);
static enum tv_volume_answer settled(unsigned press);
static int sent_to(int destination, int opcode);
static int level(void);
static int muted(void);
static void expect(int condition, const char *test, const char *what);

int main(int count, char **words) {
  static void (*const tests[])(void) = {
    test_tv_takes_the_volume, test_tv_refuses, test_second_press_has_no_delay,
    test_both_aborts_change_the_box_once, test_five_web_steps, test_late_refusal,
    test_refusal_far_too_late, test_refusal_of_another_message,
    test_wrong_moment_is_not_remembered, test_only_mute_refused, test_no_answer_on_the_wire,
    test_tv_that_starts_to_answer, test_other_tv, test_control_off,
    test_control_off_with_the_tv_remote, test_box_mute_ends_with_a_tv_that_takes_volume,
    test_muted_box_and_any_press, test_unmute_never_mutes, test_amplifier_owns_the_sound,
    test_amplifier_found_after_a_refusal, test_amplifier_unplugged,
    test_lost_message_keeps_taken_presses, test_waiting_presses_follow_a_lost_one,
    test_level_comes_back_before_the_tv, test_silent_level_comes_back,
    test_five_evenings_with_a_soundbar, test_volume_file_of_1_0_16,
    test_start_ends_the_silence, test_mute_at_level_zero,
    test_amplifier_refuses_and_the_tv_takes, test_amplifier_in_standby,
    test_one_refusal_of_a_tv_that_takes, test_one_refusal_in_a_quick_run,
    test_two_lost_messages_in_a_row, test_standby_leaves_the_box_alone,
    test_amplifier_tv_and_box, test_mixed_orders_keep_their_order, test_slow_library_call,
    test_restart_of_hdmi_cec, test_long_use_with_a_tv_that_refuses,
    test_remote_of_the_box_moves_the_usual_level, test_lone_presses_with_no_answer,
    test_standby_with_control_off, test_low_level_ends_at_a_wake_and_a_start,
    test_remote_of_the_box_keeps_its_level, test_remote_of_the_box_through_zero,
    test_hotplug_with_waiting_presses, test_refused_mute_before_a_taken_up,
    test_player_and_unmute_at_once, test_game_and_locked_kids_end_a_mute,
    test_game_and_locked_kids_end_level_zero, test_place_keeps_a_lower_level,
    test_mute_on_its_way_into_a_game, test_late_refusal_in_a_game, test_mute_in_a_game_stays,
    test_mixed_keys_and_places, test_mute_hotplug_and_game, test_press_before_a_wake,
    test_mixed_keys_before_a_wake, test_press_after_a_wake, test_downs_on_their_way_into_a_game,
    test_press_after_a_game_opens, test_mixed_keys_and_wakes, test_quiet_level_of_the_own_remote,
    test_quiet_level_of_1_0_16, test_quiet_level_has_no_jump, test_mixed_keys_at_a_quiet_level,
    test_raised_level_with_a_tv_that_refuses, test_raised_level_with_a_tv_that_takes,
    test_mixed_orders_at_a_raised_level, test_raised_level_after_a_start,
    test_dropped_press_is_not_called_refused, test_press_dropped_at_standby,
    test_downs_after_a_raise_to_40_with_a_tv_that_takes,
    test_downs_after_a_raise_to_40_with_a_tv_that_refuses,
    test_many_taps_on_a_box_that_helps, test_many_taps_in_standby,
    test_many_taps_on_a_tv_that_takes_the_key, test_old_refusal_is_forgotten,
    test_press_refused_only, test_release_refused_only, test_release_refused_only_then_lost,
    test_both_refusals_in_both_orders, test_late_release_refusal,
    test_release_refusal_after_three_seconds, test_lost_press_without_and_with_proof,
    test_three_slow_presses_with_the_first_refusal_lost,
    test_release_refusal_while_the_next_press_goes_out,
    test_run_of_the_owners_log, test_release_refusal_after_an_old_proof,
    test_release_refusals_of_an_amplifier, test_tv_that_refuses_each_release,
    test_lone_presses_of_the_owners_log, test_release_refusals_in_every_order,
    test_mute_refused_and_up_taken_at_once,
    test_seven_lone_downs_of_the_owners_tv,
    test_amplifier_that_refuses_only_the_release,
    test_release_refused_in_standby,
    test_release_refused_after_a_game_or_a_wake,
    test_reason_of_a_refusal,
    test_release_refused_without_a_reason,
    test_tv_that_refuses_each_release_with_another_reason,
    test_amplifier_that_refuses_the_release_with_another_reason,
    test_release_refusal_after_another_tv,
    test_old_refusal_does_not_hide_a_new_one,
    test_undo_before_and_after_a_refusal, test_undo_in_the_turn_of_the_refusal,
    test_undo_on_a_tv_that_takes_the_key, test_undo_with_no_answer, test_undo_with_control_off,
    test_second_command_after_an_undo,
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
  printf("tv_volume_test: all passed\n");
  return 0;
}

static void test_tv_takes_the_volume(void) {
  const char *test = "a TV that takes the volume";
  begin((struct pretend_tv){0});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(500);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_WAITING, test, "no words in the first second");
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "then the TV has it");
  pass(8000);
  expect(!box_changes && !muted(), test, "the box keeps its sound");
}

static void test_tv_refuses(void) {
  const char *test = "a TV that refuses";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  expect(settled(press) == TV_VOLUME_ON_BOX, test, "the box has the press");
  expect(muted() && box_changes == 1, test, "the box is muted, once");
  tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(STEP_MS);
  expect(!muted(), test, "Mute again brings the sound back");
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(1000);
  expect(level() == FIRST_LEVEL - 5, test, "Volume down changes the box");
}

static void test_second_press_has_no_delay(void) {
  const char *test = "second press after a refusal";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 900});
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(2000);
  const int sent = sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  const int64_t pressed_ms = pretend_now_ms();
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_ON_BOX, test, "the box has it at once");
  pass(3000);
  expect(box_changed_ms - pressed_ms <= STEP_MS, test, "the sound changes at once");
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == sent, test, "the TV is left alone");
}

static void test_both_aborts_change_the_box_once(void) {
  const char *test = "the abort of the release";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(6000);
  expect(abort_told == 2, test, "the TV refuses the press and the release");
  expect(box_changes == 1 && level() == FIRST_LEVEL - 5, test, "one step, not two");
}

static void test_five_web_steps(void) {
  const char *test = "five steps from the web app";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 400});
  for (int i = 0; i < WEB_STEPS; i++) {
    tv_cec_change_volume(VOLUME_ORDER_DOWN);
    pass(WEB_STEP_MS);
  }
  pass(8000);
  expect(box_changes == WEB_STEPS, test, "each step counts once");
  expect(level() == FIRST_LEVEL - 5 * WEB_STEPS, test, "the level is five steps lower");
}

static void test_late_refusal(void) {
  const char *test = "a TV that answers late";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 2500});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(1500);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_NOT_REFUSED, test, "taken for a yes at first");
  pass(2000);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_ON_BOX, test, "the late answer counts");
  expect(muted(), test, "the box is muted in its place");
}

static void test_refusal_far_too_late(void) {
  const char *test = "an answer after nine seconds";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 9000});
  tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(12000);
  expect(!box_changes, test, "no change out of nowhere");
}

static void test_refusal_of_another_message(void) {
  const char *test = "a refusal of another message";
  begin((struct pretend_tv){0});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(100);
  hear(CEC_ADDRESS_TV, (const uint8_t[]){CEC_FEATURE_ABORT, CEC_GIVE_OSD_NAME, 0}, 3);
  hear(0x4, (const uint8_t[]){CEC_FEATURE_ABORT, CEC_USER_CONTROL_RELEASED, 0}, 3);
  hear(0x4, (const uint8_t[]){CEC_FEATURE_ABORT, CEC_USER_CONTROL_PRESSED, 0}, 3);
  pass(8000);
  hear(CEC_ADDRESS_TV, (const uint8_t[]){CEC_FEATURE_ABORT, CEC_USER_CONTROL_PRESSED, 0}, 3);
  pass(1000);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_NOT_REFUSED, test, "the press stays with the TV");
  expect(!box_changes, test, "the box keeps its sound");
  const unsigned next = tv_cec_change_volume(VOLUME_ORDER_UP);
  expect(settled(next) == TV_VOLUME_NOT_REFUSED, test, "the next press goes to the TV");
}

static void test_wrong_moment_is_not_remembered(void) {
  const char *test = "a TV that cannot do it now";
  begin((struct pretend_tv){.refuses = 1, .reason = 1,
    .delay_ms = USUAL_DELAY_MS});
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(2000);
  expect(box_changes == 1, test, "the box does this press");
  tv.refuses = 0;
  pass(30000);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "the TV is asked again after a pause");
  expect(box_changes == 1, test, "and does the next press");
}

static void test_only_mute_refused(void) {
  const char *test = "a TV that refuses Mute only";
  begin((struct pretend_tv){.refuses = 1, .reason = 0x03, .delay_ms = USUAL_DELAY_MS,
    .refuses_only = CEC_UI_MUTE});
  tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(2000);
  expect(muted(), test, "the box does Mute");
  tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(2000);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_UP);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "the TV does Volume up");
  expect(level() == FIRST_LEVEL, test, "the level of the box stays");
}

static void test_no_answer_on_the_wire(void) {
  const char *test = "a TV without HDMI-CEC";
  begin((struct pretend_tv){.absent = 1});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(1500);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_ON_BOX, test, "the box has it in 1.5 seconds");
  expect(level() == FIRST_LEVEL - 5, test, "one step");
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(STEP_MS);
  expect(level() == FIRST_LEVEL - 10, test, "the next press is at once");
}

static void test_tv_that_starts_to_answer(void) {
  const char *test = "HDMI-CEC turned on in the TV later";
  begin((struct pretend_tv){.absent = 1});
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(2000);
  tv.absent = 0;
  pass(30000);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "the TV gets the next press");
}

static void test_other_tv(void) {
  const char *test = "another TV on the cable";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(2000);
  tv.refuses = 0;
  tv_cec_note_hotplug();
  note_display_connection();
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "the refusal is forgotten");
  expect(box_changes == 1, test, "the box did the first press only");
}

static void test_control_off(void) {
  const char *test = "TV power off in the settings";
  begin((struct pretend_tv){0});
  control_on = remote_on = 0;
  ready = 0;
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(STEP_MS);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_ON_BOX && muted(), test, "the box is muted");
  expect(!send_count, test, "nothing goes to the TV");
}

static void test_control_off_with_the_tv_remote(void) {
  const char *test = "TV power off, TV remote on";
  begin((struct pretend_tv){0});
  control_on = 0;
  for (int i = 0; i < 3; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 3 && !box_changes, test,
    "a TV that takes the volume gets it");
  tv.refuses = 1;
  tv.delay_ms = USUAL_DELAY_MS;
  order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == FIRST_LEVEL - 5, test, "the box changes when the TV refuses");
}

static void test_box_mute_ends_with_a_tv_that_takes_volume(void) {
  const char *test = "muted box, then a TV that takes volume";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  tv_cec_change_volume(VOLUME_ORDER_MUTE);
  pass(2000);
  expect(muted(), test, "the box is muted");
  tv.refuses = 0;
  tv_cec_note_hotplug();
  note_display_connection();
  tv_cec_change_volume(VOLUME_ORDER_UP);
  pass(STEP_MS);
  expect(!muted(), test, "the first press brings the sound back");
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_UP);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "the next one goes to the TV");
}

static void test_muted_box_and_any_press(void) {
  const char *test = "a muted box and any press";
  static const enum volume_order orders[] = {
    VOLUME_ORDER_UP, VOLUME_ORDER_DOWN, VOLUME_ORDER_MUTE, VOLUME_ORDER_UNMUTE,
  };
  begin((struct pretend_tv){0});
  for (size_t i = 0; i < sizeof orders / sizeof orders[0]; i++) {
    int now_level, now_muted;
    volume_press(UI_KEY_MUTE, &now_level, &now_muted);
    expect(muted(), test, "the sound is off");
    order(orders[i], STEP_MS);
    expect(!muted() && level(), test, "one press and the sound is back");
  }
  expect(!send_count, test, "none of them mutes the TV");
}

static void test_unmute_never_mutes(void) {
  const char *test = "unmute with the sound on";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  tv_cec_change_volume(VOLUME_ORDER_UNMUTE);
  pass(2000);
  tv_cec_change_volume(VOLUME_ORDER_UNMUTE);
  pass(2000);
  expect(!muted() && level() == FIRST_LEVEL, test, "the sound stays on");
}

static void test_amplifier_owns_the_sound(void) {
  const char *test = "an amplifier that owns the sound";
  begin((struct pretend_tv){.refuses = 1, .amplifier = 1, .delay_ms = USUAL_DELAY_MS});
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 1}, 2);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_UP);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED && !box_changes, test, "the amplifier takes it");
  expect(sent_to(CEC_ADDRESS_AMPLIFIER, CEC_USER_CONTROL_PRESSED) == 1 &&
    !sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED), test, "the key goes to the amplifier");
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 0}, 2);
  tv_cec_change_volume(VOLUME_ORDER_UP);
  pass(2000);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 1, test,
    "off again: the TV is asked");
}

static void test_amplifier_found_after_a_refusal(void) {
  const char *test = "an amplifier behind a TV that refuses";
  begin((struct pretend_tv){.refuses = 1, .amplifier = 1, .delay_ms = USUAL_DELAY_MS});
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(3000);
  expect(box_changes == 1, test, "the box does the first press");
  expect(sent_to(CEC_ADDRESS_AMPLIFIER, CEC_GIVE_SYSTEM_AUDIO_MODE_STATUS) == 1, test,
    "the amplifier is asked once");
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(3000);
  expect(sent_to(CEC_ADDRESS_AMPLIFIER, CEC_USER_CONTROL_PRESSED) == 1 && box_changes == 1, test,
    "it gets the next press");
  tv.amplifier_refuses = 1;
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(3000);
  expect(box_changes == 2, test, "the box helps an amplifier that refuses");
}

static void test_amplifier_unplugged(void) {
  const char *test = "an amplifier that is gone";
  begin((struct pretend_tv){.amplifier = 1});
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SYSTEM_AUDIO_MODE_STATUS, 1}, 2);
  tv.amplifier = 0;
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(3000);
  expect(!box_changes && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 1, test,
    "the TV gets the press");
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "the TV gets the next one");
}

static void test_lost_message_keeps_taken_presses(void) {
  const char *test = "one lost message after eight taken presses";
  begin((struct pretend_tv){0});
  for (int i = 0; i < 8; i++) order(VOLUME_ORDER_DOWN, 400);
  tv.absent = 1;
  order(VOLUME_ORDER_DOWN, 1500);
  expect(level() >= FIRST_LEVEL - 5, test, "the box changes by one step at most");
  tv.absent = 0;
  tv_speaks();
  for (int i = 0; i < 4; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == FIRST_LEVEL, test, "the box is at its usual level after the Ups");
  const int sent = sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  order(VOLUME_ORDER_DOWN, 1500);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == sent + 1, test,
    "the TV gets the next press");
}

static void test_waiting_presses_follow_a_lost_one(void) {
  const char *test = "three quick presses and no answer";
  begin((struct pretend_tv){.absent = 1});
  for (int i = 0; i < 3; i++) order(VOLUME_ORDER_DOWN, STEP_MS);
  pass(1000);
  expect(level() == FIRST_LEVEL - 15, test, "the box has all three within a second");
}

static void test_level_comes_back_before_the_tv(void) {
  const char *test = "a lower box and a TV that answers again";
  begin((struct pretend_tv){.absent = 1});
  for (int i = 0; i < 9; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == FIRST_LEVEL - 45, test, "the box went down in place of the TV");
  tv.absent = 0;
  tv_speaks();
  pass(40000);
  for (int i = 0; i < 9; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == FIRST_LEVEL, test, "nine Ups bring the box back");
  expect(!sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED), test, "before the TV gets one");
  pass(40000);
  order(VOLUME_ORDER_UP, 1500);
  expect(level() == FIRST_LEVEL && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 1, test,
    "the TV gets the tenth");
}

static void test_silent_level_comes_back(void) {
  const char *test = "a box at level 0 and a TV that takes volume";
  begin((struct pretend_tv){.absent = 1});
  for (int i = 0; i < 14; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(!level(), test, "the box is at 0");
  tv.absent = 0;
  tv_speaks();
  pass(40000);
  for (int i = 0; i < 6; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == 30 && !sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED), test,
    "six Ups are six steps of the box");
  tv.absent = 1;
  pass(40000);
  for (int i = 0; i < 8; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(!level(), test, "and down to 0 again");
  order(VOLUME_ORDER_UNMUTE, 100);
  expect(level() == FIRST_LEVEL, test, "Unmute goes back to the usual level");
}

static void test_five_evenings_with_a_soundbar(void) {
  const char *test = "a TV that refuses, a soundbar that takes, five evenings";
  begin((struct pretend_tv){.refuses = 1, .amplifier = 1, .delay_ms = USUAL_DELAY_MS});
  for (int evening = 0; evening < 5; evening++) {
    tv_cec_note_hotplug();
    note_display_connection();
    pass(2000);
    for (int i = 0; i < 3; i++) order(VOLUME_ORDER_DOWN, 2000);
    for (int i = 0; i < 3; i++) order(VOLUME_ORDER_UP, 2000);
    expect(level() == FIRST_LEVEL, test, "the box is at its usual level each evening");
  }
  expect(box_changes == 2, test, "the box did one press before it knew the soundbar, and undid it");
  expect(sent_to(CEC_ADDRESS_AMPLIFIER, CEC_USER_CONTROL_PRESSED) == 28, test,
    "the soundbar gets the others");
}

static void test_volume_file_of_1_0_16(void) {
  const char *test = "the volume file of 1.0.16";
  begin((struct pretend_tv){0});
  load_volume("40 0\n");
  order(VOLUME_ORDER_UP, 2000);
  expect(level() == 40, test, "a level saved by 1.0.16 is the usual one");
}

static void test_start_ends_the_silence(void) {
  const char *test = "a start with a saved mute";
  begin((struct pretend_tv){0});
  load_volume("40 1\n");
  expect(!muted() && level() == 40, test, "the sound is on");
  load_volume("0 0 55\n");
  expect(level() == 55, test, "a saved 0 goes back to the usual level");
  load_volume("0 1\n");
  expect(!muted() && level() == FIRST_LEVEL, test, "0 with no usual level gives the factory level");
}

static void test_mute_at_level_zero(void) {
  const char *test = "Mute at level 0";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  for (int i = 0; i < 15; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(!level() && !muted(), test, "the box is at 0");
  order(VOLUME_ORDER_MUTE, 500);
  expect(!muted() && level() == FIRST_LEVEL, test, "Mute brings the sound back");
  order(VOLUME_ORDER_MUTE, 500);
  expect(muted(), test, "Mute again mutes");
}

static void test_amplifier_refuses_and_the_tv_takes(void) {
  const char *test = "an amplifier that refuses, a TV that takes";
  begin((struct pretend_tv){.amplifier = 1, .amplifier_refuses = 1, .reason = 1,
    .delay_ms = USUAL_DELAY_MS});
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 1}, 2);
  order(VOLUME_ORDER_DOWN, 2000);
  order(VOLUME_ORDER_DOWN, 2000);
  order(VOLUME_ORDER_MUTE, 2000);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 3, test, "the TV gets all three");
  expect(!box_changes, test, "the box keeps its sound");
}

static void test_amplifier_in_standby(void) {
  const char *test = "an amplifier that goes to standby";
  begin((struct pretend_tv){.amplifier = 1});
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 1}, 2);
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_STANDBY}, 1);
  order(VOLUME_ORDER_DOWN, 2000);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 1 &&
    !sent_to(CEC_ADDRESS_AMPLIFIER, CEC_USER_CONTROL_PRESSED), test, "the TV gets the key");
}

static void test_one_refusal_of_a_tv_that_takes(void) {
  const char *test = "one refusal of a TV that takes the volume";
  begin((struct pretend_tv){0});
  order(VOLUME_ORDER_MUTE, 9000);
  tv.refuses = 1;
  tv.reason = 4;
  tv.delay_ms = USUAL_DELAY_MS;
  order(VOLUME_ORDER_MUTE, 1500);
  expect(muted(), test, "the box does the refused press");
  tv.refuses = 0;
  order(VOLUME_ORDER_MUTE, 9000);
  expect(!muted(), test, "the next Mute brings the box back");
  const int sent = sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  order(VOLUME_ORDER_MUTE, 9000);
  expect(!muted() && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == sent + 1, test,
    "the TV gets the one after it");
}

static void test_one_refusal_in_a_quick_run(void) {
  const char *test = "five presses taken, the sixth refused";
  begin((struct pretend_tv){0});
  for (int i = 0; i < WEB_STEPS; i++) order(VOLUME_ORDER_DOWN, WEB_STEP_MS);
  tv.refuses = 1;
  tv.delay_ms = USUAL_DELAY_MS;
  order(VOLUME_ORDER_DOWN, 2000);
  expect(level() == FIRST_LEVEL - 5, test, "the box changes by one step");
}

static void test_two_lost_messages_in_a_row(void) {
  const char *test = "HDMI-CEC turned off in a TV that took the volume";
  begin((struct pretend_tv){0});
  order(VOLUME_ORDER_DOWN, 2000);
  tv.absent = 1;
  const unsigned first = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(first) == TV_VOLUME_NOT_REACHED && !box_changes, test,
    "the first is told as lost");
  const unsigned second = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(second) == TV_VOLUME_ON_BOX && box_changes == 1, test, "the box does the second");
}

static void test_standby_leaves_the_box_alone(void) {
  const char *test = "a press in standby";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  tv_cec_let_box_change_volume(0);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  expect(settled(press) == TV_VOLUME_REFUSED, test, "the refusal is told");
  tv.absent = 1;
  const unsigned lost = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  expect(settled(lost) == TV_VOLUME_NOT_REACHED, test, "no answer is told");
  tv_cec_let_box_change_volume(1);
  pass(5000);
  expect(!box_changes, test, "the box keeps its sound, also after it");
}

static void test_amplifier_tv_and_box(void) {
  const char *test = "an amplifier and a TV that both refuse";
  begin((struct pretend_tv){.refuses = 1, .amplifier = 1, .amplifier_refuses = 1,
    .delay_ms = USUAL_DELAY_MS});
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 1}, 2);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(press) == TV_VOLUME_ON_BOX && box_changes == 1, test, "the box is the last one");
  expect(sent_to(CEC_ADDRESS_AMPLIFIER, CEC_USER_CONTROL_PRESSED) == 1 &&
    sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 1, test, "each was asked once");
  order(VOLUME_ORDER_DOWN, STEP_MS);
  expect(box_changes == 2, test, "the next press has no delay");
}

static void test_mixed_orders_keep_their_order(void) {
  const char *test = "Mute, Up, Mute, Unmute, quickly";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 400});
  order(VOLUME_ORDER_MUTE, 100);
  order(VOLUME_ORDER_UP, 100);
  order(VOLUME_ORDER_MUTE, 100);
  order(VOLUME_ORDER_UNMUTE, 100);
  order(VOLUME_ORDER_DOWN, 6000);
  expect(box_changes == 5, test, "each press counts once");
  expect(!muted() && level() == FIRST_LEVEL, test, "the end is as pressed");
  order(VOLUME_ORDER_UP, 100);
  order(VOLUME_ORDER_MUTE, 6000);
  expect(muted() && level() == FIRST_LEVEL + 5, test, "Mute after Up stays muted");
}

static void test_slow_library_call(void) {
  const char *test = "a library call that takes ten seconds";
  begin((struct pretend_tv){.send_ms = 10000});
  const int64_t pressed_ms = pretend_now_ms();
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(press) == TV_VOLUME_ON_BOX, test, "the box takes the press");
  expect(pretend_now_ms() - pressed_ms <= TV_VOLUME_SENDING_MS + 3 * STEP_MS, test,
    "in two seconds");
  pass(20000);
  expect(box_changes == 1 && level() == FIRST_LEVEL - 5, test, "once");
}

static void test_restart_of_hdmi_cec(void) {
  const char *test = "a restart of HDMI-CEC with presses in the queue";
  begin((struct pretend_tv){0});
  for (int i = 0; i < 3; i++) tv_cec_change_volume(VOLUME_ORDER_DOWN);
  forget_tv();
  pass(3000);
  const int taken = sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  expect(taken + box_changes == 3 && level() == FIRST_LEVEL - 5 * box_changes, test,
    "each press is done once, by the TV or the box");
  order(VOLUME_ORDER_DOWN, 2000);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == taken + 1, test,
    "the TV gets the next one");
}

static void test_long_use_with_a_tv_that_refuses(void) {
  const char *test = "one hour with a TV that refuses";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  for (int i = 0; i < 6; i++) {
    order(VOLUME_ORDER_DOWN, 300000);
    order(VOLUME_ORDER_UP, 300000);
  }
  expect(box_changes == 12 && level() == FIRST_LEVEL, test, "each press changes the box once");
}

static void test_remote_of_the_box_moves_the_usual_level(void) {
  const char *test = "a remote that works the box";
  int now_level, now_muted;
  begin((struct pretend_tv){0});
  for (int i = 0; i < 6; i++) volume_press(UI_KEY_VOLUME_DOWN, &now_level, &now_muted);
  expect(level() == 40, test, "the box is at 40");
  order(VOLUME_ORDER_UP, 2000);
  expect(level() == 40 && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 1, test,
    "40 is the usual level, so the TV gets the press");
}

static void test_lone_presses_with_no_answer(void) {
  const char *test = "one press a minute and no answer";
  begin((struct pretend_tv){.absent = 1});
  for (int i = 0; i < 3; i++) {
    const int64_t pressed_ms = pretend_now_ms();
    const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
    expect(settled(press) == TV_VOLUME_ON_BOX, test, "the box has it");
    expect(box_changed_ms - pressed_ms < 1000, test, "within a second");
    pass(60000);
  }
  expect(box_changes == 3, test, "each press counts once");
}

static void test_standby_with_control_off(void) {
  const char *test = "a press in standby with HDMI control off";
  begin((struct pretend_tv){0});
  control_on = remote_on = 0;
  tv_cec_let_box_change_volume(0);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  expect(settled(press) == TV_VOLUME_NOT_REACHED, test, "the press is told as lost");
  pass(3000);
  expect(!send_count && !box_changes, test, "nothing goes out and nothing changes");
}

static void test_low_level_ends_at_a_wake_and_a_start(void) {
  const char *test = "a very low level and only a remote";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  for (int i = 0; i < 13; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 5, test, "the box is at 5");
  volume_return_to_usual();
  expect(level() == FIRST_LEVEL, test, "a wake gives the usual level");
  load_volume("5 0 70\n");
  expect(level() == FIRST_LEVEL, test, "a start gives the usual level");
  load_volume("90 1 70\n");
  expect(level() == FIRST_LEVEL && !muted(), test, "also from a higher level");
  load_volume("25 0 25\n");
  expect(level() == 25, test, "a level chosen with the box's own remote stays");
}

static void test_remote_of_the_box_keeps_its_level(void) {
  const char *test = "the box's own remote after the web app";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  for (int i = 0; i < 4; i++) order(VOLUME_ORDER_DOWN, 1500);
  own_remote(UI_KEY_VOLUME_UP, 2);
  expect(level() == 60, test, "the box is at 60");
  volume_return_to_usual();
  expect(level() == 60, test, "60 is the usual level now");
  order(VOLUME_ORDER_MUTE, 1500);
  own_remote(UI_KEY_MUTE, 1);
  volume_return_to_usual();
  expect(level() == 60 && !muted(), test, "Mute does not move it");
}

static void test_remote_of_the_box_through_zero(void) {
  const char *test = "the box's own remote through 0";
  begin((struct pretend_tv){0});
  own_remote(UI_KEY_VOLUME_DOWN, 6);
  pass(60000);
  own_remote(UI_KEY_VOLUME_DOWN, 8);
  expect(!level(), test, "the box is at 0");
  volume_return_to_usual();
  expect(level() == 40, test, "a wake gives the level from before");
  pass(60000);
  own_remote(UI_KEY_VOLUME_DOWN, 8);
  own_remote(UI_KEY_VOLUME_UP, 8);
  for (int i = 0; i < 2; i++) order(VOLUME_ORDER_DOWN, 1500);
  for (int i = 0; i < 2; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == 40 && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 4, test,
    "the TV gets the Downs and the Ups of the web app");
}

static void test_hotplug_with_waiting_presses(void) {
  const char *test = "a hotplug with presses in the queue of a TV that takes them";
  begin((struct pretend_tv){0});
  order(VOLUME_ORDER_UP, 1500);
  for (int i = 0; i < 3; i++) tv_cec_change_volume(VOLUME_ORDER_DOWN);
  tv_cec_change_volume(VOLUME_ORDER_MUTE);
  tv_cec_note_hotplug();
  note_display_connection();
  pass(5000);
  expect(!box_changes && !muted(), test, "the box keeps its sound");
}

static void test_refused_mute_before_a_taken_up(void) {
  const char *test = "Mute refused, Volume up taken, within a second";
  begin((struct pretend_tv){.refuses = 1, .refuses_only = CEC_UI_MUTE, .delay_ms = 400});
  order(VOLUME_ORDER_UP, 1500);
  order(VOLUME_ORDER_MUTE, 150);
  order(VOLUME_ORDER_UP, 3000);
  expect(muted() && level() == FIRST_LEVEL, test, "the box does the Mute and not the Up");
}

static void test_player_and_unmute_at_once(void) {
  const char *test = "the player and Unmute at the same moment";
  pthread_t thread;
  begin((struct pretend_tv){0});
  own_remote(UI_KEY_MUTE, 1);
  slow_sound_calls = 1;
  pthread_create(&thread, NULL, end_player_silence, NULL);
  pretend_sleep_ms(1);
  own_remote(UI_KEY_MUTE, 1);
  pretend_sleep_ms(50);
  expect(!muted() && !hardware_muted, test, "the sound is on, also in the hardware");
}

static void test_game_and_locked_kids_end_a_mute(void) {
  const char *test = "a mute, then a game or the locked kids menu";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  for (int time = 0; time < 2; time++) {
    order(VOLUME_ORDER_MUTE, 2000);
    expect(muted(), test, "the box is muted");
    enter(1, 0);
    expect(!muted() && !hardware_muted, test, "the game ends the mute, also in the hardware");
    enter(0, 0);
    expect(!muted(), test, "the end of the game changes nothing");
    order(VOLUME_ORDER_MUTE, 2000);
    expect(muted(), test, "the box is muted again");
    enter(0, 1);
    expect(!muted() && !hardware_muted, test, "the locked kids menu ends the mute");
    own_remote(UI_KEY_MUTE, 1);
    enter(1, 1);
    expect(!muted(), test, "a game in the locked kids menu ends the mute");
    enter(0, 0);
  }
  expect(level() == FIRST_LEVEL, test, "the level stays");
}

static void test_game_and_locked_kids_end_level_zero(void) {
  const char *test = "level 0, then a game";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  for (int i = 0; i < FIRST_LEVEL / 5; i++) order(VOLUME_ORDER_DOWN, 1000);
  expect(!level(), test, "the box is at 0");
  enter(1, 0);
  expect(level() == FIRST_LEVEL, test, "the usual level is back");
}

static void test_place_keeps_a_lower_level(void) {
  const char *test = "a lower level, then a game";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  order(VOLUME_ORDER_DOWN, 2000);
  order(VOLUME_ORDER_DOWN, 2000);
  enter(1, 0);
  expect(level() == FIRST_LEVEL - 10, test, "a level that is heard stays");
  order(VOLUME_ORDER_MUTE, 2000);
  enter(0, 0);
  enter(0, 1);
  expect(!muted() && level() == FIRST_LEVEL - 10, test, "the end of a mute gives that level");
}

static void test_mute_on_its_way_into_a_game(void) {
  const char *test = "Mute just before a game opens";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 900});
  order(VOLUME_ORDER_MUTE, 200);
  enter(1, 0);
  pass(5000);
  expect(!muted() && !box_changes, test, "the refusal does not mute the game");
  enter(0, 0);
  order(VOLUME_ORDER_MUTE, 3000);
  expect(muted(), test, "the next Mute works as before");
}

static void test_late_refusal_in_a_game(void) {
  const char *test = "a refusal after 2.5 seconds, in a game";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 2500});
  order(VOLUME_ORDER_MUTE, 1500);
  enter(0, 1);
  pass(5000);
  expect(!muted() && !box_changes, test, "it does not mute the locked kids menu");
}

static void test_mute_in_a_game_stays(void) {
  const char *test = "Mute from the web app in a game";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  enter(1, 0);
  order(VOLUME_ORDER_MUTE, 2000);
  enter(1, 0);
  expect(muted(), test, "the box is muted while the game goes on");
  order(VOLUME_ORDER_MUTE, 2000);
  expect(!muted(), test, "Mute again brings the sound back");
  order(VOLUME_ORDER_MUTE, 2000);
  order(VOLUME_ORDER_UP, 2000);
  expect(!muted(), test, "Volume up as well");
}

static void test_mixed_keys_and_places(void) {
  const char *test = "300 mixed keys and places";
  static const enum volume_order orders[] = {VOLUME_ORDER_MUTE, VOLUME_ORDER_UP,
    VOLUME_ORDER_DOWN, VOLUME_ORDER_UNMUTE, VOLUME_ORDER_MUTE, VOLUME_ORDER_DOWN};
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  unsigned chance = 17;
  int in_game = 0, in_kids = 0, silent_at_entry = 0;
  for (int i = 0; i < 300; i++) {
    chance = chance * 1103515245u + 12345u;
    const unsigned pick = chance >> 16;
    if (pick % 3) order(orders[pick % 6], 100 + (int)(pick % 7) * 300);
    else {
      const int game_before = in_game, kids_before = in_kids;
      if (pick % 2) in_game = !in_game;
      else in_kids = !in_kids;
      enter(in_game, in_kids);
      const int entered = (in_game && !game_before) || (in_kids && !kids_before);
      silent_at_entry += entered && (muted() || !level() || hardware_muted);
    }
  }
  expect(!silent_at_entry, test, "the sound is on each time a game or the kids menu opens");
  order(VOLUME_ORDER_UNMUTE, 3000);
  expect(!muted() && level() > 0 && !hardware_muted, test, "Unmute gives sound at the end");
}

static void test_mute_hotplug_and_game(void) {
  const char *test = "Mute, a game, then a new TV";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 900});
  for (int i = 0; i < 3; i++) tv_cec_change_volume(VOLUME_ORDER_MUTE);
  enter(1, 0);
  tv_cec_note_hotplug();
  note_display_connection();
  pass(6000);
  expect(!muted() && !box_changes, test, "no waiting Mute reaches the box");
}

static void test_press_before_a_wake(void) {
  const char *test = "a press just before a wake";
  static const struct {
    struct pretend_tv tv;
    int awake_ms;
    int standby_ms;
  } cases[] = {
    {{.refuses = 1, .delay_ms = 2700}, 300, 2100},
    {{.refuses = 1, .delay_ms = 600}, 0, 300},
    {{.absent = 1}, 0, 200},
  };
  static const enum volume_order orders[] = {VOLUME_ORDER_MUTE, VOLUME_ORDER_DOWN,
    VOLUME_ORDER_UP};
  begin((struct pretend_tv){0});
  for (int i = 0; i < 9; i++) {
    tv_cec_note_hotplug();
    note_display_connection();
    tv = cases[i / 3].tv;
    volume_return_to_usual();
    box_changes = 0;
    if (!cases[i / 3].awake_ms) standby();
    tv_cec_change_volume(orders[i % 3]);
    if (cases[i / 3].awake_ms) pass(cases[i / 3].awake_ms);
    standby();
    pass(cases[i / 3].standby_ms);
    wake();
    pass(8000);
    expect(!box_changes && !muted() && level() == FIRST_LEVEL, test,
      "the box keeps its usual sound");
  }
}

static void test_mixed_keys_before_a_wake(void) {
  const char *test = "Down, Mute, Up and Down just before a wake";
  for (int absent = 0; absent < 2; absent++) {
    if (!absent) begin((struct pretend_tv){.refuses = 1, .delay_ms = 900});
    else tv = (struct pretend_tv){.absent = 1};
    tv_cec_note_hotplug();
    note_display_connection();
    standby();
    tv_cec_change_volume(VOLUME_ORDER_DOWN);
    tv_cec_change_volume(VOLUME_ORDER_MUTE);
    tv_cec_change_volume(VOLUME_ORDER_UP);
    tv_cec_change_volume(VOLUME_ORDER_DOWN);
    pass(200);
    wake();
    pass(8000);
    expect(!box_changes && !muted() && level() == FIRST_LEVEL, test,
      absent ? "no answer changes nothing" : "the refusals change nothing");
  }
}

static void test_press_after_a_wake(void) {
  const char *test = "a press just after a wake";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 900});
  for (int time = 0; time < 2; time++) {
    standby();
    tv_cec_change_volume(VOLUME_ORDER_MUTE);
    pass(200);
    wake();
    order(VOLUME_ORDER_DOWN, 5000);
    expect(!muted() && level() == FIRST_LEVEL - 5, test, "the Down counts, the old Mute does not");
    order(VOLUME_ORDER_MUTE, 5000);
    expect(muted(), test, "a new Mute works as before");
  }
}

static void test_downs_on_their_way_into_a_game(void) {
  const char *test = "16 Downs just before a game opens";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 900});
  for (int i = 0; i < 16; i++) {
    tv_cec_change_volume(i % 5 == 4 ? VOLUME_ORDER_MUTE : VOLUME_ORDER_DOWN);
  }
  pass(100);
  enter(1, 0);
  pass(8000);
  expect(!muted() && level() == FIRST_LEVEL, test, "the game keeps its sound");
  enter(0, 0);
  order(VOLUME_ORDER_DOWN, 3000);
  for (int i = 0; i < 16; i++) tv_cec_change_volume(VOLUME_ORDER_DOWN);
  enter(0, 1);
  pass(8000);
  expect(!muted() && level() == FIRST_LEVEL - 5, test, "the locked kids menu as well");
}

static void test_press_after_a_game_opens(void) {
  const char *test = "a press just after a game opens";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 900});
  order(VOLUME_ORDER_DOWN, 100);
  enter(1, 0);
  order(VOLUME_ORDER_DOWN, 100);
  order(VOLUME_ORDER_DOWN, 5000);
  expect(box_changes == 2 && level() == FIRST_LEVEL - 10, test, "both Downs of the game count");
}

static void test_mixed_keys_and_wakes(void) {
  const char *test = "300 mixed keys and wakes";
  static const enum volume_order orders[] = {VOLUME_ORDER_MUTE, VOLUME_ORDER_UP,
    VOLUME_ORDER_DOWN, VOLUME_ORDER_UNMUTE, VOLUME_ORDER_DOWN, VOLUME_ORDER_MUTE};
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 1700});
  unsigned chance = 29;
  int changed_by_old_presses = 0;
  for (int i = 0; i < 300; i++) {
    chance = chance * 1103515245u + 12345u;
    const unsigned pick = chance >> 16;
    if (pick % 4) {
      order(orders[pick % 6], (int)(pick % 5) * 200);
      continue;
    }
    standby();
    order(orders[pick / 4 % 6], (int)(pick % 7) * 300);
    wake();
    const int changes = box_changes;
    pass(5000);
    changed_by_old_presses += box_changes != changes || muted() || level() != FIRST_LEVEL;
    tv.absent = (pick >> 8) % 2;
  }
  expect(!changed_by_old_presses, test, "no old press changes the box after a wake");
}

static void test_quiet_level_of_the_own_remote(void) {
  const char *test = "level 5 from the box's own remote, then the web app";
  begin((struct pretend_tv){0});
  own_remote(UI_KEY_VOLUME_DOWN, 13);
  expect(level() == 5, test, "the box is at 5");
  for (int i = 0; i < 10; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == 40 && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 3, test,
    "the Ups raise the box to 40, then the TV gets them");
  standby();
  pass(3000);
  wake();
  expect(level() == 40, test, "a wake keeps the new level");
  order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 40 && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 4, test,
    "the TV gets the Down");
  own_remote(UI_KEY_VOLUME_DOWN, 7);
  pass(11000);
  own_remote(UI_KEY_VOLUME_DOWN, 1);
  expect(!level(), test, "the box is at 0");
  order(VOLUME_ORDER_UNMUTE, 1500);
  order(VOLUME_ORDER_UP, 1500);
  order(VOLUME_ORDER_UP, 1500);
  wake();
  expect(level() == 15, test, "Ups after Unmute stay as well");
}

static void test_quiet_level_of_1_0_16(void) {
  const char *test = "level 5 in the volume file of 1.0.16";
  begin((struct pretend_tv){0});
  load_volume("5 0\n");
  for (int i = 0; i < 3; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == 20 && !send_count, test, "the Ups raise the box");
  wake();
  expect(level() == 20, test, "a wake keeps the new level");
}

static void test_quiet_level_has_no_jump(void) {
  const char *test = "a person who listens at 25";
  begin((struct pretend_tv){0});
  load_volume("25 0 25\n");
  for (int i = 0; i < 2; i++) {
    standby();
    pass(1000);
    wake();
    order(VOLUME_ORDER_DOWN, 1500);
    order(VOLUME_ORDER_MUTE, 1500);
    order(VOLUME_ORDER_UNMUTE, 1500);
    expect(level() == 25 && !muted(), test, "no wake, Down or Mute moves the box");
  }
}

static void test_mixed_keys_at_a_quiet_level(void) {
  const char *test = "web app and own remote mixed at a quiet level";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  own_remote(UI_KEY_VOLUME_DOWN, 13);
  order(VOLUME_ORDER_UP, 1500);
  order(VOLUME_ORDER_UP, 1500);
  order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 10, test, "Up, Up, Down gives 10");
  order(VOLUME_ORDER_MUTE, 1500);
  order(VOLUME_ORDER_UP, 1500);
  expect(level() == 15 && !muted(), test, "Mute, Up gives 15 with sound");
  own_remote(UI_KEY_VOLUME_DOWN, 1);
  wake();
  expect(level() == 10, test, "the box's own remote still chooses the level");
  for (int i = 0; i < 10; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == 60, test, "a TV that refuses leaves all ten Ups to the box");
  wake();
  expect(level() == 40, test, "a wake gives 40, not 10");
}

static void test_raised_level_with_a_tv_that_refuses(void) {
  const char *test = "from 25, Up and Down with a TV that refuses";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  load_volume("25 0 25\n");
  for (int i = 0; i < 2; i++) {
    for (int up = 0; up < 2; up++) order(VOLUME_ORDER_UP, 1500);
    expect(level() == 35, test, "Up, Up gives 35");
    for (int down = 0; down < 2; down++) order(VOLUME_ORDER_DOWN, 1500);
    expect(level() == 25, test, "Down, Down gives 25");
    standby();
    pass(3000);
    wake();
    expect(level() == 25, test, "a wake keeps 25");
  }
  for (int i = 0; i < 2; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 15, test, "more Downs give 15");
  wake();
  expect(level() == 25, test, "a wake gives the level of the box's own remote");
}

static void test_raised_level_with_a_tv_that_takes(void) {
  const char *test = "from 25, Up and Down with a TV that takes the volume";
  begin((struct pretend_tv){0});
  load_volume("25 0 25\n");
  order(VOLUME_ORDER_UP, 1500);
  expect(level() == 30 && !send_count, test, "Up gives 30");
  order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 25 && !send_count, test, "the box takes the first Down");
  for (int i = 0; i < 2; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 25 && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 2, test,
    "the TV gets the next two");
  wake();
  expect(level() == 25, test, "a wake keeps 25");
}

static void test_mixed_orders_at_a_raised_level(void) {
  const char *test = "mixed orders at a raised level";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  load_volume("10 0 10\n");
  for (int i = 0; i < 10; i++) order(VOLUME_ORDER_UP, 1500);
  order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 55, test, "ten Ups and a Down give 55");
  wake();
  expect(level() == 40, test, "a Down above 40 does not raise the usual level");
  order(VOLUME_ORDER_DOWN, 1500);
  order(VOLUME_ORDER_MUTE, 1500);
  order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 30 && !muted(), test, "Down, Mute, Down gives 30 with sound");
  order(VOLUME_ORDER_UP, 1500);
  wake();
  expect(level() == 40, test, "a usual level of 40 stays after Downs");
  own_remote(UI_KEY_VOLUME_DOWN, 2);
  order(VOLUME_ORDER_UP, 1500);
  for (int i = 0; i < 3; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(level() == 20, test, "the web app goes below the box's own remote");
  wake();
  expect(level() == 30, test, "the box's own remote chose 30");
  for (int i = 0; i < 2; i++) order(VOLUME_ORDER_UP, 1500);
  for (int i = 0; i < 8; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(!level(), test, "the web app reaches 0");
  order(VOLUME_ORDER_UNMUTE, 1500);
  expect(level() == 40, test, "Unmute gives the 40 that the Ups reached");
}

static void test_raised_level_after_a_start(void) {
  const char *test = "a start between Up and Down";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  char path[] = "/tmp/tv_volume_test.XXXXXX";
  close(mkstemp(path));
  volume_load(path);
  own_remote(UI_KEY_VOLUME_DOWN, 9);
  for (int i = 0; i < 2; i++) order(VOLUME_ORDER_UP, 1500);
  durable_save_flush();
  own_remote(UI_KEY_VOLUME_UP, 5);
  volume_load(path);
  expect(level() == 35, test, "the start gives 35");
  for (int i = 0; i < 3; i++) order(VOLUME_ORDER_DOWN, 1500);
  wake();
  expect(level() == 25, test, "the Downs give the level of the box's own remote");
  durable_save_flush();
  unlink(path);
}

static void test_dropped_press_is_not_called_refused(void) {
  const char *test = "a press dropped at a game, with no answer from the TV";
  begin((struct pretend_tv){.absent = 1});
  order(VOLUME_ORDER_DOWN, 4000);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_ON_BOX, test, "the press waits for the box");
  enter(1, 0);
  pass(1000);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_NOT_REACHED, test, "the answer is unavailable");
  expect(level() == FIRST_LEVEL - 5, test, "the box does only the first press");
}

static void test_press_dropped_at_standby(void) {
  const char *test = "a press dropped at standby, with HDMI control off";
  begin((struct pretend_tv){0});
  control_on = remote_on = 0;
  pass(3000);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_ON_BOX, test, "the press waits for the box");
  standby();
  expect(tv_cec_volume_answer(press) == TV_VOLUME_NOT_REACHED, test, "the answer is unavailable");
  expect(!box_changes, test, "the box does not change");
}

static void test_downs_after_a_raise_to_40_with_a_tv_that_takes(void) {
  const char *test = "7 Ups from 5, then 8 Downs, with a TV that takes the volume";
  begin((struct pretend_tv){0});
  raise_to_40_then_downs_and_a_wake(test);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 8, test, "the TV gets all 8 Downs");
}

static void test_downs_after_a_raise_to_40_with_a_tv_that_refuses(void) {
  const char *test = "7 Ups from 5, then 8 Downs, with a TV that refuses";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  raise_to_40_then_downs_and_a_wake(test);
}

static void raise_to_40_then_downs_and_a_wake(const char *test) {
  own_remote(UI_KEY_VOLUME_DOWN, 13);
  for (int i = 0; i < 7; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == 40, test, "the Ups raise the box to 40");
  for (int i = 0; i < 8; i++) order(VOLUME_ORDER_DOWN, 1500);
  wake();
  expect(level() == 40, test, "a wake gives 40");
}

static void enter(int in_game, int in_locked_kids) {
  if (volume_enter_places(in_game, in_locked_kids)) tv_cec_keep_volume_from_box();
}

static void standby(void) {
  tv_cec_let_box_change_volume(0);
}

static void wake(void) {
  volume_return_to_usual();
  tv_cec_note_awake();
  tv_cec_let_box_change_volume(1);
}

static void own_remote(enum ui_key key, int times) {
  int now_level, now_muted;
  for (int i = 0; i < times; i++) volume_press(key, &now_level, &now_muted);
}

static void *end_player_silence(void *argument) {
  volume_silence(0);
  return argument;
}

static void order(enum volume_order wanted, int ms) {
  tv_cec_change_volume(wanted);
  pass(ms);
}

static void tv_speaks(void) {
  hear(CEC_ADDRESS_TV, (const uint8_t[]){CEC_REPORT_POWER_STATUS, 0}, 2);
}

static void load_volume(const char *saved) {
  char path[] = "/tmp/tv_volume_test.XXXXXX";
  const int file = mkstemp(path);
  if (write(file, saved, strlen(saved)) < 0) failures++;
  close(file);
  volume_load(path);
  volume_load("/dev/null");
  unlink(path);
}

static void test_many_taps_on_a_box_that_helps(void) {
  const char *test = "many taps, the TV refuses, the box changes its own sound";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 3,
    .first_try_fails = 1});
  expect(!refused_looks(MANY_TAPS, QUICK_TAP_MS), test, "never told as refused");
  expect(box_changes > 0, test, "the box changes its sound");
}

static void test_many_taps_in_standby(void) {
  const char *test = "many taps in standby, the TV refuses, first refusals lost";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 3,
    .first_try_fails = 1});
  standby();
  expect(refused_looks(MANY_TAPS, QUICK_TAP_MS) > 0, test, "told during the taps");
  expect(first_told_ms <= first_press_refusal_ms() + LOOK_MS + STEP_MS, test,
    "told at the next look");
}

static void test_many_taps_on_a_tv_that_takes_the_key(void) {
  const char *test = "many taps on a TV that takes the key";
  begin((struct pretend_tv){.first_try_fails = 1});
  expect(!refused_looks(MANY_TAPS, QUICK_TAP_MS), test, "no refusal with quick taps");
  expect(!refused_looks(MANY_TAPS, SLOW_TAP_MS), test, "no refusal with slow taps");
  expect(!box_changes, test, "the box keeps its sound");
}

static void test_old_refusal_is_forgotten(void) {
  const char *test = "a refusal of long ago";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  standby();
  settled(tv_cec_change_volume(VOLUME_ORDER_MUTE));
  expect(tv_cec_newest_volume_answer() == TV_VOLUME_REFUSED, test, "told at first");
  tv.refuses = 0;
  pass(TV_VOLUME_RECENT_REFUSAL_MS + STEP_MS);
  settled(tv_cec_change_volume(VOLUME_ORDER_UP));
  expect(tv_cec_newest_volume_answer() == TV_VOLUME_NOT_REFUSED, test, "the new key counts");
}

static void test_press_refused_only(void) {
  const char *test = "the press refused, no word about the release";
  begin((struct pretend_tv){0});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(200);
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  expect(settled(press) == TV_VOLUME_ON_BOX && box_changes == 1, test, "the box does it once");
  const unsigned next = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(tv_cec_volume_answer(next) == TV_VOLUME_ON_BOX, test, "the next one is at once");
}

static void test_release_refused_only(void) {
  const char *test = "only the release refused";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 1});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  expect(settled(press) == TV_VOLUME_ON_BOX && muted(), test, "the box is muted");
  pass(3000);
  expect(box_changes == 1 && !tv_has_proof(), test, "once, and no proof");
  const unsigned next = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  expect(tv_cec_volume_answer(next) == TV_VOLUME_ON_BOX, test, "the next one is at once");
}

static void test_release_refused_only_then_lost(void) {
  const char *test = "only the release refused, then a lost press";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 1});
  order(VOLUME_ORDER_DOWN, 1500);
  tv.absent = 1;
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(press) == TV_VOLUME_ON_BOX && box_changes == 2, test, "the box does both");
}

static void test_both_refusals_in_both_orders(void) {
  const char *test = "the press and the release refused, in both orders";
  static const uint8_t opcodes[] = {CEC_USER_CONTROL_PRESSED, CEC_USER_CONTROL_RELEASED};
  begin((struct pretend_tv){0});
  for (int first = 0; first < 2; first++) {
    for (int gap_ms = 20; gap_ms <= 2000; gap_ms += 660) {
      tv_cec_note_hotplug();
      note_display_connection();
      box_changes = 0;
      const unsigned press = tv_cec_change_volume(VOLUME_ORDER_UP);
      pass(200);
      refuse(CEC_ADDRESS_TV, opcodes[first]);
      pass(gap_ms);
      refuse(CEC_ADDRESS_TV, opcodes[!first]);
      pass(3000);
      expect(tv_cec_volume_answer(press) == TV_VOLUME_ON_BOX, test, "the box has the press");
      expect(box_changes == 1, test, "the box changes once");
      expect(!tv_has_proof(), test, "no proof");
      volume_return_to_usual();
    }
  }
}

static void test_late_release_refusal(void) {
  const char *test = "only the release refused, after 1.5 seconds";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 1500, .lost_refusals = 1});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(1300);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_NOT_REFUSED, test, "taken for a yes at first");
  pass(1000);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_ON_BOX && box_changes == 1, test,
    "then the box does it");
  expect(!tv_has_proof(), test, "no proof");
}

static void test_release_refusal_after_three_seconds(void) {
  const char *test = "a refused release after 4 seconds";
  begin((struct pretend_tv){0});
  order(VOLUME_ORDER_DOWN, 4200);
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_RELEASED);
  expect(tv_has_proof(), test, "the proof stays");
}

static void test_lost_press_without_and_with_proof(void) {
  const char *test = "a press lost on the cable";
  begin((struct pretend_tv){.absent = 1});
  const unsigned first = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(first) == TV_VOLUME_ON_BOX, test, "no proof before: the box does it");
  tv.absent = 0;
  pass(31000);
  order(VOLUME_ORDER_UP, 1500);
  order(VOLUME_ORDER_DOWN, 1500);
  tv.absent = 1;
  const unsigned second = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(settled(second) == TV_VOLUME_NOT_REACHED, test, "proof before: told as lost");
}

static void test_three_slow_presses_with_the_first_refusal_lost(void) {
  const char *test = "only the release refused, then two more presses";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 1});
  for (int i = 0; i < 3; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(box_changes == 3, test, "the box does all three");
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 1, test, "the TV gets one");
}

static void test_release_refusal_while_the_next_press_goes_out(void) {
  const char *test = "the release refused while the next press goes out";
  begin((struct pretend_tv){0});
  const unsigned first = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  const unsigned second = tv_cec_change_volume(VOLUME_ORDER_UP);
  const struct volume_press *next = &tv_volume.presses[second % TV_VOLUME_PRESSES];
  for (int i = 0; i < 200 && next->state != VOLUME_PRESS_SENDING; i++) pass(STEP_MS);
  expect(next->state == VOLUME_PRESS_SENDING, test, "the second goes out");
  expect(tv_volume.presses[first % TV_VOLUME_PRESSES].state == VOLUME_PRESS_SENT, test,
    "the first has gone out");
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_RELEASED);
  pass(1500);
  expect(tv_cec_volume_answer(first) == TV_VOLUME_ON_BOX && box_changes == 1, test,
    "the box does the first");
  expect(tv_cec_volume_answer(second) == TV_VOLUME_NOT_REFUSED, test, "the TV has the second");
}

static void test_run_of_the_owners_log(void) {
  const char *test = "a quick run, the first three refusals lost, as in a real log";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 3,
    .first_try_fails = 1});
  unsigned presses[10];
  for (int i = 0; i < 10; i++) {
    presses[i] = tv_cec_change_volume(VOLUME_ORDER_DOWN);
    pass(QUICK_TAP_MS);
  }
  pass(1000);
  int told[TV_VOLUME_ON_BOX + 1] = {0};
  for (int i = 0; i < 10; i++) told[tv_cec_volume_answer(presses[i])]++;
  expect(!tv_has_proof(), test, "no proof");
  expect(told[TV_VOLUME_ON_BOX] == 10 && box_changes == 10, test, "the box does each one once");
  const unsigned next = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  expect(tv_cec_volume_answer(next) == TV_VOLUME_ON_BOX, test, "the next one is at once");
}

static void test_release_refusal_after_an_old_proof(void) {
  const char *test = "a TV that took the volume, then only a release refused";
  begin((struct pretend_tv){0});
  order(VOLUME_ORDER_DOWN, 5000);
  tv.refuses = tv.lost_refusals = 1;
  tv.delay_ms = USUAL_DELAY_MS;
  order(VOLUME_ORDER_DOWN, 1500);
  expect(box_changes == 1, test, "the box does that one");
  tv.refuses = 0;
  const int sent = sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  order(VOLUME_ORDER_UP, 1500);
  expect(level() == FIRST_LEVEL, test, "an Up brings the box back first");
  order(VOLUME_ORDER_DOWN, 1500);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == sent + 1 && box_changes == 2, test,
    "the TV gets the next one");
  expect(tv_has_proof(), test, "and gives proof again");
}

static void test_release_refusals_of_an_amplifier(void) {
  const char *test = "an amplifier that refuses, a TV that takes, three quick presses";
  begin((struct pretend_tv){.amplifier = 1, .amplifier_refuses = 1, .delay_ms = USUAL_DELAY_MS});
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 1}, 2);
  for (int i = 0; i < 3; i++) order(VOLUME_ORDER_DOWN, STEP_MS);
  pass(3000);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 3 && !box_changes, test,
    "the TV gets all three");
  expect(tv_has_proof() && !tv_volume.proved_by[VOLUME_DEVICE_AMPLIFIER], test,
    "the TV has proof and the amplifier has none");
}

static void test_tv_that_refuses_each_release(void) {
  const char *test = "a TV that takes each press and refuses each release";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 1000});
  for (int i = 0; i < 5; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(box_changes == 5 && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 1, test,
    "the first is done twice, the others by the box only");
  for (int i = 0; i < 5; i++) order(VOLUME_ORDER_UP, 1500);
  expect(level() == FIRST_LEVEL, test, "as many Ups bring the box back");
  pass(31000);
  order(VOLUME_ORDER_MUTE, 1500);
  expect(muted() && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 2, test,
    "after 30 seconds Mute mutes both");
  order(VOLUME_ORDER_MUTE, 1500);
  expect(!muted() && sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 2, test,
    "the next Mute brings back the box only");
}

static void test_lone_presses_of_the_owners_log(void) {
  const char *test = "the first seven presses of a real person, each with only the release refused";
  static const enum volume_order orders[] = {VOLUME_ORDER_MUTE, VOLUME_ORDER_MUTE,
    VOLUME_ORDER_MUTE, VOLUME_ORDER_UNMUTE, VOLUME_ORDER_DOWN, VOLUME_ORDER_DOWN,
    VOLUME_ORDER_DOWN};
  static const int muted_after[] = {1, 0, 1, 0, 0, 0, 0};
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 1000,
    .first_try_fails = 1});
  for (int spaced = 0; spaced < 2; spaced++) {
    const int sent = sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
    box_changes = 0;
    volume_return_to_usual();
    for (int i = 0; i < 7; i++) {
      order(orders[i], spaced ? 60000 : 5000);
      expect(box_changes == i + 1 && muted() == muted_after[i], test, "each one changes the box");
    }
    expect(level() == FIRST_LEVEL - 15, test, "three steps");
    const int asked = sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) - sent;
    expect(asked == (spaced ? 5 : 2), test,
      "the TV is asked once for each key in a run, and after each pause unless the box is muted");
    pass(60000);
  }
}

static void test_seven_lone_downs_of_the_owners_tv(void) {
  const char *test = "seven Downs, 60 seconds apart, each with only the release refused";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 1000,
    .first_try_fails = 1});
  for (int i = 0; i < 7; i++) order(VOLUME_ORDER_DOWN, 60000);
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 7, test, "the TV gets each one");
  expect(box_changes == 7 && level() == FIRST_LEVEL - 35, test, "the box does each one once");
}

static void test_release_refusals_in_every_order(void) {
  const char *test = "three quick presses, each pattern of lost refusals and each delay";
  begin((struct pretend_tv){0});
  for (int lost = 0; lost < 8; lost++) {
    for (int delay_ms = 20; delay_ms <= 2000; delay_ms += 180) {
      tv_cec_note_hotplug();
      note_display_connection();
      box_changes = 0;
      const int64_t start_ms = pretend_now_ms();
      unsigned presses[3];
      for (int i = 0; i < 3; i++) presses[i] = tv_cec_change_volume(VOLUME_ORDER_UP);
      for (int i = 0; i < 3; i++) {
        pass((int)(start_ms + 150 * (i + 1) + delay_ms - pretend_now_ms()));
        if (!(lost >> i & 1)) refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
        pass(STEP_MS);
        refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_RELEASED);
      }
      pass(3500);
      int on_box = 0;
      for (int i = 0; i < 3; i++) on_box += tv_cec_volume_answer(presses[i]) == TV_VOLUME_ON_BOX;
      expect(!tv_has_proof(), test, "never proof");
      expect(on_box == 3 && box_changes == 3, test, "each press changes the box once");
      volume_return_to_usual();
    }
  }
}

static void test_mute_refused_and_up_taken_at_once(void) {
  const char *test = "Mute refused with both answers, Volume up taken";
  begin((struct pretend_tv){0});
  const unsigned mute = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  const unsigned up = tv_cec_change_volume(VOLUME_ORDER_UP);
  pass(300);
  expect(tv_volume.presses[up % TV_VOLUME_PRESSES].state == VOLUME_PRESS_SENT, test,
    "both have gone out");
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  pass(200);
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_RELEASED);
  pass(3000);
  expect(tv_cec_volume_answer(mute) == TV_VOLUME_ON_BOX && muted(), test, "the box is muted");
  expect(tv_cec_volume_answer(up) == TV_VOLUME_NOT_REFUSED && box_changes == 1, test,
    "the Up stays with the TV");
}

static void test_amplifier_that_refuses_only_the_release(void) {
  const char *test = "an amplifier that refuses only the release";
  begin((struct pretend_tv){.amplifier = 1, .refuses = 1, .delay_ms = USUAL_DELAY_MS});
  for (int tv_refuses = 0; tv_refuses < 2; tv_refuses++) {
    hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 0}, 2);
    hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 1}, 2);
    tv.refuses = tv_refuses;
    const int sent = sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
    const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
    pass(400);
    refuse(CEC_ADDRESS_AMPLIFIER, CEC_USER_CONTROL_RELEASED);
    const enum tv_volume_answer wanted = tv_refuses ? TV_VOLUME_ON_BOX : TV_VOLUME_NOT_REFUSED;
    expect(settled(press) == wanted && box_changes == tv_refuses, test,
      tv_refuses ? "then the box" : "the TV has it");
    expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == sent + 1, test, "the TV got it");
    pass(31000);
  }
}

static void test_release_refused_in_standby(void) {
  const char *test = "only the release refused, in standby";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 1});
  standby();
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
  expect(settled(press) == TV_VOLUME_REFUSED, test, "the answer is refused");
  expect(tv_cec_newest_volume_answer() == TV_VOLUME_REFUSED, test, "also for the web app");
  wake();
  pass(5000);
  expect(!box_changes && !muted(), test, "the box keeps its sound, also after a wake");
}

static void test_release_refused_after_a_game_or_a_wake(void) {
  const char *test = "only the release refused, after a game opens or a wake";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 900, .lost_refusals = 1000});
  for (int by_wake = 0; by_wake < 2; by_wake++) {
    const unsigned press = tv_cec_change_volume(VOLUME_ORDER_MUTE);
    pass(300);
    if (by_wake) {
      standby();
      wake();
    } else enter(1, 0);
    expect(settled(press) == TV_VOLUME_REFUSED, test, "the answer is refused");
    pass(3000);
    expect(!box_changes && !muted(), test, "the box keeps its sound");
    enter(0, 0);
    pass(31000);
  }
}

static void test_reason_of_a_refusal(void) {
  const char *test = "each reason of a refusal";
  static const uint8_t opcodes[] = {CEC_USER_CONTROL_PRESSED, CEC_USER_CONTROL_RELEASED};
  begin((struct pretend_tv){0});
  for (uint8_t reason = 0; reason <= 5; reason++) {
    for (int of_release = 0; of_release < 2; of_release++) {
      const int counts = !of_release || reason == 0;
      tv_cec_note_hotplug();
      note_display_connection();
      box_changes = 0;
      volume_return_to_usual();
      const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
      pass(300);
      refuse_as(CEC_ADDRESS_TV, opcodes[of_release], reason);
      pass(3000);
      expect(box_changes == counts, test, counts
        ? "the box does the press once"
        : "a release refused with another reason than 0 changes nothing");
      expect(tv_cec_volume_answer(press) == (counts ? TV_VOLUME_ON_BOX : TV_VOLUME_NOT_REFUSED),
        test, "the answer names the device");
    }
  }
}

static void test_release_refused_without_a_reason(void) {
  const char *test = "a release refused with no reason";
  begin((struct pretend_tv){0});
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(300);
  hear(CEC_ADDRESS_TV, (const uint8_t[]){CEC_FEATURE_ABORT, CEC_USER_CONTROL_RELEASED}, 2);
  pass(3000);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_NOT_REFUSED && !box_changes, test,
    "the press stays with the TV");
}

static void test_tv_that_refuses_each_release_with_another_reason(void) {
  const char *test = "a TV that takes each press and refuses each release with reason 4";
  begin((struct pretend_tv){.refuses = 1, .reason = 4, .delay_ms = USUAL_DELAY_MS,
    .lost_refusals = 1000});
  for (int i = 0; i < 3; i++) order(VOLUME_ORDER_DOWN, 1500);
  expect(!box_changes, test, "the box keeps its sound");
  expect(sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED) == 3, test, "the TV gets all three");
}

static void test_amplifier_that_refuses_the_release_with_another_reason(void) {
  const char *test = "an amplifier that refuses only the release with reason 4";
  begin((struct pretend_tv){.amplifier = 1, .delay_ms = USUAL_DELAY_MS});
  hear(CEC_ADDRESS_AMPLIFIER, (const uint8_t[]){CEC_SET_SYSTEM_AUDIO_MODE, 1}, 2);
  const unsigned press = tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(400);
  refuse_as(CEC_ADDRESS_AMPLIFIER, CEC_USER_CONTROL_RELEASED, 4);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED && !box_changes, test, "the amplifier has it");
  expect(!sent_to(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED), test, "the TV gets nothing");
}

static void test_release_refusal_after_another_tv(void) {
  const char *test = "a press refused, then another TV that refuses only the release";
  begin((struct pretend_tv){0});
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(200);
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  pass(STEP_MS);
  volume_return_to_usual();
  tv_cec_note_hotplug();
  note_display_connection();
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(500);
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_RELEASED);
  pass(3000);
  expect(box_changes == 2, test, "the refusal of the new TV counts");
}

static void test_old_refusal_does_not_hide_a_new_one(void) {
  const char *test = "only the press refused, and a minute later only the release";
  begin((struct pretend_tv){0});
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(300);
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
  pass(60000);
  tv_cec_change_volume(VOLUME_ORDER_DOWN);
  pass(500);
  refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_RELEASED);
  pass(3000);
  expect(box_changes == 2, test, "the box does both");
}

static void test_undo_before_and_after_a_refusal(void) {
  static const int delays[] = {80, 600, 900, 1200, 1500};
  static const int undos[] = {200, 600, 1000, 2000};
  static const int lost[] = {0, 1, 1000};
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  for (int i = 0; i < SPOKEN_ORDERS * 2 * 3 * 5 * 4; i++) {
    start_spoken("Undo before or after a refusal", (struct pretend_tv){.refuses = 1,
      .first_try_fails = i / 4 % 2, .lost_refusals = lost[i / 8 % 3],
      .delay_ms = delays[i / 24 % 5]});
    say(spoken_orders[i % 4]);
    spoken_turns(undos[i / 120]);
    voice_turn(1);
    spoken_turns(8000);
    expect_spoken(!spoken.undone, "at the end");
  }
}

static void test_undo_in_the_turn_of_the_refusal(void) {
  static const char *const places[] = {"refused before the keys", "refused between keys and voice",
    "refused between voice and the box", "refused after the box"};
  begin((struct pretend_tv){0});
  for (int i = 0; i < SPOKEN_ORDERS * 4 * 3; i++) {
    const int place = i / 4 % 4;
    const int back_turn = i / 16;
    start_spoken("Undo in the turn of the refusal", (struct pretend_tv){0});
    say(spoken_orders[i % 4]);
    spoken_turns(300);
    for (int turn = 0; turn < 3; turn++) {
      if (turn == 1 && place == 0) refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
      const int back = turn == back_turn && spoken.panel;
      if (turn == 1 && place == 1) refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
      voice_turn(back);
      if (turn == 1 && place == 2) refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
      take_box_orders();
      if (turn == 1 && place == 3) refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
      pretend_sleep_ms(STEP_MS);
    }
    spoken_turns(300);
    if (spoken.undone) refuse(CEC_ADDRESS_TV, CEC_USER_CONTROL_PRESSED);
    spoken_turns(8000);
    const int known_wrong = place == 2 && back_turn == 2 && spoken.order != VOLUME_ORDER_UNMUTE;
    expect(!known_wrong || spoken.undone, spoken.test, "the known wrong row has an Undo");
    expect_spoken(!spoken.undone || known_wrong, known_wrong
      ? "the known wrong row (refused between voice and the box, Back in the next turn) changed"
      : places[place]);
  }
}

static void test_undo_on_a_tv_that_takes_the_key(void) {
  static const int undos[] = {0, 100, 1000, 3000, 5900};
  begin((struct pretend_tv){0});
  for (int i = 0; i < SPOKEN_ORDERS * 5; i++) {
    start_spoken("Undo on a TV that does the key", (struct pretend_tv){0});
    say(spoken_orders[i % 4]);
    spoken_turns(undos[i / 4]);
    voice_turn(1);
    spoken_turns(8000);
    int level_steps, mute_keys;
    tv_sound(&level_steps, &mute_keys);
    expect(spoken.undone && !level_steps && mute_keys % 2 == 0, spoken.test, "the TV is as before");
    expect_spoken(0, "the box stays as it was");
  }
}

static void test_undo_with_no_answer(void) {
  static const int undos[] = {0, 40, 100, 200, 1000, 3000, 5000};
  begin((struct pretend_tv){.absent = 1});
  for (int i = 0; i < SPOKEN_ORDERS * 7; i++) {
    start_spoken("Undo with no TV on the wire", (struct pretend_tv){.absent = 1});
    say(spoken_orders[i % 4]);
    spoken_turns(undos[i / 4]);
    voice_turn(1);
    spoken_turns(8000);
    expect_spoken(!spoken.undone, "at the end");
  }
}

static void test_undo_with_control_off(void) {
  begin((struct pretend_tv){0});
  control_on = remote_on = 0;
  for (int i = 0; i < SPOKEN_ORDERS; i++) {
    start_spoken("Back with HDMI control off", (struct pretend_tv){0});
    say(spoken_orders[i]);
    voice_turn(1);
    spoken_turns(8000);
    expect(!spoken.undone, spoken.test, "the box does it at once and shows no panel");
    expect_spoken(1, "at the end");
  }
}

static void test_second_command_after_an_undo(void) {
  static const struct pretend_tv tvs[] = {{.refuses = 1, .delay_ms = USUAL_DELAY_MS},
    {.refuses = 1, .delay_ms = 1200}, {0}, {.absent = 1}};
  static const int undos[] = {40, 1000};
  static const int gaps[] = {0, 500, 1500};
  begin((struct pretend_tv){0});
  for (int i = 0; i < SPOKEN_ORDERS * SPOKEN_ORDERS * 4 * 2 * 3; i++) {
    const struct pretend_tv wanted = tvs[i / 16 % 4];
    start_spoken("a second command after an Undo", wanted);
    say(spoken_orders[i % 4]);
    spoken_turns(undos[i / 64 % 2]);
    voice_turn(1);
    if (!spoken.undone) continue;
    spoken_turns(gaps[i / 128]);
    say(spoken_orders[i / 4 % 4]);
    spoken_turns(8000);
    const int tv_takes = !wanted.refuses && !wanted.absent;
    expect_spoken(!tv_takes, "only the second command counts");
  }
}

static void start_spoken(const char *test, struct pretend_tv wanted) {
  tv = (struct pretend_tv){0};
  pass(31000);
  volume_return_to_usual();
  send_count = abort_count = abort_told = frame_tries = 0;
  tv = wanted;
  spoken = (struct spoken){.test = test};
}

static void say(enum volume_order wanted) {
  spoken.order = wanted;
  spoken.words = spoken.undone = 0;
  spoken.panel = 1;
  spoken.waits = tv_cec_change_volume(wanted);
  voice_turn(0);
  take_box_orders();
}

static void voice_turn(int back) {
  const int undo_asked = back && spoken.panel;
  if (undo_asked) spoken.panel = 0;
  const enum tv_volume_answer answer = spoken.waits ? tv_cec_volume_answer(spoken.waits)
    : TV_VOLUME_WAITING;
  if (answer != TV_VOLUME_WAITING && answer != TV_VOLUME_NOT_REFUSED) {
    spoken.waits = 0;
    spoken.panel = 0;
    spoken.words = answer != TV_VOLUME_ON_BOX;
  }
  if (undo_asked) undo_spoken();
}

static void undo_spoken(void) {
  spoken.undone = 1;
  spoken.waits = 0;
  tv_cec_change_volume(other_way(spoken.order));
  tv_cec_keep_volume_from_box();
}

static void spoken_turns(int ms) {
  for (int passed = 0; passed < ms; passed += STEP_MS) {
    pretend_sleep_ms(STEP_MS);
    voice_turn(0);
    take_box_orders();
  }
}

static enum volume_order other_way(enum volume_order wanted) {
  return wanted == VOLUME_ORDER_UP ? VOLUME_ORDER_DOWN
    : wanted == VOLUME_ORDER_DOWN ? VOLUME_ORDER_UP
    : wanted == VOLUME_ORDER_MUTE ? VOLUME_ORDER_UNMUTE : VOLUME_ORDER_MUTE;
}

static void expect_spoken(int box_did, const char *when) {
  const int step = !box_did ? 0 : spoken.order == VOLUME_ORDER_UP ? 5
    : spoken.order == VOLUME_ORDER_DOWN ? -5 : 0;
  const int wants_mute = box_did && spoken.order == VOLUME_ORDER_MUTE;
  const int right = level() == FIRST_LEVEL + step && muted() == wants_mute && !spoken.words;
  if (right) return;
  failures++;
  printf("FAIL %s, %s: order %d, undone %d, level %d, muted %d, words %d\n", spoken.test, when,
    (int)spoken.order, spoken.undone, level(), muted(), spoken.words);
}

static void tv_sound(int *level_steps, int *mute_keys) {
  *level_steps = *mute_keys = 0;
  for (int i = 0; i < send_count; i++) {
    if (sends[i].opcode != CEC_USER_CONTROL_PRESSED) continue;
    *level_steps += (sends[i].operand == CEC_UI_VOLUME_UP) -
      (sends[i].operand == CEC_UI_VOLUME_DOWN);
    *mute_keys += sends[i].operand == CEC_UI_MUTE;
  }
}

static void refuse_as(uint8_t source, uint8_t opcode, uint8_t reason) {
  hear(source, (const uint8_t[]){CEC_FEATURE_ABORT, opcode, reason}, 3);
}

static void refuse(uint8_t source, uint8_t opcode) {
  refuse_as(source, opcode, 0);
}

static int tv_has_proof(void) {
  return tv_volume.proved_by[VOLUME_DEVICE_TV] != 0;
}

static int64_t first_press_refusal_ms(void) {
  for (int i = 0; i < abort_count; i++) {
    const uint8_t *bytes = aborts[i].bytes;
    if (bytes[0] == CEC_FEATURE_ABORT && bytes[1] == CEC_USER_CONTROL_PRESSED) {
      return aborts[i].at_ms;
    }
  }
  return 0;
}

static int refused_looks(int taps, int gap_ms) {
  int refused = 0;
  int64_t look_ms = pretend_now_ms() + LOOK_MS;
  for (int tap = 0; tap < taps; tap++) {
    tv_cec_change_volume(VOLUME_ORDER_UP);
    for (int waited = 0; waited < gap_ms; waited += STEP_MS) {
      pass(STEP_MS);
      if (pretend_now_ms() < look_ms) continue;
      look_ms += LOOK_MS;
      const enum tv_volume_answer answer = tv_cec_newest_volume_answer();
      if (answer != TV_VOLUME_REFUSED && answer != TV_VOLUME_NOT_REACHED) continue;
      if (!refused++) first_told_ms = pretend_now_ms();
    }
  }
  return refused;
}

static void begin(struct pretend_tv wanted) {
  tv = wanted;
  ready = 1;
  ask_plan.connected = 1;
  tv_cec_let_box_change_volume(1);
  pthread_t thread;
  pthread_create(&thread, NULL, outbox_thread, NULL);
  pthread_create(&thread, NULL, tv_thread, NULL);
  pass(STEP_MS);
}

static void *tv_thread(void *argument) {
  for (;;) {
    pretend_sleep_ms(10);
    while (abort_told < abort_count && aborts[abort_told].at_ms <= pretend_now_ms()) {
      const struct abort_due *due = &aborts[abort_told++];
      hear(due->source, due->bytes, due->bytes[0] == CEC_FEATURE_ABORT ? 3 : 2);
    }
  }
  return argument;
}

static void hear(uint8_t source, const uint8_t *bytes, unsigned length) {
  uint8_t frame[8] = {source, 0x8};
  memcpy(frame + 2, bytes, length);
  receive_message(frame + 2, length, NULL, 0x8);
}

static void pass(int ms) {
  for (int passed = 0; passed < ms; passed += STEP_MS) {
    pretend_sleep_ms(STEP_MS);
    take_box_orders();
  }
}

static void take_box_orders(void) {
  enum volume_order order;
  while ((order = tv_cec_take_box_volume()) != VOLUME_ORDER_NONE) {
    int now_level, now_muted;
    box_changes++;
    box_changed_ms = pretend_now_ms();
    volume_stand_in(order, &now_level, &now_muted);
  }
}

static enum tv_volume_answer settled(unsigned press) {
  for (int i = 0; i < 200 && tv_cec_volume_answer(press) == TV_VOLUME_WAITING; i++) {
    pass(STEP_MS);
  }
  pass(STEP_MS);
  return tv_cec_volume_answer(press);
}

static int sent_to(int destination, int opcode) {
  int found = 0;
  for (int i = 0; i < send_count; i++) {
    found += sends[i].destination == destination && sends[i].opcode == opcode;
  }
  return found;
}

static int level(void) {
  int now_level, now_muted, silenced;
  volume_read(&now_level, &now_muted, &silenced);
  return now_level;
}

static int muted(void) {
  int now_level, now_muted, silenced;
  volume_read(&now_level, &now_muted, &silenced);
  return now_muted;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void owe(uint8_t source, uint8_t opcode, uint8_t first, uint8_t second) {
  if (abort_count == SENDS_LIMIT) {
    printf("FAIL more answers than the pretend TV can hold\n");
    _exit(1);
  }
  aborts[abort_count++] = (struct abort_due){pretend_now_ms() + tv.delay_ms, source,
    {opcode, first, second}};
}

int yhw_vout_sendHdmiCecMessage(int destination, int opcode, int length,
  const uint8_t *operands) {
  const int to_amplifier = destination == CEC_ADDRESS_AMPLIFIER;
  const int operand = length > 1 && operands ? operands[0] : -1;
  pretend_usleep(tv.send_ms ? (unsigned)tv.send_ms * 1000 : 60000);
  if (to_amplifier ? !tv.amplifier : tv.absent) return VENDOR_FAILED;
  if (tv.first_try_fails && frame_tries++ % 2 == 0) return VENDOR_FAILED;
  sends[send_count++ % SENDS_LIMIT] = (struct sent_frame){destination, opcode, operand};
  if (opcode == CEC_GIVE_SYSTEM_AUDIO_MODE_STATUS) {
    owe(CEC_ADDRESS_AMPLIFIER, CEC_SYSTEM_AUDIO_MODE_STATUS, 1, 0);
  }
  const int key = opcode == CEC_USER_CONTROL_PRESSED || opcode == CEC_USER_CONTROL_RELEASED;
  const int covered = !tv.refuses_only || operand == tv.refuses_only;
  const int refused = to_amplifier ? tv.amplifier_refuses : tv.refuses && covered;
  const int lost = refused && opcode == CEC_USER_CONTROL_PRESSED && tv.lost_refusals > 0;
  tv.lost_refusals -= lost;
  if (key && refused && !lost) {
    owe((uint8_t)destination, CEC_FEATURE_ABORT, (uint8_t)opcode, (uint8_t)tv.reason);
  }
  return 0;
}

int yhw_aout_setVolume(int wanted) { return wanted < 0; }
int yhw_aout_setMute(int wanted) {
  if (slow_sound_calls) pretend_usleep(wanted ? 5000 : 1000);
  hardware_muted = wanted;
  return 0;
}
int yhw_vout_setHdmiCecInit(void) { return 0; }
int yhw_vout_setHdmiCecDisable(void) { return 0; }
int yhw_vout_setHdmiCecCallback(cec_received_fn callback) { return !callback; }
int yhw_vout_getStbHdmiCecInfo(uint8_t *info) { return !info; }
int yhw_vout_getHdmiConnectStatus(int *connected, int *powered) {
  *connected = *powered = 1;
  return 0;
}
void NEXUS_Platform_GetConfiguration(void *configuration) { (void)configuration; }
void NEXUS_Cec_GetSettings(void *cec, void *settings) { (void)cec, (void)settings; }
int NEXUS_Cec_SetSettings(void *cec, const void *settings) { return !cec || !settings; }
int NEXUS_Cec_GetStatus(void *cec, void *status) { return !cec || !status; }
int maker_can(enum maker_feature feature) { return (int)feature < 0; }
int nexus_size_fits(enum nexus_size size, void *handle) { return (int)size >= 0 && handle; }
int settings_tv_control(void) { return control_on; }
int settings_tv_remote(void) { return remote_on; }
int settings_follow_tv(void) { return control_on; }
void display_request_tv_off_standby(void) {}
void display_request_tv_wake(void) {}
void *pretend_dlsym(void *library, const char *name) { return library && name ? library : NULL; }
