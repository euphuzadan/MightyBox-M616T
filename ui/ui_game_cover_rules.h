#ifndef FREETVBOX_UI_GAME_COVER_RULES_H
#define FREETVBOX_UI_GAME_COVER_RULES_H

#include "ui.h"

#define COVER_GAMES 6
#define COVER_GOLF 4
#define COVER_SPRITES 8
#define COVER_HERO_IMAGE 0
#define COVER_LOGO_IMAGE 1
#define COVER_ENTRANCE_SECONDS 1.0f
#define COVER_LOOP_SECONDS 5.0f
#define COVER_SCRIM_HEIGHT 190
#define COVER_SCRIM_SHARE 225
#define COVER_SCRIM_COLOUR 0x0b1117u

enum cover_curve {
  CURVE_FLASH, CURVE_FLICKER, CURVE_SHIMMER, CURVE_GLOW, CURVE_SWEEP, CURVE_BLOOM, CURVE_FALL,
};

struct cover_sprite {
  int image;
  int x;
  int y;
  enum cover_curve curve;
  float phase;
  float sharpness;
  float gain;
  int attached;
};

struct cover_spec {
  int hero_in_front;
  int hero_x;
  int hero_y;
  int logo_x;
  int logo_y;
  float drift_x;
  float drift_y;
  float bob_seconds;
  int glint_image;
  int image_count;
  struct ui_cover_need images[UI_COVER_IMAGES];
  int sprite_count;
  struct cover_sprite sprites[COVER_SPRITES];
};

struct cover_point {
  float x;
  float y;
};

struct cover_logo_pose {
  int shown;
  float drop;
  float scale_x;
  float scale_y;
  float flash;
};

const struct cover_spec *cover_spec_of(int game);
float cover_loop_gate(float loop_seconds);
struct cover_point cover_hero_offset(const struct cover_spec *spec, float seconds);
float cover_hero_opacity(float seconds);
struct cover_logo_pose cover_logo_pose(int logo_bottom, float seconds);
float cover_burst_opacity(float seconds);
float cover_sprite_opacity(const struct cover_sprite *sprite, float loop_seconds);
struct cover_point cover_sprite_centre(const struct cover_sprite *sprite, float loop_seconds);
float cover_shine_left(int logo_width, float loop_seconds);

#endif
