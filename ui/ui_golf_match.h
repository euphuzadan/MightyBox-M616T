#ifndef FREETVBOX_UI_GOLF_MATCH_H
#define FREETVBOX_UI_GOLF_MATCH_H

#include <stddef.h>
#include "ui_game_players.h"
#include "ui_golf_rules.h"

#define GOLF_MATCH_HOLES GOLF_FRONT_NINE
#define GOLF_HANDOVER_MS 700
#define GOLF_SPLASH_HANDOVER_MS 1500
#define GOLF_TURN_GUARD_MS 300
#define GOLF_MATCH_ROWS 5
#define GOLF_COIN_MINE 1
#define GOLF_COIN_THEIRS 2

enum golf_match_row_kind { GOLF_ROW_HOLES, GOLF_ROW_PARS, GOLF_ROW_STROKES };

struct golf_match_row {
  enum golf_match_row_kind kind;
  int player;
};

struct golf_match {
  struct golf_game games[GAME_PLAYERS_MOST];
  int players;
  int turn;
  enum game_difficulty levels[GAME_PLAYERS_MOST];
  int handover_ms;
  int guard_ms;
};

void golf_match_start(struct golf_match *match, const struct game_players *players);
void golf_match_start_hole(struct golf_match *match, int hole);
struct golf_game *golf_match_game(struct golf_match *match);
enum golf_event golf_match_advance(struct golf_match *match, int elapsed_ms);
enum golf_event golf_match_hit(struct golf_match *match);
enum golf_event golf_match_continue(struct golf_match *match);
int golf_match_takes_aim(const struct golf_match *match);
int golf_match_player_to_play(const struct golf_match *match);
const struct golf_game *golf_match_waiting_ball(const struct golf_match *match);
int golf_match_holes(const struct golf_match *match);
int golf_match_par(const struct golf_match *match, int player, int hole);
int golf_match_same_pars(const struct golf_match *match);
int golf_match_stars(const struct golf_match *match, int player, int hole);
int golf_match_has_coin(const struct golf_match *match, int player, int hole);
int golf_match_strokes(const struct golf_match *match, int player, int holes);
int golf_match_over_par(const struct golf_match *match, int player, int holes);
int golf_match_leader(const struct golf_match *match, int holes);
int golf_match_rows(const struct golf_match *match, struct golf_match_row *rows);
void golf_match_describe_leader(const struct golf_match *match, int holes, char *out, size_t size);
void golf_match_describe_over_par(int over_par, char *out, size_t size);
int golf_match_fits(const struct golf_match *match);

#endif
