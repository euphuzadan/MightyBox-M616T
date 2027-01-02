#ifndef FREETVBOX_GAME_SHARED_H
#define FREETVBOX_GAME_SHARED_H

#include <stdint.h>
#include "sound_ring.h"

#define GAME_SHARED_PATH "/tmp/freetvbox-game.shared"
#define GAME_SHARED_MAGIC 0x46544256U
#define GAME_PLAYERS 2
#define GAME_FRAME_WIDTH 640
#define GAME_FRAME_HEIGHT 576
#define GAME_BOARD_WIDTH_LIMIT 1920
#define GAME_BOARD_HEIGHT_LIMIT 1080
#define GAME_BOARD_SLOTS 2
#define GAME_BOARD_STATE_BYTES 4096
#define GAME_BOARD_EVENTS 64
#define GAME_BOARD_KEYS 64
#define GAME_BOARD_KEY_CODE 0xffU
#define GAME_BOARD_KEY_RELEASED 0x100U
#define GAME_BOARD_KEY_SENDS_RELEASE 0x200U
#define GAME_BOARD_KEY_HELD 0x400U
#define GAME_BOARD_HINT_SHIFT 0x1U
#define GAME_BOARD_ANNOUNCER 0x2U
#define GAME_BOARD_NOT_READING 0xffffffffU

enum game_command {
  GAME_COMMAND_RUN, GAME_COMMAND_PAUSE, GAME_COMMAND_RESTART, GAME_COMMAND_QUIT,
  GAME_COMMAND_NEXT_STAGE,
};
enum game_state {
  GAME_STATE_STARTING, GAME_STATE_RUNNING, GAME_STATE_PAUSED, GAME_STATE_FAILED, GAME_STATE_ENDED,
};

enum game_board_key {
  GAME_BOARD_KEY_OK, GAME_BOARD_KEY_LEFT, GAME_BOARD_KEY_RIGHT, GAME_BOARD_KEY_UP,
  GAME_BOARD_KEY_DOWN, GAME_BOARD_KEY_VOICE_SKIPPED,
};

enum game_button {
  GAME_BUTTON_UP = 1 << 0,
  GAME_BUTTON_DOWN = 1 << 1,
  GAME_BUTTON_LEFT = 1 << 2,
  GAME_BUTTON_RIGHT = 1 << 3,
  GAME_BUTTON_A = 1 << 4,
  GAME_BUTTON_B = 1 << 5,
  GAME_BUTTON_START = 1 << 6,
  GAME_BUTTON_SELECT = 1 << 7,
  GAME_BUTTON_X = 1 << 8,
  GAME_BUTTON_Y = 1 << 9,
  GAME_BUTTON_L = 1 << 10,
  GAME_BUTTON_R = 1 << 11,
  GAME_BUTTON_L2 = 1 << 12,
  GAME_BUTTON_R2 = 1 << 13,
};

struct game_board {
  volatile uint32_t width;
  volatile uint32_t height;
  volatile uint32_t refresh;
  volatile uint32_t keys_written;
  volatile int32_t best;
  volatile uint32_t hints_seen;
  volatile uint32_t difficulty;
  volatile uint32_t front;
  volatile uint32_t reading;
  volatile uint32_t frames;
  volatile uint32_t frame_refresh;
  volatile uint32_t render_us;
  volatile uint32_t state_serial;
  volatile uint32_t state_refresh;
  volatile uint32_t state_keys;
  volatile uint32_t events_written;
  uint32_t events[GAME_BOARD_EVENTS];
  uint32_t keys[GAME_BOARD_KEYS];
  uint8_t state[GAME_BOARD_STATE_BYTES];
  uint32_t pixels[GAME_BOARD_SLOTS][GAME_BOARD_WIDTH_LIMIT * GAME_BOARD_HEIGHT_LIMIT];
};

struct game_shared {
  uint32_t magic;
  volatile uint32_t state;
  volatile uint32_t command;
  volatile uint32_t command_serial;
  volatile uint32_t handled_serial;
  volatile uint32_t buttons[GAME_PLAYERS];
  volatile uint32_t frame_serial;
  volatile uint32_t width;
  volatile uint32_t height;
  volatile uint32_t frames_run;
  volatile uint32_t pixel_width;
  volatile uint32_t pixel_height;
  volatile uint32_t place;
  volatile uint32_t place_serial;
  volatile uint32_t saved_serial;
  uint32_t pixels[GAME_FRAME_WIDTH * GAME_FRAME_HEIGHT];
  struct sound_ring audio;
  struct game_board board;
  volatile uint32_t quick_notice, menu_flags, menu_action;
  volatile uint32_t cheat_seq, cheat_mask;
  volatile char cheat_code[16*17];
  volatile uint32_t core_mhz;
};

#endif
