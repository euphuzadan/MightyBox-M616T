#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <time.h>
#include <unistd.h>
#include "game_files.h"
#include "game_place.h"
#include "game_shared.h"
#include "sound_ring.h"
#include "sound_decimator.h"
#include "game_cores.h"
#include "board_play.h"

#define PAUSED_SLEEP_MS 20
#define LATE_FRAMES_DROPPED 4
#define NANOSECONDS 1000000000LL
#define SOUND_BLOCK_FRAMES 1024u

struct runner_options {
  const char *game;
  const char *system;
  const char *saves;
  const char *shared;
};

extern char **environ;

static volatile sig_atomic_t stop_requested;
static struct sound_ring *audio_ring;
static struct sound_decimator decimator;

static void write_decimated(const int16_t *stereo_frames, size_t count);
static int parse_runner_options(int argc, char **argv, struct runner_options *options);
static int play_board(int argc, char **argv);
static struct game_shared *map_shared(const char *path);
static uint8_t *read_whole(const char *path, size_t *size);
static uint8_t *read_game(const struct game_system_info *info, const char *path, size_t *size);
static void publish_shape(const struct game_core *core, struct game_shared *shared);
static long long frame_step_ns(const struct game_core *core);
static uint8_t *read_game(const struct game_system_info *info, const char *path, size_t *size) {
  if (!info || info->loads_from_path) return NULL;
  return read_whole(path, size);
}

static void publish_shape(const struct game_core *core, struct game_shared *shared) {
  struct game_frame_shape shape;
  core->frame_shape(&shape);
  shared->width = shape.width;
  shared->height = shape.height;
  shared->pixel_width = shape.pixel_width;
  shared->pixel_height = shape.pixel_height;
}

static int write_whole(const char *path, const uint8_t *data, size_t size);
static void run_loop(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options);
static int handle_command(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options);
static void save_place(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options);
static int store_place(const struct game_core *core, const struct runner_options *options);
static void restore_place(const struct game_core *core, const struct runner_options *options);
static void save_battery(const struct game_core *core, const struct runner_options *options);
static void restore_battery(const struct game_core *core, const struct runner_options *options);
static void save_path(const struct runner_options *options, const char *suffix, char *out,
  size_t size);
static void on_stop(int signal_number);
static void stop_with_parent(void);
static void wait_for(const struct timespec *deadline);
static void sleep_until(struct timespec *deadline, long long step_ns);
static void sleep_ms(int ms);

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  if (argc >= 5 && !strcmp(argv[1], "--play-board")) return play_board(argc, argv);
  game_cores_construct(argc, argv, environ);
  struct runner_options options;
  if (parse_runner_options(argc, argv, &options)) {
    fprintf(stderr, "usage: freetvbox-games --play-game <file> --system <flag> --saves <dir> "
      "--shared <file>\n");
    return 64;
  }
  stop_with_parent();
  signal(SIGTERM, on_stop);
  signal(SIGINT, on_stop);
  struct game_shared *shared = map_shared(options.shared);
  if (!shared) return 2;
  audio_ring = &shared->audio;
  const struct game_core *core = game_core_for(options.system);
  const struct game_system_info *info = game_system_info(game_system_from_flag(options.system));
  size_t size = 0;
  uint8_t *game = read_game(info, options.game, &size);
  const int loaded = core && info && (game || info->loads_from_path) &&
    size <= (size_t)info->bytes_limit && !core->load(options.game, game, size, shared->pixels);
  printf("GAMES RUNNER LOAD FILE=%s SYSTEM=%s BYTES=%zu LOADED=%d\n", options.game, options.system,
    size, loaded);
  if (!loaded) {
    shared->state = GAME_STATE_FAILED;
    free(game);
    return 3;
  }
  restore_battery(core, &options);
  restore_place(core, &options);
  publish_shape(core, shared);
  shared->state = GAME_STATE_RUNNING;
  run_loop(core, shared, &options);
  save_battery(core, &options);
  save_place(core, shared, &options);
  shared->state = GAME_STATE_ENDED;
  core->unload();
  free(game);
  return 0;
}

void game_audio_set_rate(uint32_t frames_per_second) {
  if (audio_ring) audio_ring->rate = sound_decimator_set_rate(&decimator, frames_per_second);
}

void game_audio_write(const int16_t *stereo_frames, size_t count) {
  if (!audio_ring || !stereo_frames) return;
  if (decimator.factor > 1) {
    write_decimated(stereo_frames, count);
    return;
  }
  const uint32_t limited = count < SOUND_RING_FRAMES ? (uint32_t)count : SOUND_RING_FRAMES;
  sound_ring_write(audio_ring, stereo_frames, limited);
}

static void write_decimated(const int16_t *stereo_frames, size_t count) {
  int16_t fewer[SOUND_BLOCK_FRAMES * SOUND_RING_CHANNELS];
  while (count > 0) {
    const uint32_t block = count < SOUND_BLOCK_FRAMES ? (uint32_t)count : SOUND_BLOCK_FRAMES;
    const uint32_t made = sound_decimator_run(&decimator, stereo_frames, block, fewer);
    sound_ring_write(audio_ring, fewer, made);
    stereo_frames += block * SOUND_RING_CHANNELS;
    count -= block;
  }
}

static int parse_runner_options(int argc, char **argv, struct runner_options *options) {
  memset(options, 0, sizeof *options);
  if (argc < 3 || strcmp(argv[1], "--play-game")) return 1;
  options->game = argv[2];
  for (int i = 3; i + 1 < argc; i += 2) {
    if (!strcmp(argv[i], "--system")) options->system = argv[i + 1];
    else if (!strcmp(argv[i], "--saves")) options->saves = argv[i + 1];
    else if (!strcmp(argv[i], "--shared")) options->shared = argv[i + 1];
    else return 1;
  }
  return !options->system || !options->saves || !options->shared;
}

static int play_board(int argc, char **argv) {
  const int with_art = argc == 7 && !strcmp(argv[5], "--art");
  if ((argc != 5 && !with_art) || strcmp(argv[3], "--shared")) return 64;
  stop_with_parent();
  signal(SIGTERM, on_stop);
  signal(SIGINT, on_stop);
  struct game_shared *shared = map_shared(argv[4]);
  if (!shared) return 2;
  return board_play(argv[2], with_art ? argv[6] : NULL, shared, &stop_requested);
}

static struct game_shared *map_shared(const char *path) {
  const int fd = open(path, O_RDWR);
  if (fd < 0) return NULL;
  const off_t size = lseek(fd, 0, SEEK_END);
  if (size < 0 || (size_t)size < sizeof(struct game_shared)) {
    close(fd);
    return NULL;
  }
  void *memory = mmap(NULL, sizeof(struct game_shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (memory == MAP_FAILED) return NULL;
  struct game_shared *shared = memory;
  return shared->magic == GAME_SHARED_MAGIC ? shared : NULL;
}

static uint8_t *read_whole(const char *path, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  fseek(file, 0, SEEK_END);
  const long length = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t *data = length > 0 ? malloc((size_t)length) : NULL;
  const int complete = data && fread(data, 1, (size_t)length, file) == (size_t)length;
  fclose(file);
  if (!complete) {
    free(data);
    return NULL;
  }
  *size = (size_t)length;
  return data;
}

static int write_whole(const char *path, const uint8_t *data, size_t size) {
  char temporary[GAME_PATH_LIMIT * 2 + 8];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "wb");
  if (!file) return 1;
  const int wrote = fwrite(data, 1, size, file) == size && !fflush(file) &&
    !fsync(fileno(file));
  const int closed = fclose(file) == 0;
  if (!wrote || !closed) {
    unlink(temporary);
    return 1;
  }
  return rename(temporary, path);
}

static void run_loop(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options) {

  struct timespec deadline;
  clock_gettime(CLOCK_MONOTONIC, &deadline);
  while (!stop_requested) {
    if (handle_command(core, shared, options)) return;
    if (shared->state == GAME_STATE_PAUSED) {
      sleep_ms(PAUSED_SLEEP_MS);
      clock_gettime(CLOCK_MONOTONIC, &deadline);
      continue;
    }
    core->set_buttons(shared->buttons[0], shared->buttons[1]);
    shared->frame_serial++;
    __sync_synchronize();
    core->run_frame();
    publish_shape(core, shared);
    __sync_synchronize();
    shared->frame_serial++;
    shared->frames_run++;
    sleep_until(&deadline, frame_step_ns(core));
  }
}

static long long frame_step_ns(const struct game_core *core) {
  const uint32_t millihertz = core->frame_millihertz();
  return NANOSECONDS * 1000LL / (millihertz ? millihertz : 60000);
}

static int handle_command(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options) {
  const uint32_t serial = shared->command_serial;
  if (serial == shared->handled_serial) return 0;
  const enum game_command command = (enum game_command)shared->command;
  shared->handled_serial = serial;
  if (command == GAME_COMMAND_QUIT) return 1;
  if (command == GAME_COMMAND_PAUSE && shared->state != GAME_STATE_PAUSED) {
    shared->state = GAME_STATE_PAUSED;
    save_battery(core, options);
    save_place(core, shared, options);
  }
  if (command == GAME_COMMAND_RUN) shared->state = GAME_STATE_RUNNING;
  if (command == GAME_COMMAND_RESTART) {
    core->reset();
    shared->state = GAME_STATE_RUNNING;
  }
  return 0;
}

static void save_place(const struct game_core *core, struct game_shared *shared,
  const struct runner_options *options) {
  game_place_note(shared, store_place(core, options));
}

static int store_place(const struct game_core *core, const struct runner_options *options) {
  const size_t size = core->state_size();
  uint8_t *state = size ? malloc(size) : NULL;
  if (!state) {
    printf("GAMES RUNNER SAVE PLACE BYTES=%zu FAILED=1\n", size);
    return 1;
  }
  char path[GAME_PATH_LIMIT * 2];
  save_path(options, "state", path, sizeof path);
  const int failed = core->save_state(state, size) || write_whole(path, state, size);
  printf("GAMES RUNNER SAVE PLACE BYTES=%zu FAILED=%d\n", size, failed);
  free(state);
  return failed;
}

static void restore_place(const struct game_core *core, const struct runner_options *options) {
  char path[GAME_PATH_LIMIT * 2];
  save_path(options, "state", path, sizeof path);
  size_t size = 0;
  uint8_t *state = read_whole(path, &size);
  if (!state) return;
  const int failed = core->load_state(state, size);
  printf("GAMES RUNNER RESTORE PLACE BYTES=%zu FAILED=%d\n", size, failed);
  free(state);
}

static void save_battery(const struct game_core *core, const struct runner_options *options) {
  size_t size = 0;
  const uint8_t *battery = core->battery(&size);
  if (!battery || !size) return;
  char path[GAME_PATH_LIMIT * 2];
  save_path(options, "sav", path, sizeof path);
  write_whole(path, battery, size);
}

static void restore_battery(const struct game_core *core, const struct runner_options *options) {
  char path[GAME_PATH_LIMIT * 2];
  save_path(options, "sav", path, sizeof path);
  size_t size = 0;
  uint8_t *battery = read_whole(path, &size);
  if (!battery) return;
  core->restore_battery(battery, size);
  free(battery);
}

static void save_path(const struct runner_options *options, const char *suffix, char *out,
  size_t size) {
  game_file_save_path(options->game, options->saves, suffix, out, size);
}

static void on_stop(int signal_number) {
  (void)signal_number;
  stop_requested = 1;
}

static void sleep_until(struct timespec *deadline, long long step_ns) {
  long long next = (long long)deadline->tv_nsec + step_ns;
  deadline->tv_sec += (time_t)(next / NANOSECONDS);
  deadline->tv_nsec = (long)(next % NANOSECONDS);
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  const long long late = ((long long)now.tv_sec - deadline->tv_sec) * NANOSECONDS +
    (now.tv_nsec - deadline->tv_nsec);
  if (late > step_ns * LATE_FRAMES_DROPPED) {
    *deadline = now;
    return;
  }
  wait_for(deadline);
}

static void sleep_ms(int ms) {
  usleep((useconds_t)ms * 1000);
}

static void stop_with_parent(void) {
#ifdef __linux__
  prctl(PR_SET_PDEATHSIG, SIGTERM);
#endif
}

static void wait_for(const struct timespec *deadline) {
#ifdef __linux__
  while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, deadline, NULL) == EINTR) {
    if (stop_requested) return;
  }
#else
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  const long long left = ((long long)deadline->tv_sec - now.tv_sec) * NANOSECONDS +
    (deadline->tv_nsec - now.tv_nsec);
  if (left <= 0) return;
  const struct timespec pause = {(time_t)(left / NANOSECONDS), (long)(left % NANOSECONDS)};
  nanosleep(&pause, NULL);
#endif
}
