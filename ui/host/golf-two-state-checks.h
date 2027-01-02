#ifndef FREETVBOX_GOLF_TWO_STATE_CHECKS_H
#define FREETVBOX_GOLF_TWO_STATE_CHECKS_H

enum golf_card { GOLF_ON_INTRO, GOLF_ON_PLAYERS, GOLF_ON_LEVELS, GOLF_CARDS };
enum golf_moment { GOLF_AT_AIM, GOLF_AT_ROLL, GOLF_AT_HANDOVER, GOLF_AT_SCORECARD, GOLF_MOMENTS };

static const char *const golf_card_names[] = {"the intro", "the players card", "the levels"};
static const char *const golf_moment_names[] = {"the aim", "a rolling ball", "the change of turn",
  "the scorecard"};

static void load_golf_for_two(void);

static void expect_golf(int condition, const char *where, const char *what) {
  char text[200];
  snprintf(text, sizeof text, "golf two: %s, %s", where, what);
  expect(condition, text);
}

static int golf_cards_showing(void) {
  return ui_games_intro_open() || ui_game_players_showing();
}

static void open_golf_card(enum golf_card card) {
  ui_games_play_built_in(GOLF_SPRITES_GAME);
  wait_for_art();
  run_for(2000);
  if (card == GOLF_ON_INTRO) return;
  press(UI_KEY_OK, 1);
  press(UI_KEY_DOWN, 1);
  if (card == GOLF_ON_LEVELS) press_ok_on_card();
}

static void start_golf_for_two(void) {
  open_golf_card(GOLF_ON_LEVELS);
  press_ok_on_card();
  wait_for_art();
  step_golf_board_for(600);
}

static void go_to_golf_moment(enum golf_moment moment) {
  start_golf_for_two();
  hit_golf_ball(-1, GOLF_TWO_SOFT_NOTCH);
  if (moment == GOLF_AT_ROLL) return;
  for (int i = 0; i < GOLF_CLIP_STEP_LIMIT && !golf_board_match()->handover_ms; i++) {
    step_golf_board_for(SPRITE_REFRESH_MS);
  }
  if (moment == GOLF_AT_HANDOVER) return;
  step_golf_until_turn(2);
  step_golf_board_for(600);
  if (moment == GOLF_AT_AIM) return;
  sink_golf_ball();
  step_golf_until_turn(1);
  sink_golf_ball();
  step_golf_until_phase(GOLF_PROGRESS);
  step_golf_board_for(600);
}

static int at_golf_moment(enum golf_moment moment) {
  const struct golf_match *match = golf_board_match();
  const enum golf_phase phase = golf_board_game()->phase;
  if (moment == GOLF_AT_ROLL) return phase == GOLF_ROLLING && !match->handover_ms;
  if (moment == GOLF_AT_HANDOVER) return match->handover_ms > 0;
  return phase == (moment == GOLF_AT_AIM ? GOLF_AIMING : GOLF_PROGRESS);
}

static int same_golf_round(const struct golf_match *before) {
  const struct golf_match *now = golf_board_match();
  return now->players == before->players && now->turn == before->turn &&
    now->handover_ms == before->handover_ms && now->games[0].phase == before->games[0].phase &&
    now->games[1].phase == before->games[1].phase &&
    !memcmp(now->games[0].strokes, before->games[0].strokes, sizeof now->games[0].strokes) &&
    !memcmp(now->games[1].strokes, before->games[1].strokes, sizeof now->games[1].strokes) &&
    now->games[0].hole == before->games[0].hole;
}

static int golf_choice_kept(void) {
  const struct game_players kept = ui_settings_game_choices(GOLF_SPRITES_GAME).players;
  return kept.count == 2 && kept.levels[0] == GAME_DIFFICULTY_EASY &&
    kept.levels[1] == GAME_DIFFICULTY_NORMAL;
}

static void check_golf_pause_in_each_moment(const char *cause, void (*happens)(void)) {
  for (int moment = 0; moment < GOLF_MOMENTS; moment++) {
    const char *where = golf_moment_names[moment];
    go_to_golf_moment((enum golf_moment)moment);
    expect_golf(at_golf_moment((enum golf_moment)moment), where, "the check is at that moment");
    const struct golf_match before = *golf_board_match();
    happens();
    step_golf_board_for(3000);
    expect_golf(ui_game_playing() && ui_game_paused() && sprite_board.paused, where, cause);
    expect_golf(same_golf_round(&before), where, "nothing of the round moves in the pause");
    expect_golf(text_starts_shown(lv_screen_active(), "Paused · hole 1"), where,
      "the pause menu shows");
    press(UI_KEY_BACK, 1);
    expect_golf(ui_game_board_showing() && ui_game_for_two() &&
      golf_board_match()->turn == before.turn, where, "Resume goes on with the same turn");
    press(UI_KEY_EXIT, 1);
    run_for(300);
  }
}

static void sleep_and_wake(void) {
  ui_leave_for_standby();
  run_for(2000);
  ui_show_home();
}

static void lose_golf_pads(void) {
  ui_game_interrupt();
  ui_games_note_pads(0);
}

static void check_golf_standby(void) {
  for (int card = 0; card < GOLF_CARDS; card++) {
    open_golf_card((enum golf_card)card);
    expect_golf(golf_cards_showing(), golf_card_names[card], "it is open before standby");
    sleep_and_wake();
    wait_for_art();
    expect_golf(!ui_game_playing() && !golf_cards_showing() && golf_choice_kept(),
      golf_card_names[card], "standby closes it and keeps the last choice");
  }
  check_golf_pause_in_each_moment("standby pauses", sleep_and_wake);
}

static void check_golf_lost_pads(void) {
  for (int card = GOLF_ON_PLAYERS; card < GOLF_CARDS; card++) {
    ui_games_note_pads(1);
    open_golf_card((enum golf_card)card);
    lose_golf_pads();
    run_for(300);
    expect_golf(ui_game_players_showing() && !ui_game_paused(), golf_card_names[card],
      "it stays open when both pads go");
    press(UI_KEY_BACK, 1);
    if (card == GOLF_ON_PLAYERS) expect_golf(!ui_game_players_showing() && ui_games_intro_open(),
      golf_card_names[card], "Back of the remote goes to the intro");
    press(UI_KEY_EXIT, 1);
    run_for(300);
  }
  ui_games_note_pads(1);
  open_golf_card(GOLF_ON_LEVELS);
  lose_golf_pads();
  ui_games_note_press_player(0);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_RIGHT, 1);
  expect(ui_game_players_chosen().levels[0] == GAME_DIFFICULTY_EASY &&
    ui_game_players_chosen().levels[1] == GAME_DIFFICULTY_HARD,
    "golf two: with no second pad, one person sets the level of Player 2");
  press(UI_KEY_EXIT, 1);
  run_for(300);
  check_golf_pause_in_each_moment("the loss of the pads pauses", lose_golf_pads);
}

static void open_kids_with_golf(int golf_chosen) {
  struct ui_kids_rules chosen;
  choose_for_kids(&chosen);
  if (!golf_chosen) ui_kids_choose_game(&chosen, "golf", 0);
  kids_host_save(&chosen);
  kids_host_open();
  kids_clock(SEVEN_PM, 1);
  expect(ui_kids_over_menu() && !ui_game_playing(), "golf two: the kids menu shows");
}

static void check_golf_loading_in_kids(int at_bedtime) {
  open_kids_with_golf(1);
  load_golf_for_two();
  if (at_bedtime) kids_clock(SEVEN_PM + 60 * 30, 1);
  else kids_press(UI_KEY_MENU, 1);
  wait_for_art();
  expect_golf(!ui_game_playing() && ui_kids_in_use(), "the loading screen in the kids menu",
    at_bedtime ? "bedtime closes it" : "Home goes to the kids menu");
}

static void check_golf_kids_ways_out(void) {
  for (int way = 0; way < 2; way++) {
    const char *what = way ? "bedtime closes it" : "Home goes to the kids menu";
    for (int card = 0; card < GOLF_CARDS; card++) {
      open_kids_with_golf(1);
      open_golf_card((enum golf_card)card);
      expect_golf(golf_cards_showing(), golf_card_names[card], "it opens from the kids menu");
      if (way) kids_clock(SEVEN_PM + 60 * 30, 1);
      else kids_press(UI_KEY_MENU, 1);
      wait_for_art();
      expect_golf(!ui_game_playing() && !golf_cards_showing() && ui_kids_in_use(),
        golf_card_names[card], what);
    }
    check_golf_loading_in_kids(way);
    open_kids_with_golf(1);
    go_to_golf_moment(GOLF_AT_AIM);
    sink_golf_ball();
    step_golf_until_turn(1);
    expect(ui_game_board_showing() && ui_game_for_two(), "golf two: a round plays in the kids menu");
    kids_press(UI_KEY_BACK, 1);
    expect(ui_game_playing() && ui_game_paused(), "golf two: Back pauses in the kids menu");
    kids_press(UI_KEY_BACK, 1);
    expect(ui_game_board_showing() && ui_game_for_two(), "golf two: and Back resumes");
    if (way) kids_clock(SEVEN_PM + 60 * 30, 1);
    else kids_press(UI_KEY_MENU, 1);
    expect_golf(!ui_game_playing() && ui_kids_in_use(), "a round in the kids menu", what);
  }
}

static void check_golf_in_kids(void) {
  start_kids_checks();
  check_golf_kids_ways_out();
  open_kids_with_golf(0);
  ui_games_play_built_in(GOLF_SPRITES_GAME);
  wait_for_art();
  run_for(2000);
  expect(!ui_game_playing() && !golf_cards_showing(),
    "golf two: a game that is not chosen for the kids shows no card");
  end_kids_checks();
  ui_show_home();
}

static void check_golf_stars_of_one(void) {
  open_golf_card(GOLF_ON_PLAYERS);
  press(UI_KEY_UP, 1);
  press_ok_on_card();
  wait_for_art();
  step_golf_board_for(600);
  expect(!ui_game_for_two() && golf_match_holes(golf_board_match()) == GOLF_HOLES,
    "golf two: a round for one has 18 holes again");
  sink_golf_ball();
  step_golf_until_phase(GOLF_PROGRESS);
  step_golf_board_for(300);
  press(UI_KEY_EXIT, 1);
  run_for(300);
  expect(golf_two_bests > 0, "golf two: a round for one that stops keeps its stars");
  golf_two_bests = 0;
}

static void load_golf_for_two(void) {
  open_golf_card(GOLF_ON_LEVELS);
  sprite_board.ready_held = 1;
  press_ok_on_card();
  expect(ui_game_load_showing(), "golf two: the loading screen shows before the round");
}

static void check_golf_loading(void) {
  load_golf_for_two();
  sleep_and_wake();
  wait_for_art();
  expect(!ui_game_playing() && golf_choice_kept(),
    "golf two: standby on the loading screen closes the game");
  ui_games_note_pads(1);
  load_golf_for_two();
  lose_golf_pads();
  release_sprite_board_ready();
  wait_for_art();
  run_for(3000);
  step_golf_board_for(600);
  expect(ui_game_board_showing() && ui_game_for_two() && ui_game_player_to_play() == 1 &&
    !golf_board_match()->games[0].strokes[0],
    "golf two: pads that go on the loading screen leave the round at the first aim");
  press(UI_KEY_EXIT, 1);
  run_for(300);
}

static void check_golf_two_states(void) {
  golf_two_bests = 0;
  check_golf_standby();
  check_golf_lost_pads();
  check_golf_loading();
  check_golf_in_kids();
  expect(!golf_two_bests,
    "golf two: no standby, lost pad, Home or bedtime saves a score or stars of a round for two");
  expect(golf_choice_kept(), "golf two: the last choice is kept after all of them");
  check_golf_stars_of_one();
}

#endif
