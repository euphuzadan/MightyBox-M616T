#ifndef FREETVBOX_UI_GAME_PLAYERS_H
#define FREETVBOX_UI_GAME_PLAYERS_H

#include <stdint.h>
#include "ui_game_difficulty.h"

#define GAME_PLAYERS_MOST 2

#define GAME_FOR_ONE {1, {GAME_DIFFICULTY_NORMAL, GAME_DIFFICULTY_NORMAL}}

struct game_players {
  int count;
  enum game_difficulty levels[GAME_PLAYERS_MOST];
};

struct game_players game_players(void);
void game_players_set(const struct game_players *players);
enum game_difficulty game_players_shared_level(const struct game_players *players);
struct game_players game_players_offered(struct game_players players, int free_play_offered);
uint32_t game_players_pack(const struct game_players *players);
struct game_players game_players_unpack(uint32_t packed);

#endif
