#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "game_shared.h"
#ifndef ONE_PLAYER_LAYOUT
#include "bt_pad_report.h"
#include "game_files.h"
#include "game_screen.h"
#endif

#define BRIGHT 0x60
#define BLOCK 8
#define START_WAIT_MS 60000
#define FRAMES_TO_SETTLE 6
#define START_TRIES 200
#define COUNTS 256
#define COUNTS_IN_BANDS 128
#define LOOK_TRIES 20000
#define TRACE_TRIES 400000
#define PLACE_AFTER_FRAMES 200
#define REFUSED_STATUS 2

struct picture {
  uint32_t player[2];
  uint32_t counter;
  uint64_t whole;
};

static struct game_shared *shared;
static pid_t runner;
static const char *system_flag;

static int start(const char *program, const char *game, const char *saves, const char *path);
static void stop(void);
static int wait_for_frames(uint32_t frames);
static int look(struct picture *out);
static int decode(const uint32_t *pixels, int width, int height, struct picture *out);
static int decode_tiles(const uint32_t *pixels, int width, int height, struct picture *out);
static int decode_bands(const uint32_t *pixels, int width, int height, struct picture *out);
static int bright(uint32_t pixel);
static int check_refusal(void);
static int trace(void);
static int keep_place(void);
static void send(enum game_command command);
static void sleep_ms(int ms);

#ifndef ONE_PLAYER_LAYOUT
static int check_buttons(void);
static int press(uint32_t first_pad, uint32_t second_pad, struct picture *out);
#endif

int main(int argc, char **argv) {
  if (argc != 7) return 64;
  const char *step = argv[1];
  system_flag = argv[4];
  if (start(argv[2], argv[3], argv[5], argv[6])) return 1;
  int failed = 1;
  if (!strcmp(step, "refuse")) return check_refusal();
#ifndef ONE_PLAYER_LAYOUT
  if (!strcmp(step, "buttons")) failed = check_buttons();
#endif
  if (!strcmp(step, "trace")) failed = trace();
  if (!strcmp(step, "place")) failed = keep_place();
  stop();
  return failed;
}

static int start(const char *program, const char *game, const char *saves, const char *path) {
  const int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
  if (fd < 0 || ftruncate(fd, sizeof *shared)) return 1;
  shared = mmap(NULL, sizeof *shared, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (shared == MAP_FAILED) return 1;
  shared->magic = GAME_SHARED_MAGIC;
  runner = fork();
  if (runner == 0) {
    const int log = open("/dev/null", O_WRONLY);
    dup2(log, 1);
    dup2(log, 2);
    execl(program, program, "--play-game", game, "--system", system_flag, "--saves", saves,
      "--shared", path, (char *)NULL);
    _exit(127);
  }
  return runner < 0;
}

static void stop(void) {
  send(GAME_COMMAND_QUIT);
  waitpid(runner, NULL, 0);
}

static int check_refusal(void) {
  int status = 0;
  for (int waited = 0; waited < START_WAIT_MS; waited += 50) {
    if (waitpid(runner, &status, WNOHANG) == runner) {
      const int refused = WIFEXITED(status) && WEXITSTATUS(status) == REFUSED_STATUS;
      printf("%s: %s\n", system_flag, refused ? "refused" : "ended in another way");
      return !refused;
    }
    if (shared->state == GAME_STATE_RUNNING) break;
    sleep_ms(50);
  }
  kill(runner, SIGKILL);
  waitpid(runner, NULL, 0);
  printf("%s: FAIL a program with another layout runs\n", system_flag);
  return 1;
}

#ifndef ONE_PLAYER_LAYOUT
static int check_buttons(void) {
  static const enum bt_pad_button positions[] = {BT_PAD_UP, BT_PAD_DOWN, BT_PAD_LEFT, BT_PAD_RIGHT,
    BT_PAD_SOUTH, BT_PAD_EAST, BT_PAD_WEST, BT_PAD_NORTH, BT_PAD_L1, BT_PAD_R1, BT_PAD_START,
    BT_PAD_SELECT};
  const enum game_system system = game_system_from_flag(system_flag);
  const int two_players = game_system_second_player(system);
  uint32_t seen = 0;
  int shown = 0;
  struct picture picture = {0};
  for (int tries = 0; tries < START_TRIES && picture.counter < 2; tries++) press(0, 0, &picture);
  if (picture.counter < 2 || press(0, 0, &picture) || picture.player[0] || picture.player[1]) {
    printf("%s: FAIL a button shows at rest %x %x\n", system_flag, picture.player[0],
      picture.player[1]);
    return 1;
  }
  for (size_t i = 0; i < sizeof positions / sizeof positions[0]; i++) {
    const uint32_t button = 1u << positions[i];
    struct picture first;
    struct picture second;
    struct picture both;
    const uint32_t other = 1u << (positions[i] == BT_PAD_UP ? BT_PAD_LEFT : BT_PAD_UP);
    if (press(button, 0, &first) || press(0, button, &second) || press(other, button, &both)) {
      printf("%s: FAIL no picture\n", system_flag);
      return 1;
    }
    const int alone = !first.player[1] && !second.player[0];
    const int same = !two_players || first.player[0] == second.player[1];
    const int together = !two_players || (both.player[1] == second.player[1] &&
      both.player[0] && both.player[0] != both.player[1]);
    const int fresh = i >= 4 || (first.player[0] && !(first.player[0] & seen));
    seen |= first.player[0];
    shown += first.player[0] != 0;
    if (alone && same && together && fresh) continue;
    printf("%s: FAIL position %d: pad 1 shows %x %x, pad 2 shows %x %x, both %x %x\n", system_flag,
      (int)positions[i], first.player[0], first.player[1], second.player[0], second.player[1],
      both.player[0], both.player[1]);
    return 1;
  }
  printf("%s: %d of 12 buttons show, the same for both players\n", system_flag, shown);
  return shown < 5;
}

static int press(uint32_t first_pad, uint32_t second_pad, struct picture *out) {
  const enum game_system system = game_system_from_flag(system_flag);
  shared->buttons[0] = game_pad_buttons(system, first_pad);
  shared->buttons[1] = game_system_second_player(system) ? game_pad_buttons(system, second_pad) : 0;
  return wait_for_frames(FRAMES_TO_SETTLE) || look(out);
}
#endif

static int trace(void) {
  static uint8_t seen[COUNTS];
  const int wanted = strcmp(system_flag, "a26") ? COUNTS : COUNTS_IN_BANDS;
  int pictures = 0;
  if (wait_for_frames(FRAMES_TO_SETTLE)) return 1;
  for (int tries = 0; pictures < wanted && tries < TRACE_TRIES; tries++) {
    struct picture picture;
    if (!look(&picture) && !seen[picture.counter]) {
      seen[picture.counter] = 1;
      printf("%u %llx\n", picture.counter, (unsigned long long)picture.whole);
      pictures++;
    }
    usleep(500);
  }
  return pictures < wanted;
}

static int keep_place(void) {
  if (wait_for_frames(PLACE_AFTER_FRAMES)) return 1;
  send(GAME_COMMAND_PAUSE);
  for (int waited = 0; waited < START_WAIT_MS && !shared->saved_serial; waited += 50) sleep_ms(50);
  return !shared->saved_serial;
}

static int wait_for_frames(uint32_t frames) {
  for (int waited = 0; shared->state != GAME_STATE_RUNNING; waited += 5) {
    if (waited > START_WAIT_MS || shared->state == GAME_STATE_FAILED) return 1;
    sleep_ms(5);
  }
  const uint32_t from = shared->frames_run;
  for (int waited = 0; shared->frames_run - from < frames; waited += 2) {
    if (waited > START_WAIT_MS) return 1;
    sleep_ms(2);
  }
  return 0;
}

static int look(struct picture *out) {
  static uint32_t pixels[GAME_FRAME_WIDTH * GAME_FRAME_HEIGHT];
  for (int tries = 0; tries < LOOK_TRIES; tries++) {
    const uint32_t serial = shared->frame_serial;
    __sync_synchronize();
    const int width = (int)shared->width;
    const int height = (int)shared->height;
    if (!(serial & 1) && width > 0 && height > 0) {
      memcpy(pixels, shared->pixels, sizeof pixels[0] * (size_t)(width * height));
      __sync_synchronize();
      if (shared->frame_serial == serial) return decode(pixels, width, height, out);
    }
    usleep(200);
  }
  return 1;
}

static int decode(const uint32_t *pixels, int width, int height, struct picture *out) {
  *out = (struct picture){.whole = 14695981039346656037ull};
  for (int i = 0; i < width * height; i++) {
    out->whole = (out->whole ^ (pixels[i] & 0xffffff)) * 1099511628211ull;
  }
  if (!strcmp(system_flag, "a26")) return decode_bands(pixels, width, height, out);
  return decode_tiles(pixels, width, height, out);
}

static int decode_tiles(const uint32_t *pixels, int width, int height, struct picture *out) {
  const int snes = !strcmp(system_flag, "snes");
  const int sms = !strcmp(system_flag, "sms");
  const int top = !strcmp(system_flag, "nes") && height < 240 ? 60 : 68;
  const int each = snes ? 16 : sms ? 6 : 8;
  if (top + 2 * BLOCK >= height) return 1;
  for (int bit = 0; bit < 2 * each; bit++) {
    const int on = bright(pixels[top * width + bit * BLOCK + BLOCK / 2]);
    out->player[bit / each] |= (uint32_t)on << bit % each;
  }
  for (int bit = 0; bit < BLOCK; bit++) {
    const uint32_t pixel = pixels[(top + 2 * BLOCK) * width + bit * BLOCK + BLOCK / 2];
    out->counter |= (uint32_t)bright(pixel) << bit;
  }
  return 0;
}

static int decode_bands(const uint32_t *pixels, int width, int height, struct picture *out) {
  int top = -1;
  for (int y = 0; y < height; y++) {
    const uint32_t pixel = pixels[y * width + width / 2];
    if ((pixel >> 16 & 0xff) > BRIGHT && (pixel & 0xff) < (pixel >> 16 & 0xff) / 2 + 40) top = y + 1;
  }
  if (top < 0 || top + 23 * BLOCK > height) return 1;
  uint32_t bits = 0;
  for (int bit = 0; bit < 23; bit++) {
    const uint32_t pixel = pixels[(top + bit * BLOCK + BLOCK / 2) * width + width / 2];
    bits |= (uint32_t)bright(pixel) << bit;
  }
  out->player[0] = (bits >> 4 & 0xf) | (bits >> 9 & 1) << 4;
  out->player[1] = (bits & 0xf) | (bits >> 8 & 1) << 4;
  out->counter = bits >> 16 & 0x7f;
  return 0;
}

static int bright(uint32_t pixel) {
  return (pixel >> 8 & 0xff) > BRIGHT && (pixel & 0xff) > BRIGHT;
}

static void send(enum game_command command) {
  shared->command = command;
  shared->command_serial++;
}

static void sleep_ms(int ms) {
  usleep((useconds_t)ms * 1000);
}
