#include "board_play.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "board_game.h"
#include "ui_game_players.h"
#include "sprite_core.h"

#define REFRESH_MS 20
#define CATCH_UP_REFRESHES 5
#define POLL_US 250
#define PAUSED_POLL_US 5000
#define READER_WAIT_US 20000

struct board_clock {
  uint32_t refresh;
  uint32_t keys;
};

static const struct board_game *game;

static void take_players(const struct game_board *board);
static int board_fits(const struct game_board *board);
static int handle_command(struct game_shared *shared, struct board_clock *clock);
static void restart(struct game_shared *shared, struct board_clock *clock);
static void redraw(struct game_shared *shared, struct board_clock *clock);
static void step(struct game_shared *shared, struct board_clock *clock);
static unsigned take_keys(struct game_board *board, struct board_clock *clock);
static uint32_t pick_slot(struct game_board *board);
static void publish_state(struct game_board *board, const struct board_clock *clock,
  unsigned events);
static void publish_frame(struct game_board *board, uint32_t slot, uint32_t refresh,
  uint32_t render_us);
static uint32_t seed_now(void);
static uint64_t now_us(void);

int board_play(const char *name, const char *art_directory, struct game_shared *shared,
  volatile sig_atomic_t *stop) {
  struct game_board *board = &shared->board;
  game = board_game_named(name);
  take_players(board);
  const uint64_t load_started = now_us();
  const struct board_start start = {(int)board->width, (int)board->height, board->hints_seen,
    art_directory};
  const int started = game && board_fits(board) && !game->start(&start);
  printf("GAMES RUNNER BOARD GAME=%s WIDTH=%u HEIGHT=%u STARTED=%d ART=%d LOAD_US=%llu "
    "AT_MS=%llu\n", name,
    board->width, board->height, started, started && game->has_art(),
    (unsigned long long)(now_us() - load_started), (unsigned long long)(now_us() / 1000));
  if (!started) {
    shared->state = GAME_STATE_FAILED;
    return 3;
  }
  struct board_clock clock = {0};
  restart(shared, &clock);
  shared->state = GAME_STATE_RUNNING;
  while (!*stop) {
    if (handle_command(shared, &clock)) break;
    if (shared->state == GAME_STATE_PAUSED) {
      clock.refresh = board->refresh;
      usleep(PAUSED_POLL_US);
      continue;
    }
    if (board->refresh == clock.refresh) {
      usleep(POLL_US);
      continue;
    }
    step(shared, &clock);
  }
  shared->state = GAME_STATE_ENDED;
  return 0;
}

static void take_players(const struct game_board *board) {
  const struct game_players players = game_players_unpack(board->difficulty);
  game_players_set(&players);
}

static int board_fits(const struct game_board *board) {
  return board->width > 0 && board->height > 0 && board->width <= GAME_BOARD_WIDTH_LIMIT &&
    board->height <= GAME_BOARD_HEIGHT_LIMIT;
}

static int handle_command(struct game_shared *shared, struct board_clock *clock) {
  const uint32_t serial = shared->command_serial;
  if (serial == shared->handled_serial) return 0;
  const enum game_command command = (enum game_command)shared->command;
  shared->handled_serial = serial;
  if (command == GAME_COMMAND_QUIT) return 1;
  if (command == GAME_COMMAND_PAUSE && game->pause) game->pause();
  if (command == GAME_COMMAND_PAUSE) shared->state = GAME_STATE_PAUSED;
  if (command == GAME_COMMAND_RUN) shared->state = GAME_STATE_RUNNING;
  if (command == GAME_COMMAND_RESTART) {
    restart(shared, clock);
    shared->state = GAME_STATE_RUNNING;
  }
  if (command == GAME_COMMAND_NEXT_STAGE && game->next_stage) {
    game->next_stage();
    redraw(shared, clock);
    shared->state = GAME_STATE_RUNNING;
  }
  return 0;
}

static void restart(struct game_shared *shared, struct board_clock *clock) {
  take_players(&shared->board);
  game->restart(seed_now(), shared->board.best);
  redraw(shared, clock);
}

static void redraw(struct game_shared *shared, struct board_clock *clock) {
  struct game_board *board = &shared->board;
  clock->refresh = board->refresh;
  clock->keys = board->keys_written;
  const uint32_t slot = pick_slot(board);
  const uint64_t started = now_us();
  const struct sprite_frame frame = {board->pixels[slot], (int)board->width, (int)board->height,
    (int)board->width};
  game->draw(&frame, 0);
  publish_state(board, clock, 0);
  publish_frame(board, slot, clock->refresh, (uint32_t)(now_us() - started));
}

static void step(struct game_shared *shared, struct board_clock *clock) {
  struct game_board *board = &shared->board;
  const uint32_t refresh = board->refresh;
  const uint32_t passed = refresh - clock->refresh;
  const int refreshes = passed > CATCH_UP_REFRESHES ? CATCH_UP_REFRESHES : (int)passed;
  clock->refresh = refresh;
  const uint64_t started = now_us();
  unsigned events = take_keys(board, clock);
  events |= game->advance(refreshes * REFRESH_MS);
  const uint32_t slot = pick_slot(board);
  const struct sprite_frame frame = {board->pixels[slot], (int)board->width, (int)board->height,
    (int)board->width};
  game->draw(&frame, refreshes * REFRESH_MS);
  publish_state(board, clock, events);
  publish_frame(board, slot, refresh, (uint32_t)(now_us() - started));
}

static unsigned take_keys(struct game_board *board, struct board_clock *clock) {
  unsigned events = 0;
  const uint32_t written = board->keys_written;
  if (written - clock->keys > GAME_BOARD_KEYS) clock->keys = written - GAME_BOARD_KEYS;
  __sync_synchronize();
  while (clock->keys != written) {
    events |= game->key(board->keys[clock->keys % GAME_BOARD_KEYS]);
    clock->keys++;
  }
  return events;
}

static uint32_t pick_slot(struct game_board *board) {
  const uint32_t slot = board->front < GAME_BOARD_SLOTS ? board->front ^ 1u : 0;
  const uint64_t give_up = now_us() + READER_WAIT_US;
  __sync_synchronize();
  while (board->reading == slot && now_us() < give_up) usleep(POLL_US);
  return slot;
}

static void publish_state(struct game_board *board, const struct board_clock *clock,
  unsigned events) {
  board->state_serial++;
  __sync_synchronize();
  memcpy(board->state, game->state(), game->state_size);
  board->state_refresh = clock->refresh;
  board->state_keys = clock->keys;
  __sync_synchronize();
  board->state_serial++;
  if (!events) return;
  board->events[board->events_written % GAME_BOARD_EVENTS] = events;
  __sync_synchronize();
  board->events_written++;
}

static void publish_frame(struct game_board *board, uint32_t slot, uint32_t refresh,
  uint32_t render_us) {
  __sync_synchronize();
  board->front = slot;
  board->frame_refresh = refresh;
  board->render_us = render_us;
  __sync_synchronize();
  board->frames++;
}

static uint32_t seed_now(void) {
  return (uint32_t)now_us();
}

static uint64_t now_us(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * 1000000u + (uint64_t)now.tv_nsec / 1000u;
}
