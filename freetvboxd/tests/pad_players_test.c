#include <stdio.h>
#include <string.h>
#include "pad_players.h"

#define A 0x2u
#define RIGHT 0x20000u
#define STEP_MS 20
#define WALKS 4000
#define WALK_STEPS 40
#define SLOW_PAUSE_MS 2000
#define BLUETOOTH_RESTART_MS 6000

enum scene {
  MENU, FILE_GAME, FILE_PAUSED, BUILT_IN, BUILT_IN_PAUSED, SNAKE, INTRO, FIRST_TO_PLAY,
  SECOND_TO_PLAY, BOTH_PLAY, FOR_TWO_PAUSED, ROUND_OVER,
};

static const struct pad_scene scenes[] = {
  [MENU] = {.game_open = 0},
  [FILE_GAME] = {.game_open = 1, .file_showing = 1},
  [FILE_PAUSED] = {.game_open = 1, .paused = 1},
  [BUILT_IN] = {.game_open = 1, .built_in_showing = 1},
  [BUILT_IN_PAUSED] = {.game_open = 1, .paused = 1},
  [SNAKE] = {.game_open = 1, .built_in_showing = 1, .ok_pauses = 1},
  [INTRO] = {.game_open = 1},
  [FIRST_TO_PLAY] = {.game_open = 1, .built_in_showing = 1, .built_in_for_two = 1,
    .player_to_play = 1},
  [SECOND_TO_PLAY] = {.game_open = 1, .built_in_showing = 1, .built_in_for_two = 1,
    .player_to_play = 2},
  [BOTH_PLAY] = {.game_open = 1, .built_in_showing = 1, .built_in_for_two = 1},
  [FOR_TWO_PAUSED] = {.game_open = 1, .paused = 1, .built_in_for_two = 1, .player_to_play = 1},
  [ROUND_OVER] = {.game_open = 1, .built_in_for_two = 1},
};

#define ROUND_SCENES (sizeof round_scenes / sizeof round_scenes[0])
static const enum scene round_scenes[] = {FIRST_TO_PLAY, SECOND_TO_PLAY, BOTH_PLAY};

static int failures;
static struct pad_players players;
static struct pad_links links;
static enum scene scene;
static int64_t now;
static uint32_t random_state = 31122026;

static void test_menu_numbers(void);
static void test_numbers_in_a_game(void);
static void test_built_in_games(void);
static void test_built_in_turns(void);
static void test_built_in_turns_and_a_lost_pad(void);
static void test_random_turns(void);
static void test_pause_by_the_pad_that_waits(void);
static void test_bluetooth_restart_in_a_round(void);
static void test_one_pad_after_a_restart(void);
static void test_pads_lost_in_each_phase(void);
static void test_end_card_for_two(void);
static void test_new_pad_in_a_round(void);
static void test_swap_with_a_held_button(void);
static void test_buttons_held_from_a_menu(void);
static void test_pause_at_a_disconnect(void);
static void test_menu_guard(void);
static void test_ok_that_pauses(void);
static void test_slow_pause(void);
static void test_releases(void);
static void test_random_walks(void);
static void begin(void);
static void begin_round(enum scene phase);
static int go(enum scene next);
static int connect(int pad, int connected);
static int lose_both(void);
static int hold(int pad, uint32_t buttons);
static int pass(int ms);
static int press(int pad, enum ui_key key);
static int player_of(int pad);
static uint32_t next_random(uint32_t limit);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_menu_numbers();
  test_numbers_in_a_game();
  test_built_in_games();
  test_built_in_turns();
  test_built_in_turns_and_a_lost_pad();
  test_bluetooth_restart_in_a_round();
  test_one_pad_after_a_restart();
  test_pads_lost_in_each_phase();
  test_end_card_for_two();
  test_new_pad_in_a_round();
  test_swap_with_a_held_button();
  test_buttons_held_from_a_menu();
  test_pause_at_a_disconnect();
  test_menu_guard();
  test_ok_that_pauses();
  test_slow_pause();
  test_releases();
  test_random_walks();
  test_random_turns();
  test_pause_by_the_pad_that_waits();
  if (failures) {
    printf("pad_players_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("pad_players_test: all passed\n");
  return 0;
}

static void test_menu_numbers(void) {
  const char *test = "numbers in the menus";
  begin();
  connect(1, 1);
  expect(player_of(1) == 1, test, "a pad on its own is Player 1");
  connect(0, 1);
  expect(player_of(0) == 1 && player_of(1) == 2, test, "two pads have their saved numbers");
  links.saved_number[0] = 2;
  links.saved_number[1] = 1;
  pass(STEP_MS);
  expect(player_of(0) == 2 && player_of(1) == 1, test, "a swap counts at once");
  connect(1, 0);
  expect(player_of(0) == 1, test, "the one that stays is Player 1");
}

static void test_numbers_in_a_game(void) {
  const char *test = "numbers in a game";
  begin();
  go(FILE_GAME);
  connect(1, 1);
  expect(player_of(1) == 1, test, "a game that opened with the remote only: Player 1");
  begin();
  connect(0, 1);
  go(FILE_GAME);
  connect(0, 0);
  connect(1, 1);
  expect(player_of(1) == 1, test, "the first pad is off, so the second is Player 1");
  connect(0, 1);
  expect(player_of(0) == 2 && player_of(1) == 1, test, "the first pad gets the other number");
  begin();
  connect(0, 1);
  connect(1, 1);
  go(FILE_GAME);
  connect(0, 0);
  connect(1, 0);
  connect(1, 1);
  expect(player_of(1) == 2, test, "a pad of a game for two gets its number back");
  connect(0, 1);
  expect(player_of(0) == 1 && player_of(1) == 2, test, "also the other one");
  begin();
  connect(1, 1);
  go(FILE_GAME);
  connect(1, 0);
  links.connected[0] = 1;
  connect(1, 1);
  expect(player_of(1) == 1 && player_of(0) == 2, test,
    "a pad that returns has its number before a new pad gets one");
  begin();
  connect(1, 1);
  go(FILE_GAME);
  connect(0, 1);
  expect(player_of(1) == 1 && player_of(0) == 2, test, "a child on pad 2 stays Player 1");
  go(MENU);
  expect(player_of(0) == 1 && player_of(1) == 2, test, "saved numbers are back after the game");
}

static void test_built_in_games(void) {
  const char *test = "built-in game";
  begin();
  connect(0, 1);
  connect(1, 1);
  go(BUILT_IN);
  expect(press(0, UI_KEY_UP) && !press(1, UI_KEY_UP), test, "only Player 1 plays");
  expect(!press(1, UI_KEY_OK) && !press(1, UI_KEY_BACK), test, "pad 2 has no OK and no Back");
  expect(press(1, UI_KEY_MENU), test, "Home on pad 2 pauses");
  go(BUILT_IN_PAUSED);
  expect(press(1, UI_KEY_DOWN) && press(1, UI_KEY_OK), test, "and pad 2 works on that menu");
  begin();
  connect(0, 1);
  connect(1, 1);
  go(BUILT_IN);
  connect(0, 0);
  expect(player_of(1) == 2 && press(1, UI_KEY_UP), test, "a pad on its own always plays");
  begin();
  connect(0, 1);
  connect(1, 1);
  go(INTRO);
  expect(press(1, UI_KEY_OK), test, "both work on the intro screen");
}

static void test_built_in_turns(void) {
  const char *test = "built-in game for two";
  begin();
  connect(0, 1);
  connect(1, 1);
  expect(pad_players_both(&players) && pad_players_number(&players, 0) == 1 &&
    pad_players_number(&players, 1) == 2, test, "each pad has its player on the cards");
  go(FIRST_TO_PLAY);
  expect(press(0, UI_KEY_LEFT) && press(0, UI_KEY_OK), test, "Player 1 aims and hits");
  expect(!press(1, UI_KEY_LEFT) && !press(1, UI_KEY_OK) && !press(1, UI_KEY_UP), test,
    "the wrong pad does nothing");
  expect(press(1, UI_KEY_BACK) && press(1, UI_KEY_MENU), test, "Back and Home pause on both pads");
  go(SECOND_TO_PLAY);
  expect(press(1, UI_KEY_LEFT) && press(1, UI_KEY_OK), test, "then Player 2 aims and hits");
  expect(!press(0, UI_KEY_LEFT) && !press(0, UI_KEY_OK), test, "and Player 1's pad does nothing");
  go(FIRST_TO_PLAY);
  expect(press(0, UI_KEY_RIGHT), test, "Player 1 holds an arrow");
  go(SECOND_TO_PLAY);
  expect(!pad_players_take_release(&players, 0, UI_KEY_RIGHT), test,
    "its release does not stop the aim of Player 2");
  go(BOTH_PLAY);
  expect(press(0, UI_KEY_OK) && press(1, UI_KEY_OK), test, "both close the scorecard");
}

static void test_built_in_turns_and_a_lost_pad(void) {
  const char *test = "lost pad in a game for two";
  begin();
  connect(0, 1);
  connect(1, 1);
  go(FIRST_TO_PLAY);
  expect(connect(1, 0), test, "the game pauses, also when that pad did not play yet");
  go(FOR_TWO_PAUSED);
  pass(PAD_QUIET_MS);
  expect(press(0, UI_KEY_OK), test, "the other pad resumes");
  go(SECOND_TO_PLAY);
  expect(!pad_players_number(&players, 0) && press(0, UI_KEY_LEFT) && press(0, UI_KEY_OK), test,
    "a pad on its own plays both balls");
  connect(1, 1);
  expect(player_of(1) == 2 && !press(0, UI_KEY_OK) && press(1, UI_KEY_OK), test,
    "the pad that comes back plays its own ball again");
  begin();
  connect(1, 1);
  go(FIRST_TO_PLAY);
  expect(press(1, UI_KEY_OK), test, "one pad from the start plays the first ball");
  go(SECOND_TO_PLAY);
  expect(press(1, UI_KEY_OK), test, "and the second");
}

static void test_random_turns(void) {
  const char *test = "random turns";
  int wrong = 0;
  for (int walk = 0; walk < WALKS; walk++) {
    begin();
    for (int step = 0; step < WALK_STEPS; step++) {
      const uint32_t action = next_random(3);
      if (action < 2) connect((int)action, !links.connected[action]);
      if (action == 2) go((enum scene)(FIRST_TO_PLAY + (int)next_random(3)));
      if (scene < FIRST_TO_PLAY) continue;
      const int first = links.connected[0] && press(0, UI_KEY_OK);
      const int second = links.connected[1] && press(1, UI_KEY_OK);
      const int pads_connected = links.connected[0] + links.connected[1];
      const int wanted = scene == BOTH_PLAY ? pads_connected : pads_connected > 0;
      wrong += first + second != wanted;
      if (pads_connected < 2 || scene == BOTH_PLAY) continue;
      wrong += player_of(first ? 0 : 1) != scenes[scene].player_to_play;
    }
  }
  expect(!wrong, test, "in each turn one pad plays, and it is the pad of that player");
}

static void test_pause_by_the_pad_that_waits(void) {
  const char *test = "pause by the pad that waits for its turn";
  static const enum ui_key keys[] = {UI_KEY_MENU, UI_KEY_BACK};
  for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
    begin();
    connect(0, 1);
    connect(1, 1);
    go(FIRST_TO_PLAY);
    expect(press(1, keys[i]), test, "it pauses");
    now += SLOW_PAUSE_MS;
    go(FOR_TWO_PAUSED);
    expect(!press(0, UI_KEY_OK), test, "a hit of the other pad leaves the menu open");
    expect(press(1, UI_KEY_OK), test, "it resumes at once");
    go(FIRST_TO_PLAY);
    expect(!press(1, UI_KEY_OK) && press(0, UI_KEY_OK), test, "and the turn is as before");
  }
}

static void test_bluetooth_restart_in_a_round(void) {
  const char *test = "Bluetooth restart in a round for two";
  for (size_t i = 0; i < ROUND_SCENES; i++) {
    for (int first_back = 0; first_back < PAD_PLAYERS; first_back++) {
      const enum scene phase = round_scenes[i];
      begin_round(phase);
      expect(!pass(BLUETOOTH_RESTART_MS), test, "nothing changes until the program is ready");
      expect(lose_both(), test, "both links off pause the game");
      go(FOR_TWO_PAUSED);
      expect(!pass(SLOW_PAUSE_MS), test, "once");
      expect(!connect(first_back, 1) && !connect(!first_back, 1), test, "no pause when they return");
      expect(player_of(0) == 1 && player_of(1) == 2, test, "each pad has its player, in any order");
      pass(PAD_QUIET_MS);
      expect(press(first_back, UI_KEY_OK), test, "either pad resumes");
      go(phase);
      const int to_play = scenes[phase].player_to_play;
      const int first_plays = press(0, UI_KEY_OK);
      const int second_plays = press(1, UI_KEY_OK);
      expect(first_plays == (to_play != 2) && second_plays == (to_play != 1), test,
        "the turn is as before");
    }
  }
}

static void test_one_pad_after_a_restart(void) {
  const char *test = "one pad after a Bluetooth restart";
  for (int back = 0; back < PAD_PLAYERS; back++) {
    begin_round(FIRST_TO_PLAY);
    lose_both();
    go(FOR_TWO_PAUSED);
    connect(back, 1);
    pass(PAD_QUIET_MS);
    expect(press(back, UI_KEY_OK), test, "it resumes");
    for (size_t i = 0; i < ROUND_SCENES; i++) {
      go(round_scenes[i]);
      expect(press(back, UI_KEY_LEFT) && press(back, UI_KEY_OK), test, "it plays both balls");
    }
    connect(!back, 1);
    expect(player_of(0) == 1 && player_of(1) == 2, test, "the late pad is the same player again");
  }
}

static void test_pads_lost_in_each_phase(void) {
  const char *test = "pads lost in a round for two";
  for (size_t i = 0; i < ROUND_SCENES; i++) {
    for (int lost = 0; lost < PAD_PLAYERS; lost++) {
      begin_round(round_scenes[i]);
      expect(connect(lost, 0), test, "either pad pauses, in each phase");
      go(FOR_TWO_PAUSED);
      expect(!connect(!lost, 0), test, "the second pad pauses nothing more");
      expect(!connect(lost, 1) && !connect(!lost, 1), test, "and the way back neither");
      expect(player_of(0) == 1 && player_of(1) == 2, test, "with the same players");
    }
  }
}

static void test_end_card_for_two(void) {
  const char *test = "end card for two";
  for (int lost = 0; lost < PAD_PLAYERS; lost++) {
    begin_round(BOTH_PLAY);
    go(ROUND_OVER);
    expect(!connect(lost, 0), test, "a pad that goes pauses nothing");
    expect(press(!lost, UI_KEY_OK), test, "the other chooses Play again");
  }
}

static void test_new_pad_in_a_round(void) {
  const char *test = "a second pad comes in a round for two";
  for (int alone = 0; alone < PAD_PLAYERS; alone++) {
    begin();
    connect(alone, 1);
    go(FIRST_TO_PLAY);
    expect(press(alone, UI_KEY_OK), test, "one pad plays");
    expect(!connect(!alone, 1), test, "the second pauses nothing");
    expect(player_of(alone) == 1 && player_of(!alone) == 2, test, "it is the other player");
    expect(!press(!alone, UI_KEY_OK), test, "and waits");
    go(SECOND_TO_PLAY);
    expect(press(!alone, UI_KEY_OK) && !press(alone, UI_KEY_OK), test, "for its own turn");
  }
}

static void test_swap_with_a_held_button(void) {
  const char *test = "swap with a held button";
  begin();
  connect(0, 1);
  connect(1, 1);
  hold(1, A);
  links.saved_number[0] = 2;
  links.saved_number[1] = 1;
  go(FILE_GAME);
  pass(PAD_SETTLE_MS);
  expect(!pad_players_buttons(&players, 1) && !pad_players_buttons(&players, 2), test,
    "a held button counts for nobody");
  hold(0, A);
  expect(pad_players_buttons(&players, 2) == A, test, "a new press counts for its player");
  hold(1, A | RIGHT);
  expect(pad_players_buttons(&players, 1) == RIGHT, test, "the held button still does not");
  hold(1, 0);
  hold(1, A);
  expect(pad_players_buttons(&players, 1) == A, test, "it counts after its release");
}

static void test_buttons_held_from_a_menu(void) {
  const char *test = "buttons from a menu";
  begin();
  connect(0, 1);
  go(FILE_PAUSED);
  pass(PAD_QUIET_MS);
  expect(press(0, UI_KEY_OK), test, "A resumes");
  go(FILE_GAME);
  hold(0, A);
  pass(PAD_SETTLE_MS * 4);
  expect(!pad_players_buttons(&players, 1), test,
    "that A does not reach the game, also when its message comes later");
  hold(0, 0);
  hold(0, A);
  expect(pad_players_buttons(&players, 1) == A, test, "the next one does");
  go(FILE_PAUSED);
  expect(!pad_players_buttons(&players, 1), test, "nothing reaches a paused game");
}

static void test_pause_at_a_disconnect(void) {
  const char *test = "disconnect";
  begin();
  connect(0, 1);
  connect(1, 1);
  go(FILE_GAME);
  pass(PAD_SETTLE_MS);
  hold(0, A);
  expect(!connect(1, 0), test, "a pad that did not play pauses nothing");
  connect(1, 1);
  hold(1, A);
  expect(connect(1, 0), test, "a pad that played pauses the game");
  expect(!pass(STEP_MS), test, "once");
  expect(connect(0, 0), test, "the other pad too");
  begin();
  connect(0, 1);
  hold(0, A);
  expect(!connect(0, 0), test, "nothing to pause in the menus");
  begin();
  connect(0, 1);
  connect(1, 1);
  go(BUILT_IN);
  press(0, UI_KEY_UP);
  press(1, UI_KEY_UP);
  expect(!connect(1, 0), test, "pad 2 does not pause a game for one");
  expect(connect(0, 0), test, "Player 1's pad does");
  begin();
  connect(0, 1);
  go(BUILT_IN);
  press(0, UI_KEY_UP);
  go(BUILT_IN_PAUSED);
  expect(!connect(0, 0), test, "a paused game stays as it is");
}

static void test_menu_guard(void) {
  const char *test = "menu guard";
  begin();
  connect(0, 1);
  connect(1, 1);
  go(FILE_GAME);
  pass(PAD_SETTLE_MS);
  hold(0, A);
  hold(1, A);
  expect(connect(1, 0), test, "pad 2 goes");
  go(FILE_PAUSED);
  int taken = 0;
  for (int tap = 0; tap < 50; tap++) {
    hold(0, 0);
    pass(50);
    taken += press(0, UI_KEY_OK) + press(0, UI_KEY_DOWN);
    hold(0, A);
    pass(50);
  }
  expect(!taken, test, "ten presses a second leave the menu open");
  hold(0, 0);
  pass(PAD_QUIET_MS);
  expect(press(0, UI_KEY_OK), test, "a press after a rest counts");
  begin();
  connect(0, 1);
  connect(1, 1);
  go(FILE_GAME);
  expect(press(1, UI_KEY_MENU), test, "Home on pad 2");
  scene = FILE_PAUSED;
  expect(!press(0, UI_KEY_OK), test, "in the same moment A of pad 1 does nothing");
  expect(press(1, UI_KEY_DOWN), test, "the pad that opened the menu works at once");
  pass(STEP_MS);
  expect(!press(0, UI_KEY_OK) && press(1, UI_KEY_OK), test, "also a moment later");
}

static void test_ok_that_pauses(void) {
  const char *test = "OK that pauses";
  begin();
  connect(0, 1);
  go(SNAKE);
  for (int round = 0; round < 3; round++) {
    expect(press(0, UI_KEY_OK), test, "OK pauses Snake");
    go(BUILT_IN_PAUSED);
    expect(press(0, UI_KEY_OK), test, "the next OK resumes at once");
    go(SNAKE);
  }
  begin();
  connect(0, 1);
  connect(1, 1);
  go(SNAKE);
  press(0, UI_KEY_OK);
  go(BUILT_IN_PAUSED);
  expect(!press(1, UI_KEY_OK), test, "the other pad waits");
  begin();
  connect(0, 1);
  go(SNAKE);
  press(0, UI_KEY_UP);
  go(BUILT_IN_PAUSED);
  expect(!press(0, UI_KEY_OK), test, "a turn just before a pause opens nothing");
  begin();
  connect(0, 1);
  go(BUILT_IN);
  press(0, UI_KEY_OK);
  go(BUILT_IN_PAUSED);
  expect(!press(0, UI_KEY_OK), test, "an OK that plays opens nothing");
  begin();
  connect(0, 1);
  go(SNAKE);
  press(0, UI_KEY_OK);
  pass(STEP_MS);
  go(BUILT_IN_PAUSED);
  expect(!press(0, UI_KEY_OK), test, "an OK that did not pause does not count for a later pause");
}

static void test_slow_pause(void) {
  const char *test = "slow pause";
  static const enum ui_key keys[] = {UI_KEY_MENU, UI_KEY_BACK, UI_KEY_OK};
  for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
    begin();
    connect(0, 1);
    connect(1, 1);
    go(SNAKE);
    press(0, keys[i]);
    now += SLOW_PAUSE_MS;
    go(BUILT_IN_PAUSED);
    expect(press(0, UI_KEY_DOWN), test, "the pad that opened the menu moves it at once");
    expect(!press(1, UI_KEY_DOWN), test, "the other pad waits from the moment the menu shows");
  }
}

static void test_releases(void) {
  const char *test = "releases";
  begin();
  connect(0, 1);
  connect(1, 1);
  press(1, UI_KEY_DOWN);
  go(BUILT_IN);
  expect(pad_players_take_release(&players, 1, UI_KEY_DOWN), test,
    "a hold from the menu ends in the game");
  press(0, UI_KEY_UP);
  press(1, UI_KEY_UP);
  expect(!pad_players_take_release(&players, 1, UI_KEY_UP), test,
    "a release of pad 2 does not stop Player 1's paddle");
  expect(pad_players_take_release(&players, 0, UI_KEY_UP), test, "its own release does");
}

static void test_random_walks(void) {
  const char *test = "random orders";
  int wrong = 0;
  for (int walk = 0; walk < WALKS; walk++) {
    begin();
    for (int step = 0; step < WALK_STEPS; step++) {
      int before[PAD_PLAYERS];
      const int was_open = scenes[scene].game_open;
      const struct pad_links links_before = links;
      for (int pad = 0; pad < PAD_PLAYERS; pad++) before[pad] = player_of(pad);
      const uint32_t action = next_random(4);
      if (action < 2) connect((int)action, !links.connected[action]);
      if (action == 2) go((enum scene)next_random(INTRO + 1));
      if (action == 3 && !scenes[scene].game_open) {
        const int number = links.saved_number[0];
        links.saved_number[0] = links.saved_number[1];
        links.saved_number[1] = number;
        pass(STEP_MS);
      }
      const int both = links.connected[0] && links.connected[1];
      const int one = links.connected[0] || links.connected[1];
      wrong += both && player_of(0) + player_of(1) != 3;
      wrong += one && !scenes[scene].game_open && player_of(0) != 1 && player_of(1) != 1;
      for (int pad = 0; pad < PAD_PLAYERS && was_open && scenes[scene].game_open; pad++) {
        const int stays = links.connected[pad] && links_before.connected[pad];
        wrong += stays && player_of(pad) != before[pad];
      }
      if (scene != BUILT_IN && scene != SNAKE) continue;
      const int first_plays = links.connected[0] && press(0, UI_KEY_UP);
      const int second_plays = links.connected[1] && press(1, UI_KEY_UP);
      wrong += one && first_plays + second_plays != 1;
    }
  }
  expect(!wrong, test, "one Player 1, no change in a game, and one pad plays a built-in game");
}

static void begin(void) {
  memset(&players, 0, sizeof players);
  links = (struct pad_links){.saved_number = {1, 2}};
  scene = MENU;
  now += 100000;
  pass(STEP_MS);
}

static void begin_round(enum scene phase) {
  begin();
  connect(0, 1);
  connect(1, 1);
  go(phase);
}

static int go(enum scene next) {
  scene = next;
  return pass(STEP_MS);
}

static int connect(int pad, int connected) {
  links.connected[pad] = connected;
  links.held[pad] = 0;
  return pass(STEP_MS);
}

static int lose_both(void) {
  memset(links.connected, 0, sizeof links.connected);
  memset(links.held, 0, sizeof links.held);
  return pass(STEP_MS);
}

static int hold(int pad, uint32_t buttons) {
  links.held[pad] = buttons;
  return pass(STEP_MS);
}

static int pass(int ms) {
  int paused = 0;
  for (int spent = 0; spent < ms; spent += STEP_MS) {
    now += STEP_MS;
    paused |= pad_players_update(&players, &links, &scenes[scene], now);
  }
  return paused;
}

static int press(int pad, enum ui_key key) {
  return pad_players_take_press(&players, pad, key, &scenes[scene], now);
}

static int player_of(int pad) {
  return players.seats[pad].connected ? players.seats[pad].player : 0;
}

static uint32_t next_random(uint32_t limit) {
  random_state = random_state * 1664525u + 1013904223u;
  return (random_state >> 16) % limit;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
