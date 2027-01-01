#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "remote.h"
#include "remote_buttons.h"

static int failures;
static char path[256];

static void test_first_choices(void);
static void test_survives_a_reload(void);
static void test_refuses_bad_choices(void);
static void test_skips_malformed_lines(void);
static void test_learns_and_forgets(void);
static void test_learnt_buttons_reload(void);
static void test_refuses_unusable_codes(void);
static void test_two_codes_of_one_button(void);
static void test_limit(void);
static void test_held_button(void);
static int held(enum ui_key key, int at_ms, int repeated);
static void start_empty(void);
static struct ui_button_choice channel(const char *uuid);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/remote-buttons-%d.txt", (int)getpid());
  unlink(path);
  test_first_choices();
  test_survives_a_reload();
  test_refuses_bad_choices();
  test_skips_malformed_lines();
  test_learns_and_forgets();
  test_learnt_buttons_reload();
  test_refuses_unusable_codes();
  test_two_codes_of_one_button();
  test_limit();
  test_held_button();
  unlink(path);
  if (failures) {
    fprintf(stderr, "remote_buttons_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("remote_buttons_test: ok\n");
  return 0;
}

static void test_first_choices(void) {
  const char *test = "first choices";
  remote_buttons_load(path);
  expect(remote_button_choice(UI_BUTTON_NETFLIX).place == UI_BUTTON_GUIDE, test,
    "Netflix opens the Guide");
  expect(remote_button_choice(UI_BUTTON_APPS).place == UI_BUTTON_RECORDINGS, test,
    "Apps opens Recordings");
  expect(!remote_button_available(UI_BUTTON_EXTRA), test, "no extra button at first");
  expect(remote_button_choice(UI_BUTTON_COUNT).place == UI_BUTTON_NOTHING, test,
    "an unknown button opens nothing");
}

static void test_survives_a_reload(void) {
  const char *test = "reload";
  const struct ui_button_choice abc = channel("e2eea9dda2f8a7dbc983e4e82150f676");
  const struct ui_button_choice nothing = {.place = UI_BUTTON_NOTHING};
  expect(!remote_button_set(UI_BUTTON_NETFLIX, &abc), test, "a channel saves");
  expect(!remote_button_set(UI_BUTTON_APPS, &nothing), test, "Nothing saves");
  remote_buttons_load(path);
  const struct ui_button_choice kept = remote_button_choice(UI_BUTTON_NETFLIX);
  expect(kept.place == UI_BUTTON_CHANNEL && !strcmp(kept.channel, abc.channel), test,
    "the channel is kept");
  expect(remote_button_choice(UI_BUTTON_APPS).place == UI_BUTTON_NOTHING, test, "Nothing is kept");
}

static void test_refuses_bad_choices(void) {
  const char *test = "bad choices";
  const struct ui_button_choice empty = channel("");
  const struct ui_button_choice words = channel("not a uuid");
  const struct ui_button_choice beyond = {.place = UI_BUTTON_PLACE_COUNT};
  expect(remote_button_set(UI_BUTTON_APPS, &empty), test, "a channel needs a uuid");
  expect(remote_button_set(UI_BUTTON_APPS, &words), test, "a uuid is hexadecimal");
  expect(remote_button_set(UI_BUTTON_APPS, &beyond), test, "the place must exist");
  expect(remote_button_set(-1, &(struct ui_button_choice){0}), test, "the button must exist");
  expect(remote_button_choice(UI_BUTTON_APPS).place == UI_BUTTON_NOTHING, test,
    "a refused choice changes nothing");
  const struct ui_button_choice stream = channel("stream-0123456789abcdef");
  expect(remote_button_choice_valid(&stream), test, "your own stream is a channel");
}

static void test_skips_malformed_lines(void) {
  const char *test = "malformed";
  FILE *file = fopen(path, "w");
  fputs("netflix\nnetflix=nowhere\nnetflix=channel\nnetflix=channel zz\nred=guide\napps=games\n",
    file);
  fclose(file);
  remote_buttons_load(path);
  expect(remote_button_choice(UI_BUTTON_NETFLIX).place == UI_BUTTON_GUIDE, test,
    "bad lines leave the first choice");
  expect(remote_button_choice(UI_BUTTON_APPS).place == UI_BUTTON_GAMES, test,
    "a good line after them is read");
}

static void start_empty(void) {
  unlink(path);
  remote_buttons_load(path);
}

static void test_learns_and_forgets(void) {
  const char *test = "learn and forget";
  start_empty();
  expect(remote_button_learn(0xd000) == UI_BUTTON_EXTRA, test, "the first is Extra button 1");
  expect(remote_button_learn(0xd700) == UI_BUTTON_EXTRA + 1, test, "the second is number 2");
  expect(remote_button_choice(UI_BUTTON_EXTRA).place == UI_BUTTON_NOTHING, test,
    "it opens nothing at first");
  expect(remote_button_learn(0xd000) == REMOTE_BUTTON_NONE, test, "a code is learnt once");
  expect(!remote_button_forget(UI_BUTTON_EXTRA), test, "forget saves");
  expect(remote_button_extra_key(0xd000) == UI_KEY_NONE, test, "the forgotten code does nothing");
  expect(remote_button_extra_key(0xd700) == UI_KEY_EXTRA_2, test, "number 2 keeps its number");
  expect(remote_button_set(UI_BUTTON_EXTRA, &(struct ui_button_choice){.place = UI_BUTTON_GUIDE}),
    test, "a forgotten button takes no choice");
  expect(remote_button_learn(0xd400) == UI_BUTTON_EXTRA, test, "the free number is used again");
  expect(remote_button_forget(UI_BUTTON_NETFLIX), test, "Netflix cannot be forgotten");
}

static void test_learnt_buttons_reload(void) {
  const char *test = "learnt reload";
  const uint32_t other_remote = REMOTE_OTHER_TAG | 0x15bf00;
  const struct ui_button_choice abc = channel("e2eea9dda2f8a7dbc983e4e82150f676");
  start_empty();
  remote_button_learn(0xd000);
  expect(!remote_buttons_use_other_remote(), test, "only this box's remote so far");
  remote_button_learn(other_remote);
  expect(remote_buttons_use_other_remote(), test, "another remote is in use");
  expect(!remote_button_set(UI_BUTTON_EXTRA + 1, &abc), test, "a channel saves");
  remote_button_forget(UI_BUTTON_EXTRA);
  remote_buttons_load(path);
  expect(!remote_button_available(UI_BUTTON_EXTRA), test, "the forgotten one stays away");
  expect(remote_button_extra_key(other_remote) == UI_KEY_EXTRA_2, test, "the code is kept");
  expect(!strcmp(remote_button_choice(UI_BUTTON_EXTRA + 1).channel, abc.channel), test,
    "the channel is kept");
  FILE *file = fopen(path, "w");
  fputs("extra_0 0000d000=guide\nextra_9 0000d000=guide\nextra_1=guide\nextra_1 zz=guide\n"
    "extra_1 0000ffff=guide\nextra_2 0000d700x=guide\nextra_3 0000d800=games\n"
    "extra_4 0000d800=guide\nextra_3 0000d400=guide\n", file);
  fclose(file);
  remote_buttons_load(path);
  for (int i = 0; i < UI_EXTRA_BUTTON_LIMIT; i++) {
    expect(remote_button_available(UI_BUTTON_EXTRA + i) == (i == 2), test, "only good lines load");
  }
  expect(remote_button_choice(UI_BUTTON_EXTRA + 2).place == UI_BUTTON_GAMES, test,
    "the first line for a number and a code wins");
}

static void test_refuses_unusable_codes(void) {
  const char *test = "unusable codes";
  start_empty();
  expect(remote_button_learn(0) == REMOTE_BUTTON_NONE, test, "an empty code");
  expect(remote_button_learn(0xffff) == REMOTE_BUTTON_NONE, test, "the shared unnamed code");
  expect(remote_button_learn(REMOTE_KEY_TAG | UI_KEY_UP) == REMOTE_BUTTON_NONE, test,
    "a Bluetooth key");
  expect(remote_button_extra_key(0) == UI_KEY_NONE, test, "an empty code matches no free number");
}

static void test_two_codes_of_one_button(void) {
  const char *test = "two codes";
  start_empty();
  remote_button_learn(0xd000);
  expect(remote_button_extra_key(0xd800) == UI_KEY_NONE, test,
    "a code one bit away is a different button");
  expect(remote_button_learn(0xd800) == UI_BUTTON_EXTRA + 1, test, "it can be learnt too");
}

static void test_limit(void) {
  const char *test = "limit";
  start_empty();
  for (int i = 0; i < UI_EXTRA_BUTTON_LIMIT; i++) {
    expect(!remote_buttons_full(), test, "there is room");
    expect(remote_button_learn(0x5000 + (uint32_t)i) == UI_BUTTON_EXTRA + i, test, "it is learnt");
  }
  expect(remote_buttons_full(), test, "all numbers are used");
  expect(remote_button_learn(0xd000) == REMOTE_BUTTON_NONE, test, "one more is refused");
  remote_button_forget(UI_BUTTON_EXTRA + 3);
  expect(!remote_buttons_full(), test, "a removal makes room");
}

static void test_held_button(void) {
  const char *test = "held button";
  start_empty();
  expect(!held(UI_KEY_EXTRA_1, 1000, 0), test, "the first press acts");
  for (int at = 1108; at < 5000; at += 108) {
    if (at % 5) expect(held(UI_KEY_EXTRA_1, at, 0), test, "an unmarked repeat does not");
  }
  expect(!held(UI_KEY_EXTRA_1, 5300, 0), test, "a press after a short gap acts");
  expect(held(UI_KEY_EXTRA_1, 9000, 1), test, "a marked repeat never acts");
  expect(!held(UI_KEY_NETFLIX, 9100, 0), test, "another button acts at once");
  expect(!held(UI_KEY_DOWN, 9200, 1), test, "arrows still repeat");
}

static int held(enum ui_key key, int at_ms, int repeated) {
  return remote_button_held(key, &(struct remote_signal){.code = REMOTE_OTHER_TAG | 0x15bf00,
    .infrared = 1, .repeated = repeated, .at_ms = at_ms});
}

static struct ui_button_choice channel(const char *uuid) {
  struct ui_button_choice choice = {.place = UI_BUTTON_CHANNEL};
  snprintf(choice.channel, sizeof choice.channel, "%s", uuid);
  return choice;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "remote_buttons_test %s: %s\n", test, what);
}
