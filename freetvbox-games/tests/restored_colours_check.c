#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "game_shared.h"

#define WAIT_LIMIT_US 120000000
#define POLL_US 100
#define FRAMES_BEFORE_PLACE 150
#define SINGLE_FRAMES 3
#define LATER_FRAMES 30
#define MISSED_FIRST_FRAME 3

static struct game_shared *shared;
static pid_t runner;

static int start(char **argv, int paused);
static int keep_place(void);
static int show_first_frames(void);
static int show_restored(void);
static int run_frames(uint32_t frames);
static void print_picture(void);
static void send(enum game_command command);
static int wait_for(const volatile uint32_t *value, uint32_t wanted);
static int wait_for_frames(uint32_t frames);
static int ended(void);
static void stop(void);

int main(int argc, char **argv) {
  if (argc != 7) return 64;
  const int keeps = !strcmp(argv[1], "keep");
  if (start(argv, !keeps)) return 1;
  const int result = keeps ? keep_place() :
    !strcmp(argv[1], "first") ? show_first_frames() : show_restored();
  stop();
  return result;
}

static int start(char **argv, int paused) {
  const int fd = open(argv[6], O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (fd < 0 || ftruncate(fd, sizeof *shared)) return 1;
  shared = mmap(NULL, sizeof *shared, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (shared == MAP_FAILED) return 1;
  shared->magic = GAME_SHARED_MAGIC;
  if (paused) send(GAME_COMMAND_PAUSE);
  runner = fork();
  if (runner) return runner < 0;
  const int log = open("/dev/null", O_WRONLY);
  dup2(log, 1);
  dup2(log, 2);
  execl(argv[2], argv[2], "--play-game", argv[3], "--system", argv[4], "--saves", argv[5],
    "--shared", argv[6], (char *)NULL);
  _exit(127);
}

static int keep_place(void) {
  if (wait_for_frames(FRAMES_BEFORE_PLACE)) return 1;
  send(GAME_COMMAND_PAUSE);
  if (wait_for(&shared->saved_serial, shared->command_serial)) return 1;
  print_picture();
  return 0;
}

static int show_first_frames(void) {
  if (wait_for(&shared->saved_serial, shared->command_serial) || run_frames(1)) return 1;
  printf("%08x\n", shared->pixels[0]);
  return 0;
}

static int show_restored(void) {
  if (wait_for(&shared->saved_serial, shared->command_serial)) return 1;
  for (int frame = 0; frame < SINGLE_FRAMES; frame++) {
    if (run_frames(1)) return 1;
    if (!frame && shared->frames_run != 1) return MISSED_FIRST_FRAME;
    print_picture();
  }
  if (run_frames(LATER_FRAMES)) return 1;
  print_picture();
  return 0;
}

static int run_frames(uint32_t frames) {
  const uint32_t from = shared->frames_run;
  send(GAME_COMMAND_RUN);
  if (wait_for(&shared->handled_serial, shared->command_serial)) return 1;
  if (frames > 1 && wait_for_frames(from + frames)) return 1;
  send(GAME_COMMAND_PAUSE);
  return wait_for(&shared->saved_serial, shared->command_serial);
}

static void print_picture(void) {
  const uint32_t size = shared->width * shared->height;
  uint64_t whole = 14695981039346656037ull;
  uint32_t changes = 0;
  for (uint32_t i = 0; i < size; i++) {
    whole = (whole ^ shared->pixels[i]) * 1099511628211ull;
    changes += i && shared->pixels[i] != shared->pixels[i - 1];
  }
  printf("%ux%u %016llx first %08x edges %u\n", shared->width, shared->height,
    (unsigned long long)whole, shared->pixels[0], changes);
}

static void send(enum game_command command) {
  shared->command = command;
  __sync_synchronize();
  shared->command_serial++;
}

static int wait_for(const volatile uint32_t *value, uint32_t wanted) {
  for (int waited = 0; *value != wanted; waited += POLL_US) {
    if (waited > WAIT_LIMIT_US || ended()) return 1;
    usleep(POLL_US);
  }
  return 0;
}

static int wait_for_frames(uint32_t frames) {
  for (int waited = 0; shared->frames_run < frames; waited += POLL_US) {
    if (waited > WAIT_LIMIT_US || ended()) return 1;
    usleep(POLL_US);
  }
  return 0;
}

static int ended(void) {
  if (shared->state == GAME_STATE_FAILED) return 1;
  if (runner && !waitpid(runner, NULL, WNOHANG)) return 0;
  runner = 0;
  return 1;
}

static void stop(void) {
  if (!runner) return;
  send(GAME_COMMAND_QUIT);
  waitpid(runner, NULL, 0);
}
