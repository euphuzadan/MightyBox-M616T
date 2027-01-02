#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_golf_match.h"

static int for_two(const struct golf_match *match);
static enum golf_event advance_turns(struct golf_match *match, int elapsed_ms);
static void rest_ball(struct golf_game *game, int elapsed_ms);
static void stop_in_play(struct golf_match *match, enum golf_event event, float aim_degrees);
static enum golf_event end_hole(struct golf_match *match);
static enum golf_event change_turn(struct golf_match *match);
static void begin_hole(struct golf_match *match);
static void keep_coin(struct golf_match *match);
static struct golf_game *other_game(struct golf_match *match);
static int count_down(int *timer, int elapsed_ms);

void golf_match_start(struct golf_match *match, const struct game_players *players) {
  memset(match, 0, sizeof *match);
  match->players = players->count < GAME_PLAYERS_MOST ? 1 : GAME_PLAYERS_MOST;
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    match->levels[player] = players->levels[player];
    golf_start(&match->games[player]);
  }
}

void golf_match_start_hole(struct golf_match *match, int hole) {
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    golf_start_hole(&match->games[player], golf_hole_at(hole));
    match->games[player].hole = hole;
  }
  if (for_two(match)) begin_hole(match);
}

struct golf_game *golf_match_game(struct golf_match *match) {
  return &match->games[match->turn];
}

enum golf_event golf_match_advance(struct golf_match *match, int elapsed_ms) {
  if (!for_two(match)) return golf_advance(&match->games[0], elapsed_ms);
  return advance_turns(match, elapsed_ms);
}

enum golf_event golf_match_hit(struct golf_match *match) {
  return golf_match_takes_aim(match) ? golf_hit(golf_match_game(match)) : GOLF_NOTHING;
}

enum golf_event golf_match_continue(struct golf_match *match) {
  const enum golf_event event = golf_continue(golf_match_game(match));
  if (event == GOLF_NEXT_HOLE && for_two(match)) begin_hole(match);
  return event;
}

int golf_match_takes_aim(const struct golf_match *match) {
  return match->guard_ms <= 0;
}

int golf_match_player_to_play(const struct golf_match *match) {
  const enum golf_phase phase = match->games[match->turn].phase;
  if (!for_two(match) || phase == GOLF_PROGRESS || phase == GOLF_OVER) return 0;
  return match->turn + 1;
}

const struct golf_game *golf_match_waiting_ball(const struct golf_match *match) {
  if (!for_two(match)) return NULL;
  const struct golf_game *other = &match->games[!match->turn];
  return other->phase == GOLF_AIMING && other->strokes[other->hole] ? other : NULL;
}

int golf_match_holes(const struct golf_match *match) {
  return for_two(match) ? GOLF_MATCH_HOLES : GOLF_HOLES;
}

int golf_match_par(const struct golf_match *match, int player, int hole) {
  if (!for_two(match)) return golf_par(hole);
  return golf_hole_at(hole)->par + (match->levels[player] == GAME_DIFFICULTY_EASY);
}

int golf_match_same_pars(const struct golf_match *match) {
  return golf_match_par(match, 0, 0) == golf_match_par(match, 1, 0);
}

int golf_match_stars(const struct golf_match *match, int player, int hole) {
  const struct golf_game *game = &match->games[player];
  return golf_stars(game->strokes[hole], golf_match_par(match, player, hole), game->holed[hole]);
}

int golf_match_has_coin(const struct golf_match *match, int player, int hole) {
  const struct golf_game *game = &match->games[player];
  return game->coins[hole] == GOLF_COIN_MINE && game->holed[hole] &&
    game->strokes[hole] <= golf_match_par(match, player, hole);
}

int golf_match_strokes(const struct golf_match *match, int player, int holes) {
  return golf_strokes_between(&match->games[player], 0, holes);
}

int golf_match_over_par(const struct golf_match *match, int player, int holes) {
  int over = golf_match_strokes(match, player, holes);
  for (int hole = 0; hole < holes; hole++) over -= golf_match_par(match, player, hole);
  return over;
}

int golf_match_leader(const struct golf_match *match, int holes) {
  const int first = golf_match_over_par(match, 0, holes);
  const int second = golf_match_over_par(match, 1, holes);
  return first == second ? 0 : first < second ? 1 : 2;
}

int golf_match_rows(const struct golf_match *match, struct golf_match_row *rows) {
  int count = 0;
  rows[count++] = (struct golf_match_row){GOLF_ROW_HOLES, 0};
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    const int own_par = !player || !golf_match_same_pars(match);
    if (own_par) rows[count++] = (struct golf_match_row){GOLF_ROW_PARS, player};
    rows[count++] = (struct golf_match_row){GOLF_ROW_STROKES, player};
  }
  return count;
}

void golf_match_describe_leader(const struct golf_match *match, int holes, char *out,
  size_t size) {
  const int leader = golf_match_leader(match, holes);
  const int ahead = abs(golf_match_over_par(match, 0, holes) - golf_match_over_par(match, 1, holes));
  if (leader) snprintf(out, size, "Player %d leads by %d", leader, ahead);
  else snprintf(out, size, "level scores");
}

void golf_match_describe_over_par(int over_par, char *out, size_t size) {
  if (over_par > 0) snprintf(out, size, "+%d", over_par);
  else if (over_par < 0) snprintf(out, size, "\xe2\x88\x92%d", -over_par);
  else snprintf(out, size, "0");
}

int golf_match_fits(const struct golf_match *match) {
  if (match->players < 1 || match->players > GAME_PLAYERS_MOST) return 0;
  if (match->turn < 0 || match->turn >= match->players) return 0;
  for (int player = 0; player < match->players; player++) {
    const struct golf_game *game = &match->games[player];
    const int fits = game->hole >= 0 && game->hole < GOLF_HOLES && game->phase >= GOLF_AIMING &&
      game->phase <= GOLF_OVER && game->power_ms >= 0 && game->power_ms <= GOLF_POWER_MS;
    if (!fits) return 0;
  }
  return 1;
}

static int for_two(const struct golf_match *match) {
  return match->players == GAME_PLAYERS_MOST;
}

static enum golf_event advance_turns(struct golf_match *match, int elapsed_ms) {
  struct golf_game *game = golf_match_game(match);
  struct golf_game *other = other_game(match);
  if (other->phase == GOLF_AIMING) rest_ball(other, elapsed_ms);
  count_down(&match->guard_ms, elapsed_ms);
  if (match->handover_ms > 0) {
    rest_ball(game, elapsed_ms);
    return count_down(&match->handover_ms, elapsed_ms) ? GOLF_NOTHING : change_turn(match);
  }
  const float aim_degrees = game->aim_degrees;
  const int was_rolling = game->phase == GOLF_ROLLING;
  const enum golf_event event = golf_advance(game, elapsed_ms);
  keep_coin(match);
  if (was_rolling && game->phase == GOLF_AIMING) stop_in_play(match, event, aim_degrees);
  if (event == GOLF_PROGRESS_SHOWN) return end_hole(match);
  if (event == GOLF_NEXT_HOLE) begin_hole(match);
  return event;
}

static void rest_ball(struct golf_game *game, int elapsed_ms) {
  struct golf_game resting = *game;
  resting.phase = GOLF_AIMING;
  golf_advance(&resting, elapsed_ms);
  game->ball_x = resting.ball_x;
  game->ball_y = resting.ball_y;
  game->clock_ms = resting.clock_ms;
  game->carry_ms = resting.carry_ms;
}

static void stop_in_play(struct golf_match *match, enum golf_event event, float aim_degrees) {
  struct golf_game *game = golf_match_game(match);
  if (match->levels[match->turn] == GAME_DIFFICULTY_HARD) game->aim_degrees = aim_degrees;
  if (other_game(match)->phase != GOLF_AIMING) return;
  game->phase = GOLF_ROLLING;
  match->handover_ms = event == GOLF_SPLASH ? GOLF_SPLASH_HANDOVER_MS : GOLF_HANDOVER_MS;
}

static enum golf_event end_hole(struct golf_match *match) {
  struct golf_game *game = golf_match_game(match);
  struct golf_game *other = other_game(match);
  if (other->phase == GOLF_AIMING) return change_turn(match);
  if (game->hole + 1 < GOLF_MATCH_HOLES) return GOLF_PROGRESS_SHOWN;
  game->phase = GOLF_OVER;
  other->phase = GOLF_OVER;
  return GOLF_ROUND_OVER;
}

static enum golf_event change_turn(struct golf_match *match) {
  struct golf_game *game = golf_match_game(match);
  if (game->phase == GOLF_ROLLING) game->phase = GOLF_AIMING;
  match->turn = !match->turn;
  match->handover_ms = 0;
  match->guard_ms = GOLF_TURN_GUARD_MS;
  golf_match_game(match)->power_ms = 0;
  return GOLF_TURN_CHANGED;
}

static void begin_hole(struct golf_match *match) {
  golf_continue(other_game(match));
  match->turn = golf_match_game(match)->hole % GAME_PLAYERS_MOST;
  match->handover_ms = 0;
  match->guard_ms = GOLF_TURN_GUARD_MS;
}

static void keep_coin(struct golf_match *match) {
  const struct golf_game *game = golf_match_game(match);
  struct golf_game *other = other_game(match);
  const int hole = game->hole;
  if (game->coins[hole] == GOLF_COIN_MINE && !other->coins[hole]) {
    other->coins[hole] = GOLF_COIN_THEIRS;
  }
}

static struct golf_game *other_game(struct golf_match *match) {
  return &match->games[!match->turn];
}

static int count_down(int *timer, int elapsed_ms) {
  *timer = *timer > elapsed_ms ? *timer - elapsed_ms : 0;
  return *timer;
}
