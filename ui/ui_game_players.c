#include "ui_game_players.h"

#define TWO_PLAYERS 0x100U
#define LEVEL_MASK 0xfU
#define SECOND_LEVEL_SHIFT 4

static struct game_players current = GAME_FOR_ONE;

static int hardness(enum game_difficulty level);
static enum game_difficulty known_level(uint32_t level);

struct game_players game_players(void) {
  return current;
}

void game_players_set(const struct game_players *players) {
  current = *players;
  game_difficulty_set((int)game_players_shared_level(players));
}

enum game_difficulty game_players_shared_level(const struct game_players *players) {
  const enum game_difficulty first = players->levels[0];
  const enum game_difficulty second = players->levels[1];
  if (players->count < GAME_PLAYERS_MOST) return first;
  return hardness(second) < hardness(first) ? second : first;
}

struct game_players game_players_offered(struct game_players players, int free_play_offered) {
  struct game_players offered = {players.count == GAME_PLAYERS_MOST ? GAME_PLAYERS_MOST : 1, {0}};
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    const enum game_difficulty level = known_level((uint32_t)players.levels[player]);
    const int dropped = level == GAME_DIFFICULTY_FREE_PLAY && !free_play_offered;
    offered.levels[player] = dropped ? GAME_DIFFICULTY_EASY : level;
  }
  return offered;
}

uint32_t game_players_pack(const struct game_players *players) {
  const uint32_t first = (uint32_t)players->levels[0];
  if (players->count < GAME_PLAYERS_MOST) return first;
  return TWO_PLAYERS | first | (uint32_t)players->levels[1] << SECOND_LEVEL_SHIFT;
}

struct game_players game_players_unpack(uint32_t packed) {
  if (!(packed & TWO_PLAYERS)) {
    const enum game_difficulty level = known_level(packed);
    return (struct game_players){1, {level, level}};
  }
  return (struct game_players){GAME_PLAYERS_MOST, {known_level(packed & LEVEL_MASK),
    known_level(packed >> SECOND_LEVEL_SHIFT & LEVEL_MASK)}};
}

static int hardness(enum game_difficulty level) {
  return level == GAME_DIFFICULTY_FREE_PLAY ? -1 : (int)level;
}

static enum game_difficulty known_level(uint32_t level) {
  return level < GAME_DIFFICULTY_COUNT ? (enum game_difficulty)level : GAME_DIFFICULTY_NORMAL;
}
