#ifndef FREETVBOX_PRETEND_LIBRARY_H
#define FREETVBOX_PRETEND_LIBRARY_H

#include <stdint.h>

#define LIBRARY_1080P50 13
#define LIBRARY_720P50 11

enum library_rule {
  LIBRARY_MEMORY_RULE = 1 << 0,
  LIBRARY_4K_RULE = 1 << 1,
  LIBRARY_SOUND_RULE = 1 << 2,
  LIBRARY_WINDOW_RULE = 1 << 3,
  LIBRARY_EVERY_RULE = 15,
};

enum library_call {
  LIBRARY_ADD_INPUT,
  LIBRARY_OPEN_SECOND,
  LIBRARY_OPEN_WINDOW,
  LIBRARY_START_SECOND,
  LIBRARY_START_MAIN,
  LIBRARY_START_SOUND,
  LIBRARY_OPEN_MOSAIC,
  LIBRARY_HD_OPEN,
  LIBRARY_CALLS,
};

struct library_sight {
  int decoders;
  int windows;
  int channels;
  int clocks;
  int tiles;
  int second;
  int second_goes_on;
  int main_goes_on;
  int main_width;
  int large_pid;
  int corner_pid;
  int pids[2];
  int bands[2];
  uint32_t codecs[2];
  uint16_t corner_rect[4];
  int corner_on_top;
  int sound_pid;
  int sound_wired;
  int main_openings;
  int second_openings;
  int second_switched_off;
  int sync_is_whole;
  int makers_starts;
  int refusals;
  int muted;
  int see_through;
  int bare_corner;
  const char *fault;
};

void library_begin(void);
void library_rules(unsigned rules);
void library_refuse(enum library_call call, int after);
void library_look(struct library_sight *sight);
void library_shows(int tv_system);
void library_silence(int on);
void library_stop_picture(int second);
void library_hide_second(int on);
void library_shake_second(int from_ms, int to_ms);
void library_main_comes_after(int milliseconds);
int library_small_picture_stands(void);
void library_new_tv(void);
void library_cover_is_drawn(int on);
void library_two_sound_decoders(void);
void library_play_start(uint32_t band, const void *information);
void library_play_stop(void);
void library_main_status(uint32_t *words);
uint32_t library_live_pts(void);
const char *library_trace(void);
void library_forget_trace(void);
void *library_function(const char *name);

#endif
