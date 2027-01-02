#ifndef FREETVBOX_UI_GOLF_RULES_H
#define FREETVBOX_UI_GOLF_RULES_H

#define GOLF_WIDTH 1000.0f
#define GOLF_HEIGHT 600.0f
#define GOLF_HOLES 18
#define GOLF_FRONT_NINE 9
#define GOLF_BALL_RADIUS 10.0f
#define GOLF_CUP_RADIUS 15.0f
#define GOLF_BUMPER_RADIUS 34.0f
#define GOLF_POST_RADIUS 16.0f
#define GOLF_WINDMILL_RADIUS 6.0f
#define GOLF_WINDMILL_ARMS 4
#define GOLF_WINDMILL_BARS (GOLF_WINDMILL_ARMS / 2)
#define GOLF_TUNNEL_REACH 16.0f
#define GOLF_TUNNEL_SPREAD 12.0f
#define GOLF_STROKE_CAP 8
#define GOLF_PIECES 10
#define GOLF_HOLE_WALLS 6
#define GOLF_BUMPERS 4
#define GOLF_POSTS 4
#define GOLF_BLOCKERS 2
#define GOLF_SAND_ZONES 2
#define GOLF_WATER_ZONES 2
#define GOLF_SLOPES 2
#define GOLF_TUNNELS 3
#define GOLF_AIM_SPOTS 4
#define GOLF_FRAME_MS 20
#define GOLF_SUBSTEPS 4
#define GOLF_MAX_SPEED 32.0f
#define GOLF_POWER_MS 1600
#define GOLF_POWER_NOTCHES 40
#define GOLF_HOLE_DONE_MS 1600
#define GOLF_PROGRESS_MS 6000
#define GOLF_COIN_RADIUS 18.0f
#define GOLF_TEE_SIZE 44.0f
#define GOLF_MOUTH_RADIUS 20.0f
#define GOLF_POLE_HEIGHT 58.0f
#define GOLF_FLAG_WIDTH 34.0f
#define GOLF_LANE_REACH 7.8f
#define GOLF_CUP_AIM_HOLES 3
#define GOLF_AIM_STEP 1.0f
#define GOLF_AIM_FINE_STEP 0.25f
#define GOLF_TURN_AFTER_MS 400
#define GOLF_TURN_RISE_MS 1000
#define GOLF_TURN_FIRST_SPEED 20.0f
#define GOLF_TURN_TOP_SPEED 150.0f
#define GOLF_TURN_FINE_SHARE 0.2f
#define GOLF_TIP_MS 520
#define GOLF_STAR_MOST 3

enum golf_event {
  GOLF_NOTHING, GOLF_WALL, GOLF_BUMPER, GOLF_TUNNEL, GOLF_SAND, GOLF_SPLASH, GOLF_COIN, GOLF_HIT,
  GOLF_CAPPED, GOLF_HOLED, GOLF_PROGRESS_SHOWN, GOLF_NEXT_HOLE, GOLF_ROUND_OVER,
  GOLF_TURN_CHANGED,
};
enum golf_phase { GOLF_AIMING, GOLF_ROLLING, GOLF_HOLE_DONE, GOLF_PROGRESS, GOLF_OVER };
enum golf_wall_kind { GOLF_BLOCK, GOLF_RAIL, GOLF_GATE, GOLF_SPINNER };
enum golf_piece_kind { GOLF_NO_PIECE, GOLF_STRIP, GOLF_ARC };
enum golf_slope_kind { GOLF_NO_SLOPE, GOLF_RAMP, GOLF_MOUND, GOLF_BOWL };

struct golf_spot {
  float x;
  float y;
};

struct golf_wall {
  float x1;
  float y1;
  float x2;
  float y2;
  float radius;
  enum golf_wall_kind kind;
};

struct golf_piece {
  enum golf_piece_kind kind;
  float x1;
  float y1;
  float x2;
  float y2;
  float radius;
  float start_degrees;
  float sweep_degrees;
  float half_width;
  float corner;
};

struct golf_zone {
  float x;
  float y;
  float width;
  float height;
};

struct golf_blocker {
  struct golf_wall wall;
  float travel_x;
  float travel_y;
  int period_ms;
};

struct golf_windmill {
  struct golf_spot pivot;
  float arm;
  int period_ms;
};

struct golf_slope {
  enum golf_slope_kind kind;
  struct golf_zone area;
  struct golf_spot centre;
  float radius;
  float strength;
  int downhill_degrees;
};

struct golf_tunnel {
  struct golf_spot mouth;
  struct golf_spot exit;
  int exit_degrees;
  float exit_slowest;
  float exit_fastest;
  int travel_ms;
};

struct golf_hole {
  int par;
  struct golf_spot tee;
  struct golf_spot cup;
  struct golf_piece pieces[GOLF_PIECES];
  struct golf_wall walls[GOLF_HOLE_WALLS];
  struct golf_spot bumpers[GOLF_BUMPERS];
  struct golf_spot posts[GOLF_POSTS];
  struct golf_blocker blockers[GOLF_BLOCKERS];
  struct golf_windmill windmill;
  struct golf_zone sand[GOLF_SAND_ZONES];
  struct golf_zone water[GOLF_WATER_ZONES];
  struct golf_slope slopes[GOLF_SLOPES];
  struct golf_tunnel tunnels[GOLF_TUNNELS];
  struct golf_spot aims[GOLF_AIM_SPOTS];
  struct golf_spot coin;
};

struct golf_game {
  int hole;
  const struct golf_hole *course;
  int strokes[GOLF_HOLES];
  int holed[GOLF_HOLES];
  int coins[GOLF_HOLES];
  float ball_x;
  float ball_y;
  float speed_x;
  float speed_y;
  float impact_x;
  float impact_y;
  float hit_x;
  float hit_y;
  float still_x;
  float still_y;
  int still_ms;
  int sound_ms;
  int tunnel;
  int tunnel_ms;
  float entry_speed;
  float entry_side;
  float aim_degrees;
  int power_ms;
  int clock_ms;
  int rolled_ms;
  int done_ms;
  int tip_ms;
  struct golf_spot tip_from;
  float tip_side;
  int carry_ms;
  int dropped;
  enum golf_phase phase;
};

struct golf_turn {
  float step;
  int held;
  int down_ms;
  float carry;
};

void golf_start(struct golf_game *game);
void golf_start_hole(struct golf_game *game, const struct golf_hole *hole);
void golf_aim(struct golf_game *game, float degrees);
void golf_turn_press(struct golf_turn *turn, struct golf_game *game, float step);
void golf_turn_hold(struct golf_turn *turn, float step);
void golf_turn_release(struct golf_turn *turn, float step);
void golf_turn_end(struct golf_turn *turn);
void golf_turn_advance(struct golf_turn *turn, struct golf_game *game, int elapsed_ms);
enum golf_event golf_hit(struct golf_game *game);
enum golf_event golf_advance(struct golf_game *game, int elapsed_ms);
enum golf_event golf_continue(struct golf_game *game);
float golf_cup_radius(int hole);
float golf_capture_speed(int hole);
float golf_tip_reach(int hole);
int golf_keeps_aim(void);
int golf_par(int hole);
int golf_has_coin(const struct golf_hole *hole);
int golf_coin_kept(const struct golf_game *game, int hole);
int golf_coins_between(const struct golf_game *game, int first, int count);
const struct golf_hole *golf_hole_at(int hole);
int golf_piece_count(const struct golf_hole *hole);
int golf_wall_count(const struct golf_hole *hole);
int golf_bumper_count(const struct golf_hole *hole);
int golf_post_count(const struct golf_hole *hole);
int golf_blocker_count(const struct golf_hole *hole);
int golf_sand_count(const struct golf_hole *hole);
int golf_water_count(const struct golf_hole *hole);
int golf_slope_count(const struct golf_hole *hole);
int golf_tunnel_count(const struct golf_hole *hole);
int golf_aim_count(const struct golf_hole *hole);
int golf_has_windmill(const struct golf_hole *hole);
int golf_on_lane(const struct golf_hole *hole, float x, float y);
int golf_clear_line(const struct golf_hole *hole, struct golf_spot from, struct golf_spot to);
int golf_route_aim(const struct golf_hole *hole, struct golf_spot from);
struct golf_wall golf_blocker_at(const struct golf_blocker *blocker, int clock_ms);
struct golf_wall golf_windmill_at(const struct golf_windmill *windmill, int clock_ms);
struct golf_wall golf_windmill_bar_at(const struct golf_windmill *windmill, int bar,
  int clock_ms);
struct golf_spot golf_tunnel_spot(const struct golf_game *game);
int golf_power_notch(const struct golf_game *game);
float golf_power(const struct golf_game *game);
int golf_power_ms_after(const struct golf_game *game, int elapsed_ms);
float golf_power_level(int power_ms);
float golf_speed(const struct golf_game *game);
int golf_strokes_between(const struct golf_game *game, int first, int count);
int golf_par_between(int first, int count);
int golf_new_best(int total, int best);
int golf_round_done(const struct golf_game *game);
int golf_stars(int strokes, int par, int dropped);
int golf_hole_stars(const struct golf_game *game, int hole);
int golf_pack_stars(const int *stars, int first, int count);
void golf_unpack_stars(int packed, int *stars, int first, int count);
int golf_aim_path(const struct golf_hole *hole, struct golf_spot from, float degrees, int bounces,
  struct golf_spot *dots, int count, float first, float spacing);

#endif
