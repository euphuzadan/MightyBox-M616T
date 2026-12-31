#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "display_output.h"
#include "output_format.h"
#include "picture_shape.h"

#define REFUSES_NOTHING -1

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
static enum ui_picture_rate shown_rate;
static char message[80];
static int offered;
static int menus_sharp = 1;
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
static void test_menus_wait_for_a_restart(void);
static int offers_with(unsigned listed, int system, enum ui_resolution resolution,
  enum ui_picture_rate rate);
static void test_no_change_during_a_screen_copy(void);
static int status_has(const char *text);
static void start(enum ui_resolution resolution, enum ui_picture_rate rate);
static void wait_ms(int64_t duration_ms);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  static void (*const tests[])(void) = {
    test_kept, test_timeout, test_timeout_with_a_failing_restore, test_restart,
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
    test_offer_after_a_try_in_settings, test_offer_waits_for_the_4k_trial,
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
  expect(shown_rate == UI_PICTURE_RATE_60, test, "the row shows 60 Hz");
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
  expect(shown_rate == UI_PICTURE_RATE_50, test, "the row shows 50 Hz");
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

int64_t monotonic_ms(void) {
  return now_ms;
}

int yhw_vout_getHdmiConnectStatus(int *is_connected, int *powered) {
  *is_connected = connected;
  *powered = connected;
  return 0;
}

int yhw_vout_getHdmiSupportTVSystemStatus(int tv_system, int *supported) {
  *supported = (tv_listed >> tv_system) & 1;
  return 0;
}

int yhw_vout_getHdmiVendorInfo(char *maker, char *model) {
  snprintf(maker, TV_MAKER_TEXT, "ABC");
  snprintf(model, TV_MODEL_TEXT, "%s", tv_model);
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
  if (hd == refused_system) return -1;
  format_changes += hd != hd_system;
  hd_system = hd;
  return 0;
}

int yhw_vout_getDisplaySizeByTVSystem(int system, int *width, int *height) {
  const int full = system != TV_SYSTEM_720P_50 && system != TV_SYSTEM_720P_60;
  *width = full ? 1920 : 1280;
  *height = full ? 1080 : 720;
  return 0;
}

int player_pip_close_and_wait(int timeout_ms) {
  (void)timeout_ms;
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

void ui_set_picture_rate(enum ui_picture_rate rate) {
  shown_rate = rate;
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
