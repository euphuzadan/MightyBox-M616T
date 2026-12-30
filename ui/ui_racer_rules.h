#ifndef FREETVBOX_UI_RACER_RULES_H
#define FREETVBOX_UI_RACER_RULES_H

#include <stdint.h>

#define RACER_WIDTH 1000.0f
#define RACER_HEIGHT 600.0f
#define RACER_HORIZON 222.0f
#define RACER_ROAD_HALF racer_road_half()
#define RACER_NORMAL_ROAD_HALF 385.0f
#define RACER_EASY_ROAD_HALF 440.0f
#define RACER_CAR_SIZE 222.0f
#define RACER_LANES 3
#define RACER_LANE_WIDTH (2.0f / 3.0f)
#define RACER_ROAD_EDGE 1.0f
#define RACER_RUMBLE_EDGE 1.12f
#define RACER_CAR_WIDTH (RACER_CAR_SIZE / RACER_ROAD_HALF)
#define RACER_CRASH_EDGE (RACER_RUMBLE_EDGE + RACER_CAR_WIDTH / 2)
#define RACER_VERGE_X RACER_RUMBLE_EDGE
#define RACER_HIT_WIDTH racer_hit_width()
#define RACER_HIT_AHEAD 3.0f
#define RACER_HIT_BEHIND 1.5f
#define RACER_START_SPEED 34.0f
#define RACER_TRAFFIC_SPEED 9.0f
#define RACER_DESERT_BOOST 2.0f
#define RACER_DEPTH_METRES 8.0f
#define RACER_FAR_DEPTH 24.0f
#define RACER_SPAWN_AHEAD ((RACER_FAR_DEPTH - 1) * RACER_DEPTH_METRES)
#define RACER_FOREST_AHEAD 130.0f
#define RACER_STRIPE_METRES (RACER_DEPTH_METRES / 3)
#define RACER_ITEMS 12
#define RACER_JUMPS 2
#define RACER_HAZARDS 2
#define RACER_LINE_MOST 5
#define RACER_AIR_CHIPS 3
#define RACER_START_LIVES 3
#define RACER_STAGE_METRES 1000
#define RACER_LAND_STAGES 2
#define RACER_TOUR_STAGES 10
#define RACER_CHIP_POINTS 100
#define RACER_LINE_BONUS 100
#define RACER_TOP_STAGE 6
#define RACER_NARROWEST_WINDOW 0.55f
#define RACER_SNOW_WINDOW 0.75f
#define RACER_RAMP_CLEAR 1.5f
#define RACER_LANDING_CLEAR 1.0f
#define RACER_REACH_CLEAR 1.0f
#define RACER_AIR_SECONDS 0.9f
#define RACER_GAP_FROM (0.2f / 0.9f)
#define RACER_GAP_TO (0.7f / 0.9f)
#define RACER_RAMP_METRES 7.0f
#define RACER_NIGHT_SIGHT 100.0f
#define RACER_QUIET_METRES 150.0f
#define RACER_SLIDE_MS 120
#define RACER_SNOW_SLIDE_MS 200
#define RACER_LOOSE_SLIDE_MS 360
#define RACER_LANDING_MS 120
#define RACER_STEADY_MS 400
#define RACER_CRASH_MS 600
#define RACER_FALL_MS 2160
#define RACER_BLINK_MS 1500
#define RACER_STAGE_SHOWN_MS 1500
#define RACER_RUMBLE_MS 200
#define RACER_SIGNAL_MS 800
#define RACER_CHANGE_MS 600
#define RACER_GEARS 5
#define RACER_START_GEAR 1
#define RACER_LOWEST_SHARE 0.7f
#define RACER_TOP_SHARE 1.4f
#define RACER_DOWNSHIFT_RATE 1.0f
#define RACER_KMH_PER_MPS 3.6f
#define RACER_MOST_LIVES 5
#define RACER_MOST_SHIELDS 3
#define RACER_FIRST_SHIELD_METRES 1500.0f
#define RACER_SHIELD_SOONEST 2500.0f
#define RACER_SHIELD_LATEST 3500.0f
#define RACER_FIRST_LIFE_METRES 4000.0f
#define RACER_LIFE_METRES 6000.0f
#define RACER_LINE_LIFE_STAGE 21
#define RACER_CAP_POINTS 500
#define RACER_SHIELD_BREAK_MS 300
#define RACER_BURST_MS 600
#define RACER_FLAME_IGNITE_FRAMES 3
#define RACER_FLAME_BURN_FRAMES 4
#define RACER_FLAME_CUT_FRAMES 3
#define RACER_FLAME_IGNITE_MS 100
#define RACER_FLAME_BURN_FRAME_MS 50
#define RACER_FLAME_CUT_MS 150
#define RACER_ENGINE_IDLE_REV 0.5f
#define RACER_ENGINE_LOWEST_REV 0.45f
#define RACER_ENGINE_HIGHEST_REV 1.9f
#define RACER_ENGINE_GEAR_STEP 0.12f
#define RACER_ENGINE_CLIMB 0.55f
#define RACER_ENGINE_PULL_LOAD 1.0f
#define RACER_ENGINE_CRUISE_LOAD 0.5f
#define RACER_ENGINE_AIR_LOAD 0.3f
#define RACER_ENGINE_CRASH_LOAD 0.2f
#define RACER_ENGINE_BRAKE_LOAD 0.1f
#define RACER_SQUEAL_HELD 0.2f
#define RACER_SQUEAL_SPAN 0.3f
#define RACER_SQUEAL_BEND 0.35f
#define RACER_SQUEAL_WARNING 0.5f
#define RACER_SLIP_LOAD 1.05f
#define RACER_FIRST_SLIP_MS 1800
#define RACER_NEXT_SLIP_MS 1400
#define RACER_SLIP_MS 1000
#define RACER_GRIP_FIRST 1.05f
#define RACER_GRIP 0.8f
#define RACER_PUSH_SLIDE_MS 240
#define RACER_TILT_PER_CURVE 250.0f
#define RACER_BEND_TILT 3.0f
#define RACER_STEER_TILT 3.0f
#define RACER_MOST_TILT 4.0f
#define RACER_SHIFT_LIMIT_MS 30000

enum racer_kind { RACER_EMPTY, RACER_BLUE_CAR, RACER_ORANGE_CAR, RACER_CHIP };

enum racer_land { RACER_COAST, RACER_DESERT, RACER_FOREST, RACER_CITY, RACER_SNOW, RACER_LANDS };

enum racer_light { RACER_DAY, RACER_DUSK, RACER_NIGHT, RACER_DAWN, RACER_LIGHTS };

enum racer_hazard_kind { RACER_NO_HAZARD, RACER_SAND, RACER_LOG, RACER_ROAD_WORKS, RACER_ICE };

enum racer_event {
  RACER_CHIP_TAKEN = 1 << 0,
  RACER_STAGE = 1 << 1,
  RACER_OFFROAD = 1 << 2,
  RACER_RUMBLE = 1 << 3,
  RACER_CRASH = 1 << 4,
  RACER_ROADSIDE = 1 << 5,
  RACER_LIFE_LOST = 1 << 6,
  RACER_GAME_OVER = 1 << 7,
  RACER_BACK = 1 << 8,
  RACER_TAKE_OFF = 1 << 9,
  RACER_TOUCH_DOWN = 1 << 10,
  RACER_FALL = 1 << 11,
  RACER_LINE_DONE = 1 << 12,
  RACER_GEAR_UP = 1 << 13,
  RACER_GEAR_DOWN = 1 << 14,
  RACER_SHIELD_TAKEN = 1 << 15,
  RACER_SHIELD_BREAK = 1 << 16,
  RACER_LIFE_TAKEN = 1 << 17,
  RACER_PUSHED = 1 << 18,
};

enum racer_shift_key { RACER_KEY_DOWN = -1, RACER_KEY_NONE, RACER_KEY_UP };

enum racer_prize { RACER_NO_PRIZE, RACER_SHIELD_PRIZE, RACER_LIFE_PRIZE };

enum racer_burst_kind { RACER_NO_BURST, RACER_CAR_BURST, RACER_LOG_BURST, RACER_WORKS_BURST };

enum racer_flame_phase {
  RACER_FLAME_OFF, RACER_FLAME_IGNITE, RACER_FLAME_BURN, RACER_FLAME_CUT,
};

struct racer_item {
  float ahead;
  float x;
  uint8_t kind;
  uint8_t lane;
  uint8_t to_lane;
  uint8_t count;
  uint8_t turn;
  uint8_t taken;
  uint8_t done;
  uint8_t prize;
  uint8_t prize_chip;
  int signal_ms;
  int change_ms;
  float change_at;
  float spacing;
};

struct racer_jump {
  float ahead;
  float flight;
  uint8_t ramps;
  uint8_t gap;
  uint8_t taken;
  uint8_t life;
};

struct racer_hazard {
  float ahead;
  float length;
  uint8_t kind;
  uint8_t lane;
  uint8_t alone;
};

struct racer_spot {
  float x;
  float bottom;
  float scale;
};

struct racer_flame {
  int phase;
  int frame;
};

struct racer_burst {
  float ahead;
  float x;
  int kind;
  int car_kind;
  int ms;
};

struct racer_engine {
  float rev;
  float load;
  float squeal;
};

struct racer_game {
  struct racer_item items[RACER_ITEMS];
  struct racer_jump jumps[RACER_JUMPS];
  struct racer_hazard hazards[RACER_HAZARDS];
  uint32_t seed;
  float x;
  float target;
  int sliding;
  float travelled;
  float metre_part;
  int distance;
  int stage;
  int land;
  int light;
  int last_light;
  int lives;
  int chips;
  int over;
  int offroad;
  int blink_ms;
  int crash_ms;
  int crash_side;
  int stage_shown_ms;
  int rumble_ms;
  int landing_ms;
  int steady_ms;
  int slip_ms;
  int pushed;
  int bend_settled;
  float tilt;
  int air;
  int on_patch;
  int last_points;
  int line_points;
  float curve;
  float heading;
  float bend_start;
  float bend_length;
  float bend_peak;
  float traffic_due;
  float chip_due;
  float hazard_due;
  float next_jump_at;
  int jumps_placed;
  int gaps_placed;
  int gear;
  int last_gear;
  int shifted;
  int shift_key;
  int shift_ms;
  int shift_queued;
  float throttle;
  float fall_speed;
  float crash_speed;
  int top_kmh;
  int crash_length_ms;
  int flame_phase;
  int flame_ms;
  int flame_pop;
  int shields;
  int carry_ms;
  int carried;
  int shield_break_ms;
  float shield_due;
  float life_due;
  struct racer_burst burst;
};

void racer_start(struct racer_game *game, uint32_t seed);
int racer_steer(struct racer_game *game, int delta);
unsigned racer_advance(struct racer_game *game, int elapsed_ms);
int racer_steer_due(const struct racer_game *game);
float racer_lane_x(int lane);
void racer_press_shift(struct racer_game *game, int key, int sends_release);
void racer_release_shift(struct racer_game *game, int key);
void racer_release_shift_keys(struct racer_game *game);
float racer_gear_share(int gear);
int racer_shown_gear(const struct racer_game *game);
int racer_shifting(const struct racer_game *game);
int racer_braking(const struct racer_game *game);
int racer_kmh(const struct racer_game *game);
float racer_score_rate(const struct racer_game *game);
struct racer_flame racer_flame_frame(const struct racer_game *game, int pipe);
struct racer_engine racer_engine_sound(const struct racer_game *game);
float racer_speed(const struct racer_game *game);
float racer_cruise_speed(const struct racer_game *game);
float racer_stage_speed(int stage);
float racer_road_half(void);
float racer_hit_width(void);
int racer_start_lives(void);
float racer_row_gap(int stage, int land);
float racer_open_window(int stage, int land);
float racer_sharpest_curve(int stage);
float racer_jump_warning(int stage);
int racer_land_of(int stage);
int racer_light_of(int stage);
int racer_tour_of(int stage);
int racer_chip_value(int stage);
float racer_arrival(const struct racer_game *game, float ahead, int fixed);
float racer_sight(const struct racer_game *game);
float racer_road_offset(const struct racer_game *game, float depth);
int racer_stripe(const struct racer_game *game, float depth);
int racer_project(const struct racer_game *game, const struct racer_item *item,
  struct racer_spot *spot);
int racer_project_at(const struct racer_game *game, float ahead, float x,
  struct racer_spot *spot);
unsigned racer_item_lanes(const struct racer_item *item);
int racer_is_car(const struct racer_item *item);
int racer_blocks(const struct racer_hazard *hazard);
float racer_chip_ahead(const struct racer_item *item, int chip);
int racer_chip_lane(const struct racer_item *item, int chip);
float racer_air_chip_ahead(const struct racer_jump *jump, int chip);
const struct racer_jump *racer_gap_due(const struct racer_game *game);
float racer_lift(const struct racer_game *game);
int racer_prize_at(const struct racer_item *item, int chip);
int racer_air_prize_at(const struct racer_jump *jump, int chip);
float racer_bend_load(const struct racer_game *game);
float racer_grip_load(const struct racer_game *game);
int racer_warning_ms(int stage);
int racer_tyres_smoking(const struct racer_game *game);
float racer_crash_share(const struct racer_game *game);

#endif
