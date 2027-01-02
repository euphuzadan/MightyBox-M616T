#include "board_game.h"

#include <string.h>
#include "board_art.h"
#include "bricks_board.h"
#include "game_shared.h"
#include "golf_board.h"
#include "racer_board.h"
#include "runner_board.h"
#include "snake_board.h"
#include "tennis_board.h"
#include "ui_snake_look.h"

_Static_assert(sizeof(struct runner_game) <= GAME_BOARD_STATE_BYTES, "Runner state fits the board");
_Static_assert(sizeof(struct racer_game) <= GAME_BOARD_STATE_BYTES, "Racer state fits the board");
_Static_assert(sizeof(struct tennis_board_state) <= GAME_BOARD_STATE_BYTES,
  "Tennis state fits the board");
_Static_assert(sizeof(struct golf_match) <= GAME_BOARD_STATE_BYTES,
  "Mini golf state fits the board");
_Static_assert(sizeof(struct snake_game) <= GAME_BOARD_STATE_BYTES, "Snake state fits the board");
_Static_assert(sizeof(struct bricks_game) <= GAME_BOARD_STATE_BYTES, "Bricks state fits the board");

static int start_runner(const struct board_start *start);
static void restart_runner(uint32_t seed, int best);
static unsigned key_runner(uint32_t key);
static const void *runner_state(void);
static int start_racer(const struct board_start *start);
static unsigned key_racer(uint32_t key);
static int shift_key_of(uint32_t code);
static void restart_racer(uint32_t seed, int best);
static const void *racer_state(void);
static int start_tennis(const struct board_start *start);
static void restart_tennis(uint32_t seed, int best);
static unsigned key_tennis(uint32_t key);
static int paddle_of(uint32_t code);
static const void *tennis_state(void);
static int start_golf(const struct board_start *start);
static void restart_golf(uint32_t seed, int best);
static unsigned key_golf(uint32_t key);
static float golf_step_of(uint32_t code);
static const void *golf_state(void);
static int start_snake(const struct board_start *start);
static void restart_snake(uint32_t seed, int best);
static unsigned key_snake(uint32_t key);
static const void *snake_state(void);
static int start_bricks(const struct board_start *start);
static void restart_bricks(uint32_t seed, int best);
static unsigned key_bricks(uint32_t key);
static const void *bricks_state(void);

static const struct board_game games[] = {
  {"runner", "game:runner-sprites", sizeof(struct runner_game), start_runner, restart_runner,
    key_runner, NULL, runner_board_advance, runner_board_draw, runner_state,
    runner_board_has_art, runner_board_stop, NULL},
  {"racer", "game:racer-sprites", sizeof(struct racer_game), start_racer, restart_racer,
    key_racer, racer_board_pause, racer_board_advance, racer_board_draw, racer_state,
    racer_board_has_art, racer_board_stop, NULL},
  {"tennis", "game:tennis-sprites", sizeof(struct tennis_board_state), start_tennis,
    restart_tennis, key_tennis, tennis_board_let_go, tennis_board_advance, tennis_board_draw,
    tennis_state, tennis_board_has_art, tennis_board_stop, tennis_board_next_match},
  {"golf", "game:golf-sprites", sizeof(struct golf_match), start_golf, restart_golf, key_golf,
    golf_board_end_turn, golf_board_advance, golf_board_draw, golf_state, golf_board_has_art,
    golf_board_stop, NULL},
  {"snake", "game:snake-sprites", sizeof(struct snake_game), start_snake, restart_snake,
    key_snake, NULL, snake_board_advance, snake_board_draw, snake_state, snake_board_has_art,
    snake_board_stop, NULL},
  {"bricks", "game:bricks-sprites", sizeof(struct bricks_game), start_bricks, restart_bricks,
    key_bricks, bricks_board_end_hold, bricks_board_advance, bricks_board_draw, bricks_state,
    bricks_board_has_art, bricks_board_stop, bricks_board_next_round},
};

const struct board_game *board_game_named(const char *name) {
  for (size_t i = 0; i < sizeof games / sizeof games[0]; i++) {
    if (!strcmp(games[i].name, name)) return &games[i];
  }
  return NULL;
}

static int start_runner(const struct board_start *start) {
  struct runner_art_files art;
  board_art_read(start->art_directory, &art);
  const int failed = runner_board_start(start->width, start->height, &art);
  board_art_free(&art);
  return failed;
}

static void restart_runner(uint32_t seed, int best) {
  runner_board_restart(seed, best);
}

static unsigned key_runner(uint32_t key) {
  const int pressed_ok = (key & GAME_BOARD_KEY_CODE) == GAME_BOARD_KEY_OK &&
    !(key & GAME_BOARD_KEY_RELEASED);
  return pressed_ok ? runner_board_press() : 0;
}

static const void *runner_state(void) {
  return runner_board_game();
}

static int start_racer(const struct board_start *start) {
  struct racer_art_files art;
  const int complete = !board_art_read_racer(start->art_directory, start->width, &art);
  const int failed = racer_board_start(start->width, start->height, complete ? &art : NULL);
  board_art_free_racer(&art);
  racer_board_hints_seen((start->hints_seen & GAME_BOARD_HINT_SHIFT) != 0);
  return failed;
}

static unsigned key_racer(uint32_t key) {
  const uint32_t code = key & GAME_BOARD_KEY_CODE;
  const int shift = shift_key_of(code);
  if (key & GAME_BOARD_KEY_RELEASED) {
    racer_board_release_shift(shift);
    return 0;
  }
  if (code == GAME_BOARD_KEY_LEFT || code == GAME_BOARD_KEY_RIGHT) {
    racer_board_steer(code == GAME_BOARD_KEY_LEFT ? -1 : 1);
  }
  racer_board_press_shift(shift, (key & GAME_BOARD_KEY_SENDS_RELEASE) != 0);
  return 0;
}

static int shift_key_of(uint32_t code) {
  if (code == GAME_BOARD_KEY_UP || code == GAME_BOARD_KEY_OK) return RACER_KEY_UP;
  return code == GAME_BOARD_KEY_DOWN ? RACER_KEY_DOWN : RACER_KEY_NONE;
}

static void restart_racer(uint32_t seed, int best) {
  (void)best;
  racer_board_restart(seed);
}

static const void *racer_state(void) {
  return racer_board_game();
}

static int start_tennis(const struct board_start *start) {
  return tennis_board_start(start->width, start->height, start->art_directory);
}

static void restart_tennis(uint32_t seed, int best) {
  (void)seed;
  (void)best;
  tennis_board_restart();
}

static unsigned key_tennis(uint32_t key) {
  const uint32_t code = key & GAME_BOARD_KEY_CODE;
  const int direction = paddle_of(code);
  if (key & GAME_BOARD_KEY_RELEASED) {
    if (direction) tennis_board_release(direction);
    return 0;
  }
  if (direction) {
    tennis_board_move(direction, (key & GAME_BOARD_KEY_SENDS_RELEASE) != 0);
    return 0;
  }
  if (code == GAME_BOARD_KEY_OK) return tennis_board_swing();
  tennis_board_let_go();
  return 0;
}

static int paddle_of(uint32_t code) {
  return code == GAME_BOARD_KEY_UP ? -1 : code == GAME_BOARD_KEY_DOWN ? 1 : 0;
}

static const void *tennis_state(void) {
  return tennis_board_state();
}

static int start_golf(const struct board_start *start) {
  struct golf_art_files art;
  const int complete = !board_art_read_golf(start->art_directory, &art);
  const int failed = golf_board_start(start->width, start->height, complete ? &art : NULL);
  board_art_free_golf(&art);
  golf_board_announcer((start->hints_seen & GAME_BOARD_ANNOUNCER) != 0);
  return failed;
}

static void restart_golf(uint32_t seed, int best) {
  (void)seed;
  (void)best;
  golf_board_restart();
}

static unsigned key_golf(uint32_t key) {
  const uint32_t code = key & GAME_BOARD_KEY_CODE;
  if (code == GAME_BOARD_KEY_VOICE_SKIPPED) {
    golf_board_voice_skipped();
    return 0;
  }
  const float step = golf_step_of(code);
  if (step) {
    if (key & GAME_BOARD_KEY_RELEASED) golf_board_release_turn(step);
    else if (key & GAME_BOARD_KEY_HELD) golf_board_hold_turn(step);
    else golf_board_press_turn(step);
    return 0;
  }
  const int pressed = !(key & (GAME_BOARD_KEY_RELEASED | GAME_BOARD_KEY_HELD));
  return pressed && code == GAME_BOARD_KEY_OK ? golf_board_press() : 0;
}

static float golf_step_of(uint32_t code) {
  if (code == GAME_BOARD_KEY_LEFT) return -GOLF_AIM_STEP;
  if (code == GAME_BOARD_KEY_RIGHT) return GOLF_AIM_STEP;
  if (code == GAME_BOARD_KEY_UP) return -GOLF_AIM_FINE_STEP;
  return code == GAME_BOARD_KEY_DOWN ? GOLF_AIM_FINE_STEP : 0;
}

static const void *golf_state(void) {
  return golf_board_match();
}

static int start_snake(const struct board_start *start) {
  struct snake_art_files art;
  const int complete = !board_art_read_snake(start->art_directory, &art);
  const int failed = snake_board_start(start->width, start->height, complete ? &art : NULL);
  board_art_free_snake(&art);
  return failed;
}

static void restart_snake(uint32_t seed, int best) {
  (void)best;
  snake_board_restart(seed);
}

static unsigned key_snake(uint32_t key) {
  if (key & GAME_BOARD_KEY_RELEASED) return 0;
  const uint32_t code = key & GAME_BOARD_KEY_CODE;
  if (code == GAME_BOARD_KEY_OK) snake_board_skip_burst();
  int turned = 0;
  if (code == GAME_BOARD_KEY_UP) turned = snake_board_turn(SNAKE_UP);
  if (code == GAME_BOARD_KEY_DOWN) turned = snake_board_turn(SNAKE_DOWN);
  if (code == GAME_BOARD_KEY_LEFT) turned = snake_board_turn(SNAKE_LEFT);
  if (code == GAME_BOARD_KEY_RIGHT) turned = snake_board_turn(SNAKE_RIGHT);
  return turned && !snake_turn_crosses(snake_board_game()) ? SNAKE_BOARD_TURNED : 0;
}

static const void *snake_state(void) {
  return snake_board_game();
}

static int start_bricks(const struct board_start *start) {
  struct bricks_art_files art;
  const int complete = !board_art_read_bricks(start->art_directory, &art);
  const int failed = bricks_board_start(start->width, start->height, complete ? &art : NULL);
  board_art_free_bricks(&art);
  return failed;
}

static void restart_bricks(uint32_t seed, int best) {
  (void)seed;
  (void)best;
  bricks_board_restart();
}

static unsigned key_bricks(uint32_t key) {
  const uint32_t code = key & GAME_BOARD_KEY_CODE;
  const int direction = code == GAME_BOARD_KEY_LEFT ? -1 : code == GAME_BOARD_KEY_RIGHT ? 1 : 0;
  if (!direction) bricks_board_end_hold();
  else if (key & GAME_BOARD_KEY_RELEASED) bricks_board_release(direction);
  else bricks_board_press(direction, (key & GAME_BOARD_KEY_SENDS_RELEASE) != 0);
  return 0;
}

static const void *bricks_state(void) {
  return bricks_board_game();
}
