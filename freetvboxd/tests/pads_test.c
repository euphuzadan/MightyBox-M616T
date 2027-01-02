#include <stdio.h>
#include <string.h>
#include "bluetooth.h"
#include "monotonic.h"
#include "pad_players.h"
#include "pads.h"

#define A 0x2u
#define L 0x10u
#define LOOP_MS 20
#define SLOW_PAUSE_MS 900

enum place { PLACE_MENU, PLACE_SNAKE, PLACE_RACER, PLACE_GOLF_FOR_TWO, PLACE_FILE_GAME };

static int failures;
static struct pad_links links;
static enum place place;
static int paused;
static int interrupts;
static int player_to_play;
static int two_pads;
static int64_t now = 1000;

static void test_use(void);
static void test_lone_pad_in_snake(void);
static void test_disconnect_while_the_other_plays(void);
static void test_buttons_of_both(void);
static void test_turns(void);
static void start(enum place next);
static void loop(void);
static void connect(int pad, int connected);
static int press(int pad, enum ui_key key);
static void expect(int condition, const char *test, const char *what);

static void test_logo_opener(void) {
  const char *test = "Xbox logo pause";
  for (int reverse = 0; reverse < 2; reverse++) {
    for (int pad = 0; pad < 2; pad++) {
      start(PLACE_MENU);
      links.saved_number[0] = 1 + reverse;
      links.saved_number[1] = 2 - reverse;
      loop();
      place = PLACE_FILE_GAME;
      loop();
      now += PAD_SETTLE_MS;
      loop();
      expect(press(pad, UI_KEY_MENU) && paused, test, "logo pauses");
      expect(pads_take_release(pad, UI_KEY_MENU), test, "logo releases");
      expect(press(pad, UI_KEY_DOWN), test, "opener navigates immediately");
      expect(pads_take_release(pad, UI_KEY_DOWN), test, "direction releases");
      expect(!press(!pad, UI_KEY_OK), test, "other pad cannot accidentally resume");
      now += PAD_QUIET_MS;
      loop();
      expect(press(!pad, UI_KEY_UP), test, "other pad joins after settling");
      expect(pads_take_release(!pad, UI_KEY_UP), test, "second direction releases");
      expect(press(pad, UI_KEY_OK) && !paused, test, "opener resumes");
      pads_take_release(pad, UI_KEY_OK);
    }
  }
}

static void test_options_opener(void) {
  const char *test = "Options opener";
  for (int pad = 0; pad < 2; pad++) {
    start(PLACE_FILE_GAME);
    if (pad) {
      place = PLACE_MENU;
      links.saved_number[0] = 2;
      links.saved_number[1] = 1;
      loop();
      place = PLACE_FILE_GAME;
      loop();
    }
    now += PAD_SETTLE_MS;
    links.held[pad] = L;
    loop();
    paused = 1;
    pads_file_options_opened(1);
    loop();
    expect(press(pad, UI_KEY_DOWN), test, "opener navigates immediately");
    expect(!press(!pad, UI_KEY_OK), test, "other pad cannot accidentally confirm");
    links.held[pad] = 0;
    now += PAD_QUIET_MS;
    loop();
    expect(press(!pad, UI_KEY_UP), test, "other pad can join after settling");
  }
}

int main(void) {
  test_use();
  test_lone_pad_in_snake();
  test_disconnect_while_the_other_plays();
  test_buttons_of_both();
  test_turns();
  test_logo_opener();
  test_options_opener();
  if (failures) {
    printf("pads_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("pads_test: all passed\n");
  return 0;
}

static void test_use(void) {
  const char *test = "a press counts as use";
  start(PLACE_FILE_GAME);
  pads_newly_pressed();
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    links.held[pad] = A;
    expect(pads_newly_pressed(), test, "of each pad");
    expect(!pads_newly_pressed(), test, "a hold counts once");
    links.held[!pad] = L;
    expect(pads_newly_pressed(), test, "also while the other pad holds a button");
    links.held[0] = links.held[1] = 0;
    expect(!pads_newly_pressed(), test, "a release does not");
  }
}

static void test_lone_pad_in_snake(void) {
  const char *test = "one pad in Snake";
  start(PLACE_SNAKE);
  connect(1, 0);
  for (int round = 0; round < 3; round++) {
    expect(press(0, UI_KEY_OK) && paused, test, "A pauses");
    expect(press(0, UI_KEY_OK) && !paused, test, "the next A resumes");
  }
}

static void test_disconnect_while_the_other_plays(void) {
  const char *test = "a pad disconnects";
  start(PLACE_RACER);
  expect(press(0, UI_KEY_UP), test, "pad 1 plays");
  links.connected[0] = 0;
  expect(press(1, UI_KEY_OK) == 0, test, "pad 2 has no part in the game yet");
  expect(interrupts == 1 && paused, test, "the game pauses");
  expect(!press(1, UI_KEY_OK) && paused, test, "a tap of the other pad leaves the menu open");
  now += PAD_QUIET_MS;
  loop();
  expect(press(1, UI_KEY_OK) && !paused, test, "after a rest it resumes");
}

static void test_buttons_of_both(void) {
  const char *test = "buttons in a file game";
  start(PLACE_FILE_GAME);
  now += PAD_SETTLE_MS;
  links.held[0] = A;
  links.held[1] = L;
  loop();
  expect(pads_game_buttons(1) == A && pads_game_buttons(2) == L, test, "each has its player");
  expect(!press(0, UI_KEY_BACK), test, "B is no key there");
  expect(press(1, UI_KEY_MENU) && paused, test, "Home of pad 2 pauses");
  expect(pads_take_release(1, UI_KEY_MENU) && !pads_take_release(0, UI_KEY_BACK), test,
    "a release counts when its press counted");
}

static void test_turns(void) {
  const char *test = "turns in Mini golf";
  start(PLACE_GOLF_FOR_TWO);
  expect(two_pads && pads_player(0) == 1 && pads_player(1) == 2, test, "each pad has its player");
  for (player_to_play = 1; player_to_play <= PAD_PLAYERS; player_to_play++) {
    const int own = player_to_play - 1;
    expect(press(own, UI_KEY_OK) && !press(!own, UI_KEY_OK), test, "one pad plays");
    expect(press(!own, UI_KEY_MENU) && paused, test, "the other can pause");
    expect(!press(own, UI_KEY_OK) && press(!own, UI_KEY_OK) && !paused, test, "and resume");
  }
  player_to_play = 2;
  connect(1, 0);
  expect(paused && !two_pads && !pads_player(0), test, "a lost pad pauses");
  loop();
  now += PAD_QUIET_MS;
  loop();
  expect(press(0, UI_KEY_OK) && press(0, UI_KEY_OK), test, "the pad that stays plays both balls");
  player_to_play = 0;
}

static void start(enum place next) {
  place = PLACE_MENU;
  paused = 0;
  interrupts = 0;
  links = (struct pad_links){.connected = {1, 1}, .saved_number = {1, 2}};
  loop();
  place = next;
  loop();
}

static void loop(void) {
  now += LOOP_MS;
  pads_poll();
}

static void connect(int pad, int connected) {
  links.connected[pad] = connected;
  loop();
}

static int press(int pad, enum ui_key key) {
  const int taken = pads_take_press(pad, key);
  const int resumes = taken && paused && key == UI_KEY_OK;
  const int pauses = taken && !paused && (key == UI_KEY_MENU || (key == UI_KEY_OK &&
    ui_game_ok_pauses()));
  if (pauses) now += SLOW_PAUSE_MS;
  paused = pauses || (paused && !resumes);
  loop();
  return taken;
}

int64_t monotonic_ms(void) {
  return now;
}

void bluetooth_pad_links(struct pad_links *out) {
  *out = links;
}

int ui_game_playing(void) {
  return place != PLACE_MENU;
}

int ui_game_file_showing(void) {
  return place == PLACE_FILE_GAME && !paused;
}

int ui_game_built_in_showing(void) {
  return place != PLACE_MENU && place != PLACE_FILE_GAME && !paused;
}

int ui_game_paused(void) {
  return paused;
}

int ui_game_ok_pauses(void) {
  return place == PLACE_SNAKE && !paused;
}

int ui_game_for_two(void) {
  return place == PLACE_GOLF_FOR_TWO;
}

int ui_game_player_to_play(void) {
  return player_to_play;
}

void ui_games_note_pads(int both) {
  two_pads = both;
}

void ui_game_interrupt(void) {
  interrupts++;
  paused = 1;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
