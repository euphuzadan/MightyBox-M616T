#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "golf_shots.h"
#include "ui_bricks_rules.h"
#include "ui_game_difficulty.h"
#include "ui_snake_fence.h"
#include "ui_golf_rules.h"
#include "ui_hold_rules.h"
#include "ui_racer_rules.h"
#include "ui_runner_rules.h"
#include "ui_snake_gems.h"
#include "ui_snake_rules.h"
#include "ui_tennis_rules.h"

#define FRAME_MS 20
#define GOLF_RANDOM_SHOTS 4000
#define GOLF_LONGEST_ROLL_MS 15000
#define GOLF_PAR_LEAST 54
#define GOLF_PAR_MOST 58
#define GOLF_OK_LEAST_NOTCH 12
#define GOLF_OK_MOST_NOTCH 32
#define GOLF_OK_PLAYERS 50
#define GOLF_ALL_PHASES_MS 24000
#define GOLF_OK_SHARE 0.75f
#define GOLF_BOARD_MARGIN 20.0f
#define GOLF_LANE_GAP_CELLS 5
#define RUNNER_SEEDS 50
#define RUNNER_HORIZON_MS 1500
#define RUNNER_RESPAWN_SEEDS 10
#define RUNNER_AIR_FLOOR_MS 250
#define RUNNER_COURSE_METRES 16000
#define RUNNER_STEP_MS 4
#define RUNNER_WIDEST_WINDOW_MS 600
#define RUNNER_WORKERS 12
#define RUNNER_LOSS (RUNNER_LIFE_LOST | RUNNER_SHIELD_BROKEN)
#define RUNNER_NOTICE_SECONDS 0.4f
#define RUNNER_COURSE_AHEAD 160.0f
#define RUNNER_DECK_LESSON 1500
#define RUNNER_PAD_LESSON 2000
#define RUNNER_FLYER_LESSON 1000
#define RUNNER_PORTAL_LESSON 3000
#define RUNNER_LESSON_REACH 1000
#define RUNNER_PAIR_MS 10000
#define RUNNER_ROPES_MS 20000
#define RUNNER_FUZZ_METRES 4000
#define RUNNER_FUZZ_ONE_IN 6
#define RUNNER_FLYER_STILL 0.3f
#define RUNNER_FLYER_WINDOW 0.5f
#define RUNNER_FLYER_DECIDE 0.55f
#define RUNNER_FLYER_FINAL 0.1f
#define RUNNER_FLYER_OVERHEAD 100.0f
#define RUNNER_FLYER_PHASES 9
#define RUNNER_FLYER_SPAWNS 200
#define RUNNER_FLYER_PASS_MS 4000
#define RUNNER_LAST_METRES 16000
#define RUNNER_MISS_PRESS_MS 100
#define RUNNER_GOOD_MISS 20
#define RUNNER_EXPERT_MISS 100
#define RUNNER_GOOD_SHORTEST 3000
#define RUNNER_GOOD_LONGEST 9000
#define RUNNER_EXPERT_CAP 40000
#define RUNNER_EXPERT_PAST_CAP 5
#define TENNIS_STEP_MS 4
#define RIVAL_SEEDS 12
#define SLICE_SEEDS 200
#define SLICE_WIN_SHARE_MOST 0.6f
#define SLICE_WIN_SHARE_EVER 0.8f
#define SMASH_SLICE_WIN_SHARE_EVER 0.9f
#define RIVAL_STEPS 1500
#define RIVAL_PLAY_SEEDS 40
#define RIVAL_PLAY_MS 180000
#define RIVAL_PLAY_GROWTH 9
#define BRICKS_COST_FRAMES 10000
#define BRICKS_COST_SECONDS 4.0
#define RACER_SEEDS 20
#define RACER_DRIVE_METRES 30000
#define RACER_RANDOM_MS 600000
#define RACER_CHIP_SPACING 0.25f
#define RACER_WINDOW_SLACK 0.9f
#define RACER_CLEAR_SLACK 0.1f
#define RACER_LAG_FRAMES 15
#define RACER_END_STAGE 60
#define RACER_BUSY_SECONDS 2.0f

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void fence_every_side(struct snake_game *game) {
  game->fence = (struct snake_fence){.sides = SNAKE_SIDES_ALL, .gems = SNAKE_CELLS,
    .gems_left = SNAKE_CELLS};
}

static void test_snake_start(void) {
  struct snake_game game;
  snake_start(&game, 7);
  expect(game.length == SNAKE_START_LENGTH, "snake starts three long");
  expect(game.heading == SNAKE_RIGHT, "snake starts heading right");
  expect(!snake_occupied(&game, game.food), "food is never under the snake");
}

static void test_snake_turns(void) {
  struct snake_game game;
  snake_start(&game, 7);
  expect(!snake_turn(&game, SNAKE_LEFT) && game.turn_count == 0,
    "reversing is ignored and reports no turn");
  expect(!snake_turn(&game, SNAKE_RIGHT), "pressing the current heading reports no turn");
  expect(snake_turn(&game, SNAKE_UP), "a new direction reports a turn");
  expect(!snake_turn(&game, SNAKE_UP), "pressing the queued direction again reports no turn");
  expect(snake_turn(&game, SNAKE_LEFT), "a second quick turn reports a turn");
  expect(!snake_turn(&game, SNAKE_DOWN) && game.turn_count == SNAKE_TURN_QUEUE,
    "two quick turns queue, a third is dropped and reports no turn");
  const struct snake_cell head = game.body[0];
  game.food = (struct snake_cell){0, 0};
  snake_step(&game);
  expect(game.body[0].x == head.x && game.body[0].y == head.y - 1, "first queued turn applies");
  snake_step(&game);
  expect(game.body[0].x == head.x - 1, "second queued turn applies next step");
}

static void test_snake_eats(void) {
  struct snake_game game;
  snake_start(&game, 7);
  game.food = (struct snake_cell){(int8_t)(game.body[0].x + 1), game.body[0].y};
  game.food_kind = SNAKE_FOOD_YELLOW;
  expect(snake_step(&game) == SNAKE_ATE, "eating reports an event");
  snake_step(&game);
  expect(game.length == SNAKE_START_LENGTH + 1, "yellow adds one cell");
  game.food = (struct snake_cell){(int8_t)(game.body[0].x + 1), game.body[0].y};
  game.food_kind = SNAKE_FOOD_ORANGE;
  const int step_before = game.step_ms;
  snake_step(&game);
  for (int i = 0; i < 3; i++) snake_step(&game);
  expect(game.length == SNAKE_START_LENGTH + 4, "orange adds three cells");
  expect(game.step_ms < step_before, "orange makes steps shorter");
}

static void test_snake_steps_match_frames(void) {
  struct snake_game game;
  snake_start(&game, 7);
  int whole_frames = game.step_ms % FRAME_MS == 0;
  for (int orange = 0; orange < 8; orange++) {
    game.food = (struct snake_cell){(int8_t)(game.body[0].x + 1), game.body[0].y};
    game.food_kind = SNAKE_FOOD_ORANGE;
    snake_step(&game);
    whole_frames = whole_frames && game.step_ms % FRAME_MS == 0;
  }
  expect(whole_frames, "every snake step lasts a whole number of 50 Hz frames");
}

static void test_snake_start_wait(void) {
  struct snake_game game;
  snake_start(&game, 7);
  snake_pass_time(&game, SNAKE_START_WAIT_MS - FRAME_MS);
  expect(!snake_step_due(&game), "the line waits while the board springs in");
  snake_pass_time(&game, FRAME_MS + game.step_ms - FRAME_MS);
  expect(!snake_step_due(&game), "the first step waits a whole step after the start wait");
  snake_pass_time(&game, FRAME_MS);
  expect(snake_step_due(&game) && !snake_step_due(&game), "one step falls due at a time");
  snake_pass_time(&game, 2 * game.step_ms);
  expect(snake_step_due(&game) && snake_step_due(&game), "late frames catch up whole steps");
  game.over = 1;
  snake_pass_time(&game, game.step_ms);
  expect(!snake_step_due(&game), "no steps after the round ends");
}

static void test_snake_crashes(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  game.lives = 1;
  game.bumpers = 0;
  game.food = (struct snake_cell){0, 0};
  enum snake_event event = SNAKE_MOVED;
  for (int i = 0; i < SNAKE_COLUMNS && event != SNAKE_CRASHED; i++) event = snake_step(&game);
  expect(event == SNAKE_CRASHED && game.over, "the edge on the last life ends the round");
  snake_start(&game, 7);
  fence_every_side(&game);
  game.lives = 1;
  game.length = 5;
  game.body[3] = (struct snake_cell){(int8_t)(game.body[0].x + 1), game.body[0].y};
  game.body[4] = (struct snake_cell){(int8_t)(game.body[0].x + 1), (int8_t)(game.body[0].y + 1)};
  game.food = (struct snake_cell){0, 0};
  expect(snake_step(&game) == SNAKE_CRASHED, "running into the line ends the round");
  snake_start(&game, 7);
  fence_every_side(&game);
  game.body[0] = (struct snake_cell){5, 5};
  game.body[1] = (struct snake_cell){5, 6};
  game.body[2] = (struct snake_cell){6, 6};
  game.length = 4;
  game.body[3] = (struct snake_cell){6, 5};
  game.heading = SNAKE_RIGHT;
  game.food = (struct snake_cell){0, 0};
  expect(snake_step(&game) == SNAKE_MOVED, "moving into the cell the tail leaves is safe");
}

static void open_rival(struct snake_game *game, int index, const struct snake_cell *body,
  int length, enum snake_direction heading) {
  struct snake_rival *rival = &game->rivals[index];
  memcpy(rival->body, body, sizeof body[0] * (size_t)length);
  rival->length = length;
  rival->growth = 0;
  rival->heading = heading;
  rival->state = SNAKE_RIVAL_ACTIVE;
  rival->mood = SNAKE_RIVAL_CAREFUL;
  rival->alert_steps = SNAKE_CELLS;
}

static void place_player(struct snake_game *game, const struct snake_cell *body, int length) {
  memcpy(game->body, body, sizeof body[0] * (size_t)length);
  game->length = length;
  game->heading = SNAKE_RIGHT;
  game->turn_count = 0;
}

static void test_snake_rival_arrival(void) {
  expect(snake_rivals_due(10) == 0, "no rival before Level 12");
  expect(snake_rivals_due(11) == 1 && snake_rivals_due(23) == 1, "one rival from Level 12");
  expect(snake_rivals_due(24) == 2, "a second rival from Level 25");
  struct snake_game game;
  snake_start(&game, 7);
  for (int i = 0; i < 5; i++) snake_step(&game);
  expect(game.rivals[0].state == SNAKE_RIVAL_ABSENT, "a first-time game has no rival");
  snake_start(&game, 7);
  game.foods_eaten = 11;
  game.food = (struct snake_cell){0, 0};
  snake_rival_step(&game);
  const struct snake_rival *rival = &game.rivals[0];
  expect(rival->state == SNAKE_RIVAL_WARNING && (game.extras & SNAKE_RIVAL_WARNED),
    "Level 12 starts the rival warning");
  expect(game.rivals[1].state == SNAKE_RIVAL_ABSENT, "the second rival waits for Level 25");
  const int border = rival->entry.x == 0 || rival->entry.y == 0 ||
    rival->entry.x == SNAKE_COLUMNS - 1 || rival->entry.y == SNAKE_ROWS - 1;
  expect(border && rival->entry.x == SNAKE_COLUMNS - 1, "the rival enters at the far border");
  int steps = 0;
  while (rival->state == SNAKE_RIVAL_WARNING && steps < 20) {
    snake_rival_step(&game);
    steps++;
  }
  const int rival_ms = snake_rival_step_ms(&game);
  expect(steps * rival_ms >= SNAKE_RIVAL_WARNING_MS &&
    (steps - 1) * rival_ms < SNAKE_RIVAL_WARNING_MS, "the warning lasts about 1.2 s");
  expect(rival->state == SNAKE_RIVAL_ACTIVE && rival->length == 1, "the rival enters");
  for (int i = 0; i < SNAKE_RIVAL_START_LENGTH - 1; i++) snake_rival_step(&game);
  expect(rival->length == SNAKE_RIVAL_START_LENGTH, "the rival grows to three cells");
  snake_start(&game, 7);
  game.foods_eaten = 11;
  snake_rival_step(&game);
  const struct snake_cell hatch = game.rivals[0].entry;
  game.food = (struct snake_cell){1, hatch.y};
  while (game.rivals[0].state == SNAKE_RIVAL_WARNING) snake_rival_step(&game);
  snake_rival_step(&game);
  expect(rival->body[0].x == SNAKE_COLUMNS - 2 && rival->body[0].y == hatch.y,
    "a new rival moves into the board, not out through the edge beside its hatch");
}

static void test_snake_rival_pace(void) {
  struct snake_game game;
  snake_start(&game, 7);
  game.wait_ms = 0;
  game.food = (struct snake_cell){0, 0};
  const int rival_ms = snake_rival_step_ms(&game);
  expect(rival_ms * SNAKE_RIVAL_PACE_BOTTOM <= game.step_ms * SNAKE_RIVAL_PACE_TOP &&
    rival_ms * SNAKE_RIVAL_PACE_BOTTOM > game.step_ms * SNAKE_RIVAL_PACE_TOP -
    SNAKE_RIVAL_PACE_BOTTOM, "a rival step lasts four thirds of a player step");
  int player_steps = 0;
  int rival_steps = 0;
  int last_rival = -1;
  int even = 1;
  for (int spent = FRAME_MS; spent <= 12 * rival_ms + FRAME_MS; spent += FRAME_MS) {
    snake_pass_time(&game, FRAME_MS);
    while (snake_step_due(&game)) player_steps++;
    while (snake_rival_step_due(&game)) {
      rival_steps++;
      if (last_rival >= 0) even = even && spent - last_rival <= rival_ms + FRAME_MS;
      last_rival = spent;
    }
  }
  expect(rival_steps == 12, "rival steps come on their own steady clock");
  expect(even, "no rival step waits a beat");
  expect(rival_steps * SNAKE_RIVAL_PACE_TOP <= player_steps * SNAKE_RIVAL_PACE_BOTTOM + 1,
    "rivals move three cells for every four of the player, as before");
  game.bump_ms = SNAKE_BUMP_MS;
  const int before = game.rival_pending_ms;
  snake_pass_time(&game, SNAKE_BUMP_MS);
  expect(game.rival_pending_ms == before + SNAKE_BUMP_MS && game.pending_ms < game.step_ms + 1,
    "rivals keep moving while the snake bumps");
  game.wait_ms = SNAKE_START_WAIT_MS;
  const int waiting = game.rival_pending_ms;
  snake_pass_time(&game, FRAME_MS);
  expect(game.rival_pending_ms == waiting, "rivals wait while the snake waits to start");
}

static void test_snake_rival_safe_moves(void) {
  for (uint32_t seed = 1; seed <= RIVAL_SEEDS; seed++) {
    struct snake_game game;
    snake_start(&game, seed);
    const struct snake_cell player[] = {{10, 6}, {0, 2}, {15, 12}};
    place_player(&game, player, 3);
    game.food = (struct snake_cell){20, 12};
    const struct snake_cell rival[] = {{0, 1}, {1, 1}, {2, 1}};
    open_rival(&game, 0, rival, 3, SNAKE_LEFT);
    fence_every_side(&game);
    snake_rival_step(&game);
    const struct snake_cell head = game.rivals[0].body[0];
    expect(head.x == 0 && head.y == 0, "the rival takes the one safe move");
    snake_start(&game, seed);
    const struct snake_cell walls[] = {{20, 10}, {2, 2}, {1, 3}, {2, 4}, {3, 2}, {15, 12}};
    place_player(&game, walls, 6);
    game.food = (struct snake_cell){2, 3};
    const struct snake_cell corridor[] = {{3, 3}, {3, 4}, {3, 5}};
    open_rival(&game, 0, corridor, 3, SNAKE_UP);
    snake_rival_step(&game);
    const struct snake_cell turned = game.rivals[0].body[0];
    expect(turned.x == 4 && turned.y == 3, "the rival skips a pocket too small for it");
  }
}

static int rival_cells_clash(const struct snake_game *game) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game->rivals[r];
    if (rival->state != SNAKE_RIVAL_ACTIVE) continue;
    for (int i = 0; i < rival->length; i++) {
      const struct snake_cell cell = rival->body[i];
      const int outside = cell.x < 0 || cell.y < 0 || cell.x >= SNAKE_COLUMNS ||
        cell.y >= SNAKE_ROWS;
      if (outside || snake_occupied(game, cell)) return 1;
      for (int other = 0; other < SNAKE_RIVALS; other++) {
        const struct snake_rival *next = &game->rivals[other];
        if (other == r || next->state != SNAKE_RIVAL_ACTIVE) continue;
        for (int j = 0; j < next->length; j++) {
          if (next->body[j].x == cell.x && next->body[j].y == cell.y) return 1;
        }
      }
    }
  }
  return 0;
}

static int food_clashes(const struct snake_game *game) {
  return snake_occupied(game, game->food) || snake_rival_at(game, game->food) ||
    snake_bonus_at(game, game->food);
}

static void steer_at_random(struct snake_game *game, uint32_t *roll) {
  *roll = *roll * 1103515245u + 12345u;
  if ((*roll >> 16) % 3) return;
  snake_turn(game, (enum snake_direction)((*roll >> 20) % 4));
}

static void test_snake_rivals_seeded(void) {
  int same = 1;
  int clean = 1;
  int broke = 0;
  for (uint32_t seed = 1; seed <= RIVAL_SEEDS; seed++) {
    struct snake_game one;
    struct snake_game two;
    snake_start(&one, seed);
    snake_start(&two, seed);
    one.foods_eaten = two.foods_eaten = 24;
    uint32_t roll_one = seed;
    uint32_t roll_two = seed;
    for (int step = 0; step < RIVAL_STEPS; step++) {
      if (one.over) {
        snake_start(&one, seed + (uint32_t)step);
        snake_start(&two, seed + (uint32_t)step);
        one.foods_eaten = two.foods_eaten = 24;
      }
      steer_at_random(&one, &roll_one);
      steer_at_random(&two, &roll_two);
      snake_step(&one);
      snake_step(&two);
      if (step % SNAKE_RIVAL_PACE_TOP != SNAKE_RIVAL_PACE_TOP - 1) {
        snake_rival_step(&one);
        snake_rival_step(&two);
        broke += (one.extras & SNAKE_RIVAL_BROKE) != 0;
      }
      same = same && !memcmp(one.rivals, two.rivals, sizeof one.rivals) &&
        one.bonus_count == two.bonus_count && one.food.x == two.food.x && one.over == two.over;
      clean = clean && !rival_cells_clash(&one) && (one.over || !food_clashes(&one));
    }
  }
  expect(same, "rivals move the same way for the same seed");
  expect(clean, "rivals never overlap the line, each other, the edge or the chip");
  expect(broke > 0, "rivals break up during long play");
}

static struct snake_cell rival_after_step(unsigned fenced, struct snake_cell food) {
  struct snake_game game;
  snake_start(&game, 9);
  game.foods_eaten = 13;
  game.food = food;
  game.fence = (struct snake_fence){.sides = fenced, .gems = SNAKE_CELLS,
    .gems_left = SNAKE_CELLS};
  const struct snake_cell rival[] = {{0, 2}, {1, 2}, {2, 2}, {3, 2}};
  open_rival(&game, 0, rival, 4, SNAKE_LEFT);
  snake_rival_step(&game);
  expect(!(game.extras & SNAKE_CROSSED), "a rival at the edge plays no crossing tick");
  return game.rivals[0].body[0];
}

static void test_snake_rival_uses_edges(void) {
  const struct snake_cell far_gem = {SNAKE_COLUMNS - 2, 2};
  const struct snake_cell crossed = rival_after_step(0, far_gem);
  expect(crossed.x == SNAKE_COLUMNS - 1 && crossed.y == 2,
    "a rival goes through an open edge when that is the short way to the gem");
  const struct snake_cell kept_in = rival_after_step(SNAKE_SIDES_ACROSS, far_gem);
  expect(kept_in.x == 0 && kept_in.y != 2, "a rival turns away from a live fence");
}

static int breaks_at_a_wall(enum snake_rival_mood mood, int alert_steps, int player_head) {
  int broke = 0;
  for (uint32_t seed = 1; seed <= RIVAL_SEEDS * 10; seed++) {
    struct snake_game game;
    snake_start(&game, seed);
    game.foods_eaten = 13;
    game.food = (struct snake_cell){6, 2};
    const struct snake_cell head_first[] = {{12, 6}, {12, 7}, {12, 8}, {12, 9}};
    const struct snake_cell middle[] = {{12, 4}, {12, 5}, {12, 6}, {12, 7}};
    place_player(&game, player_head ? head_first : middle, 4);
    const struct snake_cell rival[] = {{11, 6}, {10, 6}, {9, 6}, {8, 6}};
    open_rival(&game, 0, rival, 4, SNAKE_RIGHT);
    game.rivals[0].mood = mood;
    game.rivals[0].mood_steps = 4;
    game.rivals[0].alert_steps = alert_steps;
    snake_rival_step(&game);
    broke += (game.extras & SNAKE_RIVAL_BROKE) != 0;
  }
  return broke;
}

static void test_snake_rival_runs_into_the_player(void) {
  const int tries = RIVAL_SEEDS * 10;
  expect(!breaks_at_a_wall(SNAKE_RIVAL_CAREFUL, 4, 0), "a careful rival turns before the snake");
  const int dreaming = breaks_at_a_wall(SNAKE_RIVAL_DREAMING, 0, 0);
  expect(dreaming > tries / 5 && dreaming < tries * 4 / 5,
    "a rival that does not pay attention often runs into the snake, and often turns in time");
  expect(!breaks_at_a_wall(SNAKE_RIVAL_CAREFUL, 4, 1), "a rival that has just looked turns away");
  const int late = breaks_at_a_wall(SNAKE_RIVAL_CAREFUL, 0, 1);
  expect(late > tries / 10 && late < tries / 2,
    "a rival is sometimes too late when the snake cuts in");
}

static void test_snake_rival_eats(void) {
  struct snake_game game;
  snake_start(&game, 9);
  game.foods_eaten = 13;
  game.food = (struct snake_cell){12, 1};
  game.food_kind = SNAKE_FOOD_ORANGE;
  const struct snake_cell rival[] = {{11, 1}, {10, 1}, {9, 1}};
  open_rival(&game, 0, rival, 3, SNAKE_RIGHT);
  snake_rival_step(&game);
  expect(game.extras & SNAKE_RIVAL_ATE, "the rival eats the chip");
  expect(game.foods_eaten == 13, "a rival meal does not change the level");
  expect(game.food_kind == SNAKE_FOOD_YELLOW, "the next chip kind follows the player's meals");
  expect(!food_clashes(&game), "the new chip is never under a line or a bonus chip");
  expect(game.rivals[0].growth == 1, "the rival grows by one");
  game.rivals[0].length = SNAKE_RIVAL_LONGEST;
  game.rivals[0].growth = 0;
  game.food = (struct snake_cell){(int8_t)(game.rivals[0].body[0].x + 1), 1};
  snake_rival_step(&game);
  expect(game.rivals[0].growth == 0, "a rival stops growing at eight cells");
}

static void test_snake_rival_collisions(void) {
  struct snake_game game;
  snake_start(&game, 7);
  const struct snake_cell head = game.body[0];
  const struct snake_cell rival[] = {{(int8_t)(head.x + 1), head.y},
    {(int8_t)(head.x + 1), (int8_t)(head.y - 1)}, {(int8_t)(head.x + 1), (int8_t)(head.y - 2)}};
  open_rival(&game, 0, rival, 3, SNAKE_DOWN);
  game.food = (struct snake_cell){0, 0};
  game.lives = 1;
  expect(snake_step(&game) == SNAKE_CRASHED, "steering into a rival on the last life ends the round");
  snake_start(&game, 7);
  const struct snake_cell player[] = {{10, 6}, {0, 1}, {15, 12}};
  place_player(&game, player, 3);
  game.food = (struct snake_cell){20, 12};
  const struct snake_cell cornered[] = {{0, 0}, {1, 0}, {2, 0}};
  open_rival(&game, 0, cornered, 3, SNAKE_LEFT);
  fence_every_side(&game);
  snake_rival_step(&game);
  game.fence = (struct snake_fence){0};
  expect(game.extras & SNAKE_RIVAL_BROKE, "a rival with no way out breaks up");
  expect(game.rivals[0].state == SNAKE_RIVAL_RESTING, "the broken rival rests");
  expect(game.bonus_count == 3 && snake_bonus_at(&game, (struct snake_cell){1, 0}),
    "the broken rival turns into bonus chips");
  int waited = 0;
  const enum snake_direction loop[] = {SNAKE_DOWN, SNAKE_LEFT, SNAKE_UP, SNAKE_RIGHT};
  for (int step = 0; game.rivals[0].state != SNAKE_RIVAL_ACTIVE && step < 60; step++) {
    if (step % 2 == 1) snake_turn(&game, loop[(step / 2) % 4]);
    snake_step(&game);
    snake_rival_step(&game);
    waited += snake_rival_step_ms(&game);
  }
  expect(!game.over && waited >= SNAKE_RIVAL_RETURN_MS &&
    waited < SNAKE_RIVAL_RETURN_MS + 2 * snake_rival_step_ms(&game),
    "the rival returns about 5 s later");
  snake_start(&game, 7);
  game.foods_eaten = 3;
  game.bonus[0] = (struct snake_cell){(int8_t)(game.body[0].x + 1), game.body[0].y};
  game.bonus_count = 1;
  game.food = (struct snake_cell){0, 0};
  snake_step(&game);
  expect((game.extras & SNAKE_BONUS_EATEN) && game.bonus_count == 0, "the line eats a bonus chip");
  expect(game.growth == 1 && game.foods_eaten == 3, "a bonus chip adds a cell, not a level");
}

static void test_snake_filled_counts_rivals(void) {
  struct snake_game game;
  snake_start(&game, 7);
  game.body[0] = (struct snake_cell){10, 5};
  game.length = SNAKE_CELLS - 4;
  game.heading = SNAKE_RIGHT;
  game.food = (struct snake_cell){11, 5};
  game.food_kind = SNAKE_FOOD_YELLOW;
  const struct snake_cell rival[] = {{20, 1}, {21, 1}, {22, 1}};
  open_rival(&game, 0, rival, 3, SNAKE_LEFT);
  expect(snake_step(&game) == SNAKE_FILLED, "rival cells count towards a full board");
}

static enum snake_event crash_into_edge(struct snake_game *game) {
  game->turn_count = 0;
  game->bumpers = 0;
  enum snake_event event = SNAKE_MOVED;
  for (int i = 0; i < SNAKE_COLUMNS + SNAKE_ROWS && event == SNAKE_MOVED; i++) {
    event = snake_step(game);
  }
  return event;
}

static int run_ahead(const struct snake_game *game) {
  struct snake_cell cell = game->body[0];
  int run = 0;
  for (;;) {
    if (game->heading == SNAKE_UP) cell.y--;
    if (game->heading == SNAKE_DOWN) cell.y++;
    if (game->heading == SNAKE_LEFT) cell.x--;
    if (game->heading == SNAKE_RIGHT) cell.x++;
    const int outside = cell.x < 0 || cell.y < 0 || cell.x >= SNAKE_COLUMNS ||
      cell.y >= SNAKE_ROWS;
    if (outside || snake_rival_at(game, cell) || snake_bonus_at(game, cell)) return run;
    if (cell.x == game->food.x && cell.y == game->food.y) return run;
    run++;
  }
}

static int body_clashes(const struct snake_game *game) {
  for (int i = 0; i < game->length; i++) {
    const struct snake_cell cell = game->body[i];
    const int outside = cell.x < 0 || cell.y < 0 || cell.x >= SNAKE_COLUMNS ||
      cell.y >= SNAKE_ROWS;
    if (outside || snake_rival_at(game, cell) || snake_bonus_at(game, cell)) return 1;
    if (cell.x == game->food.x && cell.y == game->food.y) return 1;
    for (int j = 0; j < i; j++) {
      if (game->body[j].x == cell.x && game->body[j].y == cell.y) return 1;
    }
  }
  return 0;
}

static int overlaps_cells(const struct snake_game *game, const struct snake_cell *cells, int count) {
  for (int i = 0; i < count; i++) {
    if (snake_occupied(game, cells[i])) return 1;
  }
  return 0;
}

static void test_snake_lives(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  expect(game.lives == SNAKE_START_LIVES, "snake starts with three lives");
  game.food = (struct snake_cell){0, 0};
  game.foods_eaten = 14;
  game.step_ms = 160;
  game.length = 6;
  game.longest = 6;
  for (int i = 3; i < 6; i++) game.body[i] = (struct snake_cell){(int8_t)(8 - i), 6};
  expect(crash_into_edge(&game) == SNAKE_LIFE_LOST, "a crash with lives left loses a life");
  expect(game.lives == 2 && !game.over, "the round goes on with two lives");
  expect(game.length == SNAKE_START_LENGTH && game.growth == 0, "the snake restarts short");
  expect(game.foods_eaten == 14 && game.step_ms == 160, "the level and speed stay");
  expect(game.longest == 6, "the longest snake is kept for the best");
  expect(game.wait_ms == SNAKE_RESPAWN_MS + SNAKE_START_WAIT_MS && game.pending_ms == 0,
    "a short pause comes before the new snake moves");
  expect(game.turn_count == 0, "turns from before the crash are dropped");
  const struct snake_cell head = game.body[0];
  const int near_centre = head.x >= SNAKE_COLUMNS / 2 - 1 && head.x <= SNAKE_COLUMNS / 2 &&
    head.y == SNAKE_ROWS / 2;
  expect(near_centre, "the new snake starts at the centre");
  expect(run_ahead(&game) >= SNAKE_COLUMNS / 2 - 1, "the new snake heads away from the walls");
  snake_pass_time(&game, SNAKE_RESPAWN_MS + SNAKE_START_WAIT_MS);
  expect(!snake_step_due(&game), "no step during the respawn pause");
  snake_pass_time(&game, game.step_ms);
  expect(snake_step_due(&game), "the new snake moves after the pause");
  expect(crash_into_edge(&game) == SNAKE_LIFE_LOST && game.lives == 1, "a second crash leaves one");
  expect(crash_into_edge(&game) == SNAKE_CRASHED && game.over && game.lives == 0,
    "the last life ends the round");
}

static void test_snake_respawn_safety(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  const struct snake_cell player[] = {{11, 12}, {11, 11}, {11, 10}, {11, 9}, {11, 8}, {11, 7}};
  place_player(&game, player, 6);
  game.heading = SNAKE_DOWN;
  const struct snake_cell rival[] = {{12, 6}, {11, 6}, {11, 5}};
  open_rival(&game, 0, rival, 3, SNAKE_RIGHT);
  game.bonus[0] = (struct snake_cell){13, 6};
  game.bonus_count = 1;
  game.food = (struct snake_cell){12, 7};
  game.bumpers = 0;
  struct snake_cell old_body[6];
  memcpy(old_body, game.body, sizeof old_body);
  expect(snake_step(&game) == SNAKE_LIFE_LOST, "the edge costs a life");
  expect(!body_clashes(&game), "the new snake avoids rivals, bonus chips and the chip");
  expect(!overlaps_cells(&game, old_body, 6), "the new snake avoids its old body");
  expect(run_ahead(&game) >= SNAKE_CLEAR_AHEAD, "the way ahead of the new snake is clear");
  int checked = 0;
  int safe = 1;
  for (uint32_t seed = 1; seed <= RIVAL_SEEDS; seed++) {
    snake_start(&game, seed);
    fence_every_side(&game);
    game.foods_eaten = 24;
    uint32_t roll = seed;
    for (int step = 0; step < RIVAL_STEPS && !game.over; step++) {
      steer_at_random(&game, &roll);
      if (step % SNAKE_RIVAL_PACE_TOP != SNAKE_RIVAL_PACE_TOP - 1) snake_rival_step(&game);
      if (snake_step(&game) != SNAKE_LIFE_LOST) continue;
      checked++;
      safe = safe && !body_clashes(&game) && run_ahead(&game) >= 1;
    }
  }
  expect(checked > RIVAL_SEEDS, "random play loses many lives");
  expect(safe, "every new snake starts clear of rivals, bonus chips and the chip");
}

static void eat_ahead(struct snake_game *game) {
  const struct snake_cell player[] = {{5, 6}, {4, 6}, {3, 6}};
  place_player(game, player, 3);
  game->growth = 0;
  game->food = (struct snake_cell){6, 6};
  game->food_kind = SNAKE_FOOD_YELLOW;
  snake_step(game);
}

static void test_snake_bonus_lives(void) {
  struct snake_game game;
  snake_start(&game, 7);
  snake_jump_to_level(&game, SNAKE_BONUS_LIFE_LEVEL - 2);
  eat_ahead(&game);
  expect(!(game.extras & SNAKE_LIFE_GAINED) && game.lives == SNAKE_START_LIVES,
    "no bonus life before Level 50");
  eat_ahead(&game);
  expect((game.extras & SNAKE_LIFE_GAINED) && game.lives == SNAKE_START_LIVES + 1,
    "Level 50 gives a bonus life");
  expect(game.next_bonus == 2 * SNAKE_BONUS_LIFE_LEVEL, "the next bonus life waits for Level 100");
  snake_jump_to_level(&game, 2 * SNAKE_BONUS_LIFE_LEVEL - 1);
  eat_ahead(&game);
  expect(game.lives == SNAKE_MOST_LIVES && game.next_bonus == 4 * SNAKE_BONUS_LIFE_LEVEL,
    "Level 100 gives the next, then Level 200");
  snake_jump_to_level(&game, 4 * SNAKE_BONUS_LIFE_LEVEL - 1);
  eat_ahead(&game);
  expect(!(game.extras & SNAKE_LIFE_GAINED) && game.lives == SNAKE_MOST_LIVES,
    "lives stop at five");
  expect(game.next_bonus == 8 * SNAKE_BONUS_LIFE_LEVEL, "a capped bonus still moves the threshold");
  snake_jump_to_level(&game, 27);
  expect(game.next_bonus == SNAKE_BONUS_LIFE_LEVEL && snake_level(&game) == 27,
    "a jump below Level 50 keeps the first threshold");
  snake_jump_to_level(&game, SNAKE_BONUS_LIFE_LEVEL);
  expect(game.next_bonus == 2 * SNAKE_BONUS_LIFE_LEVEL, "a jump past a threshold gives no life");
}

static void head_at_right_edge(struct snake_game *game, int row) {
  const struct snake_cell player[] = {{SNAKE_COLUMNS - 1, (int8_t)row},
    {SNAKE_COLUMNS - 2, (int8_t)row}, {SNAKE_COLUMNS - 3, (int8_t)row}};
  place_player(game, player, 3);
  game->growth = 0;
  game->food = (struct snake_cell){0, 0};
}

static void test_snake_bumper_turns_at_edge(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  expect(game.bumpers == SNAKE_START_BUMPERS, "snake starts with three bumpers");
  game.wait_ms = 0;
  head_at_right_edge(&game, 3);
  const int lives = game.lives;
  expect(snake_step(&game) == SNAKE_MOVED && (game.extras & SNAKE_BUMPED),
    "the edge uses a bumper instead of a life");
  expect(game.bumpers == SNAKE_START_BUMPERS - 1 && game.lives == lives,
    "a bump costs one bumper and no life");
  expect(game.body[0].x == SNAKE_COLUMNS - 1 && game.body[0].y == 3, "the bump holds the head");
  expect(game.heading == SNAKE_DOWN || game.heading == SNAKE_UP, "the bump turns to a side");
  snake_pass_time(&game, SNAKE_BUMP_MS + game.step_ms);
  expect(snake_step_due(&game) && snake_step(&game) == SNAKE_MOVED,
    "the snake moves on after the bump");
  expect(game.body[0].x == SNAKE_COLUMNS - 1 && game.body[0].y != 3,
    "the snake slides along the edge");
  game.bumpers = 0;
  game.lives = 1;
  head_at_right_edge(&game, 6);
  expect(snake_step(&game) == SNAKE_CRASHED, "with no bumpers the edge crashes as before");
}

static void test_snake_bumper_picks_side(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  head_at_right_edge(&game, 2);
  snake_step(&game);
  expect(game.heading == SNAKE_DOWN, "the bump turns away from the nearer wall");
  snake_start(&game, 7);
  fence_every_side(&game);
  head_at_right_edge(&game, 0);
  snake_step(&game);
  expect(game.heading == SNAKE_DOWN && (game.extras & SNAKE_BUMPED), "a corner turns the open way");
  snake_start(&game, 7);
  fence_every_side(&game);
  head_at_right_edge(&game, 6);
  game.turns[0] = SNAKE_RIGHT;
  game.turns[1] = SNAKE_UP;
  game.turn_count = 2;
  snake_step(&game);
  expect(game.heading == SNAKE_UP, "a queued turn into a free side wins first");
  snake_start(&game, 7);
  fence_every_side(&game);
  head_at_right_edge(&game, 6);
  snake_turn(&game, SNAKE_DOWN);
  game.turn_count = 0;
  game.heading = SNAKE_RIGHT;
  snake_step(&game);
  expect(game.heading == SNAKE_DOWN, "an even choice follows the last press");
  snake_start(&game, 7);
  fence_every_side(&game);
  head_at_right_edge(&game, 6);
  game.body[2] = (struct snake_cell){SNAKE_COLUMNS - 2, 6};
  game.body[1] = (struct snake_cell){SNAKE_COLUMNS - 2, 5};
  game.length = 3;
  game.body[0] = (struct snake_cell){SNAKE_COLUMNS - 1, 5};
  game.growth = 1;
  game.length = 4;
  game.body[3] = (struct snake_cell){SNAKE_COLUMNS - 1, 6};
  snake_step(&game);
  expect(game.heading == SNAKE_UP, "the bump never turns into the body");
  snake_start(&game, 7);
  fence_every_side(&game);
  const struct snake_cell boxed[] = {{SNAKE_COLUMNS - 1, 6}, {SNAKE_COLUMNS - 2, 6},
    {SNAKE_COLUMNS - 2, 5}, {SNAKE_COLUMNS - 1, 5}, {SNAKE_COLUMNS - 1, 4}};
  place_player(&game, boxed, 5);
  game.growth = 2;
  const struct snake_cell rival[] = {{SNAKE_COLUMNS - 1, 7}, {SNAKE_COLUMNS - 2, 7},
    {SNAKE_COLUMNS - 3, 7}};
  open_rival(&game, 0, rival, 3, SNAKE_RIGHT);
  game.lives = 1;
  game.food = (struct snake_cell){0, 0};
  expect(snake_step(&game) == SNAKE_CRASHED && game.bumpers == SNAKE_START_BUMPERS,
    "with no free side the snake crashes and keeps its bumpers");
}

static void test_snake_bumper_hold(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  game.wait_ms = 0;
  head_at_right_edge(&game, 6);
  snake_step(&game);
  expect(game.bump_ms == SNAKE_BUMP_MS, "a bump holds the snake for a short beat");
  snake_pass_time(&game, SNAKE_BUMP_MS - FRAME_MS);
  expect(game.pending_ms == game.step_ms && !snake_step_due(&game),
    "the step after the bump is ready and waits for the bump to end");
  const enum snake_direction other = game.heading == SNAKE_UP ? SNAKE_DOWN : SNAKE_UP;
  snake_turn(&game, other);
  expect(game.heading == other, "a press into the other free side during the bump wins");
  snake_turn(&game, SNAKE_LEFT);
  expect(game.heading == other, "a press backwards during the bump changes nothing at once");
  snake_pass_time(&game, FRAME_MS);
  expect(game.bump_ms == 0 && snake_step_due(&game), "the turn step comes as the bump ends");
}

static void test_snake_bumper_only_edges(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  game.lives = 1;
  game.length = 5;
  game.body[3] = (struct snake_cell){(int8_t)(game.body[0].x + 1), game.body[0].y};
  game.body[4] = (struct snake_cell){(int8_t)(game.body[0].x + 1), (int8_t)(game.body[0].y + 1)};
  game.food = (struct snake_cell){0, 0};
  expect(snake_step(&game) == SNAKE_CRASHED && game.bumpers == SNAKE_START_BUMPERS,
    "a bumper never saves the snake from its own body");
  snake_start(&game, 7);
  fence_every_side(&game);
  const struct snake_cell head = game.body[0];
  const struct snake_cell rival[] = {{(int8_t)(head.x + 1), head.y},
    {(int8_t)(head.x + 1), (int8_t)(head.y - 1)}, {(int8_t)(head.x + 1), (int8_t)(head.y - 2)}};
  open_rival(&game, 0, rival, 3, SNAKE_DOWN);
  game.food = (struct snake_cell){0, 0};
  game.lives = 1;
  expect(snake_step(&game) == SNAKE_CRASHED && game.bumpers == SNAKE_START_BUMPERS,
    "a bumper never saves the snake from a rival");
}

static void test_snake_bumper_pickup(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  snake_jump_to_level(&game, SNAKE_BUMPER_EVERY - 1);
  game.bumpers = SNAKE_START_BUMPERS - 1;
  eat_ahead(&game);
  expect(game.bumper_steps == 0, "no bumper before the tenth chip");
  eat_ahead(&game);
  expect(game.foods_eaten == SNAKE_BUMPER_EVERY && game.bumper_steps == SNAKE_BUMPER_STEPS,
    "the tenth chip puts a bumper on the board");
  const struct snake_cell spot = game.bumper;
  const int across = spot.x - game.body[0].x;
  const int down = spot.y - game.body[0].y;
  expect(abs(across) + abs(down) >= SNAKE_BUMPER_ROOM, "the bumper lands away from the head");
  expect(!snake_occupied(&game, spot) && !(spot.x == game.food.x && spot.y == game.food.y),
    "the bumper lands on a free cell");
  expect(!snake_bumper_lit(&game), "a fresh bumper does not blink");
  const struct snake_cell player[] = {{(int8_t)(spot.x - 1), spot.y},
    {(int8_t)(spot.x - 2), spot.y}, {(int8_t)(spot.x - 3), spot.y}};
  const int room = spot.x >= 3;
  if (room) {
    place_player(&game, player, 3);
    game.growth = 0;
    game.food = (struct snake_cell){0, 0};
    const int length = game.length;
    snake_step(&game);
    expect((game.extras & SNAKE_BUMPER_TAKEN) && game.bumpers == SNAKE_START_BUMPERS &&
      game.bumper_steps == 0 && game.length == length, "taking a bumper adds one and no length");
  }
  game.bumper = (struct snake_cell){2, 2};
  game.bumper_steps = SNAKE_BUMPER_BLINK_STEPS;
  expect(snake_bumper_lit(&game), "the bumper swaps frames in its last steps");
  game.bumper_steps = SNAKE_BUMPER_BLINK_STEPS - 1;
  expect(!snake_bumper_lit(&game), "the swap alternates each step");
  game.bumper_steps = 1;
  const struct snake_cell away[] = {{10, 10}, {9, 10}, {8, 10}};
  place_player(&game, away, 3);
  game.food = (struct snake_cell){0, 0};
  snake_step(&game);
  expect(game.bumper_steps == 0 && !snake_bumper_at(&game, game.bumper),
    "an untaken bumper leaves after 40 steps");
  game.bumpers = SNAKE_MOST_BUMPERS;
  snake_jump_to_level(&game, 2 * SNAKE_BUMPER_EVERY);
  eat_ahead(&game);
  expect(game.bumper_steps == 0, "no bumper shows at the most bumpers");
  game.bumpers = SNAKE_MOST_BUMPERS - 1;
  game.bumper = (struct snake_cell){6, 6};
  game.bumper_steps = SNAKE_BUMPER_STEPS;
  eat_ahead(&game);
  expect(game.bumpers == SNAKE_MOST_BUMPERS, "taking a bumper stops at five");
}

static void test_tennis_steps(void) {
  struct tennis_game game;
  tennis_start(&game);
  for (int i = 0; i < 10; i++) tennis_step(&game, -1);
  expect(game.player_target == 0, "steps stop at the top");
  for (int i = 0; i < 10; i++) tennis_step(&game, 1);
  expect(game.player_target == tennis_travel(), "steps stop at the bottom");
  tennis_advance(&game, 1000);
  expect(game.player_y == tennis_travel(), "paddle reaches its place");
}

static void test_tennis_step_glide(void) {
  struct tennis_game game;
  tennis_start(&game);
  const float from = game.player_y;
  tennis_step(&game, 1);
  const float to = game.player_target;
  expect(to - from == TENNIS_STEP, "a step moves the paddle one step");
  tennis_advance(&game, 2 * FRAME_MS);
  const float early = (game.player_y - from) / (to - from);
  expect(early > 0.5f && early < 1.0f, "a step glides over several frames");
  tennis_advance(&game, FRAME_MS);
  expect(game.player_y != to, "the paddle is still easing in after 60 ms");
  tennis_advance(&game, 3 * FRAME_MS);
  expect(game.player_y == to, "the paddle settles within 120 ms");
}

static int press_paddle(struct hold *hold, int direction, int sends_release) {
  return hold_press(hold, direction, sends_release);
}

static void play_tennis_hold(struct tennis_game *game, struct hold *hold, int ms) {
  for (int spent = 0; spent < ms; spent += FRAME_MS) {
    tennis_run(game, hold_run_ms(hold, FRAME_MS));
    tennis_advance(game, FRAME_MS);
  }
}

static void play_bricks_hold(struct bricks_game *game, struct hold *hold, int ms) {
  for (int spent = 0; spent < ms; spent += FRAME_MS) {
    bricks_run(game, hold_run_ms(hold, FRAME_MS));
    bricks_advance(game, FRAME_MS);
  }
}

static void test_hold_tap(void) {
  struct tennis_game game;
  struct hold hold = {0};
  tennis_start(&game);
  const float from = game.player_target;
  tennis_step(&game, press_paddle(&hold, 1, 1));
  play_tennis_hold(&game, &hold, 100);
  hold_release(&hold, 1);
  play_tennis_hold(&game, &hold, 400);
  expect(game.player_y == from + TENNIS_STEP, "a 100 ms tap moves exactly one step");
}

static void test_hold_crossing(void) {
  struct tennis_game game;
  struct hold hold = {0};
  tennis_start(&game);
  game.player_target = game.player_y = 0;
  tennis_step(&game, press_paddle(&hold, 1, 1));
  for (int ms = 0; ms < 1000; ms += 200) {
    play_tennis_hold(&game, &hold, 200);
    expect(press_paddle(&hold, 1, 1) == 0, "repeats during a hold add no step");
  }
  expect(game.player_y > tennis_travel() - 1, "a 1 s hold crosses the Tennis court");
  struct bricks_game bricks;
  hold_end(&hold);
  bricks_start(&bricks);
  bricks.paddle_target = bricks.paddle_x = 0;
  bricks_step(&bricks, press_paddle(&hold, 1, 1));
  for (int ms = 0; ms < 1200; ms += 200) {
    play_bricks_hold(&bricks, &hold, 200);
    press_paddle(&hold, 1, 1);
  }
  expect(bricks.paddle_x > bricks_travel(&bricks) - 1, "a 1.2 s hold crosses the Bricks field");
}

static void test_hold_release_stops(void) {
  struct tennis_game game;
  struct hold hold = {0};
  tennis_start(&game);
  game.player_target = game.player_y = 0;
  tennis_step(&game, press_paddle(&hold, 1, 1));
  play_tennis_hold(&game, &hold, 300);
  hold_release(&hold, 1);
  const float released_at = game.player_y;
  play_tennis_hold(&game, &hold, FRAME_MS);
  const float settle = game.player_target;
  play_tennis_hold(&game, &hold, 500);
  expect(game.player_y == settle, "a release stops the run within one frame");
  expect(settle - released_at < TENNIS_RUN_SPEED * 0.06f, "the paddle stops with a short ease");
  expect(hold_run_ms(&hold, FRAME_MS) == 0, "no run after the release");
}

static void test_hold_ends(void) {
  struct hold hold = {0};
  hold_press(&hold, -1, 1);
  hold_run_ms(&hold, 500);
  hold_end(&hold);
  expect(hold_run_ms(&hold, FRAME_MS) == 0, "a dropped link ends the run");
  hold_press(&hold, -1, 1);
  int run = 0;
  for (int ms = 0; ms < HOLD_LIMIT_MS + 1000; ms += FRAME_MS) {
    if (ms % 200 == 0 && ms < HOLD_LIMIT_MS - 200) hold_press(&hold, -1, 1);
    run += hold_run_ms(&hold, FRAME_MS);
  }
  expect(run == -(HOLD_LIMIT_MS - HOLD_RUN_AFTER_MS), "a hold with no release ends after 30 s");
  hold_press(&hold, 1, 1);
  hold_run_ms(&hold, 400);
  expect(hold_run_ms(&hold, HOLD_QUIET_LIMIT_MS) != 0 && hold.direction == 0,
    "a hold with no repeat for 1 s ends");
  hold_press(&hold, 1, 1);
  expect(hold_press(&hold, -1, 1) == -1 && hold.direction == -1,
    "the other arrow reverses at once");
}

static void test_hold_without_release(void) {
  struct tennis_game game;
  struct hold hold = {0};
  tennis_start(&game);
  const float from = game.player_target;
  for (int i = 0; i < 3; i++) {
    tennis_step(&game, press_paddle(&hold, 1, 0));
    play_tennis_hold(&game, &hold, 200);
  }
  play_tennis_hold(&game, &hold, 1000);
  expect(game.player_y == from + 3 * TENNIS_STEP, "a source with no release steps per event");
}

static void test_tennis_hit_and_score(void) {
  struct tennis_game game;
  tennis_start(&game);
  game.balls[0].serve_wait_ms = 0;
  game.player_target = 3 * TENNIS_STEP;
  game.player_y = game.player_target;
  game.balls[0].x = 120;
  game.balls[0].y = game.player_y + TENNIS_PADDLE_HEIGHT / 2 - TENNIS_BALL_SIZE / 2;
  game.balls[0].speed_x = -400;
  game.balls[0].speed_y = 0;
  expect(tennis_advance(&game, 300) == TENNIS_HIT, "ball bounces off the player paddle");
  expect(game.balls[0].speed_x > 0, "ball heads back after a hit");
  tennis_start(&game);
  game.balls[0].serve_wait_ms = 0;
  game.player_target = 0;
  game.player_y = 0;
  game.balls[0].x = 120;
  game.balls[0].y = TENNIS_HEIGHT - TENNIS_BALL_SIZE - 1;
  game.balls[0].speed_x = -500;
  game.balls[0].speed_y = 0;
  expect(tennis_advance(&game, 600) == TENNIS_POINT, "a missed ball scores a point");
  expect(game.scores[TENNIS_COMPUTER] == 1, "the computer gets the point");
  game.scores[TENNIS_COMPUTER] = TENNIS_WINNING_SCORE - 1;
  game.balls[0].away_ms = 0;
  game.balls[0].serve_wait_ms = 0;
  game.player_y = 0;
  game.player_target = 0;
  game.balls[0].x = 120;
  game.balls[0].y = TENNIS_HEIGHT - TENNIS_BALL_SIZE - 1;
  game.balls[0].speed_x = -500;
  game.balls[0].speed_y = 0;
  expect(tennis_advance(&game, 600) == TENNIS_WON && game.over, "seven points wins");
}

static void send_to_player(struct tennis_game *game, float slope, float arrive_y) {
  tennis_start(game);
  struct tennis_ball *ball = &game->balls[0];
  for (int i = 1; i < TENNIS_BALLS_MAX; i++) game->balls[i].serve_wait_ms = 100000;
  const float start_x = 160;
  const float distance = start_x - (TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH);
  ball->serve_wait_ms = 0;
  ball->x = start_x;
  ball->y = arrive_y - slope * distance;
  ball->speed_x = -380 / sqrtf(1 + slope * slope);
  ball->speed_y = slope * -ball->speed_x;
  ball->flat_speed = 380;
}

static int play_to_hit(struct tennis_game *game) {
  for (int ms = 0; ms < 3000; ms += TENNIS_STEP_MS) {
    const enum tennis_event event = tennis_advance(game, TENNIS_STEP_MS);
    if (event == TENNIS_HIT || event == TENNIS_SMASH) return 1;
  }
  return 0;
}

static void test_tennis_slice(void) {
  struct tennis_game game;
  send_to_player(&game, 0, 300);
  expect(play_to_hit(&game), "a still paddle hits the ball");
  expect(game.balls[0].curve_direction == 0, "a still paddle gives a flat hit");
  send_to_player(&game, 0, 330);
  tennis_advance(&game, 120);
  tennis_step(&game, 1);
  play_to_hit(&game);
  const struct tennis_ball hit = game.balls[0];
  expect(hit.curve_direction == 1, "a paddle that moved slices the ball");
  float last_speed_y = hit.speed_y;
  int curves_all_the_way = 1;
  while (game.balls[0].speed_x > 0 && game.balls[0].x < 800) {
    tennis_advance(&game, 100);
    curves_all_the_way = curves_all_the_way && game.balls[0].speed_y > last_speed_y + 5;
    last_speed_y = game.balls[0].speed_y;
  }
  expect(curves_all_the_way, "a slice curves the whole way across the court");
  expect(fabsf(game.balls[0].speed_x - hit.speed_x) < 0.01f, "a slice keeps the ball's pace");
  const float bend = (game.balls[0].speed_y - hit.speed_y) / hit.speed_x;
  const float travelled = game.balls[0].x - hit.x;
  expect(fabsf(bend - tennis_slice_curvature() * travelled) < 0.02f,
    "the slope grows in step with the distance travelled");
}

static int slice_after_move(int move_before_hit_ms) {
  struct tennis_game game;
  send_to_player(&game, 0, 330);
  game.balls[0].serve_wait_ms = 100000;
  tennis_step(&game, 1);
  const int arrive_ms = 150;
  tennis_advance(&game, move_before_hit_ms - arrive_ms);
  struct tennis_ball *ball = &game.balls[0];
  ball->serve_wait_ms = 0;
  ball->x = TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH - ball->speed_x * arrive_ms / 1000.0f;
  play_to_hit(&game);
  return ball->curve_direction == 1;
}

static void test_tennis_slice_window(void) {
  expect(slice_after_move(250), "a swipe 250 ms before the hit slices the ball");
  expect(!slice_after_move(TENNIS_SLICE_MOVE_MS + 400), "a move long before the hit is a flat hit");
}

static void test_tennis_slice_through_wall(void) {
  struct tennis_game game;
  tennis_start(&game);
  struct tennis_ball *ball = &game.balls[0];
  for (int i = 1; i < TENNIS_BALLS_MAX; i++) game.balls[i].serve_wait_ms = 100000;
  ball->serve_wait_ms = 0;
  ball->x = 300;
  ball->y = TENNIS_HEIGHT - TENNIS_BALL_SIZE - 20;
  ball->speed_x = 400;
  ball->speed_y = 200;
  ball->curve_direction = 1;
  int bounced = 0;
  for (int ms = 0; ms < 400 && !bounced; ms += TENNIS_STEP_MS) {
    bounced = tennis_advance(&game, TENNIS_STEP_MS) == TENNIS_WALL;
  }
  expect(bounced && ball->curve_direction == -1, "a slice off a wall curves the mirror way");
  const float after_wall = ball->speed_y;
  tennis_advance(&game, 200);
  expect(ball->speed_y < after_wall - 20, "a slice keeps curving after a wall bounce");
}

enum shot { SHOT_FLAT, SHOT_SLICE, SHOT_SMASH_SLICE, SHOTS };

static int slice_wins(float speed, uint32_t roll, int shot, int points_played) {
  struct tennis_game game;
  tennis_start(&game);
  game.points_played = points_played;
  struct tennis_ball *ball = &game.balls[0];
  for (int i = 1; i < TENNIS_BALLS_MAX; i++) game.balls[i].serve_wait_ms = 100000;
  const float slope = ((float)((roll >> 8) % 71) - 35.0f) / 100.0f;
  const float arrive = 150.0f + (float)((roll >> 16) % 300);
  const float offset = (float)((roll >> 4) % 101) - 50.0f;
  ball->serve_wait_ms = 0;
  ball->x = TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH + 4;
  ball->y = arrive;
  ball->speed_x = -speed / sqrtf(1 + slope * slope);
  ball->speed_y = slope * -ball->speed_x;
  ball->flat_speed = speed;
  game.player_target = game.player_y = arrive + offset - TENNIS_PADDLE_HEIGHT / 2;
  if (shot >= SHOT_SLICE) {
    game.player_still_ms = 0;
    game.player_move_direction = (roll >> 24) % 2 ? 1 : -1;
  }
  if (shot == SHOT_SMASH_SLICE) game.swing_ms = 0;
  int hits = 0;
  for (int ms = 0; ms < 5000; ms += TENNIS_STEP_MS) {
    const enum tennis_event event = tennis_advance(&game, TENNIS_STEP_MS);
    if ((event == TENNIS_HIT || event == TENNIS_SMASH) && ++hits > 1) return 0;
    if (event == TENNIS_POINT) return game.last_point == TENNIS_PLAYER;
  }
  return 0;
}

static void test_tennis_slice_fairness(void) {
  const float speeds[] = {380, 820};
  const int skills[] = {0, 1000};
  int won[2][2][SHOTS] = {{{0}}};
  for (int k = 0; k < 2; k++) {
    for (int s = 0; s < 2; s++) {
      uint32_t roll = 11;
      for (int seed = 0; seed < SLICE_SEEDS; seed++) {
        roll = roll * 1103515245u + 12345u;
        for (int shot = 0; shot < SHOTS; shot++) {
          won[k][s][shot] += slice_wins(speeds[s], roll, shot, skills[k]);
        }
      }
    }
  }
  expect((float)won[1][0][SHOT_SLICE] / SLICE_SEEDS <= SLICE_WIN_SHARE_MOST,
    "slices at serve speed win at most 60% against the full-strength computer");
  int returnable = 1;
  for (int k = 0; k < 2; k++) {
    for (int s = 0; s < 2; s++) {
      returnable = returnable && won[k][s][SHOT_SLICE] <= SLICE_WIN_SHARE_EVER * SLICE_SEEDS &&
        won[k][s][SHOT_SMASH_SLICE] <= SMASH_SLICE_WIN_SHARE_EVER * SLICE_SEEDS;
    }
  }
  expect(returnable, "the computer returns some slices at every speed and strength");
  expect(won[1][1][SHOT_SLICE] > won[1][1][SHOT_FLAT],
    "a fast slice beats the computer more often than a flat hit");
  expect(won[0][1][SHOT_FLAT] > won[1][1][SHOT_FLAT], "the computer starts easier to beat");
  for (int k = 0; k < 2; k++) {
    printf("tennis: %s computer, of %d at serve/top speed: flat %d/%d, slice %d/%d, "
      "smash slice %d/%d\n", k ? "full" : "starting", SLICE_SEEDS, won[k][0][0], won[k][1][0],
      won[k][0][1], won[k][1][1], won[k][0][2], won[k][1][2]);
  }
}

static void test_tennis_swing(void) {
  struct tennis_game game;
  send_to_player(&game, 0, 300);
  game.player_target = game.player_y = 300 - TENNIS_PADDLE_HEIGHT / 2;
  expect(tennis_advance(&game, 100) == TENNIS_NOTHING, "the ball is still on its way");
  expect(tennis_swing(&game), "OK starts a swing");
  play_to_hit(&game);
  const float flat = fminf(380 * 1.06f, tennis_top_speed(&game));
  const float power = hypotf(game.balls[0].speed_x, game.balls[0].speed_y);
  expect(game.balls[0].power && fabsf(power - flat * TENNIS_POWER_GAIN) < 1,
    "a hit within 220 ms of a swing leaves 65% faster");
  send_to_player(&game, 0, 300);
  game.player_target = game.player_y = 300 - TENNIS_PADDLE_HEIGHT / 2;
  game.balls[0].x = 300;
  tennis_swing(&game);
  play_to_hit(&game);
  expect(!game.balls[0].power, "a hit more than 220 ms after a swing is flat");
}

static enum tennis_event win_point(struct tennis_game *game);

static void test_tennis_smash_at_top_speed(void) {
  struct tennis_game game;
  send_to_player(&game, 0, 300);
  game.player_target = game.player_y = 300 - TENNIS_PADDLE_HEIGHT / 2;
  game.balls[0].speed_x = -tennis_top_speed(&game);
  game.balls[0].flat_speed = tennis_top_speed(&game);
  game.balls[0].x = 100;
  tennis_swing(&game);
  enum tennis_event event = TENNIS_NOTHING;
  for (int ms = 0; ms < 200 && event != TENNIS_SMASH; ms += TENNIS_STEP_MS) {
    event = tennis_advance(&game, TENNIS_STEP_MS);
  }
  const float power = hypotf(game.balls[0].speed_x, game.balls[0].speed_y);
  expect(event == TENNIS_SMASH, "a swing before the hit is a smash");
  expect(fabsf(power - tennis_top_speed(&game) * TENNIS_POWER_GAIN) < 1,
    "a smash at the top speed still leaves 65% faster");
  expect(TENNIS_FASTEST_SPEED * TENNIS_POWER_GAIN * TENNIS_STEP_MS / 1000.0f < TENNIS_PADDLE_WIDTH,
    "the fastest smash never skips a paddle in one step");
}

static int smash_once(struct tennis_game *game) {
  struct tennis_ball *ball = &game->balls[0];
  ball->away_ms = 0;
  ball->serve_wait_ms = 0;
  ball->x = 70;
  ball->y = game->player_y + TENNIS_PADDLE_HEIGHT / 2 - TENNIS_BALL_SIZE / 2;
  ball->speed_x = -380;
  ball->speed_y = 0;
  ball->flat_speed = 380;
  game->swing_ms = TENNIS_SWING_REST_MS;
  const int swung = tennis_swing(game);
  enum tennis_event event = TENNIS_NOTHING;
  for (int ms = 0; ms < 100 && event < TENNIS_HIT; ms += TENNIS_STEP_MS) {
    event = tennis_advance(game, TENNIS_STEP_MS);
  }
  return swung && event == TENNIS_SMASH;
}

static void test_tennis_smash_limit(void) {
  struct tennis_game game;
  tennis_start(&game);
  for (int i = 1; i < TENNIS_BALLS_MAX; i++) game.balls[i].serve_wait_ms = 100000;
  expect(tennis_smashes_left(&game) == TENNIS_SMASHES_PER_POINT, "a point starts with 3 smashes");
  int smashed = 0;
  for (int i = 0; i < TENNIS_SMASHES_PER_POINT; i++) smashed += smash_once(&game);
  expect(smashed == TENNIS_SMASHES_PER_POINT && !tennis_smashes_left(&game),
    "three smashes use them all");
  expect(!smash_once(&game) && !game.balls[0].power, "with none left a swing gives a normal hit");
  expect(win_point(&game) == TENNIS_POINT, "the point ends");
  expect(tennis_smashes_left(&game) == TENNIS_SMASHES_PER_POINT, "each new point gives 3 again");
}

static void test_tennis_computer_skill(void) {
  struct tennis_game game;
  tennis_start(&game);
  expect(tennis_computer_skill(&game) == 0, "the computer starts at its easiest");
  const float easy_speed = tennis_computer_speed(&game);
  const int easy_reaction = tennis_computer_reaction_ms(&game);
  expect(easy_speed < 300 && easy_reaction > 150, "the first points have a slow, late computer");
  for (int point = 0; point < 5; point++) win_point(&game);
  expect(tennis_computer_speed(&game) > easy_speed, "each point played makes the computer faster");
  expect(tennis_computer_reaction_ms(&game) < easy_reaction, "and quicker to react");
  game.points_played = 1000;
  expect(tennis_computer_skill(&game) == 1 && tennis_computer_speed(&game) >= 300 &&
    tennis_computer_reaction_ms(&game) == 0, "late on the computer is at full strength");
  tennis_start(&game);
  game.match = 3;
  tennis_next_match(&game);
  expect(tennis_computer_skill(&game) > 0.7f, "a later match starts with a stronger computer");
}

static void test_tennis_computer_reacts_late(void) {
  struct tennis_game game;
  tennis_start(&game);
  for (int i = 1; i < TENNIS_BALLS_MAX; i++) game.balls[i].serve_wait_ms = 100000;
  struct tennis_ball *ball = &game.balls[0];
  ball->serve_wait_ms = 0;
  ball->x = 300;
  ball->y = 20;
  ball->speed_x = 300;
  ball->speed_y = 0;
  ball->flight_ms = 0;
  const float before = game.computer_y;
  tennis_advance(&game, tennis_computer_reaction_ms(&game) - 20);
  expect(game.computer_y == before, "the computer waits before it follows a new shot");
  tennis_advance(&game, 60);
  expect(game.computer_y < before, "then it follows the ball");
}

static void test_tennis_swing_rest(void) {
  struct tennis_game game;
  tennis_start(&game);
  expect(!tennis_swing_resting(&game), "the paddle starts ready to swing");
  expect(tennis_swing(&game), "the first swing starts");
  tennis_advance(&game, 300);
  expect(!tennis_swing(&game), "a swing during the rest does nothing");
  tennis_advance(&game, TENNIS_SWING_REST_MS - 300);
  expect(tennis_swing(&game), "a swing after the 500 ms rest starts");
  send_to_player(&game, 0, 300);
  game.player_target = game.player_y = 300 - TENNIS_PADDLE_HEIGHT / 2;
  game.balls[0].x = 220;
  tennis_swing(&game);
  tennis_advance(&game, 240);
  expect(!tennis_swing(&game), "the rest blocks a second swing before the hit");
  play_to_hit(&game);
  expect(!game.balls[0].power, "a hit during the rest is flat");
}

static void miss_player_ball(struct tennis_game *game) {
  game->balls[0].serve_wait_ms = 0;
  game->player_target = 0;
  game->player_y = 0;
  game->balls[0].x = 120;
  game->balls[0].y = TENNIS_HEIGHT - TENNIS_BALL_SIZE - 1;
  game->balls[0].speed_x = -500;
  game->balls[0].speed_y = 0;
}

static void test_tennis_point_beat(void) {
  struct tennis_game game;
  tennis_start(&game);
  expect(game.balls[0].serve_wait_ms == TENNIS_SERVE_WAIT_MS, "the first ball waits to spring in");
  miss_player_ball(&game);
  enum tennis_event event = TENNIS_NOTHING;
  int spent = 0;
  while (event != TENNIS_POINT && spent < 1000) {
    event = tennis_advance(&game, FRAME_MS);
    spent += FRAME_MS;
  }
  expect(event == TENNIS_POINT && game.balls[0].away_ms > TENNIS_AWAY_MS - FRAME_MS,
    "a point starts the beat");
  const float out_at = game.balls[0].x;
  expect(tennis_advance(&game, game.balls[0].away_ms - 4) == TENNIS_NOTHING,
    "nothing happens during the beat");
  expect(game.balls[0].x < out_at && game.balls[0].x + TENNIS_BALL_SIZE < 0,
    "the missed ball keeps travelling out of the court");
  expect(tennis_advance(&game, 4) == TENNIS_SERVE, "the beat ends with a serve");
  expect(game.balls[0].x == (TENNIS_WIDTH - TENNIS_BALL_SIZE) / 2, "the serve starts at the net");
  expect(game.balls[0].serve_wait_ms == TENNIS_SERVE_WAIT_MS, "the served ball waits to spring in");
  expect(game.balls[0].speed_x < 0, "the next serve heads to the player who lost the point");
}

static enum tennis_event win_point(struct tennis_game *game) {
  struct tennis_ball *ball = &game->balls[0];
  ball->away_ms = 0;
  ball->serve_wait_ms = 0;
  ball->x = TENNIS_WIDTH - 10;
  ball->y = TENNIS_HEIGHT - TENNIS_BALL_SIZE - 1;
  ball->speed_x = 500;
  ball->speed_y = 0;
  game->computer_y = 0;
  return tennis_advance(game, 2 * FRAME_MS);
}

static void test_tennis_matches(void) {
  struct tennis_game game;
  tennis_start(&game);
  expect(game.match == 1 && game.ball_count == 1, "the first match has one ball");
  int balls_grow = 1;
  int run_total = 1;
  for (int match = 1; match <= 6; match++) {
    enum tennis_event event = TENNIS_NOTHING;
    for (int point = 0; point < TENNIS_WINNING_SCORE; point++) event = win_point(&game);
    run_total = run_total && game.run_points == match * TENNIS_WINNING_SCORE;
    expect(event == TENNIS_WON && game.over && game.winner == TENNIS_PLAYER, "seven points wins");
    tennis_next_match(&game);
    const int wanted = match + 1 < TENNIS_BALLS_MAX ? match + 1 : TENNIS_BALLS_MAX;
    balls_grow = balls_grow && game.ball_count == wanted && game.match == match + 1 &&
      !game.over && game.scores[TENNIS_PLAYER] == 0 && game.scores[TENNIS_COMPUTER] == 0;
  }
  expect(balls_grow, "each won match adds a ball, up to four");
  expect(run_total, "the run total adds up every match's points");
  expect(tennis_speed_scale(4) == 1.0f && tennis_speed_scale(5) > 1.0f,
    "after four balls each match is faster");
  expect(tennis_speed_scale(6) > tennis_speed_scale(5), "every further win is faster again");
  struct tennis_game late = game;
  late.match = 200;
  expect(tennis_top_speed(&late) <= TENNIS_FASTEST_SPEED, "ball speed has a ceiling");
  expect(TENNIS_FASTEST_SPEED * TENNIS_STEP_MS / 1000.0f < TENNIS_PADDLE_WIDTH,
    "the fastest ball never skips a paddle in one step");
  tennis_start(&late);
  late.match = 3;
  tennis_next_match(&late);
  late.balls[0].serve_wait_ms = 0;
  late.balls[0].speed_x = -2000;
  late.balls[0].speed_y = 0;
  late.balls[0].x = 200;
  late.player_y = 0;
  late.player_target = 0;
  late.balls[0].y = 1;
  tennis_advance(&late, 8 * FRAME_MS);
  expect(fabsf(hypotf(late.balls[0].speed_x, late.balls[0].speed_y) - tennis_top_speed(&late)) < 1,
    "a hit with four balls keeps under the lower top speed");
}

static void test_tennis_ball_scores_alone(void) {
  struct tennis_game game;
  tennis_start(&game);
  tennis_next_match(&game);
  expect(game.balls[1].serve_wait_ms - game.balls[0].serve_wait_ms == TENNIS_SERVE_GAP_MS,
    "match serves are 1.2 s apart");
  expect(game.balls[0].speed_x * game.balls[1].speed_x < 0, "serves alternate sides");
  miss_player_ball(&game);
  struct tennis_ball *other = &game.balls[1];
  other->serve_wait_ms = 0;
  other->x = 400;
  other->y = 300;
  other->speed_x = 300;
  other->speed_y = 0;
  enum tennis_event event = TENNIS_NOTHING;
  for (int spent = 0; event != TENNIS_POINT && spent < 1000; spent += FRAME_MS) {
    event = tennis_advance(&game, FRAME_MS);
  }
  const float other_at = other->x;
  tennis_advance(&game, FRAME_MS);
  expect(event == TENNIS_POINT && game.balls[0].away_ms > 0, "the missed ball goes away");
  expect(tennis_ball_in_play(other) && other->x > other_at, "the other ball plays on");
}

static void test_tennis_computer_targets_soonest(void) {
  struct tennis_game game;
  tennis_start(&game);
  game.match = 2;
  tennis_next_match(&game);
  const struct tennis_ball far = {.x = 200, .y = TENNIS_HEIGHT - TENNIS_BALL_SIZE, .speed_x = 400,
    .flight_ms = 1000};
  const struct tennis_ball near = {.x = 800, .speed_x = 300, .flight_ms = 1000};
  const struct tennis_ball leaving = {.x = 700, .speed_x = -300};
  game.balls[0] = far;
  game.balls[1] = near;
  game.balls[2] = leaving;
  const float before = game.computer_y;
  tennis_advance(&game, FRAME_MS);
  expect(game.computer_y < before, "the computer moves to the ball that reaches it first");
  game.balls[1].x = 10;
  game.balls[1].speed_x = -300;
  const float turned = game.computer_y;
  tennis_advance(&game, FRAME_MS);
  expect(game.computer_y > turned, "then it moves to the next incoming ball");
}

static void test_tennis_serve_gaps(void) {
  struct tennis_game game;
  tennis_start(&game);
  game.match = 3;
  tennis_next_match(&game);
  int waiting[TENNIS_BALLS_MAX];
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) waiting[i] = game.balls[i].serve_wait_ms > 0;
  int last_serve = -TENNIS_SERVE_GAP_MS;
  int shortest_gap = 1 << 30;
  int serves = 0;
  uint32_t roll = 3;
  for (int ms = 0; ms < 120000; ms += TENNIS_STEP_MS) {
    if (game.over) {
      tennis_next_match(&game);
      for (int i = 0; i < TENNIS_BALLS_MAX; i++) waiting[i] = 1;
      last_serve = ms - TENNIS_SERVE_GAP_MS;
    }
    if (ms % 300 == 0) {
      roll = roll * 1103515245u + 12345u;
      tennis_step(&game, (int)((roll >> 16) % 3) - 1);
    }
    tennis_advance(&game, TENNIS_STEP_MS);
    for (int i = 0; i < game.ball_count; i++) {
      const int now_waiting = game.balls[i].away_ms > 0 || game.balls[i].serve_wait_ms > 0;
      if (waiting[i] && !now_waiting) {
        if (ms - last_serve < shortest_gap && serves) shortest_gap = ms - last_serve;
        last_serve = ms;
        serves++;
      }
      waiting[i] = now_waiting;
    }
  }
  expect(serves > 20, "a long run serves many balls");
  expect(shortest_gap >= TENNIS_SERVE_GAP_MS, "serves are always at least 1.2 s apart");
}

struct tennis_arc_trace {
  float bounce_x;
  float highest;
  float at_net;
  float at_contact;
  int bounces_at_contact;
};

static struct tennis_ball arc_ball(float x, float speed_x, int rally, int power) {
  return (struct tennis_ball){.x = x, .speed_x = speed_x, .rally = rally, .power = power};
}

static struct tennis_arc_trace trace_arc(struct tennis_ball ball, float contact_x) {
  struct tennis_arc_trace trace = {.bounce_x = -1};
  const float direction = ball.speed_x < 0 ? -1.0f : 1.0f;
  const float net_x = (TENNIS_WIDTH - TENNIS_BALL_SIZE) / 2;
  while (direction * (contact_x - ball.x) > 0) {
    const float height = tennis_ball_height(&ball);
    if (height > trace.highest) trace.highest = height;
    if (fabsf(ball.x - net_x) < 0.5f) trace.at_net = height;
    if (trace.bounce_x < 0 && tennis_ball_bounces(&ball)) {
      trace.bounce_x = ball.x + TENNIS_BALL_SIZE / 2;
    }
    ball.x += direction * 0.5f;
  }
  ball.x = contact_x;
  trace.at_contact = tennis_ball_height(&ball);
  trace.bounces_at_contact = tennis_ball_bounces(&ball);
  return trace;
}

static float tennis_player_contact(void) {
  return TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH;
}

static float tennis_computer_contact(void) {
  return TENNIS_WIDTH - TENNIS_PADDLE_INSET - TENNIS_PADDLE_WIDTH - TENNIS_BALL_SIZE;
}

static int near(float value, float target) {
  return fabsf(value - target) < 0.5f;
}

static void test_tennis_arc_rally(void) {
  const float net = TENNIS_WIDTH / 2;
  const float far_baseline = TENNIS_WIDTH - TENNIS_COURT_EDGE;
  const struct tennis_ball away = arc_ball(tennis_player_contact(), 400, 1, 0);
  expect(near(tennis_ball_height(&away), TENNIS_ARC_REACH_HEIGHT),
    "a hit leaves the paddle at the reach height");
  const struct tennis_arc_trace out = trace_arc(away, tennis_computer_contact());
  expect(near(out.bounce_x, net + (far_baseline - net) * TENNIS_ARC_DEPTH),
    "a hit lands 60% of the way from the net to the far baseline");
  expect(near(out.highest, TENNIS_ARC_PEAK), "a hit rises to 80 units");
  expect(out.at_net > TENNIS_ARC_REACH_HEIGHT, "a hit clears the net");
  expect(out.bounces_at_contact == 1, "a hit bounces once before the far paddle");
  expect(near(out.at_contact, TENNIS_ARC_REACH_HEIGHT),
    "a hit reaches the far paddle at reach height");
  const struct tennis_ball back = arc_ball(tennis_computer_contact(), -400, 2, 0);
  const struct tennis_arc_trace in = trace_arc(back, tennis_player_contact());
  expect(near(in.bounce_x, TENNIS_WIDTH - out.bounce_x), "a return lands at the mirror place");
  expect(near(in.highest, out.highest) && near(in.at_contact, out.at_contact),
    "a return has the same arc as a hit");
}

static void test_tennis_arc_power(void) {
  const struct tennis_ball flat = arc_ball(tennis_player_contact(), 600, 1, 0);
  const struct tennis_ball power = arc_ball(tennis_player_contact(), 990, 1, 1);
  const struct tennis_arc_trace normal = trace_arc(flat, tennis_computer_contact());
  const struct tennis_arc_trace smash = trace_arc(power, tennis_computer_contact());
  expect(near(smash.highest, TENNIS_ARC_POWER_PEAK) && smash.highest < normal.highest,
    "a smash flies lower than a hit");
  expect(smash.bounce_x > normal.bounce_x, "a smash lands deeper than a hit");
  expect(smash.bounces_at_contact == 1, "a smash bounces once before the far paddle");
  expect(near(smash.at_contact, TENNIS_ARC_REACH_HEIGHT),
    "a smash reaches the paddle at reach height");
}

static void test_tennis_arc_serve(void) {
  const float net = TENNIS_WIDTH / 2;
  const float serve_x = (TENNIS_WIDTH - TENNIS_BALL_SIZE) / 2;
  const struct tennis_ball to_computer = arc_ball(serve_x, 380, 0, 0);
  const struct tennis_ball to_player = arc_ball(serve_x, -380, 0, 0);
  expect(near(tennis_ball_height(&to_computer), TENNIS_ARC_REACH_HEIGHT),
    "a serve starts at the reach height");
  const struct tennis_arc_trace right = trace_arc(to_computer, tennis_computer_contact());
  const struct tennis_arc_trace left = trace_arc(to_player, tennis_player_contact());
  const float far_baseline = TENNIS_WIDTH - TENNIS_COURT_EDGE;
  expect(near(right.bounce_x, net + (far_baseline - net) * TENNIS_ARC_SERVE_DEPTH),
    "a serve lands halfway from the net to the baseline");
  expect(near(left.bounce_x, TENNIS_WIDTH - right.bounce_x), "serves land at mirror places");
  expect(near(right.highest, TENNIS_ARC_SERVE_PEAK), "a serve rises to 56 units");
  expect(right.bounces_at_contact == 1 && near(right.at_contact, TENNIS_ARC_REACH_HEIGHT),
    "a serve bounces once and reaches the paddle at reach height");
}

static void test_tennis_arc_missed_ball(void) {
  struct tennis_ball ball = arc_ball(tennis_player_contact(), 400, 1, 0);
  int bounces = tennis_ball_bounces(&ball);
  float last_top = TENNIS_ARC_PEAK;
  float top = 0;
  int lowest_ok = 1;
  for (; ball.x < TENNIS_WIDTH * 3; ball.x += 0.5f) {
    const float height = tennis_ball_height(&ball);
    if (height < 0) lowest_ok = 0;
    if (height > top) top = height;
    const int now = tennis_ball_bounces(&ball);
    if (now == bounces) continue;
    if (top > last_top + 0.01f) lowest_ok = 0;
    last_top = top;
    top = 0;
    bounces = now;
  }
  expect(lowest_ok, "a missed ball bounces lower each time and never goes under the court");
  expect(bounces >= 3, "a missed ball bounces on past the paddle");
  expect(tennis_ball_height(&ball) == 0, "a missed ball comes to rest");
}

static void test_tennis_ball_sizes(void) {
  expect(tennis_ball_size_step(0) == 0, "a ball on the court is the smallest size");
  expect(tennis_ball_size_step(TENNIS_ARC_PEAK) == TENNIS_BALL_SIZE_STEPS - 1,
    "a ball at the top of a hit is the largest size");
  expect(tennis_ball_size_scale(TENNIS_BALL_SIZE_STEPS - 1) <= 1.4f + 0.001f,
    "the largest ball is at most 1.4 times the ball size");
  expect(tennis_ball_size_scale(tennis_ball_size_step(TENNIS_ARC_REACH_HEIGHT)) <= 1.1f + 0.001f,
    "a ball at reach height is at most 1.1 times the ball size");
}

static void test_tennis_arc_in_play(void) {
  struct tennis_game game;
  tennis_start(&game);
  int sizes_match = 1;
  int hits = 0;
  int bounced_before_hit = 1;
  int shown_bounces[TENNIS_BALLS_MAX] = {0};
  for (int ms = 0; ms < 60000 && !game.over; ms += FRAME_MS) {
    float before[TENNIS_BALLS_MAX];
    for (int i = 0; i < game.ball_count; i++) {
      before[i] = tennis_ball_height(&game.balls[i]);
      shown_bounces[i] = tennis_ball_bounces(&game.balls[i]);
    }
    const struct tennis_ball *ball = &game.balls[0];
    game.player_target = fminf(fmaxf(ball->y - TENNIS_PADDLE_HEIGHT / 2, 0), tennis_travel());
    const enum tennis_event event = tennis_advance(&game, FRAME_MS);
    if (event != TENNIS_HIT) continue;
    hits++;
    for (int i = 0; i < game.ball_count; i++) {
      const struct tennis_ball *hit = &game.balls[i];
      if (hit->x != tennis_player_contact() && hit->x != tennis_computer_contact()) continue;
      if (shown_bounces[i] != 1) bounced_before_hit = 0;
      const int then = tennis_ball_size_step(before[i]);
      if (abs(tennis_ball_size_step(tennis_ball_height(hit)) - then) > 1) sizes_match = 0;
    }
  }
  expect(hits > 10, "a rally has many hits");
  expect(bounced_before_hit, "every ball bounces once before a paddle hits it");
  expect(sizes_match, "a hit does not change the ball size by more than one step");
}

static void test_timing_whole_frames(void) {
  const int durations[] = {
    SNAKE_START_WAIT_MS, TENNIS_AWAY_MS, TENNIS_SERVE_WAIT_MS, BRICKS_AWAY_MS,
    BRICKS_CLEARED_AWAY_MS, BRICKS_WALL_MS, BRICKS_LAUNCH_WAIT_MS, TENNIS_SERVE_GAP_MS,
    BRICKS_LAUNCH_STAGGER_MS, SNAKE_RIVAL_WARNING_MS, SNAKE_RIVAL_RETURN_MS,
  };
  int whole = 1;
  for (size_t i = 0; i < sizeof durations / sizeof durations[0]; i++) {
    whole = whole && durations[i] % FRAME_MS == 0;
  }
  expect(whole, "every beat and wait lasts a whole number of 50 Hz frames");
  const int tennis_gap = TENNIS_AWAY_MS + TENNIS_SERVE_WAIT_MS;
  const int bricks_gap = BRICKS_AWAY_MS + BRICKS_LAUNCH_WAIT_MS;
  expect(tennis_gap >= 1500 && bricks_gap >= 1500, "a lost ball leaves a clear gap before play");
}

static void test_bricks_levels(void) {
  struct bricks_game game;
  bricks_start(&game);
  expect(bricks_left(&game) == BRICKS_COUNT, "the first level is full");
  expect(game.lives == BRICKS_LIVES, "three balls to start");
  int yellow = -1;
  for (int i = 0; i < BRICKS_COUNT && yellow < 0; i++) {
    if (game.kinds[i] == BRICKS_YELLOW) yellow = i;
  }
  expect(yellow >= 0 && game.hits_left[yellow] == 2, "yellow bricks take two hits");
  struct bricks_game second;
  bricks_start(&second);
  second.level = 1;
  memset(second.kinds, 0, sizeof second.kinds);
  second.kinds[0] = BRICKS_BLUE;
  second.hits_left[0] = 1;
  second.wall_ms = 0;
  second.balls[0].launch_wait_ms = 0;
  second.balls[0].live = 1;
  second.balls[0].x = bricks_brick_x(0) + 10;
  second.balls[0].y = bricks_brick_y(0) + BRICKS_BRICK_HEIGHT + 2;
  second.balls[0].speed_x = 0;
  second.balls[0].speed_y = -300;
  expect(bricks_advance(&second, 40) == BRICKS_CLEARED, "the last brick clears the level");
  expect(second.level == 2 && bricks_left(&second) == 0, "the cleared board stays empty a beat");
  const float frozen_y = second.balls[0].y;
  bricks_advance(&second, second.away_ms - 4);
  expect(second.balls[0].y == frozen_y && !bricks_left(&second),
    "the ball holds still in the beat");
  bricks_advance(&second, 4);
  expect(bricks_left(&second) > 0, "the next level loads");
  expect(second.wall_ms == BRICKS_WALL_MS, "the new wall springs in before the serve");
  expect(bricks_advance(&second, BRICKS_WALL_MS) == BRICKS_SERVE, "the wall ends with a serve");
  expect(second.balls[0].launch_wait_ms == BRICKS_LAUNCH_WAIT_MS,
    "the served ball waits on the paddle");
}

static void test_bricks_lost_ball_beat(void) {
  struct bricks_game game;
  bricks_start(&game);
  expect(game.wall_ms == BRICKS_WALL_MS, "the first wall springs in");
  expect(bricks_advance(&game, BRICKS_WALL_MS) == BRICKS_SERVE, "the first ball is served");
  game.balls[0].launch_wait_ms = 0;
  game.paddle_target = 0;
  game.paddle_x = 0;
  game.balls[0].x = BRICKS_WIDTH - 40;
  game.balls[0].y = BRICKS_PADDLE_Y + 20;
  game.balls[0].speed_x = 0;
  game.balls[0].speed_y = 400;
  expect(bricks_advance(&game, 200) == BRICKS_LOST_BALL, "a missed ball is lost");
  expect(game.lives == BRICKS_LIVES - 1 && game.away_ms > 0, "the lost ball starts the beat");
  const float out_at = game.balls[0].y;
  expect(bricks_advance(&game, game.away_ms - 4) == BRICKS_NOTHING,
    "nothing happens during the beat");
  expect(game.balls[0].y > out_at, "the lost ball keeps falling out of the field");
  expect(bricks_advance(&game, 4) == BRICKS_SERVE, "the beat ends with a serve");
  expect(game.balls[0].launch_wait_ms == BRICKS_LAUNCH_WAIT_MS,
    "the served ball waits on the paddle");
  expect(game.balls[0].y < BRICKS_PADDLE_Y, "the served ball sits on the paddle");
}

static void test_bricks_lives(void) {
  struct bricks_game game;
  bricks_start(&game);
  for (int life = 0; life < BRICKS_LIVES; life++) {
    game.away_ms = 0;
    game.wall_ms = 0;
    game.balls[0].launch_wait_ms = 0;
    game.balls[0].live = 1;
    game.paddle_target = 0;
    game.paddle_x = 0;
    game.balls[0].x = BRICKS_WIDTH - 40;
    game.balls[0].y = BRICKS_PADDLE_Y + 20;
    game.balls[0].speed_x = 0;
    game.balls[0].speed_y = 400;
    bricks_advance(&game, 200);
  }
  expect(game.over && !game.won && game.lives == 0, "losing three balls ends the game");
}

static void clear_last_brick(struct bricks_game *game, int level) {
  game->level = level;
  memset(game->kinds, 0, sizeof game->kinds);
  game->kinds[0] = BRICKS_BLUE;
  game->hits_left[0] = 1;
  game->wall_ms = 0;
  game->away_ms = 0;
  game->balls[0] = (struct bricks_ball){bricks_brick_x(0) + 10,
    bricks_brick_y(0) + BRICKS_BRICK_HEIGHT + 2, 0, -300, 0, 1};
}

static int gold_hits_left(const struct bricks_game *game) {
  for (int i = 0; i < BRICKS_COUNT; i++) {
    if (game->kinds[i] == BRICKS_YELLOW) return game->hits_left[i];
  }
  return 0;
}

static void test_bricks_rounds(void) {
  struct bricks_game game;
  bricks_start(&game);
  expect(game.round == 1 && game.ball_count == 1, "the first round has one ball");
  game.lives = 2;
  clear_last_brick(&game, BRICKS_LEVELS - 1);
  expect(bricks_advance(&game, 40) == BRICKS_GAME_OVER && game.won, "wall 3 wins the round");
  bricks_next_round(&game);
  expect(game.round == 2 && game.ball_count == 2 && game.level == 0, "round 2 has two balls");
  expect(game.lives == 3 && !game.over && bricks_left(&game) == BRICKS_COUNT,
    "a new round adds a life and the first wall");
  expect(gold_hits_left(&game) == 2, "gold chips take two hits in round 2");
  bricks_next_round(&game);
  expect(game.lives == BRICKS_LIVES, "lives stop at three");
  expect(gold_hits_left(&game) == 3, "gold chips take three hits from round 3");
  bricks_next_round(&game);
  bricks_next_round(&game);
  expect(game.round == 5 && game.ball_count == BRICKS_BALLS_MAX, "balls stop at four");
}

static void drop_ball(struct bricks_game *game, int index) {
  game->balls[index].launch_wait_ms = 0;
  game->balls[index].x = BRICKS_WIDTH - 40;
  game->balls[index].y = BRICKS_PADDLE_Y + 20;
  game->balls[index].speed_x = 0;
  game->balls[index].speed_y = 400;
}

static void test_bricks_many_balls(void) {
  struct bricks_game game;
  bricks_start(&game);
  bricks_next_round(&game);
  expect(bricks_advance(&game, BRICKS_WALL_MS) == BRICKS_SERVE, "round 2 serves");
  expect(game.balls[1].launch_wait_ms - game.balls[0].launch_wait_ms == BRICKS_LAUNCH_STAGGER_MS,
    "the balls leave the paddle one after another");
  expect(game.balls[0].x != game.balls[1].x, "waiting balls sit side by side");
  game.paddle_target = 0;
  game.paddle_x = 0;
  drop_ball(&game, 1);
  game.balls[0].launch_wait_ms = 10000;
  expect(bricks_advance(&game, 200) == BRICKS_NOTHING, "losing one of two balls is quiet");
  expect(game.lives == BRICKS_LIVES && !game.balls[1].live, "a life stays while a ball is left");
  drop_ball(&game, 0);
  expect(bricks_advance(&game, 200) == BRICKS_LOST_BALL, "losing the last ball costs a life");
  expect(game.lives == BRICKS_LIVES - 1, "the last ball takes a life");
  bricks_advance(&game, game.away_ms);
  expect(game.balls[0].live && game.balls[1].live, "both balls come back");
  bricks_start(&game);
  bricks_next_round(&game);
  memset(game.kinds, 0, sizeof game.kinds);
  game.kinds[0] = game.kinds[9] = game.kinds[20] = BRICKS_BLUE;
  game.hits_left[0] = game.hits_left[9] = game.hits_left[20] = 1;
  game.wall_ms = 0;
  for (int i = 0; i < 2; i++) {
    const int column = i ? 9 : 0;
    game.balls[i] = (struct bricks_ball){bricks_brick_x(column) + 10,
      bricks_brick_y(0) + BRICKS_BRICK_HEIGHT + 2, 0, -300, 0, 1};
  }
  bricks_advance(&game, 40);
  expect(!game.kinds[0] && !game.kinds[9] && game.kinds[20], "each ball breaks its own chip");
  expect(game.score == 2 * 2 * 10, "points are multiplied by the round");
}

static void test_bricks_gold_hits(void) {
  struct bricks_game game;
  bricks_start(&game);
  bricks_next_round(&game);
  bricks_next_round(&game);
  memset(game.kinds, 0, sizeof game.kinds);
  game.kinds[0] = BRICKS_YELLOW;
  game.hits_left[0] = (uint8_t)bricks_gold_hits(game.round);
  game.kinds[30] = BRICKS_BLUE;
  game.hits_left[30] = 1;
  game.wall_ms = 0;
  enum bricks_event events[3];
  for (int hit = 0; hit < 3; hit++) {
    game.balls[0] = (struct bricks_ball){bricks_brick_x(0) + 10,
      bricks_brick_y(0) + BRICKS_BRICK_HEIGHT + 2, 0, -300, 0, 1};
    events[hit] = bricks_advance(&game, 40);
  }
  expect(events[0] == BRICKS_CRACK && events[1] == BRICKS_CRACK && events[2] == BRICKS_BREAK,
    "a gold chip takes three hits in round 3");
  expect(game.score == 25 * 3, "a gold chip scores 25 times the round");
}

static void test_bricks_four_ball_cost(void) {
  struct bricks_game game;
  bricks_start(&game);
  for (int round = 1; round < BRICKS_BALLS_MAX; round++) bricks_next_round(&game);
  const clock_t started = clock();
  for (int frame = 0; frame < BRICKS_COST_FRAMES; frame++) {
    if (game.over) {
      bricks_start(&game);
      for (int round = 1; round < BRICKS_BALLS_MAX; round++) bricks_next_round(&game);
    }
    bricks_step(&game, frame % 50 < 25 ? 1 : -1);
    bricks_advance(&game, FRAME_MS);
  }
  const double seconds = (double)(clock() - started) / CLOCKS_PER_SEC;
  expect(seconds < BRICKS_COST_SECONDS, "four balls over 10,000 frames stay cheap");
}

static void open_course(struct runner_game *game) {
  runner_start(game, 7);
  runner_press(game);
  game->hazard_count = 0;
  game->platform_count = 0;
  game->cue_count = 0;
  game->course_end = 1e6f;
  game->clear_from = 1e6f;
  memset(game->pickups, 0, sizeof game->pickups);
  memset(game->ropes, 0, sizeof game->ropes);
}

static void add_runner_cue(struct runner_game *game, float opens, float seconds, float level) {
  const float speed = runner_speed(game);
  game->cues[game->cue_count++] = (struct runner_cue){opens, seconds * speed, level, 0, 0};
}

static void add_runner_hazard(struct runner_game *game, struct runner_hazard hazard) {
  game->hazards[game->hazard_count++] = hazard;
}

static int ms_until_landing(const struct runner_game *game) {
  struct runner_game copy = *game;
  for (int ms = RUNNER_STEP_MS; ms < 3000; ms += RUNNER_STEP_MS) {
    if (runner_advance(&copy, RUNNER_STEP_MS) & RUNNER_LAND) return ms;
  }
  return -1;
}

static unsigned run_until(struct runner_game *game, unsigned wanted, int limit_ms) {
  unsigned events = 0;
  for (int spent = 0; spent < limit_ms && !(events & wanted); spent += FRAME_MS) {
    events |= runner_advance(game, FRAME_MS);
  }
  return events;
}

static void test_runner_start(void) {
  struct runner_game game;
  runner_start(&game, 7);
  expect(game.lives == RUNNER_START_LIVES && !game.running && game.grounded,
    "runner waits on the ground with three lives");
  expect(game.hazard_count > 0 && game.hazards[0].kind == RUNNER_STACK &&
    game.hazards[0].height == 1, "the first hazard is one chip high");
  const float first_x = game.hazards[0].x;
  expect(first_x < RUNNER_WIDTH, "the first stack shows before the run starts");
  expect(runner_advance(&game, 1000) == 0 && game.hazards[0].x == first_x,
    "nothing moves before the first press");
  const float arrives = (first_x - RUNNER_X - RUNNER_SIZE) / runner_speed_at(0);
  expect(fabsf(arrives - RUNNER_FIRST_HAZARD_MS / 1000.0f) < 0.01f,
    "the first stack reaches the runner two seconds after the start");
}

static void test_runner_beam_in(void) {
  struct runner_game game;
  runner_start(&game, 7);
  runner_beam_in(&game);
  const float first_x = game.hazards[0].x;
  const struct runner_beam first = runner_beam(&game);
  expect(first.shown && !first.hero_shown && first.light == 0.0f,
    "the beam starts dark with the runner out of sight");
  unsigned events = 0;
  int landed_at = 0;
  for (int ms = FRAME_MS; ms < RUNNER_BEAM_MS; ms += FRAME_MS) {
    events = runner_advance(&game, FRAME_MS);
    if (events & RUNNER_BEAM_LANDED) landed_at = ms;
  }
  expect(landed_at == RUNNER_BEAM_MS * 60 / 100, "the runner lands 0.6 s into the beam");
  expect(!game.running && game.hazards[0].x == first_x && game.metres == 0,
    "the course holds still during the beam");
  runner_advance(&game, RUNNER_BEAM_HOLD_MS);
  expect(!game.running && game.grounded && !runner_beam(&game).shown &&
    game.hazards[0].x == first_x, "the runner stands on the ground after the beam fades");
  runner_advance(&game, FRAME_MS);
  expect(game.running && !game.beam_ms && !runner_beam(&game).shown,
    "the run starts by itself when the beam ends");
  const float arrives = (first_x - RUNNER_X - RUNNER_SIZE) / runner_speed_at(0);
  expect(fabsf(arrives - RUNNER_FIRST_HAZARD_MS / 1000.0f) < 0.01f,
    "the first stack still reaches the runner two seconds after the run starts");
}

static void test_runner_beam_skip(void) {
  struct runner_game game;
  runner_start(&game, 7);
  runner_beam_in(&game);
  runner_advance(&game, RUNNER_BEAM_SKIP_MS - FRAME_MS);
  expect(runner_press(&game) == 0 && !game.running && game.beam_ms > 0,
    "a press early in the beam is ignored");
  runner_advance(&game, 2 * FRAME_MS);
  expect(runner_press(&game) == 0 && game.running && game.grounded && game.rise == 0,
    "a later press skips the beam without a jump");
  expect(!runner_beam(&game).shown, "a skipped beam is gone");
  expect(runner_press(&game) == RUNNER_JUMP, "the next press jumps");
  struct runner_game running;
  runner_start(&running, 7);
  running.running = 1;
  runner_beam_in(&running);
  expect(!running.beam_ms && !runner_beam(&running).shown, "a running runner never beams in");
}

static void test_runner_beam_curve(void) {
  const struct runner_beam start = runner_beam_at(0, RUNNER_BEAM_MS);
  const struct runner_beam lit = runner_beam_at(RUNNER_BEAM_MS / 5, RUNNER_BEAM_MS);
  const struct runner_beam falling = runner_beam_at(RUNNER_BEAM_MS * 2 / 5, RUNNER_BEAM_MS);
  const struct runner_beam landed = runner_beam_at(RUNNER_BEAM_MS * 3 / 5, RUNNER_BEAM_MS);
  const struct runner_beam fading = runner_beam_at(RUNNER_BEAM_MS * 4 / 5, RUNNER_BEAM_MS);
  expect(start.shown && start.drop == RUNNER_BEAM_DROP && !start.hero_shown,
    "the runner waits above the field as the beam lights");
  expect(lit.light == 1.0f && lit.hero_shown && lit.drop < RUNNER_BEAM_DROP,
    "the beam is at full light as the runner drops");
  expect(falling.drop > 0 && falling.drop < lit.drop, "the runner falls down the beam");
  expect(landed.landed && landed.drop == 0 && landed.light == 1.0f,
    "the runner lands on the ground");
  expect(fading.landed && fading.light > 0 && fading.light < 1, "the beam fades after landing");
  expect(!runner_beam_at(RUNNER_BEAM_MS, RUNNER_BEAM_MS).shown, "the beam ends on time");
  const int drop_ms = RUNNER_BEAM_MS * 15 / 100;
  float before = runner_beam_at(drop_ms, RUNNER_BEAM_MS).drop;
  float last_step = 0;
  int speeds_up = 1;
  for (int ms = drop_ms + 10; ms <= RUNNER_BEAM_MS * 60 / 100; ms += 10) {
    const float drop = runner_beam_at(ms, RUNNER_BEAM_MS).drop;
    speeds_up = speeds_up && before - drop >= last_step;
    last_step = before - drop;
    before = drop;
  }
  expect(speeds_up && before == 0, "the runner speeds up as it falls");
}

static void test_runner_respawn_beam(void) {
  struct runner_game game;
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 60, RUNNER_CHIP, RUNNER_STACK, 2, 0});
  run_until(&game, RUNNER_LIFE_LOST, 2000);
  expect(game.respawn_ms > RUNNER_RESPAWN_BEAM_MS, "a lost life waits before the beam");
  expect(!runner_beam(&game).shown, "no beam while the runner bursts");
  unsigned events = 0;
  for (int spent = 0; spent < RUNNER_RESPAWN_MS - RUNNER_RESPAWN_BEAM_MS; spent += FRAME_MS) {
    events |= runner_advance(&game, FRAME_MS);
  }
  expect(events & RUNNER_BEAM_START && runner_beam(&game).shown,
    "the runner beams back in for the last half second of the respawn");
  expect(game.hazard_count == 0 || game.hazards[0].x > RUNNER_X + RUNNER_SIZE,
    "the landing spot is clear before the runner lands");
  events = 0;
  for (int spent = 0; game.respawn_ms > 0 && spent < RUNNER_RESPAWN_BEAM_MS; spent += FRAME_MS) {
    events |= runner_advance(&game, FRAME_MS);
  }
  expect(events & RUNNER_BEAM_LANDED && game.respawn_ms == 0 && game.running && game.grounded,
    "the runner lands and runs on with no press");
}

static void test_runner_press_order(void) {
  struct runner_game game;
  runner_start(&game, 7);
  expect(runner_press(&game) == 0 && game.running && game.grounded,
    "the first press starts the run without a jump");
  game.hazard_count = 0;
  game.course_end = 1e6f;
  expect(runner_press(&game) == RUNNER_JUMP && game.rise == RUNNER_JUMP_SPEED,
    "the next press jumps");
  runner_advance(&game, 200);
  expect(runner_press(&game) == RUNNER_AIR_JUMP && game.rise == RUNNER_AIR_JUMP_SPEED,
    "a press in the air jumps again");
  runner_advance(&game, 100);
  expect(runner_press(&game) == 0 && game.rise < RUNNER_AIR_JUMP_SPEED, "a third press is ignored");
  const unsigned landing = run_until(&game, RUNNER_LAND, 3000);
  expect(landing & RUNNER_LAND && game.grounded, "the runner lands");
  expect(runner_press(&game) == RUNNER_JUMP, "a press after landing jumps again");
  float apex = 0;
  for (int i = 0; i < 100 && !game.grounded; i++) {
    runner_advance(&game, FRAME_MS);
    apex = fmaxf(apex, game.height);
  }
  expect(apex > 150 && apex < 165, "one jump rises about 161 units");
}

static void test_runner_press_windows(void) {
  struct runner_game game;
  open_course(&game);
  runner_press(&game);
  runner_advance(&game, 100);
  runner_press(&game);
  runner_advance(&game, 200);
  struct runner_game late = game;
  const int early_ms = ms_until_landing(&game) - (RUNNER_BUFFER_MS - 20);
  runner_advance(&game, early_ms);
  expect(runner_press(&game) == 0 && game.buffer_ms > 0, "a press just before landing waits");
  expect(run_until(&game, RUNNER_LAND, 1000) & RUNNER_JUMP && !game.grounded,
    "the waiting press jumps on landing");
  runner_advance(&late, ms_until_landing(&late) - (RUNNER_BUFFER_MS + 80));
  expect(runner_press(&late) == 0 && late.buffer_ms == 0, "an earlier press is ignored");
  const unsigned landed = run_until(&late, RUNNER_LAND, 1000);
  expect(!(landed & RUNNER_JUMP) && late.grounded, "the ignored press does not jump on landing");
  struct runner_game edge;
  open_course(&edge);
  add_runner_hazard(&edge, (struct runner_hazard){RUNNER_X + 60, 300, RUNNER_GAP, 0, 0});
  int walked = 0;
  while (edge.grounded && walked < 1000) {
    runner_advance(&edge, RUNNER_STEP_MS);
    walked += RUNNER_STEP_MS;
  }
  struct runner_game later = edge;
  runner_advance(&edge, RUNNER_COYOTE_MS - 20);
  expect(runner_press(&edge) == RUNNER_JUMP, "a press just after the edge is a full jump");
  runner_advance(&later, RUNNER_COYOTE_MS + 20);
  expect(runner_press(&later) == RUNNER_AIR_JUMP,
    "a press after the edge allowance is the air jump");
}

static void test_runner_collisions(void) {
  struct runner_game game;
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 120, RUNNER_CHIP, RUNNER_STACK, 1, 0});
  unsigned events = run_until(&game, RUNNER_LIFE_LOST, 2000);
  expect(events & RUNNER_CRASH && game.lives == RUNNER_START_LIVES - 1,
    "running into a stack crashes");
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 120, 160, RUNNER_BAR, 0, 0});
  events = run_until(&game, RUNNER_LIFE_LOST, 2000);
  expect(!(events & RUNNER_LIFE_LOST), "running under a low bar is safe");
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 60, 160, RUNNER_BAR, 0, 0});
  runner_press(&game);
  events = run_until(&game, RUNNER_LIFE_LOST, 2000);
  expect(events & RUNNER_CRASH, "jumping into a low bar crashes");
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 60, 200, RUNNER_GAP, 0, 0});
  events = run_until(&game, RUNNER_LIFE_LOST, 2000);
  expect(events & RUNNER_FALL && !(events & RUNNER_CRASH), "running into a gap falls");
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 140, RUNNER_CHIP, RUNNER_STACK,
    RUNNER_TALLEST_STACK, 0});
  runner_advance(&game, 200);
  runner_press(&game);
  events = run_until(&game, RUNNER_LAND, 2000);
  expect(events & RUNNER_CRASH, "one jump does not clear four chips");
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 300, RUNNER_CHIP, RUNNER_STACK,
    RUNNER_TALLEST_STACK, 0});
  add_runner_cue(&game, RUNNER_X + 320 - 0.65f * runner_speed(&game), 0.29f, 0);
  events = 0;
  for (int i = 0; i < 150 && !(events & RUNNER_LIFE_LOST); i++) {
    if (runner_press_due(&game)) events |= runner_press(&game);
    events |= runner_advance(&game, FRAME_MS);
  }
  expect(events & RUNNER_AIR_JUMP && !(events & RUNNER_LIFE_LOST), "two jumps clear four chips");
}

static void test_runner_speed_curve(void) {
  expect(runner_speed_at(0) == 8 * RUNNER_UNITS_PER_METRE, "the run starts at 8 m/s");
  expect(runner_speed_at(400) == 12 * RUNNER_UNITS_PER_METRE, "speed is 12 m/s at 400 m");
  expect(runner_speed_at(800) == 16 * RUNNER_UNITS_PER_METRE, "speed reaches 16 m/s at 800 m");
  expect(runner_speed_at(3999) == 16 * RUNNER_UNITS_PER_METRE, "speed holds at 16 m/s to zone 4");
  expect(runner_speed_at(4000) == 16.25f * RUNNER_UNITS_PER_METRE, "zone 5 runs at 16.25 m/s");
  expect(runner_speed_at(11000) == 18 * RUNNER_UNITS_PER_METRE, "zone 12 runs at 18 m/s");
  expect(runner_speed_at(60000) == 18 * RUNNER_UNITS_PER_METRE, "speed stops at 18 m/s");
  expect(runner_press_floor(13000) == 0.15f && runner_press_floor(90000) == 0.15f,
    "the press floor stops at 150 ms in zone 14");
  int rising = 1;
  for (int metres = 1; metres <= 20000; metres++) {
    rising = rising && runner_speed_at(metres) >= runner_speed_at(metres - 1);
  }
  expect(rising, "speed never drops");
}

static void test_runner_scoring(void) {
  struct runner_game game;
  open_course(&game);
  game.pickups[0] = (struct runner_pickup){RUNNER_X + 40, 8, 1, 0, 0};
  const unsigned events = run_until(&game, RUNNER_CHIP_TAKEN, 1000);
  expect(events & RUNNER_CHIP_TAKEN && game.chips == 1, "running into a yellow chip takes it");
  expect(game.score == game.metres + RUNNER_CHIP_POINTS, "score is metres plus 10 a chip");
  open_course(&game);
  game.metres = 99;
  game.metre_part = RUNNER_UNITS_PER_METRE - 1;
  expect(runner_advance(&game, FRAME_MS) & RUNNER_MILESTONE && game.metres == 100,
    "every 100 m is a milestone");
  expect(!(runner_advance(&game, FRAME_MS) & RUNNER_MILESTONE), "one milestone per 100 m");
}

static void test_runner_whole_frames(void) {
  const int durations[] = {
    RUNNER_BUFFER_MS, RUNNER_COYOTE_MS, RUNNER_FIRST_HAZARD_MS, RUNNER_RESPAWN_MS,
    RUNNER_BLINKING_MS, RUNNER_SHIELD_FALL_MS,
  };
  int whole = 1;
  for (size_t i = 0; i < sizeof durations / sizeof durations[0]; i++) {
    whole = whole && durations[i] % FRAME_MS == 0;
  }
  expect(whole, "every runner wait lasts a whole number of 50 Hz frames");
  struct runner_game one;
  struct runner_game five;
  runner_start(&one, 11);
  runner_start(&five, 11);
  int same = 1;
  for (int round = 0; round < 300; round++) {
    if (round % 7 == 0) {
      runner_press(&one);
      runner_press(&five);
    }
    const unsigned whole_events = runner_advance(&one, 5 * FRAME_MS);
    unsigned frame_events = 0;
    for (int i = 0; i < 5; i++) frame_events |= runner_advance(&five, FRAME_MS);
    same = same && whole_events == frame_events && !memcmp(&one, &five, sizeof one);
  }
  expect(same, "one 100 ms advance matches five 20 ms frames");
}

static void test_runner_lives(void) {
  struct runner_game game;
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 60, RUNNER_CHIP, RUNNER_STACK, 2, 0});
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 400, RUNNER_CHIP, RUNNER_STACK, 2, 0});
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 2000, RUNNER_CHIP, RUNNER_STACK, 1,
    0});
  const unsigned lost = run_until(&game, RUNNER_LIFE_LOST, 2000);
  expect(lost & RUNNER_LIFE_LOST && game.respawn_ms > 0, "a hit starts the respawn pause");
  expect(runner_press(&game) == 0, "presses wait out the respawn");
  const float frozen = game.hazards[game.hazard_count - 1].x;
  runner_advance(&game, RUNNER_RESPAWN_MS - 2 * FRAME_MS);
  expect(game.hazards[game.hazard_count - 1].x == frozen,
    "the course holds still during the respawn");
  runner_advance(&game, 2 * FRAME_MS);
  expect(game.respawn_ms == 0 && game.blinking_ms > 0 && game.grounded,
    "the runner comes back on the ground and blinks");
  expect(game.hazard_count == 1 && game.hazards[0].x > RUNNER_X + 1000,
    "the nearest hazards are cleared");
  open_course(&game);
  unsigned events = 0;
  for (int life = 0; life < RUNNER_START_LIVES; life++) {
    game.respawn_ms = 0;
    game.blinking_ms = 0;
    add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 50, RUNNER_CHIP, RUNNER_STACK, 1,
      0});
    events = run_until(&game, RUNNER_LIFE_LOST, 2000);
  }
  expect(events & RUNNER_GAME_OVER && game.over && game.lives == 0,
    "losing three lives ends the run");
  expect(runner_press(&game) == 0 && runner_advance(&game, 1000) == 0,
    "nothing moves after the end");
}

static void test_runner_bonus_lives(void) {
  struct runner_game game;
  open_course(&game);
  game.metres = RUNNER_BONUS_LIFE_METRES - 1;
  game.next_milestone = RUNNER_BONUS_LIFE_METRES;
  game.metre_part = RUNNER_UNITS_PER_METRE - 1;
  unsigned events = runner_advance(&game, FRAME_MS);
  expect(events & RUNNER_LIFE_GAINED && game.lives == RUNNER_START_LIVES + 1, "500 m adds a life");
  game.metres = 2 * RUNNER_BONUS_LIFE_METRES - 2;
  runner_advance(&game, FRAME_MS);
  expect(game.lives == RUNNER_START_LIVES + 1, "no bonus life between the 500 m marks");
  run_until(&game, RUNNER_LIFE_GAINED, 1000);
  expect(game.lives == RUNNER_MOST_LIVES, "1000 m adds another");
  game.metres = 3 * RUNNER_BONUS_LIFE_METRES - 1;
  game.metre_part = RUNNER_UNITS_PER_METRE - 1;
  events = runner_advance(&game, FRAME_MS);
  const int capped = game.lives == RUNNER_MOST_LIVES && !(events & RUNNER_LIFE_GAINED);
  expect(capped && events & RUNNER_MILESTONE, "lives stop at five");
  game.lives = RUNNER_START_LIVES;
  game.metres = 4 * RUNNER_BONUS_LIFE_METRES - 1;
  game.metre_part = RUNNER_UNITS_PER_METRE - 1;
  events = runner_advance(&game, FRAME_MS);
  expect(events & RUNNER_LIFE_GAINED && game.lives == RUNNER_START_LIVES + 1, "2000 m adds a life");
  const int gained_at[] = {3000, 4000, 6000, 8000};
  int gained = 0;
  for (size_t i = 0; i < sizeof gained_at / sizeof gained_at[0]; i++) {
    game.lives = RUNNER_START_LIVES;
    game.metres = gained_at[i] - 1;
    game.metre_part = RUNNER_UNITS_PER_METRE - 1;
    gained |= (runner_advance(&game, FRAME_MS) & RUNNER_LIFE_GAINED) ? 1 << i : 0;
  }
  expect(gained == (1 << 1 | 1 << 3), "after 2000 m a life comes only at 4000 m and 8000 m");
}

enum runner_player {
  RUNNER_LAZY, RUNNER_EARLY, RUNNER_LATE, RUNNER_EAGER, RUNNER_CLIMBER, RUNNER_PLAYERS
};

struct runner_run {
  unsigned events;
  int lost;
  int caught;
  int sprung;
  int on_ledge;
  int chained;
  int shield_shown;
  int fair;
  int on_deck;
  int pad_route;
  int deck_seen_at;
  int pad_seen_at;
  int flyer_seen_at;
  int portal_seen_at;
  int bounced;
  int ported;
  int stalled;
  int unnoticed;
  int above_ceiling;
};

struct runner_steer {
  int was_due;
  int due_ms;
  int wait_ms;
  int sprung_ms;
  int air_ms;
};

struct runner_windows {
  int narrowest;
  int short_of_floor;
  int narrowest_air;
  int air_scanned;
};

static void *runner_shared(size_t bytes) {
  void *block = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
  return block == MAP_FAILED ? NULL : block;
}

static void run_apart(int count, void (*job)(int index, void *results), void *results) {
  for (int worker = 0; worker < RUNNER_WORKERS; worker++) {
    const pid_t child = fork();
    if (child > 0) continue;
    for (int i = worker; i < count; i += RUNNER_WORKERS) job(i, results);
    if (child == 0) _exit(0);
  }
  while (wait(NULL) > 0) continue;
}

static int runner_wait_ms(const struct runner_game *game, enum runner_player player) {
  const int airborne = !game->grounded && game->coyote_ms == 0;
  const int floor = airborne ? RUNNER_AIR_FLOOR_MS
    : (int)lroundf(runner_press_floor(game->metres) * 1000);
  if (player == RUNNER_LAZY) return floor / 2 / FRAME_MS * FRAME_MS;
  return player == RUNNER_LATE ? floor : 0;
}

static int runner_extra_ends(const struct runner_game *game) {
  struct runner_game next = *game;
  runner_advance(&next, FRAME_MS);
  return !runner_extra_due(&next);
}

static unsigned climb_runner(struct runner_game *game, struct runner_steer *steer, uint32_t seed) {
  const int extra = runner_extra_due(game);
  const int airborne = !game->grounded && game->coyote_ms == 0;
  if (extra && airborne && steer->air_ms < 0) steer->air_ms = 0;
  if (steer->air_ms < 0) {
    const int now = seed % 2 || runner_extra_ends(game);
    return extra && now ? runner_press(game) : 0;
  }
  if (steer->air_ms < (int)(seed * 37 % 12) * FRAME_MS) {
    steer->air_ms += FRAME_MS;
    return 0;
  }
  steer->air_ms = -1;
  return runner_press(game);
}

static unsigned steer_runner(struct runner_game *game, struct runner_steer *steer,
  enum runner_player player, uint32_t seed) {
  unsigned events = 0;
  const int due = runner_press_due(game);
  if (due && !steer->was_due) {
    steer->due_ms = 0;
    steer->wait_ms = runner_wait_ms(game, player);
  }
  steer->was_due = due;
  if (steer->wait_ms >= 0 && steer->due_ms >= steer->wait_ms) {
    events |= runner_press(game);
    steer->wait_ms = -1;
  }
  steer->due_ms += FRAME_MS;
  if (player == RUNNER_CLIMBER) return events | climb_runner(game, steer, seed);
  if (player != RUNNER_EAGER) return events;
  if (runner_extra_due(game)) events |= runner_press(game);
  const float let_go = 0.5f + 0.01f * (float)(seed * 7 % 35);
  const struct runner_rope *held = runner_rope_held(game);
  const int free = held && !runner_rope_swings_on(held);
  if (free && held->phase >= let_go) events |= runner_press(game);
  steer->sprung_ms = game->sprung ? steer->sprung_ms + FRAME_MS : 0;
  if (steer->sprung_ms == 100 + (int)(seed % 30) * 20) events |= runner_press(game);
  return events;
}

static int runner_chasm_under_ledge(const struct runner_game *game) {
  for (int i = 0; i < game->hazard_count; i++) {
    const struct runner_hazard *hazard = &game->hazards[i];
    if (hazard->kind != RUNNER_CHASM || hazard->inside) continue;
    for (int j = 0; j < game->platform_count; j++) {
      const struct runner_platform *ledge = &game->platforms[j];
      if (ledge->x < hazard->x + hazard->width && hazard->x < ledge->x + ledge->width) return 1;
    }
  }
  return 0;
}

static int runner_under_ledge_fair(const struct runner_game *game) {
  for (int j = 0; j < game->platform_count; j++) {
    const struct runner_platform *ledge = &game->platforms[j];
    if (ledge->height != RUNNER_LEDGE_LOW) continue;
    const float reach = runner_speed(game) * 0.3f;
    for (int i = 0; i < game->hazard_count; i++) {
      const struct runner_hazard *hazard = &game->hazards[i];
      const int low_enough = hazard->kind == RUNNER_STACK && hazard->height == 1;
      const int tall = hazard->kind == RUNNER_STACK && !low_enough;
      const int blocks = hazard->kind == RUNNER_BAR || tall;
      const int near = hazard->x < ledge->x + ledge->width + reach &&
        ledge->x < hazard->x + hazard->width;
      if (blocks && near) return 0;
    }
  }
  return 1;
}

static float runner_least_gap(int metres) {
  static const float rests[] = {0.8f, 0.75f, 0.7f, 0.65f, 0.6f, 0.55f};
  const int zone = metres / 1000 + 1;
  if (metres < 800) return 1.0f;
  if (zone <= 3) return 0.8f;
  return zone - 3 < 6 ? rests[zone - 3] : 0.5f;
}

static int runner_course_fair(const struct runner_game *game) {
  const float jump_seconds = 2 * RUNNER_JUMP_SPEED / RUNNER_GRAVITY;
  for (int i = 0; i < game->hazard_count; i++) {
    const struct runner_hazard *hazard = &game->hazards[i];
    const int metres = game->metres + (int)((hazard->x - RUNNER_X) / RUNNER_UNITS_PER_METRE);
    const float speed = runner_speed_at(metres);
    if (hazard->kind == RUNNER_GAP && hazard->width > 0.55f * jump_seconds * speed + 1) return 0;
    if (i == 0 || hazard->inside) continue;
    const struct runner_hazard *before = &game->hazards[i - 1];
    const int plain = hazard->kind <= RUNNER_GAP && before->kind <= RUNNER_GAP;
    if (!plain) continue;
    const float apart = hazard->x - before->x - before->width;
    const float least = runner_least_gap(metres) * runner_speed_at(metres - 2);
    if (apart < 0.98f * least) return 0;
    const int bar_after_gap = hazard->kind == RUNNER_BAR && before->kind == RUNNER_GAP;
    if (bar_after_gap && apart < 0.4f * speed) return 0;
  }
  return runner_under_ledge_fair(game);
}

static int runner_noticed(const struct runner_game *game) {
  const float latest = RUNNER_WIDTH - RUNNER_NOTICE_SECONDS * runner_speed(game);
  float nearest = RUNNER_WIDTH * 4;
  for (int i = 0; i < game->hazard_count; i++) {
    const float x = game->hazards[i].x;
    if (x >= RUNNER_X && x < nearest) nearest = x;
  }
  for (int i = 0; i < game->platform_count; i++) {
    const float x = game->platforms[i].x;
    if (x >= RUNNER_X && x < nearest) nearest = x;
  }
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    const float x = game->flyers[i].x;
    if (game->flyers[i].shown && x >= RUNNER_X && x < nearest) nearest = x;
  }
  const float ring = game->portal.x;
  if (game->portal.shown && ring >= RUNNER_X && ring < nearest) nearest = ring;
  return nearest > RUNNER_WIDTH || nearest <= latest;
}

static void note_runner_objects(const struct runner_game *game, struct runner_run *run) {
  for (int i = 0; i < game->platform_count; i++) {
    const int deck = game->platforms[i].height == RUNNER_DECK_HIGH;
    if (deck && !run->deck_seen_at) run->deck_seen_at = game->metres;
  }
  for (int i = 0; i < game->cue_count; i++) {
    const int air = game->cues[i].extra == RUNNER_AIR_CUE;
    if (air && !run->pad_seen_at) run->pad_seen_at = game->metres;
  }
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    run->shield_shown |= game->pickups[i].shown && game->pickups[i].kind == RUNNER_SHIELD_CHIP;
  }
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    if (game->flyers[i].shown && !run->flyer_seen_at) run->flyer_seen_at = game->metres;
  }
  if (game->portal.shown && !run->portal_seen_at) run->portal_seen_at = game->metres;
}

static struct runner_run run_runner(uint32_t seed, enum runner_player player) {
  struct runner_game game;
  struct runner_run run = {.fair = 1};
  struct runner_steer steer = {0, 0, -1, 0, -1};
  runner_start(&game, seed);
  runner_press(&game);
  int was_due = 0;
  int air_jumped = 0;
  while (game.metres < RUNNER_COURSE_METRES && !game.over && !run.lost) {
    const int due = runner_press_due(&game);
    if (due && !was_due) run.unnoticed += !runner_noticed(&game);
    was_due = due;
    const unsigned pressed = steer_runner(&game, &steer, player, seed);
    if (pressed & RUNNER_AIR_JUMP) air_jumped = game.carry > 0;
    const unsigned events = runner_advance(&game, FRAME_MS);
    run.events |= pressed | events;
    run.lost = (events & (RUNNER_LIFE_LOST | RUNNER_SHIELD_BROKEN)) != 0;
    run.caught |= (events & RUNNER_CATCH) != 0;
    run.sprung |= (events & RUNNER_SPRUNG) != 0;
    run.on_ledge |= (events & RUNNER_LAND) && game.height > 0;
    run.on_deck |= (events & RUNNER_LAND) && game.height == RUNNER_DECK_HIGH;
    run.bounced |= ((pressed | events) & RUNNER_BOUNCE) != 0;
    run.ported |= ((pressed | events) & RUNNER_PORTAL) != 0;
    if (events & RUNNER_LAND) {
      run.pad_route |= air_jumped && game.height == RUNNER_LEDGE_HIGH;
      air_jumped = 0;
    }
    run.chained |= runner_chasm_under_ledge(&game);
    run.stalled |= game.course_end < RUNNER_WIDTH + RUNNER_COURSE_AHEAD;
    run.above_ceiling |= game.height > RUNNER_CEILING;
    note_runner_objects(&game, &run);
    run.fair = run.fair && runner_course_fair(&game);
  }
  return run;
}

static void run_runner_job(int index, void *results) {
  struct runner_run *runs = results;
  runs[index] = run_runner((uint32_t)(index % RUNNER_SEEDS + 1),
    (enum runner_player)(index / RUNNER_SEEDS));
}

static int runner_survives_press(struct runner_game game, int delay_ms) {
  struct runner_steer steer = {1, 0, -1, 0, -1};
  game.shields = 0;
  for (int spent = 0; spent < delay_ms; spent += FRAME_MS) {
    if (runner_advance(&game, FRAME_MS) & RUNNER_LOSS) return 0;
  }
  runner_press(&game);
  for (int spent = 0; spent < RUNNER_HORIZON_MS; spent += FRAME_MS) {
    steer_runner(&game, &steer, RUNNER_EARLY, 1);
    if (runner_advance(&game, FRAME_MS) & RUNNER_LOSS) return 0;
  }
  return 1;
}

static int runner_window_ms(const struct runner_game *game, int limit) {
  int window = 0;
  while (window < limit && runner_survives_press(*game, window + FRAME_MS)) window += FRAME_MS;
  return window;
}

static int runner_climbs_after(struct runner_game game, int delay_ms) {
  game.shields = 0;
  for (int spent = 0; spent < delay_ms; spent += FRAME_MS) runner_advance(&game, FRAME_MS);
  if (runner_rope_held(&game)) {
    runner_press(&game);
    return (run_until(&game, RUNNER_CATCH | RUNNER_LAND | RUNNER_LOSS, 1500) & RUNNER_CATCH) != 0;
  }
  if (!(runner_press(&game) & RUNNER_AIR_JUMP)) return 0;
  const unsigned events = run_until(&game, RUNNER_LAND | RUNNER_LOSS, 3000);
  return (events & RUNNER_LAND) && !(events & RUNNER_LOSS) && game.height >= RUNNER_LEDGE_HIGH;
}

static int runner_air_window_ms(const struct runner_game *game) {
  int window = 0;
  while (window < RUNNER_WIDEST_WINDOW_MS && runner_climbs_after(*game, window)) window += FRAME_MS;
  return window;
}

static void scan_runner_windows(int index, void *results) {
  struct runner_windows *found = &((struct runner_windows *)results)[index];
  const uint32_t seed = (uint32_t)index + 1;
  struct runner_game game;
  struct runner_steer steer = {0, 0, -1, 0, -1};
  runner_start(&game, seed);
  runner_press(&game);
  *found = (struct runner_windows){RUNNER_WIDEST_WINDOW_MS, 0, RUNNER_WIDEST_WINDOW_MS, 0};
  int was_due = 0;
  int was_air = 0;
  while (game.metres < RUNNER_COURSE_METRES && !game.over) {
    const int due = runner_press_due(&game);
    if (due && !was_due) {
      const int airborne = !game.grounded && game.coyote_ms == 0;
      const int floor = airborne ? RUNNER_AIR_FLOOR_MS
        : (int)lroundf(runner_press_floor(game.metres) * 1000);
      const int limit = found->narrowest > floor ? found->narrowest : floor;
      const int window = runner_window_ms(&game, limit);
      if (window < found->narrowest) found->narrowest = window;
      if (window < floor) found->short_of_floor++;
    }
    was_due = due;
    const int air = runner_extra_due(&game) && !game.grounded && game.coyote_ms == 0;
    if (air && !was_air) {
      const int window = runner_air_window_ms(&game);
      if (window < found->narrowest_air) found->narrowest_air = window;
      found->air_scanned++;
    }
    was_air = air;
    steer_runner(&game, &steer, RUNNER_CLIMBER, seed);
    if (runner_advance(&game, FRAME_MS) & RUNNER_LIFE_LOST) break;
  }
}

static void expect_runner_player(enum runner_player player, const struct runner_run *runs) {
  static const char *const names[RUNNER_PLAYERS] = {
    "a lazy", "an early", "a late", "an eager", "a climber",
  };
  int survived = 0;
  int covered = 0;
  for (int seed = 0; seed < RUNNER_SEEDS; seed++) {
    const struct runner_run *run = &runs[player * RUNNER_SEEDS + seed];
    survived += !run->lost;
    const int climbed = player != RUNNER_CLIMBER ||
      (run->on_deck && run->pad_route && run->bounced && run->ported);
    covered += run->caught && run->sprung && run->on_ledge && run->chained && run->shield_shown &&
      (run->events & RUNNER_AIR_JUMP) && climbed;
  }
  char name[128];
  snprintf(name, sizeof name, "%s player survives %d m on every seed", names[player],
    RUNNER_COURSE_METRES);
  expect(survived == RUNNER_SEEDS, name);
  snprintf(name, sizeof name, "%s player meets every mechanic on every course", names[player]);
  expect(covered == RUNNER_SEEDS, name);
}

static void test_runner_fair_course(void) {
  const int count = RUNNER_PLAYERS * RUNNER_SEEDS;
  struct runner_run *runs = runner_shared(sizeof *runs * (size_t)count);
  run_apart(count, run_runner_job, runs);
  int fair = 1;
  int stalled = 0;
  int unnoticed = 0;
  int above = 0;
  int late_lessons = 0;
  for (int i = 0; i < count; i++) {
    fair = fair && runs[i].fair;
    stalled += runs[i].stalled;
    unnoticed += runs[i].unnoticed;
    above += runs[i].above_ceiling;
    late_lessons += !runs[i].deck_seen_at || runs[i].deck_seen_at > RUNNER_DECK_LESSON +
      RUNNER_LESSON_REACH;
    late_lessons += !runs[i].pad_seen_at || runs[i].pad_seen_at > RUNNER_PAD_LESSON +
      RUNNER_LESSON_REACH;
    late_lessons += !runs[i].flyer_seen_at || runs[i].flyer_seen_at > RUNNER_FLYER_LESSON +
      RUNNER_LESSON_REACH;
    late_lessons += !runs[i].portal_seen_at || runs[i].portal_seen_at > RUNNER_PORTAL_LESSON +
      RUNNER_LESSON_REACH;
  }
  for (int player = 0; player < RUNNER_PLAYERS; player++) {
    expect_runner_player((enum runner_player)player, runs);
  }
  munmap(runs, sizeof *runs * (size_t)count);
  expect(fair, "hazards keep their spacing, gaps stay jumpable, ledges sit over low objects");
  expect(!stalled, "the course always reaches 160 units past the field edge");
  expect(!unnoticed, "every object shows 0.4 s or more before its press window opens");
  expect(!above, "the runner never rises above the ceiling");
  expect(!late_lessons,
    "every course shows a deck, a rope pad, a flyer and a portal within 1000 m of their lessons");
  struct runner_windows *windows = runner_shared(sizeof *windows * RUNNER_SEEDS);
  run_apart(RUNNER_SEEDS, scan_runner_windows, windows);
  struct runner_windows worst = {RUNNER_WIDEST_WINDOW_MS, 0, RUNNER_WIDEST_WINDOW_MS, 0};
  for (int i = 0; i < RUNNER_SEEDS; i++) {
    if (windows[i].narrowest < worst.narrowest) worst.narrowest = windows[i].narrowest;
    const int air = windows[i].narrowest_air;
    if (air < worst.narrowest_air) worst.narrowest_air = air;
    worst.short_of_floor += windows[i].short_of_floor;
    worst.air_scanned += windows[i].air_scanned;
  }
  munmap(windows, sizeof *windows * RUNNER_SEEDS);
  printf("runner: narrowest press window %d ms on %d seeds; narrowest air cue %d ms over %d\n",
    worst.narrowest, RUNNER_SEEDS, worst.narrowest_air, worst.air_scanned);
  expect(!worst.short_of_floor, "every required press has a window at least as long as the floor");
  expect(worst.air_scanned > RUNNER_SEEDS && worst.narrowest_air >= RUNNER_AIR_FLOOR_MS,
    "every air cue gives 250 ms in which an air jump reaches the pad");
}

#define RUNNER_BAIT_SHARE_SEEDS 400
#define RUNNER_BAIT_SWEEP_SEEDS 12
#define RUNNER_BAIT_RUNS 24
#define RUNNER_BAIT_RUN_METRES 12000
#define RUNNER_BAIT_GROUND_STEP_MS 4
#define RUNNER_BAIT_AIR_STEP_MS 8
#define RUNNER_BAIT_REACH_MS 6000
#define RUNNER_BAIT_HORIZON_MS 2500
#define RUNNER_BAIT_EARLIEST 400
#define RUNNER_BAIT_RESULTS 128

static const int runner_bait_metres[] = {500, 1500, 3500, 6500, 9500, 13500};

#define RUNNER_BAIT_SPOTS ((int)(sizeof runner_bait_metres / sizeof runner_bait_metres[0]))

struct runner_bait_check {
  int checked;
  int unreached;
  int lost;
  int missed_all_chips;
  int empty_handed;
  int harmless;
  int unsafe_decline;
  int narrowest_ground_ms;
  int narrowest_air_ms;
  int earliest_metres;
};

static const struct runner_hazard *runner_bait_ahead(const struct runner_game *game) {
  for (int i = 0; i < game->cue_count; i++) {
    const struct runner_cue *cue = &game->cues[i];
    if (cue->extra != RUNNER_BAIT_CUE || cue->used) continue;
    for (int j = 0; j < game->hazard_count; j++) {
      const struct runner_hazard *hazard = &game->hazards[j];
      if (hazard->kind == RUNNER_BAR && hazard->x > cue->x) return hazard;
    }
  }
  return NULL;
}

static int runner_bait_chips(const struct runner_game *game, const struct runner_hazard *bar) {
  int count = 0;
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    const struct runner_pickup *pickup = &game->pickups[i];
    const int over = pickup->y > RUNNER_BAR_LOW + RUNNER_BAR_HEIGHT;
    const int across = pickup->x >= bar->x && pickup->x < bar->x + bar->width + 120.0f;
    count += pickup->shown && over && across;
  }
  return count;
}

static int runner_reach_bait(struct runner_game *game) {
  struct runner_steer steer = {0, 0, -1, 0, -1};
  for (int spent = 0; spent < RUNNER_BAIT_REACH_MS; spent += RUNNER_STEP_MS) {
    if (runner_bait_due(game) && game->grounded) return 1;
    if (spent % FRAME_MS == 0) steer_runner(game, &steer, RUNNER_EARLY, 1);
    if (runner_advance(game, RUNNER_STEP_MS) & RUNNER_LOSS) return 0;
  }
  return 0;
}

static int runner_due_ms(struct runner_game game, int step_ms) {
  int open = 0;
  while (runner_bait_due(&game) && open < 1000) {
    runner_advance(&game, step_ms);
    open += step_ms;
  }
  return open;
}

static int runner_survives_horizon(struct runner_game *game) {
  struct runner_steer steer = {0, 0, -1, 0, -1};
  for (int spent = 0; spent < RUNNER_BAIT_HORIZON_MS; spent += FRAME_MS) {
    steer_runner(game, &steer, RUNNER_EARLY, 1);
    if (runner_advance(game, FRAME_MS) & RUNNER_LOSS) return 0;
  }
  return 1;
}

static void sweep_runner_air(struct runner_game jumped, int chips_before,
  struct runner_bait_check *check, int *most_chips) {
  struct runner_game ready = jumped;
  for (int spent = 0; spent < 1000 && !runner_bait_due(&ready); spent += RUNNER_STEP_MS) {
    runner_advance(&ready, RUNNER_STEP_MS);
  }
  const int air_ms = runner_due_ms(ready, RUNNER_STEP_MS);
  if (air_ms < check->narrowest_air_ms) check->narrowest_air_ms = air_ms;
  int fewest = 1 << 30;
  for (int delay = 0; delay < air_ms; delay += RUNNER_BAIT_AIR_STEP_MS) {
    struct runner_game game = ready;
    runner_advance(&game, delay);
    if (!(runner_press(&game) & RUNNER_AIR_JUMP)) {
      check->lost++;
      continue;
    }
    const unsigned events = run_until(&game, RUNNER_LAND | RUNNER_LOSS, 3000);
    const int taken = game.chips - chips_before;
    if (taken < fewest) fewest = taken;
    if (taken > *most_chips) *most_chips = taken;
    if ((events & RUNNER_LOSS) || !runner_survives_horizon(&game)) check->lost++;
  }
  if (fewest == 0) check->empty_handed++;
}

static void check_runner_bait(struct runner_game game, struct runner_bait_check *check) {
  game.shields = 0;
  game.blinking_ms = 0;
  const struct runner_hazard *ahead = runner_bait_ahead(&game);
  if (!ahead) return;
  const int metres = game.metres + (int)((ahead->x - RUNNER_X) / RUNNER_UNITS_PER_METRE);
  if (metres < check->earliest_metres) check->earliest_metres = metres;
  check->checked++;
  if (!runner_reach_bait(&game)) {
    check->unreached++;
    return;
  }
  const int chips = runner_bait_chips(&game, runner_bait_ahead(&game));
  struct runner_game declined = game;
  if (!runner_survives_horizon(&declined)) check->unsafe_decline++;
  const int ground_ms = runner_due_ms(game, RUNNER_STEP_MS);
  if (ground_ms < check->narrowest_ground_ms) check->narrowest_ground_ms = ground_ms;
  int most_chips = 0;
  for (int delay = 0; delay < ground_ms; delay += RUNNER_BAIT_GROUND_STEP_MS) {
    struct runner_game jumped = game;
    runner_advance(&jumped, delay);
    const int chips_before = jumped.chips;
    if (!(runner_press(&jumped) & RUNNER_JUMP)) {
      check->lost++;
      continue;
    }
    struct runner_game single = jumped;
    if (!(run_until(&single, RUNNER_LAND | RUNNER_LOSS, 3000) & RUNNER_CRASH)) check->harmless++;
    sweep_runner_air(jumped, chips_before, check, &most_chips);
  }
  if (most_chips < chips) check->missed_all_chips++;
}

static int runner_bait_phrase(void) {
  for (int phrase = 0; phrase < runner_phrase_count(); phrase++) {
    for (uint32_t seed = 1; seed <= 40; seed++) {
      struct runner_game game;
      runner_start_phrases(&game, seed, 6500, phrase, phrase);
      if (runner_bait_ahead(&game)) return phrase;
    }
  }
  return -1;
}

static int runner_bait_share(int phrase, int metres) {
  int baited = 0;
  for (uint32_t seed = 1; seed <= RUNNER_BAIT_SHARE_SEEDS; seed++) {
    struct runner_game game;
    runner_start_phrases(&game, seed, metres, phrase, 0);
    baited += runner_bait_ahead(&game) == &game.hazards[0];
  }
  return baited * 100 / RUNNER_BAIT_SHARE_SEEDS;
}

static void check_forced_bait(int index, void *results) {
  struct runner_bait_check *check = &((struct runner_bait_check *)results)[index];
  const int phrase = runner_bait_phrase();
  const int metres = runner_bait_metres[index / RUNNER_BAIT_SWEEP_SEEDS];
  for (uint32_t seed = 1; seed <= 400 && check->checked < 1; seed++) {
    struct runner_game game;
    runner_start_phrases(&game, seed * 7 + (uint32_t)index, metres, phrase, 0);
    check_runner_bait(game, check);
  }
}

static void check_natural_bait(int index, void *results) {
  struct runner_bait_check *check = &((struct runner_bait_check *)results)[index];
  struct runner_game game;
  struct runner_steer steer = {0, 0, -1, 0, -1};
  runner_start(&game, (uint32_t)index + 101);
  runner_press(&game);
  game.lives = RUNNER_MOST_LIVES;
  float last_bait = -1;
  while (game.metres < RUNNER_BAIT_RUN_METRES && !game.over) {
    const struct runner_hazard *bait = runner_bait_ahead(&game);
    const float spot = bait ? (float)game.metres + (bait->x - RUNNER_X) / RUNNER_UNITS_PER_METRE : -1;
    if (bait && spot > last_bait + 5) {
      last_bait = spot;
      check_runner_bait(game, check);
    }
    steer_runner(&game, &steer, RUNNER_EARLY, 1);
    if (runner_advance(&game, FRAME_MS) & RUNNER_LOSS) game.lives = RUNNER_MOST_LIVES;
  }
}

static struct runner_bait_check runner_bait_total(const struct runner_bait_check *checks,
  int count) {
  struct runner_bait_check total = {0, 0, 0, 0, 0, 0, 0, 1000, 1000, 1 << 30};
  for (int i = 0; i < count; i++) {
    const struct runner_bait_check *one = &checks[i];
    total.checked += one->checked;
    total.unreached += one->unreached;
    total.lost += one->lost;
    total.missed_all_chips += one->missed_all_chips;
    total.empty_handed += one->empty_handed;
    total.harmless += one->harmless;
    total.unsafe_decline += one->unsafe_decline;
    if (one->checked && one->narrowest_ground_ms < total.narrowest_ground_ms) {
      total.narrowest_ground_ms = one->narrowest_ground_ms;
    }
    if (one->checked && one->narrowest_air_ms < total.narrowest_air_ms) {
      total.narrowest_air_ms = one->narrowest_air_ms;
    }
    if (one->earliest_metres < total.earliest_metres) total.earliest_metres = one->earliest_metres;
  }
  return total;
}

static void expect_runner_baits(const struct runner_bait_check *total, const char *where) {
  char name[160];
  snprintf(name, sizeof name, "%s: every bait is reached and every timed double jump clears it",
    where);
  expect(total->checked > 0 && !total->unreached && !total->lost, name);
  snprintf(name, sizeof name, "%s: one timed double jump takes every bait chip", where);
  expect(!total->missed_all_chips, name);
  snprintf(name, sizeof name, "%s: every timed double jump takes a bait chip", where);
  expect(!total->empty_handed, name);
  snprintf(name, sizeof name, "%s: a single jump for the chips falls onto the bar", where);
  expect(!total->harmless, name);
  snprintf(name, sizeof name, "%s: running under the bait stays safe", where);
  expect(!total->unsafe_decline, name);
  snprintf(name, sizeof name, "%s: the jump window is 60 ms or more and the air window 200 ms",
    where);
  expect(total->narrowest_ground_ms >= 60 && total->narrowest_air_ms >= 200, name);
}

static void test_runner_bait(void) {
  const int phrase = runner_bait_phrase();
  expect(phrase >= 0, "a lone bar phrase can carry a bait");
  if (phrase < 0) return;
  const int early = runner_bait_share(phrase, 200);
  const int first = runner_bait_share(phrase, 500);
  const int later = runner_bait_share(phrase, 6500);
  printf("runner: bait share %d%% at 200 m, %d%% at 500 m, %d%% at 6500 m\n", early, first, later);
  expect(early == 0, "no bait before 400 m");
  expect(first >= 15 && first <= 35, "about a quarter of lone bars carry a bait in zone 1");
  expect(later > first + 10, "the bait share rises with the zone");
  const int forced = RUNNER_BAIT_SPOTS * RUNNER_BAIT_SWEEP_SEEDS;
  struct runner_bait_check *checks = runner_shared(sizeof *checks * RUNNER_BAIT_RESULTS * 2);
  for (int i = 0; i < RUNNER_BAIT_RESULTS * 2; i++) {
    checks[i] = (struct runner_bait_check){0, 0, 0, 0, 0, 0, 0, 1000, 1000, 1 << 30};
  }
  run_apart(forced, check_forced_bait, checks);
  run_apart(RUNNER_BAIT_RUNS, check_natural_bait, checks + RUNNER_BAIT_RESULTS);
  const struct runner_bait_check placed = runner_bait_total(checks, forced);
  const struct runner_bait_check natural = runner_bait_total(checks + RUNNER_BAIT_RESULTS,
    RUNNER_BAIT_RUNS);
  munmap(checks, sizeof *checks * RUNNER_BAIT_RESULTS * 2);
  printf("runner: %d placed and %d course baits; narrowest jump window %d ms, air window %d ms\n",
    placed.checked, natural.checked, natural.narrowest_ground_ms < placed.narrowest_ground_ms
      ? natural.narrowest_ground_ms : placed.narrowest_ground_ms,
    natural.narrowest_air_ms < placed.narrowest_air_ms ? natural.narrowest_air_ms
      : placed.narrowest_air_ms);
  expect_runner_baits(&placed, "placed baits from 500 m to 13500 m");
  expect_runner_baits(&natural, "baits on whole courses");
  expect(natural.earliest_metres >= RUNNER_BAIT_EARLIEST, "whole courses show no bait before 400 m");
}

static const int runner_pair_zones[] = {4, 5, 6, 7, 8, 9, 10, 11, 12, 14};

#define RUNNER_PAIR_ZONES ((int)(sizeof runner_pair_zones / sizeof runner_pair_zones[0]))

static void check_runner_pair(int index, void *results) {
  int *failed = &((int *)results)[index];
  const int phrases = runner_phrase_count();
  const int pair = index / RUNNER_PAIR_ZONES;
  const int metres = (runner_pair_zones[index % RUNNER_PAIR_ZONES] - 1) * 1000 + 10;
  *failed = 0;
  for (int player = 0; player < RUNNER_PLAYERS; player++) {
    const uint32_t seed = (uint32_t)index + 1;
    struct runner_game game;
    struct runner_steer steer = {0, 0, -1, 0, -1};
    runner_start_phrases(&game, seed, metres, pair / phrases, pair % phrases);
    for (int spent = 0; spent < RUNNER_PAIR_MS; spent += FRAME_MS) {
      steer_runner(&game, &steer, (enum runner_player)player, seed);
      if (!(runner_advance(&game, FRAME_MS) & RUNNER_LOSS)) continue;
      *failed |= 1 << player;
      break;
    }
  }
}

static void test_runner_phrase_pairs(void) {
  const int *zones = runner_pair_zones;
  const int phrases = runner_phrase_count();
  const int count = phrases * phrases * RUNNER_PAIR_ZONES;
  int *failed = runner_shared(sizeof *failed * (size_t)count);
  run_apart(count, check_runner_pair, failed);
  int failures_seen = 0;
  int first = -1;
  for (int i = 0; i < count; i++) {
    failures_seen += failed[i] != 0;
    if (failed[i] && first < 0) first = i;
  }
  if (first >= 0) {
    const int zone_count = RUNNER_PAIR_ZONES;
    printf("runner: phrase %d then %d fails in zone %d for players %x\n",
      first / zone_count / phrases, first / zone_count % phrases, zones[first % zone_count],
      (unsigned)failed[first]);
  }
  munmap(failed, sizeof *failed * (size_t)count);
  expect(!failures_seen, "every player survives every ordered pair of phrases at 16 to 18 m/s");
}

static int runner_recovers(struct runner_game game, uint32_t seed) {
  game.shields = 0;
  for (int spent = 0; spent < 3000; spent += FRAME_MS) {
    if (runner_advance(&game, FRAME_MS) & RUNNER_LIFE_LOST) break;
  }
  if (!game.respawn_ms) return 1;
  struct runner_steer steer = {0, 0, -1, 0, -1};
  for (int spent = 0; spent < RUNNER_RESPAWN_MS + 3000; spent += FRAME_MS) {
    steer_runner(&game, &steer, RUNNER_LAZY, seed);
    if (runner_advance(&game, FRAME_MS) & RUNNER_LOSS) return 0;
  }
  return 1;
}

static void check_runner_respawn(int index, void *results) {
  int *recovered = &((int *)results)[index];
  const uint32_t seed = (uint32_t)index + 1;
  struct runner_game game;
  struct runner_steer steer = {0, 0, -1, 0, -1};
  runner_start(&game, seed);
  runner_press(&game);
  *recovered = 1;
  int was_due = 0;
  while (game.metres < RUNNER_COURSE_METRES && !game.over) {
    const int due = runner_press_due(&game);
    if (due && !was_due) *recovered = *recovered && runner_recovers(game, seed);
    was_due = due;
    steer_runner(&game, &steer, RUNNER_LAZY, seed);
    if (runner_advance(&game, FRAME_MS) & RUNNER_LIFE_LOST) break;
  }
}

static void test_runner_respawn(void) {
  int *recovered = runner_shared(sizeof *recovered * RUNNER_RESPAWN_SEEDS);
  run_apart(RUNNER_RESPAWN_SEEDS, check_runner_respawn, recovered);
  int all = 1;
  for (int i = 0; i < RUNNER_RESPAWN_SEEDS; i++) all = all && recovered[i];
  munmap(recovered, sizeof *recovered * RUNNER_RESPAWN_SEEDS);
  expect(all, "after any missed press the runner returns to a course it can play");
}

static void check_runner_let_go(int index, void *results) {
  int *found = &((int *)results)[2 * index];
  const uint32_t seed = (uint32_t)index + 1;
  struct runner_game game;
  struct runner_steer steer = {0, 0, -1, 0, -1};
  runner_start(&game, seed);
  runner_press(&game);
  found[0] = 0;
  found[1] = 1;
  while (game.metres < RUNNER_COURSE_METRES && !game.over) {
    const struct runner_rope *held = runner_rope_held(&game);
    if (held && held->phase < RUNNER_ROPE_HOLD + 0.01f) {
      found[0]++;
      for (float let_go = RUNNER_ROPE_HOLD; let_go < RUNNER_ROPE_LET_GO; let_go += 0.05f) {
        struct runner_game copy = game;
        const struct runner_rope *rope = &copy.ropes[held - game.ropes];
        while (rope->held && rope->phase < let_go) runner_advance(&copy, RUNNER_STEP_MS);
        runner_press(&copy);
        const unsigned events = run_until(&copy, RUNNER_LAND | RUNNER_LIFE_LOST, RUNNER_ROPES_MS);
        found[1] = found[1] && (events & RUNNER_LAND) && !(events & RUNNER_LIFE_LOST);
      }
    }
    steer_runner(&game, &steer, RUNNER_LAZY, seed);
    if (runner_advance(&game, FRAME_MS) & RUNNER_LIFE_LOST) break;
  }
}

static void test_runner_rope_let_go(void) {
  int *found = runner_shared(sizeof *found * 2 * RUNNER_SEEDS);
  run_apart(RUNNER_SEEDS, check_runner_let_go, found);
  int ropes = 0;
  int landed = 1;
  for (int i = 0; i < RUNNER_SEEDS; i++) {
    ropes += found[2 * i];
    landed = landed && found[2 * i + 1];
  }
  munmap(found, sizeof *found * 2 * RUNNER_SEEDS);
  expect(ropes > RUNNER_SEEDS, "the courses hold ropes to test");
  expect(landed, "every let-go from the lowest point onward lands with no further press");
}

static void test_runner_ceiling(void) {
  int above = 0;
  int deck_frames = 0;
  for (uint32_t seed = 1; seed <= RUNNER_SEEDS; seed++) {
    struct runner_game game;
    runner_start(&game, seed);
    runner_press(&game);
    uint32_t random = seed * 2246822519u | 1;
    while (game.metres < RUNNER_FUZZ_METRES && !game.over) {
      random ^= random << 13;
      random ^= random >> 17;
      random ^= random << 5;
      if (game.metres > RUNNER_DECK_LESSON && random % RUNNER_FUZZ_ONE_IN == 0) runner_press(&game);
      else if (runner_press_due(&game) || runner_extra_due(&game)) runner_press(&game);
      runner_advance(&game, FRAME_MS);
      game.lives = RUNNER_START_LIVES;
      above += game.height > RUNNER_CEILING;
      deck_frames += game.height >= RUNNER_DECK_HIGH;
    }
  }
  expect(deck_frames > 0 && !above,
    "random presses on the decks never lift the runner off the field");
}

static void test_runner_ledges(void) {
  struct runner_game game;
  open_course(&game);
  game.platforms[game.platform_count++] = (struct runner_platform){RUNNER_X - 40, 600,
    RUNNER_LEDGE_LOW};
  runner_press(&game);
  const unsigned events = run_until(&game, RUNNER_LAND, 2000);
  expect(events & RUNNER_LAND && game.height == RUNNER_LEDGE_LOW,
    "a jump passes up through a ledge and lands on top");
  run_until(&game, RUNNER_LAND, 3000);
  expect(game.grounded && game.height == 0 && game.lives == RUNNER_START_LIVES,
    "the runner runs off the end of a ledge and drops to the ground");
  open_course(&game);
  game.platforms[game.platform_count++] = (struct runner_platform){RUNNER_X - 40, 600,
    RUNNER_LEDGE_LOW};
  run_until(&game, RUNNER_LIFE_LOST, 1000);
  expect(game.height == 0 && game.lives == RUNNER_START_LIVES,
    "the runner fits under a level 1 ledge");
  open_course(&game);
  game.platforms[game.platform_count++] = (struct runner_platform){RUNNER_X + 300, 600,
    RUNNER_LEDGE_HIGH};
  game.height = RUNNER_LEDGE_LOW;
  game.platforms[game.platform_count++] = (struct runner_platform){RUNNER_X - 40, 600,
    RUNNER_LEDGE_LOW};
  run_until(&game, RUNNER_LAND, 400);
  expect(game.grounded && game.height == RUNNER_LEDGE_LOW, "a runner stands on level 1");
}

static void test_runner_rope(void) {
  struct runner_game game;
  open_course(&game);
  const float speed = runner_speed(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 120, 500, RUNNER_CHASM, 0, 0});
  const float meets = RUNNER_X + RUNNER_SIZE / 2 + 0.45f * speed;
  game.ropes[0] = runner_rope_hung(meets, RUNNER_ROPE);
  runner_press(&game);
  unsigned events = run_until(&game, RUNNER_CATCH, 1500);
  expect(events & RUNNER_CATCH && game.ropes[0].held, "a jump into the rope end catches it");
  expect(runner_press(&game) == 0 && game.ropes[0].held, "OK does nothing before the lowest point");
  events = run_until(&game, RUNNER_LET_GO, 3000);
  expect(events & RUNNER_LET_GO && !game.ropes[0].held &&
    fabsf(game.ropes[0].phase - RUNNER_ROPE_LET_GO) < 0.05f,
    "the runner lets go by itself at 85% of the swing");
  events = run_until(&game, RUNNER_LAND | RUNNER_LIFE_LOST, 3000);
  expect(events & RUNNER_LAND && !(events & RUNNER_LIFE_LOST),
    "the runner lands on the far side with no further press");
  expect(runner_press(&game) == RUNNER_JUMP, "a press after the landing is a normal jump");
}

static void test_runner_springs_and_shield(void) {
  struct runner_game game;
  open_course(&game);
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 80, RUNNER_SPRING_WIDTH,
    RUNNER_SPRING, 0, 0});
  unsigned events = run_until(&game, RUNNER_SPRUNG, 1000);
  expect(events & RUNNER_SPRUNG && game.rise > RUNNER_SPRING_SPEED - 60,
    "a spring launches the runner with no press");
  float apex = 0;
  for (int i = 0; i < 100 && !game.grounded; i++) {
    runner_advance(&game, FRAME_MS);
    apex = fmaxf(apex, game.height);
  }
  expect(apex > 250 && apex < 265, "a spring launch rises about 257 units");
  open_course(&game);
  for (int i = 0; i < RUNNER_MOST_SHIELDS + 1; i++) {
    game.pickups[i] = (struct runner_pickup){RUNNER_X + 40 + 60.0f * (float)i, 8, 1,
      RUNNER_SHIELD_CHIP, 0};
  }
  run_until(&game, RUNNER_LIFE_LOST, 1000);
  expect(game.shields == RUNNER_MOST_SHIELDS, "shields stack up to three");
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 120, RUNNER_CHIP, RUNNER_STACK, 1, 0});
  events = run_until(&game, RUNNER_SHIELD_BROKEN, 2000);
  expect(events & RUNNER_SHIELD_BROKEN && !(events & RUNNER_LIFE_LOST) &&
    game.lives == RUNNER_START_LIVES && game.blinking_ms > 0, "a shield saves a crash");
  expect(game.shields == RUNNER_MOST_SHIELDS - 1, "a crash uses one shield");
  open_course(&game);
  game.shields = 1;
  add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 60, 300, RUNNER_GAP, 0, 0});
  events = run_until(&game, RUNNER_SHIELD_BROKEN, 2000);
  expect(events & RUNNER_FALL && game.lives == RUNNER_START_LIVES && game.respawn_ms > 0,
    "a shield saves a fall");
  run_until(&game, RUNNER_LAND, RUNNER_SHIELD_FALL_MS + 100);
  expect(game.grounded && game.hazard_count == 0 && game.shields == 0,
    "after a saved fall the runner is on clear ground");
}

static void test_runner_streak_and_best(void) {
  struct runner_game game;
  open_course(&game);
  for (int i = 0; i < 6; i++) {
    game.pickups[i] = (struct runner_pickup){RUNNER_X + 40 + 60.0f * (float)i, 8, 1, 0, 0};
  }
  game.pickups[6] = (struct runner_pickup){RUNNER_X + 500, 300, 1, 0, 0};
  game.pickups[7] = (struct runner_pickup){RUNNER_X + 600, 8, 1, 0, 0};
  run_until(&game, RUNNER_LIFE_LOST, 2400);
  expect(game.chip_points == 10 + 20 + 30 + 40 + 50 + 50 + 10,
    "a streak pays 10 to 50 and a missed chip starts it again");
  open_course(&game);
  game.metres = 100;
  game.next_milestone = 200;
  game.best_metres = 103;
  const unsigned events = run_until(&game, RUNNER_BEST_PASSED, 2000);
  expect(events & RUNNER_BEST_PASSED && game.metres == game.best_metres,
    "passing the best distance is an event");
  const float ahead = runner_best_flag_x(&game) - RUNNER_X - RUNNER_SIZE / 2;
  expect(fabsf(ahead + game.metre_part) < 1, "the best flag stands at the best distance");
}

struct runner_misser {
  uint32_t random;
  int one_in;
  int was_due;
  int due_ms;
  int wait_ms;
};

static int runner_misser_misses(struct runner_misser *misser) {
  misser->random ^= misser->random << 13;
  misser->random ^= misser->random >> 17;
  misser->random ^= misser->random << 5;
  return misser->random % (uint32_t)misser->one_in == 0;
}

static void steer_misser(struct runner_game *game, struct runner_misser *misser) {
  const int due = runner_press_due(game);
  if (due && !misser->was_due) {
    misser->due_ms = 0;
    misser->wait_ms = runner_misser_misses(misser) ? -1 : RUNNER_MISS_PRESS_MS;
  }
  misser->was_due = due;
  if (misser->wait_ms >= 0 && misser->due_ms >= misser->wait_ms) {
    runner_press(game);
    misser->wait_ms = -1;
  }
  misser->due_ms += FRAME_MS;
}

static int runner_miss_run(uint32_t seed, int one_in, int cap) {
  struct runner_game game;
  struct runner_misser misser = {seed * 2654435761u | 1, one_in, 0, 0, -1};
  runner_start(&game, seed);
  runner_press(&game);
  while (!game.over && game.metres < cap) {
    steer_misser(&game, &misser);
    runner_advance(&game, FRAME_MS);
  }
  return game.metres;
}

static int compare_ints(const void *one, const void *other) {
  return *(const int *)one - *(const int *)other;
}

static void check_runner_pressure(int index, void *results) {
  int *ends = &((int *)results)[2 * index];
  const uint32_t seed = (uint32_t)index + 1;
  ends[0] = runner_miss_run(seed, RUNNER_GOOD_MISS, RUNNER_GOOD_LONGEST + 1);
  ends[1] = runner_miss_run(seed, RUNNER_EXPERT_MISS, RUNNER_EXPERT_CAP);
}

static void test_runner_ending_pressure(void) {
  int *ends = runner_shared(sizeof *ends * 2 * RUNNER_SEEDS);
  run_apart(RUNNER_SEEDS, check_runner_pressure, ends);
  int good[RUNNER_SEEDS];
  int past_cap = 0;
  for (int i = 0; i < RUNNER_SEEDS; i++) {
    good[i] = ends[2 * i];
    past_cap += ends[2 * i + 1] >= RUNNER_EXPERT_CAP;
  }
  munmap(ends, sizeof *ends * 2 * RUNNER_SEEDS);
  qsort(good, RUNNER_SEEDS, sizeof good[0], compare_ints);
  const int median = good[RUNNER_SEEDS / 2];
  printf("runner: a 1 in %d miss ends at a median %d m; %d of %d 1 in %d runs pass %d m\n",
    RUNNER_GOOD_MISS, median, past_cap, RUNNER_SEEDS, RUNNER_EXPERT_MISS, RUNNER_EXPERT_CAP);
  expect(median >= RUNNER_GOOD_SHORTEST && median <= RUNNER_GOOD_LONGEST,
    "a player who misses 1 press in 20 ends between 3000 m and 9000 m");
  expect(past_cap <= RUNNER_EXPERT_PAST_CAP, "no more than 5 of 50 expert runs pass 40,000 m");
}

static void open_course_at(struct runner_game *game, int metres) {
  open_course(game);
  game->metres = metres;
  game->zone = runner_zone_at(metres);
  game->course_zone = game->zone;
  game->next_bonus = metres * 2;
  game->next_milestone = metres + RUNNER_MILESTONE_METRES;
}

static struct runner_flyer runner_flyer_ahead(float ahead, int kind) {
  return (struct runner_flyer){RUNNER_X + RUNNER_SIZE / 2 + ahead - RUNNER_FLYER_SIZE / 2,
    (uint8_t)kind, 1, 0};
}

static void test_runner_flyer_path(void) {
  struct runner_game game;
  open_course_at(&game, 2000);
  const float speed = runner_speed(&game);
  int settled = 1;
  int near_window = 1;
  float widest = 0;
  for (int kind = RUNNER_LOW_FLYER; kind <= RUNNER_DIVER; kind++) {
    const float rest = kind == RUNNER_HIGH_FLYER ? RUNNER_BAR_LOW : 0;
    for (float ahead = -40; ahead < RUNNER_WIDTH - RUNNER_X; ahead += 2) {
      const struct runner_flyer flyer = runner_flyer_ahead(ahead, kind);
      const float off = fabsf(runner_flyer_height(&game, &flyer) - rest);
      if (ahead <= RUNNER_FLYER_STILL * speed) settled = settled && off == 0;
      if (ahead <= RUNNER_FLYER_WINDOW * speed) near_window = near_window && off <= 15;
      widest = fmaxf(widest, off);
    }
  }
  expect(settled, "a flyer holds its last height for the last 0.3 s before the runner");
  expect(near_window, "a flyer is within 15 units of its last height when the press window opens");
  expect(widest > 60, "a flyer weaves at the field edge");
  struct runner_game one;
  open_course_at(&one, 2000);
  one.flyers[0] = runner_flyer_ahead(700, RUNNER_DIVER);
  struct runner_game five = one;
  int same = 1;
  for (int round = 0; round < 8; round++) {
    runner_advance(&one, 5 * FRAME_MS);
    for (int i = 0; i < 5; i++) runner_advance(&five, FRAME_MS);
    same = same && runner_flyer_height(&one, &one.flyers[0]) ==
      runner_flyer_height(&five, &five.flyers[0]);
  }
  struct runner_game paused = five;
  runner_advance(&paused, 0);
  same = same && runner_flyer_height(&paused, &paused.flyers[0]) ==
    runner_flyer_height(&five, &five.flyers[0]);
  expect(same, "a flyer's height depends on its distance alone, not on frames or pauses");
}

static void test_runner_flyer_touches(void) {
  struct runner_game game;
  open_course_at(&game, 2000);
  const float speed = runner_speed(&game);
  game.flyers[0] = runner_flyer_ahead(0.63f * speed, RUNNER_LOW_FLYER);
  runner_press(&game);
  unsigned events = run_until(&game, RUNNER_BOUNCE | RUNNER_LOSS, 2000);
  const int paid = game.chip_points == RUNNER_BOUNCE_POINTS * game.zone;
  expect(events & RUNNER_BOUNCE && paid && game.rise > 0 && !game.air_jumped,
    "coming down on a flyer bounces and pays 100 times the zone");
  events = run_until(&game, RUNNER_LAND | RUNNER_LOSS, 3000);
  expect(events & RUNNER_LAND && !(events & RUNNER_LOSS), "the runner lands after a bounce");
  open_course_at(&game, 2000);
  game.flyers[0] = runner_flyer_ahead(0.45f * speed, RUNNER_LOW_FLYER);
  runner_press(&game);
  events = run_until(&game, RUNNER_LAND | RUNNER_LOSS, 2000);
  expect(!(events & (RUNNER_LOSS | RUNNER_BOUNCE)),
    "a jump in the press window clears a low flyer");
  open_course_at(&game, 2000);
  game.flyers[0] = runner_flyer_ahead(0.3f * speed, RUNNER_LOW_FLYER);
  events = run_until(&game, RUNNER_LOSS, 2000);
  expect(events & RUNNER_CRASH, "running into a low flyer crashes");
  open_course_at(&game, 2000);
  game.flyers[0] = runner_flyer_ahead(0.3f * speed, RUNNER_HIGH_FLYER);
  events = run_until(&game, RUNNER_LOSS, 1500);
  expect(!(events & RUNNER_LOSS), "the runner fits under a high flyer");
  open_course_at(&game, 2000);
  game.flyers[0] = runner_flyer_ahead(0.2f * speed, RUNNER_HIGH_FLYER);
  runner_press(&game);
  events = run_until(&game, RUNNER_LOSS, 1500);
  expect(events & RUNNER_CRASH, "jumping into a high flyer crashes");
}

struct runner_flyer_case {
  const char *name;
  int kind;
  int over;
  float earliest;
  float latest;
  int from_metres;
};

static const struct runner_flyer_case runner_flyer_cases[] = {
  {"swooper", RUNNER_SWOOPER, 0, 0, 0, 2800},
  {"low arc", RUNNER_ARC_FLYER, 0, -0.3f, 0.3f, 4000},
  {"high arc", RUNNER_ARC_FLYER, 1, 1.75f, 2.65f, 4200},
};

#define RUNNER_FLYER_CASES ((int)(sizeof runner_flyer_cases / sizeof runner_flyer_cases[0]))

struct runner_flyer_check {
  int narrowest;
  int short_of_floor;
  int lost;
  int pressed_for_nothing;
  int unreadable;
  int unnoticed;
  int off_band;
};

static int runner_matches_case(const struct runner_flyer *flyer, const struct runner_flyer_case *c) {
  return flyer->shown && flyer->kind == c->kind && runner_flyer_passes_over(flyer) == c->over;
}

static int runner_lesson_phrase(const struct runner_flyer_case *c) {
  for (int i = 0; i < runner_phrase_count(); i++) {
    struct runner_game probe;
    runner_start_phrases(&probe, 3, c->from_metres, i, i);
    if (!runner_matches_case(&probe.flyers[0], c)) continue;
    probe.blinking_ms = RUNNER_FLYER_PASS_MS;
    run_until(&probe, 0, RUNNER_FLYER_PASS_MS / 2);
    if (!runner_matches_case(&probe.flyers[1], c)) continue;
    int between = 0;
    for (int h = 0; h < probe.hazard_count; h++) between |= probe.hazards[h].x < probe.flyers[1].x;
    for (int p = 0; p < probe.platform_count; p++) {
      between |= probe.platforms[p].x < probe.flyers[1].x;
    }
    if (!between) return i;
  }
  return -1;
}

static float runner_case_phase(const struct runner_flyer_case *c, int step) {
  return c->earliest + (c->latest - c->earliest) * (float)step / (RUNNER_FLYER_PHASES - 1);
}

static void start_flyer_case(struct runner_game *game, int phrase, int metres, float phase) {
  runner_start_phrases(game, 11, metres, phrase, phrase);
  game->flyers[0].phase = phase;
}

static int runner_flyer_readable(const struct runner_game *game, const struct runner_flyer_case *c,
  float phase) {
  const float speed = runner_speed(game);
  float last = -1;
  for (float ahead = RUNNER_FLYER_DECIDE * speed; ahead >= -RUNNER_FLYER_SIZE; ahead -= 2) {
    struct runner_flyer flyer = runner_flyer_ahead(ahead, c->kind);
    flyer.phase = phase;
    const float height = runner_flyer_height(game, &flyer);
    if (c->over && height < RUNNER_FLYER_OVERHEAD) return 0;
    const int falling = last < 0 || height <= last;
    if (!c->over && ahead >= RUNNER_FLYER_FINAL * speed && !falling) return 0;
    last = height;
  }
  return 1;
}

static int runner_every_player_passes(int phrase, int metres, float phase) {
  for (int player = 0; player < RUNNER_PLAYERS; player++) {
    struct runner_game game;
    struct runner_steer steer = {0, 0, -1, 0, -1};
    start_flyer_case(&game, phrase, metres, phase);
    for (int spent = 0; spent < RUNNER_FLYER_PASS_MS; spent += FRAME_MS) {
      steer_runner(&game, &steer, (enum runner_player)player, 1);
      if (runner_advance(&game, FRAME_MS) & RUNNER_LOSS) return 0;
    }
  }
  return 1;
}

static int runner_passes_untouched(int phrase, int metres, float phase) {
  struct runner_game game;
  start_flyer_case(&game, phrase, metres, phase);
  game.shields = 0;
  while (game.flyers[0].shown && game.flyers[0].x + RUNNER_FLYER_SIZE > RUNNER_X) {
    if (runner_press_due(&game)) return 0;
    if (runner_advance(&game, FRAME_MS) & RUNNER_LOSS) return 0;
  }
  return 1;
}

static void check_low_flyer_window(struct runner_flyer_check *found, int phrase, int metres,
  float phase) {
  struct runner_game game;
  start_flyer_case(&game, phrase, metres, phase);
  for (int spent = 0; spent < RUNNER_FLYER_PASS_MS && !runner_press_due(&game); spent += FRAME_MS) {
    runner_advance(&game, FRAME_MS);
  }
  const float speed = runner_speed(&game);
  found->unnoticed += game.flyers[0].x > RUNNER_WIDTH - RUNNER_NOTICE_SECONDS * speed;
  const int floor = (int)lroundf(runner_press_floor(metres) * 1000);
  const int window = runner_window_ms(&game, RUNNER_WIDEST_WINDOW_MS);
  if (window < found->narrowest) found->narrowest = window;
  found->short_of_floor += window < floor;
}

static void check_flyer_case(int index, void *results) {
  struct runner_flyer_check *found = &((struct runner_flyer_check *)results)[index];
  const struct runner_flyer_case *c = &runner_flyer_cases[index];
  *found = (struct runner_flyer_check){RUNNER_WIDEST_WINDOW_MS, 0, 0, 0, 0, 0, 0};
  const int phrase = runner_lesson_phrase(c);
  if (phrase < 0) {
    found->lost++;
    return;
  }
  for (int seed = 1; seed <= RUNNER_FLYER_SPAWNS; seed++) {
    struct runner_game game;
    runner_start_phrases(&game, (uint32_t)seed, c->from_metres, phrase, phrase);
    const float phase = game.flyers[0].phase;
    found->off_band += phase < c->earliest || phase > c->latest;
  }
  for (int metres = c->from_metres; metres <= RUNNER_LAST_METRES; metres += 1000) {
    for (int step = 0; step < RUNNER_FLYER_PHASES; step++) {
      const float phase = runner_case_phase(c, step);
      struct runner_game game;
      start_flyer_case(&game, phrase, metres, phase);
      found->unreadable += !runner_flyer_readable(&game, c, phase);
      found->lost += !runner_every_player_passes(phrase, metres, phase);
      if (c->over) found->pressed_for_nothing += !runner_passes_untouched(phrase, metres, phase);
      else check_low_flyer_window(found, phrase, metres, phase);
    }
  }
}

static void test_runner_new_flyers_fair(void) {
  struct runner_flyer_check *checks = runner_shared(sizeof *checks * RUNNER_FLYER_CASES);
  run_apart(RUNNER_FLYER_CASES, check_flyer_case, checks);
  struct runner_flyer_check all = {RUNNER_WIDEST_WINDOW_MS, 0, 0, 0, 0, 0, 0};
  for (int i = 0; i < RUNNER_FLYER_CASES; i++) {
    const struct runner_flyer_check *found = &checks[i];
    if (!runner_flyer_cases[i].over) {
      printf("runner: %s narrowest press window %d ms over %d phases from %d m\n",
        runner_flyer_cases[i].name, found->narrowest, RUNNER_FLYER_PHASES,
        runner_flyer_cases[i].from_metres);
    }
    if (found->narrowest < all.narrowest) all.narrowest = found->narrowest;
    all.short_of_floor += found->short_of_floor;
    all.lost += found->lost;
    all.pressed_for_nothing += found->pressed_for_nothing;
    all.unreadable += found->unreadable;
    all.unnoticed += found->unnoticed;
    all.off_band += found->off_band;
  }
  munmap(checks, sizeof *checks * RUNNER_FLYER_CASES);
  expect(!all.off_band, "a swooper or arc flyer only takes a phase the fairness test covers");
  expect(!all.lost, "every player passes every swooper and arc flyer phase at every speed");
  expect(!all.short_of_floor,
    "every swooper and low arc phase leaves a press window at least as long as the floor");
  expect(!all.pressed_for_nothing, "a high arc needs no press and passes over a runner who waits");
  expect(!all.unreadable,
    "a flyer that needs a jump falls through its press window; a high arc stays above 100 units");
  expect(!all.unnoticed, "a swooper or low arc shows 0.4 s or more before its press window opens");
}

static void test_runner_new_flyer_paths(void) {
  struct runner_game game;
  open_course_at(&game, 5000);
  const float edge = RUNNER_WIDTH - RUNNER_X - RUNNER_SIZE / 2;
  const struct runner_flyer cruising = runner_flyer_ahead(edge, RUNNER_SWOOPER);
  const struct runner_flyer over = runner_flyer_ahead(0, RUNNER_SWOOPER);
  const float jump_top = RUNNER_JUMP_SPEED * RUNNER_JUMP_SPEED / (2 * RUNNER_GRAVITY) +
    RUNNER_SIZE;
  expect(runner_flyer_height(&game, &cruising) > jump_top,
    "a swooper cruises above the top of a jump at the field edge");
  expect(runner_flyer_height(&game, &over) < 1, "a swooper reaches the ground at the runner");
  float lowest = RUNNER_HEIGHT;
  float highest = 0;
  for (float ahead = 0; ahead < edge; ahead += 2) {
    struct runner_flyer arc = runner_flyer_ahead(ahead, RUNNER_ARC_FLYER);
    const float height = runner_flyer_height(&game, &arc);
    lowest = fminf(lowest, height);
    highest = fmaxf(highest, height);
  }
  expect(lowest < 1 && highest > 200, "an arc flyer sweeps from the ground to above 200 units");
}

static void test_runner_portals(void) {
  static const float leads[] = {0.5f, 0.27f};
  int passed = 1;
  for (size_t i = 0; i < sizeof leads / sizeof leads[0]; i++) {
    struct runner_game game;
    open_course_at(&game, 4000);
    const float speed = runner_speed(&game);
    const float ring = RUNNER_X + RUNNER_SIZE / 2 + leads[i] * speed - RUNNER_RING_WIDTH / 2;
    game.portal = (struct runner_portal){ring, RUNNER_RING_LOW,
      RUNNER_RING_LOW + RUNNER_PORTAL_LIFT, 1, 0};
    game.platforms[game.platform_count++] = (struct runner_platform){ring - 20, 2 * speed,
      RUNNER_DECK_HIGH};
    runner_press(&game);
    const unsigned events = run_until(&game, RUNNER_LAND | RUNNER_LOSS, 3000);
    passed = passed && events & RUNNER_PORTAL && events & RUNNER_LAND &&
      game.height == RUNNER_DECK_HIGH && !(events & RUNNER_LOSS);
  }
  expect(passed, "a jump at either end of the window goes up through the portal onto the deck");
  struct runner_game game;
  open_course_at(&game, 4000);
  game.height = RUNNER_DECK_HIGH;
  game.platforms[game.platform_count++] = (struct runner_platform){RUNNER_X - 40, 400,
    RUNNER_DECK_HIGH};
  game.portal = (struct runner_portal){RUNNER_X + 200, RUNNER_DECK_HIGH, 0, 1, 0};
  unsigned events = run_until(&game, RUNNER_PORTAL | RUNNER_LOSS, 2000);
  events |= runner_advance(&game, FRAME_MS);
  expect(events & RUNNER_PORTAL && game.height == 0 && game.grounded && !(events & RUNNER_LOSS),
    "running into a down portal puts the runner on the ground with no fall");
  game.portal.used = 0;
  game.portal.x = RUNNER_X + 300;
  events = run_until(&game, RUNNER_LOSS, 2000);
  expect(!(events & RUNNER_PORTAL), "a used portal moves the runner only once");
}

#define TEST_STRIP(ax, ay, bx, by, width) \
  {GOLF_STRIP, ax, ay, bx, by, 0, 0, 0, (width) / 2.0f, 28.0f}
#define TEST_DISC(x, y, radius) {GOLF_STRIP, x, y, x, y, 0, 0, 0, radius, radius}
#define TEST_BOX TEST_STRIP(300, 300, 700, 300, 500)

static const struct golf_hole test_box = {.par = 3, .tee = {100, 300}, .cup = {700, 300},
  .pieces = {TEST_BOX}};
static const struct golf_hole test_walls = {.par = 3, .tee = {100, 300}, .cup = {850, 500},
  .pieces = {TEST_BOX}, .walls = {{400, 420, 600, 180, 8, GOLF_BLOCK}},
  .bumpers = {{250, 150}}};
static const struct golf_hole test_sand = {.par = 3, .tee = {100, 300}, .cup = {850, 500},
  .pieces = {TEST_BOX}, .sand = {{500, 200, 300, 200}}};
static const struct golf_hole test_arc = {.par = 3, .tee = {200, 500}, .cup = {800, 500},
  .pieces = {{GOLF_ARC, 500, 500, 500, 500, 300, 180, 180, 60, 60}}};
static const struct golf_hole test_tunnel = {.par = 3, .tee = {100, 300}, .cup = {850, 500},
  .pieces = {TEST_BOX}, .tunnels = {{{300, 300}, {700, 150}, 90, 5.0f, 13.0f, 400}}};
static const struct golf_hole test_windmill = {.par = 3, .tee = {500, 180}, .cup = {500, 410},
  .pieces = {TEST_DISC(500, 300, 130)}, .windmill = {{500, 300}, 80, 2400}};
static const struct golf_hole test_ramp = {.par = 3, .tee = {100, 300}, .cup = {850, 500},
  .pieces = {TEST_BOX},
  .slopes = {{GOLF_RAMP, {300, 50, 300, 500}, {0, 0}, 0, 0.15f, 180},
    {GOLF_RAMP, {750, 50, 200, 500}, {0, 0}, 0, 0.15f, 0}}};
static const struct golf_hole test_hills = {.par = 3, .tee = {300, 300}, .cup = {300, 300},
  .pieces = {TEST_DISC(300, 300, 130), TEST_DISC(700, 300, 130)},
  .slopes = {{GOLF_BOWL, {0, 0, 0, 0}, {300, 300}, 130, 0.15f, 0},
    {GOLF_MOUND, {0, 0, 0, 0}, {700, 300}, 120, 0.15f, 0}}};
static const struct golf_hole test_water = {.par = 3, .tee = {200, 300}, .cup = {850, 500},
  .pieces = {TEST_BOX}, .water = {{400, 200, 100, 200}}};

static void golf_play(struct golf_game *game, const struct golf_hole *hole, float x, float y,
  float speed_x, float speed_y) {
  golf_start(game);
  golf_start_hole(game, hole);
  game->ball_x = x;
  game->ball_y = y;
  game->speed_x = speed_x;
  game->speed_y = speed_y;
  game->still_x = x;
  game->still_y = y;
  game->phase = GOLF_ROLLING;
}

static void golf_start_at(struct golf_game *game, int hole) {
  golf_start(game);
  game->hole = hole;
  golf_start_hole(game, golf_hole_at(hole));
}

static int golf_roll_frames(struct golf_game *game) {
  int frames = 0;
  while (game->phase == GOLF_ROLLING && frames < 5000) {
    golf_advance(game, FRAME_MS);
    frames++;
  }
  return frames;
}

static void golf_wait_for_notch(struct golf_game *game, int notch) {
  for (int frames = 0; golf_power_notch(game) != notch && frames < 200; frames++) {
    golf_advance(game, FRAME_MS);
  }
}

static int golf_stays_on_lane(struct golf_game *game, int frames) {
  int off = 0;
  for (int frame = 0; frame < frames && game->phase == GOLF_ROLLING; frame++) {
    golf_advance(game, FRAME_MS);
    off += !golf_on_lane(game->course, game->ball_x, game->ball_y);
  }
  return !off;
}

static void test_golf_power_wave(void) {
  struct golf_game game;
  golf_start(&game);
  expect(golf_power_notch(&game) == 0, "golf power starts empty");
  golf_advance(&game, GOLF_POWER_MS / 4);
  expect(golf_power(&game) == 0.5f, "golf power is half way after a quarter of the wave");
  golf_advance(&game, GOLF_POWER_MS / 4);
  expect(golf_power(&game) == 1.0f, "golf power is full at half the wave");
  golf_advance(&game, GOLF_POWER_MS / 4);
  expect(golf_power(&game) == 0.5f, "golf power falls after the top");
  golf_advance(&game, GOLF_POWER_MS / 4);
  expect(golf_power_notch(&game) == 0, "golf power is empty again after the whole wave");
  golf_advance(&game, FRAME_MS / 2);
  expect(golf_power_notch(&game) == 0, "half a frame does not move the power");
  golf_advance(&game, FRAME_MS / 2);
  expect(golf_power_notch(&game) == 1, "the second half frame moves the power one notch");
  golf_advance(&game, 9 * FRAME_MS);
  const int power_ms = game.power_ms;
  golf_hit(&game);
  golf_advance(&game, 10 * FRAME_MS);
  expect(game.phase == GOLF_ROLLING && game.power_ms == power_ms,
    "the power holds still while the ball rolls");
  struct golf_game whole;
  struct golf_game split;
  golf_start(&whole);
  golf_start(&split);
  golf_advance(&whole, 5 * FRAME_MS);
  for (int i = 0; i < 5; i++) golf_advance(&split, FRAME_MS);
  expect(!memcmp(&whole, &split, sizeof whole), "a late batch of frames matches single frames");
}

static void test_golf_power_level(void) {
  struct golf_game game;
  golf_start(&game);
  int same = 1;
  int ahead = 1;
  float longest = 0;
  for (int i = 0; i < 2 * GOLF_POWER_MS / FRAME_MS; i++) {
    const int next_ms = golf_power_ms_after(&game, FRAME_MS);
    same = same && fabsf(golf_power_level(game.power_ms) - golf_power(&game)) < 1e-6f;
    const float step = fabsf(golf_power_level(next_ms) - golf_power_level(game.power_ms));
    if (step > longest) longest = step;
    golf_advance(&game, FRAME_MS);
    ahead = ahead && game.power_ms == next_ms;
  }
  expect(same, "the power shown is the power that a hit uses");
  expect(ahead, "the power after a frame is known before the frame");
  expect(longest <= 1.0f / GOLF_POWER_NOTCHES + 1e-6f, "the power never moves more than a notch a frame");
  expect(golf_power_level(GOLF_POWER_MS / 4 + 5) > golf_power_level(GOLF_POWER_MS / 4),
    "the power level has no steps in it");
  golf_hit(&game);
  expect(golf_power_ms_after(&game, 5 * FRAME_MS) == game.power_ms,
    "the power after a hit is the power of the hit");
}

static void test_golf_timing_whole_frames(void) {
  const int durations[] = {GOLF_POWER_MS, GOLF_POWER_MS / 2, GOLF_HOLE_DONE_MS, GOLF_PROGRESS_MS};
  int whole = 1;
  for (size_t i = 0; i < sizeof durations / sizeof durations[0]; i++) {
    whole = whole && durations[i] % FRAME_MS == 0;
  }
  expect(whole, "every golf wave and beat lasts a whole number of 50 Hz frames");
  expect(GOLF_POWER_MS / 2 / FRAME_MS == GOLF_POWER_NOTCHES, "one power notch per frame");
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    const struct golf_hole *course = golf_hole_at(hole);
    for (int i = 0; i < golf_blocker_count(course); i++) {
      whole = whole && course->blockers[i].period_ms % FRAME_MS == 0;
    }
    whole = whole && course->windmill.period_ms % FRAME_MS == 0;
    for (int i = 0; i < golf_tunnel_count(course); i++) {
      whole = whole && course->tunnels[i].travel_ms % FRAME_MS == 0;
    }
  }
  expect(whole, "every gate, windmill and tunnel takes a whole number of frames");
}

static void test_golf_lane_edges(void) {
  struct golf_game game;
  golf_play(&game, &test_box, 500, 70, 6, -20);
  expect(golf_advance(&game, FRAME_MS) == GOLF_WALL, "the lane edge reports a wall hit");
  golf_advance(&game, FRAME_MS);
  expect(game.speed_y > 0 && game.speed_y < 0.86f * 20,
    "the lane edge keeps 85% of the speed into it");
  expect(game.speed_x > 0.95f * 6 * 0.98f * 0.98f, "the lane edge keeps the speed along it");
  expect(golf_on_lane(&test_box, game.ball_x, game.ball_y), "the ball stays on the lane");
  golf_play(&game, &test_box, 500, 61, 10, -1.5f);
  enum golf_event loudest = GOLF_NOTHING;
  for (int frame = 0; frame < 10; frame++) {
    const enum golf_event event = golf_advance(&game, FRAME_MS);
    if (event > loudest) loudest = event;
  }
  expect(loudest == GOLF_NOTHING, "a ball that grazes the edge makes no wall sound");
  golf_play(&game, &test_box, 500, 70, 0, -20);
  golf_advance(&game, FRAME_MS);
  game.ball_y = 530;
  game.speed_y = 20;
  expect(golf_advance(&game, 2 * FRAME_MS) == GOLF_NOTHING,
    "a second wall hit within 120 ms makes no sound");
  golf_play(&game, &test_box, 500, 300, 0, 0);
  game.phase = GOLF_AIMING;
  game.ball_y = 20;
  golf_advance(&game, FRAME_MS);
  expect(golf_on_lane(&test_box, game.ball_x, game.ball_y),
    "a resting ball off the lane moves back on");
  golf_play(&game, &test_arc, 200, 500, 0, -14);
  const int stayed = golf_stays_on_lane(&game, 400);
  expect(stayed && game.ball_x > 500, "a ball on a curve follows the outer edge round");
}

static void test_golf_walls(void) {
  struct golf_game game;
  int crossed = 0;
  const struct golf_wall wall = test_walls.walls[0];
  const float along_x = wall.x2 - wall.x1;
  const float along_y = wall.y2 - wall.y1;
  const float length = sqrtf(along_x * along_x + along_y * along_y);
  const float normal_x = -along_y / length;
  const float normal_y = along_x / length;
  for (int step = 1; step < 20; step++) {
    for (int angle = -60; angle <= 60; angle += 15) {
      const float t = (float)step / 20.0f;
      const float turn = (float)angle * 0.017453292f;
      golf_play(&game, &test_walls, wall.x1 + along_x * t + normal_x * 60,
        wall.y1 + along_y * t + normal_y * 60,
        -GOLF_MAX_SPEED * (normal_x * cosf(turn) - normal_y * sinf(turn)),
        -GOLF_MAX_SPEED * (normal_y * cosf(turn) + normal_x * sinf(turn)));
      for (int frame = 0; frame < 4; frame++) {
        golf_advance(&game, FRAME_MS);
        const float side = (game.ball_x - wall.x1) * normal_x + (game.ball_y - wall.y1) * normal_y;
        const float spot = ((game.ball_x - wall.x1) * along_x + (game.ball_y - wall.y1) * along_y) /
          (length * length);
        if (side < 0 && spot > 0 && spot < 1) crossed++;
      }
    }
  }
  expect(!crossed, "a ball at top speed never passes through a 16-unit wall");
  const struct golf_spot bumper = test_walls.bumpers[0];
  golf_play(&game, &test_walls, bumper.x - GOLF_BUMPER_RADIUS - GOLF_BALL_RADIUS - 10, bumper.y,
    10, 0);
  expect(golf_advance(&game, 2 * FRAME_MS) == GOLF_BUMPER, "a bumper reports its own hit");
  expect(game.speed_x < -10.3f && game.speed_x > -11.0f,
    "a bumper sends the ball back 1.1 times faster");
  golf_play(&game, &test_walls, bumper.x - GOLF_BUMPER_RADIUS - GOLF_BALL_RADIUS - 20, bumper.y,
    GOLF_MAX_SPEED, 0);
  golf_advance(&game, FRAME_MS);
  expect(golf_speed(&game) <= GOLF_MAX_SPEED, "a bumper never pushes past top speed");
}

static void test_golf_friction(void) {
  struct golf_game game;
  golf_play(&game, &test_box, 150, 300, 3.2f, 0);
  const int grass = golf_roll_frames(&game);
  expect(grass >= 125 && grass <= 128, "a slow ball on grass stops after about 2.5 s");
  expect(game.phase == GOLF_AIMING && golf_speed(&game) == 0, "a stopped ball waits for a hit");
  golf_play(&game, &test_sand, 600, 300, 3.2f, 0);
  const int sand = golf_roll_frames(&game);
  expect(sand >= 29 && sand <= 33, "the same ball in sand stops after about 0.6 s");
  expect(grass > 3 * sand && grass < 5 * sand, "sand stops the ball about four times faster");
}

static void test_golf_cup(void) {
  struct golf_game game;
  const struct golf_spot cup = test_box.cup;
  golf_play(&game, &test_box, cup.x - 40, cup.y, 20, 0);
  golf_advance(&game, 3 * FRAME_MS);
  expect(game.phase == GOLF_ROLLING && game.ball_x > cup.x, "a fast ball rolls over the cup");
  golf_start(&game);
  const struct golf_spot first_cup = golf_hole_at(0)->cup;
  game.phase = GOLF_ROLLING;
  game.strokes[0] = 2;
  game.ball_x = first_cup.x - 40;
  game.ball_y = first_cup.y;
  game.speed_x = 5;
  enum golf_event event = GOLF_NOTHING;
  for (int frame = 0; frame < 20 && event != GOLF_HOLED; frame++) event = golf_advance(&game, FRAME_MS);
  expect(event == GOLF_HOLED && game.dropped && game.phase == GOLF_HOLE_DONE,
    "a slow ball drops in the cup");
  expect(golf_advance(&game, GOLF_HOLE_DONE_MS) == GOLF_PROGRESS_SHOWN &&
    game.phase == GOLF_PROGRESS && game.hole == 0, "the progress card follows the holed beat");
  expect(golf_advance(&game, GOLF_PROGRESS_MS) == GOLF_NEXT_HOLE && game.hole == 1,
    "the next hole follows the progress card");
  expect(game.strokes[0] == 2 && game.ball_x == golf_hole_at(1)->tee.x, "the ball moves to the tee");
}

static void test_golf_progress_skip(void) {
  struct golf_game game;
  golf_start(&game);
  expect(golf_continue(&game) == GOLF_NOTHING && game.hole == 0, "OK skips nothing while aiming");
  game.phase = GOLF_HOLE_DONE;
  game.done_ms = FRAME_MS;
  expect(golf_advance(&game, FRAME_MS) == GOLF_PROGRESS_SHOWN, "the progress card shows");
  golf_advance(&game, FRAME_MS);
  expect(golf_continue(&game) == GOLF_NEXT_HOLE && game.hole == 1 && game.phase == GOLF_AIMING,
    "OK on the progress card starts the next hole at once");
  golf_start_at(&game, GOLF_HOLES - 1);
  game.phase = GOLF_HOLE_DONE;
  game.done_ms = FRAME_MS;
  expect(golf_advance(&game, FRAME_MS) == GOLF_ROUND_OVER, "the last hole goes to the scorecard");
}

static void test_golf_cup_stages(void) {
  expect(golf_cup_radius(0) == 15.0f && golf_cup_radius(GOLF_HOLES - 1) == 11.0f,
    "the cup narrows from 15 on hole 1 to 11 on the back nine");
  int narrowing = 1;
  for (int hole = 1; hole < GOLF_HOLES; hole++) {
    narrowing = narrowing && golf_cup_radius(hole) <= golf_cup_radius(hole - 1) &&
      golf_capture_speed(hole) <= golf_capture_speed(hole - 1);
  }
  expect(narrowing, "the cup never gets wider or easier to drop into later in the round");
  struct golf_game game;
  const int late = GOLF_FRONT_NINE;
  golf_start_at(&game, late);
  const struct golf_spot cup = game.course->cup;
  game.phase = GOLF_ROLLING;
  game.ball_x = cup.x - 40;
  game.ball_y = cup.y;
  game.speed_x = golf_capture_speed(late) + 1.0f;
  game.speed_y = 0;
  enum golf_event event = GOLF_NOTHING;
  for (int frame = 0; frame < 3 && event != GOLF_HOLED; frame++) {
    event = golf_advance(&game, FRAME_MS);
  }
  expect(event != GOLF_HOLED, "a putt that drops on hole 1 lips out on the back nine");
}

static void test_golf_aim_after_a_shot(void) {
  struct golf_game game;
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    golf_start_at(&game, hole);
    golf_aim(&game, 90);
    golf_wait_for_notch(&game, 3);
    golf_hit(&game);
    golf_roll_frames(&game);
    if (game.phase != GOLF_AIMING) continue;
    const struct golf_spot rest = {game.ball_x, game.ball_y};
    expect(game.aim_degrees == (float)golf_route_aim(game.course, rest),
      "the aim turns back to the route after each shot");
  }
  game_difficulty_set(GAME_DIFFICULTY_HARD);
  golf_start_at(&game, GOLF_CUP_AIM_HOLES);
  golf_aim(&game, 90);
  const float turned = game.aim_degrees;
  golf_wait_for_notch(&game, 3);
  golf_hit(&game);
  golf_roll_frames(&game);
  expect(game.phase == GOLF_AIMING && game.aim_degrees == turned,
    "on Hard the aim stays where the last shot went");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static int golf_sees_route(const struct golf_hole *hole, struct golf_spot from) {
  if (golf_clear_line(hole, from, hole->cup)) return 1;
  for (int i = 0; i < golf_aim_count(hole); i++) {
    if (golf_clear_line(hole, from, hole->aims[i])) return 1;
  }
  return 0;
}

static int golf_leads_round(const struct golf_hole *hole, struct golf_spot from, int degrees) {
  const float across = cosf((float)degrees / 57.29578f);
  const float down = sinf((float)degrees / 57.29578f);
  for (float reach = 10; reach < GOLF_WIDTH; reach += 10) {
    const struct golf_spot at = {from.x + across * reach, from.y + down * reach};
    if (!golf_clear_line(hole, from, at)) return 0;
    if (golf_sees_route(hole, at)) return 1;
  }
  return 0;
}

static void test_golf_aim_behind_a_corner(void) {
  int hidden = 0;
  int led = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    const struct golf_hole *course = golf_hole_at(hole);
    for (int x = 10; x < (int)GOLF_WIDTH; x += 20) {
      for (int y = 10; y < (int)GOLF_HEIGHT; y += 20) {
        const struct golf_spot from = {(float)x, (float)y};
        if (!golf_on_lane(course, from.x, from.y) || golf_sees_route(course, from)) continue;
        hidden++;
        led += golf_leads_round(course, from, golf_route_aim(course, from));
      }
    }
  }
  expect(hidden > 100 && led * 100 >= hidden * 75,
    "with no clear line to the route the aim leads round the corner, not into the wall");
}

static void test_golf_coins(void) {
  int coins = 0;
  int off_lane = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    const struct golf_hole *course = golf_hole_at(hole);
    if (!golf_has_coin(course)) continue;
    coins++;
    off_lane += !golf_on_lane(course, course->coin.x, course->coin.y);
  }
  expect(coins > 0 && !off_lane, "every coin sits on its lane");
  int hole = 0;
  while (!golf_has_coin(golf_hole_at(hole))) hole++;
  const struct golf_hole *course = golf_hole_at(hole);
  struct golf_game game;
  golf_start_at(&game, hole);
  game.phase = GOLF_ROLLING;
  game.strokes[hole] = course->par;
  game.ball_x = course->coin.x - 30;
  game.ball_y = course->coin.y;
  game.speed_x = 4;
  game.speed_y = 0;
  enum golf_event loudest = GOLF_NOTHING;
  for (int frame = 0; frame < 10; frame++) {
    const enum golf_event event = golf_advance(&game, FRAME_MS);
    if (event == GOLF_COIN) loudest = event;
  }
  expect(loudest == GOLF_COIN && game.coins[hole], "a ball that rolls over the coin takes it");
  expect(!golf_coin_kept(&game, hole), "a coin counts only once the ball drops");
  game.holed[hole] = 1;
  expect(golf_coin_kept(&game, hole) && golf_coins_between(&game, 0, GOLF_HOLES) == 1,
    "a coin counts when the hole ends at par");
  game.strokes[hole] = course->par + 1;
  expect(!golf_coin_kept(&game, hole), "a coin is lost over par");
}

static void test_golf_stroke_cap(void) {
  struct golf_game game;
  golf_start(&game);
  enum golf_event last = GOLF_NOTHING;
  for (int shot = 0; shot < GOLF_STROKE_CAP; shot++) {
    golf_wait_for_notch(&game, 1);
    game.aim_degrees = 180;
    expect(golf_hit(&game) == GOLF_HIT, "each capped stroke is a hit");
    while (game.phase == GOLF_ROLLING) last = golf_advance(&game, FRAME_MS);
  }
  expect(last == GOLF_CAPPED && !game.dropped && game.strokes[0] == GOLF_STROKE_CAP,
    "the eighth stroke ends the hole and scores 8");
  expect(golf_hit(&game) == GOLF_NOTHING, "no ninth stroke");
  golf_advance(&game, GOLF_HOLE_DONE_MS + GOLF_PROGRESS_MS);
  expect(game.hole == 1 && game.phase == GOLF_AIMING, "play moves on after the stroke limit");
}

static struct golf_spot golf_tunnel_exit(float speed, float off_middle) {
  struct golf_game game;
  golf_play(&game, &test_tunnel, 200, 300 + off_middle, speed, 0);
  for (int frame = 0; frame < 60 && !game.tunnel_ms; frame++) golf_advance(&game, FRAME_MS);
  while (game.tunnel_ms) golf_advance(&game, FRAME_MS);
  return (struct golf_spot){game.speed_x, game.speed_y};
}

static void test_golf_tunnels(void) {
  struct golf_game game;
  const struct golf_tunnel *tunnel = &test_tunnel.tunnels[0];
  golf_play(&game, &test_tunnel, 200, 300, 8, 0);
  enum golf_event event = GOLF_NOTHING;
  for (int frame = 0; frame < 30 && event != GOLF_TUNNEL; frame++) {
    event = golf_advance(&game, FRAME_MS);
  }
  expect(event == GOLF_TUNNEL && game.tunnel_ms == tunnel->travel_ms,
    "a ball over a tunnel mouth goes in at any speed");
  golf_advance(&game, tunnel->travel_ms / 2);
  const struct golf_spot middle = golf_tunnel_spot(&game);
  expect(game.phase == GOLF_ROLLING && fabsf(middle.x - 500) < 1 && fabsf(middle.y - 225) < 1,
    "the tube dot is half way along the tube half way through the travel time");
  golf_advance(&game, tunnel->travel_ms / 2);
  expect(game.tunnel_ms == 0 && fabsf(game.ball_x - tunnel->exit.x) < 6 &&
    game.speed_y > tunnel->exit_slowest && game.speed_y < tunnel->exit_fastest &&
    fabsf(game.speed_x) < 0.01f, "a ball through the middle comes out straight");
  const float soft = golf_tunnel_exit(8, 0).y;
  const float hard = golf_tunnel_exit(24, 0).y;
  expect(soft >= tunnel->exit_slowest && hard > soft + 2 && hard <= tunnel->exit_fastest,
    "a harder shot comes out of the tunnel faster, inside the limits");
  const struct golf_spot left = golf_tunnel_exit(12, 8);
  const struct golf_spot right = golf_tunnel_exit(12, -8);
  expect(left.x < -0.5f && right.x > 0.5f && fabsf(left.x + right.x) < 0.01f,
    "a ball off the middle of the mouth comes out at an angle to the same side");
  golf_play(&game, &test_tunnel, 700, 100, 0, 6);
  event = GOLF_NOTHING;
  for (int frame = 0; frame < 30; frame++) {
    const enum golf_event next = golf_advance(&game, FRAME_MS);
    if (next > event) event = next;
  }
  expect(event != GOLF_TUNNEL && game.tunnel_ms == 0, "an exit is not a mouth");
}

static void test_golf_windmill(void) {
  struct golf_game game;
  golf_play(&game, &test_windmill, 560, 330, 0, 0);
  game.phase = GOLF_AIMING;
  int off = 0;
  for (int frame = 0; frame < 2 * 2400 / FRAME_MS; frame++) {
    golf_advance(&game, FRAME_MS);
    off += !golf_on_lane(&test_windmill, game.ball_x, game.ball_y);
  }
  const float out = hypotf(game.ball_x - 500, game.ball_y - 300);
  expect(!off && out > 80 + GOLF_WINDMILL_RADIUS + GOLF_BALL_RADIUS - 1,
    "the windmill pushes a resting ball clear and the ball stays on the lane");
  golf_play(&game, &test_windmill, 560, 320, 0, -0.5f);
  float fastest = 0;
  for (int frame = 0; frame < 20; frame++) {
    golf_advance(&game, FRAME_MS);
    if (golf_speed(&game) > fastest) fastest = golf_speed(&game);
  }
  expect(fastest > 2, "a turning bar adds its own speed to the ball");
  const struct golf_wall first = golf_windmill_bar_at(&test_windmill.windmill, 0, 300);
  const struct golf_wall second = golf_windmill_bar_at(&test_windmill.windmill, 1, 300);
  const float dot = (first.x2 - first.x1) * (second.x2 - second.x1) +
    (first.y2 - first.y1) * (second.y2 - second.y1);
  expect(GOLF_WINDMILL_ARMS == 4 && fabsf(dot) < 1 && second.kind == GOLF_SPINNER,
    "the windmill has 4 arms: two bars at right angles, both of them colliders");
  golf_play(&game, &test_windmill, 440, 340, 4, 0);
  int bounced = 0;
  for (int frame = 0; frame < 20 && !bounced; frame++) {
    game.clock_ms = 0;
    golf_advance(&game, FRAME_MS);
    bounced = game.speed_x < 0;
  }
  expect(bounced && game.ball_x < 500,
    "a ball rolling across below the pivot meets the upright bar");
}

static void test_golf_slopes(void) {
  struct golf_game game;
  golf_play(&game, &test_ramp, 200, 300, 5, 0);
  golf_roll_frames(&game);
  expect(game.phase == GOLF_AIMING && game.ball_x < 300, "a weak ball rolls back down the slope");
  golf_play(&game, &test_ramp, 800, 300, 0, 0);
  const int held = golf_roll_frames(&game);
  expect(game.phase == GOLF_AIMING && held < 15000 / FRAME_MS && game.ball_x > 900,
    "a ball held against a wall on a slope stops");
  golf_play(&game, &test_hills, 400, 300, 0, 3);
  for (int frame = 0; frame < 15000 / FRAME_MS && game.phase == GOLF_ROLLING; frame++) {
    golf_advance(&game, FRAME_MS);
  }
  expect(game.phase == GOLF_HOLE_DONE && game.dropped, "a bowl rolls the ball into its cup");
  golf_play(&game, &test_hills, 760, 300, 0, 0);
  golf_roll_frames(&game);
  expect(game.phase == GOLF_AIMING && game.ball_x > 810, "a mound rolls the ball off its side");
  golf_play(&game, &test_hills, 710, 300, 0, 0);
  expect(golf_roll_frames(&game) < 3 && game.phase == GOLF_AIMING,
    "a ball on the flat top of a mound stays put");
}

static void test_golf_sand_sound(void) {
  struct golf_game game;
  golf_play(&game, &test_sand, 470, 300, 10, 0);
  int entries = 0;
  while (game.phase == GOLF_ROLLING) entries += golf_advance(&game, FRAME_MS) == GOLF_SAND;
  expect(entries == 1, "a ball that rolls into sand reports the sand once");
  golf_play(&game, &test_sand, 600, 300, 3.2f, 0);
  entries = 0;
  while (game.phase == GOLF_ROLLING) entries += golf_advance(&game, FRAME_MS) == GOLF_SAND;
  expect(entries == 0, "a ball that starts in sand makes no sand sound");
}

static void test_golf_water(void) {
  struct golf_game game;
  golf_start(&game);
  golf_start_hole(&game, &test_water);
  golf_wait_for_notch(&game, 20);
  game.aim_degrees = 0;
  golf_hit(&game);
  enum golf_event loudest = GOLF_NOTHING;
  while (game.phase == GOLF_ROLLING) {
    const enum golf_event event = golf_advance(&game, FRAME_MS);
    if (event > loudest) loudest = event;
  }
  expect(loudest == GOLF_SPLASH, "water reports a splash");
  expect(game.phase == GOLF_AIMING && game.ball_x == test_water.tee.x &&
    game.ball_y == test_water.tee.y && game.strokes[0] == 1,
    "water sends the ball back to the spot of the hit and the stroke counts");
}

static void test_golf_start_aim(void) {
  struct golf_game game;
  golf_start(&game);
  const struct golf_hole *doorway = golf_hole_at(0);
  const int at_door = (int)lroundf(atan2f(doorway->aims[0].y - doorway->tee.y,
    doorway->aims[0].x - doorway->tee.x) * 57.29578f);
  expect(game.aim_degrees == (at_door + 360) % 360, "the first hole aims through the doorway");
  golf_start_at(&game, 1);
  const struct golf_hole *corner = golf_hole_at(1);
  const int at_spot = (int)lroundf(atan2f(corner->aims[0].y - corner->tee.y,
    corner->aims[0].x - corner->tee.x) * 57.29578f);
  expect(game.aim_degrees == (at_spot + 360) % 360, "a dogleg aims at the corner, not the wall");
}

static void golf_scripted_round(int level) {
  game_difficulty_set(level);
  struct golf_game game;
  golf_start(&game);
  int within = 1;
  int dropped = 1;
  enum golf_event last = GOLF_NOTHING;
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    for (int shot = 0; shot < GOLF_STROKE_CAP && golf_level_shots[level][hole][shot].notch; shot++) {
      if (game.phase != GOLF_AIMING) break;
      golf_wait_for_notch(&game, golf_level_shots[level][hole][shot].notch);
      game.aim_degrees = (float)golf_level_shots[level][hole][shot].aim;
      golf_hit(&game);
      golf_roll_frames(&game);
    }
    dropped = dropped && game.phase == GOLF_HOLE_DONE && game.dropped;
    within = within && game.strokes[hole] == 1;
    if (!dropped) printf("golf level %d hole %d not holed by the script\n", level, hole + 1);
    for (int frames = 0; game.hole == hole && game.phase != GOLF_OVER && frames < 500; frames++) {
      last = golf_advance(&game, FRAME_MS);
    }
  }
  expect(dropped, "the scripted shots hole out every one of the 18 holes");
  expect(within, "every hole has a hole-in-one");
  expect(last == GOLF_ROUND_OVER && game.phase == GOLF_OVER, "the round ends after hole 18");
  int total = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) total += game.strokes[hole];
  expect(golf_strokes_between(&game, 0, GOLF_HOLES) == total, "the total adds every hole");
  expect(golf_strokes_between(&game, 0, GOLF_FRONT_NINE) +
    golf_strokes_between(&game, GOLF_FRONT_NINE, GOLF_FRONT_NINE) == total,
    "the front and back nine add to the total");
}

static void test_golf_scripted_rounds(void) {
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    golf_scripted_round(level);
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static int golf_obstacles(const struct golf_hole *hole) {
  return golf_wall_count(hole) + golf_bumper_count(hole) + golf_post_count(hole) +
    golf_blocker_count(hole) + golf_sand_count(hole) + golf_water_count(hole);
}

static int golf_aces(int hole, float aim) {
  int aces = 0;
  for (int notch = 1; notch <= GOLF_POWER_NOTCHES; notch++) {
    struct golf_game game;
    golf_start_at(&game, hole);
    golf_wait_for_notch(&game, notch);
    game.aim_degrees = aim;
    golf_hit(&game);
    golf_roll_frames(&game);
    aces += game.dropped;
  }
  return aces;
}

static void test_golf_levels(void) {
  int added[GAME_DIFFICULTY_HARD + 1] = {0};
  int most = 0;
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    for (int hole = 0; hole < GOLF_HOLES; hole++) {
      game_difficulty_set(GAME_DIFFICULTY_EASY);
      const int easy = golf_obstacles(golf_hole_at(hole));
      game_difficulty_set(level);
      const int more = golf_obstacles(golf_hole_at(hole)) - easy;
      added[level] += more;
      most = more > most ? more : most;
    }
  }
  expect(added[GAME_DIFFICULTY_NORMAL] >= 10 &&
    added[GAME_DIFFICULTY_HARD] >= added[GAME_DIFFICULTY_NORMAL] + 8,
    "Normal has more obstacles than Easy, and Hard more than Normal");
  expect(most <= 3, "no hole gets more than three added obstacles");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static int golf_straight_aces(int hole) {
  int aces = 0;
  struct golf_game tee;
  golf_start_at(&tee, hole);
  for (int frame = 0; frame < GOLF_ALL_PHASES_MS / FRAME_MS; frame++) {
    struct golf_game game = tee;
    golf_hit(&game);
    golf_roll_frames(&game);
    aces += game.dropped && game.strokes[hole] == 1;
    golf_advance(&tee, FRAME_MS);
  }
  return aces;
}

static void test_golf_straight_shots(void) {
  int free_aces = 0;
  for (int level = GAME_DIFFICULTY_NORMAL; level <= GAME_DIFFICULTY_HARD; level++) {
    game_difficulty_set(level);
    for (int hole = 0; hole < GOLF_HOLES; hole++) {
      const struct golf_hole *course = golf_hole_at(hole);
      for (int i = 0; i < golf_blocker_count(course); i++) {
        expect(!(GOLF_ALL_PHASES_MS % course->blockers[i].period_ms),
          "the straight shots meet each gate at every moment");
      }
      const int aces = hole ? golf_straight_aces(hole) : 0;
      if (aces) printf("golf level %d hole %d: %d straight shots go in\n", level, hole + 1, aces);
      free_aces += aces;
    }
  }
  expect(!free_aces, "after hole 1 no shot with the start aim goes in with one stroke, at any "
    "power and any moment, on Normal and Hard");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static uint32_t golf_random(uint32_t *seed) {
  *seed = *seed * 1664525u + 1013904223u;
  return *seed >> 8;
}

static void test_golf_ok_only(void) {
  game_difficulty_set(GAME_DIFFICULTY_EASY);
  int failed = 0;
  for (int hole = 0; hole < GOLF_CUP_AIM_HOLES; hole++) {
    int holed = 0;
    for (uint32_t player = 1; player <= GOLF_OK_PLAYERS; player++) {
      uint32_t seed = player * 7919u + (uint32_t)hole;
      struct golf_game game;
      golf_start_at(&game, hole);
      while (game.phase == GOLF_AIMING) {
        const int notch = GOLF_OK_LEAST_NOTCH +
          (int)(golf_random(&seed) % (GOLF_OK_MOST_NOTCH - GOLF_OK_LEAST_NOTCH + 1));
        golf_wait_for_notch(&game, notch);
        golf_hit(&game);
        golf_roll_frames(&game);
      }
      holed += game.dropped;
    }
    if (holed >= GOLF_OK_SHARE * GOLF_OK_PLAYERS) continue;
    printf("golf hole %d: %d of %d OK-only players hole out\n", hole + 1, holed, GOLF_OK_PLAYERS);
    failed++;
  }
  expect(!failed, "players who only press OK hole out holes 1 to 3 within the limit on Easy");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static int golf_aces_to_right(int hole) {
  int widest = 0;
  int run = 0;
  for (int press = 0; press <= 24; press++) {
    struct golf_game game;
    golf_start_at(&game, hole);
    golf_aim(&game, (float)press * GOLF_AIM_FINE_STEP);
    const float aim = game.aim_degrees;
    run = golf_aces(hole, aim) > 5 ? run + 1 : 0;
    if (run > widest) widest = run;
  }
  return widest;
}

static void test_golf_tunnel_aces(void) {
  static const int tunnel_holes[] = {2, 11};
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_NORMAL; level++) {
    game_difficulty_set(level);
    for (int i = 0; i < 2; i++) {
      const int hole = tunnel_holes[i];
      struct golf_game game;
      golf_start_at(&game, hole);
      const int wide = golf_aces_to_right(hole);
      if (wide < 9) printf("golf hole %d: %d fine steps\n", hole + 1,
        wide);
      expect(wide >= 9,
        "a good shot through the tunnel goes in with one stroke all the way across three presses");
      expect(!golf_aces(hole, game.aim_degrees), "the start aim does not go in with one stroke");
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static void golf_putt(struct golf_game *game, float off_cup, float speed) {
  golf_start_at(game, 0);
  const struct golf_spot cup = game->course->cup;
  game->phase = GOLF_ROLLING;
  game->strokes[0] = 1;
  game->ball_x = cup.x - 30;
  game->ball_y = cup.y + off_cup;
  game->speed_x = speed;
}

static void golf_rest_beside_cup(struct golf_game *game, float over_edge) {
  golf_putt(game, 0, 0);
  game->ball_x = game->course->cup.x - golf_cup_radius(0) - GOLF_BALL_RADIUS +
    2 * GOLF_BALL_RADIUS * over_edge;
}

static int golf_putt_drops(float off_cup, float speed) {
  struct golf_game game;
  golf_putt(&game, off_cup, speed);
  golf_roll_frames(&game);
  return game.dropped;
}

static void test_golf_tip_in(void) {
  static const float shares[] = {0.3f, 0.375f, 0.5f};
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    game_difficulty_set(level);
    struct golf_game game;
    golf_rest_beside_cup(&game, shares[level] + 0.02f);
    golf_roll_frames(&game);
    expect(game.dropped, "a ball that rests far enough over the edge of the cup drops in");
    golf_rest_beside_cup(&game, shares[level] - 0.02f);
    golf_roll_frames(&game);
    expect(!game.dropped && game.phase == GOLF_AIMING, "a ball outside that edge stays out");
    golf_rest_beside_cup(&game, shares[level] + 0.02f);
    int wobble_ms = 0;
    float farthest = 0;
    enum golf_event event = GOLF_NOTHING;
    while (event != GOLF_HOLED && wobble_ms < 1000) {
      const float before_x = game.ball_x;
      const float before_y = game.ball_y;
      event = golf_advance(&game, FRAME_MS);
      wobble_ms += FRAME_MS;
      farthest = fmaxf(farthest, hypotf(game.ball_x - before_x, game.ball_y - before_y));
    }
    const int wobbles = level != GAME_DIFFICULTY_HARD;
    expect(wobbles ? wobble_ms >= 300 && wobble_ms <= 600 : wobble_ms <= 2 * FRAME_MS,
      "the ball wobbles on the rim on Easy and Normal, not on Hard");
    expect(!wobbles || farthest < 5, "the wobble has no jump");
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(golf_putt_drops(16, 4) && !golf_putt_drops(16, 9),
    "a soft ball on the rim curls in and a fast one runs off");
  game_difficulty_set(GAME_DIFFICULTY_HARD);
  expect(!golf_putt_drops(16, 4), "a ball with its middle outside the cup stays out on Hard");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static int golf_rests_on_cup(int hole, uint32_t seed) {
  int resting = 0;
  struct golf_game game;
  golf_start_at(&game, hole);
  for (int shot = 0; shot < GOLF_RANDOM_SHOTS / 4; shot++) {
    if (game.phase != GOLF_AIMING) golf_start_at(&game, hole);
    game.strokes[hole] = 1;
    golf_advance(&game, FRAME_MS * (int)(golf_random(&seed) % 80));
    game.aim_degrees = (float)golf_route_aim(game.course, (struct golf_spot){game.ball_x,
      game.ball_y});
    golf_hit(&game);
    golf_roll_frames(&game);
    const float away = hypotf(game.ball_x - game.course->cup.x, game.ball_y - game.course->cup.y);
    resting += game.phase == GOLF_AIMING && away < golf_tip_reach(hole);
  }
  return resting;
}

static void test_golf_no_ball_on_the_cup(void) {
  int resting = 0;
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_NORMAL; level++) {
    game_difficulty_set(level);
    for (int hole = 0; hole < GOLF_HOLES; hole++) resting += golf_rests_on_cup(hole, 99);
  }
  expect(!resting, "no ball rests over the edge of the cup on Easy and Normal, on any hole");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static void golf_random_shots(int level) {
  game_difficulty_set(level);
  uint32_t seed = 12345;
  int broken = 0;
  int escaped = 0;
  int slow = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    const struct golf_hole *course = golf_hole_at(hole);
    struct golf_game game;
    golf_start_at(&game, hole);
    for (int shot = 0; shot < GOLF_RANDOM_SHOTS; shot++) {
      if (game.phase != GOLF_AIMING) golf_start_at(&game, hole);
      game.strokes[hole] = 0;
      golf_advance(&game, FRAME_MS * (int)(golf_random(&seed) % 80));
      game.aim_degrees = (int)(golf_random(&seed) % 360);
      golf_hit(&game);
      int rolled_ms = 0;
      while (game.phase == GOLF_ROLLING && rolled_ms <= GOLF_LONGEST_ROLL_MS) {
        golf_advance(&game, FRAME_MS);
        rolled_ms += FRAME_MS;
        broken += isnan(game.ball_x) || isnan(game.ball_y) || isnan(game.speed_x) ||
          isnan(game.speed_y);
        escaped += !golf_on_lane(course, game.ball_x, game.ball_y);
      }
      slow += rolled_ms > GOLF_LONGEST_ROLL_MS;
    }
  }
  expect(!broken, "random golf shots never produce NaN");
  expect(!escaped, "random golf shots never leave the lane");
  expect(!slow, "every random golf shot stops within 15 s");
}

static void test_golf_random_shots(void) {
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    golf_random_shots(level);
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static void golf_piece_extent(const struct golf_piece *piece, float *least_x, float *least_y,
  float *most_x, float *most_y) {
  const float half = piece->half_width;
  for (int i = 0; i <= 90; i++) {
    if (piece->kind == GOLF_ARC) {
      const float angle = (piece->start_degrees + piece->sweep_degrees * (float)i / 90.0f) *
        0.017453292f;
      const float x = piece->x1 + cosf(angle) * piece->radius;
      const float y = piece->y1 + sinf(angle) * piece->radius;
      *least_x = fminf(*least_x, x - half);
      *least_y = fminf(*least_y, y - half);
      *most_x = fmaxf(*most_x, x + half);
      *most_y = fmaxf(*most_y, y + half);
      continue;
    }
    if (piece->corner >= half) {
      const float x = i < 45 ? piece->x1 : piece->x2;
      const float y = i < 45 ? piece->y1 : piece->y2;
      *least_x = fminf(*least_x, x - half);
      *least_y = fminf(*least_y, y - half);
      *most_x = fmaxf(*most_x, x + half);
      *most_y = fmaxf(*most_y, y + half);
      continue;
    }
    const float length = hypotf(piece->x2 - piece->x1, piece->y2 - piece->y1);
    const float along_x = length > 0 ? (piece->x2 - piece->x1) / length : 1.0f;
    const float along_y = length > 0 ? (piece->y2 - piece->y1) / length : 0.0f;
    const float end = i < 45 ? -1.0f : 1.0f;
    const float side = i % 2 ? -1.0f : 1.0f;
    const struct golf_spot tip = end < 0 ? (struct golf_spot){piece->x1, piece->y1}
      : (struct golf_spot){piece->x2, piece->y2};
    const float x = tip.x + end * along_x * half - side * along_y * half;
    const float y = tip.y + end * along_y * half + side * along_x * half;
    *least_x = fminf(*least_x, x);
    *least_y = fminf(*least_y, y);
    *most_x = fmaxf(*most_x, x);
    *most_y = fmaxf(*most_y, y);
  }
}

static int golf_lanes_apart(const struct golf_hole *hole) {
  enum { STEP = 10, COLUMNS = 100, ROWS = 60 };
  static int group[ROWS][COLUMNS];
  static int queue[ROWS * COLUMNS];
  for (int row = 0; row < ROWS; row++) {
    for (int column = 0; column < COLUMNS; column++) {
      const int on_lane = golf_on_lane(hole, column * STEP + STEP / 2, row * STEP + STEP / 2);
      group[row][column] = on_lane ? 0 : -1;
    }
  }
  int groups = 0;
  for (int start = 0; start < ROWS * COLUMNS; start++) {
    if (group[start / COLUMNS][start % COLUMNS] != 0) continue;
    groups++;
    int head = 0;
    int tail = 0;
    queue[tail++] = start;
    group[start / COLUMNS][start % COLUMNS] = groups;
    while (head < tail) {
      const int cell = queue[head++];
      for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
          const int row = cell / COLUMNS + dy;
          const int column = cell % COLUMNS + dx;
          if (row < 0 || row >= ROWS || column < 0 || column >= COLUMNS) continue;
          if (group[row][column] != 0) continue;
          group[row][column] = groups;
          queue[tail++] = row * COLUMNS + column;
        }
      }
    }
  }
  const int reach = GOLF_LANE_GAP_CELLS;
  for (int row = 0; row < ROWS; row++) {
    for (int column = 0; column < COLUMNS; column++) {
      if (group[row][column] <= 0) continue;
      for (int dy = -reach; dy <= reach; dy++) {
        for (int dx = -reach; dx <= reach; dx++) {
          const int other_row = row + dy;
          const int other_column = column + dx;
          if (other_row < 0 || other_row >= ROWS || other_column < 0 || other_column >= COLUMNS) {
            continue;
          }
          const int other = group[other_row][other_column];
          const int close = dx * dx + dy * dy < reach * reach;
          if (other > 0 && other != group[row][column] && close) return 0;
        }
      }
    }
  }
  return 1;
}

static void golf_hole_data(int level) {
  game_difficulty_set(level);
  int off_lane = 0;
  int near_edge = 0;
  int crowded = 0;
  int over_limits = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    const struct golf_hole *course = golf_hole_at(hole);
    const int before = off_lane + near_edge + crowded + over_limits;
    off_lane += !golf_on_lane(course, course->tee.x, course->tee.y);
    off_lane += !golf_on_lane(course, course->cup.x, course->cup.y);
    for (int i = 0; i < golf_aim_count(course); i++) {
      off_lane += !golf_on_lane(course, course->aims[i].x, course->aims[i].y);
    }
    int arcs = 0;
    int diagonals = 0;
    for (int i = 0; i < golf_piece_count(course); i++) {
      const struct golf_piece *piece = &course->pieces[i];
      float least_x = 1e9f;
      float least_y = 1e9f;
      float most_x = -1e9f;
      float most_y = -1e9f;
      golf_piece_extent(piece, &least_x, &least_y, &most_x, &most_y);
      const float inside = GOLF_BOARD_MARGIN - 0.5f;
      near_edge += least_x < inside || least_y < inside || most_x > GOLF_WIDTH - inside ||
        most_y > GOLF_HEIGHT - inside;
      arcs += piece->kind == GOLF_ARC;
      diagonals += piece->kind == GOLF_STRIP && piece->x1 != piece->x2 && piece->y1 != piece->y2;
      over_limits += (piece->corner > 0 && piece->corner < GOLF_BALL_RADIUS) ||
        piece->corner > piece->half_width;
      over_limits += piece->kind == GOLF_ARC && piece->radius - piece->half_width < 40;
    }
    over_limits += arcs > 4 || diagonals > 3;
    for (int i = 0; i < golf_tunnel_count(course); i++) {
      const struct golf_tunnel *tunnel = &course->tunnels[i];
      off_lane += !golf_on_lane(course, tunnel->mouth.x, tunnel->mouth.y);
      off_lane += !golf_on_lane(course, tunnel->exit.x, tunnel->exit.y);
      over_limits += tunnel->exit_slowest < 3 || tunnel->exit_slowest > 9;
      over_limits += tunnel->exit_fastest <= tunnel->exit_slowest || tunnel->exit_fastest > 22;
      over_limits += tunnel->travel_ms < 300 || tunnel->travel_ms > 600;
      for (int j = 0; j < golf_tunnel_count(course); j++) {
        const struct golf_spot mouth = course->tunnels[j].mouth;
        over_limits += hypotf(mouth.x - tunnel->exit.x, mouth.y - tunnel->exit.y) <
          2 * GOLF_TUNNEL_REACH;
      }
    }
    for (int i = 0; i < golf_wall_count(course); i++) over_limits += course->walls[i].radius < 4;
    if (golf_has_windmill(course)) {
      over_limits += course->windmill.arm > 80 || course->windmill.period_ms < 2400;
    }
    crowded += !golf_lanes_apart(course);
    const int after = off_lane + near_edge + crowded + over_limits;
    if (after > before) printf("golf level %d hole %d data fails\n", level, hole + 1);
  }
  expect(!off_lane, "every tee, cup, aim spot, tunnel mouth and exit is on the lane");
  expect(!near_edge, "every lane stays 20 units inside the board");
  expect(!crowded, "lanes that do not join are 40 units apart");
  expect(!over_limits, "every hole keeps to the piece, wall, windmill and tunnel limits");
}

static void test_golf_hole_data(void) {
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    golf_hole_data(level);
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static void test_golf_stars(void) {
  expect(golf_stars(1, 2, 1) == 3, "an ace earns three stars");
  expect(golf_stars(2, 2, 1) == 2 && golf_stars(2, 3, 1) == 2, "par or better earns two stars");
  expect(golf_stars(5, 3, 1) == 1, "finishing over par earns one star");
  expect(golf_stars(GOLF_STROKE_CAP, 3, 0) == 0, "a hole ended by the stroke limit earns no star");
  int stars[GOLF_HOLES];
  int back[GOLF_HOLES];
  for (int hole = 0; hole < GOLF_HOLES; hole++) stars[hole] = hole % (GOLF_STAR_MOST + 1);
  golf_unpack_stars(golf_pack_stars(stars, 0, GOLF_FRONT_NINE), back, 0, GOLF_FRONT_NINE);
  golf_unpack_stars(golf_pack_stars(stars, GOLF_FRONT_NINE, GOLF_FRONT_NINE), back,
    GOLF_FRONT_NINE, GOLF_FRONT_NINE);
  expect(!memcmp(stars, back, sizeof stars), "the saved stars unpack to the same stars per hole");
  struct golf_game game;
  golf_start(&game);
  golf_wait_for_notch(&game, golf_course_shots[0][0].notch);
  game.aim_degrees = golf_course_shots[0][0].aim;
  golf_hit(&game);
  golf_roll_frames(&game);
  expect(golf_hole_stars(&game, 0) == golf_stars(game.strokes[0], golf_hole_at(0)->par, 1),
    "a holed hole earns its stars");
}

static void test_golf_aim_path(void) {
  struct golf_spot dots[20];
  const struct golf_spot from = {500, 300};
  const int straight = golf_aim_path(&test_box, from, 270, 0, dots, 20, 34, 24);
  expect(straight < 20 && dots[straight - 1].y >= 59, "the aim dots stop at the lane edge");
  const int banked = golf_aim_path(&test_box, from, 270, 1, dots, 20, 34, 24);
  float highest = 1e9f;
  for (int i = 0; i < banked; i++) highest = fminf(highest, dots[i].y);
  expect(banked == 20 && highest < 70 && dots[banked - 1].y > highest + 100,
    "with one bounce the aim dots turn back off the lane edge");
  const struct golf_spot at_wall = {500, 70};
  const int blocked = golf_aim_path(&test_box, at_wall, 270, 0, dots, 20, 34, 24);
  expect(blocked == 2 && dots[0].y < at_wall.y && dots[1].y < dots[0].y,
    "a ball against the lane edge still shows two aim dots in the aim direction");
}

static void test_golf_totals_and_best(void) {
  const int par = golf_par_between(0, GOLF_HOLES);
  expect(par >= GOLF_PAR_LEAST && par <= GOLF_PAR_MOST, "the course par is between 54 and 58");
  expect(golf_par_between(0, GOLF_FRONT_NINE) + golf_par_between(GOLF_FRONT_NINE,
    GOLF_FRONT_NINE) == par, "the front and back nine pars add to the course par");
  expect(golf_new_best(56, 0), "the first round sets a best");
  expect(golf_new_best(55, 56), "fewer strokes is a new best");
  expect(!golf_new_best(57, 56) && !golf_new_best(56, 56), "more or equal strokes is not");
  expect(!golf_new_best(0, 56), "an empty round is never a best");
}

static void set_gear(struct racer_game *game, int gear);
static void keep_gear(struct racer_game *game, int gear);

static void open_road(struct racer_game *game) {
  racer_start(game, 7);
  memset(game->items, 0, sizeof game->items);
  memset(game->jumps, 0, sizeof game->jumps);
  memset(game->hazards, 0, sizeof game->hazards);
  game->bend_start = 1e6f;
  game->bend_length = 1000;
  game->traffic_due = 1e6f;
  game->chip_due = 1e6f;
  game->hazard_due = 1e6f;
  game->next_jump_at = 1e9f;
  game->shield_due = 1e9f;
  game->life_due = 1e9f;
  set_gear(game, 3);
}

static void set_gear(struct racer_game *game, int gear) {
  game->gear = gear;
  game->last_gear = gear;
  game->throttle = racer_gear_share(gear);
}

static void keep_gear(struct racer_game *game, int gear) {
  if (game->gear != gear && !game->crash_ms && !game->over) set_gear(game, gear);
}

static void add_racer_item(struct racer_game *game, enum racer_kind kind, int lane, float ahead) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    struct racer_item *item = &game->items[i];
    if (item->kind != RACER_EMPTY) continue;
    memset(item, 0, sizeof *item);
    item->ahead = ahead;
    item->x = racer_lane_x(lane);
    item->kind = (uint8_t)kind;
    item->lane = (uint8_t)lane;
    item->to_lane = (uint8_t)lane;
    item->count = 1;
    item->turn = 1;
    return;
  }
}

static void add_chip_line(struct racer_game *game, int lane, int to_lane, int count, int turn,
  float ahead) {
  add_racer_item(game, RACER_CHIP, lane, ahead);
  for (int i = 0; i < RACER_ITEMS; i++) {
    struct racer_item *item = &game->items[i];
    if (item->kind != RACER_CHIP || item->ahead != ahead) continue;
    item->to_lane = (uint8_t)to_lane;
    item->count = (uint8_t)count;
    item->turn = (uint8_t)turn;
    item->spacing = RACER_CHIP_SPACING * racer_cruise_speed(game);
  }
}

static void add_jump(struct racer_game *game, unsigned ramps, int gap, float ahead) {
  struct racer_jump *jump = &game->jumps[0];
  memset(jump, 0, sizeof *jump);
  jump->ahead = ahead;
  jump->flight = RACER_AIR_SECONDS * racer_cruise_speed(game);
  jump->ramps = (uint8_t)ramps;
  jump->gap = (uint8_t)gap;
}

static void add_hazard(struct racer_game *game, enum racer_hazard_kind kind, int lane, float ahead,
  float length) {
  struct racer_hazard *hazard = &game->hazards[0];
  memset(hazard, 0, sizeof *hazard);
  hazard->ahead = ahead;
  hazard->length = length;
  hazard->kind = (uint8_t)kind;
  hazard->lane = (uint8_t)lane;
}

static unsigned race_until(struct racer_game *game, unsigned wanted, int limit_ms) {
  unsigned events = 0;
  for (int spent = 0; spent < limit_ms && !(events & wanted); spent += FRAME_MS) {
    events |= racer_advance(game, FRAME_MS);
  }
  return events;
}

static void test_racer_steering(void) {
  struct racer_game game;
  open_road(&game);
  expect(game.x == racer_lane_x(1) && game.lives == RACER_START_LIVES && game.stage == 1,
    "the racer starts in the centre lane with three lives at stage 1");
  expect(racer_steer(&game, -1) && game.target == racer_lane_x(0), "Left aims one lane left");
  racer_advance(&game, RACER_SLIDE_MS - FRAME_MS);
  expect(game.sliding && game.x > racer_lane_x(0), "the car slides over the lane");
  racer_advance(&game, FRAME_MS);
  expect(!game.sliding && game.x == racer_lane_x(0), "the slide takes 120 ms");
  expect(racer_steer(&game, -1) && game.target == -RACER_VERGE_X,
    "Left from the left lane steers onto the verge on a straight");
  racer_advance(&game, RACER_SLIDE_MS);
  expect(game.x == -RACER_VERGE_X && game.offroad, "the car drives on the left verge");
  expect(!racer_steer(&game, -1), "Left stops at the verge");
  racer_steer(&game, 1);
  racer_advance(&game, RACER_SLIDE_MS);
  expect(game.x == racer_lane_x(0), "Right from the verge comes back to the left lane");
  racer_steer(&game, 1);
  racer_advance(&game, FRAME_MS);
  racer_steer(&game, 1);
  expect(game.target == racer_lane_x(2), "a second press during a slide moves one more lane");
  racer_advance(&game, 500);
  expect(game.x == racer_lane_x(2), "two presses reach the right lane");
  expect(racer_steer(&game, 1) && game.target == RACER_VERGE_X,
    "Right from the right lane steers onto the verge");
  expect(!racer_steer(&game, 1), "Right stops at the verge");
  racer_advance(&game, 500);
}

static void enter_bend(struct racer_game *game, int side, int gear) {
  open_road(game);
  game->stage = RACER_TOP_STAGE;
  game->bend_start = -200;
  game->bend_length = 400;
  game->bend_peak = (float)side * racer_sharpest_curve(RACER_TOP_STAGE);
  set_gear(game, gear);
  racer_advance(game, FRAME_MS);
}

static void test_racer_bends(void) {
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_NORMAL; level++) {
    game_difficulty_set(level);
    int kept = 1;
    int bends = 0;
    for (uint32_t seed = 1; seed <= RACER_SEEDS; seed++) {
      for (int gear = 1; gear <= RACER_GEARS; gear += 2) {
        struct racer_game game;
        racer_start(&game, seed);
        const int lane = (int)(seed % RACER_LANES);
        game.stage = RACER_TOP_STAGE;
        game.travelled = (RACER_TOP_STAGE - 1) * RACER_STAGE_METRES;
        game.bend_start = game.travelled + 100;
        game.x = racer_lane_x(lane);
        float bend = game.bend_start;
        while (game.stage == RACER_TOP_STAGE) {
          keep_gear(&game, gear);
          game.blink_ms = RACER_BLINK_MS;
          game.carry_ms = RACER_BLINK_MS;
          racer_advance(&game, FRAME_MS);
          kept = kept && game.x == racer_lane_x(lane);
          bends += game.bend_start != bend;
          bend = game.bend_start;
        }
      }
    }
    expect(kept && bends > RACER_SEEDS,
      "on Easy and Normal the car keeps its lane for a whole stage with no press");
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static int press_moves_one_lane(int side, int gear, int land, int lane, int press) {
  struct racer_game game;
  enter_bend(&game, side, gear);
  game.land = land;
  game.x = racer_lane_x(lane);
  game.slip_ms = 0;
  int steady = 1;
  if (!racer_steer(&game, press)) return 0;
  float before = game.x;
  for (int spent = 0; spent < 600; spent += FRAME_MS) {
    racer_advance(&game, FRAME_MS);
    steady = steady && (game.x - before) * (float)press >= 0;
    before = game.x;
  }
  return steady && game.x == racer_lane_x(lane + press);
}

static void test_racer_steering_in_bends(void) {
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    game_difficulty_set(level);
    int whole = 1;
    for (int side = -1; side <= 1; side += 2) {
      for (int gear = 1; gear <= RACER_GEARS; gear++) {
        for (int land = 0; land < RACER_LANDS; land++) {
          whole = whole && press_moves_one_lane(side, gear, land, 0, 1) &&
            press_moves_one_lane(side, gear, land, 1, 1) &&
            press_moves_one_lane(side, gear, land, 1, -1) &&
            press_moves_one_lane(side, gear, land, 2, -1);
        }
      }
    }
    expect(whole, "one press in the sharpest bend moves the car exactly one lane on every level");
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  struct racer_game game;
  enter_bend(&game, 1, 3);
  float most_tilt_step = 0;
  float tilt = game.tilt;
  for (int spent = 0; spent < 1500; spent += FRAME_MS) {
    if (spent == 200) racer_steer(&game, -1);
    if (spent == 700) racer_steer(&game, 1);
    racer_advance(&game, FRAME_MS);
    most_tilt_step = fmaxf(most_tilt_step, fabsf(game.tilt - tilt));
    tilt = game.tilt;
  }
  expect(most_tilt_step < 1.3f, "the car leans by about one degree a frame, with no flick");
}

static int first_warning_stage(uint32_t seed, int gear) {
  struct racer_game game;
  racer_start(&game, seed);
  while (game.stage <= RACER_TOUR_STAGES && !game.slip_ms) {
    keep_gear(&game, gear);
    game.lives = RACER_START_LIVES;
    game.over = 0;
    const int due = racer_steer_due(&game);
    if (due) racer_steer(&game, due);
    racer_advance(&game, FRAME_MS);
  }
  return game.stage;
}

static void test_racer_first_slides(void) {
  struct racer_game game;
  enter_bend(&game, 1, 5);
  game.stage = 1;
  game.bend_peak = racer_sharpest_curve(1);
  game.slip_ms = 0;
  const int early = racer_advance(&game, RACER_FIRST_SLIP_MS - FRAME_MS) & RACER_PUSHED;
  expect(!early && racer_advance(&game, FRAME_MS) & RACER_PUSHED,
    "in stage 1 the warning lasts 1.8 seconds");
  enter_bend(&game, 1, 3);
  game.stage = 1;
  game.bend_peak = racer_sharpest_curve(1);
  game.slip_ms = 0;
  racer_advance(&game, 100);
  expect(!racer_tyres_smoking(&game), "in stage 1 gear 3 grips in every bend");
  int soon = 1;
  for (uint32_t seed = 1; seed <= RACER_SEEDS; seed++) {
    soon = soon && first_warning_stage(seed, RACER_GEARS) <= 2;
  }
  expect(soon, "a fast run on Hard meets its first slide in stage 1 or 2");
}

static void test_racer_push(void) {
  game_difficulty_set(GAME_DIFFICULTY_HARD);
  struct racer_game game;
  int fair = 1;
  for (int side = -1; side <= 1; side += 2) {
    enter_bend(&game, side, 5);
    int warned_ms = game.slip_ms;
    unsigned events = 0;
    while (!(events & RACER_PUSHED) && warned_ms < 3000) {
      fair = fair && racer_tyres_smoking(&game) && game.x == racer_lane_x(1) &&
        racer_engine_sound(&game).squeal >= RACER_SQUEAL_WARNING;
      events = racer_advance(&game, FRAME_MS);
      warned_ms += FRAME_MS;
    }
    fair = fair && warned_ms == RACER_SLIP_MS;
    racer_advance(&game, 3000);
    fair = fair && game.x == racer_lane_x(1 - side) && !racer_tyres_smoking(&game);
  }
  expect(fair, "on Hard the push follows one second of smoke and squeal, one lane, once a bend");
  enter_bend(&game, 1, 5);
  racer_advance(&game, 500);
  expect(racer_steer(&game, 1) && !racer_tyres_smoking(&game), "a press inwards grips again");
  expect(!(racer_advance(&game, 3000) & RACER_PUSHED) && game.x == racer_lane_x(1),
    "the car then holds its lane for the rest of the bend");
  enter_bend(&game, 1, 5);
  racer_advance(&game, 900);
  racer_press_shift(&game, RACER_KEY_DOWN, 0);
  expect(!(racer_advance(&game, 3000) & RACER_PUSHED) && game.gear == 4 &&
    game.x == racer_lane_x(1), "one shift down during the warning holds the lane");
  enter_bend(&game, 1, 2);
  expect(!racer_tyres_smoking(&game) && !(racer_advance(&game, 3000) & RACER_PUSHED),
    "gear 2 grips in the sharpest bend");
  enter_bend(&game, 1, 3);
  expect(racer_tyres_smoking(&game), "gear 3 is too fast for the sharpest bend");
  test_racer_first_slides();
  enter_bend(&game, 1, 5);
  racer_advance(&game, 500);
  racer_steer(&game, -1);
  expect(!(racer_advance(&game, 3000) & RACER_PUSHED) && game.x == racer_lane_x(0),
    "a press outwards moves one lane and the push does not add a second one");
  enter_bend(&game, 1, 5);
  game.x = racer_lane_x(0);
  racer_advance(&game, RACER_SLIP_MS);
  racer_advance(&game, RACER_PUSH_SLIDE_MS + RACER_STEADY_MS - 2 * FRAME_MS);
  expect(game.x == -RACER_VERGE_X && !game.crash_ms,
    "a push from the outer lane reaches the grass and waits there for a press back");
  racer_steer(&game, 1);
  racer_advance(&game, 500);
  expect(game.x == racer_lane_x(0), "one press brings the car back from the grass");
  enter_bend(&game, 1, 5);
  add_jump(&game, 1u << 1, 1, 100);
  expect(!(racer_advance(&game, 1200) & RACER_PUSHED), "no push comes before a gap in the road");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static void test_racer_grass(void) {
  struct racer_game game;
  open_road(&game);
  const int before = game.distance;
  racer_advance(&game, 1000);
  expect(game.distance - before == (int)RACER_START_SPEED, "stage 1 scores 34 m a second");
  game.x = -(RACER_ROAD_EDGE + 0.1f);
  game.target = game.x;
  unsigned events = racer_advance(&game, FRAME_MS);
  expect(events & RACER_OFFROAD && events & RACER_RUMBLE, "leaving the road rumbles at once");
  expect(racer_speed(&game) == racer_cruise_speed(&game) / 2, "the grass halves the speed");
  int rumbles = 0;
  for (int spent = FRAME_MS; spent < 1000; spent += FRAME_MS) {
    rumbles += (racer_advance(&game, FRAME_MS) & RACER_RUMBLE) != 0;
  }
  expect(rumbles == 1000 / RACER_RUMBLE_MS - 1, "the grass rumbles every 200 ms");
  expect(racer_steer(&game, 1) && game.target == racer_lane_x(0),
    "a press back toward the road aims at the outer lane");
  racer_advance(&game, 500);
  expect(!game.offroad && game.x == racer_lane_x(0), "the car is back on the road");
  game.x = -(RACER_CRASH_EDGE - 0.01f);
  events = racer_advance(&game, FRAME_MS);
  expect(!(events & RACER_LIFE_LOST), "the car can sit on the grass at the outer edge");
  game.x = -(RACER_CRASH_EDGE + 0.01f);
  events = racer_advance(&game, 4);
  expect(events & RACER_ROADSIDE && events & RACER_LIFE_LOST && game.crash_side < 0,
    "driving off the outer edge crashes");
}

static void test_racer_collisions(void) {
  struct racer_game game;
  open_road(&game);
  add_racer_item(&game, RACER_BLUE_CAR, 1, 20);
  unsigned events = race_until(&game, RACER_LIFE_LOST, 3000);
  expect(events & RACER_CRASH && game.lives == RACER_START_LIVES - 1 && game.crash_ms > 0,
    "driving into a car in the same lane costs a life");
  expect(!racer_steer(&game, -1), "steering waits out the crash");
  racer_advance(&game, RACER_CRASH_MS - 2 * FRAME_MS);
  events = race_until(&game, RACER_BACK, 2 * FRAME_MS);
  const int blinking = game.blink_ms > RACER_BLINK_MS - FRAME_MS;
  expect(events & RACER_BACK && game.x == racer_lane_x(1) && blinking,
    "the car comes back in the centre lane, blinking");
  add_racer_item(&game, RACER_ORANGE_CAR, 1, 5);
  events = race_until(&game, RACER_LIFE_LOST, RACER_BLINK_MS - 100);
  expect(!(events & RACER_LIFE_LOST), "a blinking car cannot crash");
  open_road(&game);
  add_racer_item(&game, RACER_BLUE_CAR, 0, 20);
  add_racer_item(&game, RACER_ORANGE_CAR, 2, 20);
  events = race_until(&game, RACER_LIFE_LOST, 3000);
  expect(!(events & RACER_LIFE_LOST), "cars in the next lanes pass by");
  add_racer_item(&game, RACER_BLUE_CAR, 0, 3.5f);
  game.items[2].ahead = 1.0f;
  racer_steer(&game, -1);
  events = race_until(&game, RACER_LIFE_LOST, 200);
  expect(events & RACER_CRASH && game.crash_side < 0, "steering into a car alongside crashes");
  open_road(&game);
  for (int life = 0; life < RACER_START_LIVES; life++) {
    game.blink_ms = 0;
    game.crash_ms = 0;
    add_racer_item(&game, RACER_BLUE_CAR, 1, 10);
    events = race_until(&game, RACER_LIFE_LOST, 2000);
  }
  expect(events & RACER_GAME_OVER && game.over && game.lives == 0, "the third crash ends the run");
  expect(!racer_steer(&game, 1) && racer_advance(&game, 1000) == 0, "nothing moves after the end");
}

static void test_racer_start(void) {
  struct racer_game game;
  racer_start(&game, 7);
  int line = 0;
  int car = 0;
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game.items[i];
    line += item->kind == RACER_CHIP && item->lane == 1 && item->count == 3 && item->ahead == 40;
    car += racer_is_car(item) && item->lane != 1 && item->ahead == 90;
  }
  expect(line && car, "the run opens with 3 chips 40 m ahead and a car 90 m ahead in a side lane");
  int chip_ms = 0;
  int car_ms = 0;
  for (int spent = FRAME_MS; spent <= 8000 && !car_ms; spent += FRAME_MS) {
    const unsigned events = racer_advance(&game, FRAME_MS);
    if (events & RACER_CHIP_TAKEN && !chip_ms) chip_ms = spent;
    for (int i = 0; i < RACER_ITEMS && !car_ms; i++) {
      if (racer_is_car(&game.items[i]) && game.items[i].ahead <= 0) car_ms = spent;
    }
  }
  expect(chip_ms > 1550 && chip_ms < 1800, "in gear 1 the first chip comes at 1.7 s");
  expect(car_ms > 5900 && car_ms < 6300, "in gear 1 the first car passes at 6.1 s");
}

static void test_racer_chips(void) {
  struct racer_game game;
  open_road(&game);
  add_racer_item(&game, RACER_CHIP, 1, 10);
  const int before = game.distance;
  const unsigned events = race_until(&game, RACER_CHIP_TAKEN, 2000);
  expect(events & RACER_CHIP_TAKEN && game.chips == 1 && game.lives == RACER_START_LIVES,
    "driving over a yellow chip takes it");
  expect(game.distance - before >= RACER_CHIP_POINTS && game.distance - before < 150,
    "a yellow chip adds 100 to the score");
  expect(game.stage == 1 && game.travelled < 100, "a chip does not move the stage on");
  open_road(&game);
  add_racer_item(&game, RACER_CHIP, 0, 10);
  expect(!(race_until(&game, RACER_CHIP_TAKEN, 2000) & RACER_CHIP_TAKEN),
    "a chip in another lane stays");
  open_road(&game);
  add_chip_line(&game, 1, 1, 4, 4, 10);
  const int start = game.distance;
  unsigned taken = race_until(&game, RACER_LINE_DONE, 3000);
  expect(taken & RACER_LINE_DONE && game.chips == 4 && game.line_points == 500,
    "a whole line of 4 adds 100 more, 500 in all");
  expect(game.distance - start >= 500 && game.distance - start < 600,
    "the line total reaches the score");
  open_road(&game);
  add_chip_line(&game, 1, 2, 4, 2, 10);
  const struct racer_item *crossing = &game.items[0];
  const float turn_gap = racer_chip_ahead(crossing, 2) - racer_chip_ahead(crossing, 1);
  expect(racer_chip_lane(crossing, 1) == 1 && racer_chip_lane(crossing, 2) == 2 &&
    fabsf(turn_gap / racer_cruise_speed(&game) - 0.5f) < 0.01f,
    "a line that crosses lanes leaves 0.5 s between lane changes");
  taken = race_until(&game, RACER_CHIP_TAKEN, 2000);
  taken |= race_until(&game, RACER_CHIP_TAKEN, 2000);
  for (int spent = 0; spent < 2000; spent += FRAME_MS) taken |= racer_advance(&game, FRAME_MS);
  expect(game.chips == 2 && !(taken & RACER_LINE_DONE), "a missed chip loses the line bonus");
}

static void test_racer_curve(void) {
  expect(racer_stage_speed(1) == RACER_START_SPEED, "stage 1 drives at the start speed");
  int gaining = 1;
  for (int stage = 2; stage <= 8; stage++) {
    gaining = gaining && racer_stage_speed(stage) - racer_stage_speed(stage - 1) == 2.0f;
  }
  expect(gaining, "the speed gains 2 m/s a stage to stage 8");
  expect(racer_stage_speed(8) == RACER_START_SPEED + 14 &&
    racer_stage_speed(24) == RACER_START_SPEED + 22 &&
    racer_stage_speed(100) == racer_stage_speed(24), "then 1 m/s every 2 stages to stage 24");
  int never_slower = 1;
  for (int stage = 2; stage <= 100; stage++) {
    never_slower = never_slower && racer_stage_speed(stage) >= racer_stage_speed(stage - 1);
  }
  expect(never_slower, "the speed never drops from one stage to the next");
  expect(racer_stage_speed(24) * 0.02f * 3 < RACER_STRIPE_METRES * 2,
    "the top speed stays under the speed at which the stripes stand still");
  expect(fabsf(racer_row_gap(1, RACER_COAST) - 2.4f) < 1e-4f &&
    fabsf(racer_row_gap(2, RACER_COAST) - 2.16f) < 1e-4f,
    "rows start 2.4 s apart, 10% less a stage");
  expect(racer_row_gap(9, RACER_COAST) == 1.1f && racer_row_gap(20, RACER_COAST) == 0.8f &&
    racer_row_gap(90, RACER_COAST) == 0.8f, "the row gap reaches 1.1 s at stage 9 and 0.8 s at 20");
  expect(racer_row_gap(5, RACER_FOREST) >= 1.2f && racer_row_gap(20, RACER_FOREST) == 1.2f,
    "the forest row gap never drops under 1.2 s");
  expect(fabsf(racer_row_gap(7, RACER_CITY) - racer_row_gap(7, RACER_COAST) * 0.85f) < 1e-4f,
    "city rows come 15% closer");
  expect(racer_open_window(1, RACER_COAST) == 1.0f && racer_open_window(10, RACER_COAST) == 1.0f,
    "one lane stays open for 1.0 s of closing time to stage 10");
  expect(fabsf(racer_open_window(20, RACER_COAST) - 0.7f) < 1e-4f &&
    racer_open_window(25, RACER_COAST) == RACER_NARROWEST_WINDOW &&
    racer_open_window(90, RACER_COAST) == RACER_NARROWEST_WINDOW,
    "the open window shrinks 0.03 s a stage to 0.55 s at stage 25");
  expect(racer_open_window(30, RACER_SNOW) == RACER_SNOW_WINDOW,
    "on snow the open window never drops under 0.75 s");
  int sharper = 1;
  for (int stage = 2; stage <= RACER_TOP_STAGE; stage++) {
    sharper = sharper && racer_sharpest_curve(stage) > racer_sharpest_curve(stage - 1);
  }
  expect(sharper && racer_sharpest_curve(RACER_TOP_STAGE) == racer_sharpest_curve(20),
    "bends get sharper up to stage 6, then hold");
  struct racer_game game;
  open_road(&game);
  game.travelled = RACER_STAGE_METRES - 0.01f;
  const unsigned events = racer_advance(&game, FRAME_MS);
  expect(events & RACER_STAGE && game.stage == 2 && game.stage_shown_ms > 0,
    "stage 2 starts after 1000 m of road with its pill");
  expect(!(racer_advance(&game, FRAME_MS) & RACER_STAGE), "one stage event a stage");
}

static void test_racer_lands(void) {
  const int lands[] = {RACER_COAST, RACER_COAST, RACER_DESERT, RACER_DESERT, RACER_FOREST,
    RACER_FOREST, RACER_CITY, RACER_CITY, RACER_SNOW, RACER_SNOW, RACER_COAST};
  int ordered = 1;
  for (int stage = 1; stage <= 11; stage++) {
    ordered = ordered && racer_land_of(stage) == lands[stage - 1];
  }
  expect(ordered, "a tour passes Coast, Desert, Forest, City and Snow, 2 stages each");
  expect(racer_light_of(1) == RACER_DAY && racer_light_of(2) == RACER_DUSK &&
    racer_light_of(3) == RACER_NIGHT && racer_light_of(4) == RACER_DAWN &&
    racer_light_of(5) == RACER_DAY, "the light turns day, dusk, night and dawn, a phase a stage");
  expect(racer_light_of(1) != racer_light_of(11) && racer_light_of(2) != racer_light_of(12),
    "each land swaps its light from one tour to the next");
  int late_dark = 1;
  for (int stage = 31; stage <= 40; stage++) {
    late_dark = late_dark && (racer_light_of(stage) == RACER_DUSK ||
      racer_light_of(stage) == RACER_NIGHT);
  }
  for (int stage = 41; stage <= 60; stage++) {
    late_dark = late_dark && racer_light_of(stage) == RACER_NIGHT;
  }
  expect(late_dark, "tour 4 is dusk or night and every stage from tour 5 is night");
  expect(racer_chip_value(40) == RACER_CHIP_POINTS &&
    racer_chip_value(41) == 2 * RACER_CHIP_POINTS &&
    racer_chip_value(51) == 4 * RACER_CHIP_POINTS, "a chip scores double on each tour from tour 5");
  struct racer_game game;
  open_road(&game);
  game.land = RACER_DESERT;
  expect(racer_cruise_speed(&game) == racer_stage_speed(1) + 2, "the desert adds 2 m/s");
  game.land = RACER_FOREST;
  expect(racer_sight(&game) == RACER_FOREST_AHEAD, "forest items appear 130 m ahead");
  game.land = RACER_SNOW;
  racer_steer(&game, 1);
  racer_advance(&game, RACER_SLIDE_MS);
  expect(game.sliding, "a lane change on snow takes longer than 120 ms");
  racer_advance(&game, RACER_SNOW_SLIDE_MS - RACER_SLIDE_MS);
  expect(!game.sliding && game.x == racer_lane_x(2), "a lane change on snow takes 200 ms");
  open_road(&game);
  game.lives = 1;
  game.travelled = 2 * RACER_STAGE_METRES - 0.01f;
  game.stage = 2;
  racer_advance(&game, FRAME_MS);
  expect(game.lives == 1 && game.land == RACER_DESERT, "a land change gives no life back");
  int alone = 0;
  for (int i = 0; i < RACER_HAZARDS; i++) {
    alone += game.hazards[i].alone && game.hazards[i].kind == RACER_SAND;
  }
  expect(alone, "the first desert hazard is placed alone");
}

static void test_racer_ramps(void) {
  struct racer_game game;
  open_road(&game);
  add_jump(&game, 1u << 1, 0, 10);
  add_racer_item(&game, RACER_BLUE_CAR, 1, 20);
  unsigned events = race_until(&game, RACER_TAKE_OFF, 1000);
  expect(events & RACER_TAKE_OFF && game.air, "driving over a ramp takes off with no key");
  events = race_until(&game, RACER_TOUCH_DOWN, 2000);
  expect(!(events & RACER_LIFE_LOST), "the car in the air passes over traffic");
  expect(game.chips == RACER_AIR_CHIPS && events & RACER_LINE_DONE,
    "the jump takes the line of 3 chips in the air");
  expect(events & RACER_TOUCH_DOWN && game.landing_ms > 0, "the car touches down");
  open_road(&game);
  add_jump(&game, 1u << 1, 0, 10);
  race_until(&game, RACER_TAKE_OFF, 1000);
  expect(racer_steer(&game, -1) && game.target == racer_lane_x(0),
    "a press in the air aims a lane");
  racer_advance(&game, RACER_SLIDE_MS);
  expect(game.air && game.sliding && game.x < racer_lane_x(1) && game.x > racer_lane_x(0),
    "the car in the air slides slower than on the ground");
  racer_advance(&game, RACER_LOOSE_SLIDE_MS - RACER_SLIDE_MS);
  expect(game.air && game.x == racer_lane_x(0), "a lane change in the air takes 360 ms");
  expect(game.chips < RACER_AIR_CHIPS, "chips in the ramp lane stay behind a car that steers off");
  open_road(&game);
  add_jump(&game, 1u << 1, 0, 10);
  race_until(&game, RACER_TAKE_OFF, 1000);
  racer_steer(&game, -1);
  racer_steer(&game, 1);
  racer_steer(&game, 1);
  race_until(&game, RACER_TOUCH_DOWN, 2000);
  racer_advance(&game, 500);
  expect(game.x == racer_lane_x(2), "every press in the air counts");
  open_road(&game);
  add_jump(&game, 1u << 1, 0, 10);
  race_until(&game, RACER_TAKE_OFF, 1000);
  const float before_landing = game.jumps[0].flight - FRAME_MS * racer_speed(&game) / 1000.0f;
  while (game.jumps[0].ahead + before_landing > 0) racer_advance(&game, 4);
  racer_steer(&game, 1);
  events = race_until(&game, RACER_TOUCH_DOWN, 100);
  racer_advance(&game, RACER_SLIDE_MS);
  expect(events & RACER_TOUCH_DOWN && game.x == racer_lane_x(2),
    "a slide begun in the air finishes at ground speed after touchdown");
  open_road(&game);
  add_jump(&game, 1u << 0, 0, 10);
  events = race_until(&game, RACER_TOUCH_DOWN | RACER_LIFE_LOST, 2000);
  expect(!game.air && !(events & (RACER_TAKE_OFF | RACER_LIFE_LOST)),
    "missing a bonus ramp costs nothing");
  open_road(&game);
  add_jump(&game, 1u << 0, 1, 10);
  events = race_until(&game, RACER_LIFE_LOST, 2000);
  expect(events & RACER_FALL && game.lives == RACER_START_LIVES - 1,
    "a car that misses the ramps falls into the gap and loses a life");
  const float fell_at = game.travelled;
  racer_advance(&game, RACER_CRASH_MS / 4);
  const float early = game.travelled - fell_at;
  racer_advance(&game, RACER_CRASH_MS / 4);
  expect(early > 0 && game.travelled - fell_at - early < early,
    "a falling car carries on over the gap, slowing down");
  racer_advance(&game, RACER_CRASH_MS);
  const float stopped = game.travelled;
  racer_advance(&game, RACER_FALL_MS - RACER_CRASH_MS * 3 / 2 - FRAME_MS);
  expect(game.crash_ms > 0 && game.travelled == stopped,
    "the view holds still on the gap until the fall sound ends");
  expect(racer_advance(&game, FRAME_MS) & RACER_BACK, "the car comes back once the fall ends");
  expect(!game.jumps[0].ramps, "the car comes back past the gap");
  open_road(&game);
  add_jump(&game, 1u << 1, 1, 10);
  game.bend_start = 0;
  game.bend_peak = racer_sharpest_curve(RACER_TOP_STAGE);
  events = race_until(&game, RACER_TAKE_OFF, 1000);
  const float x = game.x;
  events |= race_until(&game, RACER_TOUCH_DOWN, 2000);
  expect(events & RACER_TOUCH_DOWN && !(events & RACER_LIFE_LOST) && fabsf(game.x - x) < 0.01f,
    "a ramp clears the gap and the car does not drift in the air");
  open_road(&game);
  game.stage = 4;
  add_jump(&game, 1u << 2, 1, 120);
  expect(racer_gap_due(&game) && racer_steer_due(&game) == 1,
    "inside the warning the test player heads for the ramp lane");
}

static void test_racer_hazards(void) {
  struct racer_game game;
  open_road(&game);
  add_hazard(&game, RACER_SAND, 1, 2, 20);
  racer_advance(&game, 100);
  expect(game.on_patch == RACER_SAND && racer_speed(&game) == racer_cruise_speed(&game) / 2,
    "sand drops the car to grass speed");
  open_road(&game);
  add_hazard(&game, RACER_ICE, 1, 2, 20);
  racer_advance(&game, 100);
  expect(game.on_patch == RACER_ICE && racer_steer(&game, 1) && game.sliding,
    "a press on ice steers");
  racer_advance(&game, RACER_SLIDE_MS);
  expect(game.x < racer_lane_x(2) - RACER_LANE_WIDTH / 2, "the car slides slower on ice");
  racer_advance(&game, RACER_LOOSE_SLIDE_MS);
  expect(!game.on_patch && game.x == racer_lane_x(2),
    "the slide speeds up once the car leaves the ice");
  open_road(&game);
  add_hazard(&game, RACER_LOG, 1, 10, 2);
  unsigned events = race_until(&game, RACER_LIFE_LOST, 1000);
  expect(events & RACER_CRASH, "a log costs a life");
  open_road(&game);
  add_hazard(&game, RACER_ROAD_WORKS, 0, 10, 40);
  events = race_until(&game, RACER_LIFE_LOST, 2000);
  expect(!(events & RACER_LIFE_LOST), "road works in another lane pass by");
  open_road(&game);
  add_hazard(&game, RACER_ROAD_WORKS, 1, 10, 40);
  events = race_until(&game, RACER_LIFE_LOST, 2000);
  expect(events & RACER_CRASH, "driving into road works costs a life");
}

static void test_racer_whole_frames(void) {
  const int durations[] = {
    RACER_SLIDE_MS, RACER_SNOW_SLIDE_MS, RACER_CRASH_MS, RACER_FALL_MS, RACER_BLINK_MS,
    RACER_STAGE_SHOWN_MS,
    RACER_RUMBLE_MS, RACER_SIGNAL_MS, RACER_CHANGE_MS, RACER_LANDING_MS,
    RACER_FIRST_SLIP_MS, RACER_NEXT_SLIP_MS, RACER_SLIP_MS, RACER_PUSH_SLIDE_MS,
  };
  int whole = 1;
  for (size_t i = 0; i < sizeof durations / sizeof durations[0]; i++) {
    whole = whole && durations[i] % FRAME_MS == 0;
  }
  expect(whole, "every racer wait lasts a whole number of 50 Hz frames");
  struct racer_game one;
  struct racer_game five;
  game_difficulty_set(GAME_DIFFICULTY_HARD);
  racer_start(&one, 11);
  racer_start(&five, 11);
  int same = 1;
  for (int round = 0; round < 3000; round++) {
    keep_gear(&one, RACER_GEARS);
    keep_gear(&five, RACER_GEARS);
    if (round % 7 == 0) {
      const int delta = round % 14 ? 1 : -1;
      racer_steer(&one, delta);
      racer_steer(&five, delta);
    }
    const unsigned whole_events = racer_advance(&one, 5 * FRAME_MS);
    unsigned frame_events = 0;
    for (int i = 0; i < 5; i++) frame_events |= racer_advance(&five, FRAME_MS);
    same = same && whole_events == frame_events && !memcmp(&one, &five, sizeof one);
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(same, "one 100 ms advance matches five 20 ms frames");
}

struct racer_blocker {
  float from;
  float to;
  unsigned lanes;
};

static int racer_blockers(const struct racer_game *game, struct racer_blocker *list) {
  int count = 0;
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    if (!racer_is_car(item) || item->ahead < 0) continue;
    const float arrival = racer_arrival(game, item->ahead, 0);
    list[count++] = (struct racer_blocker){arrival, arrival, racer_item_lanes(item)};
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    if (!hazard->kind || hazard->ahead < 0) continue;
    list[count++] = (struct racer_blocker){racer_arrival(game, hazard->ahead, 1),
      racer_arrival(game, hazard->ahead + hazard->length, 1), 1u << hazard->lane};
  }
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game->jumps[i];
    if (!jump->ramps || !jump->gap || jump->ahead < 0) continue;
    const float arrival = racer_arrival(game, jump->ahead, 1);
    list[count++] = (struct racer_blocker){arrival, arrival, 7u & ~(unsigned)jump->ramps};
  }
  return count;
}

static int racer_lane_always_open(const struct racer_game *game) {
  struct racer_blocker list[RACER_ITEMS + RACER_HAZARDS + RACER_JUMPS];
  const int count = racer_blockers(game, list);
  const float window = racer_open_window(game->stage, game->land) * RACER_WINDOW_SLACK;
  for (int i = 0; i < count; i++) {
    unsigned lanes = 0;
    for (int j = 0; j < count; j++) {
      if (list[i].from - window < list[j].to && list[j].from - window < list[i].to) {
        lanes |= list[j].lanes;
      }
    }
    if (lanes == 7) return 0;
  }
  return 1;
}

static int racer_jumps_clear(const struct racer_game *game) {
  for (int j = 0; j < RACER_JUMPS; j++) {
    const struct racer_jump *jump = &game->jumps[j];
    if (!jump->ramps || jump->ahead > racer_sight(game)) continue;
    const float ramp = racer_arrival(game, jump->ahead, 1);
    const float landing = racer_arrival(game, jump->ahead + jump->flight, 1);
    for (int i = 0; i < RACER_ITEMS; i++) {
      const struct racer_item *item = &game->items[i];
      if (!racer_is_car(item) || item->ahead < 0) continue;
      const float arrival = racer_arrival(game, item->ahead, 0);
      const int ramp_lane = (racer_item_lanes(item) & jump->ramps) != 0;
      const float slack = RACER_CLEAR_SLACK;
      if (ramp_lane && arrival > ramp - RACER_RAMP_CLEAR + slack && arrival < ramp) return 0;
      const int landing_lane = ramp_lane || jump->gap;
      const float landed = landing + RACER_LANDING_CLEAR - slack;
      if (landing_lane && arrival > ramp + slack && arrival < landed) {
        return 0;
      }
    }
  }
  return 1;
}

static void test_racer_air_steering_fair(void) {
  int jumps = 0;
  int safe = 1;
  for (uint32_t seed = 1; seed <= RACER_SEEDS; seed++) {
    struct racer_game game;
    racer_start(&game, seed);
    uint32_t presses = seed * 2654435761u | 1;
    while (game.travelled < RACER_DRIVE_METRES / 2 && !game.over) {
      keep_gear(&game, 3);
      const int due = racer_steer_due(&game);
      if (due) racer_steer(&game, due);
      const unsigned events = racer_advance(&game, FRAME_MS);
      if (!(events & RACER_TAKE_OFF) || !game.jumps[game.air - 1].gap) continue;
      jumps++;
      presses ^= presses << 13;
      presses ^= presses >> 17;
      presses ^= presses << 5;
      struct racer_game flight = game;
      const int at_ms = (int)(presses % 800);
      const int direction = presses & 1u << 20 ? 1 : -1;
      racer_advance(&flight, at_ms - at_ms % FRAME_MS);
      racer_steer(&flight, direction);
      if (presses & 1u << 21) racer_steer(&flight, direction);
      unsigned landing = race_until(&flight, RACER_TOUCH_DOWN | RACER_LIFE_LOST, 2000);
      for (int spent = 0; spent < 1000 && !(landing & RACER_LIFE_LOST); spent += FRAME_MS) {
        const int dodge = racer_steer_due(&flight);
        if (dodge) racer_steer(&flight, dodge);
        landing |= racer_advance(&flight, FRAME_MS);
      }
      safe = safe && !(landing & RACER_LIFE_LOST);
    }
  }
  printf("racer: %d gap jumps steered mid-air\n", jumps);
  expect(jumps > RACER_SEEDS * 5 && safe,
    "a car steered anywhere in the air over a gap lands safely and can dodge on");
}

static void test_racer_fair_traffic(void) {
  int survived = 0;
  int open = 1;
  int jumps_clear = 1;
  int changed = 0;
  int reached = 0;
  int gaps = 0;
  int first_gaps_wide = 1;
  for (uint32_t seed = 1; seed <= RACER_SEEDS; seed++) {
    struct racer_game game;
    racer_start(&game, seed);
    unsigned events = 0;
    int seen_gaps = 0;
    while (game.travelled < RACER_DRIVE_METRES && !game.over) {
      keep_gear(&game, 3);
      const int due = racer_steer_due(&game);
      if (due) racer_steer(&game, due);
      events |= racer_advance(&game, FRAME_MS);
      open = open && racer_lane_always_open(&game);
      jumps_clear = jumps_clear && racer_jumps_clear(&game);
      for (int i = 0; i < RACER_ITEMS; i++) changed |= game.items[i].signal_ms > 0;
      if (game.gaps_placed > seen_gaps) {
        seen_gaps = game.gaps_placed;
        for (int i = 0; i < RACER_JUMPS && seen_gaps == 1; i++) {
          const struct racer_jump *jump = &game.jumps[i];
          if (jump->gap && jump->ahead > 0) first_gaps_wide = first_gaps_wide &&
            (jump->ramps == 3 || jump->ramps == 5 || jump->ramps == 6);
        }
      }
    }
    gaps += seen_gaps;
    survived += !(events & (RACER_LIFE_LOST | RACER_OFFROAD | RACER_SHIELD_BREAK));
    reached += game.stage > RACER_DRIVE_METRES / RACER_STAGE_METRES;
  }
  expect(open, "a lane stays open for the open window, in time, at every speed");
  expect(jumps_clear, "ramp lanes are clear before a ramp and every lane after the touchdown");
  expect(first_gaps_wide, "the first gap of a run has 2 ramps");
  expect(changed, "traffic changes lanes");
  expect(gaps >= RACER_SEEDS * 20, "every drive meets road gaps");
  expect(survived == RACER_SEEDS, "the steering test player survives 30 km on every seed");
  expect(reached == RACER_SEEDS, "every drive reaches stage 31");
}

struct racer_player {
  struct racer_game seen[RACER_LAG_FRAMES + 1];
  long frame;
};

static void play_late(struct racer_game *game, struct racer_player *player) {
  player->seen[player->frame % (RACER_LAG_FRAMES + 1)] = *game;
  const long seen_frame = player->frame - RACER_LAG_FRAMES;
  struct racer_game view = seen_frame >= 0
    ? player->seen[seen_frame % (RACER_LAG_FRAMES + 1)] : *game;
  player->frame++;
  view.x = game->x;
  view.target = game->target;
  view.sliding = game->sliding;
  view.air = game->air;
  view.on_patch = game->on_patch;
  view.crash_ms = game->crash_ms;
  view.over = game->over;
  view.stage = game->stage;
  view.land = game->land;
  if (!game->slip_ms) view.slip_ms = 0;
  const int due = racer_steer_due(&view);
  if (due) racer_steer(game, due);
}

static int late_player_stage(uint32_t seed, int pickups) {
  static struct racer_player player;
  struct racer_game game;
  racer_start(&game, seed);
  if (!pickups) {
    game.shield_due = 1e9f;
    game.life_due = 1e9f;
  }
  memset(&player, 0, sizeof player);
  while (!game.over && game.stage < RACER_END_STAGE) {
    keep_gear(&game, 3);
    play_late(&game, &player);
    racer_advance(&game, FRAME_MS);
  }
  return game.over ? game.stage : RACER_END_STAGE;
}

static void test_racer_late_player(void) {
  int toured = 0;
  int ended = 0;
  int ended_with_pickups = 0;
  int most_with_pickups = 0;
  for (uint32_t seed = 1; seed <= RACER_SEEDS; seed++) {
    const int stage = late_player_stage(seed, 0);
    toured += stage > RACER_TOUR_STAGES;
    ended += stage < RACER_END_STAGE;
    const int with_pickups = late_player_stage(seed, 1);
    ended_with_pickups += with_pickups < RACER_END_STAGE;
    most_with_pickups = with_pickups > most_with_pickups ? with_pickups : most_with_pickups;
  }
  printf("racer: with shields and lives, %d of %d late runs end before stage 60, best stage %d\n",
    ended_with_pickups, RACER_SEEDS, most_with_pickups);
  expect(toured == RACER_SEEDS,
    "a player who sees traffic 300 ms late survives tour 1 on every seed");
  expect(ended == RACER_SEEDS, "with no pickups the same player's run ends before stage 60");
}

static void test_racer_random_drive(void) {
  struct racer_game game;
  racer_start(&game, 99);
  uint32_t presses = 5;
  int sane = 1;
  for (int spent = 0; spent < RACER_RANDOM_MS; spent += FRAME_MS) {
    presses = presses * 1103515245u + 12345u;
    if (presses >> 28 == 0) racer_steer(&game, presses >> 27 & 1 ? 1 : -1);
    if (presses >> 28 == 1) racer_press_shift(&game, presses >> 27 & 1 ? 1 : -1, 0);
    racer_advance(&game, FRAME_MS);
    if (game.over) racer_start(&game, presses | 1);
    sane = sane && isfinite(game.x) && isfinite(game.curve) && isfinite(game.heading);
    sane = sane && fabsf(game.x) <= RACER_CRASH_EDGE + 0.1f;
    sane = sane && racer_stripe(&game, RACER_FAR_DEPTH) >= 0 && racer_stripe(&game, 1) <= 1;
    sane = sane && fabsf(game.curve) <= racer_sharpest_curve(RACER_TOP_STAGE) + 1e-6f;
    sane = sane && game.land >= 0 && game.land < RACER_LANDS && game.lives <= RACER_MOST_LIVES;
    sane = sane && game.gear >= 1 && game.gear <= RACER_GEARS && game.shields >= 0 &&
      game.shields <= RACER_MOST_SHIELDS;
    for (int i = 0; i < RACER_ITEMS; i++) {
      const struct racer_item *item = &game.items[i];
      sane = sane && item->kind <= RACER_CHIP && item->lane < RACER_LANES &&
        item->to_lane < RACER_LANES && isfinite(item->ahead) && item->count <= RACER_LINE_MOST;
    }
  }
  expect(sane, "ten minutes of random steering stay in bounds");
}

static int settle_ms(struct racer_game *game, int limit_ms) {
  int spent = 0;
  while (racer_shifting(game) && spent < limit_ms) {
    racer_advance(game, 4);
    spent += 4;
  }
  return spent;
}

static int ms_until_gear(struct racer_game *game, int gear, int limit_ms) {
  int spent = 0;
  while ((game->gear != gear || racer_shifting(game)) && spent < limit_ms) {
    racer_advance(game, 4);
    spent += 4;
  }
  return spent;
}

static int kmh_in(int stage, int gear) {
  struct racer_game game;
  open_road(&game);
  game.stage = stage;
  game.land = RACER_COAST;
  set_gear(&game, gear);
  return racer_kmh(&game);
}

static void test_racer_gear_speeds(void) {
  expect(kmh_in(1, 1) == 86 && kmh_in(1, 2) == 104 && kmh_in(1, 3) == 122 &&
    kmh_in(1, 4) == 147 && kmh_in(1, 5) == 171, "stage 1 gears drive 86 to 171 km/h");
  expect(kmh_in(8, 5) == 242 && kmh_in(24, 5) == 282, "gear 5 reaches 242 at stage 8, 282 at 24");
  struct racer_game game;
  racer_start(&game, 7);
  expect(game.gear == 1 && game.throttle == RACER_LOWEST_SHARE && !game.shifted,
    "a run starts in gear 1");
  open_road(&game);
  game.x = -(RACER_ROAD_EDGE + 0.1f);
  game.target = game.x;
  set_gear(&game, 1);
  expect(racer_speed(&game) > RACER_TRAFFIC_SPEED,
    "gear 1 on the grass still drives faster than the traffic");
}

static void test_racer_gear_taps(void) {
  struct racer_game game;
  open_road(&game);
  set_gear(&game, 1);
  racer_press_shift(&game, RACER_KEY_UP, 1);
  racer_release_shift(&game, RACER_KEY_UP);
  const unsigned events = racer_advance(&game, 4);
  const int up_ms = settle_ms(&game, 2000) + 4;
  expect(events & RACER_GEAR_UP && game.gear == 2 && game.shifted, "a tap of Up shifts up one gear");
  expect(up_ms >= 292 && up_ms <= 308, "gear 1 to 2 takes 0.3 s");
  racer_advance(&game, 1000);
  expect(game.gear == 2 && game.throttle == racer_gear_share(2), "with no key the gear stays");
  set_gear(&game, 1);
  racer_press_shift(&game, RACER_KEY_UP, 1);
  const int held_ms = ms_until_gear(&game, 5, 5000);
  expect(held_ms >= 2080 && held_ms <= 2120, "a held Up runs from gear 1 to gear 5 in 2.1 s");
  racer_advance(&game, 1000);
  expect(game.gear == 5, "a held Up stops at gear 5");
  racer_release_shift(&game, RACER_KEY_UP);
  set_gear(&game, 3);
  racer_press_shift(&game, RACER_KEY_UP, 1);
  racer_advance(&game, 200);
  racer_release_shift(&game, RACER_KEY_UP);
  settle_ms(&game, 2000);
  racer_advance(&game, 500);
  expect(game.gear == 4 && game.throttle == racer_gear_share(4),
    "a release finishes the change and stays in that gear");
  set_gear(&game, 1);
  racer_press_shift(&game, RACER_KEY_UP, 1);
  racer_press_shift(&game, RACER_KEY_UP, 1);
  expect(game.gear == 2 && !game.shift_queued, "a repeat of a held key asks for nothing more");
  racer_release_shift_keys(&game);
  racer_advance(&game, 2000);
  expect(game.gear == 2 && !game.shift_key, "a pause lets go of the held key");
}

static void test_racer_gear_presses(void) {
  struct racer_game game;
  open_road(&game);
  set_gear(&game, 1);
  racer_press_shift(&game, RACER_KEY_UP, 0);
  racer_advance(&game, 100);
  racer_press_shift(&game, RACER_KEY_UP, 0);
  racer_press_shift(&game, RACER_KEY_UP, 0);
  expect(game.gear == 2 && game.shift_queued == RACER_KEY_UP,
    "a press during a change is kept for when the change ends");
  racer_advance(&game, 3000);
  expect(game.gear == 3, "only one press is kept, so three quick presses give two gears");
  racer_press_shift(&game, RACER_KEY_UP, 0);
  racer_advance(&game, 100);
  racer_press_shift(&game, RACER_KEY_DOWN, 0);
  expect(game.gear == 3 && racer_braking(&game) && !game.shift_queued,
    "Down during an upshift shifts down at once");
  set_gear(&game, 5);
  racer_press_shift(&game, RACER_KEY_DOWN, 0);
  racer_press_shift(&game, RACER_KEY_DOWN, 0);
  const int three_ms = ms_until_gear(&game, 3, 3000);
  expect(three_ms >= 392 && three_ms <= 412, "two taps of Down go from gear 5 to 3 in 0.4 s");
  set_gear(&game, 5);
  racer_press_shift(&game, RACER_KEY_DOWN, 1);
  const int one_ms = ms_until_gear(&game, 1, 3000);
  expect(one_ms >= 692 && one_ms <= 712, "a held Down goes from gear 5 to 1 in 0.7 s");
  racer_release_shift(&game, RACER_KEY_DOWN);
  set_gear(&game, 1);
  racer_press_shift(&game, RACER_KEY_UP, 1);
  racer_press_shift(&game, RACER_KEY_DOWN, 1);
  racer_release_shift(&game, RACER_KEY_UP);
  expect(game.gear == 1 && game.shift_key == RACER_KEY_DOWN, "the last key pressed counts");
  racer_release_shift(&game, RACER_KEY_DOWN);
  set_gear(&game, 1);
  racer_press_shift(&game, RACER_KEY_UP, 1);
  racer_advance(&game, RACER_SHIFT_LIMIT_MS);
  expect(game.gear == 5 && !game.shift_key, "a held key lets go after 30 s and the gear stays");
  set_gear(&game, 2);
  add_hazard(&game, RACER_ICE, 1, 2, 30);
  racer_advance(&game, 100);
  racer_press_shift(&game, RACER_KEY_UP, 0);
  expect(game.on_patch == RACER_ICE && game.gear == 3, "gear changes work on ice");
}

static void test_racer_gear_crash(void) {
  struct racer_game game;
  open_road(&game);
  set_gear(&game, 4);
  add_racer_item(&game, RACER_BLUE_CAR, 1, 20);
  race_until(&game, RACER_LIFE_LOST, 3000);
  racer_press_shift(&game, RACER_KEY_UP, 0);
  expect(game.gear == 4 && racer_kmh(&game) > 0, "a crash keeps the gear on the strip");
  racer_advance(&game, RACER_CRASH_MS / 2);
  const int halfway = racer_kmh(&game);
  expect(halfway > 0 && halfway < kmh_in(1, 4), "the speed counts down during the crash");
  race_until(&game, RACER_BACK, RACER_CRASH_MS);
  expect(game.gear == 1 && game.throttle == RACER_LOWEST_SHARE,
    "the car comes back in gear 1");
  open_road(&game);
  add_jump(&game, 1u << 1, 0, 10);
  race_until(&game, RACER_TAKE_OFF, 1000);
  racer_press_shift(&game, RACER_KEY_UP, 0);
  expect(game.air && game.gear == 4, "gear changes work in the air");
  open_road(&game);
  set_gear(&game, 5);
  racer_advance(&game, 100);
  expect(game.top_kmh == kmh_in(1, 5), "the run keeps its top speed");
}

static float score_rate_in(int gear) {
  struct racer_game game;
  open_road(&game);
  set_gear(&game, gear);
  const int distance = game.distance;
  const float travelled = game.travelled;
  racer_advance(&game, 4000);
  return (float)(game.distance - distance) / (game.travelled - travelled);
}

static void test_racer_gear_score(void) {
  expect(fabsf(score_rate_in(1) - 1.0f) < 0.02f && fabsf(score_rate_in(3) - 1.0f) < 0.02f,
    "a metre in gears 1 to 3 scores 1 m");
  expect(fabsf(score_rate_in(4) - 1.5f) < 0.02f, "a metre in gear 4 scores 1.5 m");
  expect(fabsf(score_rate_in(5) - 2.0f) < 0.02f, "a metre in gear 5 scores 2 m");
  struct racer_game game;
  open_road(&game);
  set_gear(&game, 3);
  racer_press_shift(&game, RACER_KEY_UP, 0);
  racer_advance(&game, 200);
  expect(racer_shown_gear(&game) == 3, "during a shift the strip shows the nearest gear");
  racer_advance(&game, 200);
  expect(racer_shown_gear(&game) == 4, "past halfway the strip shows the new gear");
}

static int flame_is(const struct racer_game *game, int phase, int frame) {
  const struct racer_flame flame = racer_flame_frame(game, 0);
  return flame.phase == phase && flame.frame == frame;
}

static void test_racer_flame_frames(void) {
  struct racer_game game;
  open_road(&game);
  set_gear(&game, 2);
  expect(flame_is(&game, RACER_FLAME_OFF, 0), "no flames in gear 2");
  racer_press_shift(&game, RACER_KEY_UP, 0);
  racer_advance(&game, 4);
  expect(flame_is(&game, RACER_FLAME_IGNITE, 0), "an upshift lights the first ignition frame");
  racer_advance(&game, 100);
  expect(racer_flame_frame(&game, 0).phase == RACER_FLAME_CUT, "an upshift pop cuts after 100 ms");
  racer_advance(&game, RACER_FLAME_CUT_MS + 8);
  expect(flame_is(&game, RACER_FLAME_OFF, 0), "the pop ends 250 ms after the shift");
  set_gear(&game, 4);
  racer_press_shift(&game, RACER_KEY_UP, 0);
  racer_advance(&game, 104);
  expect(flame_is(&game, RACER_FLAME_BURN, 0), "gear 5 burns after the ignition");
  int seen = 0;
  for (int ms = 0; ms < 2000; ms += 4) {
    racer_advance(&game, 4);
    seen |= 1 << racer_flame_frame(&game, 0).frame;
  }
  expect(seen == (1 << RACER_FLAME_BURN_FRAMES) - 1 &&
    racer_flame_frame(&game, 0).phase == RACER_FLAME_BURN, "gear 5 keeps every burn frame looping");
  expect(racer_flame_frame(&game, 1).frame != racer_flame_frame(&game, 0).frame,
    "the two exhausts burn out of step");
  racer_press_shift(&game, RACER_KEY_DOWN, 0);
  racer_advance(&game, 4);
  expect(flame_is(&game, RACER_FLAME_CUT, 0), "a downshift from gear 5 cuts the flames");
  racer_advance(&game, RACER_FLAME_CUT_MS + 8);
  expect(flame_is(&game, RACER_FLAME_OFF, 0), "the cut ends with the flames off");
}

static void test_racer_engine_sound(void) {
  struct racer_game game;
  open_road(&game);
  set_gear(&game, 2);
  const struct racer_engine steady = racer_engine_sound(&game);
  expect(steady.load == RACER_ENGINE_CRUISE_LOAD && steady.squeal == 0,
    "a steady gear cruises with no squeal");
  racer_press_shift(&game, RACER_KEY_UP, 0);
  racer_advance(&game, 4);
  const struct racer_engine dropped = racer_engine_sound(&game);
  expect(dropped.rev < steady.rev && dropped.load == RACER_ENGINE_PULL_LOAD,
    "the note drops at an upshift and the engine pulls");
  settle_ms(&game, 2000);
  const struct racer_engine climbed = racer_engine_sound(&game);
  expect(climbed.rev > steady.rev, "the note climbs through the new gear above the old one");
  racer_press_shift(&game, RACER_KEY_DOWN, 0);
  racer_press_shift(&game, RACER_KEY_DOWN, 0);
  racer_advance(&game, 20);
  const struct racer_engine braking = racer_engine_sound(&game);
  expect(braking.squeal > RACER_SQUEAL_HELD && braking.load == RACER_ENGINE_BRAKE_LOAD,
    "a downshift squeals the tyres");
  settle_ms(&game, 2000);
  expect(racer_engine_sound(&game).squeal == 0, "the squeal stops in the lower gear");
  add_racer_item(&game, RACER_BLUE_CAR, 1, 10);
  race_until(&game, RACER_LIFE_LOST, 2000);
  expect(racer_engine_sound(&game).rev == RACER_ENGINE_IDLE_REV,
    "a crash drops the engine to idle");
  game.over = 1;
  expect(racer_engine_sound(&game).rev == 0, "game over turns the engine off");
}

static void test_racer_gear_bend(void) {
  struct racer_game game;
  enter_bend(&game, 1, 3);
  expect(racer_engine_sound(&game).squeal == 0, "gear 3 is quiet in a bend");
  enter_bend(&game, 1, 5);
  const float squeal = racer_engine_sound(&game).squeal;
  expect(squeal > 0 && squeal < RACER_SQUEAL_WARNING && !racer_tyres_smoking(&game),
    "a fast bend squeals lightly on Normal, with no warning smoke");
}

static void give_shield_line(struct racer_game *game, int lane, float ahead) {
  add_chip_line(game, lane, lane, 3, 3, ahead);
  game->items[0].prize = RACER_SHIELD_PRIZE;
  game->items[0].prize_chip = 1;
}

static void test_racer_shield_pickup(void) {
  struct racer_game game;
  open_road(&game);
  give_shield_line(&game, 1, 10);
  unsigned events = race_until(&game, RACER_SHIELD_TAKEN, 2000);
  race_until(&game, RACER_LINE_DONE, 2000);
  expect(events & RACER_SHIELD_TAKEN && game.shields == 1 && game.chips == 3,
    "the middle of a shield line gives a shield and counts as its chip");
  open_road(&game);
  game.shields = RACER_MOST_SHIELDS;
  give_shield_line(&game, 1, 10);
  const int before = game.distance;
  race_until(&game, RACER_LINE_DONE, 2000);
  expect(game.shields == RACER_MOST_SHIELDS && game.distance - before >= 3 * RACER_CHIP_POINTS +
    RACER_LINE_BONUS + RACER_CAP_POINTS, "a shield taken at 3 scores 500 m instead");
  struct racer_game drive;
  racer_start(&drive, 7);
  float first_at = 0;
  int middle = 0;
  int shields_seen = 0;
  float last_at = 0;
  while (drive.travelled < 9000 && !drive.over) {
    keep_gear(&drive, 3);
    const int due = racer_steer_due(&drive);
    if (due) racer_steer(&drive, due);
    racer_advance(&drive, FRAME_MS);
    for (int i = 0; i < RACER_ITEMS; i++) {
      const struct racer_item *item = &drive.items[i];
      const float at = drive.travelled + item->ahead;
      if (item->prize != RACER_SHIELD_PRIZE || at <= last_at + 1) continue;
      first_at = first_at ? first_at : at;
      middle = item->prize_chip == item->count / 2;
      last_at = at;
      shields_seen++;
    }
  }
  expect(first_at >= RACER_FIRST_SHIELD_METRES && first_at < RACER_FIRST_SHIELD_METRES + 600,
    "the first shield line comes at about 1,500 m");
  expect(middle && shields_seen >= 3, "shields sit in the middle of a chip line, every few km");
}

static void test_racer_shield_crashes(void) {
  struct racer_game game;
  open_road(&game);
  set_gear(&game, 4);
  game.shields = 1;
  add_racer_item(&game, RACER_BLUE_CAR, 1, 20);
  unsigned events = race_until(&game, RACER_SHIELD_BREAK | RACER_LIFE_LOST, 3000);
  int cars = 0;
  for (int i = 0; i < RACER_ITEMS; i++) cars += racer_is_car(&game.items[i]);
  expect(events & RACER_SHIELD_BREAK && !(events & (RACER_LIFE_LOST | RACER_CRASH)) &&
    game.lives == RACER_START_LIVES && game.shields == 0, "a shield takes a car crash");
  expect(!cars && game.burst.kind == RACER_CAR_BURST && game.gear == 4 &&
    game.x == racer_lane_x(1) && game.blink_ms > 0,
    "the car that was hit bursts; lane, gear and speed stay and the car blinks");
  open_road(&game);
  game.shields = 1;
  add_hazard(&game, RACER_LOG, 1, 10, 2);
  events = race_until(&game, RACER_SHIELD_BREAK | RACER_LIFE_LOST, 2000);
  expect(events & RACER_SHIELD_BREAK && !game.hazards[0].kind &&
    game.burst.kind == RACER_LOG_BURST, "a shield takes a log, which bursts");
  open_road(&game);
  game.shields = 1;
  add_hazard(&game, RACER_ROAD_WORKS, 1, 10, 40);
  events = race_until(&game, RACER_SHIELD_BREAK | RACER_LIFE_LOST, 2000);
  expect(events & RACER_SHIELD_BREAK && !game.hazards[0].kind,
    "a shield takes road works, which burst");
  open_road(&game);
  game.shields = 2;
  game.x = RACER_CRASH_EDGE + 0.01f;
  game.target = game.x;
  add_racer_item(&game, RACER_BLUE_CAR, 2, 1);
  game.items[0].x = game.x;
  events = racer_advance(&game, 4);
  expect(events & RACER_SHIELD_BREAK && game.shields == 1 && game.x == RACER_CRASH_EDGE &&
    !(events & RACER_LIFE_LOST), "far off the road a shield pushes the car back; one hit, one shield");
  open_road(&game);
  game.shields = 1;
  add_hazard(&game, RACER_SAND, 1, 2, 20);
  racer_advance(&game, 500);
  expect(game.shields == 1, "sand does not use a shield");
}

static void add_jump_in(struct racer_game *game, int slot, unsigned ramps, int gap, float ahead) {
  struct racer_jump *jump = &game->jumps[slot];
  memset(jump, 0, sizeof *jump);
  jump->ahead = ahead;
  jump->flight = RACER_AIR_SECONDS * racer_cruise_speed(game);
  jump->ramps = (uint8_t)ramps;
  jump->gap = (uint8_t)gap;
}

static void test_racer_shield_gaps(void) {
  struct racer_game game;
  open_road(&game);
  game.shields = 1;
  add_jump_in(&game, 0, 1u << 0, 1, 10);
  unsigned events = race_until(&game, RACER_SHIELD_BREAK, 2000);
  expect(events & RACER_SHIELD_BREAK && game.air && game.carried && racer_lift(&game) < 0.15f,
    "a shield breaks at the gap edge and lifts the car from the road");
  const float far_side = game.jumps[0].ahead + game.jumps[0].flight;
  add_jump_in(&game, 1, 1u << 0, 1, far_side + 8);
  events = race_until(&game, RACER_TOUCH_DOWN, 2000);
  expect(events & RACER_TOUCH_DOWN && !(events & RACER_LIFE_LOST) && game.lives ==
    RACER_START_LIVES, "the shield carries the car across the gap");
  events = race_until(&game, RACER_TOUCH_DOWN | RACER_LIFE_LOST, 2000);
  expect(events & RACER_TOUCH_DOWN && !(events & (RACER_LIFE_LOST | RACER_SHIELD_BREAK)),
    "a gap reached inside 1.5 s of the break is crossed with no shield left");
  while (game.carry_ms) racer_advance(&game, FRAME_MS);
  memset(game.jumps, 0, sizeof game.jumps);
  add_jump_in(&game, 0, 1u << 0, 1, 10);
  events = race_until(&game, RACER_LIFE_LOST, 2000);
  expect(events & RACER_FALL && game.lives == RACER_START_LIVES - 1,
    "after the 1.5 s a gap with no shield costs a life");
}

static void test_racer_life_pickup(void) {
  struct racer_game game;
  open_road(&game);
  add_jump(&game, 1u << 1, 0, 10);
  game.jumps[0].life = 1;
  unsigned events = race_until(&game, RACER_TOUCH_DOWN, 2000);
  expect(events & RACER_LIFE_TAKEN && game.lives == RACER_START_LIVES + 1 &&
    game.chips == RACER_AIR_CHIPS, "the middle chip over a bonus ramp gives a life");
  open_road(&game);
  game.lives = RACER_MOST_LIVES;
  add_jump(&game, 1u << 1, 0, 10);
  game.jumps[0].life = 1;
  const int before = game.distance;
  race_until(&game, RACER_TOUCH_DOWN, 2000);
  expect(game.lives == RACER_MOST_LIVES && game.distance - before >= RACER_CAP_POINTS,
    "a life taken at 5 scores 500 m instead");
  struct racer_game drive;
  racer_start(&drive, 7);
  float first_at = 0;
  int on_gap = 0;
  while (drive.travelled < 12000 && !drive.over) {
    keep_gear(&drive, 3);
    const int due = racer_steer_due(&drive);
    if (due) racer_steer(&drive, due);
    racer_advance(&drive, FRAME_MS);
    for (int i = 0; i < RACER_JUMPS; i++) {
      const struct racer_jump *jump = &drive.jumps[i];
      if (!jump->ramps || !jump->life) continue;
      first_at = first_at ? first_at : drive.travelled + jump->ahead;
      on_gap = on_gap || jump->gap;
    }
  }
  expect(first_at >= RACER_FIRST_LIFE_METRES && first_at < RACER_FIRST_LIFE_METRES + 2500 &&
    !on_gap, "the first life rides the first bonus ramp after 4,000 m, never a gap");
  racer_start(&drive, 7);
  int full_lives_saw = 0;
  while (drive.travelled < 12000 && !drive.over) {
    drive.lives = RACER_MOST_LIVES;
    keep_gear(&drive, 3);
    const int due = racer_steer_due(&drive);
    if (due) racer_steer(&drive, due);
    racer_advance(&drive, FRAME_MS);
    for (int i = 0; i < RACER_JUMPS; i++) full_lives_saw |= drive.jumps[i].life;
  }
  expect(!full_lives_saw, "no life is placed while the player has 5");
}

static void test_racer_late_life(void) {
  struct racer_game game;
  racer_start(&game, 7);
  set_gear(&game, 3);
  game.travelled = 20 * RACER_STAGE_METRES + 10;
  game.stage = 21;
  game.land = racer_land_of(21);
  game.light = racer_light_of(21);
  game.bend_start = 1e6f;
  game.life_due = 0;
  game.shield_due = 1e9f;
  memset(game.items, 0, sizeof game.items);
  memset(game.jumps, 0, sizeof game.jumps);
  int line_life = 0;
  int last_chip = 0;
  int crossing = 0;
  int jump_life = 0;
  for (int spent = 0; spent < 120000 && !line_life; spent += FRAME_MS) {
    game.lives = 3;
    game.blink_ms = RACER_BLINK_MS;
    game.carry_ms = RACER_BLINK_MS;
    racer_advance(&game, FRAME_MS);
    for (int i = 0; i < RACER_JUMPS; i++) jump_life |= game.jumps[i].life;
    for (int i = 0; i < RACER_ITEMS; i++) {
      const struct racer_item *item = &game.items[i];
      if (item->prize != RACER_LIFE_PRIZE) continue;
      line_life = 1;
      last_chip = item->prize_chip == item->count - 1;
      crossing = item->turn < item->count;
    }
  }
  expect(line_life && last_chip && crossing && !jump_life,
    "from stage 21 the life ends a chip line that crosses lanes");
}

static int racer_road_busy(const struct racer_game *game, float seconds) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    const int near = item->ahead > -RACER_HIT_BEHIND &&
      racer_arrival(game, item->ahead, 0) < seconds;
    if (racer_is_car(item) && near) return 1;
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    const int near = hazard->ahead + hazard->length > -RACER_HIT_BEHIND &&
      racer_arrival(game, hazard->ahead, 1) < seconds;
    if (hazard->kind && near) return 1;
  }
  return 0;
}

static void shift_toward(struct racer_game *game, int wanted) {
  const int key = game->gear < wanted ? RACER_KEY_UP : game->gear > wanted ? RACER_KEY_DOWN
    : RACER_KEY_NONE;
  const int same_way = racer_shifting(game) && (key == RACER_KEY_DOWN) == racer_braking(game);
  if (key && !same_way) racer_press_shift(game, key, 0);
}

static int racer_gear_drive(uint32_t seed, int gear, float busy_seconds, int metres,
  int *top_share) {
  struct racer_game game;
  racer_start(&game, seed);
  set_gear(&game, gear);
  unsigned events = 0;
  long frames = 0;
  long top = 0;
  while (game.travelled < metres && !game.over) {
    const int due = racer_steer_due(&game);
    if (due) racer_steer(&game, due);
    if (busy_seconds <= 0) keep_gear(&game, gear);
    else shift_toward(&game, racer_road_busy(&game, busy_seconds) ? 3 : RACER_GEARS);
    events |= racer_advance(&game, FRAME_MS);
    frames++;
    top += game.gear == RACER_GEARS;
  }
  *top_share += (int)(top * 100 / frames);
  return !(events & (RACER_LIFE_LOST | RACER_OFFROAD | RACER_SHIELD_BREAK));
}

static void test_racer_fair_gears(void) {
  const int tour_metres = RACER_TOUR_STAGES * RACER_STAGE_METRES;
  int held[RACER_GEARS + 1] = {0};
  int unused = 0;
  int open_road_top = 0;
  int open_top_share = 0;
  for (uint32_t seed = 1; seed <= RACER_SEEDS; seed++) {
    for (int gear = 1; gear <= RACER_GEARS; gear++) {
      held[gear] += racer_gear_drive(seed, gear, 0, tour_metres, &unused);
    }
    open_road_top += racer_gear_drive(seed, 3, RACER_BUSY_SECONDS, RACER_DRIVE_METRES,
      &open_top_share);
  }
  for (int gear = 4; gear <= RACER_GEARS; gear++) {
    printf("racer: holding gear %d, %d of %d drives survive tour 1\n", gear, held[gear],
      RACER_SEEDS);
  }
  printf("racer: gear 5 on open road only, %d of %d drives survive 30 km, in gear 5 %d%%\n",
    open_road_top, RACER_SEEDS, open_top_share / RACER_SEEDS);
  expect(held[1] == RACER_SEEDS && held[2] == RACER_SEEDS && held[3] == RACER_SEEDS,
    "the steering test player survives tour 1 holding gear 1, 2 or 3");
  expect(open_road_top == RACER_SEEDS,
    "the steering test player survives 30 km in gear 5 on open road, gear 3 near traffic");
}

static void test_racer_levels(void) {
  const char *names[] = {"Easy", "Normal", "Hard"};
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    game_difficulty_set(level);
    int clean[RACER_GEARS + 1] = {0};
    int unused = 0;
    int late_stages = 0;
    double score = 0;
    int pushes = 0;
    for (uint32_t seed = 1; seed <= RACER_SEEDS; seed++) {
      for (int gear = 3; gear <= RACER_GEARS; gear++) {
        clean[gear] += racer_gear_drive(seed, gear, 0, RACER_TOUR_STAGES * RACER_STAGE_METRES,
          &unused);
      }
      late_stages += late_player_stage(seed, 0);
      struct racer_game game;
      racer_start(&game, seed);
      while (game.travelled < RACER_TOUR_STAGES * RACER_STAGE_METRES && !game.over) {
        keep_gear(&game, 3);
        const int due = racer_steer_due(&game);
        if (due) racer_steer(&game, due);
        racer_advance(&game, FRAME_MS);
      }
      score += game.distance;
      racer_start(&game, seed);
      while (game.travelled < RACER_TOUR_STAGES * RACER_STAGE_METRES) {
        keep_gear(&game, RACER_GEARS);
        game.blink_ms = 0;
        game.lives = RACER_START_LIVES;
        const int due = game.slip_ms ? 0 : racer_steer_due(&game);
        if (due) racer_steer(&game, due);
        pushes += (racer_advance(&game, FRAME_MS) & RACER_PUSHED) != 0;
      }
    }
    printf("racer: %s, tour 1 clean in gear 3 %d, gear 4 %d, gear 5 %d of %d, "
      "late player reaches stage %.1f, mean tour 1 score %.0f, "
      "pushes in a tour in gear 5 with no answer %.1f\n", names[level], clean[3],
      clean[4], clean[5], RACER_SEEDS, (double)late_stages / RACER_SEEDS, score / RACER_SEEDS,
      (double)pushes / RACER_SEEDS);
    expect(clean[3] == RACER_SEEDS,
      "the steering test player drives tour 1 clean in gear 3 on every level");
    expect(level == GAME_DIFFICULTY_HARD ? pushes > RACER_SEEDS : !pushes,
      "only Hard pushes the car out of its lane");
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static void test_racer_projection(void) {
  struct racer_game game;
  open_road(&game);
  struct racer_item near = {0};
  near.x = racer_lane_x(1);
  near.kind = RACER_BLUE_CAR;
  near.lane = near.to_lane = 1;
  struct racer_item far = near;
  far.ahead = (RACER_FAR_DEPTH - 1) * RACER_DEPTH_METRES - 1;
  struct racer_item beyond = near;
  beyond.ahead = RACER_FAR_DEPTH * RACER_DEPTH_METRES;
  beyond.kind = RACER_CHIP;
  struct racer_spot near_spot;
  struct racer_spot far_spot;
  struct racer_spot unused;
  const int near_shown = racer_project(&game, &near, &near_spot);
  expect(near_shown && near_spot.bottom == RACER_HEIGHT && near_spot.x == RACER_WIDTH / 2 &&
    near_spot.scale == 1.0f, "a car at the player sits at the bottom");
  const int far_shown = racer_project(&game, &far, &far_spot);
  expect(far_shown && far_spot.bottom > RACER_HORIZON && far_spot.bottom < near_spot.bottom &&
    far_spot.scale < 0.1f, "a far car sits near the horizon");
  expect(!racer_project(&game, &beyond, &unused), "items past the far depth are not drawn");
  game.curve = 0.01f;
  const int bent = racer_road_offset(&game, 10) > racer_road_offset(&game, 2);
  expect(bent && racer_road_offset(&game, 1) == 0, "a right bend moves the far road right");
}

static int teal_or_blue(uint32_t colour) {
  const float red = (float)(colour >> 16 & 0xff) / 255.0f;
  const float green = (float)(colour >> 8 & 0xff) / 255.0f;
  const float blue = (float)(colour & 0xff) / 255.0f;
  const float most = fmaxf(red, fmaxf(green, blue));
  const float spread = most - fminf(red, fminf(green, blue));
  if (spread < 0.25f * most) return 0;
  const float hue = most == red ? fmodf((green - blue) / spread + 6.0f, 6.0f)
    : most == green ? (blue - red) / spread + 2.0f : (red - green) / spread + 4.0f;
  return hue * 60.0f >= 150.0f && hue * 60.0f <= 250.0f;
}

static void line_at(struct snake_game *game, int x, int y, enum snake_direction heading) {
  const int back_x = heading == SNAKE_RIGHT ? -1 : heading == SNAKE_LEFT ? 1 : 0;
  const int back_y = heading == SNAKE_DOWN ? -1 : heading == SNAKE_UP ? 1 : 0;
  for (int i = 0; i < 3; i++) {
    game->body[i] = snake_wrapped((struct snake_cell){(int8_t)(x + back_x * i),
      (int8_t)(y + back_y * i)});
  }
  game->length = 3;
  game->growth = 0;
  game->heading = heading;
  game->turn_count = 0;
  game->wait_ms = 0;
  game->food = (struct snake_cell){(int8_t)(SNAKE_COLUMNS / 2), (int8_t)(SNAKE_ROWS / 2)};
}

static void feed_ahead(struct snake_game *game) {
  const struct snake_cell head = game->body[0];
  const int across = game->heading == SNAKE_RIGHT ? 1 : game->heading == SNAKE_LEFT ? -1 : 0;
  const int down = game->heading == SNAKE_DOWN ? 1 : game->heading == SNAKE_UP ? -1 : 0;
  game->food = snake_wrapped((struct snake_cell){(int8_t)(head.x + across),
    (int8_t)(head.y + down)});
}

static unsigned eat_into_level(struct snake_game *game, int level) {
  game->foods_eaten = level - 2;
  line_at(game, 5, 6, SNAKE_RIGHT);
  feed_ahead(game);
  snake_step(game);
  return game->extras;
}

static void test_snake_wraps(void) {
  struct snake_game game;
  snake_start(&game, 7);
  line_at(&game, SNAKE_COLUMNS - 1, 4, SNAKE_RIGHT);
  expect(snake_step(&game) == SNAKE_MOVED && (game.extras & SNAKE_CROSSED),
    "an open right edge wraps the head");
  expect(game.body[0].x == 0 && game.body[0].y == 4, "the head comes out on the far side");
  expect(game.body[1].x == SNAKE_COLUMNS - 1, "the body still spans the seam");
  line_at(&game, 3, 0, SNAKE_UP);
  expect(snake_step(&game) == SNAKE_MOVED && game.body[0].y == SNAKE_ROWS - 1 &&
    game.body[0].x == 3, "an open top edge wraps to the bottom row");
  line_at(&game, 10, 6, SNAKE_RIGHT);
  expect(snake_step(&game) == SNAKE_MOVED && !(game.extras & SNAKE_CROSSED),
    "a step inside the field is no crossing");
  line_at(&game, 0, 8, SNAKE_LEFT);
  game.body[3] = (struct snake_cell){SNAKE_COLUMNS - 1, 8};
  game.body[4] = (struct snake_cell){SNAKE_COLUMNS - 1, 9};
  game.length = 5;
  const int lives = game.lives;
  expect(snake_step(&game) == SNAKE_LIFE_LOST && game.lives == lives - 1,
    "a wrap onto the snake's own body costs a life");
  line_at(&game, SNAKE_COLUMNS - 1, 2, SNAKE_RIGHT);
  feed_ahead(&game);
  expect(game.food.x == 0 && snake_step(&game) == SNAKE_ATE, "a gem on the far side is eaten");
}

static void test_snake_fence_schedule(void) {
  for (int level = 1; level < SNAKE_FENCE_FIRST_LEVEL; level++) {
    expect(!snake_fence_run(level).sides, "no fence in levels 1 to 6");
  }
  const struct snake_fence_run first = snake_fence_run(SNAKE_FENCE_FIRST_LEVEL);
  expect(first.sides == SNAKE_SIDES_ACROSS && first.gems == 2 && !first.fence_gems,
    "level 7 goes live on the left and right for 2 gems");
  const struct snake_fence_run second = snake_fence_run(16);
  expect(second.sides == SNAKE_SIDES_UPRIGHT && second.gems == 3,
    "level 16 goes live on the top and bottom for 3 gems");
  const int quiet[] = {8, 12, 15, 17, 21, 23, 25, 27, 30, 51, 53, 100, 101};
  for (size_t i = 0; i < sizeof quiet / sizeof quiet[0]; i++) {
    expect(!snake_fence_run(quiet[i]).sides, "only trigger levels start a fence");
  }
  for (int level = 22; level <= 42; level += 10) {
    const struct snake_fence_run run = snake_fence_run(level);
    expect(run.sides == SNAKE_SIDES_ALL && run.gems == 4 && !run.fence_gems,
      "levels 22, 32 and 42 go live on every side for 4 gems");
  }
  for (int level = SNAKE_FENCE_GEM_LEVEL; level <= 92; level += 10) {
    const struct snake_fence_run run = snake_fence_run(level);
    expect(run.sides == SNAKE_SIDES_ALL && run.gems == 6 && run.fence_gems,
      "levels 52 to 92 run 6 gems with fence gems");
  }
  for (int level = 102; level <= 302; level += 10) {
    const struct snake_fence_run run = snake_fence_run(level);
    expect(run.sides == SNAKE_SIDES_ALL && run.gems == 8 && run.fence_gems,
      "level 102 and each 10 on run 8 gems with fence gems");
  }
}

static int ticks_in_warning(struct snake_game *game, int *steps) {
  int ticks = 0;
  *steps = 0;
  while (game->fence.warning_steps && *steps < SNAKE_CELLS) {
    line_at(game, 5, 6, SNAKE_RIGHT);
    snake_step(game);
    (*steps)++;
    ticks += (game->extras & SNAKE_FENCE_TICKED) != 0;
  }
  return ticks;
}

static void test_snake_fence_warning(void) {
  struct snake_game game;
  snake_start(&game, 7);
  const unsigned extras = eat_into_level(&game, SNAKE_FENCE_FIRST_LEVEL);
  expect((extras & SNAKE_FENCE_WARNED) && (extras & SNAKE_FENCE_TICKED),
    "the gem that starts level 7 starts the warning with a tick");
  expect(snake_fence_look(&game, SNAKE_SIDE_LEFT) == SNAKE_FENCE_WARNING &&
    snake_fence_look(&game, SNAKE_SIDE_RIGHT) == SNAKE_FENCE_WARNING &&
    snake_fence_look(&game, SNAKE_SIDE_TOP) == SNAKE_FENCE_OPEN,
    "the warning shows on the live sides");
  expect(!snake_fence_solid(&game), "every side still wraps during the warning");
  const int length = (SNAKE_FENCE_WARNING_MS + game.step_ms - 1) / game.step_ms;
  expect(game.fence.warning_steps == length, "the warning lasts 3 s in whole steps");
  int steps = 0;
  const int ticks = ticks_in_warning(&game, &steps);
  expect(ticks == SNAKE_FENCE_TICKS - 1 && steps == length,
    "two more ticks play about 1 s apart before the fence goes live");
  expect((game.extras & SNAKE_FENCE_ON) &&
    snake_fence_look(&game, SNAKE_SIDE_RIGHT) == SNAKE_FENCE_LIVE,
    "the border shows live when the warning ends");
  expect(!snake_fence_solid(&game),
    "the rules keep the edge open one step after the border goes live");
  game.step_ms = 100;
  snake_start(&game, 7);
  game.step_ms = 100;
  eat_into_level(&game, SNAKE_FENCE_FIRST_LEVEL);
  expect(game.fence.warning_steps == SNAKE_FENCE_WARNING_MS / 100 &&
    ticks_in_warning(&game, &steps) == SNAKE_FENCE_TICKS - 1,
    "the fastest step still ticks 3 times");
}

static void run_to_live(struct snake_game *game, int level) {
  eat_into_level(game, level);
  while (game->fence.warning_steps) {
    line_at(game, 5, 6, SNAKE_RIGHT);
    snake_step(game);
  }
}

static void test_snake_fence_seam(void) {
  struct snake_game game;
  snake_start(&game, 7);
  run_to_live(&game, SNAKE_FENCE_FIRST_LEVEL);
  line_at(&game, SNAKE_COLUMNS - 1, 3, SNAKE_RIGHT);
  expect(snake_step(&game) == SNAKE_MOVED && game.body[0].x == 0 && (game.extras & SNAKE_CROSSED),
    "a head that crosses on the step the border turns live is safe");
  expect(snake_fence_solid(&game) == SNAKE_SIDES_ACROSS, "from the next step the sides are live");
  const int length = game.length;
  expect(snake_step(&game) == SNAKE_MOVED && game.body[0].x == 1 && game.length == length,
    "a body across the seam finishes its crossing");
  expect(snake_step(&game) == SNAKE_MOVED && game.body[2].x == 0,
    "the tail follows over the live seam");
  game.bumpers = 0;
  const int lives = game.lives;
  line_at(&game, SNAKE_COLUMNS - 1, 3, SNAKE_RIGHT);
  expect(snake_step(&game) == SNAKE_LIFE_LOST && (game.extras & SNAKE_ZAPPED) &&
    game.lives == lives - 1, "a live fence with no bumper costs a life and zaps");
  expect(snake_fence_solid(&game) == SNAKE_SIDES_ACROSS && !game.fence.warning_steps,
    "the fence stays live after a lost life, with no new warning");
  line_at(&game, 4, 0, SNAKE_UP);
  expect(snake_step(&game) == SNAKE_MOVED && game.body[0].y == SNAKE_ROWS - 1,
    "the open top still wraps while the left and right are live");
  game.bumpers = SNAKE_START_BUMPERS;
  line_at(&game, SNAKE_COLUMNS - 1, 5, SNAKE_RIGHT);
  enum snake_direction toward;
  expect(snake_bump_ahead(&game, &toward) && toward == SNAKE_RIGHT,
    "a live side shows a bump ahead");
  line_at(&game, 6, 0, SNAKE_UP);
  expect(!snake_bump_ahead(&game, &toward), "an open side shows no bump ahead");
  line_at(&game, SNAKE_COLUMNS - 1, 5, SNAKE_RIGHT);
  snake_turn(&game, SNAKE_UP);
  expect(snake_step(&game) == SNAKE_MOVED && !(game.extras & SNAKE_BUMPED) && game.body[0].y == 4,
    "a queued turn applies before the fence test");
  line_at(&game, SNAKE_COLUMNS - 1, 0, SNAKE_RIGHT);
  game.body[1] = (struct snake_cell){SNAKE_COLUMNS - 1, 1};
  game.body[2] = (struct snake_cell){SNAKE_COLUMNS - 2, 1};
  game.heading = SNAKE_RIGHT;
  expect(snake_step(&game) == SNAKE_MOVED && (game.extras & SNAKE_BUMPED) &&
    game.heading == SNAKE_UP, "a bump in a top corner turns across the open top edge");
  snake_pass_time(&game, SNAKE_BUMP_MS + game.step_ms);
  expect(snake_step_due(&game) && snake_step(&game) == SNAKE_MOVED &&
    game.body[0].y == SNAKE_ROWS - 1, "the bumped snake wraps through the open top");
}

static void test_snake_fence_gems(void) {
  struct snake_game game;
  snake_start(&game, 7);
  eat_into_level(&game, SNAKE_FENCE_FIRST_LEVEL);
  const int gems = game.fence.gems_left;
  line_at(&game, 5, 6, SNAKE_RIGHT);
  feed_ahead(&game);
  expect(snake_step(&game) == SNAKE_ATE && game.fence.gems_left == gems,
    "gems eaten during the warning do not count");
  for (int seed = 1; seed <= 40; seed++) {
    snake_start(&game, (uint32_t)seed);
    eat_into_level(&game, SNAKE_FENCE_FIRST_LEVEL);
    const struct snake_cell food = game.food;
    expect(food.x > 0 && food.y > 0 && food.x < SNAKE_COLUMNS - 1 && food.y < SNAKE_ROWS - 1,
      "a gem placed during the warning is never in the outer ring");
  }
  snake_start(&game, 7);
  run_to_live(&game, SNAKE_FENCE_FIRST_LEVEL);
  line_at(&game, 5, 6, SNAKE_RIGHT);
  feed_ahead(&game);
  expect(snake_step(&game) == SNAKE_ATE && game.fence.gems_left == gems - 1,
    "a gem eaten while live counts down the run");
  const int bumpers = game.bumpers;
  line_at(&game, 5, 6, SNAKE_RIGHT);
  feed_ahead(&game);
  snake_step(&game);
  expect((game.extras & SNAKE_FENCE_OFF) && !game.fence.sides && game.fence.finished == 1,
    "the last gem of the run switches the fence off");
  expect(game.bumpers == bumpers + 1 && (game.extras & SNAKE_BUMPER_TAKEN),
    "a clean run gives one bumper");
  snake_start(&game, 7);
  run_to_live(&game, SNAKE_FENCE_FIRST_LEVEL);
  game.bumpers = 2;
  line_at(&game, SNAKE_COLUMNS - 2, 6, SNAKE_RIGHT);
  snake_step(&game);
  snake_step(&game);
  expect(game.extras & SNAKE_BUMPED, "the snake bumps the live fence");
  for (int i = 0; i < 2; i++) {
    line_at(&game, 5, 6, SNAKE_RIGHT);
    feed_ahead(&game);
    snake_step(&game);
  }
  expect((game.extras & SNAKE_FENCE_OFF) && game.bumpers == 1,
    "a run with a bumper used gives no bumper");
  snake_start(&game, 7);
  run_to_live(&game, SNAKE_FENCE_FIRST_LEVEL);
  game.bumpers = SNAKE_MOST_BUMPERS;
  for (int i = 0; i < 2; i++) {
    line_at(&game, 5, 6, SNAKE_RIGHT);
    feed_ahead(&game);
    snake_step(&game);
  }
  expect(game.bumpers == SNAKE_MOST_BUMPERS && !(game.extras & SNAKE_BUMPER_TAKEN),
    "a clean run gives nothing past the bumper limit");
}

static void test_snake_fence_gem_ring(void) {
  struct snake_game game;
  for (int seed = 1; seed <= 20; seed++) {
    snake_start(&game, (uint32_t)seed);
    run_to_live(&game, SNAKE_FENCE_GEM_LEVEL);
    line_at(&game, 5, 6, SNAKE_RIGHT);
    feed_ahead(&game);
    snake_step(&game);
    const struct snake_cell second = game.food;
    expect(second.x == 0 || second.y == 0 || second.x == SNAKE_COLUMNS - 1 ||
      second.y == SNAKE_ROWS - 1, "from level 52 the second gem of a run sits beside the fence");
    line_at(&game, 5, 6, SNAKE_RIGHT);
    feed_ahead(&game);
    snake_step(&game);
    expect(game.fence.gems_left == game.fence.gems - 2, "the run counts both gems");
  }
  snake_start(&game, 7);
  run_to_live(&game, 32);
  line_at(&game, 5, 6, SNAKE_RIGHT);
  feed_ahead(&game);
  int ring = 0;
  for (int seed = 1; seed <= 30; seed++) {
    struct snake_game copy = game;
    copy.random = (uint32_t)seed;
    snake_step(&copy);
    const struct snake_cell food = copy.food;
    ring += food.x == 0 || food.y == 0 || food.x == SNAKE_COLUMNS - 1 || food.y == SNAKE_ROWS - 1;
  }
  expect(ring < 30, "before level 52 a live run places gems in any free cell");
}

static void test_snake_fence_skips_and_jumps(void) {
  struct snake_game game;
  snake_start(&game, 7);
  run_to_live(&game, 22);
  game.fence.gems_left = 99;
  const unsigned extras = eat_into_level(&game, 32);
  expect(!(extras & SNAKE_FENCE_WARNED) && game.fence.gems_left == 98,
    "a trigger level reached during a live run is skipped");
  snake_jump_to_level(&game, 40);
  expect(!game.fence.sides && !game.fence.warning_steps && !game.fence.gems_left,
    "a level jump opens every side and clears the counts");
  expect(snake_fence_met(&game), "a jump past level 7 shows the bumpers");
  snake_start(&game, 7);
  expect(!snake_fence_met(&game), "the bumpers stay hidden before the first fence");
  eat_into_level(&game, SNAKE_FENCE_FIRST_LEVEL);
  expect(snake_fence_met(&game), "the first warning shows the bumpers");
}

static void test_snake_turn_crosses(void) {
  struct snake_game game;
  snake_start(&game, 7);
  line_at(&game, 6, 0, SNAKE_RIGHT);
  expect(snake_turn(&game, SNAKE_UP) && snake_turn_crosses(&game),
    "a turn into an open edge on the next step is a crossing");
  line_at(&game, 6, 3, SNAKE_RIGHT);
  expect(snake_turn(&game, SNAKE_UP) && !snake_turn_crosses(&game),
    "a turn inside the field is no crossing");
  line_at(&game, 6, 1, SNAKE_RIGHT);
  expect(snake_turn(&game, SNAKE_UP) && !snake_turn_crosses(&game) &&
    snake_turn(&game, SNAKE_LEFT) && !snake_turn_crosses(&game),
    "a second queued turn that stays inside is no crossing");
  line_at(&game, 6, 0, SNAKE_RIGHT);
  snake_turn(&game, SNAKE_DOWN);
  expect(snake_turn(&game, SNAKE_RIGHT) && !snake_turn_crosses(&game),
    "a second queued turn inside the field is no crossing");
  line_at(&game, SNAKE_COLUMNS - 1, 1, SNAKE_LEFT);
  snake_turn(&game, SNAKE_UP);
  expect(snake_turn(&game, SNAKE_RIGHT) && snake_turn_crosses(&game),
    "a second queued turn that wraps on its own step is a crossing");
  line_at(&game, 22, 0, SNAKE_UP);
  game.turn_count = 0;
  game.bump_ms = SNAKE_BUMP_MS;
  game.heading = SNAKE_UP;
  expect(snake_turn_crosses(&game), "a heading set during the bump hold that wraps is a crossing");
  game.bump_ms = 0;
  fence_every_side(&game);
  line_at(&game, 6, 0, SNAKE_RIGHT);
  expect(snake_turn(&game, SNAKE_UP) && !snake_turn_crosses(&game),
    "a turn into a live fence is no crossing");
}

static void test_snake_fence_display_follows_rules(void) {
  int checked = 0;
  for (int seed = 1; seed <= 12; seed++) {
    struct snake_game game;
    snake_start(&game, (uint32_t)seed);
    game.lives = SNAKE_MOST_LIVES;
    for (int step = 0; step < 4000 && !game.over; step++) {
      if (snake_level(&game) < 7) game.foods_eaten = 5;
      line_at(&game, (step * 7) % SNAKE_COLUMNS, (step * 3) % SNAKE_ROWS,
        (enum snake_direction)(step % 4));
      if (step % 3 == 0) feed_ahead(&game);
      const unsigned solid = snake_fence_solid(&game);
      for (unsigned side = SNAKE_SIDE_TOP; side <= SNAKE_SIDE_RIGHT; side <<= 1) {
        if (!(solid & side)) continue;
        checked++;
        expect(snake_fence_look(&game, side) == SNAKE_FENCE_LIVE,
          "the border never shows open or warning on a side the rules treat as solid");
      }
      game.bumpers = SNAKE_START_BUMPERS;
      snake_step(&game);
      game.bump_ms = 0;
      if (game.foods_eaten > 200) game.foods_eaten = 5;
    }
  }
  expect(checked > 0, "the display check meets live sides");
}

static void test_snake_fence_kinds_cycle(void) {
  struct snake_game game;
  snake_start(&game, 3);
  for (int finished = 0; finished < 7; finished++) {
    game.fence.finished = finished;
    expect(snake_fence_kind(&game) == (enum snake_fence_kind)(finished % SNAKE_FENCE_KINDS),
      "fence runs cycle electric, fire, stone");
  }
  expect(snake_fence_style(SNAKE_FENCE_ELECTRIC)->band_px <
    snake_fence_style(SNAKE_FENCE_FIRE)->band_px &&
    snake_fence_style(SNAKE_FENCE_FIRE)->band_px < snake_fence_style(SNAKE_FENCE_STONE)->band_px,
    "each fence type has its own thickness");
}

static int kill_frame_fits(struct snake_kill_part part) {
  static const int frames[] = {1, SNAKE_KILL_SHOCK_FRAMES, SNAKE_KILL_SOOT_FRAMES,
    SNAKE_KILL_FLAME_FRAMES, SNAKE_KILL_DUST_FRAMES, 1};
  return part.effect_frame >= 0 && part.effect_frame < frames[part.effect] &&
    part.ash_frame >= 0 && part.ash_frame < SNAKE_KILL_ASH_FRAMES &&
    part.rocks_reach >= 0.0f && part.rocks_reach <= 1.0f;
}

static void test_snake_kill_ends_in_time(void) {
  for (int kind = 0; kind < SNAKE_FENCE_KINDS; kind++) {
    for (int length = 1; length <= SNAKE_CELLS; length += 7) {
      int fits = 1;
      int shown = 0;
      int changed = 0;
      for (int ms = 0; ms < SNAKE_KILL_MS; ms += 10) {
        for (int i = 0; i < length; i++) {
          const struct snake_kill_part part = snake_kill_part((enum snake_fence_kind)kind, ms, i,
            length);
          fits &= kill_frame_fits(part);
          shown |= part.effect != SNAKE_EFFECT_NONE;
          changed |= part.skin != SNAKE_SKIN_NORMAL;
        }
      }
      expect(fits, "every kill frame index is in range");
      expect(shown && changed, "every kill shows an effect and changes the body");
      for (int i = 0; i < length; i++) {
        const struct snake_kill_part end = snake_kill_part((enum snake_fence_kind)kind,
          SNAKE_KILL_MS, i, length);
        expect(end.skin == SNAKE_SKIN_GONE && end.effect == SNAKE_EFFECT_NONE,
          "the kill clears the whole body by the respawn");
      }
    }
  }
}

static void test_snake_gem_colours(void) {
  struct snake_game game;
  snake_start(&game, 7);
  struct snake_gems gems;
  snake_gems_start(&gems, &game);
  expect(gems.food_gem == 0, "the first gem is gold");
  int previous = gems.food_gem;
  int repeats = 0;
  for (int i = 0; i < 12; i++) {
    game.food.x = (int8_t)((game.food.x + 3) % SNAKE_COLUMNS);
    snake_gems_follow(&gems, &game, 1);
    repeats += gems.food_gem == previous;
    previous = gems.food_gem;
  }
  expect(!repeats, "each new gem differs in colour from the one before");
  game.bonus_count = 5;
  for (int i = 0; i < game.bonus_count; i++) game.bonus[i] = (struct snake_cell){(int8_t)i, 0};
  snake_gems_follow(&gems, &game, 0);
  int used[SNAKE_GEM_COLOURS] = {0};
  used[gems.food_gem]++;
  for (int i = 0; i < game.bonus_count; i++) used[snake_gems_pellet(&gems, game.bonus[i])]++;
  int shared = 0;
  for (int gem = 0; gem < SNAKE_GEM_COLOURS; gem++) shared += used[gem] > 1;
  expect(!shared, "six gems on the board never share a colour");
  const int kept = snake_gems_pellet(&gems, game.bonus[4]);
  game.bonus[0] = game.bonus[--game.bonus_count];
  snake_gems_follow(&gems, &game, 0);
  expect(snake_gems_pellet(&gems, game.bonus[0]) == kept, "a pellet keeps its colour");
  game.bonus[game.bonus_count++] = (struct snake_cell){9, 9};
  game.food.x = (int8_t)((game.food.x + 3) % SNAKE_COLUMNS);
  snake_gems_follow(&gems, &game, 1);
  int crowd[SNAKE_GEM_COLOURS] = {0};
  crowd[gems.food_gem]++;
  for (int i = 0; i < game.bonus_count; i++) crowd[snake_gems_pellet(&gems, game.bonus[i])]++;
  int crowded = 0;
  for (int gem = 0; gem < SNAKE_GEM_COLOURS; gem++) crowded += crowd[gem] > 1;
  expect(!crowded, "a new gem beside 5 pellets takes the one free colour");
  for (int gem = 0; gem < SNAKE_GEM_COLOURS; gem++) {
    expect(!teal_or_blue(snake_gem_colours[gem]), "no gem is teal or blue");
  }
}

struct opponent_record {
  int decisions;
  int mistakes;
  int plays;
};

static struct opponent_record snake_rivals_at(enum game_difficulty level) {
  struct opponent_record record = {0};
  game_difficulty_set(level);
  for (uint32_t seed = 1; seed <= 40; seed++) {
    struct snake_game game;
    snake_start(&game, seed);
    game.foods_eaten = 60;
    for (int step = 0; step < 400 && !game.over; step++) {
      snake_rival_step(&game);
      record.decisions += game.rivals[0].state == SNAKE_RIVAL_ACTIVE;
      record.decisions += game.rivals[1].state == SNAKE_RIVAL_ACTIVE;
      record.plays += (game.extras & SNAKE_RIVAL_ATE) != 0;
    }
    record.mistakes += game.rival_slips;
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  return record;
}

struct rival_play {
  int games_ms;
  int lives;
  int steps;
  int early;
  int crossings;
  int gems;
  int into_player;
  int into_itself;
};

static void steer_to_gem(struct snake_game *game) {
  int best = -1;
  int best_score = 0;
  for (int way = 0; way < 4; way++) {
    struct snake_game tried = *game;
    if (way != (int)game->heading && !snake_turn(&tried, (enum snake_direction)way)) continue;
    const enum snake_event event = snake_step(&tried);
    if (event == SNAKE_LIFE_LOST || event == SNAKE_CRASHED) continue;
    const int across = abs(tried.body[0].x - game->food.x);
    const int down = abs(tried.body[0].y - game->food.y);
    const int score = (across < SNAKE_COLUMNS - across ? across : SNAKE_COLUMNS - across) +
      (down < SNAKE_ROWS - down ? down : SNAKE_ROWS - down);
    if (best >= 0 && score >= best_score) continue;
    best = way;
    best_score = score;
  }
  if (best >= 0) snake_turn(game, (enum snake_direction)best);
}

static struct snake_cell cell_ahead(struct snake_cell cell, enum snake_direction way) {
  cell.x = (int8_t)(cell.x + (way == SNAKE_RIGHT) - (way == SNAKE_LEFT));
  cell.y = (int8_t)(cell.y + (way == SNAKE_DOWN) - (way == SNAKE_UP));
  return snake_wrapped(cell);
}

static void count_rival_step(struct rival_play *play, const struct snake_game *before,
  const struct snake_game *game, int index, int *life) {
  const struct snake_rival *was = &before->rivals[index];
  const struct snake_rival *rival = &game->rivals[index];
  if (was->state != SNAKE_RIVAL_ACTIVE) {
    *life = 0;
    return;
  }
  play->steps++;
  ++*life;
  if (rival->state == SNAKE_RIVAL_ACTIVE) {
    play->crossings += abs(rival->body[0].x - was->body[0].x) > 1 ||
      abs(rival->body[0].y - was->body[0].y) > 1;
    return;
  }
  play->lives++;
  play->early += *life < 8;
  const struct snake_cell hit = cell_ahead(was->body[0], rival->heading);
  play->into_player += snake_occupied(before, hit);
  for (int i = 0; i < was->length; i++) {
    play->into_itself += was->body[i].x == hit.x && was->body[i].y == hit.y;
  }
}

static struct rival_play rival_play_at(enum game_difficulty level) {
  struct rival_play play = {0};
  game_difficulty_set(level);
  for (uint32_t seed = 1; seed <= RIVAL_PLAY_SEEDS; seed++) {
    struct snake_game game;
    int lives[SNAKE_RIVALS] = {0};
    snake_start(&game, seed * 7919u);
    while (snake_rivals_due(game.foods_eaten) < SNAKE_RIVALS) game.foods_eaten++;
    game.growth = RIVAL_PLAY_GROWTH;
    for (int spent = 0; spent < RIVAL_PLAY_MS && !game.over; spent += FRAME_MS) {
      snake_pass_time(&game, FRAME_MS);
      play.games_ms += FRAME_MS;
      while (snake_step_due(&game)) {
        steer_to_gem(&game);
        snake_step(&game);
      }
      while (snake_rival_step_due(&game)) {
        const struct snake_game before = game;
        snake_rival_step(&game);
        play.gems += (game.extras & SNAKE_RIVAL_ATE) != 0;
        for (int r = 0; r < SNAKE_RIVALS; r++) {
          count_rival_step(&play, &before, &game, r, &lives[r]);
        }
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  printf("snake rivals: %d moves in a life, %d lives, %d early, %d ends at the player, "
    "%d at themselves, %d crossings, %d gems, %d s\n", play.steps / (play.lives ? play.lives : 1),
    play.lives, play.early, play.into_player, play.into_itself, play.crossings, play.gems,
    play.games_ms / 1000);
  return play;
}

static int moves_in_a_life(struct rival_play play) {
  return play.steps / (play.lives ? play.lives : 1);
}

static void expect_steady_play(struct rival_play play) {
  expect(play.early * 30 <= play.lives, "a rival rarely ends in its first 8 moves");
  expect(play.crossings * 100 > play.steps, "rivals go through the edges all through a game");
  expect(play.gems * 60000.0 / play.games_ms > 6, "rivals still eat gems");
}

static void test_snake_rival_play_by_level(void) {
  const struct rival_play easy = rival_play_at(GAME_DIFFICULTY_EASY);
  const struct rival_play normal = rival_play_at(GAME_DIFFICULTY_NORMAL);
  const struct rival_play hard = rival_play_at(GAME_DIFFICULTY_HARD);
  const int easy_life = moves_in_a_life(easy);
  const int normal_life = moves_in_a_life(normal);
  const int hard_life = moves_in_a_life(hard);
  expect(easy_life >= 25 && easy_life <= 85, "an Easy rival lasts 25 to 85 moves");
  expect(normal_life >= 85 && normal_life <= 200, "a Normal rival lasts 85 to 200 moves");
  expect(hard_life >= 200 && hard_life <= 390, "a Hard rival lasts 200 to 390 moves");
  expect(easy.into_player * 1000 > 5 * easy.steps, "Easy rivals often run into the snake");
  expect(normal.into_player * 1000 > 2 * normal.steps,
    "Normal rivals run into the snake more than twice in 1000 moves");
  expect(hard.into_player * 1000 > hard.steps && hard.into_player * 1000 < 4 * hard.steps,
    "Hard rivals run into the snake at times");
  expect(easy.into_itself * 1000 > easy.steps && normal.into_itself * 2000 > normal.steps &&
    hard.into_itself > 0, "rivals at every level run into themselves at times");
  expect_steady_play(easy);
  expect_steady_play(normal);
  expect_steady_play(hard);
  expect(normal.gems * 60000.0 / normal.games_ms < 26, "Normal rivals leave gems for the player");
}

static void follow_ball(struct tennis_game *game) {
  float nearest = TENNIS_WIDTH;
  for (int i = 0; i < game->ball_count; i++) {
    const struct tennis_ball *ball = &game->balls[i];
    if (ball->speed_x >= 0 || !tennis_ball_in_play(ball) || ball->x >= nearest) continue;
    nearest = ball->x;
    game->player_target = fminf(fmaxf(ball->y - TENNIS_PADDLE_HEIGHT / 2 + 8, 0), tennis_travel());
  }
}

static struct opponent_record tennis_computer_at(enum game_difficulty level) {
  struct opponent_record record = {0};
  game_difficulty_set(level);
  struct tennis_game game;
  tennis_start(&game);
  for (int ms = 0; ms < 600000; ms += 10) {
    follow_ball(&game);
    const enum tennis_event event = tennis_advance(&game, 10);
    if (event == TENNIS_HIT && game.last_hit == TENNIS_COMPUTER) record.plays++;
    if (game.over) tennis_next_match(&game);
  }
  record.mistakes = game.misreads;
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  return record;
}

static void test_opponent_mistakes(void) {
  const struct opponent_record easy = snake_rivals_at(GAME_DIFFICULTY_EASY);
  const struct opponent_record normal = snake_rivals_at(GAME_DIFFICULTY_NORMAL);
  const struct opponent_record hard = snake_rivals_at(GAME_DIFFICULTY_HARD);
  printf("snake rivals: mistakes per 1000 moves, easy %d, normal %d, hard %d; easy gems %d\n",
    easy.mistakes * 1000 / (easy.decisions ? easy.decisions : 1),
    normal.mistakes * 1000 / (normal.decisions ? normal.decisions : 1),
    hard.mistakes * 1000 / (hard.decisions ? hard.decisions : 1), easy.plays);
  expect(easy.mistakes * hard.decisions > 3 * hard.mistakes * easy.decisions,
    "an Easy rival makes over three times the mistakes of a Hard rival");
  expect(hard.mistakes > 0, "a Hard rival still makes some mistakes");
  expect(easy.plays > 20, "an Easy rival still eats gems");
  const struct opponent_record easy_tennis = tennis_computer_at(GAME_DIFFICULTY_EASY);
  const struct opponent_record normal_tennis = tennis_computer_at(GAME_DIFFICULTY_NORMAL);
  const struct opponent_record hard_tennis = tennis_computer_at(GAME_DIFFICULTY_HARD);
  printf("tennis computer: misreads %d, %d and %d; returns %d, %d and %d (easy, normal, hard)\n",
    easy_tennis.mistakes, normal_tennis.mistakes, hard_tennis.mistakes, easy_tennis.plays,
    normal_tennis.plays, hard_tennis.plays);
  expect(easy_tennis.mistakes * hard_tennis.plays > 3 * hard_tennis.mistakes * easy_tennis.plays,
    "the Easy computer misreads over three times as often as the Hard computer");
  expect(hard_tennis.mistakes > 0, "the Hard computer still misreads some balls");
  expect(easy_tennis.plays > 50, "the Easy computer still returns balls");
}

static int tennis_still_paddle_returns(float rest_y) {
  struct tennis_game game;
  tennis_start(&game);
  game.player_y = rest_y;
  game.player_target = rest_y;
  for (int ms = 0; ms < 6000; ms += 10) {
    const enum tennis_event event = tennis_advance(&game, 10);
    if (event == TENNIS_HIT && game.last_hit == TENNIS_PLAYER) return 1;
    if (event == TENNIS_POINT || event == TENNIS_WON) return 0;
  }
  return 0;
}

static void test_easy_tennis_serve(void) {
  game_difficulty_set(GAME_DIFFICULTY_EASY);
  int returned = 1;
  for (float rest_y = 0; rest_y <= tennis_travel(); rest_y += 20) {
    returned = returned && tennis_still_paddle_returns(rest_y);
  }
  expect(returned, "Easy tennis serves reach a paddle that does not move, wherever it rests");
  expect(tennis_match_balls(4) == 2, "Easy tennis plays at most two balls");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
}

static int runner_metres_after(int ms) {
  struct runner_game game;
  runner_start(&game, 7);
  game.running = 1;
  game.beam_ms = 0;
  for (int spent = 0; spent < ms && !game.over; spent += 20) runner_advance(&game, 20);
  return game.metres;
}

static int runner_metres_after_normal(int ms) {
  const enum game_difficulty chosen = game_difficulty();
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  const int metres = runner_metres_after(ms);
  game_difficulty_set(chosen);
  return metres;
}

static void test_difficulty_levels(void) {
  struct snake_game snake;
  game_difficulty_set(GAME_DIFFICULTY_EASY);
  snake_start(&snake, 1);
  expect(snake.step_ms == 300 && snake.lives == 5 && snake.bumpers == 5,
    "Easy snake steps every 300 ms, with 5 lives and 5 bumpers");
  expect(snake_rivals_due(20) == 0 && snake_rivals_due(21) == 1,
    "Easy snake rivals come from gem 21");
  game_difficulty_set(GAME_DIFFICULTY_HARD);
  snake_start(&snake, 1);
  expect(snake.step_ms == 170 && snake.lives == SNAKE_START_LIVES && snake_rivals_due(8) == 1,
    "Hard snake steps every 170 ms and rivals come from gem 8");
  struct bricks_game bricks;
  game_difficulty_set(GAME_DIFFICULTY_EASY);
  bricks_start(&bricks);
  expect(bricks.lives == 5 && bricks.paddle_width == 180.0f,
    "Easy bricks starts with 5 lives and a 180 paddle");
  struct racer_game racer;
  racer_start(&racer, 1);
  expect(racer.lives == 5 && racer_road_half() == 440.0f && racer_hit_width() < 0.5f,
    "Easy racer has 5 lives, a 440 road half width and a narrower hit");
  expect(runner_metres_after(1800) * 100 < runner_metres_after_normal(1800) * 90,
    "Easy runner covers less ground in the same time");
  expect(golf_par(0) == golf_hole_at(0)->par + 1 && !golf_keeps_aim(),
    "Easy golf adds 1 to par and aims every shot");
  expect(golf_cup_radius(17) == golf_cup_radius(0), "Easy golf keeps the first cup size");
  game_difficulty_set(GAME_DIFFICULTY_HARD);
  expect(golf_keeps_aim() && golf_par(0) == golf_hole_at(0)->par,
    "Hard golf never aims for the player");
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  racer_start(&racer, 1);
  expect(racer.lives == RACER_START_LIVES && racer_road_half() == 385.0f,
    "Normal racer keeps 3 lives and a 385 road half width");
}

static void test_free_play_snake(void) {
  struct snake_game game;
  snake_start(&game, 7);
  fence_every_side(&game);
  game.bumpers = 0;
  game.food = (struct snake_cell){0, 0};
  const int lives = game.lives;
  int lost = 0;
  for (int i = 0; i < SNAKE_COLUMNS * 20 && lost < lives + 1 && !game.over; i++) {
    if (snake_step(&game) == SNAKE_LIFE_LOST) {
      lost++;
      game.heading = SNAKE_RIGHT;
    }
  }
  expect(lost > lives && !game.over && game.lives == lives,
    "Free play snake crashes more often than it has lives and plays on");
  expect(lives == 5, "Free play snake starts with the Easy lives");
}

static void test_free_play_tennis(void) {
  struct tennis_game game;
  tennis_start(&game);
  enum tennis_event event = TENNIS_NOTHING;
  const int points = 2 * TENNIS_WINNING_SCORE;
  for (int point = 0; point < points; point++) event = win_point(&game);
  expect(event == TENNIS_POINT && !game.over && game.scores[TENNIS_PLAYER] == points,
    "Free play tennis counts on past 7 and the match never ends");
  expect(game.match == 1 && game.ball_count == 1, "Free play tennis keeps the first match's ball");
}

static void test_free_play_bricks(void) {
  struct bricks_game game;
  bricks_start(&game);
  const int lives = game.lives;
  game.paddle_target = 0;
  game.paddle_x = 0;
  for (int wait = 0; wait < 500 && !game.balls[0].live; wait++) bricks_advance(&game, FRAME_MS);
  for (int ball = 0; ball < lives + 2; ball++) {
    drop_ball(&game, 0);
    expect(bricks_advance(&game, 200) == BRICKS_LOST_BALL && !game.over,
      "Free play bricks loses a ball and plays on");
    bricks_advance(&game, game.away_ms);
  }
  expect(game.lives == lives, "Free play bricks keeps its lives");
}

static void test_free_play_runner(void) {
  struct runner_game game;
  open_course(&game);
  unsigned events = 0;
  for (int life = 0; life < RUNNER_MOST_LIVES + 2; life++) {
    game.respawn_ms = 0;
    game.blinking_ms = 0;
    add_runner_hazard(&game, (struct runner_hazard){RUNNER_X + 50, RUNNER_CHIP, RUNNER_STACK, 1,
      0});
    events |= run_until(&game, RUNNER_LIFE_LOST, 2000);
  }
  expect(!(events & RUNNER_GAME_OVER) && !game.over && game.lives == runner_start_lives(),
    "Free play runner never ends and keeps its lives");
  expect(runner_speed_at(30000) == runner_speed_at(800),
    "Free play runner stops speeding up at 800 m, with no zone gain");
}

static void test_free_play_racer(void) {
  struct racer_game game;
  open_road(&game);
  unsigned events = 0;
  for (int life = 0; life < RACER_MOST_LIVES + 2; life++) {
    game.blink_ms = 0;
    game.crash_ms = 0;
    add_racer_item(&game, RACER_BLUE_CAR, 1, 10);
    events |= race_until(&game, RACER_LIFE_LOST, 2000);
  }
  expect(!(events & RACER_GAME_OVER) && !game.over && game.lives == racer_start_lives(),
    "Free play racer never ends and keeps its lives");
  expect(racer_stage_speed(20) == racer_stage_speed(8),
    "Free play racer stops speeding up at stage 8");
}

static void test_free_play(void) {
  game_difficulty_set(GAME_DIFFICULTY_FREE_PLAY);
  expect(game_difficulty_easy() && game_difficulty_free_play() &&
    game_difficulty_pick(1.0f, 2.0f, 3.0f) == 1.0f, "Free play uses the Easy tuning");
  test_free_play_snake();
  test_free_play_tennis();
  test_free_play_bricks();
  test_free_play_runner();
  test_free_play_racer();
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  struct tennis_game tennis;
  tennis_start(&tennis);
  tennis.over = 1;
  tennis.winner = TENNIS_COMPUTER;
  expect(tennis_match_lost(&tennis), "a lost match counts as lost on every level");
  expect(racer_stage_speed(20) > racer_stage_speed(8), "Normal racer still speeds up after stage 8");
}

int main(void) {
  test_difficulty_levels();
  test_free_play();
  test_easy_tennis_serve();
  test_opponent_mistakes();
  test_snake_start();
  test_snake_gem_colours();
  test_snake_turns();
  test_snake_eats();
  test_snake_steps_match_frames();
  test_snake_start_wait();
  test_snake_crashes();
  test_snake_rival_arrival();
  test_snake_rival_pace();
  test_snake_rival_safe_moves();
  test_snake_rivals_seeded();
  test_snake_rival_eats();
  test_snake_rival_uses_edges();
  test_snake_rival_runs_into_the_player();
  test_snake_rival_play_by_level();
  test_snake_rival_collisions();
  test_snake_filled_counts_rivals();
  test_snake_lives();
  test_snake_respawn_safety();
  test_snake_bonus_lives();
  test_snake_bumper_turns_at_edge();
  test_snake_bumper_picks_side();
  test_snake_bumper_hold();
  test_snake_bumper_only_edges();
  test_snake_bumper_pickup();
  test_snake_wraps();
  test_snake_fence_schedule();
  test_snake_fence_warning();
  test_snake_fence_seam();
  test_snake_fence_gems();
  test_snake_fence_gem_ring();
  test_snake_fence_skips_and_jumps();
  test_snake_turn_crosses();
  test_snake_fence_display_follows_rules();
  test_snake_fence_kinds_cycle();
  test_snake_kill_ends_in_time();
  test_tennis_steps();
  test_tennis_step_glide();
  test_hold_tap();
  test_hold_crossing();
  test_hold_release_stops();
  test_hold_ends();
  test_hold_without_release();
  test_tennis_slice();
  test_tennis_slice_window();
  test_tennis_slice_through_wall();
  test_tennis_slice_fairness();
  test_tennis_smash_at_top_speed();
  test_tennis_smash_limit();
  test_tennis_computer_skill();
  test_tennis_computer_reacts_late();
  test_tennis_swing();
  test_tennis_swing_rest();
  test_tennis_hit_and_score();
  test_tennis_point_beat();
  test_tennis_matches();
  test_tennis_ball_scores_alone();
  test_tennis_computer_targets_soonest();
  test_tennis_serve_gaps();
  test_tennis_arc_rally();
  test_tennis_arc_power();
  test_tennis_arc_serve();
  test_tennis_arc_missed_ball();
  test_tennis_ball_sizes();
  test_tennis_arc_in_play();
  test_timing_whole_frames();
  test_bricks_levels();
  test_bricks_lost_ball_beat();
  test_bricks_lives();
  test_bricks_rounds();
  test_bricks_many_balls();
  test_bricks_gold_hits();
  test_bricks_four_ball_cost();
  test_runner_start();
  test_runner_beam_in();
  test_runner_beam_skip();
  test_runner_beam_curve();
  test_runner_respawn_beam();
  test_runner_press_order();
  test_runner_press_windows();
  test_runner_collisions();
  test_runner_speed_curve();
  test_runner_scoring();
  test_runner_whole_frames();
  test_runner_lives();
  test_runner_bonus_lives();
  test_runner_fair_course();
  test_runner_bait();
  test_runner_phrase_pairs();
  test_runner_ceiling();
  test_runner_respawn();
  test_runner_rope_let_go();
  test_runner_ledges();
  test_runner_rope();
  test_runner_springs_and_shield();
  test_runner_streak_and_best();
  test_runner_ending_pressure();
  test_runner_flyer_path();
  test_runner_flyer_touches();
  test_runner_new_flyer_paths();
  test_runner_new_flyers_fair();
  test_runner_portals();
  test_golf_power_wave();
  test_golf_power_level();
  test_golf_timing_whole_frames();
  test_golf_lane_edges();
  test_golf_walls();
  test_golf_friction();
  test_golf_cup();
  test_golf_stroke_cap();
  test_golf_progress_skip();
  test_golf_cup_stages();
  test_golf_aim_after_a_shot();
  test_golf_aim_behind_a_corner();
  test_golf_coins();
  test_golf_tunnels();
  test_golf_tunnel_aces();
  test_golf_tip_in();
  test_golf_no_ball_on_the_cup();
  test_golf_windmill();
  test_golf_slopes();
  test_golf_sand_sound();
  test_golf_water();
  test_golf_start_aim();
  test_golf_stars();
  test_golf_aim_path();
  test_golf_scripted_rounds();
  test_golf_levels();
  test_golf_straight_shots();
  test_golf_ok_only();
  test_golf_random_shots();
  test_golf_hole_data();
  test_golf_totals_and_best();
  test_racer_steering();
  test_racer_bends();
  test_racer_steering_in_bends();
  test_racer_push();
  test_racer_grass();
  test_racer_collisions();
  test_racer_start();
  test_racer_chips();
  test_racer_curve();
  test_racer_lands();
  test_racer_ramps();
  test_racer_hazards();
  test_racer_whole_frames();
  test_racer_air_steering_fair();
  test_racer_fair_traffic();
  test_racer_late_player();
  test_racer_random_drive();
  test_racer_gear_speeds();
  test_racer_gear_taps();
  test_racer_gear_presses();
  test_racer_gear_crash();
  test_racer_gear_score();
  test_racer_flame_frames();
  test_racer_engine_sound();
  test_racer_gear_bend();
  test_racer_shield_pickup();
  test_racer_shield_crashes();
  test_racer_shield_gaps();
  test_racer_life_pickup();
  test_racer_late_life();
  test_racer_fair_gears();
  test_racer_levels();
  test_racer_projection();
  if (failures) return 1;
  printf("games_rules_test passed\n");
  return 0;
}
