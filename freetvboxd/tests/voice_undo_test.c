#include <stdio.h>
#include <string.h>
#include "voice_undo.h"

#define COUNT(list) ((int)(sizeof list / sizeof *list))

enum change {
  NO_CHANGE,
  LATE_PLAYER,
  VOLUME_ELSEWHERE,
  PAUSE_ELSEWHERE,
  OTHER_THING_PLAYS,
  CHANNEL_ELSEWHERE,
  SUBTITLES_ELSEWHERE,
  FAVOURITES_ELSEWHERE,
  PICTURE_ELSEWHERE,
  PIN_PAGE,
  GAME_ENDS,
  CHANGES,
};

struct undo_case {
  const char *name;
  enum voice_action action;
  enum voice_undo undo;
  unsigned closes;
};

static const struct undo_case cases[] = {
  {"volume up", VOICE_ACTION_VOLUME_UP, VOICE_UNDO_OTHER_WAY, 1u << VOLUME_ELSEWHERE},
  {"volume down", VOICE_ACTION_VOLUME_DOWN, VOICE_UNDO_OTHER_WAY, 1u << VOLUME_ELSEWHERE},
  {"mute", VOICE_ACTION_MUTE, VOICE_UNDO_OTHER_WAY, 1u << VOLUME_ELSEWHERE},
  {"pause", VOICE_ACTION_PAUSE, VOICE_UNDO_OTHER_WAY,
    1u << PAUSE_ELSEWHERE | 1u << OTHER_THING_PLAYS | 1u << CHANNEL_ELSEWHERE},
  {"play", VOICE_ACTION_PLAY, VOICE_UNDO_OTHER_WAY,
    1u << PAUSE_ELSEWHERE | 1u << OTHER_THING_PLAYS | 1u << CHANNEL_ELSEWHERE},
  {"subtitles on", VOICE_ACTION_SUBTITLES_ON, VOICE_UNDO_VALUE_BEFORE, 1u << SUBTITLES_ELSEWHERE},
  {"subtitles off", VOICE_ACTION_SUBTITLES_OFF, VOICE_UNDO_VALUE_BEFORE,
    1u << SUBTITLES_ELSEWHERE},
  {"favourites only", VOICE_ACTION_FAVOURITES_ONLY, VOICE_UNDO_VALUE_BEFORE,
    1u << FAVOURITES_ELSEWHERE},
  {"all channels", VOICE_ACTION_ALL_CHANNELS, VOICE_UNDO_VALUE_BEFORE,
    1u << FAVOURITES_ELSEWHERE},
  {"channel", VOICE_ACTION_NONE, VOICE_UNDO_CHANNEL_BEFORE,
    1u << CHANNEL_ELSEWHERE | 1u << PICTURE_ELSEWHERE | 1u << PIN_PAGE},
  {"channel up", VOICE_ACTION_CHANNEL_UP, VOICE_UNDO_CHANNEL_BEFORE,
    1u << CHANNEL_ELSEWHERE | 1u << PICTURE_ELSEWHERE | 1u << PIN_PAGE},
  {"page", VOICE_ACTION_NONE, VOICE_UNDO_PICTURE_AGAIN,
    1u << CHANNEL_ELSEWHERE | 1u << PICTURE_ELSEWHERE | 1u << PIN_PAGE},
  {"game", VOICE_ACTION_NONE, VOICE_UNDO_LEAVE_GAME, 1u << GAME_ENDS},
};

static int failures;

static void test_each_change(void);
static void test_mixed_orders(void);
static void test_nothing_changed(void);
static void test_no_way_back(void);
static struct voice_state before_of(const struct undo_case *test);
static struct voice_state do_it(const struct undo_case *test, struct voice_state state);
static struct voice_state change_elsewhere(struct voice_state state, enum change change);
static void expect(int passed, const char *name, const char *what, int number);

int main(void) {
  test_each_change();
  test_mixed_orders();
  test_nothing_changed();
  test_no_way_back();
  printf("voice_undo_test: %s\n", failures ? "failed" : "all passed");
  return failures != 0;
}

static void test_each_change(void) {
  for (int i = 0; i < COUNT(cases); i++) {
    const struct undo_case *test = &cases[i];
    struct voice_undo_note note = {test->action, test->undo, before_of(test), {0}};
    note.written = do_it(test, note.before);
    expect(voice_undo_possible(&note), test->name, "has an undo", 0);
    for (int change = NO_CHANGE; change < CHANGES; change++) {
      const struct voice_state now = change_elsewhere(note.written, (enum change)change);
      const int closes = (test->closes >> change) & 1;
      expect(voice_undo_holds(&note, &now) == !closes, test->name, "after a change elsewhere",
        change);
    }
  }
}

static void test_mixed_orders(void) {
  for (int first = 0; first < COUNT(cases); first++) {
    for (int second = 0; second < COUNT(cases); second++) {
      struct voice_state state = do_it(&cases[first], before_of(&cases[first]));
      struct voice_undo_note note = {cases[second].action, cases[second].undo, state, {0}};
      note.written = do_it(&cases[second], state);
      if (!voice_undo_possible(&note)) continue;
      expect(voice_undo_holds(&note, &note.written), cases[second].name, "holds after", first);
      const int changed = memcmp(&note.before, &note.written, sizeof note.before) != 0;
      expect(changed, cases[second].name, "has something to undo after", first);
    }
  }
}

static void test_nothing_changed(void) {
  for (int i = 0; i < COUNT(cases); i++) {
    const struct voice_state state = before_of(&cases[i]);
    const struct voice_undo_note note = {cases[i].action, cases[i].undo, state, state};
    expect(!voice_undo_possible(&note), cases[i].name, "no undo when nothing changed", 0);
  }
}

static void test_no_way_back(void) {
  struct voice_undo_note note = {VOICE_ACTION_NONE, VOICE_UNDO_CHANNEL_BEFORE,
    {.channel = -1}, {.channel = 10, .full_screen = 1}};
  expect(!voice_undo_possible(&note), "channel", "no channel before", 0);
  note.before.channel = 2;
  note.written.asks_pin = 1;
  expect(!voice_undo_possible(&note), "channel", "a PIN page came", 0);
  note = (struct voice_undo_note){VOICE_ACTION_NONE, VOICE_UNDO_PICTURE_AGAIN,
    {.channel = 2}, {.channel = 2}};
  expect(!voice_undo_possible(&note), "page", "opened from the menu", 0);
  note.before.full_screen = 1;
  note.written.channel = -1;
  expect(!voice_undo_possible(&note), "page", "the picture stopped", 0);
  note = (struct voice_undo_note){VOICE_ACTION_PAUSE, VOICE_UNDO_OTHER_WAY, {.paused = 0},
    {.paused = 1}};
  expect(!voice_undo_possible(&note), "pause", "nothing plays", 0);
  static const enum voice_undo none[] = {VOICE_UNDO_MISSING, VOICE_UNDO_ASKS_FIRST,
    VOICE_UNDO_NO_PANEL};
  for (int i = 0; i < COUNT(none); i++) {
    note = (struct voice_undo_note){VOICE_ACTION_BACK, none[i], {.channel = 2},
      {.channel = 10, .volume_presses = 1, .game = 1}};
    expect(!voice_undo_possible(&note), "back, stop and the like", "no undo", i);
  }
}

static struct voice_state before_of(const struct undo_case *test) {
  struct voice_state state = {.channel = 2, .full_screen = 1, .playing = "1 2 ", .subtitles = 0};
  if (test->action == VOICE_ACTION_PLAY) state.paused = 1;
  if (test->action == VOICE_ACTION_SUBTITLES_OFF) state.subtitles = 1;
  if (test->action == VOICE_ACTION_ALL_CHANNELS) state.favourites_only = 1;
  return state;
}

static struct voice_state do_it(const struct undo_case *test, struct voice_state state) {
  if (test->action == VOICE_ACTION_VOLUME_UP || test->action == VOICE_ACTION_VOLUME_DOWN ||
    test->action == VOICE_ACTION_MUTE) state.volume_presses++;
  if (test->action == VOICE_ACTION_PAUSE) state.paused = 1;
  if (test->action == VOICE_ACTION_PLAY) state.paused = 0;
  const int asks = test->action == VOICE_ACTION_PAUSE || test->action == VOICE_ACTION_PLAY;
  if (asks) state.playback_asks++;
  if (test->action == VOICE_ACTION_SUBTITLES_ON) state.subtitles = 1;
  if (test->action == VOICE_ACTION_SUBTITLES_OFF) state.subtitles = 0;
  if (test->action == VOICE_ACTION_FAVOURITES_ONLY) state.favourites_only = 1;
  if (test->action == VOICE_ACTION_ALL_CHANNELS) state.favourites_only = 0;
  if (test->undo == VOICE_UNDO_CHANNEL_BEFORE) {
    state.channel += 1;
    state.full_screen = 1;
    snprintf(state.playing, sizeof state.playing, "1 %d ", state.channel);
  }
  if (test->undo == VOICE_UNDO_PICTURE_AGAIN) state.full_screen = 0;
  if (test->undo == VOICE_UNDO_LEAVE_GAME) {
    state.game = 1;
    state.channel = -1;
    state.full_screen = 0;
    state.playing[0] = 0;
  }
  return state;
}

static struct voice_state change_elsewhere(struct voice_state state, enum change change) {
  if (change == VOLUME_ELSEWHERE) state.volume_presses++;
  if (change == LATE_PLAYER) state.paused = !state.paused;
  if (change == PAUSE_ELSEWHERE) state.playback_asks++;
  if (change == SUBTITLES_ELSEWHERE) state.subtitles = !state.subtitles;
  if (change == FAVOURITES_ELSEWHERE) state.favourites_only = !state.favourites_only;
  if (change == PICTURE_ELSEWHERE) state.full_screen = !state.full_screen;
  if (change == PIN_PAGE) state.asks_pin = 1;
  if (change == GAME_ENDS) state.game = 0;
  if (change == OTHER_THING_PLAYS) snprintf(state.playing, sizeof state.playing, "3 0 abc");
  if (change == CHANNEL_ELSEWHERE) {
    state.channel = 77;
    snprintf(state.playing, sizeof state.playing, "1 77 ");
  }
  return state;
}

static void expect(int passed, const char *name, const char *what, int number) {
  if (passed) return;
  printf("FAIL voice undo: %s: %s (%d)\n", name, what, number);
  failures++;
}
