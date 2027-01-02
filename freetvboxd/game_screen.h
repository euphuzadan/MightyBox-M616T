#ifndef FREETVBOX_GAME_SCREEN_H
#define FREETVBOX_GAME_SCREEN_H

#include <stddef.h>
#include <stdint.h>
#include "game_files.h"
#include "ui.h"

struct game_rect {
  int x;
  int y;
  int width;
  int height;
  int factor;
  int across;
  int down;
};

#define GAME_BACKDROP_WIDTH 32
#define GAME_BACKDROP_HEIGHT 18
#define GAME_EDGE_LIMIT 4
#define GAME_BACKDROP_SURFACE_WIDTH 240
#define GAME_BACKDROP_SURFACE_HEIGHT 135

struct game_backdrop {
  int ready;
  int cells[GAME_BACKDROP_HEIGHT][GAME_BACKDROP_WIDTH][3];
};

uint32_t game_button_of(enum game_system system, enum ui_key key);
uint32_t game_pad_buttons(enum game_system system, uint32_t pad_buttons);
int game_pad_newly_pressed(uint32_t pad_buttons, uint32_t *held_before);
uint32_t game_remote_buttons(enum game_system system);
uint32_t game_controller_buttons_missing(enum game_system system);
int game_needs_controller(enum game_system system);
struct game_rect game_screen_rect(int screen_width, int screen_height, int frame_width,
  int frame_height, int pixel_width, int pixel_height);
struct game_rect game_screen_fill_rect(int screen_width, int screen_height, int frame_width,
  int frame_height, int pixel_width, int pixel_height);
struct game_rect game_screen_prescale(const struct game_rect *shown, int frame_width,
  int frame_height);
int game_screen_edges(const struct game_rect *shown, int screen_width, int screen_height,
  struct game_rect edges[GAME_EDGE_LIMIT]);
struct game_rect game_backdrop_source(const struct game_rect *edge, int screen_width,
  int screen_height);
void game_backdrop_update(struct game_backdrop *backdrop, const uint32_t *pixels, int frame_width,
  int frame_height);
void game_backdrop_paint(const struct game_backdrop *backdrop, uint8_t *memory, uint32_t pitch);
void game_screen_blend(uint32_t *out, const uint32_t *previous, const uint32_t *current,
  size_t count);
void game_screen_scale(uint8_t *layer, uint32_t pitch, const struct game_rect *rect,
  const uint32_t *pixels, int frame_width, int frame_height);

#endif
