#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "game_art_pack_files.h"
#include "game_shared.h"
#include "ui_bricks_rules.h"
#include "ui_golf_match.h"
#include "ui_racer_rules.h"
#include "ui_runner_rules.h"
#include "ui_snake_rules.h"
#include "ui_tennis_look.h"

#define REFRESH_US 20000
#define START_WAIT_MS 3000
#define PLAY_REFRESHES 250
#define STALL_MS 1000
#define QUIT_WAIT_MS 1500
#define WIDE_WIDTH 1350
#define WIDE_HEIGHT 810
#define RACER_STEPS 50
#define TENNIS_STEPS 50
#define TENNIS_HOLD_REFRESHES 15
#define GOLF_STEPS 50
#define GOLF_HELD_STEPS 50
#define GOLF_TURN_STEPS 700
#define SNAKE_WIDTH 960
#define SNAKE_HEIGHT 520
#define TURN_REFRESHES 60
#define PLAIN_STEPS 30

static int failures;
static struct game_shared *shared;
static pid_t child;

static void check_start(const char *program, const char *path);
static void check_refresh_steps(void);
static void check_presses(void);
static void press_ok(void);
static void check_pause(void);
static void check_restart(void);
static void check_stall(void);
static void check_quit(void);
static void check_racer(const char *program, const char *path);
static void check_racer_steer(void);
static void check_racer_pause(void);
static void check_racer_quick_quit(const char *program, const char *path);
static void check_tennis(const char *program, const char *path);
static void check_tennis_hold(void);
static void check_tennis_swing(void);
static void check_tennis_next_stage(void);
static struct tennis_board_state tennis_state(void);
static void check_golf(const char *program, const char *path);
static void check_golf_timing(void);
static void check_golf_keys(void);
static struct golf_game golf_state(void);
static void check_golf_for_two(const char *program, const char *path);
static struct golf_match golf_match_state(void);
static void check_snake(const char *program, const char *path);
static void check_bricks(const char *program, const char *path);
static void check_bricks_hold(void);
static void check_bricks_next_stage(void);
static void check_plain_games(const char *program, const char *path);
static void start_game(const char *program, const char *path, const char *game, int width,
  int height, const char *art);
static void start_child(const char *program, const char *path, const char *game, const char *art);
static void send_key(uint32_t key);
static struct racer_game racer_state(void);
static int wait_for_exit(int limit_ms);
static int open_shared(const char *path);
static void send(enum game_command command);
static uint32_t refresh_once(uint32_t refresh, uint64_t *ready_us);
static int wait_for(volatile uint32_t *value, uint32_t wanted, int limit_ms);
static uint64_t now_us(void);
static void expect(int condition, const char *test, const char *what);

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: board-session-check <freetvbox-games> <shared file>\n");
    return 64;
  }
  check_start(argv[1], argv[2]);
  check_refresh_steps();
  check_presses();
  check_pause();
  check_restart();
  check_stall();
  check_quit();
  check_racer(argv[1], argv[2]);
  check_racer_quick_quit(argv[1], argv[2]);
  check_tennis(argv[1], argv[2]);
  check_golf(argv[1], argv[2]);
  check_golf_for_two(argv[1], argv[2]);
  check_snake(argv[1], argv[2]);
  check_bricks(argv[1], argv[2]);
  check_plain_games(argv[1], argv[2]);
  unlink(argv[2]);
  if (failures) {
    fprintf(stderr, "board_session_check: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("board_session_check: ok\n");
  return 0;
}

static void check_start(const char *program, const char *path) {
  const char *test = "start";
  expect(!open_shared(path), test, "the shared file opens");
  if (!shared) exit(1);
  start_child(program, path, "runner", NULL);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, START_WAIT_MS), test,
    "the child reaches the running state");
  expect(shared->board.frames == 1 && shared->board.front < GAME_BOARD_SLOTS, test,
    "the child publishes a first frame before any refresh");
}

static void check_refresh_steps(void) {
  const char *test = "refresh";
  const uint32_t frames_before = shared->board.frames;
  uint64_t longest_us = 0;
  uint64_t total_us = 0;
  uint32_t refresh = shared->board.refresh;
  for (int i = 0; i < PLAY_REFRESHES; i++) {
    uint64_t ready_us = 0;
    refresh = refresh_once(refresh, &ready_us);
    total_us += ready_us;
    if (ready_us > longest_us) longest_us = ready_us;
  }
  expect(shared->board.frames - frames_before == PLAY_REFRESHES, test,
    "the child publishes one frame for each refresh");
  expect(shared->board.frame_refresh == refresh, test, "the newest frame names its refresh");
  printf("BOARD SESSION READY_US_MEAN=%llu READY_US_MAX=%llu RENDER_US_LAST=%u\n",
    (unsigned long long)(total_us / PLAY_REFRESHES), (unsigned long long)longest_us,
    shared->board.render_us);
}

static void check_presses(void) {
  const char *test = "presses";
  uint32_t refresh = shared->board.refresh;
  uint32_t jumps = 0;
  const uint32_t events_before = shared->board.events_written;
  for (int i = 0; i < 100; i++) {
    if (i % 25 == 0) press_ok();
    refresh = refresh_once(refresh, NULL);
  }
  for (uint32_t at = events_before; at != shared->board.events_written; at++) {
    jumps += (shared->board.events[at % GAME_BOARD_EVENTS] & RUNNER_JUMP) != 0;
  }
  expect(jumps >= 1, test, "a press reaches the rules as a jump");
}

static void press_ok(void) {
  send_key(GAME_BOARD_KEY_OK);
}

static void check_pause(void) {
  const char *test = "pause";
  send(GAME_COMMAND_PAUSE);
  expect(!wait_for(&shared->state, GAME_STATE_PAUSED, 500), test, "the child pauses");
  const uint32_t frames = shared->board.frames;
  uint32_t refresh = shared->board.refresh;
  for (int i = 0; i < 10; i++) {
    shared->board.refresh = ++refresh;
    usleep(REFRESH_US);
  }
  expect(shared->board.frames == frames, test, "a paused child draws nothing");
  send(GAME_COMMAND_RUN);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, 500), test, "the child resumes");
  refresh_once(refresh, NULL);
  expect(shared->board.frames == frames + 1, test, "a resumed child steps once, not ten times");
}

static void check_restart(void) {
  const char *test = "restart";
  shared->board.best = 321;
  const uint32_t frames = shared->board.frames;
  send(GAME_COMMAND_RESTART);
  expect(!wait_for(&shared->board.frames, frames + 1, 500), test,
    "a restart publishes a fresh frame at once");
  struct runner_game game;
  memcpy(&game, shared->board.state, sizeof game);
  expect(game.best_metres == 321 && game.metres == 0, test,
    "a restart starts a new run with the best from freetvboxd");
}

static void check_stall(void) {
  const char *test = "stall";
  kill(child, SIGSTOP);
  const uint32_t frames = shared->board.frames;
  uint32_t refresh = shared->board.refresh;
  const uint64_t started = now_us();
  while (shared->board.frames == frames && now_us() - started < STALL_MS * 1000ULL) {
    shared->board.refresh = ++refresh;
    usleep(REFRESH_US);
  }
  expect(shared->board.frames == frames, test, "a stopped child publishes no frame for 1 s");
  kill(child, SIGCONT);
  refresh_once(refresh, NULL);
  expect(shared->board.frames != frames, test, "a continued child draws again");
}

static void check_quit(void) {
  const char *test = "quit";
  send(GAME_COMMAND_QUIT);
  int status = 0;
  pid_t done = 0;
  for (int waited = 0; waited < 1500 && !done; waited += 20) {
    done = waitpid(child, &status, WNOHANG);
    if (!done) usleep(20000);
  }
  expect(done == child && WIFEXITED(status) && WEXITSTATUS(status) == 0, test,
    "the child ends cleanly on quit");
  expect(shared->state == GAME_STATE_ENDED, test, "the child marks the game ended");
}

static void check_racer(const char *program, const char *path) {
  const char *test = "racer";
  expect(!open_shared(path), test, "the shared file opens again");
  if (!shared) exit(1);
  start_child(program, path, "racer", GAME_ART_PACK_HOST_DIRECTORY);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, START_WAIT_MS), test,
    "the Racer child with the art pack reaches the running state");
  const uint32_t frames = shared->board.frames;
  uint32_t refresh = shared->board.refresh;
  for (int i = 0; i < RACER_STEPS; i++) refresh = refresh_once(refresh, NULL);
  expect(shared->board.frames - frames == RACER_STEPS, test,
    "the Racer child publishes one frame for each refresh");
  check_racer_steer();
  check_racer_pause();
  send(GAME_COMMAND_QUIT);
  expect(!wait_for_exit(QUIT_WAIT_MS), test, "the Racer child ends cleanly on quit");
}

static void check_racer_steer(void) {
  const struct racer_game before = racer_state();
  const int left = before.target > racer_lane_x(0);
  send_key((left ? GAME_BOARD_KEY_LEFT : GAME_BOARD_KEY_RIGHT) | GAME_BOARD_KEY_SENDS_RELEASE);
  refresh_once(shared->board.refresh, NULL);
  expect(racer_state().target != before.target, "racer", "an arrow key steers the Racer child");
}

static void check_racer_pause(void) {
  const char *test = "racer pause";
  send_key(GAME_BOARD_KEY_UP | GAME_BOARD_KEY_SENDS_RELEASE);
  uint32_t refresh = refresh_once(shared->board.refresh, NULL);
  expect(racer_state().shift_key == RACER_KEY_UP && racer_state().gear == 2, test,
    "a held Up shifts up and stays held");
  send(GAME_COMMAND_PAUSE);
  expect(!wait_for(&shared->state, GAME_STATE_PAUSED, 500), test, "the Racer child pauses");
  send(GAME_COMMAND_RUN);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, 500), test, "the Racer child resumes");
  refresh_once(refresh, NULL);
  expect(racer_state().shift_key == RACER_KEY_NONE, test, "a pause lets go of the held key");
}

static void check_racer_quick_quit(const char *program, const char *path) {
  const char *test = "racer quick quit";
  expect(!open_shared(path), test, "the shared file opens again");
  if (!shared) exit(1);
  shared->board.width = WIDE_WIDTH;
  shared->board.height = WIDE_HEIGHT;
  start_child(program, path, "racer", GAME_ART_PACK_HOST_DIRECTORY);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, START_WAIT_MS), test,
    "the 1080 Racer child reaches the running state");
  const uint64_t asked = now_us();
  send(GAME_COMMAND_QUIT);
  expect(!wait_for_exit(QUIT_WAIT_MS), test,
    "a quit while the later lands still load ends the child in time");
  printf("BOARD SESSION RACER_QUIT_US=%llu\n", (unsigned long long)(now_us() - asked));
}

static void check_tennis(const char *program, const char *path) {
  const char *test = "tennis";
  expect(!open_shared(path), test, "the shared file opens again");
  if (!shared) exit(1);
  shared->board.width = WIDE_WIDTH;
  shared->board.height = WIDE_HEIGHT;
  start_child(program, path, "tennis", GAME_ART_PACK_HOST_DIRECTORY);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, START_WAIT_MS), test,
    "the 1080 Tennis child with the art pack reaches the running state");
  expect(tennis_state().painted && tennis_state().game.match == 1, test,
    "the Tennis child paints the first court");
  const uint32_t frames = shared->board.frames;
  uint32_t refresh = shared->board.refresh;
  for (int i = 0; i < TENNIS_STEPS; i++) refresh = refresh_once(refresh, NULL);
  expect(shared->board.frames - frames == TENNIS_STEPS, test,
    "the Tennis child publishes one frame for each refresh");
  check_tennis_hold();
  check_tennis_swing();
  check_tennis_next_stage();
  send(GAME_COMMAND_QUIT);
  expect(!wait_for_exit(QUIT_WAIT_MS), test, "the Tennis child ends cleanly on quit");
}

static void check_tennis_hold(void) {
  const char *test = "tennis hold";
  const float before = tennis_state().game.player_target;
  send_key(GAME_BOARD_KEY_UP | GAME_BOARD_KEY_SENDS_RELEASE);
  uint32_t refresh = refresh_once(shared->board.refresh, NULL);
  const float stepped = tennis_state().game.player_target;
  expect(stepped < before, test, "Up steps the paddle up in the child");
  for (int i = 0; i < TENNIS_HOLD_REFRESHES; i++) refresh = refresh_once(refresh, NULL);
  const float held = tennis_state().game.player_target;
  expect(held < stepped || held == 0, test, "a held Up keeps the paddle running in the child");
  send(GAME_COMMAND_PAUSE);
  expect(!wait_for(&shared->state, GAME_STATE_PAUSED, 500), test, "the Tennis child pauses");
  send(GAME_COMMAND_RUN);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, 500), test, "the Tennis child resumes");
  refresh = refresh_once(refresh, NULL);
  const float paused_at = tennis_state().game.player_target;
  for (int i = 0; i < TENNIS_HOLD_REFRESHES; i++) refresh = refresh_once(refresh, NULL);
  expect(tennis_state().game.player_target == paused_at, test, "a pause ends the held Up");
  send_key(GAME_BOARD_KEY_DOWN | GAME_BOARD_KEY_SENDS_RELEASE);
  send_key(GAME_BOARD_KEY_DOWN | GAME_BOARD_KEY_SENDS_RELEASE | GAME_BOARD_KEY_RELEASED);
  refresh = refresh_once(refresh, NULL);
  const float released = tennis_state().game.player_target;
  for (int i = 0; i < TENNIS_HOLD_REFRESHES; i++) refresh = refresh_once(refresh, NULL);
  expect(tennis_state().game.player_target == released, test,
    "a released Down stops the paddle run");
}

static void check_tennis_swing(void) {
  const char *test = "tennis swing";
  send_key(GAME_BOARD_KEY_OK);
  refresh_once(shared->board.refresh, NULL);
  expect(tennis_state().game.swing_ms < TENNIS_SWING_REST_MS, test, "OK swings in the child");
}

static void check_tennis_next_stage(void) {
  const char *test = "tennis next stage";
  const uint32_t frames = shared->board.frames;
  const uint64_t asked = now_us();
  send(GAME_COMMAND_NEXT_STAGE);
  expect(!wait_for(&shared->board.frames, frames + 1, START_WAIT_MS), test,
    "the next stage publishes a fresh frame at once");
  printf("BOARD SESSION TENNIS_NEXT_STAGE_US=%llu\n", (unsigned long long)(now_us() - asked));
  const struct tennis_board_state state = tennis_state();
  expect(state.game.match == 2 && state.painted, test,
    "the next stage starts match 2 on its own painted court");
}

static struct tennis_board_state tennis_state(void) {
  struct tennis_board_state state;
  memcpy(&state, shared->board.state, sizeof state);
  return state;
}

static void check_golf(const char *program, const char *path) {
  const char *test = "golf";
  expect(!open_shared(path), test, "the shared file opens for Mini golf");
  if (!shared) exit(1);
  start_child(program, path, "golf", GAME_ART_PACK_HOST_DIRECTORY);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, START_WAIT_MS), test,
    "the Mini golf child with the art pack reaches the running state");
  const uint32_t frames = shared->board.frames;
  uint32_t refresh = shared->board.refresh;
  for (int i = 0; i < GOLF_STEPS; i++) refresh = refresh_once(refresh, NULL);
  expect(shared->board.frames - frames == GOLF_STEPS, test,
    "the Mini golf child publishes one frame for each refresh");
  check_golf_timing();
  check_golf_keys();
  send(GAME_COMMAND_QUIT);
  expect(!wait_for_exit(QUIT_WAIT_MS), test, "the Mini golf child ends cleanly on quit");
}

static float golf_turned(float from) {
  return fmodf(golf_state().aim_degrees - from + 360, 360);
}

static void check_golf_timing(void) {
  const char *test = "golf timing";
  const uint32_t first = refresh_once(shared->board.refresh, NULL);
  const int power_ms = golf_state().power_ms;
  expect(shared->board.state_refresh == first, test, "the state names its refresh");
  const uint32_t last = refresh_once(refresh_once(first, NULL), NULL);
  const int moved = (golf_state().power_ms - power_ms + GOLF_POWER_MS) % GOLF_POWER_MS;
  expect(shared->board.state_refresh == last && moved == (int)(last - first) * GOLF_FRAME_MS, test,
    "the power moves one notch for each refresh");
  send_key(GAME_BOARD_KEY_UP);
  expect(shared->board.state_keys != shared->board.keys_written, test, "a new key waits");
  refresh_once(last, NULL);
  expect(shared->board.state_keys == shared->board.keys_written, test,
    "the next state has read the key");
}

static void check_golf_keys(void) {
  const char *test = "golf keys";
  const struct golf_game before = golf_state();
  expect(before.hole == 0 && before.phase == GOLF_AIMING, test,
    "the round starts aiming at hole 1");
  send_key(GAME_BOARD_KEY_RIGHT);
  refresh_once(shared->board.refresh, NULL);
  expect(golf_turned(before.aim_degrees) == GOLF_AIM_STEP, test,
    "Right turns the aim one step");
  send_key(GAME_BOARD_KEY_RIGHT | GAME_BOARD_KEY_RELEASED);
  refresh_once(shared->board.refresh, NULL);
  expect(golf_turned(before.aim_degrees) == GOLF_AIM_STEP, test,
    "a release leaves the aim");
  send_key(GAME_BOARD_KEY_RIGHT);
  send_key(GAME_BOARD_KEY_RIGHT | GAME_BOARD_KEY_HELD);
  for (int i = 0; i < GOLF_HELD_STEPS; i++) refresh_once(shared->board.refresh, NULL);
  const float held = golf_turned(before.aim_degrees);
  expect(held > 2 * GOLF_AIM_STEP + 10 && held < 2 * GOLF_AIM_STEP + 60, test,
    "a held Right goes on turning the aim");
  send_key(GAME_BOARD_KEY_RIGHT | GAME_BOARD_KEY_RELEASED);
  for (int i = 0; i < GOLF_HELD_STEPS; i++) refresh_once(shared->board.refresh, NULL);
  expect(golf_turned(before.aim_degrees) == held, test,
    "the aim stops on the release");
  const uint32_t events_before = shared->board.events_written;
  send_key(GAME_BOARD_KEY_OK);
  refresh_once(shared->board.refresh, NULL);
  const uint32_t event = shared->board.events[events_before % GAME_BOARD_EVENTS];
  expect(golf_state().strokes[0] == 1 && shared->board.events_written > events_before &&
    (event & 1u << GOLF_HIT), test, "OK hits the ball and reports the hit as an event bit");
}

static struct golf_game golf_state(void) {
  struct golf_game state;
  memcpy(&state, shared->board.state, sizeof state);
  return state;
}

static void check_golf_for_two(const char *program, const char *path) {
  const char *test = "golf for two";
  const struct game_players players = {2, {GAME_DIFFICULTY_HARD, GAME_DIFFICULTY_EASY}};
  expect(!open_shared(path), test, "the shared file opens");
  if (!shared) exit(1);
  shared->board.difficulty = game_players_pack(&players);
  start_child(program, path, "golf", GAME_ART_PACK_HOST_DIRECTORY);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, START_WAIT_MS), test, "the child runs");
  uint32_t refresh = refresh_once(shared->board.refresh, NULL);
  const struct golf_match first = golf_match_state();
  expect(first.players == 2 && first.levels[0] == GAME_DIFFICULTY_HARD &&
    first.levels[1] == GAME_DIFFICULTY_EASY && !first.turn, test,
    "both players and their levels reach the child");
  send_key(GAME_BOARD_KEY_OK);
  const uint32_t events_before = shared->board.events_written;
  for (int i = 0; i < GOLF_TURN_STEPS && !golf_match_state().turn; i++) {
    refresh = refresh_once(refresh, NULL);
  }
  const struct golf_match second = golf_match_state();
  unsigned events = 0;
  for (uint32_t i = events_before; i != shared->board.events_written; i++) {
    events |= shared->board.events[i % GAME_BOARD_EVENTS];
  }
  expect(second.turn == 1 && second.games[0].strokes[0] == 1 && !second.games[1].strokes[0] &&
    (events & 1u << GOLF_TURN_CHANGED), test, "Player 2 has the turn after one stroke");
  const struct game_players one = GAME_FOR_ONE;
  shared->board.difficulty = game_players_pack(&one);
  send(GAME_COMMAND_RESTART);
  refresh_once(refresh_once(refresh, NULL), NULL);
  expect(golf_match_state().players == 1, test, "a restart for one player has no turns");
  send(GAME_COMMAND_QUIT);
  expect(!wait_for_exit(QUIT_WAIT_MS), test, "the child ends cleanly on quit");
}

static struct golf_match golf_match_state(void) {
  struct golf_match state;
  memcpy(&state, shared->board.state, sizeof state);
  return state;
}

static void check_snake(const char *program, const char *path) {
  const char *test = "snake";
  start_game(program, path, "snake", SNAKE_WIDTH, SNAKE_HEIGHT, GAME_ART_PACK_HOST_DIRECTORY);
  expect(shared->state == GAME_STATE_RUNNING, test,
    "the Snake child with the art pack reaches the running state");
  const uint32_t frames = shared->board.frames;
  uint32_t refresh = shared->board.refresh;
  send_key(GAME_BOARD_KEY_DOWN);
  for (int i = 0; i < TURN_REFRESHES; i++) refresh = refresh_once(refresh, NULL);
  expect(shared->board.frames - frames == TURN_REFRESHES, test,
    "the Snake child publishes one frame for each refresh");
  struct snake_game game;
  memcpy(&game, shared->board.state, sizeof game);
  expect(game.heading == SNAKE_DOWN, test, "an arrow key turns the snake in the child");
  send(GAME_COMMAND_QUIT);
  expect(!wait_for_exit(QUIT_WAIT_MS), test, "the Snake child ends cleanly on quit");
}

static void check_bricks(const char *program, const char *path) {
  const char *test = "bricks";
  start_game(program, path, "bricks", WIDE_WIDTH, WIDE_HEIGHT, GAME_ART_PACK_HOST_DIRECTORY);
  expect(shared->state == GAME_STATE_RUNNING, test,
    "the 1080 Bricks child with the art pack reaches the running state");
  check_bricks_hold();
  check_bricks_next_stage();
  send(GAME_COMMAND_QUIT);
  expect(!wait_for_exit(QUIT_WAIT_MS), test, "the Bricks child ends cleanly on quit");
}

static void check_bricks_hold(void) {
  const char *test = "bricks hold";
  struct bricks_game game;
  memcpy(&game, shared->board.state, sizeof game);
  const float start = game.paddle_target;
  send_key(GAME_BOARD_KEY_LEFT | GAME_BOARD_KEY_SENDS_RELEASE);
  uint32_t refresh = shared->board.refresh;
  for (int i = 0; i < 30; i++) refresh = refresh_once(refresh, NULL);
  memcpy(&game, shared->board.state, sizeof game);
  expect(game.paddle_target < start - bricks_travel(&game) / BRICKS_STEPS, test,
    "a held Left runs the paddle past one step");
  send(GAME_COMMAND_PAUSE);
  expect(!wait_for(&shared->state, GAME_STATE_PAUSED, 500), test, "the Bricks child pauses");
  send(GAME_COMMAND_RUN);
  expect(!wait_for(&shared->state, GAME_STATE_RUNNING, 500), test, "the Bricks child resumes");
  refresh = refresh_once(refresh, NULL);
  memcpy(&game, shared->board.state, sizeof game);
  const float paused = game.paddle_target;
  for (int i = 0; i < 10; i++) refresh = refresh_once(refresh, NULL);
  memcpy(&game, shared->board.state, sizeof game);
  expect(game.paddle_target == paused, test, "a pause lets go of the paddle");
}

static void check_bricks_next_stage(void) {
  const char *test = "bricks next stage";
  const uint32_t frames = shared->board.frames;
  send(GAME_COMMAND_NEXT_STAGE);
  expect(!wait_for(&shared->board.frames, frames + 1, 500), test,
    "the next stage publishes a fresh frame at once");
  struct bricks_game game;
  memcpy(&game, shared->board.state, sizeof game);
  expect(game.round == 2 && game.wall_ms == BRICKS_WALL_MS && !game.over, test,
    "the next stage starts round 2 with a new wall");
}

static void check_plain_games(const char *program, const char *path) {
  const char *games[] = {"racer", "tennis", "golf", "snake", "bricks"};
  for (size_t i = 0; i < sizeof games / sizeof games[0]; i++) {
    start_game(program, path, games[i], WIDE_WIDTH, WIDE_HEIGHT, NULL);
    expect(shared->state == GAME_STATE_RUNNING, games[i],
      "the child with no art pack reaches the running state");
    const uint32_t frames = shared->board.frames;
    uint32_t refresh = shared->board.refresh;
    for (int step = 0; step < PLAIN_STEPS; step++) refresh = refresh_once(refresh, NULL);
    expect(shared->board.frames - frames == PLAIN_STEPS, games[i],
      "the child with no art pack publishes one frame for each refresh");
    send(GAME_COMMAND_QUIT);
    expect(!wait_for_exit(QUIT_WAIT_MS), games[i], "the child with no art pack ends cleanly");
  }
}

static void start_game(const char *program, const char *path, const char *game, int width,
  int height, const char *art) {
  expect(!open_shared(path), game, "the shared file opens again");
  if (!shared) exit(1);
  shared->board.width = (uint32_t)width;
  shared->board.height = (uint32_t)height;
  start_child(program, path, game, art);
  wait_for(&shared->state, GAME_STATE_RUNNING, START_WAIT_MS);
}

static void start_child(const char *program, const char *path, const char *game, const char *art) {
  child = fork();
  if (child) return;
  if (art) execl(program, program, "--play-board", game, "--shared", path, "--art", art,
    (char *)NULL);
  else execl(program, program, "--play-board", game, "--shared", path, (char *)NULL);
  _exit(127);
}

static void send_key(uint32_t key) {
  struct game_board *board = &shared->board;
  board->keys[board->keys_written % GAME_BOARD_KEYS] = key;
  __sync_synchronize();
  board->keys_written++;
}

static struct racer_game racer_state(void) {
  struct racer_game state;
  memcpy(&state, shared->board.state, sizeof state);
  return state;
}

static int wait_for_exit(int limit_ms) {
  int status = 0;
  pid_t done = 0;
  for (int waited = 0; waited < limit_ms && !done; waited += 20) {
    done = waitpid(child, &status, WNOHANG);
    if (!done) usleep(20000);
  }
  return !(done == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static int open_shared(const char *path) {
  const int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return 1;
  const int sized = ftruncate(fd, sizeof(struct game_shared)) == 0;
  void *memory = sized
    ? mmap(NULL, sizeof(struct game_shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)
    : MAP_FAILED;
  close(fd);
  if (memory == MAP_FAILED) return 1;
  shared = memory;
  shared->magic = GAME_SHARED_MAGIC;
  shared->board.width = 900;
  shared->board.height = 540;
  shared->board.best = 100;
  shared->board.front = GAME_BOARD_NOT_READING;
  shared->board.reading = GAME_BOARD_NOT_READING;
  return 0;
}

static void send(enum game_command command) {
  shared->command = command;
  shared->command_serial++;
}

static uint32_t refresh_once(uint32_t refresh, uint64_t *ready_us) {
  const uint64_t started = now_us();
  shared->board.refresh = ++refresh;
  wait_for(&shared->board.frame_refresh, refresh, REFRESH_US / 1000);
  const uint64_t ready = now_us() - started;
  if (ready_us) *ready_us = ready;
  if (ready < REFRESH_US) usleep((useconds_t)(REFRESH_US - ready));
  return refresh;
}

static int wait_for(volatile uint32_t *value, uint32_t wanted, int limit_ms) {
  const uint64_t give_up = now_us() + (uint64_t)limit_ms * 1000;
  while (*value != wanted) {
    if (now_us() >= give_up) return 1;
    usleep(100);
  }
  return 0;
}

static uint64_t now_us(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * 1000000u + (uint64_t)now.tv_nsec / 1000u;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
}
