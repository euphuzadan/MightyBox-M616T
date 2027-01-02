#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_game.h"
#include "game_art_pack_files.h"
#include "game_shared.h"
#include "golf_board.h"
#include "ui_game_difficulty.h"

#define FRAME_MS 20
#define FRAME_LIMIT 60000
#define PICTURE_EVERY 7
#define HASH_START 14695981039346656037ULL
#define HASH_PRIME 1099511628211ULL

struct hashes {
  uint64_t state;
  uint64_t events;
  uint64_t picture;
};

static const uint32_t arrows[] = {GAME_BOARD_KEY_LEFT, GAME_BOARD_KEY_RIGHT, GAME_BOARD_KEY_UP,
  GAME_BOARD_KEY_DOWN};
static uint32_t random_state;

static int play_round(int level, int width, int height, int painted);
static unsigned press_keys(const struct board_game *game);
static uint32_t next_random(uint32_t limit);
static uint64_t hash(uint64_t before, const void *bytes, size_t size);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  int failed = 0;
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    for (int painted = 0; painted < 2; painted++) {
      failed |= play_round(level, 900, 540, painted);
      if (level == GAME_DIFFICULTY_NORMAL) failed |= play_round(level, 1350, 810, painted);
    }
  }
  return failed;
}

static int play_round(int level, int width, int height, int painted) {
  const struct board_game *game = board_game_named("golf");
  const struct board_start start = {width, height, GAME_BOARD_ANNOUNCER,
    painted ? GAME_ART_PACK_HOST_DIRECTORY : NULL};
  const size_t count = (size_t)width * (size_t)height;
  uint32_t *pixels = calloc(count, sizeof *pixels);
  const struct sprite_frame frame = {pixels, width, height, width};
  struct hashes hashes = {HASH_START, HASH_START, HASH_START};
  random_state = 20261231u + (uint32_t)level;
  game_difficulty_set(level);
  if (!pixels || game->start(&start) || game->has_art() != painted) {
    printf("GOLF FIXED KEYS LEVEL=%d WIDTH=%d PAINTED=%d FAILED\n", level, width, painted);
    return 1;
  }
  game->restart(1, 0);
  int frames = 0;
  for (; frames < FRAME_LIMIT && golf_board_game()->phase != GOLF_OVER; frames++) {
    unsigned events = press_keys(game);
    events |= game->advance(FRAME_MS);
    game->draw(&frame, FRAME_MS);
    const struct golf_game *state = golf_board_game();
    hashes.state = hash(hashes.state, &state->hole, sizeof state->hole);
    hashes.state = hash(hashes.state, &state->strokes, offsetof(struct golf_game, phase) -
      offsetof(struct golf_game, strokes) + sizeof state->phase);
    hashes.events = hash(hashes.events, &events, sizeof events);
    if (frames % PICTURE_EVERY) continue;
    hashes.picture = hash(hashes.picture, pixels, count * sizeof *pixels);
  }
  const struct golf_game *end = golf_board_game();
  int holed = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) holed += end->holed[hole];
  printf("GOLF FIXED KEYS LEVEL=%d WIDTH=%d PAINTED=%d FRAMES=%d OVER=%d STROKES=%d HOLED=%d "
    "STATE=%016llx EVENTS=%016llx PICTURE=%016llx\n", level, width, painted, frames,
    end->phase == GOLF_OVER, golf_strokes_between(end, 0, GOLF_HOLES), holed,
    (unsigned long long)hashes.state, (unsigned long long)hashes.events,
    (unsigned long long)hashes.picture);
  const int over = end->phase == GOLF_OVER;
  game->stop();
  free(pixels);
  return !over;
}

static unsigned press_keys(const struct board_game *game) {
  static uint32_t held;
  static int held_frames;
  if (held_frames > 0) {
    if (--held_frames) return game->key(held | GAME_BOARD_KEY_HELD | GAME_BOARD_KEY_SENDS_RELEASE);
    return game->key(held | GAME_BOARD_KEY_RELEASED | GAME_BOARD_KEY_SENDS_RELEASE);
  }
  if (!next_random(40)) return game->key(GAME_BOARD_KEY_OK | GAME_BOARD_KEY_SENDS_RELEASE);
  if (!next_random(500)) return game->key(GAME_BOARD_KEY_VOICE_SKIPPED);
  if (!next_random(700)) game->pause();
  if (next_random(90)) return 0;
  held = arrows[next_random(sizeof arrows / sizeof *arrows)];
  held_frames = (int)next_random(30);
  return game->key(held | GAME_BOARD_KEY_SENDS_RELEASE);
}

static uint32_t next_random(uint32_t limit) {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state % limit;
}

static uint64_t hash(uint64_t before, const void *bytes, size_t size) {
  const uint32_t *words = bytes;
  uint64_t now = before;
  for (size_t i = 0; i < size / sizeof *words; i++) now = (now ^ words[i]) * HASH_PRIME;
  return now;
}
