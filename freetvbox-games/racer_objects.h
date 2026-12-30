#ifndef FREETVBOX_RACER_OBJECTS_H
#define FREETVBOX_RACER_OBJECTS_H

#include <stddef.h>
#include <stdint.h>
#include "racer_paint.h"
#include "racer_shadow.h"
#include "sprite_core.h"
#include "ui_racer_rules.h"

#define RACER_OBJECT_LEVELS 5
#define RACER_LEAN_STEPS 4
#define RACER_CRASH_FRAMES 5
#define RACER_STAR_LOOKS 3
#define RACER_FLAME_PHASES 4
#define RACER_PRIZE_FRAMES 4
#define RACER_USED_FRAME_SHARE 150

enum racer_object {
  RACER_OBJECT_BLUE_CAR, RACER_OBJECT_ORANGE_CAR, RACER_OBJECT_SAND, RACER_OBJECT_ICE,
  RACER_OBJECT_LOG, RACER_OBJECT_CONE, RACER_OBJECT_BARRIER, RACER_OBJECT_CHIP,
  RACER_OBJECT_RAMP, RACER_OBJECT_CHEVRON, RACER_OBJECTS,
};

enum racer_crash_look { RACER_CRASH_SPIN, RACER_CRASH_SKID, RACER_CRASH_FLIP, RACER_CRASH_LOOKS };

enum racer_shade { RACER_SHADE_NONE, RACER_SHADE_FAR, RACER_SHADES };

struct racer_car_dress {
  int paint;
  int light;
};

struct racer_exhausts {
  float left;
  float right;
  float mouth;
  float flame_width;
};

struct racer_lamps {
  float left_from;
  float left_to;
  float right_from;
  float right_to;
  float top;
  float bottom;
};

int racer_objects_load(const uint8_t *bytes, size_t size, const char *cells);
int racer_objects_light(void);
int racer_objects_paint(void);
int racer_objects_paints(void);
int racer_objects_dress_car(struct sprite_image *out, const struct sprite_image *from,
  enum racer_object object, struct racer_car_dress dress);
int racer_objects_whole_width(enum racer_object object);
size_t racer_objects_lit_bytes(void);
void racer_objects_free(void);
int racer_objects_ready(void);
float racer_objects_aspect(enum racer_object object);
void racer_objects_draw(const struct sprite_frame *frame, enum racer_object object,
  struct sprite_area area, enum racer_shade shade, int opacity);
const struct sprite_image *racer_objects_image(enum racer_object object, float width,
  enum racer_shade shade);
const struct racer_lamps *racer_objects_lamps(enum racer_object object);
const struct racer_lamps *racer_objects_player_lamps(void);
void racer_objects_draw_car(const struct sprite_frame *frame, enum racer_object object,
  struct sprite_area area, struct racer_car_dress dress);
const struct sprite_image *racer_objects_glow(float side);
void racer_objects_put(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_area area, int opacity);
const struct sprite_image *racer_objects_player(int lean, int light);
const struct sprite_image *racer_objects_charged_player(int lean, int light);
const struct sprite_image *racer_objects_flame(struct racer_flame flame);
const struct racer_exhausts *racer_objects_player_exhausts(void);
const struct sprite_image *racer_objects_crash(enum racer_crash_look look, int frame, int light);
int racer_objects_crash_ground(enum racer_crash_look look, const struct sprite_image *image);
const struct sprite_image *racer_objects_star(int look);
const struct sprite_image *racer_objects_sky_body(int light);
const struct sprite_image *racer_objects_prize(int prize, int frame, float width);
const struct racer_shadow *racer_objects_shadow(enum racer_object object);
const struct racer_shadow *racer_objects_player_shadow(int lean);
const struct racer_shadow *racer_objects_crash_shadow(enum racer_crash_look look, int frame);
const struct racer_shadow *racer_objects_prize_shadow(int prize, int frame);
size_t racer_objects_shadow_bytes(void);
const struct sprite_image *racer_objects_gear_key(int gear);
const struct sprite_image *racer_objects_gate(void);
const struct sprite_image *racer_objects_knob(void);
const struct sprite_image *racer_objects_speed_frame(int used);

#endif
