#ifndef FREETVBOX_GOLF_BOARD_H
#define FREETVBOX_GOLF_BOARD_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"
#include "ui_golf_match.h"

enum golf_tile { GOLF_TILE_FELT, GOLF_TILE_SAND, GOLF_TILE_WATER, GOLF_TILES };

struct golf_art_files {
  const uint8_t *carpet;
  size_t carpet_size;
  const uint8_t *tiles[GOLF_TILES];
  size_t tile_sizes[GOLF_TILES];
  const uint8_t *sprites;
  size_t sprites_size;
  const char *cells;
  const uint8_t *marks;
  size_t marks_size;
  const char *mark_cells;
  const uint8_t *titles;
  size_t titles_size;
  const char *title_cells;
};

int golf_board_start(int width, int height, struct golf_art_files *art);
void golf_board_restart(void);
void golf_board_start_hole(int hole);
void golf_board_press_turn(float step);
void golf_board_hold_turn(float step);
void golf_board_release_turn(float step);
void golf_board_end_turn(void);
unsigned golf_board_press(void);
unsigned golf_board_advance(int elapsed_ms);
void golf_board_draw(const struct sprite_frame *frame, int elapsed_ms);
const struct golf_game *golf_board_game(void);
const struct golf_match *golf_board_match(void);
struct golf_game *golf_board_stage(void);
uint32_t golf_board_composite_us(void);
int golf_board_has_art(void);
void golf_board_stop(void);
void golf_board_announcer(int on);
void golf_board_voice_skipped(void);

#endif
