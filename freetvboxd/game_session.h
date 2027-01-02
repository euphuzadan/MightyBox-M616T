#ifndef FREETVBOX_GAME_SESSION_H
#define FREETVBOX_GAME_SESSION_H

#include <stddef.h>
#include <stdint.h>
#include "game_files.h"
#include "game_place.h"
#include "game_shared.h"

#define GAME_SESSION_BUTTONS 8

int game_network_save_directory(const char *root, const char *path, char *out, size_t size);

struct game_frame {
  const uint32_t *pixels;
  int width;
  int height;
  int pixel_width;
  int pixel_height;
};

struct game_board_frame {
  const uint32_t *pixels;
  int width;
  int height;
  uint32_t render_us;
  uint32_t refresh;
};

int game_session_start(const char *path, enum game_system system);
int game_session_start_board(const char *game, int width, int height, int best,
  uint32_t hints_seen, uint32_t difficulty, const char *art_directory);
void game_session_board_key(uint32_t key);
void game_session_board_best(int best);
void game_session_board_difficulty(uint32_t difficulty);
int game_session_board_newest(struct game_board_frame *frame);
void game_session_board_refresh(uint32_t refresh);
int game_session_board_frame(struct game_board_frame *frame, uint32_t wanted_refresh,
  int (*keep_waiting)(void));
void game_session_board_frame_done(void);
int game_session_board_state(void *out, size_t size);
void game_session_board_timing(int *refreshes, int *keys_waiting);
uint32_t game_session_board_events_written(void);
int game_session_board_events(uint32_t *seen, uint32_t *events);
int game_session_board_drawn(void);
int game_session_board_stalled(void);
void game_session_kill(void);
void game_session_pause(int paused);
void game_session_restart(void);
void game_session_next_stage(void);
enum game_place game_session_stop(void);
enum game_place game_session_place(void);
void game_session_press(uint32_t button);
void game_session_cheats(unsigned mask,const char *code);
void game_session_menu(unsigned action,unsigned flags);
uint32_t game_quick_notice(void);
int game_session_hold_until(uint32_t button, int64_t until_ms);
void game_session_lift(uint32_t button);
void game_session_hold(uint32_t first_player, uint32_t second_player);
void game_session_release_due(void);
int game_session_frame(struct game_frame *frame);
unsigned game_session_mhz(void);
int game_session_drawn(void);
int game_session_failed(void);

#endif
