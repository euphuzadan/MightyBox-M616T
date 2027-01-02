#ifndef FREETVBOX_PLAY_AGAIN_CHECKS_H
#define FREETVBOX_PLAY_AGAIN_CHECKS_H

#define PLAY_AGAIN_PRESS_EVERY_MS 100
#define PLAY_AGAIN_SOON_MS 1000
#define PLAY_AGAIN_LIMIT_MS 5000

struct play_again_game {
  int game;
  const char *name;
  void (*finish)(void);
  int (*over)(void);
};

static void finish_snake(void) {
  snake_board_stage()->lives = 1;
  fence_every_side(snake_board_stage());
}

static int snake_over(void) {
  return snake_board_game()->over;
}

static void finish_tennis(void) {
  end_tennis_point(TENNIS_COMPUTER);
}

static int tennis_over(void) {
  return tennis_board_state()->game.over;
}

static int bricks_over(void) {
  return bricks_board_game()->over;
}

static void finish_runner(void) {
  press(UI_KEY_OK, 1);
}

static int runner_over(void) {
  return runner_board_game()->over;
}

static void finish_golf(void) {
  golf_board_start_hole(GOLF_SPRITE_LAST_HOLE);
  step_golf_board_for(100);
  play_golf_board_hole(GOLF_SPRITE_LAST_HOLE);
}

static int golf_over(void) {
  return golf_board_game()->phase == GOLF_OVER;
}

static int racer_over(void) {
  return racer_board_game()->over;
}

static const struct play_again_game play_again_games[] = {
  {0, "Snake", finish_snake, snake_over}, {1, "Tennis", finish_tennis, tennis_over},
  {2, "Bricks", drop_bricks_board_ball, bricks_over}, {3, "Runner", finish_runner, runner_over},
  {4, "Mini golf", finish_golf, golf_over}, {5, "Racer", crash_racer_board, racer_over},
};

static void run_board_for(int advance_ms) {
  for (int spent = 0; spent < advance_ms; spent += SPRITE_REFRESH_MS) {
    step_sprite_board();
    run_for(SPRITE_REFRESH_MS);
    game_art_apply();
  }
}

static int press_ok_until(int (*reached)(void)) {
  for (int spent = 0; spent < PLAY_AGAIN_LIMIT_MS; spent += PLAY_AGAIN_PRESS_EVERY_MS) {
    if (reached()) return spent;
    press(UI_KEY_OK, 1);
    wait_for_art();
    run_board_for(PLAY_AGAIN_PRESS_EVERY_MS);
  }
  return PLAY_AGAIN_LIMIT_MS;
}

static int new_game_plays(const struct play_again_game *game) {
  wait_for_art();
  run_board_for(PLAY_AGAIN_PRESS_EVERY_MS);
  return ui_game_board_showing() && sprite_board.running && !sprite_board.paused && !game->over();
}

static void check_play_again_after(const struct play_again_game *game, int wait_ms) {
  char check[160];
  open_game_with_art(game->game);
  run_board_for(300);
  snprintf(check, sizeof check, "play again: %s plays in the detailed look", game->name);
  expect(ui_game_board_showing() && host_art_ready() && !game->over(), check);
  game->finish();
  const int finished = run_until_board_finished();
  snprintf(check, sizeof check, "play again: %s ends on a card that offers OK", game->name);
  expect(finished && game->over() && text_shown(lv_screen_active(), "Play again"), check);
  run_for(wait_ms);
  press(UI_KEY_OK, 1);
  wait_for_art();
  run_for(PLAY_AGAIN_PRESS_EVERY_MS);
  const int first_press = ui_games_intro_open();
  const int intro_ms = first_press ? 0 : press_ok_until(ui_games_intro_open);
  snprintf(check, sizeof check, "play again: OK on the end card of %s after %d ms opens its intro",
    game->name, wait_ms);
  expect(wait_ms ? first_press : intro_ms <= PLAY_AGAIN_SOON_MS, check);
  run_for(COVER_OK_GUARD_MS);
  press(UI_KEY_OK, 1);
  pass_players_card();
  snprintf(check, sizeof check, "play again: OK on the intro of %s after %d ms starts a new game",
    game->name, wait_ms);
  const int plays = new_game_plays(game);
  expect(plays, check);
  printf("PLAY AGAIN GAME=%s WAIT_MS=%d FIRST_PRESS=%d INTRO_MS=%d PLAYS=%d\n", game->name, wait_ms,
    first_press, intro_ms, plays);
  press(UI_KEY_EXIT, 1);
  wait_for_art();
  run_for(300);
}

static int check_play_again(const char *directory) {
  static const int waits_ms[] = {0, 1500, 60000};
  use_golf_sprite_art(directory);
  ui_set_games_menu(1);
  go_to_rail(RAIL_LIVE);
  for (size_t i = 0; i < sizeof play_again_games / sizeof play_again_games[0]; i++) {
    for (size_t wait = 0; wait < sizeof waits_ms / sizeof waits_ms[0]; wait++) {
      check_play_again_after(&play_again_games[i], waits_ms[wait]);
    }
  }
  return failures ? 1 : 0;
}

#endif
