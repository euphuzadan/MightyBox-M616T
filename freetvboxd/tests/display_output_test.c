#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "display_output.h"
#include "output_format.h"
#include "picture_shape.h"

#define REFUSES_NOTHING -1
#define RUN_GROUPS 20
#define RUNS_IN_GROUP 50
#define RUN_STEPS 40

#define NO_CHOICE UI_RESOLUTION_COUNT, UI_PICTURE_RATE_COUNT
#define LISTS(system) (1u << (system))
#define HD_READY (LISTS(TV_SYSTEM_720P_50) | LISTS(TV_SYSTEM_720P_60) | LISTS(TV_SYSTEM_1080I_50))

static int failures;
static int64_t now_ms = 1000;
static int hd_system = TV_SYSTEM_1080P_50;
static int refused_system = REFUSES_NOTHING;
static int pip_stuck;
static int connected = 1;
static const char *tv_model = "FULL HD";
static unsigned tv_listed = ~0u;
static int format_changes;
static int copy_settled;
static int copy_measured;
static int changes_during_a_copy;
static int sound_changes;
static int saved_rate = -1;
static int saved_resolution = -1;
static int question_showing;
static int question_seconds;
static char message[80];
static int offered;
static int menus_sharp = 1;
static int something_plays;
static uint32_t random_state;
static int lands_on;
static const char *brief_name;
static int64_t dropped_ms;
static int game_plays;
static int pip_waits;
static int formats_told;
static int connects_after;
static int shown_hertz;
static enum ui_resolution shown_setting;
static char shown_now[32];
static char shown_automatic[32];
static char asked_about[32];
static char asked_previous[32];

static void test_kept(void);
static void test_timeout(void);
static void test_timeout_with_a_failing_restore(void);
static void test_restart(void);
static void test_refused_format(void);
static void test_standby(void);
static void test_standby_during_a_failing_restore(void);
static void test_sixty_at_start(void);
static void test_resolution_keeps_rate(void);
static void test_late_tv_without_a_choice(void);
static void test_late_tv_on_automatic(void);
static void test_late_tv_with_a_slow_list(void);
static void test_same_tv_again(void);
static void test_other_tv(void);
static void test_other_tv_without_a_gap(void);
static void test_other_tv_during_a_question(void);
static void test_late_tv_in_standby(void);
static void test_other_tv_in_standby(void);
static void test_other_tv_just_before_the_wake(void);
static void test_other_tv_during_a_game(void);
static void test_pip_in_4k(void);
static void test_pip_in_full_hd(void);
static void test_other_resolution_during_pip(void);
static void test_other_tv_during_pip(void);
static void test_4k_trial(void);
static void test_4k_trial_ends_early(void);
static void test_4k_refusals(void);
static void test_4k_activity_without_switch(void);
static void test_4k_failures(void);
static void test_game_restore_retry(void);
static void test_offer_waits_for_the_answer(void);
static void test_offer_accepted_and_kept(void);
static void test_offer_without_an_answer(void);
static void test_offer_after_a_power_cut(void);
static void test_offer_declined(void);
static void test_offer_after_a_try_in_settings(void);
static void test_no_offer(void);
static void test_offer_waits_for_quiet(void);
static void test_offer_waits_for_the_4k_trial(void);
static void test_question_names_both(void);
static void test_question_after_sixty_hertz(void);
static void test_automatic_before_it_is_chosen(void);
static void test_automatic_with_a_late_tv(void);
static void test_4k_from_fetch(void);
static void test_4k_from_fetch_at_the_start(void);
static void test_4k_from_fetch_with_a_choice(void);
static void test_4k_from_fetch_without_1080p50(void);
static void test_4k_from_fetch_with_a_late_tv(void);
static void test_4k_from_fetch_in_standby(void);
static void test_4k_from_fetch_while_something_plays(void);
static void test_4k_from_fetch_with_live_tv_at_the_wake(void);
static void test_4k_with_lists_that_come_and_go(void);
static void test_4k_from_fetch_with_a_game(void);
static void test_a_game_after_a_guess(void);
static void test_4k_at_the_start_waits_for_the_tv(void);
static void test_4k_at_green_while_a_restore_is_due(void);
static void test_unknown_format_from_fetch(void);
static void test_4k_words_without_a_list(void);
static void test_wake_shows_the_real_picture(void);
static void test_a_tv_that_reconnects_at_each_change(void);
static void test_a_new_tv_behind_an_amplifier(void);
static void test_words_for_a_60_hz_monitor(void);
static void test_a_failed_change_gets_a_new_try(void);
static void test_the_end_of_a_game_that_fails(void);
static void test_a_game_rate_that_fails(void);
static void test_a_standby_format_that_fails(void);
static void test_the_limit_lets_a_needed_change_pass(void);
static void test_a_held_change_waits_for_quiet(void);
static void test_a_steady_list_with_many_signals(void);
static void test_no_limit_below_4k(void);
static void test_random_runs_below_4k(void);
static void use_tv_model(const char *model, unsigned listed);
static uint32_t hash_of_runs(int group);
static uint32_t random_run(uint32_t seed);
static void random_step(void);
static void random_tv(void);
static uint32_t random_below(uint32_t limit);
static uint32_t mixed(uint32_t hash, uint32_t value);
static void test_4k_at_green(void);
static void test_4k_at_green_after_the_way_back(void);
static void test_4k_at_green_without_a_list(void);
static void test_4k_at_green_that_fails(void);
static void test_4k_at_green_during_the_4k_test(void);
static void test_menus_wait_for_a_restart(void);
static int offers_with(unsigned listed, int system, enum ui_resolution resolution,
  enum ui_picture_rate rate);
static void test_no_change_during_a_screen_copy(void);
static int status_has(const char *text);
static void start(enum ui_resolution resolution, enum ui_picture_rate rate);
static void wait_ms(int64_t duration_ms);
static void expect(int condition, const char *test, const char *what);

static void test_rate50(void) {
  start(UI_RESOLUTION_1080P,UI_PICTURE_RATE_60);
  display_output_set_game_rate(50);
  expect(hd_system==TV_SYSTEM_1080P_50 && display_output_shown_hertz()==50,"PAL","switch");
  display_output_set_game_rate(0);
  expect(hd_system==TV_SYSTEM_1080P_60 && display_output_shown_hertz()==60,"PAL","restore");
  start(UI_RESOLUTION_2160P, UI_PICTURE_RATE_50);
  for (int i=0;i<50;i++) {
    display_output_set_game_rate(60);
    expect(hd_system==TV_SYSTEM_2160P_60 && display_output_shown_hertz()==60,"UHD","switch");
    display_output_set_game_rate(0);
    expect(hd_system==TV_SYSTEM_2160P_50 && display_output_shown_hertz()==50,"UHD","restore");
  }
}
int main(int count, char **words) {
  if (count > 1 && !strcmp(words[1], "runs")) {
    for (int group = 0; group < RUN_GROUPS; group++) fprintf(stderr, "0x%08xu,\n", hash_of_runs(group));
    return 0;
  }
  static void (*const tests[])(void) = {
    test_rate50, test_kept, test_timeout, test_timeout_with_a_failing_restore, test_restart,
    test_refused_format, test_standby, test_standby_during_a_failing_restore,
    test_sixty_at_start, test_resolution_keeps_rate, test_late_tv_without_a_choice,
    test_late_tv_on_automatic, test_late_tv_with_a_slow_list, test_same_tv_again, test_other_tv,
    test_other_tv_without_a_gap, test_other_tv_during_a_question, test_late_tv_in_standby,
    test_other_tv_in_standby, test_other_tv_just_before_the_wake, test_other_tv_during_a_game,
    test_pip_in_4k, test_pip_in_full_hd, test_other_resolution_during_pip, test_other_tv_during_pip,
    test_4k_trial, test_4k_trial_ends_early, test_4k_refusals, test_4k_failures,
    test_game_restore_retry, test_4k_activity_without_switch,
    test_offer_waits_for_the_answer, test_offer_accepted_and_kept, test_offer_without_an_answer,
    test_offer_after_a_power_cut, test_offer_declined, test_no_offer, test_offer_waits_for_quiet,
    test_offer_after_a_try_in_settings, test_offer_waits_for_the_4k_trial, test_4k_from_fetch,
    test_4k_from_fetch_at_the_start,
    test_4k_from_fetch_with_a_choice,
    test_4k_from_fetch_without_1080p50,
    test_4k_from_fetch_with_a_late_tv,
    test_4k_from_fetch_in_standby,
    test_4k_from_fetch_while_something_plays,
    test_4k_from_fetch_with_live_tv_at_the_wake, test_4k_at_green,
    test_4k_at_green_after_the_way_back, test_4k_at_green_without_a_list,
    test_4k_with_lists_that_come_and_go,
    test_4k_from_fetch_with_a_game,
    test_a_game_after_a_guess,
    test_4k_at_the_start_waits_for_the_tv,
    test_4k_at_green_while_a_restore_is_due,
    test_unknown_format_from_fetch,
    test_4k_words_without_a_list,
    test_wake_shows_the_real_picture,
    test_a_tv_that_reconnects_at_each_change,
    test_a_new_tv_behind_an_amplifier,
    test_words_for_a_60_hz_monitor,
    test_a_failed_change_gets_a_new_try,
    test_the_end_of_a_game_that_fails,
    test_a_game_rate_that_fails,
    test_a_standby_format_that_fails,
    test_the_limit_lets_a_needed_change_pass,
    test_a_held_change_waits_for_quiet,
    test_a_steady_list_with_many_signals,
    test_no_limit_below_4k,
    test_random_runs_below_4k,
    test_4k_at_green_that_fails, test_4k_at_green_during_the_4k_test,
    test_question_names_both, test_question_after_sixty_hertz,
    test_automatic_before_it_is_chosen, test_automatic_with_a_late_tv,
    test_menus_wait_for_a_restart, test_no_change_during_a_screen_copy,
  };
  int failed = 0;
  for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
    fflush(stdout);
    const pid_t child = fork();
    if (!child) {
      if (!freopen("/dev/null", "w", stdout)) _exit(1);
      tests[i]();
      _exit(failures != 0);
    }
    int status = 1;
    if (child < 0 || waitpid(child, &status, 0) != child || status) failed++;
  }
  if (failed) {
    fprintf(stderr, "display_output_test: %d of the tests failed\n", failed);
    return 1;
  }
  printf("display_output_test: ok\n");
  return 0;
}

static void test_kept(void) {
  const char *test = "kept";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_COUNT);
  display_output_try_rate(UI_PICTURE_RATE_60);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "the output changes at once");
  expect(question_showing && question_seconds == 15, test, "the question shows 15 seconds");
  expect(saved_rate == -1, test, "nothing is saved before the answer");
  display_output_answer(1);
  expect(saved_rate == UI_PICTURE_RATE_60, test, "Keep saves 60 Hz");
  expect(saved_resolution == -1, test, "Keep leaves the resolution alone");
  wait_ms(20000);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "the output stays at 60 Hz");
  expect(shown_hertz == 60, test, "the row shows 60 Hz");
}

static void test_timeout(void) {
  const char *test = "timeout";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_try_rate(UI_PICTURE_RATE_60);
  connected = 0;
  wait_ms(14800);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "60 Hz until the time is up");
  wait_ms(400);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "50 Hz comes back with no TV picture");
  expect(!question_showing, test, "the question closes");
  expect(saved_rate == -1, test, "nothing is saved");
  expect(shown_hertz == 50, test, "the row shows 50 Hz");
}

static void test_timeout_with_a_failing_restore(void) {
  const char *test = "failing restore";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_try_rate(UI_PICTURE_RATE_60);
  pip_stuck = 1;
  wait_ms(15200);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "the first restore fails");
  display_output_try_rate(UI_PICTURE_RATE_60);
  expect(!question_showing, test, "no new try starts while the restore is due");
  pip_stuck = 0;
  wait_ms(2200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "a later restore brings 50 Hz back");
}

static void test_restart(void) {
  const char *test = "restart";
  start(UI_RESOLUTION_1080P, UI_PICTURE_RATE_50);
  display_output_try_rate(UI_PICTURE_RATE_60);
  wait_ms(5000);
  expect(saved_rate == -1 && saved_resolution == -1, test,
    "the settings file still holds 50 Hz while the question shows");
  hd_system = TV_SYSTEM_720P_50;
  display_output_choose(UI_RESOLUTION_1080P, UI_PICTURE_RATE_50);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the next start uses the saved 50 Hz");
}

static void test_refused_format(void) {
  const char *test = "refused";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  refused_system = TV_SYSTEM_1080P_60;
  display_output_try_rate(UI_PICTURE_RATE_60);
  expect(!question_showing, test, "no question for a format that did not start");
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the output stays at 50 Hz");
  expect(message[0], test, "a message says so");
}

static void test_standby(void) {
  const char *test = "standby";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_60);
  display_output_rest(1);
  expect(hd_system == TV_SYSTEM_720P_60, test, "standby rests at the chosen rate");
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "wake brings the format back");
}

static void test_standby_during_a_failing_restore(void) {
  const char *test = "standby in a restore";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_try_rate(UI_PICTURE_RATE_60);
  pip_stuck = 1;
  display_output_cancel_trial();
  pip_stuck = 0;
  display_output_rest(1);
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "wake uses 50 Hz, not the rate that was tried");
}

static void test_sixty_at_start(void) {
  const char *test = "start";
  start(UI_RESOLUTION_COUNT, UI_PICTURE_RATE_60);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "a saved rate applies with no saved resolution");
}

static void test_resolution_keeps_rate(void) {
  const char *test = "resolution";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_60);
  display_output_try(UI_RESOLUTION_720P);
  expect(hd_system == TV_SYSTEM_720P_60, test, "a new resolution keeps 60 Hz");
  display_output_answer(1);
  expect(saved_resolution == UI_RESOLUTION_720P && saved_rate == -1, test,
    "Keep saves the resolution only");
}

static void test_late_tv_without_a_choice(void) {
  const char *test = "late TV, no choice";
  connected = 0;
  hd_system = TV_SYSTEM_720P_50;
  start(UI_RESOLUTION_COUNT, UI_PICTURE_RATE_COUNT);
  expect(status_has("\"720p50\":null"), test, "no formats without a TV");
  wait_ms(5000);
  connected = 1;
  wait_ms(1200);
  expect(status_has("\"720p50\":true"), test, "the formats of the TV are read");
  expect(!format_changes, test, "the format stays");
  connected = 0;
  wait_ms(1200);
  expect(status_has("\"720p50\":null"), test, "the formats go with the TV");
}

static void test_late_tv_on_automatic(void) {
  const char *test = "late TV, Automatic";
  connected = 0;
  hd_system = TV_SYSTEM_720P_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  expect(!format_changes, test, "the format stays without a TV");
  wait_ms(5000);
  connected = 1;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the sharpest format of the TV");
  wait_ms(60000);
  expect(format_changes == 1, test, "one change only");
}

static void test_late_tv_with_a_slow_list(void) {
  const char *test = "slow list";
  connected = 0;
  hd_system = TV_SYSTEM_1080I_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  tv_listed = 0;
  connected = 1;
  wait_ms(3000);
  expect(!format_changes, test, "an empty list does not bring 720p");
  tv_listed = ~0u;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the list is read again");
  expect(sound_changes == 1, test, "the sound is set up again with it");
}

static void test_same_tv_again(void) {
  const char *test = "same TV";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  for (int i = 0; i < 3; i++) {
    connected = 0;
    wait_ms(3000);
    connected = 1;
    wait_ms(3000);
    display_output_note_hotplug();
    wait_ms(3000);
  }
  expect(!format_changes, test, "no change of format, so no black flash");
  expect(!sound_changes, test, "no change of sound");
}

static void test_other_tv(void) {
  const char *test = "other TV";
  start(UI_RESOLUTION_1080P, UI_PICTURE_RATE_50);
  connected = 0;
  wait_ms(5000);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  connected = 1;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a format that the new TV lists");
  expect(saved_resolution == -1, test, "the setting stays");
}

static void test_other_tv_without_a_gap(void) {
  const char *test = "other TV, no gap";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  wait_ms(20000);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  display_output_note_hotplug();
  wait_ms(100);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "read at the hotplug event");
  expect(sound_changes == 1, test, "the sound is set up for the new TV");
}

static void test_other_tv_during_a_question(void) {
  const char *test = "other TV, question";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_try(UI_RESOLUTION_720P);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  display_output_note_hotplug();
  wait_ms(10000);
  expect(question_showing && hd_system == TV_SYSTEM_720P_50, test, "nothing moves in the question");
  display_output_answer(1);
  const int changes = format_changes;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_720P_50 && format_changes == changes, test,
    "the answer stays when the new TV lists it");
}

static void test_late_tv_in_standby(void) {
  const char *test = "late TV, standby";
  connected = 0;
  hd_system = TV_SYSTEM_720P_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_rest(1);
  connected = 1;
  wait_ms(60000);
  expect(!format_changes, test, "no change in standby");
  expect(status_has("\"1080p50\":true"), test, "the TV is read in standby");
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50 && format_changes == 1, test, "one change at the wake");
}

static void test_other_tv_in_standby(void) {
  const char *test = "other TV, standby";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_rest(1);
  connected = 0;
  wait_ms(3000);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  connected = 1;
  wait_ms(3000);
  format_changes = 0;
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080I_50 && format_changes == 1, test,
    "the wake goes straight to a format of the new TV");
}

static void test_other_tv_just_before_the_wake(void) {
  const char *test = "other TV, wake";
  start(UI_RESOLUTION_COUNT, UI_PICTURE_RATE_50);
  display_output_rest(1);
  expect(hd_system == TV_SYSTEM_720P_50, test, "standby rests at 720p");
  tv_model = "OTHER FULL HD";
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test,
    "a rate with no resolution brings the resolution from before standby back");
}

static void test_other_tv_during_a_game(void) {
  const char *test = "other TV, game";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_set_game_rate(1);
  tv_model = "OTHER FULL HD";
  display_output_note_hotplug();
  wait_ms(2000);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "a game keeps a format that the new TV lists");
  format_changes = 0;
  display_output_set_game_rate(0);
  expect(hd_system == TV_SYSTEM_1080P_50 && format_changes == 1, test, "50 Hz after the game");
  display_output_set_game_rate(1);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  display_output_note_hotplug();
  wait_ms(2000);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a game gives way when the new TV cannot show it");
  display_output_set_game_rate(0);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "the old format does not come back");
}

static void test_pip_in_4k(void) {
  const char *test = "picture in picture, 4K";
  start(UI_RESOLUTION_2160P, UI_PICTURE_RATE_60);
  expect(hd_system == TV_SYSTEM_2160P_60, test, "starts in 4K at 60 Hz");
  expect(display_output_in_4k(), test, "says it is in 4K");
  display_output_set_pip(1, 1);
  expect(!display_output_in_4k(), test, "says it left 4K");
  expect(hd_system == TV_SYSTEM_1080P_60, test, "1080p at the same rate while it is open");
  display_output_note_hotplug();
  wait_ms(2000);
  display_output_set_pip(1, 1);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "a second channel keeps 1080p");
  display_output_set_pip(0, 0);
  expect(hd_system == TV_SYSTEM_2160P_60, test, "4K comes back");
  format_changes = 0;
  display_output_set_pip(0, 0);
  expect(!format_changes, test, "and stays");
}

static void test_pip_in_full_hd(void) {
  start(UI_RESOLUTION_1080P, UI_PICTURE_RATE_50);
  format_changes = 0;
  display_output_set_pip(1, 1);
  display_output_set_pip(0, 0);
  expect(!format_changes, "picture in picture, 1080p", "the output never changes");
}

static void test_other_resolution_during_pip(void) {
  const char *test = "picture in picture, other resolution";
  start(UI_RESOLUTION_2160P, UI_PICTURE_RATE_50);
  display_output_set_pip(1, 1);
  display_output_try(UI_RESOLUTION_720P);
  display_output_set_pip(0, 0);
  expect(hd_system == TV_SYSTEM_720P_50, test, "the tried resolution stays when it closes");
  display_output_answer(0);
  expect(hd_system == TV_SYSTEM_2160P_50, test, "going back goes to 4K");
}

static void test_other_tv_during_pip(void) {
  const char *test = "picture in picture, other TV";
  start(UI_RESOLUTION_2160P, UI_PICTURE_RATE_50);
  display_output_set_pip(1, 1);
  tv_model = "HD READY";
  tv_listed = HD_READY;
  display_output_note_hotplug();
  wait_ms(2000);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a format that the new TV lists");
  display_output_set_pip(0, 0);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "4K does not come back on it");
}

static void test_4k_trial(void) {
  const char *test = "4K trial";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  expect(display_output_request_4k_trial(25, 31), test, "31 seconds is too long");
  expect(display_output_request_4k_trial(26, 10), test, "26 Hz is no format");
  expect(!display_output_request_4k_trial(25, 10), test, "a good request");
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the display thread makes the change");
  wait_ms(5000);
  expect(hd_system == TV_SYSTEM_2160P_25, test, "2160p25 shows");
  tv_model = "4K AGAIN";
  display_output_note_hotplug();
  wait_ms(4000);
  expect(hd_system == TV_SYSTEM_2160P_25, test, "a hotplug of the change does not end it");
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the format from before comes back");
  wait_ms(30000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "and stays");
  expect(saved_resolution == -1 && saved_rate == -1, test, "nothing is saved");
}

static void test_4k_trial_ends_early(void) {
  const char *test = "4K trial, early end";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_request_4k_trial(30, 30);
  wait_ms(200);
  display_output_cancel_trial();
  expect(hd_system == TV_SYSTEM_1080P_50, test, "a cancel ends it");
  display_output_request_4k_trial(30, 30);
  wait_ms(200);
  display_output_rest(1);
  expect(hd_system == TV_SYSTEM_720P_50, test, "standby ends it");
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the wake does not bring 4K back");
  display_output_request_4k_trial(30, 30);
  wait_ms(200);
  display_output_set_game_rate(1);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "a game ends it");
  display_output_set_game_rate(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "50 Hz after the game");
}

static void test_4k_refusals(void) {
  const char *test = "4K refusal";
  tv_listed = HD_READY;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  format_changes = 0;
  display_output_request_4k_trial(25, 10);
  wait_ms(1000);
  expect(!format_changes, test, "a TV that does not list 4K gets no 4K");
  tv_listed = ~0u;
  display_output_set_game_rate(1);
  format_changes = 0;
  display_output_request_4k_trial(25, 10);
  wait_ms(1000);
  expect(!format_changes, test, "no 4K during a game");
}

static void test_4k_activity_without_switch(void) {
  const char *test = "4K refusal without switch";
  start(UI_RESOLUTION_1080P, UI_PICTURE_RATE_60);
  format_changes = 0;
  for (int fallback = 0; fallback <= 1; fallback++) {
    display_output_set_pip(1, fallback);
    display_output_request_4k_trial(25, 10);
    wait_ms(1000);
    expect(!format_changes, test, "no 4K with PiP even without a rate change");
    display_output_set_pip(0, 0);
  }
  display_output_set_game_rate(1);
  display_output_request_4k_trial(25, 10);
  wait_ms(1000);
  expect(!format_changes, test, "no 4K during a game without a rate change");
  display_output_set_game_rate(0);
  display_output_request_4k_trial(25, 10);
  wait_ms(1000);
  expect(hd_system == TV_SYSTEM_2160P_25, test, "trial allowed after game and PiP");
}

static void test_game_restore_retry(void) {
  const char *test = "game restore retry";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_set_game_rate(1);
  refused_system = TV_SYSTEM_1080P_50;
  display_output_set_game_rate(0);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "initial restore fails");
  refused_system = REFUSES_NOTHING;
  wait_ms(30000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "retry succeeds");
}

static void test_4k_failures(void) {
  const char *test = "4K failure";
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  refused_system = TV_SYSTEM_2160P_50;
  display_output_request_4k_trial(50, 10);
  wait_ms(500);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "a refused format leaves the old one");
  refused_system = REFUSES_NOTHING;
  display_output_request_4k_trial(50, 10);
  wait_ms(500);
  refused_system = TV_SYSTEM_1080P_50;
  wait_ms(12000);
  expect(hd_system == TV_SYSTEM_2160P_50, test, "the way back can fail");
  refused_system = REFUSES_NOTHING;
  wait_ms(30000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "and is tried again until it works");
}

static void test_offer_waits_for_the_answer(void) {
  const char *test = "offer";
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  wait_ms(2500);
  expect(!display_output_offer_due(), test, "no offer until the TV list has settled");
  wait_ms(60000);
  expect(display_output_offer_due(), test, "a sharper format is offered");
  expect(!format_changes && saved_resolution == -1, test, "nothing changes without an answer");
  struct ui_notice notice;
  display_output_describe_offer(&notice);
  expect(strstr(notice.detail, "The picture is 720p now, and your TV lists 1080p.") != NULL, test,
    "the offer names both formats");
  expect(strstr(notice.detail, "720p comes back after 15 seconds") != NULL, test,
    "the offer says what to do with a black screen");
}

static void test_offer_accepted_and_kept(void) {
  const char *test = "offer kept";
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  wait_ms(20000);
  display_output_answer_offer(1);
  expect(hd_system == TV_SYSTEM_1080P_50 && question_showing, test, "1080p shows on trial");
  expect(saved_resolution == -1, test, "nothing is saved before Keep");
  display_output_answer(1);
  expect(saved_resolution == UI_RESOLUTION_AUTOMATIC, test, "Keep saves Automatic");
  wait_ms(60000);
  expect(!display_output_offer_due(), test, "no second offer");
}

static void test_offer_without_an_answer(void) {
  const char *test = "offer, black screen";
  hd_system = TV_SYSTEM_1080I_50;
  start(NO_CHOICE);
  wait_ms(20000);
  display_output_answer_offer(1);
  wait_ms(15200);
  expect(hd_system == TV_SYSTEM_1080I_50 && !question_showing, test, "the old format comes back");
  expect(saved_resolution == -1 && shown_setting == UI_RESOLUTION_COUNT, test,
    "the box stays without a choice");
  wait_ms(60000);
  expect(!display_output_offer_due(), test, "no second offer");
}

static void test_offer_after_a_power_cut(void) {
  const char *test = "offer, power cut";
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  wait_ms(20000);
  display_output_answer_offer(1);
  expect(offered, test, "the offer counts as made while the question still shows");
  hd_system = TV_SYSTEM_720P_50;
  format_changes = 0;
  display_output_choose(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_720P_50 && !format_changes, test, "the next start keeps 720p");
}

static void test_offer_declined(void) {
  const char *test = "offer declined";
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  wait_ms(20000);
  display_output_answer_offer(0);
  expect(!format_changes && offered, test, "nothing changes");
  expect(!display_output_offer_due(), test, "no second offer");
}

static void test_offer_after_a_try_in_settings(void) {
  const char *test = "offer after a try";
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  display_output_try(UI_RESOLUTION_1080P);
  wait_ms(60000);
  expect(hd_system == TV_SYSTEM_720P_50, test, "720p comes back");
  expect(!display_output_offer_due(), test, "a format that went back is not offered");
}

static void test_no_offer(void) {
  const char *test = "no offer";
  const unsigned all = ~0u;
  expect(offers_with(all, TV_SYSTEM_720P_50, NO_CHOICE), test, "720p with a sharper TV has one");
  expect(offers_with(all, TV_SYSTEM_720P_50, UI_RESOLUTION_COUNT, UI_PICTURE_RATE_50), test,
    "a saved 50 Hz has one");
  expect(!offers_with(all, TV_SYSTEM_720P_50, UI_RESOLUTION_720P, UI_PICTURE_RATE_COUNT), test,
    "a chosen 720p stays");
  expect(!offers_with(all, TV_SYSTEM_720P_50, UI_RESOLUTION_COUNT, UI_PICTURE_RATE_60), test,
    "a chosen 60 Hz stays");
  expect(!offers_with(all, TV_SYSTEM_720P_60, NO_CHOICE), test, "60 Hz from Fetch stays");
  expect(!offers_with(all, TV_SYSTEM_1080P_50, NO_CHOICE), test, "1080p is the sharpest");
  expect(!offers_with(HD_READY, TV_SYSTEM_720P_50, NO_CHOICE), test, "a TV without 1080p50");
  expect(!offers_with(0, TV_SYSTEM_720P_50, NO_CHOICE), test, "a TV with an empty list");
}

static void test_offer_waits_for_quiet(void) {
  const char *test = "offer, busy";
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  wait_ms(20000);
  display_output_rest(1);
  expect(!display_output_offer_due(), test, "none in standby");
  display_output_rest(0);
  expect(display_output_offer_due(), test, "one after standby");
  display_output_set_game_rate(1);
  expect(!display_output_offer_due(), test, "none in a game");
  display_output_set_game_rate(0);
  display_output_try_rate(UI_PICTURE_RATE_60);
  expect(!display_output_offer_due(), test, "none during another question");
  display_output_answer(0);
  expect(!offered && display_output_offer_due(), test, "a tried rate does not use up the offer");
  connected = 0;
  wait_ms(1200);
  expect(!display_output_offer_due(), test, "none without a TV");
}

static void test_offer_waits_for_the_4k_trial(void) {
  const char *test = "offer, 4K trial";
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  wait_ms(20000);
  display_output_request_4k_trial(25, 10);
  wait_ms(500);
  expect(hd_system == TV_SYSTEM_2160P_25 && !display_output_offer_due(), test, "none in the trial");
  wait_ms(12000);
  expect(hd_system == TV_SYSTEM_720P_50 && display_output_offer_due(), test, "one after it");
}

static void test_question_names_both(void) {
  const char *test = "question";
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  display_output_try(UI_RESOLUTION_AUTOMATIC);
  expect(!strcmp(asked_about, "1080p") && !strcmp(asked_previous, "720p"), test,
    "the new and the old resolution");
}

static void test_question_after_sixty_hertz(void) {
  const char *test = "question, rate";
  hd_system = TV_SYSTEM_1080P_60;
  start(NO_CHOICE);
  display_output_try(UI_RESOLUTION_AUTOMATIC);
  expect(!strcmp(asked_about, "1080p at 50 Hz") && !strcmp(asked_previous, "1080p at 60 Hz"),
    test, "the rate too when only that differs");
}

static void test_automatic_before_it_is_chosen(void) {
  const char *test = "Automatic row";
  start(UI_RESOLUTION_720P, UI_PICTURE_RATE_50);
  expect(!strcmp(shown_now, "720p") && !strcmp(shown_automatic, "1080p"), test,
    "Automatic shows what it gives while 720p is chosen");
  display_output_set_game_rate(1);
  display_output_note_hotplug();
  tv_model = "HD READY";
  tv_listed = HD_READY;
  wait_ms(200);
  expect(!strcmp(shown_automatic, "1080i"), test, "Automatic follows another TV");
}

static void test_automatic_with_a_late_tv(void) {
  const char *test = "Automatic row, late TV";
  hd_system = TV_SYSTEM_720P_50;
  connected = 0;
  start(NO_CHOICE);
  expect(!strcmp(shown_automatic, "720p"), test, "the current format without a TV");
  connected = 1;
  wait_ms(1200);
  expect(!strcmp(shown_now, "720p") && !strcmp(shown_automatic, "1080p"), test,
    "the sharpest format once the TV answers");
}

static void test_4k_from_fetch(void) {
  const char *test = "4K from Fetch, labels";
  hd_system = TV_SYSTEM_2160P_60;
  tv_listed = 0;
  start(NO_CHOICE);
  something_plays = 1;
  wait_ms(20000);
  tv_listed = ~0u;
  wait_ms(31000);
  expect(!format_changes && hd_system == TV_SYSTEM_2160P_60, test, "the start keeps it");
  expect(shown_setting == UI_RESOLUTION_COUNT, test, "nothing is shown as chosen");
  expect(!strcmp(shown_now, "4K"), test, "Settings names the real picture");
  expect(!strcmp(shown_automatic, "1080p"), test, "Automatic shows what it gives");
  expect(shown_hertz == 60, test, "Settings names the real picture rate");
  expect(display_output_shown() == OUTPUT_SHOWN_4K && display_output_shown_hertz() == 60, test,
    "the web app gets the real picture");
  display_output_try(UI_RESOLUTION_AUTOMATIC);
  expect(!strcmp(asked_about, "1080p") && !strcmp(asked_previous, "4K"), test,
    "the question names both pictures");
  display_output_answer(1);
  expect(!strcmp(shown_now, "1080p") && shown_setting == UI_RESOLUTION_AUTOMATIC, test,
    "Keep shows Automatic and 1080p");
  expect(display_output_shown() == OUTPUT_SHOWN_1080P && display_output_shown_hertz() == 50, test,
    "the web app follows");
}

static void test_4k_from_fetch_at_the_start(void) {
  const char *test = "4K from Fetch, start";
  for (int system = TV_SYSTEM_2160P_24; system <= TV_SYSTEM_2160P_60; system++) {
    hd_system = system;
    format_changes = 0;
    start(NO_CHOICE);
    expect(hd_system == TV_SYSTEM_1080P_50 && format_changes == 1, test, "1080p50 from the start");
  }
  expect(saved_resolution == -1 && saved_rate == -1 && !offered, test, "nothing is saved");
  expect(!strcmp(shown_now, "1080p") && !question_showing, test, "no question");
  wait_ms(60000);
  expect(format_changes == 1 && !display_output_offer_due(), test, "one change, no offer after it");
}

static void test_4k_from_fetch_with_a_choice(void) {
  const char *test = "4K from Fetch, a choice";
  hd_system = TV_SYSTEM_2160P_50;
  offered = 1;
  start(NO_CHOICE);
  wait_ms(60000);
  expect(!format_changes, test, "4K stays when the person went back to it");
  offered = 0;
  start(UI_RESOLUTION_COUNT, UI_PICTURE_RATE_60);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "a chosen 60 Hz stays 60 Hz, at 1080p");
  hd_system = TV_SYSTEM_2160P_50;
  start(UI_RESOLUTION_720P, UI_PICTURE_RATE_COUNT);
  expect(hd_system == TV_SYSTEM_720P_50, test, "a chosen 720p stays 720p");
}

static void test_4k_from_fetch_without_1080p50(void) {
  const char *test = "4K from Fetch, no 1080p50";
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = ~LISTS(TV_SYSTEM_1080P_50);
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "1080i50 is next, not 1080p60");
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = LISTS(TV_SYSTEM_720P_50) | LISTS(TV_SYSTEM_1080P_60);
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_720P_50, test, "then 720p50");
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = LISTS(TV_SYSTEM_2160P_50) | LISTS(TV_SYSTEM_1080P_60);
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "1080p60 on a screen with no 50 Hz format");
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = LISTS(TV_SYSTEM_1080I_50);
  start(UI_RESOLUTION_COUNT, UI_PICTURE_RATE_60);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "50 Hz when 60 Hz is chosen but not listed");
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = LISTS(TV_SYSTEM_2160P_50);
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_2160P_50, test, "4K stays with nothing below it");
  tv_model = "OTHER TV";
  tv_listed = ~0u;
  display_output_note_hotplug();
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "a second TV that lists 1080p50");
  tv_model = "THIRD TV";
  tv_listed = HD_READY;
  something_plays = 1;
  wait_ms(20000);
  display_output_note_hotplug();
  wait_ms(200);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a third TV gets what it lists at once");
  tv_model = "FOURTH TV";
  tv_listed = ~0u;
  display_output_note_hotplug();
  wait_ms(200);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a sharper one waits for the end of the programme");
  something_plays = 0;
  wait_ms(200);
  expect(hd_system == TV_SYSTEM_1080P_50 && !display_output_offer_due(), test, "then it comes");
}

static void test_4k_from_fetch_with_a_late_tv(void) {
  const char *test = "4K from Fetch, late TV";
  hd_system = TV_SYSTEM_2160P_50;
  connected = 0;
  start(NO_CHOICE);
  wait_ms(60000);
  expect(!format_changes, test, "nothing is decided without a TV");
  tv_listed = 0;
  connected = 1;
  wait_ms(3000);
  expect(!format_changes, test, "nor with a list that cannot be read yet");
  tv_listed = ~0u;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080P_50 && format_changes == 1, test, "1080p50 once it is read");
}

static void test_4k_from_fetch_in_standby(void) {
  const char *test = "4K from Fetch, standby";
  hd_system = TV_SYSTEM_2160P_50;
  connected = 0;
  start(NO_CHOICE);
  display_output_rest(1);
  connected = 1;
  wait_ms(60000);
  expect(hd_system != TV_SYSTEM_1080P_50, test, "nothing is decided in standby");
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "1080p50 at the wake");
}

static void test_4k_from_fetch_while_something_plays(void) {
  const char *test = "4K from Fetch, playing";
  hd_system = TV_SYSTEM_2160P_50;
  connected = 0;
  start(NO_CHOICE);
  something_plays = 1;
  tv_listed = 0;
  connected = 1;
  wait_ms(30000);
  tv_listed = ~0u;
  wait_ms(60000);
  expect(!format_changes, test, "a programme goes on at 4K");
  something_plays = 0;
  wait_ms(200);
  expect(hd_system == TV_SYSTEM_1080P_50 && format_changes == 1, test, "1080p50 after it");
}

static void test_4k_from_fetch_with_live_tv_at_the_wake(void) {
  const char *test = "4K from Fetch, live TV at the wake";
  hd_system = TV_SYSTEM_2160P_50;
  connected = 0;
  start(NO_CHOICE);
  something_plays = 1;
  wait_ms(20000);
  connected = 1;
  wait_ms(1200);
  expect(hd_system == TV_SYSTEM_1080P_50 && format_changes == 1, test,
    "1080p50 while the TV comes on, also over live TV");
}

static void test_4k_at_green(void) {
  const char *test = "4K at Green";
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = 0;
  start(NO_CHOICE);
  something_plays = 1;
  wait_ms(30000);
  tv_listed = ~0u;
  wait_ms(60000);
  expect(!format_changes, test, "live TV goes on at 4K");
  formats_told = 0;
  expect(display_output_make_ready_for_pip() && hd_system == TV_SYSTEM_1080P_50 &&
    format_changes == 1, test, "Green changes to 1080p50 before the small picture opens");
  expect(formats_told == 1, test, "the player hears of the new format");
  expect(display_output_make_ready_for_pip() && format_changes == 1 && formats_told == 1, test,
    "the next Green changes nothing");
  wait_ms(60000);
  expect(format_changes == 1, test, "nothing goes back to 4K");
}

static void test_4k_at_green_after_the_way_back(void) {
  const char *test = "4K at Green, way back";
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = 0;
  start(NO_CHOICE);
  something_plays = 1;
  wait_ms(20000);
  display_output_try(UI_RESOLUTION_1080P);
  display_output_answer(0);
  expect(hd_system == TV_SYSTEM_2160P_50 && offered, test, "the question goes back to 4K");
  tv_listed = ~0u;
  something_plays = 0;
  wait_ms(60000);
  expect(hd_system == TV_SYSTEM_2160P_50, test, "it stays there");
  expect(display_output_make_ready_for_pip() && hd_system == TV_SYSTEM_1080P_50, test,
    "Green still changes it");
}

static void test_4k_at_green_without_a_list(void) {
  const char *test = "4K at Green, no list";
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = 0;
  start(NO_CHOICE);
  something_plays = 1;
  wait_ms(20000);
  expect(display_output_make_ready_for_pip() && hd_system == TV_SYSTEM_1080P_50, test,
    "1080p50 first");
  tv_listed = HD_READY;
  wait_ms(31000);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a list without it brings the best listed one");
  const int changes = format_changes;
  wait_ms(90000);
  expect(format_changes == changes, test, "once");
}

static void test_4k_at_green_that_fails(void) {
  const char *test = "4K at Green, refused";
  hd_system = TV_SYSTEM_2160P_50;
  refused_system = TV_SYSTEM_1080P_50;
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "the start goes on when the box refuses 1080p50");
  wait_ms(60000);
  expect(!display_output_offer_due(), test, "no question about a format that the box refuses");
  hd_system = TV_SYSTEM_2160P_50;
  expect(display_output_make_ready_for_pip() && hd_system == TV_SYSTEM_1080I_50, test,
    "Green goes on to 1080i50");
  hd_system = TV_SYSTEM_2160P_50;
  pip_stuck = 1;
  pip_waits = 0;
  expect(!display_output_make_ready_for_pip(), test, "no small picture when nothing below 4K shows");
  expect(pip_waits == 1, test, "the screen waits once for a player that does not answer");
}

static void test_4k_at_green_during_the_4k_test(void) {
  const char *test = "4K at Green, 4K test";
  start(NO_CHOICE);
  display_output_request_4k_trial(25, 20);
  wait_ms(500);
  expect(hd_system == TV_SYSTEM_2160P_25, test, "the test shows 4K");
  expect(display_output_make_ready_for_pip() && hd_system == TV_SYSTEM_1080P_50, test,
    "Green ends it");
}

static void test_4k_with_lists_that_come_and_go(void) {
  const char *test = "4K from Fetch, amplifier";
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = HD_READY;
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "the first list is short");
  wait_ms(15000);
  tv_listed = ~0u;
  wait_ms(31000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the full list brings 1080p50");
  const int changes = format_changes;
  for (int i = 0; i < 20; i++) {
    connected = 0;
    wait_ms(1500);
    connected = 1;
    tv_listed = i % 2 ? ~0u : HD_READY;
    wait_ms(i % 3 ? 3000 : 40000);
  }
  expect(format_changes == changes, test, "20 gaps with short lists change nothing");
}

static void test_4k_from_fetch_with_a_game(void) {
  const char *test = "4K from Fetch, game";
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = 0;
  start(NO_CHOICE);
  game_plays = 1;
  wait_ms(20000);
  tv_listed = ~0u;
  wait_ms(60000);
  expect(!format_changes, test, "a game goes on at 4K");
  game_plays = 0;
  wait_ms(200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "1080p50 after it");
}

static void test_a_game_after_a_guess(void) {
  const char *test = "4K at Green, then a game";
  hd_system = TV_SYSTEM_2160P_50;
  tv_listed = 0;
  start(NO_CHOICE);
  wait_ms(20000);
  display_output_make_ready_for_pip();
  tv_listed = HD_READY | LISTS(TV_SYSTEM_1080P_60);
  display_output_set_game_rate(1);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "the game runs at 60 Hz");
  wait_ms(40000);
  display_output_set_game_rate(0);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "the unlisted guess does not come back");
}

static void test_4k_at_the_start_waits_for_the_tv(void) {
  const char *test = "4K from Fetch, slow TV";
  hd_system = TV_SYSTEM_2160P_50;
  connects_after = 3;
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the start waits for a TV that answers late");
}

static void test_4k_at_green_while_a_restore_is_due(void) {
  const char *test = "4K at Green, restore due";
  hd_system = TV_SYSTEM_2160P_50;
  offered = 1;
  start(NO_CHOICE);
  display_output_try(UI_RESOLUTION_1080P);
  refused_system = TV_SYSTEM_2160P_50;
  display_output_answer(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the way back fails");
  refused_system = REFUSES_NOTHING;
  expect(display_output_make_ready_for_pip(), test, "the small picture opens");
  wait_ms(60000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "4K does not come back under it");
}

static void test_unknown_format_from_fetch(void) {
  const char *test = "unknown format";
  hd_system = 2;
  start(NO_CHOICE);
  wait_ms(60000);
  expect(hd_system == 2 && !format_changes, test, "it stays when nothing was chosen");
}

static void test_4k_words_without_a_list(void) {
  const char *test = "4K from Fetch, no list";
  hd_system = TV_SYSTEM_2160P_24;
  tv_listed = 0;
  start(NO_CHOICE);
  wait_ms(600000);
  expect(!format_changes, test, "4K stays without a list");
  expect(!strcmp(shown_now, "4K") && !shown_automatic[0], test,
    "Settings does not name a format that the TV did not list");
  expect(shown_hertz == 24 && display_output_shown_hertz() == 24, test, "24 Hz shows as 24 Hz");
}

static void test_wake_shows_the_real_picture(void) {
  const char *test = "wake, labels";
  start(NO_CHOICE);
  display_output_rest(1);
  tv_model = "OTHER TV";
  display_output_note_hotplug();
  wait_ms(2000);
  expect(display_output_shown() == OUTPUT_SHOWN_720P, test, "the switch gives 720p in standby");
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50 && display_output_shown() == OUTPUT_SHOWN_1080P, test,
    "the web app gets the picture after the wake");
}

static void test_a_tv_that_reconnects_at_each_change(void) {
  const char *test = "reconnects";
  static const char *const short_names[] = {"", "AMPLIFIER", "FULL HD"};
  for (int i = 0; i < 3; i++) {
    hd_system = TV_SYSTEM_2160P_50;
    brief_name = short_names[i];
    dropped_ms = now_ms;
    format_changes = 0;
    start(NO_CHOICE);
    wait_ms(600000);
    expect(format_changes <= 5, test, "at most 5 changes in the first 10 minutes");
    const int changes = format_changes;
    wait_ms(3600000);
    expect(format_changes - changes <= 19, test, "at most 3 changes in each 10 minutes");
    display_output_try(UI_RESOLUTION_720P);
    display_output_answer(1);
    expect(hd_system == TV_SYSTEM_720P_50, test, "a person can still choose");
  }
  brief_name = NULL;
}

static void test_a_new_tv_behind_an_amplifier(void) {
  const char *test = "behind an amplifier";
  hd_system = TV_SYSTEM_2160P_50;
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the first TV");
  tv_listed = HD_READY;
  display_output_note_hotplug();
  wait_ms(30000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "a short list can be a passing one");
  wait_ms(35000);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "after a minute it counts");
  const int changes = format_changes;
  wait_ms(1200000);
  expect(format_changes == changes, test, "once");
}

static void test_words_for_a_60_hz_monitor(void) {
  const char *test = "60 Hz monitor";
  hd_system = TV_SYSTEM_2160P_60;
  tv_listed = LISTS(TV_SYSTEM_2160P_60) | LISTS(TV_SYSTEM_1080P_60);
  start(NO_CHOICE);
  expect(hd_system == TV_SYSTEM_1080P_60 && !strcmp(shown_now, "1080p") && !shown_automatic[0],
    test, "Settings offers no format that the monitor does not list");
}

static void test_a_failed_change_gets_a_new_try(void) {
  const char *test = "new try";
  hd_system = TV_SYSTEM_2160P_50;
  refused_system = TV_SYSTEM_1080P_50;
  start(NO_CHOICE);
  wait_ms(60000);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "1080p50 is refused at the start");
  refused_system = REFUSES_NOTHING;
  display_output_rest(1);
  wait_ms(2000);
  display_output_rest(0);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the wake tries it again");
  hd_system = TV_SYSTEM_720P_50;
  pip_stuck = 1;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_COUNT);
  pip_stuck = 0;
  connected = 0;
  wait_ms(2000);
  connected = 1;
  wait_ms(2000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "a TV that comes on brings a new try for Automatic");
}

static void test_the_end_of_a_game_that_fails(void) {
  const char *test = "game, failed end";
  hd_system = TV_SYSTEM_1080P_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  display_output_set_game_rate(1);
  pip_stuck = 1;
  display_output_set_game_rate(0);
  expect(hd_system == TV_SYSTEM_1080P_60, test, "the way back fails");
  pip_stuck = 0;
  wait_ms(5000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "50 Hz comes back by itself");
}

static void test_a_game_rate_that_fails(void) {
  const char *test = "game, failed start";
  hd_system = TV_SYSTEM_1080P_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  lands_on = TV_SYSTEM_720P_60;
  display_output_set_game_rate(1);
  expect(hd_system == TV_SYSTEM_720P_60, test, "the box shows another format");
  lands_on = 0;
  wait_ms(5000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the format before the game comes back");
}

static void test_a_standby_format_that_fails(void) {
  const char *test = "standby, failed";
  hd_system = TV_SYSTEM_1080P_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  lands_on = TV_SYSTEM_1080I_60;
  display_output_rest(1);
  lands_on = 0;
  wait_ms(5000);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "the normal format comes back");
}

static void test_the_limit_lets_a_needed_change_pass(void) {
  const char *test = "limit, new TV";
  hd_system = TV_SYSTEM_2160P_50;
  start(NO_CHOICE);
  static const char *const models[] = {"SMALL TV", "FULL TV", "SMALL TV"};
  for (int i = 0; i < 3; i++) use_tv_model(models[i], i == 1 ? ~0u : HD_READY);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "the TV changed three times");
  use_tv_model("FULL TV", ~0u);
  wait_ms(30000);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a sharper format waits for the limit");
  use_tv_model("LAST TV", LISTS(TV_SYSTEM_720P_50));
  expect(hd_system == TV_SYSTEM_1080I_50, test, "not at the first look");
  wait_ms(10000);
  expect(hd_system == TV_SYSTEM_720P_50, test, "a format that the TV needs comes after 10 seconds");
}

static void test_a_held_change_waits_for_quiet(void) {
  const char *test = "limit, playing";
  hd_system = TV_SYSTEM_2160P_50;
  start(NO_CHOICE);
  use_tv_model("SMALL TV", HD_READY);
  use_tv_model("FULL TV", ~0u);
  use_tv_model("SMALL TV", HD_READY);
  use_tv_model("FULL TV", ~0u);
  something_plays = 1;
  wait_ms(1200000);
  expect(hd_system == TV_SYSTEM_1080I_50, test, "it does not come over a programme");
  something_plays = 0;
  wait_ms(200);
  expect(hd_system == TV_SYSTEM_1080P_50, test, "it comes after it");
}

static void test_a_steady_list_with_many_signals(void) {
  const char *test = "steady list, signals";
  hd_system = TV_SYSTEM_2160P_50;
  start(NO_CHOICE);
  tv_listed = HD_READY;
  for (int i = 0; i < 7; i++) {
    display_output_note_hotplug();
    wait_ms(10000);
  }
  expect(hd_system == TV_SYSTEM_1080I_50, test, "a signal with the same list does not start again");
}

static void test_no_limit_below_4k(void) {
  const char *test = "no limit below 4K";
  hd_system = TV_SYSTEM_720P_50;
  start(UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_50);
  for (int i = 0; i < 8; i++) {
    use_tv_model(i % 2 ? "FULL TV" : "SMALL TV", i % 2 ? ~0u : HD_READY);
    expect(hd_system == (i % 2 ? TV_SYSTEM_1080P_50 : TV_SYSTEM_1080I_50), test,
      "Automatic follows each TV at once");
  }
}

static void test_random_runs_below_4k(void) {
  const char *test = "random runs below 4K";
  static const uint32_t of_batch_0_141[RUN_GROUPS] = {
#include "display_output_runs.h"
  };
  for (int group = 0; group < RUN_GROUPS; group++) {
    expect(hash_of_runs(group) == of_batch_0_141[group], test,
      "a box that does not start at 4K acts as in batch-0.141");
  }
}

static void test_menus_wait_for_a_restart(void) {
  const char *test = "menu size";
  menus_sharp = 0;
  hd_system = TV_SYSTEM_720P_50;
  start(NO_CHOICE);
  display_output_try(UI_RESOLUTION_1080P);
  expect(!display_output_sharp_menus_due(), test, "no restart before Keep");
  display_output_answer(1);
  expect(display_output_sharp_menus_due(), test, "a restart makes the menus sharper after Keep");
  display_output_sharp_menus_told();
  expect(!display_output_sharp_menus_due(), test, "one question only");
  display_output_try(UI_RESOLUTION_720P);
  display_output_answer(1);
  expect(!display_output_sharp_menus_due(), test, "nothing to gain at 720p");
  menus_sharp = 1;
  display_output_try(UI_RESOLUTION_1080P);
  display_output_answer(1);
  expect(!display_output_sharp_menus_due(), test, "nothing to gain with sharp menus");
}

static void test_no_change_during_a_screen_copy(void) {
  const char *test = "screen copy";
  start(UI_RESOLUTION_720P, UI_PICTURE_RATE_50);
  copy_measured = 0;
  display_output_try(UI_RESOLUTION_1080P);
  display_output_answer(0);
  expect(copy_measured == 2, test, "each change measures the copy again");
  expect(!changes_during_a_copy, test, "no change starts during a copy");
}

static int offers_with(unsigned listed, int system, enum ui_resolution resolution,
  enum ui_picture_rate rate) {
  tv_listed = listed;
  hd_system = system;
  start(resolution, rate);
  wait_ms(20000);
  return display_output_offer_due();
}

static int status_has(const char *text) {
  char status[1024];
  display_output_describe_json(status, sizeof status);
  return strstr(status, text) != NULL;
}

static void start(enum ui_resolution resolution, enum ui_picture_rate rate) {
  display_output_choose(resolution, rate);
  display_output_start();
}

static void wait_ms(int64_t duration_ms) {
  const int64_t end_ms = now_ms + duration_ms;
  while (now_ms < end_ms) {
    now_ms += 100;
    display_output_poll();
  }
}

static void use_tv_model(const char *model, unsigned listed) {
  tv_model = model;
  tv_listed = listed;
  display_output_note_hotplug();
  wait_ms(200);
}

static uint32_t hash_of_runs(int group) {
  uint32_t hash = 2166136261u;
  for (int run = 0; run < RUNS_IN_GROUP; run++) {
    int ends[2];
    if (pipe(ends)) return 0;
    fflush(stdout);
    if (!fork()) {
      const uint32_t of_run = random_run((uint32_t)(group * RUNS_IN_GROUP + run + 1));
      _exit(write(ends[1], &of_run, sizeof of_run) != sizeof of_run);
    }
    close(ends[1]);
    uint32_t of_run = 0;
    if (read(ends[0], &of_run, sizeof of_run) != sizeof of_run) of_run = 1;
    close(ends[0]);
    wait(NULL);
    hash = mixed(hash, of_run);
  }
  return hash;
}

static uint32_t random_run(uint32_t seed) {
  static const int systems[] = {TV_SYSTEM_720P_50, TV_SYSTEM_1080I_50, TV_SYSTEM_1080P_50,
    TV_SYSTEM_720P_60, TV_SYSTEM_1080I_60, TV_SYSTEM_1080P_60, 2};
  random_state = seed * 2654435761u;
  hd_system = systems[random_below(7)];
  offered = random_below(3) == 0;
  random_tv();
  /* The upstream trace encodes unchosen as 4, now the explicit 4K choice. */
  const unsigned initial = random_below(5);
  start(initial == 4 ? UI_RESOLUTION_COUNT : (enum ui_resolution)initial,
    (enum ui_picture_rate)random_below(3));
  uint32_t hash = 2166136261u;
  for (int i = 0; i < RUN_STEPS; i++) {
    random_step();
    const int seen[] = {hd_system, format_changes, question_showing, question_seconds, offered,
      saved_rate, saved_resolution == UI_RESOLUTION_COUNT ? 4 : saved_resolution,
      shown_setting == UI_RESOLUTION_COUNT ? 4 : (int)shown_setting, shown_hertz, display_output_offer_due()};
    for (size_t j = 0; j < sizeof seen / sizeof seen[0]; j++) hash = mixed(hash, (uint32_t)seen[j]);
    const char *const texts[] = {shown_now, message, asked_about, asked_previous};
    for (size_t j = 0; j < sizeof texts / sizeof texts[0]; j++) {
      for (const char *at = texts[j]; *at; at++) hash = mixed(hash, (uint32_t)*at);
    }
  }
  return hash;
}

static void random_step(void) {
  switch (random_below(12)) {
    case 0: connected = !connected; break;
    case 1: random_tv(); break;
    case 2: display_output_note_hotplug(); break;
    case 3: something_plays = !something_plays; break;
    case 4: display_output_rest(1); break;
    case 5: display_output_rest(0); break;
    case 6: display_output_set_game_rate((int)random_below(2)); break;
    case 7: display_output_try((enum ui_resolution)random_below(4)); break;
    case 8: display_output_try_rate((enum ui_picture_rate)random_below(2)); break;
    case 9: display_output_answer((int)random_below(2)); break;
    case 10: if (display_output_offer_due()) display_output_answer_offer((int)random_below(2)); break;
    default: break;
  }
  static const int waits_ms[] = {100, 500, 2000, 12000, 40000, 70000};
  wait_ms(waits_ms[random_below(6)]);
}

static void random_tv(void) {
  static const char *const models[] = {"", "FULL HD", "HD READY", "AMPLIFIER"};
  static const unsigned lists[] = {~0u, ~0u, HD_READY, 0, LISTS(TV_SYSTEM_1080P_60),
    LISTS(TV_SYSTEM_720P_50)};
  tv_model = models[random_below(4)];
  tv_listed = lists[random_below(6)];
}

static uint32_t random_below(uint32_t limit) {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state % limit;
}

static uint32_t mixed(uint32_t hash, uint32_t value) {
  return (hash ^ value) * 16777619u;
}

int usleep(useconds_t microseconds) {
  (void)microseconds;
  return 0;
}

int64_t monotonic_ms(void) {
  return now_ms;
}

int yhw_vout_getHdmiConnectStatus(int *is_connected, int *powered) {
  const int is_away = brief_name && now_ms - dropped_ms < 1200;
  const int answers = !is_away && connected && (!connects_after || !--connects_after);
  *is_connected = answers;
  *powered = answers;
  return 0;
}

int yhw_vout_getHdmiSupportTVSystemStatus(int tv_system, int *supported) {
  const int is_brief = brief_name && now_ms - dropped_ms < 3000;
  *supported = ((is_brief ? HD_READY : tv_listed) >> tv_system) & 1;
  return 0;
}

int yhw_vout_getHdmiVendorInfo(char *maker, char *model) {
  const int is_brief = brief_name && now_ms - dropped_ms < 3000;
  snprintf(maker, TV_MAKER_TEXT, "%s", is_brief && !brief_name[0] ? "" : "ABC");
  snprintf(model, TV_MODEL_TEXT, "%s", is_brief ? brief_name : tv_model);
  return 0;
}

int yhw_vout_getHdmiVersion(int *version) {
  *version = 1;
  return 0;
}

int yhw_vout_getTVSystem(int *hd, int *sd) {
  *hd = hd_system;
  *sd = 1;
  return 0;
}

void screen_copy_settle(void) {
  copy_settled = 1;
}

void screen_copy_measure_again(void) {
  copy_measured++;
}

int yhw_vout_setTVSystem(int hd, int sd) {
  (void)sd;
  changes_during_a_copy += !copy_settled;
  copy_settled = 0;
  if (lands_on) hd = lands_on;
  if (hd == refused_system) return -1;
  format_changes += hd != hd_system;
  if (hd != hd_system) dropped_ms = now_ms;
  hd_system = hd;
  return 0;
}

int yhw_vout_getDisplaySizeByTVSystem(int system, int *width, int *height) {
  const int full = system != TV_SYSTEM_720P_50 && system != TV_SYSTEM_720P_60;
  *width = full ? 1920 : 1280;
  *height = full ? 1080 : 720;
  return 0;
}

void player_note_new_format(void) {
  formats_told++;
}

int player_pip_close_and_wait(int timeout_ms) {
  (void)timeout_ms;
  pip_waits++;
  return pip_stuck;
}

void player_set_surround_sound(enum ui_surround_sound surround) {
  (void)surround;
  sound_changes++;
}

enum ui_surround_sound settings_surround_sound(void) {
  return UI_SURROUND_AUTOMATIC;
}

void picture_shape_hold_window(void) {
}

void picture_shape_let_window_go(void) {
}

void settings_set_resolution(enum ui_resolution resolution) {
  saved_resolution = resolution;
}

void settings_set_picture_rate(enum ui_picture_rate rate) {
  saved_rate = rate;
}

int settings_resolution_offered(void) {
  return offered;
}

void settings_set_resolution_offered(void) {
  offered = 1;
}

void ui_set_resolution(enum ui_resolution setting, const char *now, const char *of_automatic) {
  shown_setting = setting;
  snprintf(shown_now, sizeof shown_now, "%s", now);
  snprintf(shown_automatic, sizeof shown_automatic, "%s", of_automatic);
}

void ui_set_picture_rate(int hertz) {
  shown_hertz = hertz;
}

void ui_resolution_confirm_show(const char *tried, const char *previous, int seconds) {
  snprintf(asked_about, sizeof asked_about, "%s", tried);
  snprintf(asked_previous, sizeof asked_previous, "%s", previous);
  question_showing = 1;
  question_seconds = seconds;
}

void ui_picture_rate_confirm_show(enum ui_picture_rate tried, int seconds) {
  (void)tried;
  question_showing = 1;
  question_seconds = seconds;
}

void ui_resolution_confirm_hide(void) {
  question_showing = 0;
}

int ui_shows_video(void) {
  return something_plays;
}

int ui_game_playing(void) {
  return game_plays;
}

void ui_show_message(const char *text) {
  snprintf(message, sizeof message, "%s", text);
}

int ui_sharp(void) {
  return menus_sharp;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "display_output_test %s: %s\n", test, what);
}
