#define _GNU_SOURCE
#include "network_library.h"
#include <fcntl.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#if defined(__linux__) && defined(__arm__)
#include <sys/syscall.h>
#endif
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "child_limits.h"
#include "apart.h"
#include "game_screen.h"
#include "game_session.h"
#include "games_runner.h"
#include "monotonic.h"
#include "sha256.h"
#include "sound_output.h"

#define RUNNER_NICE 10
#define QUIT_WAIT_MS 1500
#define QUIT_STEP_MS 20
#define TAP_HOLD_MS 140
#define LIFT_MS 40
#define SAVES_MODE 0755
#define BOARD_STALL_MS 1000
#define BOARD_POLL_US 200
#define BOARD_REFRESH_QUIET_MS 100
#define BOARD_START_MS 5000

_Static_assert(GAME_BOARD_EVENTS == UI_BOARD_EVENTS, "One advance can take every queued event");

struct held_key {
  uint32_t button;
  int64_t from_ms;
  int64_t release_ms;
};

static struct game_shared *shared;
static pid_t runner = -1;
static struct held_key held[GAME_SESSION_BUTTONS];
static uint32_t lifted_button;
static int64_t lifted_ms;
static uint32_t pad_held[GAME_PLAYERS];
static uint32_t shown_serial;
static uint32_t frame_copy[GAME_FRAME_WIDTH * GAME_FRAME_HEIGHT];
static uint32_t frames_seen[2][GAME_FRAME_WIDTH * GAME_FRAME_HEIGHT];
static int newest_seen;
static int seen_width;
static int seen_height;
static int blends_frames;
static uint32_t board_frames_seen;
static int board_width;
static int board_height;
static uint32_t board_frames_checked;
static int64_t board_frames_moved_ms;
static int64_t board_started_ms;
static uint32_t board_state_refresh;
static uint32_t board_state_keys;
static uint32_t board_refresh_sent;
static int64_t board_refresh_sent_ms;

static struct held_key *held_slot(uint32_t button);
static int runner_path(char *out, size_t size);
static pid_t spawn(const char *program, char *const *arguments);
static int take_front(struct game_board_frame *frame);
static int open_shared(void);
static void close_shared(void);
static void send_command(enum game_command command);
static void allow_board_load(void);
static void make_saves_folder(void);
static const uint32_t *shown_pixels(int width, int height);

static int ensure_private_directory(const char *path) {
  if (mkdir(path, 0700) && errno != EEXIST) return 1;
#if defined(__arm__) && defined(__GLIBC__) && defined(SYS_lstat64) && !defined(__USE_TIME_BITS64)
  /* The Mighty vendor libc lacks the cross-toolchain's lstat wrapper. */
  struct stat64 st;
  if (syscall(SYS_lstat64, path, &st)) return 1;
#else
  struct stat st;
  if (lstat(path, &st)) return 1;
#endif
  return !S_ISDIR(st.st_mode) || access(path, W_OK | X_OK);
}

/* A catalogue name alone cannot identify a revision, or distinguish two servers.
   Only import old flat saves offline, with the original ROM supplied by the owner. */
int game_network_save_directory(const char *root, const char *path, char *out, size_t size) {
  char digest[2 * SHA256_BYTES + 1];
  long bytes;
  if (sha256_file_hex(path, digest, &bytes) || bytes <= 0) return 1;
  int n = snprintf(out, size, "%s/%s", root, digest);
  return n < 0 || (size_t)n >= size || ensure_private_directory(root) ||
    ensure_private_directory(out);
}

int game_session_start(const char *path, enum game_system system) {
  game_session_stop();
  const struct game_system_info *info = game_system_info(system);
  char program[PATH_MAX];
  if (!info || runner_path(program, sizeof program)) return 1;
  make_saves_folder();
  char save_dir[GAME_PATH_LIMIT] = GAME_SAVES_DIRECTORY;
  if (!strncmp(path, MT_CACHE, strlen(MT_CACHE)) &&
    game_network_save_directory(GAME_NETWORK_SAVES_DIRECTORY, path, save_dir, sizeof save_dir))
    return 1;
  if (open_shared()) return 1;
  char *const arguments[] = {GAMES_RUNNER_NAME, "--play-game", (char *)path, "--system",
    (char *)info->flag, "--saves", save_dir, "--shared", GAME_SHARED_PATH, NULL};
  const pid_t child = spawn(program, arguments);
  if (child < 0) return 2;
  blends_frames = info->blends_frames;
  printf("FREETVBOXD GAME START PID=%d FILE=%s SYSTEM=%s\n", (int)child, path, info->flag);
  return 0;
}

int game_session_start_board(const char *game, int width, int height, int best,
  uint32_t hints_seen, uint32_t difficulty, const char *art_directory) {
  game_session_stop();
  char program[PATH_MAX];
  const int fits = width > 0 && height > 0 && width <= GAME_BOARD_WIDTH_LIMIT &&
    height <= GAME_BOARD_HEIGHT_LIMIT;
  if (!fits || runner_path(program, sizeof program) || open_shared()) return 1;
  board_width = width;
  board_height = height;
  shared->board.width = (uint32_t)width;
  shared->board.height = (uint32_t)height;
  shared->board.best = best;
  shared->board.hints_seen = hints_seen;
  shared->board.difficulty = difficulty;
  char *const arguments[] = {GAMES_RUNNER_NAME, "--play-board", (char *)game, "--shared",
    GAME_SHARED_PATH, art_directory ? "--art" : NULL, (char *)art_directory, NULL};
  const pid_t child = spawn(program, arguments);
  if (child < 0) return 2;
  blends_frames = 0;
  board_frames_seen = 0;
  board_frames_checked = 0;
  board_frames_moved_ms = monotonic_ms();
  board_started_ms = board_frames_moved_ms;
  board_refresh_sent = 0;
  board_state_refresh = 0;
  board_state_keys = 0;
  board_refresh_sent_ms = board_frames_moved_ms;
  printf("FREETVBOXD GAME BOARD START PID=%d GAME=%s WIDTH=%d HEIGHT=%d ART=%d\n", (int)child,
    game, width, height, art_directory != NULL);
  return 0;
}

void game_session_board_key(uint32_t key) {
  if (!shared) return;
  struct game_board *board = &shared->board;
  board->keys[board->keys_written % GAME_BOARD_KEYS] = key;
  __sync_synchronize();
  board->keys_written++;
}

void game_session_board_best(int best) {
  if (shared) shared->board.best = best;
}

void game_session_board_difficulty(uint32_t difficulty) {
  if (shared) shared->board.difficulty = difficulty;
}

int game_session_board_newest(struct game_board_frame *frame) {
  return shared && take_front(frame);
}

void game_session_board_refresh(uint32_t refresh) {
  if (!shared) return;
  shared->board.refresh = refresh;
  if (refresh == board_refresh_sent) return;
  board_refresh_sent = refresh;
  board_refresh_sent_ms = monotonic_ms();
}

int game_session_board_frame(struct game_board_frame *frame, uint32_t wanted_refresh,
  int (*keep_waiting)(void)) {
  if (!shared || shared->state != GAME_STATE_RUNNING) return 0;
  struct game_board *board = &shared->board;
  while (board->frame_refresh != wanted_refresh && keep_waiting()) usleep(BOARD_POLL_US);
  const uint32_t frames = board->frames;
  if (frames == board_frames_seen || !take_front(frame)) return 0;
  board_frames_seen = frames;
  return 1;
}

void game_session_board_frame_done(void) {
  if (!shared) return;
  __sync_synchronize();
  shared->board.reading = GAME_BOARD_NOT_READING;
}

int game_session_board_state(void *out, size_t size) {
  if (!shared || size > GAME_BOARD_STATE_BYTES) return 0;
  const uint32_t before = shared->board.state_serial;
  if (before & 1) return 0;
  __sync_synchronize();
  memcpy(out, shared->board.state, size);
  const uint32_t refresh = shared->board.state_refresh;
  const uint32_t keys = shared->board.state_keys;
  __sync_synchronize();
  if (shared->board.state_serial != before) return 0;
  board_state_refresh = refresh;
  board_state_keys = keys;
  return 1;
}

void game_session_board_timing(int *refreshes, int *keys_waiting) {
  if (!shared) return;
  *refreshes = (int)(shared->board.refresh - board_state_refresh);
  *keys_waiting = (int)(shared->board.keys_written - board_state_keys);
}

uint32_t game_session_board_events_written(void) {
  return shared ? shared->board.events_written : 0;
}

int game_session_board_events(uint32_t *seen, uint32_t *events) {
  if (!shared) return 0;
  const uint32_t written = shared->board.events_written;
  if (written - *seen > GAME_BOARD_EVENTS) *seen = written - GAME_BOARD_EVENTS;
  if (*seen == written) return 0;
  __sync_synchronize();
  *events = shared->board.events[*seen % GAME_BOARD_EVENTS];
  (*seen)++;
  return 1;
}

int game_session_board_drawn(void) {
  return shared && shared->board.frames > 0;
}

int game_session_board_stalled(void) {
  if (!shared) return 0;
  const int64_t now = monotonic_ms();
  if (shared->state == GAME_STATE_STARTING) return now - board_started_ms >= BOARD_START_MS;
  const int refreshes_quiet = now - board_refresh_sent_ms >= BOARD_REFRESH_QUIET_MS;
  if (shared->state != GAME_STATE_RUNNING || refreshes_quiet) {
    board_frames_moved_ms = now;
    return 0;
  }
  if (shared->board.frames != board_frames_checked) {
    board_frames_checked = shared->board.frames;
    board_frames_moved_ms = now;
  }
  return now - board_frames_moved_ms >= BOARD_STALL_MS;
}

void game_session_kill(void) {
  if (runner <= 0) return;
  kill(runner, SIGKILL);
  int status = 0;
  waitpid(runner, &status, 0);
  printf("FREETVBOXD GAME KILLED PID=%d\n", (int)runner);
  runner = -1;
  close_shared();
}

void game_session_pause(int paused) {
  sound_output_pause_game(paused);
  send_command(paused ? GAME_COMMAND_PAUSE : GAME_COMMAND_RUN);
}

void game_session_restart(void) {
  sound_output_pause_game(0);
  allow_board_load();
  send_command(GAME_COMMAND_RESTART);
}

void game_session_next_stage(void) {
  sound_output_pause_game(0);
  allow_board_load();
  send_command(GAME_COMMAND_NEXT_STAGE);
}

enum game_place game_session_place(void) {
  return shared ? game_place_now(shared) : GAME_PLACE_UNKNOWN;
}

enum game_place game_session_stop(void) {
  if (runner <= 0) {
    close_shared();
    return GAME_PLACE_UNKNOWN;
  }
  const int was_paused = shared && shared->command == GAME_COMMAND_PAUSE;
  send_command(GAME_COMMAND_QUIT);
  int status = 0;
  pid_t done = 0;
  for (int waited = 0; waited < QUIT_WAIT_MS && done == 0; waited += QUIT_STEP_MS) {
    done = waitpid(runner, &status, WNOHANG);
    if (done == 0) usleep(QUIT_STEP_MS * 1000);
  }
  if (done == 0) {
    kill(runner, SIGKILL);
    wait_apart(runner);
  }
  printf("FREETVBOXD GAME STOP PID=%d KILLED=%d\n", (int)runner, done == 0);
  runner = -1;
  const enum game_place place = shared ? game_place_after_close(shared, was_paused)
    : GAME_PLACE_UNKNOWN;
  close_shared();
  return place;
}

void game_session_press(uint32_t button) {
  if (!shared || !button) return;
  struct held_key *slot = held_slot(button);
  if (!slot) slot = held_slot(0);
  if (!slot) return;
  const int64_t now = monotonic_ms();
  const int lifted = button == lifted_button && now - lifted_ms < LIFT_MS;
  const int64_t from_ms = lifted ? lifted_ms + LIFT_MS : now;
  const int64_t tap_end_ms = from_ms + TAP_HOLD_MS;
  const int longer_hold = slot->button == button && slot->release_ms > tap_end_ms;
  *slot = (struct held_key){button, from_ms, longer_hold ? slot->release_ms : tap_end_ms};
  if (!lifted) shared->buttons[0] |= button;
}

int game_session_hold_until(uint32_t button, int64_t until_ms) {
  struct held_key *slot = shared && button ? held_slot(button) : NULL;
  if (!slot) return 0;
  slot->release_ms = until_ms;
  return 1;
}

void game_session_lift(uint32_t button) {
  struct held_key *slot = shared && button ? held_slot(button) : NULL;
  if (!slot) return;
  slot->button = 0;
  lifted_button = button;
  lifted_ms = monotonic_ms();
  shared->buttons[0] &= ~button;
}

void game_session_cheats(unsigned mask,const char *code) {
  if (!shared) return;
  shared->cheat_seq++;
  __sync_synchronize();
  shared->cheat_mask=mask;
  for(unsigned i=0;i<sizeof shared->cheat_code;i++) shared->cheat_code[i]=code[i];
  __sync_synchronize();
  shared->cheat_seq++;
}
void game_session_menu(unsigned action,unsigned flags) {
  if (!shared) return;
  shared->menu_flags=flags;
  __sync_synchronize();
  if (action) shared->menu_action=action;
}
uint32_t game_quick_notice(void) {
  return shared ? shared->quick_notice : 0;
}
void game_session_hold(uint32_t first_player, uint32_t second_player) {
  pad_held[0] = first_player;
  pad_held[1] = second_player;
}

void game_session_release_due(void) {
  if (!shared) return;
  const int64_t now = monotonic_ms();
  uint32_t still = 0;
  for (int i = 0; i < GAME_SESSION_BUTTONS; i++) {
    if (!held[i].button) continue;
    if (now >= held[i].release_ms) held[i].button = 0;
    else if (now >= held[i].from_ms) still |= held[i].button;
  }
  shared->buttons[0] = still | pad_held[0];
  shared->buttons[1] = pad_held[1];
}

int game_session_frame(struct game_frame *frame) {
  if (!shared || shared->state != GAME_STATE_RUNNING) return 0;
  const uint32_t serial = shared->frame_serial;
  if (serial & 1 || serial == shown_serial) return 0;
  __sync_synchronize();
  const int width = (int)shared->width;
  const int height = (int)shared->height;
  const int pixel_width = (int)shared->pixel_width;
  const int pixel_height = (int)shared->pixel_height;
  const int fits = width > 0 && height > 0 && width <= GAME_FRAME_WIDTH &&
    height <= GAME_FRAME_HEIGHT;
  if (!fits) return 0;
  uint32_t *newest = frames_seen[!newest_seen];
  memcpy(newest, shared->pixels, sizeof newest[0] * (size_t)(width * height));
  __sync_synchronize();
  if (shared->frame_serial != serial) {
    seen_width = 0;
    return 0;
  }
  shown_serial = serial;
  newest_seen = !newest_seen;
  *frame = (struct game_frame){shown_pixels(width, height), width, height, pixel_width,
    pixel_height};
  return 1;
}

unsigned game_session_mhz(void) {
  return game_session_drawn() ? shared->core_mhz : 0;
}

int game_session_drawn(void) {
  return shared && shared->state == GAME_STATE_RUNNING && shared->frame_serial > 1;
}

int game_session_failed(void) {
  if (runner <= 0) return 0;
  int status = 0;
  const pid_t done = waitpid(runner, &status, WNOHANG);
  if (done == runner) {
    printf("FREETVBOXD GAME EXITED PID=%d STATUS=%d\n", (int)runner, status);
    runner = -1;
    close_shared();
    return 1;
  }
  return shared && shared->state == GAME_STATE_FAILED;
}

static struct held_key *held_slot(uint32_t button) {
  for (int i = 0; i < GAME_SESSION_BUTTONS; i++) {
    if (held[i].button == button) return &held[i];
  }
  return NULL;
}

static int runner_path(char *out, size_t size) {
  char self[PATH_MAX];
  const ssize_t length = readlink("/proc/self/exe", self, sizeof self - 1);
  if (length <= 0) return 1;
  self[length] = 0;
  char *slash = strrchr(self, '/');
  if (!slash) return 1;
  *slash = 0;
  const int chosen = games_runner_choose(self, games_runner_sha256, out, size);
  if (chosen != GAMES_RUNNER_CHOSEN) {
    printf("FREETVBOXD GAME RUNNER %s=%s\n",
      chosen == GAMES_RUNNER_MISSING ? "MISSING" : "MISMATCH", out);
  }
  return chosen == GAMES_RUNNER_MISSING;
}

static pid_t spawn(const char *program, char *const *arguments) {
  const pid_t child = fork();
  if (child < 0) {
    close_shared();
    return -1;
  }
  if (child == 0) {
    setpriority(PRIO_PROCESS, 0, RUNNER_NICE);
    child_limits_expendable(CHILD_LIMITS_NO_ADDRESS_LIMIT);
    execv(program, arguments);
    _exit(127);
  }
  runner = child;
  seen_width = 0;
  seen_height = 0;
  memset(held, 0, sizeof held);
  lifted_button = 0;
  memset(pad_held, 0, sizeof pad_held);
  shown_serial = 0;
  return child;
}

static int take_front(struct game_board_frame *frame) {
  struct game_board *board = &shared->board;
  __sync_synchronize();
  uint32_t slot = board->front;
  board->reading = slot;
  __sync_synchronize();
  if (board->front != slot) {
    slot = board->front;
    board->reading = slot;
    __sync_synchronize();
  }
  const int usable = slot < GAME_BOARD_SLOTS && board->front == slot;
  if (!usable) {
    game_session_board_frame_done();
    return 0;
  }
  *frame = (struct game_board_frame){board->pixels[slot], board_width, board_height,
    board->render_us, board->frame_refresh};
  return 1;
}

static int open_shared(void) {
  const int fd = open(GAME_SHARED_PATH, O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return 1;
  const int sized = ftruncate(fd, sizeof(struct game_shared)) == 0;
  void *memory = sized
    ? mmap(NULL, sizeof(struct game_shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)
    : MAP_FAILED;
  close(fd);
  if (memory == MAP_FAILED) return 1;
  shared = memory;
  shared->magic = GAME_SHARED_MAGIC;
  shared->board.front = GAME_BOARD_NOT_READING;
  shared->board.reading = GAME_BOARD_NOT_READING;
  sound_output_attach_game(&shared->audio);
  return 0;
}

static void close_shared(void) {
  if (!shared) return;
  sound_output_detach_game();
  munmap(shared, sizeof *shared);
  shared = NULL;
  unlink(GAME_SHARED_PATH);
}

static void allow_board_load(void) {
  board_frames_moved_ms = monotonic_ms() + BOARD_START_MS - BOARD_STALL_MS;
}

static void send_command(enum game_command command) {
  if (!shared) return;
  shared->command = command;
  shared->command_serial++;
}

static void make_saves_folder(void) {
  char path[GAME_PATH_LIMIT];
  snprintf(path, sizeof path, "%s", GAME_SAVES_DIRECTORY);
  for (char *at = path + 1; *at; at++) {
    if (*at != '/') continue;
    *at = 0;
    mkdir(path, SAVES_MODE);
    *at = '/';
  }
  mkdir(path, SAVES_MODE);
}

static const uint32_t *shown_pixels(int width, int height) {
  const uint32_t *newest = frames_seen[newest_seen];
  const int same_size = width == seen_width && height == seen_height;
  seen_width = width;
  seen_height = height;
  if (!blends_frames || !same_size) return newest;
  game_screen_blend(frame_copy, frames_seen[!newest_seen], newest, (size_t)(width * height));
  return frame_copy;
}
