#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cjson/cJSON.h"
#include "player_stopped_message.h"

#define HALF_PAST_SEVEN 1796805000LL
#define TWO_HOURS 7200

static int failures;

static void test_countdown(void);
static void test_countdown_waits_for_the_screen(void);
static void test_wait_puts_the_message_away(void);
static void test_standby(void);
static void test_late_answer_of_the_player(void);
static void test_words(void);
static void test_buttons(void);
static void test_json(void);
static struct player_stopped_facts facts_of(enum player_rescue_plan plan, int64_t now_ms);
static struct player_stopped_words while_recording(int running, int planned);
static void expect_detail(const struct player_stopped_words *words, const char *wanted);
static void expect_note(const struct player_stopped_words *words, const char *wanted);
static void expect(int condition, const char *what);

int main(void) {
  setenv("TZ", "Australia/Sydney", 1);
  tzset();
  test_countdown();
  test_countdown_waits_for_the_screen();
  test_wait_puts_the_message_away();
  test_standby();
  test_late_answer_of_the_player();
  test_words();
  test_buttons();
  test_json();
  if (failures) return 1;
  printf("player stopped message: all passed\n");
  return 0;
}

static void test_countdown(void) {
  struct player_stopped_state state = {0};
  struct player_stopped_facts facts = facts_of(PLAYER_RESCUE_RESTART, 1000);
  facts.plays = 1;
  struct player_stopped_step step = player_stopped_step(&state, &facts);
  expect(step.show && step.seconds_left == 10 && !step.restart, "the count starts at 10");
  expect(step.leave_player, "the black picture goes");
  facts.plays = 0;
  facts.now_ms = 1000 + 9001;
  step = player_stopped_step(&state, &facts);
  expect(step.seconds_left == 1 && !step.restart && !step.leave_player, "1 second is left");
  facts.now_ms = 1000 + 10000;
  step = player_stopped_step(&state, &facts);
  expect(step.show && step.restart, "and then the box restarts");
  facts.plan = PLAYER_RESCUE_AFTER_RECORDING;
  step = player_stopped_step(&state, &facts);
  expect(step.show && !step.restart, "a recording that is added stops the count");
  facts.plan = PLAYER_RESCUE_RESTART;
  step = player_stopped_step(&state, &facts);
  expect(step.seconds_left == 10, "the count starts again after it");
}

static void test_countdown_waits_for_the_screen(void) {
  struct player_stopped_state state = {0};
  struct player_stopped_facts facts = facts_of(PLAYER_RESCUE_RESTART, 1000);
  facts.game_open = 1;
  facts.plays = 1;
  struct player_stopped_step step = player_stopped_step(&state, &facts);
  expect(!step.show && !step.restart && !step.leave_player, "a game goes on");
  facts.now_ms = 600000;
  facts.game_open = 0;
  step = player_stopped_step(&state, &facts);
  expect(step.show && step.seconds_left == 10, "the count starts when the game ends");
  facts.now_ms += 5000;
  facts.can_show = 0;
  step = player_stopped_step(&state, &facts);
  expect(!step.show && !step.restart, "a PIN page goes first");
  facts.can_show = 1;
  facts.now_ms += 60000;
  expect(player_stopped_step(&state, &facts).seconds_left == 10, "with a full count after it");
}

static void test_wait_puts_the_message_away(void) {
  struct player_stopped_state state = {0};
  struct player_stopped_facts facts = facts_of(PLAYER_RESCUE_AFTER_RECORDING, 1000);
  expect(player_stopped_step(&state, &facts).show, "the message shows during a recording");
  state.put_away = 1;
  expect(!player_stopped_step(&state, &facts).show, "Wait puts it away");
  facts.plan = PLAYER_RESCUE_AFTER_CHECK;
  expect(!player_stopped_step(&state, &facts).show, "a check that fails does not bring it back");
  facts.plan = PLAYER_RESCUE_AFTER_RECORDING;
  facts.plays = 1;
  const struct player_stopped_step step = player_stopped_step(&state, &facts);
  expect(step.show && step.leave_player, "a new try to play shows it again");
  facts.plays = 0;
  expect(player_stopped_step(&state, &facts).show, "and it stays");
  state.put_away = 1;
  facts.plan = PLAYER_RESCUE_RESTART;
  expect(player_stopped_step(&state, &facts).show, "the count shows when the recording ends");
}

static void test_standby(void) {
  struct player_stopped_state state = {.plan = PLAYER_RESCUE_AFTER_RECORDING, .put_away = 1};
  struct player_stopped_facts facts = facts_of(PLAYER_RESCUE_AFTER_RECORDING, 1000);
  facts.standing_by = 1;
  facts.can_show = 0;
  struct player_stopped_step step = player_stopped_step(&state, &facts);
  expect(!step.show && !step.restart, "standby shows nothing");
  facts.standing_by = 0;
  facts.can_show = 1;
  expect(player_stopped_step(&state, &facts).show, "the message shows after standby");
  facts.standing_by = 1;
  facts.plan = PLAYER_RESCUE_RESTART;
  player_stopped_step(&state, &facts);
  facts.now_ms += 10000;
  step = player_stopped_step(&state, &facts);
  expect(!step.show && !step.leave_player && step.restart, "standby restarts with no message");
  facts.plan = PLAYER_RESCUE_BY_HAND;
  expect(!player_stopped_step(&state, &facts).restart, "but not past the limit");
}

static void test_late_answer_of_the_player(void) {
  struct player_stopped_state state = {0};
  struct player_stopped_facts facts = facts_of(PLAYER_RESCUE_RESTART, 1000);
  player_stopped_step(&state, &facts);
  facts.plan = PLAYER_RESCUE_NONE;
  facts.now_ms += 20000;
  const struct player_stopped_step step = player_stopped_step(&state, &facts);
  expect(!step.show && !step.restart, "a stop that comes back late ends the message");
}

static void test_words(void) {
  struct player_stopped_words words = while_recording(1, 0);
  expect_detail(&words, "MightyBox restarts when the recording ends, at 9:30pm.");
  expect_note(&words, "Restart now stops the recording.");
  words.clock_24_hour = 1;
  expect_detail(&words, "MightyBox restarts when the recording ends, at 21:30.");
  words = while_recording(2, 0);
  expect_detail(&words, "MightyBox restarts when all recordings end, at 9:30pm.");
  expect_note(&words, "Restart now stops the recordings.");
  words = while_recording(1, 1);
  expect_detail(&words, "MightyBox restarts when all recordings end, at 9:30pm.");
  expect_note(&words, "Restart now stops the recording.");
  words = while_recording(0, 1);
  expect_detail(&words, "MightyBox restarts after the next recording, at 9:30pm.");
  expect_note(&words, "Restart now can cut the start of the recording.");
  words = while_recording(1, 0);
  words.now = words.view.recordings.ends_at + 31;
  expect_detail(&words, "MightyBox restarts when the late recording ends.");
  words.view.recordings.running = 2;
  expect_detail(&words, "MightyBox restarts when all recordings end.");
  words = while_recording(1, 0);
  words.view.clock_known = 0;
  expect_detail(&words, "MightyBox restarts when the recording ends.");
  words = (struct player_stopped_words){.view.plan = PLAYER_RESCUE_AFTER_SCAN};
  expect_detail(&words, "MightyBox restarts when the channel scan ends.");
  expect_note(&words, "Restart now stops the scan.");
  words = (struct player_stopped_words){.view.plan = PLAYER_RESCUE_RESTART, .seconds_left = 10};
  expect_detail(&words, "MightyBox restarts in 10 seconds.");
  words.seconds_left = 1;
  expect_detail(&words, "MightyBox restarts in 1 second.");
  words.seconds_left = 0;
  expect_detail(&words, "Restarting MightyBox.");
}

static void test_buttons(void) {
  struct ui_notice notice;
  struct player_stopped_words words = while_recording(1, 0);
  player_stopped_describe(&words, &notice);
  expect(!strcmp(notice.accept, "Restart now") && !strcmp(notice.dismiss, "Wait") &&
    notice.starts_on_dismiss && notice.accept_warns && !notice.stays, "Wait has the focus");
  words.child = 1;
  player_stopped_describe(&words, &notice);
  expect(!notice.accept[0] && !notice.dismiss[0] && !notice.note[0] && !notice.stays,
    "a child gets the text only");
  words.view.plan = PLAYER_RESCUE_AFTER_SCAN;
  player_stopped_describe(&words, &notice);
  expect(!notice.accept[0], "a child cannot stop a scan");
  words.view.plan = PLAYER_RESCUE_AFTER_CHECK;
  player_stopped_describe(&words, &notice);
  expect(!notice.accept[0], "also when the recordings are not known");
  words.view.plan = PLAYER_RESCUE_BY_HAND;
  words.view.recent_restarts = PLAYER_RESCUE_LIMIT;
  player_stopped_describe(&words, &notice);
  expect(!notice.accept[0], "and at the limit of the restarts");
  words.child = 0;
  player_stopped_describe(&words, &notice);
  expect(notice.accept[0] && !notice.accept_warns && notice.note[0],
    "a restart with nothing to cut has no warning colour");
  words.view.plan = PLAYER_RESCUE_RESTART;
  words.seconds_left = 5;
  player_stopped_describe(&words, &notice);
  expect(!notice.accept[0] && notice.stays, "the count has no buttons and no key ends it");
  words.view.plan = PLAYER_RESCUE_AFTER_UPDATE;
  player_stopped_describe(&words, &notice);
  expect(!notice.accept[0] && !notice.stays, "an update has no buttons");
}

static void test_json(void) {
  char text[360];
  struct player_stopped_words words = {.seconds_left = PLAYER_STOPPED_SOON};
  player_stopped_describe_json(&words, text, sizeof text);
  expect(!strcmp(text, "null"), "a player that works gives null");
  words = while_recording(1, 1);
  player_stopped_describe_json(&words, text, sizeof text);
  cJSON *json = cJSON_Parse(text);
  const cJSON *detail = cJSON_GetObjectItem(json, "detail");
  expect(cJSON_IsString(detail) && !strcmp(detail->valuestring,
    "MightyBox restarts when all recordings end, at 9:30pm."), "status has the same words");
  cJSON_Delete(json);
}

static struct player_stopped_facts facts_of(enum player_rescue_plan plan, int64_t now_ms) {
  return (struct player_stopped_facts){.plan = plan, .now_ms = now_ms, .can_show = 1};
}

static struct player_stopped_words while_recording(int running, int planned) {
  return (struct player_stopped_words){.now = HALF_PAST_SEVEN,
    .view = {PLAYER_RESCUE_AFTER_RECORDING, {running, planned, HALF_PAST_SEVEN + TWO_HOURS}, 0, 1}};
}

static void expect_detail(const struct player_stopped_words *words, const char *wanted) {
  struct ui_notice notice;
  player_stopped_describe(words, &notice);
  if (strcmp(notice.detail, wanted)) printf("Shown: %s\n", notice.detail);
  expect(!strcmp(notice.detail, wanted), wanted);
}

static void expect_note(const struct player_stopped_words *words, const char *wanted) {
  struct ui_notice notice;
  player_stopped_describe(words, &notice);
  expect(!strcmp(notice.note, wanted), wanted);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
