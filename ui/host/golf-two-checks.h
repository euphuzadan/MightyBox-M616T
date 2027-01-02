#ifndef FREETVBOX_GOLF_TWO_CHECKS_H
#define FREETVBOX_GOLF_TWO_CHECKS_H

#define GOLF_TWO_LIMIT_MS 40000
#define GOLF_TWO_SOFT_NOTCH 20
#define GOLF_TWO_POLE 0x8d9aa7U
#define GOLF_TWO_CUP 0x0b1117U
#define GOLF_TWO_LAST_HOLE (GOLF_MATCH_HOLES - 1)

static int golf_two_bests;
static int golf_two_board_ready;

static void check_golf_two_states(void);

static void count_golf_best(const char *game, int best) {
  (void)game;
  (void)best;
  golf_two_bests++;
}

static int golf_two_ready(const char *game) {
  (void)game;
  return golf_two_board_ready;
}

static int refuse_board(const char *name, const struct ui_board_place *place, int best,
  unsigned hints_seen) {
  (void)name;
  (void)place;
  (void)best;
  (void)hints_seen;
  return 1;
}

static void use_golf_two(const char *directory, int refuses) {
  use_golf_sprite_art(directory);
  const struct ui_games_handlers handlers = {ignore_game_file, ignore_game_pause,
    ignore_game_action, ignore_game_action, ignore_game_key, count_golf_best, ignore_game_sound,
    note_deleted_game, note_cleared_game, ignore_game_sound, ignore_game_pause,
    game_art_load, game_art_drop, NULL, NULL, NULL};
  ui_set_games_handlers(&handlers);
  const struct ui_board_handlers board = {refuses ? refuse_board : sprite_start, sprite_key,
    sprite_state, sprite_event, sprite_pause, sprite_quit, sprite_snapshot, sprite_next_stage,
    game_art_load_backdrop, NULL};
  ui_set_board_handlers(&board);
  golf_two_board_ready = 1;
  ui_set_board_ready(golf_two_ready);
}

static void open_golf_players_card(void) {
  ui_games_play_built_in(GOLF_SPRITES_GAME);
  wait_for_art();
  run_for(2000);
  press(UI_KEY_OK, 1);
  run_for(COVER_OK_GUARD_MS);
}

static void press_ok_on_card(void) {
  run_for(COVER_OK_GUARD_MS);
  press(UI_KEY_OK, 1);
}

static void step_golf_until_turn(int player) {
  for (int ms = 0; ms < GOLF_TWO_LIMIT_MS; ms += SPRITE_REFRESH_MS) {
    if (ui_game_player_to_play() == player) return;
    step_golf_board_for(SPRITE_REFRESH_MS);
  }
}

static void step_golf_until_phase(enum golf_phase phase) {
  for (int ms = 0; ms < GOLF_TWO_LIMIT_MS; ms += SPRITE_REFRESH_MS) {
    if (golf_board_game()->phase == phase) return;
    step_golf_board_for(SPRITE_REFRESH_MS);
  }
}

static void hit_golf_ball(int aim, int notch) {
  step_golf_board_for(GOLF_TURN_GUARD_MS + SPRITE_REFRESH_MS);
  for (int i = 0; i < GOLF_CLIP_STEP_LIMIT && golf_power_notch(golf_board_game()) != notch; i++) {
    step_golf_board_for(SPRITE_REFRESH_MS);
  }
  if (aim >= 0) golf_board_stage()->aim_degrees = (float)aim;
  press(UI_KEY_OK, 1);
  step_golf_board_for(SPRITE_REFRESH_MS);
}

static void sink_golf_ball(void) {
  struct golf_game *game = golf_board_stage();
  game->ball_x = game->course->cup.x - 40;
  game->ball_y = game->course->cup.y;
  hit_golf_ball(0, 10);
}

static void finish_golf_hole(void) {
  const int first = ui_game_player_to_play();
  sink_golf_ball();
  step_golf_until_turn(3 - first);
  sink_golf_ball();
}

static void check_golf_players_card(lv_display_t *display, const char *directory) {
  open_golf_players_card();
  expect(ui_game_players_showing() && text_shown(lv_screen_active(), "One player") &&
    text_shown(lv_screen_active(), "Two players") && !ui_game_players_difficulty_showing(),
    "golf two: OK on the intro asks for one or two players");
  expect(ui_game_players_chosen().count == 1, "golf two: one player is the first choice");
  capture(display, directory, "golf-two-a-one-player");
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "golf-two-a-players");
  press(UI_KEY_BACK, 1);
  expect(!ui_game_players_showing() && ui_games_intro_open(),
    "golf two: Back on the card shows the intro again");
  run_for(COVER_OK_GUARD_MS);
  press(UI_KEY_OK, 2);
  expect(ui_game_players_showing(), "golf two: a second quick OK does not choose");
  press(UI_KEY_DOWN, 1);
  press_ok_on_card();
  expect(ui_game_players_difficulty_showing() && text_shown(lv_screen_active(), "Player 1") &&
    text_shown(lv_screen_active(), "Player 2"), "golf two: each player has a level");
  press(UI_KEY_BACK, 1);
  expect(ui_game_players_showing() && !ui_game_players_difficulty_showing(),
    "golf two: Back on the levels goes to the choice");
  press_ok_on_card();
}

static void check_golf_levels(lv_display_t *display, const char *directory) {
  ui_games_note_press_player(0);
  press(UI_KEY_LEFT, 1);
  expect(ui_game_players_chosen().levels[0] == GAME_DIFFICULTY_EASY &&
    ui_game_players_chosen().levels[1] == GAME_DIFFICULTY_NORMAL,
    "golf two: the remote changes the row of Player 1");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_RIGHT, 1);
  expect(ui_game_players_chosen().levels[1] == GAME_DIFFICULTY_HARD,
    "golf two: Down reaches the row of Player 2");
  press(UI_KEY_RIGHT, 1);
  expect(ui_game_players_chosen().levels[1] == GAME_DIFFICULTY_EASY,
    "golf two: Mini golf has no Free play");
  press(UI_KEY_RIGHT, 1);
  capture(display, directory, "golf-two-b-levels-one-controller");
  ui_games_note_pads(1);
  ui_games_note_press_player(2);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_UP, 1);
  ui_games_note_press_player(1);
  press(UI_KEY_RIGHT, 1);
  expect(ui_game_players_chosen().levels[0] == GAME_DIFFICULTY_NORMAL &&
    ui_game_players_chosen().levels[1] == GAME_DIFFICULTY_HARD,
    "golf two: each pad changes its own row");
  press(UI_KEY_LEFT, 1);
  ui_games_note_press_player(2);
  press(UI_KEY_LEFT, 1);
  capture(display, directory, "golf-two-b-levels");
  press_ok_on_card();
  ui_games_note_press_player(0);
  wait_for_art();
  step_golf_board_for(600);
}

static void check_golf_two_play(lv_display_t *display, const char *directory) {
  expect(ui_game_board_showing() && ui_game_for_two() && ui_game_player_to_play() == 1,
    "golf two: the game starts with Player 1");
  expect(text_shown(lv_screen_active(), "Player 1 · Easy") &&
    text_shown(lv_screen_active(), "Player 2 · Normal") &&
    text_shown(lv_screen_active(), "Player 1's turn") && !text_shown(lv_screen_active(), "Easy") &&
    golf_board_has_art() != ui_settings_game_choices(GOLF_SPRITES_GAME).simple,
    "golf two: the header names both players, their levels and the turn");
  expect(!text_starts_shown(lv_screen_active(), "Best round"), "golf two: no best score shows");
  capture_sprite_board(display, directory, "golf-two-c-first-tee");
  hit_golf_ball(-1, GOLF_TWO_SOFT_NOTCH);
  step_golf_until_turn(2);
  expect(text_shown(lv_screen_active(), "Player 2's turn"),
    "golf two: the pill changes after one stroke");
  step_golf_board_for(600);
  capture_sprite_board(display, directory, "golf-two-d-second-tee");
  hit_golf_ball(20, GOLF_TWO_SOFT_NOTCH + 6);
  step_golf_board_for(300);
  capture_sprite_board(display, directory, "golf-two-e-rolls");
  step_golf_until_turn(1);
  step_golf_board_for(600);
  capture_sprite_board(display, directory, "golf-two-f-both-balls");
}

static void check_golf_two_pause(lv_display_t *display, const char *directory) {
  press(UI_KEY_BACK, 1);
  run_for(300);
  expect(sprite_board.paused && text_shown(lv_screen_active(), "Paused · hole 1 · Player 1's turn"),
    "golf two: Back pauses and the sheet names the turn");
  capture_sprite_board(display, directory, "golf-two-g-paused");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(ui_game_options_showing() && !text_shown(lv_screen_active(), "Difficulty"),
    "golf two: Options has no Difficulty row in a game for two");
  capture_sprite_board(display, directory, "golf-two-g-options");
  press(UI_KEY_DOWN, 1);
  expect(ui_game_options_row() == 2, "golf two: Down skips the row that does not show");
  press(UI_KEY_UP, 1);
  expect(ui_game_options_row() == 0, "golf two: Up skips it too");
  press(UI_KEY_OK, 1);
  press(UI_KEY_BACK, 1);
  run_for(100);
  expect(ui_game_board_showing() && ui_game_player_to_play() == 1 &&
    golf_board_match()->games[0].strokes[0] == 1 && golf_board_match()->games[1].strokes[0] == 1,
    "golf two: Resume goes on with the same turn");
}

static void check_golf_two_hole(lv_display_t *display, const char *directory) {
  sink_golf_ball();
  step_golf_until_phase(GOLF_HOLE_DONE);
  step_golf_board_for(700);
  capture_sprite_board(display, directory, "golf-two-h-holed");
  step_golf_until_turn(2);
  step_golf_board_for(500);
  capture_sprite_board(display, directory, "golf-two-i-plays-on");
  hit_golf_ball(180, 8);
  step_golf_until_phase(GOLF_AIMING);
  expect(ui_game_player_to_play() == 2, "golf two: Player 2 plays on alone");
  sink_golf_ball();
  step_golf_until_phase(GOLF_PROGRESS);
  step_golf_board_for(1600);
  expect(!ui_game_player_to_play() && !text_starts_shown(lv_screen_active(), "Player 2's"),
    "golf two: the scorecard is for both");
  capture_sprite_board(display, directory, "golf-two-j-scorecard");
  press(UI_KEY_OK, 1);
  step_golf_board_for(600);
  expect(golf_board_game()->hole == 1 && ui_game_player_to_play() == 2,
    "golf two: OK starts hole 2, and Player 2 begins");
  hit_golf_ball(-1, 14);
  step_golf_until_turn(1);
  hit_golf_ball(8, 18);
  step_golf_until_turn(2);
  step_golf_board_for(600);
  expect(text_shown(lv_screen_active(), "Player 2's turn") &&
    text_shown(lv_screen_active(), "Hole 2") && golf_match_waiting_ball(golf_board_match()),
    "golf two: both balls are on hole 2 after one stroke each");
  capture_sprite_board(display, directory, "golf-two-k-hole-2");
}

static void check_golf_two_end(lv_display_t *display, const char *directory) {
  golf_board_start_hole(GOLF_TWO_LAST_HOLE);
  struct golf_match *match = (struct golf_match *)golf_board_match();
  static const int strokes[GAME_PLAYERS_MOST][GOLF_TWO_LAST_HOLE] = {
    {2, 3, 5, 4, 3, 2, 6, 4}, {4, 2, 3, 3, 8, 2, 3, 4}};
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    for (int hole = 0; hole < GOLF_TWO_LAST_HOLE; hole++) {
      match->games[player].strokes[hole] = strokes[player][hole];
      match->games[player].holed[hole] = strokes[player][hole] < GOLF_STROKE_CAP;
    }
    match->games[player].strokes[GOLF_TWO_LAST_HOLE] = 0;
  }
  step_golf_board_for(600);
  finish_golf_hole();
  expect(golf_board_game()->hole == GOLF_TWO_LAST_HOLE, "golf two: hole 9 is the last");
  for (int i = 0; i < 600 && ui_game_board_showing(); i++) step_golf_board_for(SPRITE_REFRESH_MS);
  run_for(1500);
  expect(!ui_game_board_showing() && ui_games_golf()->phase == GOLF_OVER,
    "golf two: the round ends after hole 9");
  expect(text_shown(lv_screen_active(), "PLAYER 1 WINS") &&
    text_shown(lv_screen_active(), "Play again") && !text_starts_shown(lv_screen_active(), "Best"),
    "golf two: the end card names the winner and no best round");
  capture_sprite_board(display, directory, "golf-two-l-end");
  ui_leave_for_standby();
  run_for(2000);
  ui_show_home();
  expect(ui_game_playing() && !ui_game_paused() && text_shown(lv_screen_active(), "PLAYER 1 WINS"),
    "golf two: the end card stays after standby");
  expect(!golf_two_bests, "golf two: no best score is saved");
}

static void check_golf_two_again(void) {
  press(UI_KEY_OK, 1);
  wait_for_art();
  run_for(2000);
  press(UI_KEY_OK, 1);
  expect(ui_game_players_showing() && ui_game_players_chosen().count == 2,
    "golf two: the last choice waits on the card");
  press_ok_on_card();
  expect(ui_game_players_chosen().levels[0] == GAME_DIFFICULTY_EASY &&
    ui_game_players_chosen().levels[1] == GAME_DIFFICULTY_NORMAL,
    "golf two: both levels are kept");
  press_ok_on_card();
  wait_for_art();
  step_golf_board_for(300);
  expect(ui_game_for_two() && golf_board_match()->players == 2 && !golf_board_game()->hole,
    "golf two: another game for two starts");
  press(UI_KEY_BACK, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_OK, 1);
  wait_for_art();
  for (int i = 0; i < 400 && !ui_game_board_showing(); i++) step_golf_board_for(SPRITE_REFRESH_MS);
  printf("GOLF TWO RESTART TWO=%d PLAYERS=%d SHOWING=%d RUNNING=%d PAUSED=%d\n", ui_game_for_two(),
    golf_board_match()->players, ui_game_board_showing(), sprite_board.running, ui_game_paused());
  expect(ui_game_for_two() && golf_board_match()->players == 2 && ui_game_board_showing(),
    "golf two: other graphics restart the game for the same two players");
  expect(ui_settings_game_choices(GOLF_SPRITES_GAME).difficulty == GAME_DIFFICULTY_NORMAL,
    "golf two: the level for one player stays as it was");
}

static void check_golf_one_after_two(void) {
  press(UI_KEY_EXIT, 1);
  run_for(300);
  expect(!golf_two_bests, "golf two: Exit in a game for two saves no best score");
  open_golf_players_card();
  press(UI_KEY_UP, 1);
  press_ok_on_card();
  wait_for_art();
  step_golf_board_for(300);
  expect(!ui_game_for_two() && golf_board_match()->players == 1 &&
    text_shown(lv_screen_active(), "Normal") &&
    !text_starts_shown(lv_screen_active(), "Player 1"),
    "golf two: one player has the header of one player");
  press(UI_KEY_EXIT, 1);
  run_for(300);
}

static uint32_t pole_pixel_behind_ball(float ball_above_cup) {
  struct golf_game *game = (struct golf_game *)ui_games_golf();
  const struct golf_spot cup = game->course->cup;
  game->ball_x = cup.x;
  game->ball_y = cup.y - ball_above_cup;
  game->aim_degrees = 180;
  run_for(1000);
  lv_refr_now(lv_display_get_default());
  lv_area_t board;
  lv_obj_get_coords(ui_games_board(), &board);
  const float scale = (float)lv_area_get_width(&board) / GOLF_WIDTH;
  return screen_pixel(board.x1 + (int)(cup.x * scale), board.y1 + (int)(game->ball_y * scale)) &
    0xffffff;
}

static void check_plain_flag_order(lv_display_t *display, const char *directory) {
  const uint32_t above = pole_pixel_behind_ball(25);
  capture_after(display, directory, "golf-two-m-fallback-above", 0);
  expect(above == GOLF_TWO_POLE,
    "golf two: the pole is over a ball above its foot, without a board");
  const uint32_t below = pole_pixel_behind_ball(5);
  capture_after(display, directory, "golf-two-n-fallback-foot", 0);
  expect(below != GOLF_TWO_POLE && below != GOLF_TWO_CUP,
    "golf two: a ball at the foot is in front, without a board");
}

static void check_golf_without_a_board(lv_display_t *display, const char *directory) {
  golf_two_board_ready = 0;
  ui_games_play_built_in(GOLF_SPRITES_GAME);
  wait_for_art();
  run_for(2000);
  press(UI_KEY_OK, 1);
  expect(!ui_game_players_showing() && !ui_games_intro_open(),
    "golf two: no question when only the game for one player can start");
  press(UI_KEY_EXIT, 1);
  run_for(300);
  use_golf_two(directory, 1);
  open_golf_players_card();
  press(UI_KEY_DOWN, 1);
  press_ok_on_card();
  press_ok_on_card();
  expect(!ui_game_playing() &&
    text_starts_shown(lv_screen_active(), "The game for two"),
    "golf two: a start that fails says so and closes the game");
  run_for(10000);
  open_golf_players_card();
  press(UI_KEY_UP, 1);
  press_ok_on_card();
  run_for(2000);
  expect(ui_game_playing() && !ui_game_board_showing(),
    "golf two: the game for one starts without a board");
  check_plain_flag_order(display, directory);
  press(UI_KEY_EXIT, 1);
  run_for(300);
}

static int check_golf_two(lv_display_t *display, const char *directory) {
  const int simple = getenv("FREETVBOX_GOLF_TWO_SIMPLE") != NULL;
  use_golf_two(directory, 0);
  ui_set_games_menu(1);
  go_to_rail(RAIL_LIVE);
  note_playing_game(GOLF_SPRITES_GAME);
  set_game_choices(GOLF_SPRITES_GAME, GAME_DIFFICULTY_NORMAL, simple, 0);
  check_golf_players_card(display, directory);
  check_golf_levels(display, directory);
  check_golf_two_play(display, directory);
  check_golf_two_pause(display, directory);
  check_golf_two_hole(display, directory);
  check_golf_two_end(display, directory);
  check_golf_two_again();
  check_golf_two_states();
  check_golf_one_after_two();
  check_golf_without_a_board(display, directory);
  ui_games_note_pads(0);
  ui_set_board_ready(NULL);
  return failures ? 1 : 0;
}

#endif
