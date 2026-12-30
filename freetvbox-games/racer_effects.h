#ifndef FREETVBOX_RACER_EFFECTS_H
#define FREETVBOX_RACER_EFFECTS_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"

#define RACER_DIVE_FRAMES 6
#define RACER_DOME_LOOKS 4
#define RACER_DOME_BREAK_LOOKS 5

enum racer_piece_kind { RACER_PIECE_WOOD, RACER_PIECE_TAR, RACER_PIECE_KINDS };

struct racer_piece {
  int kind;
  int look;
  float x;
  float y;
  float size;
  int dim;
};

enum racer_grit { RACER_GRIT_SAND, RACER_GRIT_SPRAY, RACER_GRIT_DIRT, RACER_GRIT_GRAVEL,
  RACER_GRIT_SNOW, RACER_GRIT_SMOKE, RACER_GRITS };

struct racer_grit_colours {
  uint32_t dust;
  uint32_t grain;
  uint32_t light;
  uint32_t fleck;
};

struct racer_kick {
  enum racer_grit grit;
  float x;
  float y;
  float side;
  float size;
  int clock_ms;
  int since_ms;
  int until_ms;
  int detailed;
  int dim;
  struct racer_grit_colours colours;
};

struct racer_pit {
  float far_y;
  float near_y;
  float far_centre;
  float far_half;
  float near_centre;
  float near_half;
  float wall_rows;
  int clock_ms;
  int detailed;
  int textured;
  int rock;
  int dim;
  uint32_t ground;
  uint32_t road;
  uint32_t edge;
};

struct racer_drop {
  float x;
  float y;
  float size;
  float spent;
  int detailed;
  int rock;
  int dim;
  uint32_t ground;
  uint32_t edge;
};

struct racer_dive {
  int look;
  float centre;
  float bottom;
  float car_width;
  int dim;
};

extern const struct racer_grit_colours racer_grit_looks[RACER_GRITS];

int racer_effects_load(const uint8_t *bytes, size_t size, const char *cells);
void racer_effects_free(void);
const struct sprite_image *racer_effects_strip(int ice);
int racer_effects_dive(const struct sprite_frame *frame, const struct racer_dive *dive);
int racer_effects_kick_ms(enum racer_grit grit);
void racer_effects_kick(const struct sprite_frame *frame, const struct racer_kick *kick);
float racer_effects_wall_rows(float far_y, float near_y, float far_half, int detailed);
void racer_effects_pit(const struct sprite_frame *frame, const struct racer_pit *pit);
int racer_effects_piece(const struct sprite_frame *frame, const struct racer_piece *piece);
const struct sprite_image *racer_effects_dome(int look);
const struct sprite_image *racer_effects_dome_break(int look);
void racer_effects_drop(const struct sprite_frame *frame, const struct racer_drop *drop);

#endif
