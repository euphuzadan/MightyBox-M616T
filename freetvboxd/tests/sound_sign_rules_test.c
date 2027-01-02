#include <stdio.h>
#include <string.h>
#include "ui_sound_sign_rules.h"

#define TURN_MS 100
#define LIVE UI_SOUND_SIGN_LIVE
#define MENU UI_SOUND_SIGN_MENU
#define NOWHERE UI_SOUND_SIGN_NOWHERE
#define HIDDEN UI_SOUND_SIGN_HIDDEN
#define WHOLE UI_SOUND_SIGN_WHOLE
#define ICON UI_SOUND_SIGN_ICON
#define PATHS (sizeof paths / sizeof paths[0])

static const enum ui_sound_path paths[] = {UI_SOUND_PATH_STARTING, UI_SOUND_PATH_BOX_VOLUME,
  UI_SOUND_PATH_BITSTREAM};
static int failures;
static uint32_t now_ms;
static struct ui_sound_sign sign;
static struct ui_box_sound sound;
static enum ui_sound_sign_place place;

static void test_live_tv(void);
static void test_menu(void);
static void test_mute_twice(void);
static void test_level_zero(void);
static void test_game_between(void);
static void test_muted_on_each_path(void);
static void test_muted_over_path_changes(void);
static void test_muted_in_each_place(void);
static void test_level_zero_on_each_path(void);
static void test_level_zero_between_dolby_channels(void);
static void test_muted_then_level_zero(void);
static void test_level_zero_then_muted(void);
static void test_sound_back_while_hidden(void);
static void test_clock_that_wraps(void);
static void test_room_beside_a_title(void);
static int measured_again(struct ui_sound_sign_width *width, int whole);
static void begin(uint32_t at_ms);
static enum ui_sound_sign_look after(int ms);
static void expect(int condition, const char *name);

int main(void) {
  test_live_tv();
  test_menu();
  test_mute_twice();
  test_level_zero();
  test_game_between();
  test_muted_on_each_path();
  test_muted_over_path_changes();
  test_muted_in_each_place();
  test_level_zero_on_each_path();
  test_level_zero_between_dolby_channels();
  test_muted_then_level_zero();
  test_level_zero_then_muted();
  test_sound_back_while_hidden();
  test_clock_that_wraps();
  test_room_beside_a_title();
  if (failures) return 1;
  printf("sound_sign_rules_test: all passed\n");
  return 0;
}

static void test_live_tv(void) {
  begin(0);
  expect(after(5000) == HIDDEN, "live: no sign while the sound is on");
  sound.muted = 1;
  expect(after(400) == HIDDEN, "live: no sign in the first half second");
  expect(after(200) == WHOLE, "live: then the whole sign");
  expect(after(9500) == WHOLE, "live: the whole sign for 10 seconds");
  expect(after(1000) == ICON, "live: then the icon");
  expect(after(3600000) == ICON, "live: the icon stays until the sound is back");
  sound.muted = 0;
  expect(after(TURN_MS) == HIDDEN, "live: gone at once with the sound");
}

static void test_menu(void) {
  begin(0);
  place = MENU;
  sound.muted = 1;
  expect(after(60000) == WHOLE, "menu: the whole sign for as long as the menu is open");
  place = LIVE;
  expect(after(TURN_MS) == ICON, "menu: back on live TV the icon");
  place = MENU;
  expect(after(TURN_MS) == WHOLE, "menu: the whole sign again");
  place = LIVE;
  expect(after(TURN_MS) == ICON, "menu: and the icon again");
}

static void test_mute_twice(void) {
  begin(0);
  for (int time = 0; time < 2; time++) {
    sound.muted = 1;
    expect(after(1000) == WHOLE, "twice: each new mute shows the whole sign");
    expect(after(10000) == ICON, "twice: each mute ends at the icon");
    sound.muted = 0;
    expect(after(TURN_MS) == HIDDEN, "twice: each end takes the sign away");
  }
}

static void test_level_zero(void) {
  begin(0);
  sound.level = 0;
  expect(after(1000) == WHOLE, "zero: level 0 has the sign");
  expect(!strcmp(ui_sound_sign_words(&sound), "Volume 0"), "zero: it says Volume 0");
  expect(after(10000) == ICON, "zero: the icon after 10 seconds");
  sound.muted = 1;
  expect(after(TURN_MS) == WHOLE, "zero: Mute at 0 shows the new words");
  expect(!strcmp(ui_sound_sign_words(&sound), "Muted"), "zero: they say Muted");
  sound.muted = 0;
  expect(after(TURN_MS) == WHOLE, "zero: and back to Volume 0");
  sound.level = 5;
  expect(after(TURN_MS) == HIDDEN, "zero: level 5 has no sign");
}

static void test_game_between(void) {
  begin(0);
  sound.muted = 1;
  place = NOWHERE;
  expect(after(60000) == HIDDEN, "game: no sign in a game");
  place = MENU;
  expect(after(TURN_MS) == WHOLE, "game: a mute of the game shows in the menu");
  place = LIVE;
  expect(after(TURN_MS) == WHOLE, "game: and whole on live TV, 10 seconds from the first sight");
  place = NOWHERE;
  expect(after(20000) == HIDDEN, "game: gone in the next game");
  place = LIVE;
  expect(after(TURN_MS) == ICON, "game: a sign seen before is the icon");
}

static void test_muted_on_each_path(void) {
  for (size_t at = 0; at < PATHS; at++) {
    for (int level = 0; level <= 70; level += 70) {
      begin(0);
      sound.path = paths[at];
      sound.level = level;
      sound.muted = 1;
      expect(after(400) == HIDDEN, "muted: no sign in the first half second on each path");
      expect(after(200) == WHOLE, "muted: the sign on each path");
      expect(!strcmp(ui_sound_sign_words(&sound), "Muted"), "muted: it says Muted on each path");
      expect(after(10000) == ICON, "muted: the icon after 10 seconds on each path");
      sound.muted = 0;
      sound.level = 70;
      expect(after(TURN_MS) == HIDDEN, "muted: gone at once with the sound on each path");
    }
  }
}

static void test_muted_over_path_changes(void) {
  for (size_t from = 0; from < PATHS; from++) {
    for (size_t to = 0; to < PATHS; to++) {
      begin(0);
      sound.muted = 1;
      sound.path = paths[from];
      expect(after(5000) == WHOLE, "muted change: whole before it");
      sound.path = paths[to];
      expect(after(0) == WHOLE, "muted change: no gap at it");
      expect(after(4000) == WHOLE, "muted change: the 10 seconds go on");
      expect(after(2000) == ICON, "muted change: and do not start again");
      sound.path = paths[from];
      expect(after(0) == ICON, "muted change: the icon stays on the way back");
    }
  }
}

static void test_muted_in_each_place(void) {
  for (size_t at = 0; at < PATHS; at++) {
    begin(0);
    sound.path = paths[at];
    sound.muted = 1;
    place = NOWHERE;
    expect(after(5000) == HIDDEN, "muted place: none in a game or the kids menu");
    place = MENU;
    expect(after(60000) == WHOLE, "muted place: whole in the menu");
    place = LIVE;
    expect(after(TURN_MS) == ICON, "muted place: the icon back on live TV");
  }
}

static void test_level_zero_on_each_path(void) {
  begin(0);
  sound.level = 0;
  sound.path = UI_SOUND_PATH_BITSTREAM;
  expect(after(60000) == HIDDEN, "zero path: none while a Dolby bitstream plays");
  sound.path = UI_SOUND_PATH_STARTING;
  expect(after(60000) == HIDDEN, "zero path: none while a channel starts");
  sound.path = UI_SOUND_PATH_BOX_VOLUME;
  expect(after(1000) == WHOLE, "zero path: a stereo channel after it has the sign");
  sound.path = UI_SOUND_PATH_STARTING;
  expect(after(3000) == WHOLE, "zero path: it stays between two stereo channels");
  sound.path = UI_SOUND_PATH_BITSTREAM;
  expect(after(0) == HIDDEN, "zero path: gone on the next Dolby channel");
}

static void test_level_zero_between_dolby_channels(void) {
  begin(0);
  sound.level = 0;
  sound.path = UI_SOUND_PATH_BITSTREAM;
  after(5000);
  for (int change = 0; change < 2; change++) {
    sound.path = UI_SOUND_PATH_STARTING;
    expect(after(3000) == HIDDEN, "zero change: no flash between two Dolby channels");
    sound.path = UI_SOUND_PATH_BOX_VOLUME;
    expect(after(300) == HIDDEN, "zero change: no flash before the bitstream starts");
    sound.path = UI_SOUND_PATH_BITSTREAM;
    expect(after(1000) == HIDDEN, "zero change: none on the second Dolby channel");
  }
}

static void test_muted_then_level_zero(void) {
  for (size_t at = 0; at < PATHS; at++) {
    const int level_works = paths[at] == UI_SOUND_PATH_BOX_VOLUME;
    begin(0);
    sound.path = paths[at];
    sound.muted = 1;
    after(11000);
    sound.muted = 0;
    sound.level = 0;
    expect(after(0) == (level_works ? WHOLE : HIDDEN),
      "muted to zero: Volume 0 at once only where the level works");
    expect(after(5000) == (level_works ? WHOLE : HIDDEN),
      "muted to zero: and no later sign elsewhere");
    sound.path = UI_SOUND_PATH_BOX_VOLUME;
    expect(after(600) == WHOLE, "muted to zero: whole on a stereo channel");
  }
}

static void test_level_zero_then_muted(void) {
  for (size_t at = 0; at < PATHS; at++) {
    const int had_sign = paths[at] == UI_SOUND_PATH_BOX_VOLUME;
    begin(0);
    sound.path = paths[at];
    sound.level = 0;
    after(11000);
    sound.muted = 1;
    expect(after(0) == (had_sign ? WHOLE : HIDDEN),
      "zero to muted: at once only if Volume 0 was there");
    expect(after(600) == WHOLE, "zero to muted: whole on each path");
  }
}

static void test_sound_back_while_hidden(void) {
  begin(0);
  sound.muted = 1;
  after(20000);
  place = NOWHERE;
  after(1000);
  sound.muted = 0;
  after(1000);
  place = LIVE;
  expect(after(1000) == HIDDEN, "hidden: no sign when the sound came back in between");
  sound.muted = 1;
  expect(after(1000) == WHOLE, "hidden: the next mute is a new one");
}

static void test_clock_that_wraps(void) {
  begin(UINT32_MAX - 5000);
  sound.muted = 1;
  expect(after(1000) == WHOLE, "wrap: the whole sign before the clock starts again");
  expect(after(8000) == WHOLE, "wrap: still whole after it");
  expect(after(3000) == ICON, "wrap: the icon after 10 seconds");
}

static void test_room_beside_a_title(void) {
  struct ui_sound_sign_width width = {0};
  begin(0);
  sound.muted = 1;
  sound.hint = UI_SOUND_HINT_VOICE;
  expect(measured_again(&width, 300), "room: the first sign is measured");
  for (int loop = 0; loop < 100; loop++) {
    const int room = loop % 2 ? 299 : 300;
    expect(!measured_again(&width, 300), "room: the same sign is not measured again");
    expect(ui_sound_sign_look_in(&width, room) == (loop % 2 ? ICON : WHOLE),
      "room: the icon only when the whole sign does not fit");
  }
  sound.hint = UI_SOUND_HINT_WEB_APP;
  expect(measured_again(&width, 360), "room: another hint is measured");
  expect(ui_sound_sign_look_in(&width, 300) == ICON, "room: with its own width");
  sound.muted = 0;
  sound.level = 0;
  expect(measured_again(&width, 380), "room: other words are measured");
  expect(!measured_again(&width, 380), "room: once");
  sound.muted = 1;
  expect(measured_again(&width, 360), "room: Muted after Volume 0 is measured");
}

static int measured_again(struct ui_sound_sign_width *width, int whole) {
  if (ui_sound_sign_width_known(width, &sound)) return 0;
  ui_sound_sign_note_width(width, &sound, whole);
  return 1;
}

static void begin(uint32_t at_ms) {
  now_ms = at_ms;
  sign = (struct ui_sound_sign){0};
  sound = (struct ui_box_sound){.level = 70};
  place = LIVE;
}

static enum ui_sound_sign_look after(int ms) {
  enum ui_sound_sign_look look = ui_sound_sign_step(&sign, &sound, place, now_ms);
  for (int passed = 0; passed < ms; passed += TURN_MS) {
    now_ms += TURN_MS;
    look = ui_sound_sign_step(&sign, &sound, place, now_ms);
  }
  return look;
}

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}
