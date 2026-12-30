#ifndef FREETVBOX_UI_RACER_LOOK_H
#define FREETVBOX_UI_RACER_LOOK_H

#include <stdint.h>
#include "ui_racer_rules.h"

#define RACER_MOCK_WIDTH 1350.0f
#define RACER_ROAD_GAP 21.0f
#define RACER_ROAD_LIGHT 0x212c37
#define RACER_ROAD_DARK_SHARE 150
#define RACER_WHEEL_COLOUR 0x06090c
#define RACER_CABIN_TINT 140
#define RACER_NIGHT_BODY_SHARE 102
#define RACER_FAR_DIM_SHARE 77
#define RACER_SUN_COLOUR 0xd3ac3e
#define RACER_DUSK_SUN 0xe07a3a
#define RACER_MOON_COLOUR 0xdfe6ee
#define RACER_STAR_COLOUR 0xc9d3dc
#define RACER_SEA_COLOUR 0x1f6f78
#define RACER_SAND_PATCH 0xdcb66c
#define RACER_ICE_PATCH 0xa9d8f2
#define RACER_LOG_COLOUR 0xa8692f
#define RACER_WINDOW_COLOUR 0xf5c542
#define RACER_DASH_SHARE 0.05f
#define RACER_SAND_SHARE 0.3f
#define RACER_SKY_SHIFT 130.0f
#define RACER_SKY_WRAP 200.0f
#define RACER_BODY_X 965.0f
#define RACER_BODY_Y 55.0f
#define RACER_SUN_SIZE 84.0f
#define RACER_MOON_SIZE 64.0f
#define RACER_STAR_SIZE 8.0f
#define RACER_SEA_HEIGHT 26.0f
#define RACER_PLAYER_LIFT 26.0f
#define RACER_JUMP_LIFT 70.0f
#define RACER_SHADOW_COLOUR 0x05080b
#define RACER_SHARD_HIGHEST 180.0f
#define RACER_PLAIN_SHADOW_OPA 200
#define RACER_PLAIN_MOON_SHADOW_OPA 90
#define RACER_CHIP_SIZE 80.0f
#define RACER_LEAN_PER_TILT 2.5f
#define RACER_CRASH_TILT 9.0f
#define RACER_CRASH_LEAN 30.0f
#define RACER_CRASH_SQUASH 0.3f
#define RACER_LANDING_SQUASH 0.2f
#define RACER_SHARD_REACH 200.0f
#define RACER_SHARD_COUNT 6
#define RACER_BLINK_STEP_MS 100
#define RACER_TOAST_MS 700
#define RACER_TOAST_RISE 40.0f
#define RACER_TOAST_X 315.0f
#define RACER_TOAST_Y 520.0f
#define RACER_PILL_HEIGHT 64.0f
#define RACER_PILL_PAD 28.0f
#define RACER_PILL_CHIP 22.0f
#define RACER_PILL_Y 40.0f
#define RACER_COLOUR_STEPS 12
#define RACER_PROP_METRES 30.0f
#define RACER_PROP_X 1.85f
#define RACER_PROPS_A_SIDE 4
#define RACER_RAMP_BARS 3
#define RACER_DASH_METRES 6.0f
#define RACER_DASH_REACH 60.0f
#define RACER_DASH_TOUR 4
#define RACER_GAP_EDGE_CHIPS 6
#define RACER_CONE_METRES 6.0f
#define RACER_ARROW_SECONDS 2.0f
#define RACER_PATCH_PARTS 3
#define RACER_MOST_SHAPES 128
#define RACER_GATE_X 36.0f
#define RACER_GATE_TOP 36.0f
#define RACER_GATE_WIDTH 144.0f
#define RACER_GATE_HEIGHT 151.0f
#define RACER_GATE_RADIUS 18.0f
#define RACER_GATE_GAP 15.0f
#define RACER_KNOB 32.0f
#define RACER_KNOB_RIM_PX 2
#define RACER_SLOTS 4
#define RACER_GATE_FONT_PX 22
#define RACER_GEAR_CURRENT 57.0f
#define RACER_GEAR_RADIUS 9.0f
#define RACER_GEAR_CURRENT_FONT_PX 30
#define RACER_GATE_SLOT 0x0b1117
#define RACER_GATE_KNOB 0xdfe6ee
#define RACER_GATE_KNOB_RIM 0x0b1117
#define RACER_SPEED_TOP (RACER_GATE_TOP + RACER_GEAR_CURRENT + 12.0f)
#define RACER_SPEED_WIDTH 216.0f
#define RACER_SPEED_HEIGHT 54.0f
#define RACER_SPEED_PAD 21.0f
#define RACER_SPEED_FONT_PX 24.4f
#define RACER_SPEED_EVERY_MS 100
#define RACER_PIECE_FACE_LIFT 0.4f
#define RACER_RATE_GAP 12.0f
#define RACER_RATE_PAD 18.0f
#define RACER_SHIFT_HINT_MS 4000
#define RACER_SHIFT_HINT_FADE_MS 400
#define RACER_SHIELD_COLOUR 0xbff3ff
#define RACER_PRIZE_NAVY 0x1b2a4a
#define RACER_SHIELD_STEP_MS 80
#define RACER_SHIELD_FRAMES 4
#define RACER_SHIELD_SIDES 6
#define RACER_SHIELD_ARCS 4
#define RACER_SHIELD_ARC_LINES 4
#define RACER_SHIELD_LINES (RACER_SHIELD_SIDES + RACER_SHIELD_ARCS * RACER_SHIELD_ARC_LINES)
#define RACER_SHIELD_SPARKS 6
#define RACER_SHIELD_LINE_SHARE 0.014f
#define RACER_PRIZE_SCALE 1.4f
#define RACER_DOME_FOOT 0.966f
#define RACER_DOME_BREAK_SCALE 1.1f
#define RACER_SHIELD_BODY 0x1fd0ff
#define RACER_FLAME_WIDTH 0.13f
#define RACER_FLAME_LENGTH 0.5f
#define RACER_FLAME_GLOW 1.8f
#define RACER_FLAME_GLOW_OPA 90
#define RACER_FLAME_CORE 0.55f
#define RACER_FLAME_TIP 0.25f
#define RACER_BRAKE_GLOW_OPA 170
#define RACER_SMOKE_COLOUR 0xe4e7ea
#define RACER_SMOKE_PUFFS 3
#define RACER_SMOKE_MS 420
#define RACER_SMOKE_OPA 220
#define RACER_HILL_COUNT 10
#define RACER_STAR_COUNT 7

struct racer_flame_shape {
  float length;
  float width;
};

struct racer_hill {
  float x;
  float width;
  float height;
  uint8_t tone;
};

struct racer_shard {
  float x;
  float y;
  float size;
  uint32_t colour;
};

struct racer_land_look {
  uint32_t ground_dark;
  uint32_t ground_light;
  uint32_t hill_near;
  uint32_t hill_far;
  uint32_t hill_accent;
  uint32_t verge;
  uint32_t prop;
  uint32_t prop_top;
};

extern const struct racer_hill racer_hills[RACER_HILL_COUNT];
extern const float racer_stars[RACER_STAR_COUNT][2];
extern const struct racer_shard racer_shards[RACER_SHARD_COUNT];
extern const struct racer_land_look racer_land_looks[RACER_LANDS];
extern const uint32_t racer_skies[RACER_LIGHTS];
extern const uint32_t racer_tints[RACER_LIGHTS];
extern const uint8_t racer_tint_shares[RACER_LIGHTS];
extern const char *const racer_land_names[RACER_LANDS];

struct racer_plain_shadow {
  float left;
  float top;
  float width;
  float height;
};

struct racer_plain_shadow racer_plain_shadow_at(float width, float lift, float drift);
float racer_shadow_drift(float sky_shift, float period);
float racer_plain_prop_width(int land);
float racer_shard_lift(float mock_height);
const struct racer_flame_shape *racer_flame_shape(struct racer_flame flame);
struct racer_gate_spot {
  float x;
  float y;
};

const struct racer_gate_spot *racer_gate_spot(int gear);
const struct racer_gate_spot *racer_gate_number(int gear);
const float *racer_gate_slot(int slot);
float racer_cap_left(void);
float racer_rate_left(void);
const char *racer_rate_text(int gear);
int racer_shield_frame(int clock_ms);

struct racer_shield_point {
  float across;
  float up;
};

struct racer_shield_line {
  struct racer_shield_point from;
  struct racer_shield_point to;
  int arc;
};

struct racer_shield_spark {
  struct racer_shield_point place;
  float size;
};

void racer_shield_lines(int clock_ms, struct racer_shield_line lines[RACER_SHIELD_LINES]);
void racer_shield_sparks(int clock_ms, struct racer_shield_spark sparks[RACER_SHIELD_SPARKS]);

#endif
