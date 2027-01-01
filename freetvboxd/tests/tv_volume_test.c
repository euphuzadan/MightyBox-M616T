#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tv_cec.c"

#define STEP_MS 20
#define USUAL_DELAY_MS 80
#define ABORTS_LIMIT 64
#define WEB_STEPS 5
#define WEB_STEP_MS 150
#define VENDOR_FAILED -100
#define MANY_TAPS 20
#define QUICK_TAP_MS 300
#define SLOW_TAP_MS 1600
#define LOOK_MS 1200

struct pretend_tv {
  int refuses;
  int reason;
  int delay_ms;
  int absent;
  int send_ms;
  int lost_refusals;
  int first_try_fails;
};

struct abort_due {
  int64_t at_ms;
  uint8_t opcode;
};

static struct pretend_tv tv;
static struct abort_due aborts[ABORTS_LIMIT];
static int abort_count;
static int abort_told;
static int frame_tries;
static int press_count;
static int failures;

static void test_tv_takes_the_key(void);
static void test_tv_refuses(void);
static void test_release_refusal_does_not_count(void);
static void test_other_refusals_do_not_count(void);
static void test_refusal_is_not_remembered(void);
static void test_each_of_five_presses_is_told(void);
static void test_late_refusal(void);
static void test_refusal_after_the_words_are_gone(void);
static void test_tv_without_hdmi_cec(void);
static void test_hdmi_control_off(void);
static void test_the_box_waits_for_the_answer(void);
static void test_slow_library_does_not_hold_the_words(void);
static void test_many_taps_on_a_tv_that_refuses(void);
static void test_many_taps_on_a_tv_that_takes_the_key(void);
static void test_old_refusal_is_forgotten(void);
static int64_t first_press_refusal_ms(void);
static int refused_looks(int taps, int gap_ms, int64_t *first_ms);
static void begin(struct pretend_tv wanted);
static void *tv_thread(void *argument);
static void hear_abort(uint8_t source, uint8_t opcode, uint8_t reason);
static enum tv_volume_answer settled(unsigned press);
static void expect(int condition, const char *test, const char *what);

int main(int count, char **words) {
  static void (*const tests[])(void) = {
    test_tv_takes_the_key,
    test_tv_refuses,
    test_release_refusal_does_not_count,
    test_other_refusals_do_not_count,
    test_refusal_is_not_remembered,
    test_each_of_five_presses_is_told,
    test_late_refusal,
    test_refusal_after_the_words_are_gone,
    test_tv_without_hdmi_cec,
    test_hdmi_control_off,
    test_the_box_waits_for_the_answer,
    test_slow_library_does_not_hold_the_words,
    test_many_taps_on_a_tv_that_refuses,
    test_many_taps_on_a_tv_that_takes_the_key,
    test_old_refusal_is_forgotten,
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

static void test_tv_takes_the_key(void) {
  const char *test = "a TV that takes the key";
  begin((struct pretend_tv){0});
  const unsigned press = tv_cec_press_tv_key(TV_CEC_MUTE);
  pretend_sleep_ms(500);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_WAITING, test, "no words in the first second");
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "then it counts as taken");
}

static void test_tv_refuses(void) {
  const char *test = "a TV that refuses";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  const int64_t pressed_ms = pretend_now_ms();
  expect(tv_cec_newest_volume_answer() == TV_VOLUME_NOT_REFUSED, test, "no press yet");
  expect(settled(tv_cec_press_tv_key(TV_CEC_MUTE)) == TV_VOLUME_REFUSED, test, "refused");
  expect(tv_cec_newest_volume_answer() == TV_VOLUME_REFUSED, test, "the newest press is told");
  expect(pretend_now_ms() - pressed_ms < 400, test, "told as soon as the TV answers");
}

static void test_release_refusal_does_not_count(void) {
  const char *test = "a refusal of the release";
  begin((struct pretend_tv){0});
  const unsigned press = tv_cec_press_tv_key(TV_CEC_MUTE);
  pretend_sleep_ms(200);
  hear_abort(CEC_ADDRESS_TV, CEC_USER_CONTROL_RELEASED, 0);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "the press stays taken");
}

static void test_other_refusals_do_not_count(void) {
  const char *test = "a refusal of another message or device";
  begin((struct pretend_tv){0});
  const unsigned press = tv_cec_press_tv_key(TV_CEC_MUTE);
  pretend_sleep_ms(200);
  hear_abort(CEC_ADDRESS_TV, CEC_GIVE_OSD_NAME, 0);
  hear_abort(0x4, CEC_USER_CONTROL_PRESSED, 0);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "the press stays taken");
}

static void test_refusal_is_not_remembered(void) {
  const char *test = "a TV that refuses once";
  begin((struct pretend_tv){.refuses = 1, .reason = 4, .delay_ms = USUAL_DELAY_MS});
  expect(settled(tv_cec_press_tv_key(TV_CEC_MUTE)) == TV_VOLUME_REFUSED, test, "refused");
  tv.refuses = 0;
  const int presses = press_count;
  expect(settled(tv_cec_press_tv_key(TV_CEC_MUTE)) == TV_VOLUME_NOT_REFUSED, test, "then taken");
  expect(press_count == presses + 1, test, "the TV is asked each time");
}

static void test_each_of_five_presses_is_told(void) {
  const char *test = "five quick presses";
  unsigned presses[WEB_STEPS];
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 400});
  for (int i = 0; i < WEB_STEPS; i++) {
    presses[i] = tv_cec_press_tv_key(TV_CEC_VOLUME_DOWN);
    pretend_sleep_ms(WEB_STEP_MS);
  }
  for (int i = 0; i < WEB_STEPS; i++) {
    expect(settled(presses[i]) == TV_VOLUME_REFUSED, test, "each one is refused");
  }
}

static void test_late_refusal(void) {
  const char *test = "a TV that answers late";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 2000});
  const unsigned press = tv_cec_press_tv_key(TV_CEC_MUTE);
  expect(settled(press) == TV_VOLUME_NOT_REFUSED, test, "taken at first");
  pretend_sleep_ms(1500);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_REFUSED, test, "the late answer counts");
}

static void test_refusal_after_the_words_are_gone(void) {
  const char *test = "an answer after nine seconds";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = 9000});
  const unsigned press = tv_cec_press_tv_key(TV_CEC_MUTE);
  pretend_sleep_ms(12000);
  expect(tv_cec_volume_answer(press) == TV_VOLUME_NOT_REFUSED, test, "no words out of nowhere");
}

static void test_tv_without_hdmi_cec(void) {
  const char *test = "a TV without HDMI-CEC";
  begin((struct pretend_tv){.absent = 1});
  const int64_t pressed_ms = pretend_now_ms();
  expect(settled(tv_cec_press_tv_key(TV_CEC_MUTE)) == TV_VOLUME_NOT_REACHED, test, "not reached");
  expect(pretend_now_ms() - pressed_ms <= TV_VOLUME_UNSENT_MS + STEP_MS, test, "in two seconds");
}

static void test_hdmi_control_off(void) {
  const char *test = "HDMI control off in the settings";
  begin((struct pretend_tv){0});
  ready = 0;
  expect(tv_cec_volume_answer(tv_cec_press_tv_key(TV_CEC_MUTE)) == TV_VOLUME_NOT_REACHED, test,
    "told at once");
  expect(!press_count, test, "nothing goes to the TV");
}

static void test_the_box_waits_for_the_answer(void) {
  const char *test = "the wait of the web app";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  expect(tv_cec_await_volume_answer(tv_cec_press_tv_key(TV_CEC_MUTE)) == TV_VOLUME_REFUSED, test,
    "the refusal arrives");
  tv.refuses = 0;
  const int64_t pressed_ms = pretend_now_ms();
  expect(tv_cec_await_volume_answer(tv_cec_press_tv_key(TV_CEC_MUTE)) == TV_VOLUME_NOT_REFUSED,
    test, "no refusal");
  expect(pretend_now_ms() - pressed_ms < 1500, test, "the wait ends");
}

static void test_slow_library_does_not_hold_the_words(void) {
  const char *test = "a library call that takes ten seconds";
  begin((struct pretend_tv){.send_ms = 10000});
  const int64_t pressed_ms = pretend_now_ms();
  expect(settled(tv_cec_press_tv_key(TV_CEC_MUTE)) == TV_VOLUME_NOT_REACHED, test, "given up");
  expect(pretend_now_ms() - pressed_ms <= TV_VOLUME_UNSENT_MS + STEP_MS, test, "in two seconds");
}

static void test_many_taps_on_a_tv_that_refuses(void) {
  const char *test = "many taps, first refusals lost, as in the log of the box";
  int64_t first_ms = 0;
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS, .lost_refusals = 3,
    .first_try_fails = 1});
  expect(refused_looks(MANY_TAPS, QUICK_TAP_MS, &first_ms) > 0, test, "told during the taps");
  const int64_t limit_ms = first_press_refusal_ms() + LOOK_MS + STEP_MS;
  expect(first_ms <= limit_ms, test, "told at the next look");
}

static void test_many_taps_on_a_tv_that_takes_the_key(void) {
  const char *test = "many taps on a TV that takes the key";
  int64_t first_ms = 0;
  begin((struct pretend_tv){.first_try_fails = 1});
  expect(!refused_looks(MANY_TAPS, QUICK_TAP_MS, &first_ms), test, "no refusal with quick taps");
  expect(!refused_looks(MANY_TAPS, SLOW_TAP_MS, &first_ms), test, "no refusal with slow taps");
}

static void test_old_refusal_is_forgotten(void) {
  const char *test = "a refusal of long ago";
  begin((struct pretend_tv){.refuses = 1, .delay_ms = USUAL_DELAY_MS});
  settled(tv_cec_press_tv_key(TV_CEC_MUTE));
  tv.refuses = 0;
  pretend_sleep_ms(TV_VOLUME_RECENT_REFUSAL_MS + STEP_MS);
  settled(tv_cec_press_tv_key(TV_CEC_VOLUME_UP));
  expect(tv_cec_newest_volume_answer() == TV_VOLUME_NOT_REFUSED, test, "the new key counts");
}

static int64_t first_press_refusal_ms(void) {
  for (int i = 0; i < abort_count; i++) {
    if (aborts[i].opcode == CEC_USER_CONTROL_PRESSED) return aborts[i].at_ms;
  }
  return 0;
}

static int refused_looks(int taps, int gap_ms, int64_t *first_ms) {
  int refused = 0;
  int64_t look_ms = pretend_now_ms() + LOOK_MS;
  for (int tap = 0; tap < taps; tap++) {
    tv_cec_press_tv_key(TV_CEC_VOLUME_UP);
    for (int waited = 0; waited < gap_ms; waited += STEP_MS) {
      pretend_sleep_ms(STEP_MS);
      if (pretend_now_ms() < look_ms) continue;
      look_ms += LOOK_MS;
      const enum tv_volume_answer answer = tv_cec_newest_volume_answer();
      if (answer != TV_VOLUME_REFUSED && answer != TV_VOLUME_NOT_REACHED) continue;
      if (!refused++) *first_ms = pretend_now_ms();
    }
  }
  return refused;
}

static void begin(struct pretend_tv wanted) {
  tv = wanted;
  ready = 1;
  pthread_t thread;
  pthread_create(&thread, NULL, outbox_thread, NULL);
  pthread_create(&thread, NULL, tv_thread, NULL);
  pretend_sleep_ms(STEP_MS);
}

static void *tv_thread(void *argument) {
  for (;;) {
    pretend_sleep_ms(10);
    while (abort_told < abort_count && aborts[abort_told].at_ms <= pretend_now_ms()) {
      hear_abort(CEC_ADDRESS_TV, aborts[abort_told++].opcode, (uint8_t)tv.reason);
    }
  }
  return argument;
}

static void hear_abort(uint8_t source, uint8_t opcode, uint8_t reason) {
  const uint8_t frame[] = {source, 0x8, CEC_FEATURE_ABORT, opcode, reason};
  receive_message(frame + 2, 3, NULL, 0x8);
}

static enum tv_volume_answer settled(unsigned press) {
  while (tv_cec_volume_answer(press) == TV_VOLUME_WAITING) pretend_sleep_ms(STEP_MS);
  return tv_cec_volume_answer(press);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

int yhw_vout_sendHdmiCecMessage(int destination, int opcode, int length,
  const uint8_t *operands) {
  (void)destination, (void)length, (void)operands;
  pretend_usleep(tv.send_ms ? (unsigned)tv.send_ms * 1000 : 60000);
  if (tv.absent) return VENDOR_FAILED;
  if (tv.first_try_fails && frame_tries++ % 2 == 0) return VENDOR_FAILED;
  press_count += opcode == CEC_USER_CONTROL_PRESSED;
  const int key = opcode == CEC_USER_CONTROL_PRESSED || opcode == CEC_USER_CONTROL_RELEASED;
  const int lost = opcode == CEC_USER_CONTROL_PRESSED && tv.lost_refusals > 0;
  tv.lost_refusals -= lost;
  if (key && tv.refuses && !lost) {
    aborts[abort_count++] = (struct abort_due){pretend_now_ms() + tv.delay_ms, (uint8_t)opcode};
  }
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
int settings_tv_control(void) { return 1; }
int settings_tv_remote(void) { return 1; }
int settings_follow_tv(void) { return 1; }
void display_request_tv_off_standby(void) {}
void display_request_tv_wake(void) {}
void *pretend_dlsym(void *library, const char *name) { return library && name ? library : NULL; }
