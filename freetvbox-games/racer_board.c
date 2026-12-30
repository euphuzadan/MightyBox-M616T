#include "racer_board.h"

#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#endif
#include "board_text.h"
#include "jpeg_decode.h"
#include "racer_damage.h"
#include "racer_effects.h"
#include "racer_ground.h"
#include "racer_objects.h"
#include "racer_shadow.h"
#include "racer_traffic.h"
#include "sprite_sheet.h"
#include "ui_digit_groups.h"
#include "ui_racer_look.h"

#define UI_BOARD_WIDTH 900.0f
#define BAND_DESIGN_PX 6
#define BLACK 0x000000U
#define WHITE 0xffffffU
#define BG 0x0b1117U
#define SURFACE_2 0x1c2630U
#define SURFACE_3 0x26323eU
#define TEXT_1 0xf2f5f7U
#define TEXT_2 0xa9b4beU
#define TEXT_4 0x6a7682U
#define PRIMARY 0x5ce1c6U
#define RECORD 0xff5a5fU
#define BRAND_BLUE 0x3ba4ffU
#define BRAND_ORANGE 0xf28c28U
#define BRAND_YELLOW 0xf5c542U
#define SECTION_FONT_PX 24
#define META_FONT_PX 18
#define HINT_HEIGHT_PX 26
#define HINT_PART_GAP_PX 8
#define HINT_CHIP_HEIGHT_PX 24
#define HINT_CHIP_RADIUS_PX 6
#define HINT_CHIP_PAD_PX 8
#define PILL_CHIP_RADIUS 6.0f
#define TEXT_LIMIT 48
#define PROP_KINDS_A_LAND 3
#define PROP_SIZES 11
#define PROP_NAMES 14
#define PROP_NAME_LIMIT 24
#define LIGHT_SKIES (RACER_LANDS * RACER_LIGHTS)
#define ROAD_BLOCKS 3
#define HALF_TURN 3.14159265f
#define LOADER_NICE 19
#define SKY_MIX_STEPS 10
#define GROUND_IDLE_US 20000
#define GLOW_REACH 1.8f
#define HOLE_MARGIN 2
#define HORIZON_BLEND_ROWS 4
#define HAZE_SHARE 0.12f
#define LEAST_SHARE 0.001f
#define GROUND_SIGHT (RACER_SPAWN_AHEAD + RACER_DEPTH_METRES)
#define SIGNAL_OPA 220
#define MOON_LEAN 0.25f
#define VERGE_SHADOW_SHARE 0.7f
#define RAMP_SHADOW_RAISED 0.12f
#define GAP_CONE_SHARE 0.45f
#define TWINKLE_MS 2400.0f
#define TWINKLE_LOW 0.45f
#define PATCH_NEAREST_AHEAD (-3.9f)
#define PATCH_LANE_SHARE 0.85f
#define PATCH_STRIP_SHARE 1.0f
#define DIM_SHARE 200
#define PATCH_END_METRES 1.0f
#define PATCH_END_MOST 0.25f
#define PATCH_END_ROWS 0.4f
#define PATCH_MIDDLE_FROM 0.4f
#define PATCH_TILE_METRES 1.5f
#define WHEEL_SHARE 0.36f
#define ROAD_ART 0x3b3e42U
#define LIP_LIGHT 0xf0dcb4U
#define FALL_TIP_SHARE 0.3f
#define FALL_HIDDEN_CARS 0.5f
#define FALL_PLAIN_RISE 0.6f
#define FALL_TIP_FROM 0.15f
#define FALL_TIP_MORE 0.4f
#define KICK_NEVER (-1000000)
#define GRIT_LIGHT_SHARE 140
#define PRIZE_TURN_MS 140
#define CAR_KNOCK_METRES 4.5f
#define CAR_KNOCK_ACROSS 0.12f
#define LOG_KNOCK_METRES 5.0f
#define LOG_KNOCK_ACROSS 0.06f
#define CONE_KNOCK_METRES 5.0f
#define CONE_KNOCK_ACROSS 0.45f
#define CONE_KNOCK_LIFT 90.0f
#define CONE_LANDS_AT 0.7f
#define FIRST_DAMAGE_UNTIL 0.2f
#define SECOND_DAMAGE_UNTIL 0.7f
#define BURST_TURN_MS 60
#define PAINTED_SHARD_SCALE 2.2f
#define CAR_PART_SCALE 1.35f
#define CAR_PART_SHADOW 0.7f
#define CAR_PART_TURN 300.0f
#define DOME_BREAK_FRAME_MS (RACER_SHIELD_BREAK_MS / RACER_DOME_BREAK_LOOKS)

enum shape { SHAPE_CAR, SHAPE_CHIP, SHAPE_AIR_CHIP, SHAPE_LOG, SHAPE_CONE, SHAPE_ARROW };
enum road_block { ROAD_STRIPE, ROAD_PLAIN, ROAD_VERGE };

struct car_look {
  float centre;
  float bottom;
  float width;
  uint32_t colour;
  float lean;
  float tilt;
  float squash;
  int signal;
  int opacity;
  uint32_t lights;
};

struct scene {
  struct racer_land_look look;
  uint32_t sky;
  int light;
  int night;
  int to_land;
  int land_mix;
  int light_mix;
};

struct shape_spot {
  float ahead;
  uint8_t shape;
  uint8_t lane;
  uint8_t index;
  uint8_t part;
};

struct band {
  float y;
  float share;
  float ahead;
  float depth;
  int index;
};

struct band_source {
  int index;
  float half;
  float road;
  float verge;
};

struct sky_mix {
  int from_land;
  int from_light;
  int toward_land;
  int toward_light;
  int share;
};

struct land_art {
  int ready;
  struct sprite_image skies[RACER_LIGHTS];
  struct sprite_sheet sheet;
  const struct sprite_image *props[PROP_NAMES][PROP_SIZES];
  struct sprite_image lit_props[RACER_LIGHTS][PROP_NAMES][PROP_SIZES];
  struct racer_shadow shadows[PROP_NAMES];
};

struct knock {
  int on;
  int frame;
  float ahead;
  float across;
  float lift;
};

struct prop_view {
  int kind;
  int size;
  float shrink;
};

struct shape_list {
  int count;
  struct shape_spot spots[RACER_MOST_SHAPES];
};

struct racer_art {
  int ready;
  int band_px;
  int bands;
  struct racer_art_files files;
  pthread_t loader;
  int loader_running;
  int lands_done;
  int stop_loading;
  struct land_art lands[RACER_LANDS];
  struct sprite_image mixed_sky;
  struct sky_mix mixed;
  struct sky_mix mixing;
  int mixed_rows;
  struct sprite_image road;
  struct sprite_image lit_verge[RACER_LIGHTS];
  struct sprite_image lit_road[RACER_LIGHTS];
  int road_lit;
};


struct kick_track {
  int on;
  float side;
  enum racer_grit grit;
  int since_ms;
  int until_ms;
};

struct gap_view {
  float near_y;
  float far_y;
  float near_centre;
  float near_half;
  float far_centre;
  float far_half;
  int land;
};

enum gear_look { GEAR_SLOT, GEAR_NOW, GEAR_LOOKS };

struct hud {
  int clock_ms;
  int pill_mode;
  struct sprite_image pill_text;
  int toast_ms;
  struct sprite_image toast_text;
  int shift_hint_ms;
  int shift_hint_seen;
  struct sprite_image hint_key;
  struct sprite_image hint_text;
  struct sprite_image numerals[RACER_GEARS][GEAR_LOOKS];
  struct sprite_image speed_digits;
  struct sprite_image speed_unit;
  int shown_kmh;
  int speed_ms;
  struct sprite_image rate_text;
  int rate_gear;
};

static const uint32_t art_grounds[RACER_LANDS] = {0x1d2a2f, 0x785c3c, 0x1b2a1c, 0x22262b,
  0x96a2ac};
static const char *const prop_names[PROP_NAMES] = {"post", "palm", "cactus", "cactus-small",
  "pine", "pine-small", "snow-pine", "snow-pole", "office", "tower", "skyscraper", "office-night",
  "tower-night", "skyscraper-night"};
static const int land_props[RACER_LANDS][PROP_KINDS_A_LAND] = {{0, 1, -1}, {2, 3, -1},
  {4, 5, -1}, {8, 9, 10}, {6, 7, -1}};
static const int night_props[PROP_NAMES] = {[8] = 11, [9] = 12, [10] = 13};
static const float prop_heights[PROP_SIZES] = {300, 228, 174, 132, 99, 75, 57, 45, 33, 24, 18};

static struct racer_game game;
static struct racer_art art;
static struct hud hud;
static struct scene scene;
static enum racer_crash_look crash_look;
static int fell;
static int fell_at_ms;
static int crashed_at_ms;
static struct kick_track patch_kick;
static struct kick_track tyre_kick;
static struct kick_track verge_kicks[2];
static int crash_turn;
static const struct sprite_frame *target;
static struct sprite_frame layer;
static int layer_top;
static int board_px;
static int board_tall;

static int load_art(void);
static void *load_later_lands(void *unused);
static void load_remaining_lands(void);
static int light_road(void);
static int light_props(struct land_art *place, int land);
static void lower_loader_priority(void);
static int load_land(int land);
static int load_sky_land(struct land_art *place, const uint8_t *bytes, size_t size);
static int load_strip(struct sprite_image *image, const uint8_t *bytes, size_t size, int blocks);
static int light_verge(void);
static int load_ground(int land);
static void want_grounds(void);
static void build_grounds(void);
static int load_props(struct land_art *place, int land);
static int find_props(struct land_art *place, int land);
static int land_ready(int land);
static void free_art(void);
static void free_files(struct racer_art_files *files);
static void free_lit_props(struct land_art *place, int light);
static void free_hud(void);
static unsigned note_events(unsigned events);
static enum racer_crash_look crash_look_for(unsigned events);
static int hazard_hit(void);
static void start_toast(int points);
static void build_scene(void);
static int land_step(int *to_land);
static int light_step(void);
static uint32_t lit(uint32_t colour, int from, int to, int step);
static uint32_t tinted(uint32_t colour, int light);
static uint32_t distant(uint32_t colour, float ahead);
static void use_sky_layer(void);
static void use_road_layer(int clipped);
static void draw_sky(void);
static void draw_painted_sky(const struct sky_mix *wanted);
static void draw_glints(void);
static float night_share(void);
static const struct sprite_image *sky_to_show(const struct sky_mix *wanted);
static void mix_sky_rows(const struct sky_mix *wanted, const struct sprite_image *from,
  const struct sprite_image *toward);
static int same_skies(const struct sky_mix *a, const struct sky_mix *b);
static struct sky_mix sky_mix_now(void);
static void draw_sun_and_moon(float shift);
static void draw_drawn_body(int light, float shown, float shift);
static void draw_bodies(int sky_width);
static void draw_body(int light, float shown, int sky_width);
static float body_shown(int fading_in);
static void draw_road(void);
static void draw_bands(void);
static void draw_band_rows(void);
static void draw_far_plain_bands(float first, float step);
static struct band band_at(float y, int index);
static void draw_plain_band(const struct band *band, float centre, float half, int stripe);
static void draw_painted_ground(void);
static void blend_horizon(int top);
static uint32_t art_ground(int land);
static int land_ahead(float ahead);
static void draw_painted_band(const struct band *band);
static struct band_source band_source_of(const struct band *band);
static void haze_row(int land, int y, float share, struct sprite_span span);
static void draw_painted_row(const struct band_source *source, int y, int band_row);
static void draw_ground_row(int land, int y, float centre, struct sprite_span hole);
static int clamp_px(int x);
static const uint32_t *row_of(const struct sprite_image *image, int row);
static int in_gap(float ahead);
static void each_prop(void (*visit)(const struct racer_spot *spot, int index, int land));
static void draw_one_prop(const struct racer_spot *spot, int index, int land);
static struct prop_view prop_view_of(const struct racer_spot *spot, int index, int land);
static void draw_prop(const struct racer_spot *spot, int index);
static int draw_prop_art(const struct racer_spot *spot, int index, int land);
static void draw_flat(void);
static struct racer_shadow_light shadow_light(float share);
static void cast(const struct racer_shadow *shadow, struct racer_shadow_place place);
static void cast_share(const struct racer_shadow *shadow, struct racer_shadow_place place,
  float share);
static void cast_plain(const struct racer_shadow_place *place, float drift);
static void lay_shadows(void);
static void cast_standing(void);
static void cast_prop(const struct racer_spot *spot, int index, int land);
static void cast_ramp(const struct racer_jump *jump, int lane);
static void cast_gap_cones(const struct racer_jump *jump);
static int gap_cone_at(const struct racer_jump *jump, int cone, struct racer_spot *spot,
  float *ahead);
static void cast_shapes(const struct shape_list *list);
static void cast_shape(const struct shape_spot *spot);
static void cast_traffic(const struct racer_item *item);
static void cast_pickup(const struct racer_shadow *shadow, const struct racer_spot *spot,
  float size, float rise);
static void cast_player(void);
static void cast_burst(void);
static void cast_shards(void);
static void cast_shard(float x, float y, float ground, float size, float scale);
static int ramp_area(const struct racer_jump *jump, int lane, struct sprite_area *area);
static int crash_frame(void);
static float crash_spent(void);
static int damage_frame(void);
static struct knock knock_of(float metres, float across);
static struct knock car_knock(const struct racer_item *item);
static struct knock shape_knock(const struct shape_spot *spot);
static int project_car(const struct racer_item *item, const struct knock *knock,
  struct racer_spot *place);
static int project_shape(const struct shape_spot *spot, const struct knock *knock,
  struct racer_spot *place);
static int draw_damaged(enum racer_object object, const struct racer_damage_look *look,
  const struct racer_spot *place, float width, float lift);
static float shape_share(int shape);
static enum racer_object shape_object(int shape);
static enum racer_object car_object(const struct racer_item *item);
static struct racer_car_dress car_dress(const struct racer_item *item);
static float chip_rise(const struct shape_spot *spot);
static void draw_jump_flat(const struct racer_jump *jump);
static void draw_patch(const struct racer_hazard *hazard);
static int draw_painted_patch(const struct racer_hazard *hazard);
static void draw_image_row(const struct sprite_image *image, int row, int y,
  struct sprite_span span);
static int patch_row(int rows, float metres, float length);
static float ahead_at_row(float y);
static void draw_lane_bar(float ahead, int lane, float width_share, float height, uint32_t colour);
static void draw_shapes(const struct shape_list *list);
static void gather_shapes(struct shape_list *list);
static int fill_shapes(struct shape_spot *list);
static void draw_shape(const struct shape_spot *spot);
static void draw_chip(float ahead, float x, float rise);
static void draw_traffic(const struct racer_item *item);
static void draw_player(void);
static int draw_painted_player(float bottom, float lean, float tilt, int opacity);
static void draw_painted_crash(float bottom);
static void draw_wreck_image(const struct sprite_image *image, float ground, float bottom);
static void draw_car_image(const struct sprite_image *image, struct sprite_area area,
  int opacity);
static int draw_painted_traffic(const struct racer_item *item, float centre, float bottom,
  float width, int signal);
static void draw_lights(struct sprite_area car, const struct racer_lamps *place, uint32_t colour,
  int sides, int opacity);
static void draw_lamp_glows(struct sprite_area car, const struct racer_lamps *lamps);
static int draw_painted_jump(const struct racer_jump *jump);
static void draw_painted_ramp(const struct racer_jump *jump, int lane);
static enum racer_shade shade_at(float ahead);
static void draw_standing(enum racer_object object, float centre, float bottom, float width,
  float ahead);
static void draw_flames(const struct car_look *car);
static void draw_painted_flames(struct sprite_area car, float tilt, int opacity);
static void draw_flame_at(float pipe, float top, float width, float height,
  struct racer_flame flame, int opacity);
static void draw_brake_glow(const struct car_look *car);
static void draw_shards(void);
static int painted_shards(void);
static int shards_gone(void);
static void draw_crash_part(int index, float x, float y);
static int part_left_out(int index);
static void draw_car_burst(float x, float y, float spread, float scale);
static int gap_view_of(const struct racer_jump *jump, struct gap_view *view);
static void draw_pits(void);
static void draw_pit(const struct racer_jump *jump);
static int mirror_wall(const struct gap_view *view, float wall_rows);
static void draw_kicks(void);
static void track_kick(struct kick_track *track, int on, enum racer_grit grit);
static void draw_kick(const struct kick_track *track, float side, float x, float y, float size);
static enum racer_grit verge_grit(int land);
static struct racer_grit_colours grit_colours(enum racer_grit grit);
static void draw_fall(float bottom);
static int draw_painted_fall(float bottom, float spent);
static int draw_dive(float bottom, float tip);
static uint32_t lit_now(uint32_t colour);
static uint32_t half_lit(uint32_t colour);
static int rocky(int land);
static int scene_dim(void);
static void reset_effects(void);
static void draw_car(const struct car_look *car);
static void draw_part(const struct car_look *car, const float part[4], uint32_t colour,
  float rounding);
static void draw_pill(void);
static void set_pill_text(int mode);
static void draw_toast(int elapsed_ms);
static void draw_strip(void);
static void draw_plain_gate(struct sprite_rect plate);
static void draw_knob(struct sprite_rect plate, int current);
static void draw_gear_key(int current);
static const struct sprite_image *numeral(int gear, enum gear_look look);
static void draw_speed(int elapsed_ms);
static int digits_top(float middle, float font_px);
static void draw_rate(void);
static void draw_shift_hint(int elapsed_ms);
static int shift_hint_opacity(void);
static int rate_left(void);
static void draw_prize(float ahead, float x, float rise, int prize);
static void draw_shield(const struct car_look *car);
static struct sprite_area shield_place(const struct car_look *car,
  struct racer_shield_point point);
static int draw_painted_dome(struct sprite_area car);
static int draw_painted_dome_break(void);
static int draw_painted_prize(float centre, float bottom, float size, int prize);
static void draw_bursts(void);
static void draw_shard_ring(float x, float y, float spread, float scale, uint32_t colour);
static int draw_painted_burst(float spread, const struct racer_spot *spot);
static void fill(const float spot[4], uint32_t colour, int radius, int opacity);
static int sky_offset(void);
static float wrap(float x);
static float mock_px(float mock);
static float field_px(float units);
static int ui_px(float design_px);
static float board_width(void);
static float horizon(void);
static float road_half(void);
static uint32_t mix(uint32_t colour, uint32_t toward, int share);
static float ease_out(float t);
static int count_down(int *timer, int elapsed_ms);

int racer_board_start(int width, int height, struct racer_art_files *files) {
  racer_board_stop();
  if (width <= 0 || height <= 0) return 1;
  board_px = width;
  board_tall = height;
  reset_effects();
  racer_shadow_open(width, height);
  if (files) {
    art.files = *files;
    *files = (struct racer_art_files){0};
  }
  art.ready = !load_art();
  if (!art.ready) free_art();
  return 0;
}

void racer_board_wait_for_art(void) {
  while (art.loader_running && !__atomic_load_n(&art.lands_done, __ATOMIC_ACQUIRE)) {
    usleep(GROUND_IDLE_US);
  }
}

void racer_board_settle_ground(void) {
  if (!art.ready) return;
  build_scene();
  want_grounds();
  while (art.loader_running && racer_ground_pending()) usleep(GROUND_IDLE_US);
}

void racer_board_restart(uint32_t seed) {
  racer_start(&game, seed | 1);
  reset_effects();
  hud.pill_mode = 0;
  hud.toast_ms = 0;
  hud.shift_hint_ms = hud.shift_hint_seen ? 0 : RACER_SHIFT_HINT_MS;
  hud.shift_hint_seen = 1;
  hud.shown_kmh = -1;
}

void racer_board_hints_seen(int shift) {
  hud.shift_hint_seen = shift;
}

void racer_board_steer(int delta) {
  racer_steer(&game, delta);
}

void racer_board_press_shift(int key, int sends_release) {
  racer_press_shift(&game, key, sends_release);
}

void racer_board_release_shift(int key) {
  racer_release_shift(&game, key);
}

void racer_board_pause(void) {
  racer_release_shift_keys(&game);
}

unsigned racer_board_advance(int elapsed_ms) {
  return note_events(racer_advance(&game, elapsed_ms));
}

void racer_board_draw(const struct sprite_frame *frame, int elapsed_ms) {
  target = frame;
  hud.clock_ms += elapsed_ms;
  racer_traffic_follow(&game, racer_objects_paints());
  if (art.ready) want_grounds();
  build_scene();
  draw_sky();
  draw_road();
  layer = *target;
  layer_top = 0;
  draw_pill();
  draw_toast(elapsed_ms);
  draw_strip();
  draw_speed(elapsed_ms);
  draw_rate();
  draw_shift_hint(elapsed_ms);
}

const struct racer_game *racer_board_game(void) {
  return &game;
}

struct racer_game *racer_board_stage(void) {
  return &game;
}

int racer_board_has_art(void) {
  return art.ready;
}

void racer_board_stop(void) {
  racer_shadow_close();
  free_art();
  free_hud();
}

static int load_art(void) {
  const struct racer_art_files *files = &art.files;
  if (!files->road_size) return 1;
  art.band_px = ui_px(BAND_DESIGN_PX);
  if (load_strip(&art.road, files->road, files->road_size, ROAD_BLOCKS)) return 1;
  if (racer_objects_load(files->objects, files->objects_size, files->object_cells)) return 1;
  racer_effects_load(files->effects, files->effects_size, files->effect_cells);
  art.bands = art.road.height / (ROAD_BLOCKS * art.band_px);
  if (light_verge()) return 1;
  const struct racer_ground_view view = {board_px, board_tall, horizon(), road_half()};
  if (racer_ground_start(&view)) return 1;
  want_grounds();
  if (load_land(RACER_COAST)) return 1;
  const struct sprite_image *first = &art.lands[RACER_COAST].skies[RACER_DAY];
  if (abs(first->height - (int)lroundf(horizon())) > 1) return 1;
  if (sprite_image_make(&art.mixed_sky, first->width, first->height)) return 1;
  art.mixed = (struct sky_mix){-1, -1, -1, -1, 0};
  art.loader_running = !pthread_create(&art.loader, NULL, load_later_lands, NULL);
  if (!art.loader_running) load_remaining_lands();
  return 0;
}

static void *load_later_lands(void *unused) {
  (void)unused;
  lower_loader_priority();
  load_remaining_lands();
  build_grounds();
  return NULL;
}

static void load_remaining_lands(void) {
  racer_ground_build_next();
  racer_objects_light();
  if (!light_road()) __atomic_store_n(&art.road_lit, 1, __ATOMIC_RELEASE);
  for (int land = 0; land < RACER_LANDS; land++) {
    if (__atomic_load_n(&art.stop_loading, __ATOMIC_ACQUIRE)) break;
    if (land != RACER_COAST) load_land(land);
  }
  if (!__atomic_load_n(&art.stop_loading, __ATOMIC_ACQUIRE)) racer_objects_paint();
  racer_damage_load(art.files.damage, art.files.damage_size, art.files.damage_cells);
  __atomic_store_n(&art.lands_done, 1, __ATOMIC_RELEASE);
}

static int light_road(void) {
  for (int light = 1; light < RACER_LIGHTS; light++) {
    const uint32_t tint = racer_tints[light];
    if (sprite_image_tint(&art.lit_road[light], &art.road, tint, racer_tint_shares[light])) {
      return 1;
    }
  }
  return 0;
}

static int light_props(struct land_art *place, int land) {
  for (int slot = 0; slot < PROP_KINDS_A_LAND; slot++) {
    const int kind = land_props[land][slot];
    if (kind < 0) continue;
    for (int light = 1; light < RACER_LIGHTS; light++) {
      for (int size = 0; size < PROP_SIZES; size++) {
        struct sprite_image *lit = &place->lit_props[light][kind][size];
        if (sprite_image_shade(lit, place->props[kind][size], racer_tints[light],
          racer_tint_shares[light])) return 1;
      }
    }
  }
  return 0;
}

static void build_grounds(void) {
  while (!__atomic_load_n(&art.stop_loading, __ATOMIC_ACQUIRE)) {
    if (!racer_ground_build_next()) usleep(GROUND_IDLE_US);
  }
}

static void want_grounds(void) {
  const int next_stage = game.stage + 1;
  const int land_turn = game.stage % RACER_LAND_STAGES == 0;
  const struct racer_ground_key keys[RACER_GROUND_SLOTS] = {{game.land, scene.light},
    {game.land, game.light}, {land_turn ? racer_land_of(next_stage) : game.land,
      land_turn ? game.light : racer_light_of(next_stage)}};
  racer_ground_want(keys, RACER_GROUND_SLOTS);
}

static void lower_loader_priority(void) {
#ifdef __linux__
  setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), LOADER_NICE);
#endif
}

static int load_land(int land) {
  struct land_art *place = &art.lands[land];
  const struct racer_art_files *files = &art.files;
  const int failed = load_sky_land(place, files->skies[land], files->sky_sizes[land]) ||
    load_props(place, land) || light_props(place, land) || load_ground(land);
  if (!failed) __atomic_store_n(&place->ready, 1, __ATOMIC_RELEASE);
  return failed;
}

static int load_sky_land(struct land_art *place, const uint8_t *bytes, size_t size) {
  if (!bytes || !size) return 1;
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(bytes, size, &pixels, &width, &height)) return 1;
  const int light_height = height / RACER_LIGHTS;
  int failed = light_height <= 0;
  for (int light = 0; light < RACER_LIGHTS && !failed; light++) {
    struct sprite_image *sky = &place->skies[light];
    failed = sprite_image_make(sky, width, light_height);
    if (failed) break;
    memcpy(sky->pixels, pixels + (size_t)light * (size_t)light_height * (size_t)width,
      (size_t)width * (size_t)light_height * sizeof sky->pixels[0]);
    sky->opaque = 1;
  }
  free(pixels);
  return failed;
}

static int load_strip(struct sprite_image *image, const uint8_t *bytes, size_t size, int blocks) {
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (!bytes || jpeg_decode(bytes, size, &pixels, &width, &height)) return 1;
  *image = (struct sprite_image){pixels, width, height, 1, NULL, NULL};
  return height % (blocks * art.band_px) != 0;
}

static int light_verge(void) {
  const int block = art.bands * art.band_px;
  const struct sprite_image verge = {art.road.pixels + (size_t)ROAD_VERGE * (size_t)block *
    (size_t)art.road.width, art.road.width, block, 1, NULL, NULL};
  for (int light = 0; light < RACER_LIGHTS; light++) {
    const uint32_t tint = racer_tints[light];
    if (sprite_image_tint(&art.lit_verge[light], &verge, tint, racer_tint_shares[light])) return 1;
  }
  return 0;
}

static int load_ground(int land) {
  const struct racer_art_files *files = &art.files;
  return racer_ground_load_tile(land, files->grounds[land], files->ground_sizes[land]);
}

static int load_props(struct land_art *place, int land) {
  const struct racer_art_files *files = &art.files;
  if (!files->props_sizes[land] || !files->cells[land]) return 1;
  static struct sprite_layout layouts[RACER_LANDS];
  if (sprite_layout_parse(files->cells[land], &layouts[land])) return 1;
  uint32_t *atlas = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(files->props[land], files->props_sizes[land], &atlas, &width, &height)) return 1;
  const int failed = sprite_sheet_cut(&place->sheet, atlas, width, height, &layouts[land], 1.0f);
  free(atlas);
  return failed || find_props(place, land);
}

static int find_props(struct land_art *place, int land) {
  static const struct racer_shadow_form thin = {.body = RACER_SHADOW_THIN};
  static const struct racer_shadow_form solid = {.body = RACER_SHADOW_SOLID};
  char name[PROP_NAME_LIMIT];
  for (int slot = 0; slot < PROP_KINDS_A_LAND; slot++) {
    const int day_kind = land_props[land][slot];
    if (day_kind < 0) continue;
    const int kinds[2] = {day_kind, night_props[day_kind]};
    for (int k = 0; k < (kinds[1] ? 2 : 1); k++) {
      for (int size = 0; size < PROP_SIZES; size++) {
        snprintf(name, sizeof name, "%s-%d", prop_names[kinds[k]], size + 1);
        place->props[kinds[k]][size] = sprite_sheet_find(&place->sheet, name);
        if (!place->props[kinds[k]][size]) return 1;
      }
      racer_shadow_make(&place->shadows[kinds[k]], place->props[kinds[k]][0],
        land == RACER_CITY ? &solid : &thin);
    }
  }
  return 0;
}

static int land_ready(int land) {
  return art.ready && __atomic_load_n(&art.lands[land].ready, __ATOMIC_ACQUIRE);
}

static void free_art(void) {
  __atomic_store_n(&art.stop_loading, 1, __ATOMIC_RELEASE);
  if (art.loader_running) pthread_join(art.loader, NULL);
  for (int land = 0; land < RACER_LANDS; land++) {
    struct land_art *place = &art.lands[land];
    for (int light = 0; light < RACER_LIGHTS; light++) {
      sprite_image_free(&place->skies[light]);
      free_lit_props(place, light);
    }
    for (int kind = 0; kind < PROP_NAMES; kind++) racer_shadow_free(&place->shadows[kind]);
    sprite_sheet_free(&place->sheet);
  }
  sprite_image_free(&art.mixed_sky);
  sprite_image_free(&art.road);
  for (int light = 0; light < RACER_LIGHTS; light++) {
    sprite_image_free(&art.lit_verge[light]);
    sprite_image_free(&art.lit_road[light]);
  }
  free_files(&art.files);
  racer_objects_free();
  racer_effects_free();
  racer_damage_free();
  racer_ground_stop();
  memset(&art, 0, sizeof art);
}

static void free_lit_props(struct land_art *place, int light) {
  for (int kind = 0; kind < PROP_NAMES; kind++) {
    for (int size = 0; size < PROP_SIZES; size++) {
      sprite_image_free(&place->lit_props[light][kind][size]);
    }
  }
}

static void free_files(struct racer_art_files *files) {
  for (int land = 0; land < RACER_LANDS; land++) {
    free((void *)files->skies[land]);
    free((void *)files->props[land]);
    free((void *)files->grounds[land]);
  }
  free((void *)files->road);
  free((void *)files->objects);
  free((void *)files->effects);
  free((void *)files->damage);
}

static void free_hud(void) {
  sprite_image_free(&hud.pill_text);
  sprite_image_free(&hud.toast_text);
  sprite_image_free(&hud.hint_key);
  sprite_image_free(&hud.hint_text);
  for (int gear = 0; gear < RACER_GEARS; gear++) {
    for (int look = 0; look < GEAR_LOOKS; look++) {
      sprite_image_free(&hud.numerals[gear][look]);
    }
  }
  sprite_image_free(&hud.speed_digits);
  sprite_image_free(&hud.speed_unit);
  sprite_image_free(&hud.rate_text);
  const int seen = hud.shift_hint_seen;
  memset(&hud, 0, sizeof hud);
  hud.shift_hint_seen = seen;
  hud.shown_kmh = -1;
}

static unsigned note_events(unsigned events) {
  racer_traffic_follow(&game, racer_objects_paints());
  if (racer_damage_ready()) racer_traffic_note(&game, events);
  if (events & (RACER_CRASH | RACER_FALL | RACER_ROADSIDE)) {
    crash_look = crash_look_for(events);
    fell = (events & RACER_FALL) != 0;
    fell_at_ms = hud.clock_ms;
    crashed_at_ms = hud.clock_ms;
  }
  if (events & RACER_LINE_DONE) start_toast(game.line_points);
  else if (events & RACER_CHIP_TAKEN) start_toast(game.last_points);
  return events;
}

static enum racer_crash_look crash_look_for(unsigned events) {
  if (events & RACER_FALL) return RACER_CRASH_FLIP;
  if (events & RACER_ROADSIDE || game.on_patch || hazard_hit()) return RACER_CRASH_SKID;
  return (enum racer_crash_look)(crash_turn++ % RACER_CRASH_LOOKS);
}

static int hazard_hit(void) {
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game.hazards[i];
    const int solid = hazard->kind == RACER_LOG || hazard->kind == RACER_ROAD_WORKS;
    const int near = hazard->ahead < RACER_HIT_AHEAD &&
      hazard->ahead + hazard->length > -RACER_HIT_BEHIND;
    if (solid && near) return 1;
  }
  return 0;
}

static void start_toast(int points) {
  char number[TEXT_LIMIT];
  char text[TEXT_LIMIT];
  ui_group_digits(points, number, sizeof number);
  snprintf(text, sizeof text, "+%s m", number);
  hud.toast_ms = RACER_TOAST_MS;
  board_text_make(&hud.toast_text, text, ui_px(SECTION_FONT_PX), BRAND_YELLOW);
}

static void build_scene(void) {
  int to_land = game.land;
  const int land_mix = land_step(&to_land);
  const int light_mix = light_step();
  const struct racer_land_look *from = &racer_land_looks[game.land];
  const struct racer_land_look *to = &racer_land_looks[to_land];
  const uint32_t *from_fields = &from->ground_dark;
  const uint32_t *to_fields = &to->ground_dark;
  uint32_t *fields = &scene.look.ground_dark;
  const size_t count = sizeof scene.look / sizeof scene.look.ground_dark;
  const int land_share = 255 * land_mix / RACER_COLOUR_STEPS;
  for (size_t i = 0; i < count; i++) {
    const uint32_t base = mix(from_fields[i], to_fields[i], land_share);
    fields[i] = lit(base, game.last_light, game.light, light_mix);
  }
  scene.sky = mix(racer_skies[game.last_light], racer_skies[game.light],
    255 * light_mix / RACER_COLOUR_STEPS);
  scene.light = light_mix * 2 >= RACER_COLOUR_STEPS ? game.light : game.last_light;
  scene.night = scene.light == RACER_NIGHT;
  scene.to_land = to_land;
  scene.land_mix = land_mix;
  scene.light_mix = light_mix;
}

static int land_step(int *to_land) {
  const float into = game.travelled - (float)(game.stage - 1) * RACER_STAGE_METRES;
  const float change_from = RACER_STAGE_METRES - RACER_QUIET_METRES;
  if (game.stage % RACER_LAND_STAGES || into < change_from) return 0;
  const int next = racer_land_of(game.stage + 1);
  if (next == game.land) return 0;
  *to_land = next;
  const int step = (int)((into - change_from) / RACER_QUIET_METRES * RACER_COLOUR_STEPS);
  return step < RACER_COLOUR_STEPS ? step : RACER_COLOUR_STEPS;
}

static int light_step(void) {
  const float into = game.travelled - (float)(game.stage - 1) * RACER_STAGE_METRES;
  if (into >= RACER_QUIET_METRES) return RACER_COLOUR_STEPS;
  const int step = (int)(into / RACER_QUIET_METRES * RACER_COLOUR_STEPS);
  return step > 0 ? step : 0;
}

static uint32_t lit(uint32_t colour, int from, int to, int step) {
  return mix(tinted(colour, from), tinted(colour, to), 255 * step / RACER_COLOUR_STEPS);
}

static uint32_t tinted(uint32_t colour, int light) {
  return mix(colour, racer_tints[light], racer_tint_shares[light]);
}

static uint32_t distant(uint32_t colour, float ahead) {
  if (!scene.night || ahead <= RACER_NIGHT_SIGHT) return colour;
  return mix(colour, BLACK, RACER_FAR_DIM_SHARE);
}

static void use_sky_layer(void) {
  const int top = (int)lroundf(horizon());
  layer = (struct sprite_frame){target->pixels, target->width, top < target->height ? top
    : target->height, target->stride};
  layer_top = 0;
}

static void use_road_layer(int clipped) {
  layer = *target;
  layer_top = 0;
  if (!clipped) return;
  const int top = (int)lroundf(horizon());
  layer.pixels = target->pixels + (size_t)top * (size_t)target->stride;
  layer.height = target->height - top;
  layer_top = top;
}

static void draw_sky(void) {
  use_sky_layer();
  const struct sky_mix wanted = sky_mix_now();
  if (land_ready(wanted.from_land) && land_ready(wanted.toward_land)) {
    draw_painted_sky(&wanted);
    return;
  }
  const float shift = (float)sky_offset();
  const float whole[4] = {0, 0, board_width(), horizon()};
  fill(whole, scene.sky, 0, SPRITE_FULL_OPACITY);
  draw_sun_and_moon(shift);
  const int coast = game.land == RACER_COAST;
  if (coast) {
    const float sea[4] = {0, horizon() - mock_px(RACER_SEA_HEIGHT), board_width() / 2,
      mock_px(RACER_SEA_HEIGHT)};
    fill(sea, tinted(RACER_SEA_COLOUR, scene.light), 0, SPRITE_FULL_OPACITY);
  }
  const uint32_t tones[3] = {scene.look.hill_near, scene.look.hill_far,
    scene.light == RACER_DUSK ? RACER_DUSK_SUN : scene.look.hill_accent};
  const int flat = game.land == RACER_DESERT;
  for (int i = 0; i < RACER_HILL_COUNT; i++) {
    const struct racer_hill *hill = &racer_hills[i];
    const float x = wrap(mock_px(hill->x) + shift);
    if (coast && x + mock_px(hill->width) < board_width() / 2) continue;
    const float spot[4] = {x, horizon() - mock_px(hill->height), mock_px(hill->width),
      mock_px(hill->height + 12)};
    fill(spot, tones[hill->tone], (int)lroundf(mock_px(flat ? 4 : 14)), SPRITE_FULL_OPACITY);
  }
}

static void draw_painted_sky(const struct sky_mix *wanted) {
  const struct sprite_image *sky = sky_to_show(wanted);
  sprite_strip(&layer, sky, 0, -sky_offset());
  draw_bodies(sky->width);
  draw_glints();
}

static void draw_glints(void) {
  const float night = night_share();
  if (night <= 0) return;
  const float shift = (float)sky_offset();
  for (int i = 0; i < RACER_STAR_COUNT; i++) {
    const struct sprite_image *star = racer_objects_star(i);
    if (!star) return;
    const float phase = (float)hud.clock_ms / TWINKLE_MS * 2 * HALF_TURN + (float)i * 1.7f;
    const float twinkle = TWINKLE_LOW + (1 - TWINKLE_LOW) * (0.5f + 0.5f * sinf(phase));
    const float x = wrap(mock_px(racer_stars[i][0]) + shift);
    const float y = mock_px(racer_stars[i][1]);
    const struct sprite_area area = {x - (float)star->width / 2, y - (float)star->height / 2,
      (float)star->width, (float)star->height};
    sprite_draw_scaled(&layer, star, area, (int)lroundf(SPRITE_FULL_OPACITY * twinkle * night));
  }
}

static float night_share(void) {
  const float mixed = (float)scene.light_mix / RACER_COLOUR_STEPS;
  if (game.light == RACER_NIGHT) return game.last_light == RACER_NIGHT ? 1.0f : mixed;
  return game.last_light == RACER_NIGHT ? 1.0f - mixed : 0.0f;
}

static const struct sprite_image *sky_to_show(const struct sky_mix *wanted) {
  const struct sprite_image *from = &art.lands[wanted->from_land].skies[wanted->from_light];
  if (!wanted->share) return from;
  const struct sprite_image *toward = &art.lands[wanted->toward_land].skies[wanted->toward_light];
  if (wanted->share >= SPRITE_FULL_OPACITY || from == toward) return toward;
  mix_sky_rows(wanted, from, toward);
  return same_skies(&art.mixed, wanted) ? &art.mixed_sky : from;
}

static void mix_sky_rows(const struct sky_mix *wanted, const struct sprite_image *from,
  const struct sprite_image *toward) {
  if (!memcmp(wanted, &art.mixed, sizeof *wanted)) return;
  if (memcmp(wanted, &art.mixing, sizeof *wanted)) {
    art.mixing = *wanted;
    art.mixed_rows = 0;
  }
  const int height = art.mixed_sky.height;
  const int rows = (height + SKY_MIX_STEPS - 1) / SKY_MIX_STEPS;
  sprite_image_mix(&art.mixed_sky, from, toward, wanted->share, art.mixed_rows, rows);
  art.mixed_rows += rows;
  if (art.mixed_rows >= height) art.mixed = *wanted;
}

static int same_skies(const struct sky_mix *a, const struct sky_mix *b) {
  return a->from_land == b->from_land && a->from_light == b->from_light &&
    a->toward_land == b->toward_land && a->toward_light == b->toward_light;
}

static struct sky_mix sky_mix_now(void) {
  if (scene.land_mix) {
    return (struct sky_mix){game.land, game.light, scene.to_land, game.light,
      255 * scene.land_mix / RACER_COLOUR_STEPS};
  }
  return (struct sky_mix){game.land, game.last_light, game.land, game.light,
    255 * scene.light_mix / RACER_COLOUR_STEPS};
}

static void draw_sun_and_moon(float shift) {
  if (scene.night) {
    for (int i = 0; i < RACER_STAR_COUNT; i++) {
      const float star[4] = {mock_px(racer_stars[i][0]), mock_px(racer_stars[i][1]),
        mock_px(RACER_STAR_SIZE), mock_px(RACER_STAR_SIZE)};
      fill(star, RACER_STAR_COLOUR, (int)lroundf(mock_px(3)), SPRITE_FULL_OPACITY);
    }
  }
  draw_drawn_body(game.last_light, body_shown(0), shift);
  draw_drawn_body(game.light, body_shown(1), shift);
}

static void draw_drawn_body(int light, float shown, float shift) {
  const int moon = light == RACER_NIGHT;
  const float size = moon ? RACER_MOON_SIZE : RACER_SUN_SIZE;
  const uint32_t colour = moon ? RACER_MOON_COLOUR : light == RACER_DUSK ? RACER_DUSK_SUN
    : RACER_SUN_COLOUR;
  const float spot[4] = {wrap(mock_px(RACER_BODY_X - size / 2) + shift),
    mock_px(RACER_BODY_Y - size / 2), mock_px(size), mock_px(size)};
  fill(spot, colour, (int)lroundf(mock_px(moon ? size / 2 : 18)),
    (int)lroundf(SPRITE_FULL_OPACITY * shown));
}

static void draw_bodies(int sky_width) {
  draw_body(game.last_light, body_shown(0), sky_width);
  draw_body(game.light, body_shown(1), sky_width);
}

static void draw_body(int light, float shown, int sky_width) {
  const struct sprite_image *body = racer_objects_sky_body(light);
  if (!body || shown <= 0 || sky_width <= 0) return;
  const float period = (float)sky_width;
  const float centre = fmodf(fmodf(mock_px(RACER_BODY_X) + (float)sky_offset(), period) + period,
    period);
  const float top = roundf(mock_px(RACER_BODY_Y) - (float)body->height / 2);
  const int opacity = (int)lroundf(SPRITE_FULL_OPACITY * shown);
  for (float left = roundf(centre - (float)body->width / 2) - period; left < board_width();
    left += period) {
    if (left + (float)body->width <= 0) continue;
    const struct sprite_area area = {left, top, (float)body->width, (float)body->height};
    sprite_draw_scaled(&layer, body, area, opacity);
  }
}

static float body_shown(int fading_in) {
  if (game.last_light == game.light) return fading_in;
  const float share = (float)scene.light_mix / RACER_COLOUR_STEPS;
  return fading_in ? fminf(1.0f, 2.0f * share) : 1.0f - share;
}

static void draw_road(void) {
  use_road_layer(!art.ready);
  draw_bands();
  cast_standing();
  lay_shadows();
  each_prop(draw_one_prop);
  draw_flat();
  static struct shape_list shapes;
  gather_shapes(&shapes);
  cast_shapes(&shapes);
  cast_player();
  cast_burst();
  cast_shards();
  lay_shadows();
  draw_shapes(&shapes);
  draw_player();
  draw_kicks();
  draw_shards();
}

static void draw_bands(void) {
  if (art.ready) racer_ground_lock();
  draw_band_rows();
  draw_pits();
  if (art.ready) racer_ground_unlock();
}

static void draw_band_rows(void) {
  if (art.ready) draw_painted_ground();
  else {
    const float ground[4] = {0, horizon(), board_width(), (float)board_tall - horizon()};
    fill(ground, scene.look.ground_dark, 0, SPRITE_FULL_OPACITY);
  }
  const float step = (float)ui_px(BAND_DESIGN_PX);
  const float first = horizon() + mock_px(RACER_ROAD_GAP);
  if (!art.ready) draw_far_plain_bands(first, step);
  int index = 0;
  for (float y = first; y < (float)board_tall; y += step) {
    const struct band band = band_at(y, index++);
    if (in_gap(ahead_at_row(y)) && in_gap(ahead_at_row(y + step))) continue;
    const float half = road_half() * band.share;
    const float centre = board_width() / 2 + racer_road_offset(&game, band.depth) * half;
    const int stripe = racer_stripe(&game, band.depth);
    if (art.ready && band.index < art.bands) draw_painted_band(&band);
    else draw_plain_band(&band, centre, half, stripe);
  }
}

static void draw_far_plain_bands(float first, float step) {
  const float start = first - step * ceilf((first - horizon()) / step);
  for (float y = start; y < first - step / 2; y += step) {
    const struct band band = band_at(fmaxf(y, horizon()), -1);
    const float half = road_half() * band.share;
    const float centre = board_width() / 2 + racer_road_offset(&game, band.depth) * half;
    draw_plain_band(&band, centre, half, 0);
  }
}

static struct band band_at(float y, int index) {
  const float top = horizon();
  const float share = (y + (float)ui_px(BAND_DESIGN_PX) / 2 - top) / ((float)board_tall - top);
  const float depth = 1.0f / share;
  return (struct band){y, share, (depth - 1.0f) * RACER_DEPTH_METRES, depth, index};
}

static void draw_plain_band(const struct band *band, float centre, float half, int stripe) {
  const float width = board_width();
  const float tall = (float)ui_px(BAND_DESIGN_PX);
  if (!stripe) {
    const float light[4] = {0, band->y, width, tall};
    fill(light, scene.look.ground_light, 0, SPRITE_FULL_OPACITY);
  }
  const float rumble = half * (RACER_RUMBLE_EDGE - RACER_ROAD_EDGE);
  if (game.land == RACER_COAST) {
    const float sand = half * RACER_SAND_SHARE;
    const float left_sand[4] = {centre - half - rumble - sand, band->y, sand, tall};
    const float right_sand[4] = {centre + half + rumble, band->y, sand, tall};
    fill(left_sand, scene.look.verge, 0, SPRITE_FULL_OPACITY);
    fill(right_sand, scene.look.verge, 0, SPRITE_FULL_OPACITY);
  }
  const uint32_t road_dark = mix(SURFACE_2, BLACK, RACER_ROAD_DARK_SHARE);
  const uint32_t light_dark = mix(RACER_ROAD_LIGHT, BLACK, RACER_ROAD_DARK_SHARE);
  const uint32_t rumble_colour = stripe ? BRAND_ORANGE : TEXT_1;
  const float left[4] = {centre - half - rumble, band->y, rumble, tall};
  const float right[4] = {centre + half, band->y, rumble, tall};
  const float surface[4] = {centre - half, band->y, 2 * half, tall};
  const int dark = scene.night && band->ahead > RACER_NIGHT_SIGHT;
  const uint32_t surface_colour = stripe ? (dark ? road_dark : SURFACE_2)
    : (dark ? light_dark : RACER_ROAD_LIGHT);
  const uint32_t edge = dark ? distant(rumble_colour, band->ahead) : rumble_colour;
  fill(left, edge, 0, SPRITE_FULL_OPACITY);
  fill(right, edge, 0, SPRITE_FULL_OPACITY);
  fill(surface, surface_colour, 0, SPRITE_FULL_OPACITY);
  if (!stripe) return;
  for (int side = -1; side <= 1; side += 2) {
    const float dash = half * RACER_DASH_SHARE;
    const float line[4] = {centre + (float)side * half / 3 - dash / 2, band->y, dash, tall};
    fill(line, TEXT_4, 0, SPRITE_FULL_OPACITY);
  }
}

static void draw_painted_ground(void) {
  const float top = horizon();
  const int first = (int)lroundf(top + mock_px(RACER_ROAD_GAP));
  const struct band far = band_at((float)first, 0);
  const struct band_source source = band_source_of(&far);
  for (int y = (int)lroundf(top); y < first; y++) {
    draw_painted_row(&source, y, (y - (int)lroundf(top)) % art.band_px);
  }
  blend_horizon((int)lroundf(top));
}

static void blend_horizon(int top) {
  if (top < 2 || top + HORIZON_BLEND_ROWS > target->height) return;
  const uint32_t *sky = target->pixels + (size_t)(top - 2) * (size_t)target->stride;
  for (int row = 0; row < HORIZON_BLEND_ROWS; row++) {
    uint32_t *line = target->pixels + (size_t)(top - 1 + row) * (size_t)target->stride;
    const int share = SPRITE_FULL_OPACITY * (HORIZON_BLEND_ROWS - row) / (HORIZON_BLEND_ROWS + 1);
    for (int x = 0; x < target->width; x++) line[x] = mix(line[x], sky[x], share) | SPRITE_OPAQUE;
  }
}

static uint32_t art_ground(int land) {
  return lit(art_grounds[land], game.last_light, game.light, scene.light_mix);
}

static int land_ahead(float ahead) {
  return racer_land_of((int)((game.travelled + ahead) / RACER_STAGE_METRES) + 1);
}

static void draw_painted_band(const struct band *band) {
  const int first = (int)lroundf(band->y);
  const int last = (int)lroundf(band->y + (float)art.band_px);
  const struct band_source source = band_source_of(band);
  for (int y = first; y < last && y - first < art.band_px; y++) {
    draw_painted_row(&source, y, y - first);
  }
}

static struct band_source band_source_of(const struct band *band) {
  const double half_wide = (double)RACER_NORMAL_ROAD_HALF * board_px / RACER_WIDTH * band->share;
  return (struct band_source){band->index, (float)half_wide,
    (float)lround(2 * half_wide * RACER_RUMBLE_EDGE),
    (float)fmax(1.0, (double)lround(half_wide * RACER_SAND_SHARE))};
}

static void draw_painted_row(const struct band_source *source, int y, int band_row) {
  const float top = horizon();
  const float share = fmaxf(LEAST_SHARE, ((float)y + 0.5f - top) / ((float)board_tall - top));
  const float depth = 1.0f / share;
  const float ahead = (depth - 1.0f) * RACER_DEPTH_METRES;
  const float half = road_half() * share;
  const float centre = board_width() / 2 + racer_road_offset(&game, depth) * half;
  const float row_metres = RACER_DEPTH_METRES / (((float)board_tall - top) * share * share);
  const int stripe = row_metres < RACER_STRIPE_METRES / 2 && racer_stripe(&game, depth);
  const int land = land_ahead(fminf(ahead, GROUND_SIGHT));
  const int screen_y = y - layer_top;
  const float road = 2 * half * RACER_RUMBLE_EDGE;
  const struct sprite_span road_span = {centre - road / 2, centre + road / 2};
  draw_ground_row(land, y, centre, road_span);
  if (land == RACER_COAST) {
    const float verge = half * RACER_SAND_SHARE;
    const uint32_t *verge_row = row_of(&art.lit_verge[scene.light],
      source->index * art.band_px + band_row);
    sprite_row_fit(&layer, screen_y, verge_row, (int)source->verge,
      (struct sprite_span){road_span.from - verge, road_span.from});
    sprite_row_fit(&layer, screen_y, verge_row, (int)source->verge,
      (struct sprite_span){road_span.to, road_span.to + verge});
  }
  const int lit = scene.light && __atomic_load_n(&art.road_lit, __ATOMIC_ACQUIRE);
  const struct sprite_image *road_image = lit ? &art.lit_road[scene.light] : &art.road;
  const int block = stripe ? ROAD_STRIPE : ROAD_PLAIN;
  const uint32_t *road_row = row_of(road_image,
    (block * art.bands + source->index) * art.band_px + band_row);
  sprite_row_span(&layer, screen_y, road_row, (int)source->road, road_span,
    (struct sprite_span){0, source->road});
  if (scene.night && ahead > RACER_NIGHT_SIGHT) {
    const float shade[4] = {road_span.from, (float)y, road, 1};
    fill(shade, BLACK, 0, RACER_ROAD_DARK_SHARE);
  }
  haze_row(land, y, share, (struct sprite_span){road_span.from - half * RACER_SAND_SHARE,
    road_span.to + half * RACER_SAND_SHARE});
}

static void haze_row(int land, int y, float share, struct sprite_span span) {
  if (share >= HAZE_SHARE) return;
  const uint32_t mean = racer_ground_mean((struct racer_ground_key){land, scene.light});
  const float spot[4] = {floorf(span.from), (float)y, ceilf(span.to) - floorf(span.from), 1};
  const int opacity = (int)lroundf((1.0f - share / HAZE_SHARE) * SPRITE_FULL_OPACITY);
  fill(spot, mean ? mean : art_ground(land), 0, opacity);
}

static void draw_ground_row(int land, int y, float centre, struct sprite_span hole) {
  const struct racer_ground_key key = {land, scene.light};
  struct racer_ground_row row;
  const int screen_y = y - layer_top;
  if (screen_y < 0 || screen_y >= layer.height) return;
  if (!racer_ground_row(key, game.travelled, y, &row)) {
    const uint32_t mean = racer_ground_mean(key);
    const float line[4] = {0, (float)y, board_width(), 1};
    fill(line, mean ? mean : art_ground(land), 0, SPRITE_FULL_OPACITY);
    return;
  }
  uint32_t *line = layer.pixels + (size_t)screen_y * (size_t)layer.stride;
  const int origin = (int)lroundf(centre);
  const int left = clamp_px((int)floorf(hole.from) + HOLE_MARGIN);
  const int right = clamp_px((int)ceilf(hole.to) - HOLE_MARGIN);
  if (right <= left) {
    racer_ground_put(&row, line, (struct racer_ground_span){0, layer.width, origin});
    return;
  }
  racer_ground_put(&row, line, (struct racer_ground_span){0, left, origin});
  racer_ground_put(&row, line, (struct racer_ground_span){right, layer.width, origin});
}

static int clamp_px(int x) {
  return x < 0 ? 0 : x > layer.width ? layer.width : x;
}

static const uint32_t *row_of(const struct sprite_image *image, int row) {
  const int kept = row < image->height ? row : image->height - 1;
  return image->pixels + (size_t)kept * (size_t)image->width;
}

static int in_gap(float ahead) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game.jumps[i];
    if (!jump->ramps || !jump->gap) continue;
    const float from = jump->ahead + jump->flight * RACER_GAP_FROM;
    const float to = jump->ahead + jump->flight * RACER_GAP_TO;
    if (ahead >= from && ahead < to) return 1;
  }
  return 0;
}

static void each_prop(void (*visit)(const struct racer_spot *spot, int index, int land)) {
  for (int side = -1; side <= 1; side += 2) {
    const float offset = side < 0 ? 0.0f : RACER_PROP_METRES / 2;
    const int first = (int)ceilf((game.travelled - offset) / RACER_PROP_METRES);
    for (int k = first + RACER_PROPS_A_SIDE - 1; k >= first; k--) {
      const float ahead = (float)k * RACER_PROP_METRES + offset - game.travelled;
      struct racer_spot spot;
      if (ahead < 0 || in_gap(ahead) ||
        !racer_project_at(&game, ahead, (float)side * RACER_PROP_X, &spot)) {
        continue;
      }
      visit(&spot, k, land_ahead(ahead));
    }
  }
}

static void draw_one_prop(const struct racer_spot *spot, int index, int land) {
  if (!draw_prop_art(spot, index, land)) draw_prop(spot, index);
}

static int draw_prop_art(const struct racer_spot *spot, int index, int land) {
  if (!land_ready(land)) return 0;
  const struct prop_view view = prop_view_of(spot, index, land);
  const struct sprite_image *lit =
    &art.lands[land].lit_props[scene.light][view.kind][view.size];
  const struct sprite_image *cell = lit->pixels ? lit : art.lands[land].props[view.kind][view.size];
  const float width = (float)cell->width * view.shrink;
  const float height = (float)cell->height * view.shrink;
  const struct sprite_area area = {field_px(spot->x) - width / 2,
    field_px(spot->bottom) - height - (float)layer_top, width, height};
  racer_objects_put(&layer, cell, area, SPRITE_FULL_OPACITY);
  return 1;
}

static struct prop_view prop_view_of(const struct racer_spot *spot, int index, int land) {
  const int *kinds = land_props[land];
  const int kind_count = kinds[PROP_KINDS_A_LAND - 1] < 0 ? PROP_KINDS_A_LAND - 1
    : PROP_KINDS_A_LAND;
  const int day_kind = kinds[(index % kind_count + kind_count) % kind_count];
  const int kind = scene.night && night_props[day_kind] ? night_props[day_kind] : day_kind;
  const float size = field_px(RACER_CAR_SIZE) * spot->scale;
  int larger = 0;
  for (int i = 1; i < PROP_SIZES; i++) {
    if (mock_px(prop_heights[i]) >= size) larger = i;
  }
  return (struct prop_view){kind, larger, size / mock_px(prop_heights[larger])};
}

static void draw_prop(const struct racer_spot *spot, int index) {
  const float size = field_px(RACER_CAR_SIZE) * spot->scale;
  const float x = field_px(spot->x);
  const float bottom = field_px(spot->bottom);
  const uint32_t prop = scene.look.prop;
  const uint32_t top = scene.look.prop_top;
  const int land = game.land;
  if (land == RACER_COAST) {
    const float post[4] = {x - size * 0.04f, bottom - size * 0.4f, size * 0.08f, size * 0.4f};
    fill(post, prop, (int)lroundf(size * 0.03f), SPRITE_FULL_OPACITY);
    return;
  }
  if (land == RACER_DESERT) {
    const float trunk[4] = {x - size * 0.06f, bottom - size * 0.7f, size * 0.12f, size * 0.7f};
    const float arm[4] = {x + size * 0.06f, bottom - size * 0.5f, size * 0.1f, size * 0.28f};
    fill(trunk, prop, (int)lroundf(size * 0.06f), SPRITE_FULL_OPACITY);
    fill(arm, top, (int)lroundf(size * 0.05f), SPRITE_FULL_OPACITY);
    return;
  }
  if (land == RACER_CITY) {
    const float tall = index % 3 == 0 ? 1.6f : index % 3 == 1 ? 1.1f : 1.35f;
    const float building[4] = {x - size * 0.3f, bottom - size * tall, size * 0.6f, size * tall};
    fill(building, prop, (int)lroundf(size * 0.05f), SPRITE_FULL_OPACITY);
    for (int row = 0; row < 2; row++) {
      const float window[4] = {x - size * 0.12f, bottom - size * tall * (0.8f - 0.35f * row),
        size * 0.24f, size * 0.14f};
      fill(window, scene.night ? RACER_WINDOW_COLOUR : top, (int)lroundf(size * 0.03f),
        SPRITE_FULL_OPACITY);
    }
    return;
  }
  const float trunk[4] = {x - size * 0.05f, bottom - size * 0.3f, size * 0.1f, size * 0.3f};
  const float crown[4] = {x - size * 0.25f, bottom - size * 0.8f, size * 0.5f, size * 0.55f};
  fill(trunk, land == RACER_SNOW ? RACER_LOG_COLOUR : prop, 0, SPRITE_FULL_OPACITY);
  fill(crown, land == RACER_SNOW ? prop : top, (int)lroundf(size * 0.12f), SPRITE_FULL_OPACITY);
  if (land != RACER_SNOW) return;
  const float cap[4] = {x - size * 0.2f, bottom - size * 0.82f, size * 0.4f, size * 0.2f};
  fill(cap, top, (int)lroundf(size * 0.1f), SPRITE_FULL_OPACITY);
}

static void draw_flat(void) {
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game.hazards[i];
    if (hazard->kind == RACER_SAND || hazard->kind == RACER_ICE) draw_patch(hazard);
  }
  for (int i = 0; i < RACER_JUMPS; i++) {
    if (game.jumps[i].ramps) draw_jump_flat(&game.jumps[i]);
  }
}

static void draw_jump_flat(const struct racer_jump *jump) {
  if (draw_painted_jump(jump)) return;
  const int dashes = racer_tour_of(game.stage) < RACER_DASH_TOUR;
  for (int lane = 0; lane < RACER_LANES; lane++) {
    if (!(jump->ramps & 1u << lane)) continue;
    for (float back = RACER_DASH_REACH; dashes && back > RACER_RAMP_METRES + 1;
      back -= RACER_DASH_METRES) {
      draw_lane_bar(jump->ahead - back, lane, 0.08f, 0.05f,
        distant(PRIMARY, jump->ahead - back));
    }
    for (int bar = 0; bar < RACER_RAMP_BARS; bar++) {
      const float share = (float)(bar + 1) / RACER_RAMP_BARS;
      const float ahead = jump->ahead - RACER_RAMP_METRES * (1.0f - share * 0.85f);
      const uint32_t colour = mix(PRIMARY, BG, 150 - 75 * bar);
      draw_lane_bar(ahead, lane, 0.45f + 0.25f * share, 0.07f + 0.03f * share,
        distant(colour, ahead));
    }
  }
  for (int cone = 0; jump->gap && cone < 2 * RACER_GAP_EDGE_CHIPS; cone++) {
    struct racer_spot spot;
    float ahead;
    if (!gap_cone_at(jump, cone, &spot, &ahead)) continue;
    const float size = mock_px(RACER_CHIP_SIZE) * GAP_CONE_SHARE * spot.scale;
    const float body[4] = {field_px(spot.x) - size / 2, field_px(spot.bottom) - size / 2, size,
      size / 2};
    fill(body, BRAND_ORANGE, (int)lroundf(size * 0.2f), SPRITE_FULL_OPACITY);
  }
}

static void draw_patch(const struct racer_hazard *hazard) {
  if (draw_painted_patch(hazard)) return;
  const uint32_t base = hazard->kind == RACER_SAND ? RACER_SAND_PATCH : RACER_ICE_PATCH;
  for (int part = RACER_PATCH_PARTS - 1; part >= 0; part--) {
    const float near = hazard->ahead + hazard->length * (float)part / RACER_PATCH_PARTS;
    const float far = hazard->ahead + hazard->length * (float)(part + 1) / RACER_PATCH_PARTS;
    struct racer_spot near_spot;
    struct racer_spot far_spot;
    const float x = racer_lane_x(hazard->lane);
    if (!racer_project_at(&game, fmaxf(near, 0.0f), x, &near_spot)) continue;
    if (!racer_project_at(&game, far, x, &far_spot)) far_spot = near_spot;
    const float width = field_px(RACER_ROAD_HALF * RACER_LANE_WIDTH) * 0.85f * near_spot.scale;
    const float top = field_px(far_spot.bottom);
    const float spot[4] = {field_px(near_spot.x) - width / 2, top, width,
      field_px(near_spot.bottom) - top};
    fill(spot, distant(base, near), (int)lroundf(width * 0.08f), SPRITE_FULL_OPACITY);
  }
}

static int draw_painted_patch(const struct racer_hazard *hazard) {
  if (!racer_objects_ready()) return 0;
  const enum racer_object object = hazard->kind == RACER_SAND ? RACER_OBJECT_SAND
    : RACER_OBJECT_ICE;
  const float x = racer_lane_x(hazard->lane);
  const float near = fmaxf(hazard->ahead, PATCH_NEAREST_AHEAD);
  const float far = fminf(hazard->ahead + hazard->length, RACER_SPAWN_AHEAD);
  struct racer_spot near_spot;
  struct racer_spot far_spot;
  if (far <= near || !racer_project_at(&game, near, x, &near_spot) ||
    !racer_project_at(&game, far, x, &far_spot)) {
    return 1;
  }
  const struct sprite_image *strip = racer_effects_strip(hazard->kind == RACER_ICE);
  const float lane = field_px(RACER_ROAD_HALF * RACER_LANE_WIDTH) *
    (strip ? PATCH_STRIP_SHARE : PATCH_LANE_SHARE);
  const struct sprite_image *image = strip ? strip : racer_objects_image(object,
    lane * near_spot.scale, shade_at(far));
  const int top = (int)floorf(field_px(far_spot.bottom));
  const int bottom = (int)ceilf(field_px(near_spot.bottom));
  for (int y = top < layer_top ? layer_top : top; y < bottom && y - layer_top < layer.height; y++) {
    const float ahead = ahead_at_row((float)y + 0.5f);
    struct racer_spot spot;
    if (!racer_project_at(&game, ahead, x, &spot)) continue;
    const int row = strip ? (int)((1.0f - (ahead - hazard->ahead) / hazard->length) *
      (float)image->height) : patch_row(image->height, ahead - hazard->ahead, hazard->length);
    if (row < 0 || row >= image->height) continue;
    draw_image_row(image, row, y, (struct sprite_span){field_px(spot.x) - lane * spot.scale / 2,
      field_px(spot.x) + lane * spot.scale / 2});
  }
  return 1;
}

static void draw_image_row(const struct sprite_image *image, int row, int y,
  struct sprite_span span) {
  const struct sprite_frame line = {layer.pixels + (size_t)(y - layer_top) * (size_t)layer.stride,
    layer.width, 1, layer.stride};
  const struct sprite_area area = {span.from, -(float)row, span.to - span.from,
    (float)image->height};
  racer_objects_put(&line, image, area, SPRITE_FULL_OPACITY);
}

static int patch_row(int rows, float metres, float length) {
  const float end = fminf(PATCH_END_METRES, length * PATCH_END_MOST);
  const float edge = (float)rows * PATCH_END_ROWS;
  if (metres < end) return rows - 1 - (int)(metres / end * edge);
  if (metres > length - end) return (int)((length - metres) / end * edge);
  const float middle = (float)rows * PATCH_MIDDLE_FROM;
  const float span = (float)rows * (1.0f - 2 * PATCH_MIDDLE_FROM);
  const float phase = fmodf((metres - end) / PATCH_TILE_METRES, 2.0f);
  return (int)(middle + span * (phase < 1.0f ? phase : 2.0f - phase));
}

static float ahead_at_row(float y) {
  const float share = (y - horizon()) / (field_px(RACER_HEIGHT) - horizon());
  return share <= 0 ? GROUND_SIGHT : (1.0f / share - 1.0f) * RACER_DEPTH_METRES;
}

static void draw_lane_bar(float ahead, int lane, float width_share, float height, uint32_t colour) {
  struct racer_spot spot;
  if (ahead < 0 || !racer_project_at(&game, ahead, racer_lane_x(lane), &spot)) return;
  const float width = field_px(RACER_ROAD_HALF * RACER_LANE_WIDTH) * width_share * spot.scale;
  const float tall = field_px(RACER_CAR_SIZE) * height * spot.scale;
  const float bar[4] = {field_px(spot.x) - width / 2, field_px(spot.bottom) - tall, width, tall};
  fill(bar, colour, (int)lroundf(tall * 0.4f), SPRITE_FULL_OPACITY);
}

static struct racer_shadow_light shadow_light(float share) {
  static const float strengths[RACER_LIGHTS] = {255, 235, 100, 225};
  const float to_mock = RACER_MOCK_WIDTH / board_width();
  const float period = art.ready ? (float)art.mixed_sky.width * to_mock
    : RACER_MOCK_WIDTH + RACER_SKY_WRAP;
  const float mixed = (float)scene.light_mix / RACER_COLOUR_STEPS;
  const float lean = 1.0f - (1.0f - MOON_LEAN) * night_share();
  return (struct racer_shadow_light){lean * racer_shadow_drift((float)sky_offset() * to_mock,
    period), (int)lroundf(share * (strengths[game.last_light] +
    (strengths[game.light] - strengths[game.last_light]) * mixed))};
}

static void cast(const struct racer_shadow *shadow, struct racer_shadow_place place) {
  cast_share(shadow, place, 1.0f);
}

static void cast_share(const struct racer_shadow *shadow, struct racer_shadow_place place,
  float share) {
  place.ground -= (float)layer_top;
  const struct racer_shadow_light light = shadow_light(share);
  if (!shadow) {
    cast_plain(&place, light.drift);
    return;
  }
  racer_shadow_cast(shadow, &place, &light);
}

static void cast_plain(const struct racer_shadow_place *place, float drift) {
  const struct racer_plain_shadow bar = racer_plain_shadow_at(place->width, place->lift,
    drift);
  const int left = (int)lroundf(place->centre + bar.left);
  const int top = (int)lroundf(place->ground + bar.top);
  const struct sprite_rect rect = {left, top, (int)lroundf(place->centre + bar.left + bar.width) -
    left, (int)lroundf(place->ground + bar.top + bar.height) - top};
  racer_shadow_cast_bar(rect, rect.height / 2,
    scene.night ? RACER_PLAIN_MOON_SHADOW_OPA : RACER_PLAIN_SHADOW_OPA);
}

static void lay_shadows(void) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game.jumps[i];
    struct gap_view view;
    if (!jump->ramps || !jump->gap || !gap_view_of(jump, &view)) continue;
    racer_shadow_clear_rows((int)lroundf(view.far_y), (int)lroundf(view.near_y));
  }
  racer_shadow_lay(&layer);
}

static void cast_standing(void) {
  each_prop(cast_prop);
  for (int i = 0; i < RACER_JUMPS; i++) {
    for (int lane = 0; lane < RACER_LANES; lane++) {
      if (game.jumps[i].ramps & 1u << lane) cast_ramp(&game.jumps[i], lane);
    }
    if (game.jumps[i].ramps && game.jumps[i].gap) cast_gap_cones(&game.jumps[i]);
  }
}

static void cast_prop(const struct racer_spot *spot, int index, int land) {
  const float size = field_px(RACER_CAR_SIZE) * spot->scale;
  struct racer_shadow_place place = {field_px(spot->x), field_px(spot->bottom),
    size * racer_plain_prop_width(game.land), 0};
  if (!land_ready(land)) {
    cast(NULL, place);
    return;
  }
  const struct prop_view view = prop_view_of(spot, index, land);
  place.width = (float)art.lands[land].props[view.kind][view.size]->width * view.shrink;
  cast_share(&art.lands[land].shadows[view.kind], place, VERGE_SHADOW_SHARE);
}

static void cast_ramp(const struct racer_jump *jump, int lane) {
  struct sprite_area area;
  const struct racer_shadow *shadow = racer_objects_shadow(RACER_OBJECT_RAMP);
  if (!shadow || !ramp_area(jump, lane, &area)) return;
  cast(shadow, (struct racer_shadow_place){area.x + area.width / 2,
    area.y + area.height * (1.0f - RAMP_SHADOW_RAISED) + (float)layer_top, area.width, 0});
}

static void cast_gap_cones(const struct racer_jump *jump) {
  for (int cone = 0; cone < 2 * RACER_GAP_EDGE_CHIPS; cone++) {
    struct racer_spot spot;
    float ahead;
    if (!gap_cone_at(jump, cone, &spot, &ahead)) continue;
    cast(racer_objects_shadow(RACER_OBJECT_CONE), (struct racer_shadow_place){field_px(spot.x),
      field_px(spot.bottom), mock_px(RACER_CHIP_SIZE) * GAP_CONE_SHARE * spot.scale, 0});
  }
}

static int gap_cone_at(const struct racer_jump *jump, int cone, struct racer_spot *spot,
  float *ahead) {
  const float x = -1.0f + 2.0f * ((float)(cone % RACER_GAP_EDGE_CHIPS) + 0.5f) /
    RACER_GAP_EDGE_CHIPS;
  *ahead = jump->ahead + jump->flight * (cone < RACER_GAP_EDGE_CHIPS ? RACER_GAP_FROM
    : RACER_GAP_TO);
  return *ahead >= 0 && racer_project_at(&game, *ahead, x, spot);
}

static void cast_shapes(const struct shape_list *list) {
  for (int i = 0; i < list->count; i++) cast_shape(&list->spots[i]);
}

static void cast_shape(const struct shape_spot *spot) {
  if (spot->shape == SHAPE_CAR) {
    cast_traffic(&game.items[spot->index]);
    return;
  }
  const float x = racer_lane_x(spot->lane);
  const int pickup = spot->shape == SHAPE_CHIP || spot->shape == SHAPE_AIR_CHIP;
  const struct knock knock = shape_knock(spot);
  struct racer_spot place;
  if (pickup ? !racer_project_at(&game, spot->ahead, x, &place)
    : !project_shape(spot, &knock, &place)) return;
  if (pickup) {
    const int prize = spot->shape == SHAPE_CHIP
      ? racer_prize_at(&game.items[spot->index], spot->part)
      : racer_air_prize_at(&game.jumps[spot->index], spot->part);
    const struct racer_shadow *shadow = prize
      ? racer_objects_prize_shadow(prize, hud.clock_ms / PRIZE_TURN_MS)
      : racer_objects_shadow(RACER_OBJECT_CHIP);
    cast_pickup(shadow, &place, mock_px(RACER_CHIP_SIZE) * (prize ? RACER_PRIZE_SCALE : 1.0f),
      spot->shape == SHAPE_AIR_CHIP ? chip_rise(spot) : 0.0f);
    return;
  }
  const enum racer_object object = shape_object(spot->shape);
  const float width = field_px(RACER_CAR_SIZE) * place.scale * shape_share(spot->shape);
  const struct racer_shadow *damaged = knock.on ? racer_damage_shadow(object, knock.frame) : NULL;
  if (damaged) {
    cast(damaged, (struct racer_shadow_place){field_px(place.x), field_px(place.bottom),
      width * damaged->image_width / (float)racer_objects_whole_width(object), knock.lift});
    return;
  }
  cast(racer_objects_shadow(object), (struct racer_shadow_place){field_px(place.x),
    field_px(place.bottom), width, 0});
}

static void cast_traffic(const struct racer_item *item) {
  struct racer_spot spot;
  if (scene.night && item->ahead > RACER_NIGHT_SIGHT) return;
  const struct knock knock = car_knock(item);
  if (!project_car(item, &knock, &spot)) return;
  cast(racer_objects_shadow(car_object(item)), (struct racer_shadow_place){field_px(spot.x),
    field_px(spot.bottom), field_px(RACER_CAR_SIZE) * spot.scale, 0});
}

static void cast_pickup(const struct racer_shadow *shadow, const struct racer_spot *spot,
  float size, float rise) {
  cast(shadow, (struct racer_shadow_place){field_px(spot->x), field_px(spot->bottom),
    size * spot->scale, rise});
}

static void cast_player(void) {
  const int crashed = game.crash_ms > 0 || game.over;
  const int hidden = game.blink_ms > 0 && game.blink_ms / RACER_BLINK_STEP_MS % 2;
  if (crashed ? fell : hidden) return;
  const int painted = racer_objects_ready();
  const float tilt = game.tilt;
  const int lean = (int)lroundf(tilt);
  struct racer_shadow_place place = {board_width() / 2, field_px(RACER_HEIGHT) -
    mock_px(RACER_PLAYER_LIFT), field_px(RACER_CAR_SIZE), racer_lift(&game)};
  if (crashed) {
    const struct sprite_image *wreck = racer_objects_crash(crash_look, crash_frame(), scene.light);
    if (wreck) place.width = (float)wreck->width;
    cast(racer_objects_crash_shadow(crash_look, crash_frame()), place);
    return;
  }
  const struct sprite_image *car = racer_objects_player(lean, scene.light);
  const float landing = (float)game.landing_ms / RACER_LANDING_MS * RACER_LANDING_SQUASH;
  if (car) place.width = (float)car->width * (1 + landing * 0.25f);
  if (painted) place.centre += mock_px(RACER_LEAN_PER_TILT * tilt);
  cast(racer_objects_player_shadow(place.lift > 0 ? 0 : lean), place);
}

static void cast_burst(void) {
  struct racer_spot spot;
  if (!game.burst.kind ||
    !racer_project_at(&game, fmaxf(game.burst.ahead, 0.0f), game.burst.x, &spot)) return;
  const float spread = ease_out(1.0f - (float)game.burst.ms / RACER_BURST_MS);
  const float ground = field_px(spot.bottom);
  const float y = ground - mock_px(60) * spot.scale;
  const int painted = racer_objects_ready();
  const float grow = !painted ? 1.0f : game.burst.kind == RACER_CAR_BURST
    ? CAR_PART_SCALE * CAR_PART_SHADOW : PAINTED_SHARD_SCALE;
  for (int i = 0; i < RACER_SHARD_COUNT * (painted ? 2 : 1); i++) {
    const struct racer_shard *shard = &racer_shards[i % RACER_SHARD_COUNT];
    const float side = i < RACER_SHARD_COUNT ? 1.0f : -1.0f;
    const float far = i < RACER_SHARD_COUNT ? 1.0f : 0.6f;
    cast_shard(field_px(spot.x) + side * mock_px(shard->x) * spread * spot.scale * far,
      y + mock_px(shard->y) * spread * spot.scale * far, ground,
      mock_px(shard->size) * grow * spot.scale, spot.scale);
  }
}

static void cast_shards(void) {
  if (shards_gone()) return;
  const float grow = painted_shards() ? CAR_PART_SCALE * CAR_PART_SHADOW : 1.0f;
  const float spread = ease_out(crash_spent());
  const float side = game.crash_side < 0 ? -1.0f : 1.0f;
  const float x = board_width() / 2 + side * mock_px(RACER_SHARD_REACH);
  const float y = field_px(RACER_HEIGHT) - mock_px(90);
  const float ground = field_px(RACER_HEIGHT) - mock_px(RACER_PLAYER_LIFT);
  for (int i = 0; i < RACER_SHARD_COUNT; i++) {
    const struct racer_shard *shard = &racer_shards[i];
    if (part_left_out(i)) continue;
    cast_shard(x + mock_px(shard->x) * spread, y + mock_px(shard->y) * spread, ground,
      mock_px(shard->size) * grow, 1.0f);
  }
}

static void cast_shard(float x, float y, float ground, float size, float scale) {
  const float foot = y + size / 2;
  const float lift = racer_shard_lift((ground - foot) / mock_px(scale));
  cast(racer_objects_shadow(RACER_OBJECT_CHIP), (struct racer_shadow_place){x,
    fmaxf(ground, foot), size, lift});
}

static int crash_frame(void) {
  return (int)(crash_spent() * RACER_CRASH_FRAMES);
}

static float crash_spent(void) {
  if (!game.over) return racer_crash_share(&game);
  return fminf(1.0f, (float)(hud.clock_ms - crashed_at_ms) / RACER_CRASH_MS);
}

static int damage_frame(void) {
  const float spent = crash_spent();
  return spent < FIRST_DAMAGE_UNTIL ? 0 : spent < SECOND_DAMAGE_UNTIL ? 1 : 2;
}

static struct knock knock_of(float metres, float across) {
  const float pushed = ease_out(crash_spent());
  const float side = game.crash_side < 0 ? -1.0f : 1.0f;
  return (struct knock){1, damage_frame(), metres * pushed, side * across * pushed, 0};
}

static struct knock car_knock(const struct racer_item *item) {
  const struct racer_hit hit = racer_traffic_hit();
  if (hit.kind != RACER_HIT_CAR || &game.items[hit.slot] != item) return (struct knock){0};
  return knock_of(CAR_KNOCK_METRES, CAR_KNOCK_ACROSS);
}

static struct knock shape_knock(const struct shape_spot *spot) {
  const struct racer_hit hit = racer_traffic_hit();
  const int cone = spot->shape == SHAPE_CONE;
  if ((!cone && spot->shape != SHAPE_LOG) || hit.kind != RACER_HIT_HAZARD ||
    hit.slot != spot->index || spot->ahead >= RACER_CONE_METRES) return (struct knock){0};
  if (!cone) return knock_of(LOG_KNOCK_METRES, LOG_KNOCK_ACROSS);
  struct knock knock = knock_of(CONE_KNOCK_METRES, CONE_KNOCK_ACROSS);
  const float flown = crash_spent() / CONE_LANDS_AT;
  knock.lift = flown < 1.0f ? sinf(HALF_TURN * flown) : 0.0f;
  return knock;
}

static int project_car(const struct racer_item *item, const struct knock *knock,
  struct racer_spot *place) {
  return racer_project_at(&game, item->ahead + knock->ahead, item->x + knock->across, place);
}

static int project_shape(const struct shape_spot *spot, const struct knock *knock,
  struct racer_spot *place) {
  if (spot->ahead < -2) return 0;
  return racer_project_at(&game, fmaxf(spot->ahead, 0.0f) + knock->ahead,
    racer_lane_x(spot->lane) + knock->across, place);
}

static int draw_damaged(enum racer_object object, const struct racer_damage_look *look,
  const struct racer_spot *place, float width, float lift) {
  const struct sprite_image *image = racer_damage_image(object, *look);
  if (!image) return 0;
  const float scale = width / (float)racer_objects_whole_width(object);
  const float wide = (float)image->width * scale;
  const float tall = (float)image->height * scale;
  const struct sprite_area area = {field_px(place->x) - wide / 2, field_px(place->bottom) - tall -
    mock_px(CONE_KNOCK_LIFT) * lift * place->scale - (float)layer_top, wide, tall};
  if (object == RACER_OBJECT_CONE && game.crash_side < 0) {
    const struct sprite_rect rect = {(int)lroundf(area.x), (int)lroundf(area.y),
      (int)lroundf(wide), (int)lroundf(tall)};
    sprite_draw_mirrored(&layer, image, rect, SPRITE_MIRROR_ACROSS, SPRITE_FULL_OPACITY);
    return 1;
  }
  racer_objects_put(&layer, image, area, SPRITE_FULL_OPACITY);
  return 1;
}

static float shape_share(int shape) {
  return shape == SHAPE_LOG ? 1.0f : shape == SHAPE_CONE ? 0.3f : 0.45f;
}

static enum racer_object shape_object(int shape) {
  return shape == SHAPE_LOG ? RACER_OBJECT_LOG : shape == SHAPE_CONE ? RACER_OBJECT_CONE
    : RACER_OBJECT_BARRIER;
}

static enum racer_object car_object(const struct racer_item *item) {
  return item->kind == RACER_BLUE_CAR ? RACER_OBJECT_BLUE_CAR : RACER_OBJECT_ORANGE_CAR;
}

static struct racer_car_dress car_dress(const struct racer_item *item) {
  return (struct racer_car_dress){racer_traffic_paint((int)(item - game.items)), scene.light};
}

static float chip_rise(const struct shape_spot *spot) {
  return sinf(HALF_TURN * (float)(spot->part + 1) / (RACER_AIR_CHIPS + 1));
}

static void draw_shapes(const struct shape_list *list) {
  for (int i = 0; i < list->count; i++) draw_shape(&list->spots[i]);
}

static void gather_shapes(struct shape_list *list) {
  struct shape_spot *spots = list->spots;
  list->count = fill_shapes(spots);
  for (int i = 1; i < list->count; i++) {
    const struct shape_spot moving = spots[i];
    int at = i;
    while (at > 0 && spots[at - 1].ahead < moving.ahead) {
      spots[at] = spots[at - 1];
      at--;
    }
    spots[at] = moving;
  }
}

static int fill_shapes(struct shape_spot *list) {
  int count = 0;
  const float sight = RACER_SPAWN_AHEAD + RACER_DEPTH_METRES;
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game.items[i];
    if (racer_is_car(item)) {
      list[count++] = (struct shape_spot){item->ahead, SHAPE_CAR, item->lane, (uint8_t)i, 0};
      continue;
    }
    if (item->kind != RACER_CHIP) continue;
    for (int chip = 0; chip < item->count && count < RACER_MOST_SHAPES; chip++) {
      const float ahead = racer_chip_ahead(item, chip);
      if (item->taken & 1u << chip || ahead > sight) continue;
      list[count++] = (struct shape_spot){ahead, SHAPE_CHIP,
        (uint8_t)racer_chip_lane(item, chip), (uint8_t)i, (uint8_t)chip};
    }
  }
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game.jumps[i];
    for (int lane = 0; lane < RACER_LANES && jump->ramps && jump->ahead < sight; lane++) {
      if (!(jump->ramps & 1u << lane)) continue;
      for (int chip = 0; chip < RACER_AIR_CHIPS; chip++) {
        if (jump->taken & 1u << chip && game.air == i + 1) continue;
        list[count++] = (struct shape_spot){racer_air_chip_ahead(jump, chip), SHAPE_AIR_CHIP,
          (uint8_t)lane, (uint8_t)i, (uint8_t)chip};
      }
    }
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game.hazards[i];
    if (hazard->kind == RACER_LOG) {
      list[count++] = (struct shape_spot){hazard->ahead, SHAPE_LOG, hazard->lane, (uint8_t)i, 0};
    }
    if (hazard->kind != RACER_ROAD_WORKS) continue;
    const float arrow = hazard->ahead - RACER_ARROW_SECONDS * hazard->length / 1.5f;
    list[count++] = (struct shape_spot){arrow, SHAPE_ARROW, hazard->lane, (uint8_t)i, 0};
    for (float along = 0; along <= hazard->length && count < RACER_MOST_SHAPES;
      along += RACER_CONE_METRES) {
      if (hazard->ahead + along > sight) break;
      list[count++] = (struct shape_spot){hazard->ahead + along, SHAPE_CONE, hazard->lane,
        (uint8_t)i, 0};
    }
  }
  return count;
}

static void draw_shape(const struct shape_spot *spot) {
  if (spot->shape == SHAPE_CAR) {
    draw_traffic(&game.items[spot->index]);
    return;
  }
  const float x = racer_lane_x(spot->lane);
  if (spot->shape == SHAPE_CHIP) {
    const int prize = racer_prize_at(&game.items[spot->index], spot->part);
    if (prize) draw_prize(spot->ahead, x, 0, prize);
    else draw_chip(spot->ahead, x, 0);
    return;
  }
  if (spot->shape == SHAPE_AIR_CHIP) {
    const float rise = chip_rise(spot);
    const int prize = racer_air_prize_at(&game.jumps[spot->index], spot->part);
    if (prize) draw_prize(spot->ahead, x, rise, prize);
    else draw_chip(spot->ahead, x, rise);
    return;
  }
  struct racer_spot place;
  const struct knock knock = shape_knock(spot);
  if (!project_shape(spot, &knock, &place)) return;
  const float size = field_px(RACER_CAR_SIZE) * place.scale;
  const float centre = field_px(place.x);
  const float bottom = field_px(place.bottom);
  if (racer_objects_ready()) {
    const enum racer_object object = shape_object(spot->shape);
    const float width = size * shape_share(spot->shape);
    const struct racer_damage_look look = {knock.frame, {0, RACER_DAY}};
    if (knock.on && draw_damaged(object, &look, &place, width, knock.lift)) return;
    draw_standing(object, centre, bottom, width, spot->ahead);
    return;
  }
  if (spot->shape == SHAPE_LOG) {
    const float bar[4] = {centre - size * 0.5f, bottom - size * 0.16f, size, size * 0.16f};
    fill(bar, distant(RACER_LOG_COLOUR, spot->ahead), (int)lroundf(size * 0.08f),
      SPRITE_FULL_OPACITY);
    return;
  }
  if (spot->shape == SHAPE_CONE) {
    const float cone[4] = {centre - size * 0.12f, bottom - size * 0.3f, size * 0.24f, size * 0.3f};
    fill(cone, distant(BRAND_ORANGE, spot->ahead), (int)lroundf(size * 0.06f),
      SPRITE_FULL_OPACITY);
    return;
  }
  const float sign[4] = {centre - size * 0.2f, bottom - size * 0.55f, size * 0.4f, size * 0.4f};
  const float bar[4] = {centre - size * 0.12f, bottom - size * 0.39f, size * 0.24f, size * 0.08f};
  fill(sign, distant(BRAND_ORANGE, spot->ahead), (int)lroundf(size * 0.08f), SPRITE_FULL_OPACITY);
  fill(bar, distant(TEXT_1, spot->ahead), (int)lroundf(size * 0.03f), SPRITE_FULL_OPACITY);
}

static void draw_chip(float ahead, float x, float rise) {
  struct racer_spot spot;
  if (!racer_project_at(&game, ahead, x, &spot)) return;
  const float size = mock_px(RACER_CHIP_SIZE) * spot.scale;
  const float centre = field_px(spot.x);
  const float bottom = field_px(spot.bottom) - mock_px(RACER_JUMP_LIFT) * rise * spot.scale * 1.6f;
  if (racer_objects_ready()) {
    draw_standing(RACER_OBJECT_CHIP, centre, bottom, size, ahead);
    return;
  }
  const uint32_t colour = distant(BRAND_YELLOW, ahead);
  const float body[4] = {centre - size / 2, bottom - size, size, size};
  const float shine[4] = {centre - size * 0.28f, bottom - size * 0.78f, size * 0.22f,
    size * 0.22f};
  fill(body, colour, (int)lroundf(size * 0.2f), SPRITE_FULL_OPACITY);
  fill(shine, mix(colour, WHITE, 153), (int)lroundf(size * 0.06f), SPRITE_FULL_OPACITY);
}

static void draw_prize(float ahead, float x, float rise, int prize) {
  struct racer_spot spot;
  if (!racer_project_at(&game, ahead, x, &spot)) return;
  const float size = mock_px(RACER_CHIP_SIZE) * RACER_PRIZE_SCALE * spot.scale;
  const float centre = field_px(spot.x);
  const float bottom = field_px(spot.bottom) - mock_px(RACER_JUMP_LIFT) * rise * spot.scale * 1.6f;
  if (draw_painted_prize(centre, bottom, size, prize)) return;
  const float body[4] = {centre - size / 2, bottom - size, size, size};
  if (prize == RACER_SHIELD_PRIZE) {
    fill(body, distant(RACER_PRIZE_NAVY, ahead), (int)lroundf(size * 0.2f),
      SPRITE_FULL_OPACITY);
    const float dome[4] = {centre - size * 0.32f, bottom - size * 0.68f, size * 0.64f,
      size * 0.36f};
    fill(dome, distant(RACER_SHIELD_COLOUR, ahead), (int)lroundf(size * 0.18f),
      SPRITE_FULL_OPACITY);
    return;
  }
  const int ring = (int)fmaxf(1.0f, size * 0.1f);
  const struct sprite_rect rect = {(int)lroundf(body[0]), (int)lroundf(body[1]) - layer_top,
    (int)lroundf(size), (int)lroundf(size)};
  sprite_fill_rounded_ring(&layer, rect, rect.width / 2, ring, distant(BRAND_YELLOW, ahead));
  const float car[4] = {centre - size * 0.26f, bottom - size * 0.62f, size * 0.52f, size * 0.3f};
  fill(car, distant(PRIMARY, ahead), (int)lroundf(size * 0.08f), SPRITE_FULL_OPACITY);
}

static int draw_painted_prize(float centre, float bottom, float size, int prize) {
  const int frame = hud.clock_ms / PRIZE_TURN_MS;
  const struct sprite_image *image = racer_objects_prize(prize, frame, size);
  if (!image) return 0;
  const float height = size * (float)image->height / (float)image->width;
  const struct sprite_area area = {centre - size / 2, bottom - height - (float)layer_top, size,
    height};
  racer_objects_put(&layer, image, area, SPRITE_FULL_OPACITY);
  return 1;
}

static void draw_traffic(const struct racer_item *item) {
  struct racer_spot spot;
  const struct knock knock = car_knock(item);
  if (!project_car(item, &knock, &spot)) return;
  const float centre = field_px(spot.x);
  const float bottom = field_px(spot.bottom);
  const float width = field_px(RACER_CAR_SIZE) * spot.scale;
  const struct racer_damage_look look = {knock.frame, car_dress(item)};
  if (knock.on && draw_damaged(car_object(item), &look, &spot, width, 0)) return;
  const int blinking = item->signal_ms > 0 && item->signal_ms / RACER_BLINK_STEP_MS % 2 == 0;
  const int signal = !blinking ? 0 : item->to_lane > item->lane ? 1 : -1;
  if (scene.night && item->ahead > RACER_NIGHT_SIGHT) {
    for (int side = -1; side <= 1; side += 2) {
      const uint32_t colour = signal == side ? BRAND_YELLOW : RECORD;
      const float light[4] = {centre + (float)side * width * 0.35f - width * 0.08f,
        bottom - width * 0.32f, width * 0.16f, width * 0.08f};
      fill(light, colour, (int)lroundf(width * 0.03f), SPRITE_FULL_OPACITY);
    }
    return;
  }
  if (draw_painted_traffic(item, centre, bottom, width, signal)) return;
  const uint32_t body = item->kind == RACER_BLUE_CAR ? BRAND_BLUE : BRAND_ORANGE;
  const struct car_look car = {centre, bottom, width,
    scene.night ? mix(body, BLACK, RACER_NIGHT_BODY_SHARE) : body, 0, 0, 0, signal,
    SPRITE_FULL_OPACITY, RECORD};
  draw_car(&car);
}

static void draw_player(void) {
  const int crashed = game.crash_ms > 0 || game.over;
  const float side = game.crash_side < 0 ? -1.0f : 1.0f;
  const float tilt = crashed ? RACER_CRASH_TILT * side : game.tilt;
  const int dim = game.blink_ms > 0 && game.blink_ms / RACER_BLINK_STEP_MS % 2;
  const float lift = racer_lift(&game);
  const float road_bottom = field_px(RACER_HEIGHT) - mock_px(RACER_PLAYER_LIFT);
  const float width = field_px(RACER_CAR_SIZE);
  const int painted = racer_objects_ready();
  const float bottom = road_bottom - mock_px(RACER_JUMP_LIFT) * lift;
  if (crashed && fell) {
    draw_fall(bottom);
    return;
  }
  if (painted && crashed) {
    draw_painted_crash(bottom);
    return;
  }
  if (dim) return;
  const float lean = mock_px(RACER_LEAN_PER_TILT * tilt);
  if (draw_painted_player(bottom, lean, tilt, SPRITE_FULL_OPACITY)) return;
  const float landing = (float)game.landing_ms / RACER_LANDING_MS * RACER_LANDING_SQUASH;
  const struct car_look car = {board_width() / 2, road_bottom - mock_px(RACER_JUMP_LIFT) * lift,
    width, game.shields > 0 && !crashed ? RACER_SHIELD_BODY
      : PRIMARY, mock_px(crashed ? RACER_CRASH_LEAN * side : RACER_LEAN_PER_TILT * tilt), tilt,
    crashed ? RACER_CRASH_SQUASH : landing, 0, SPRITE_FULL_OPACITY,
    scene.night ? BRAND_YELLOW : RECORD};
  if (!crashed) draw_flames(&car);
  draw_car(&car);
  if (!crashed && racer_braking(&game)) draw_brake_glow(&car);
  if (!crashed && game.shields > 0) draw_shield(&car);
}

static void draw_shield(const struct car_look *car) {
  struct racer_shield_line lines[RACER_SHIELD_LINES];
  struct racer_shield_spark sparks[RACER_SHIELD_SPARKS];
  racer_shield_lines(hud.clock_ms, lines);
  racer_shield_sparks(hud.clock_ms, sparks);
  const int thick = (int)fmaxf(2.0f, car->width * RACER_SHIELD_LINE_SHARE);
  for (int i = 0; i < RACER_SHIELD_LINES; i++) {
    const struct sprite_area from = shield_place(car, lines[i].from);
    const struct sprite_area to = shield_place(car, lines[i].to);
    sprite_line(&layer, from.x, from.y, to.x, to.y, thick,
      lines[i].arc ? WHITE : RACER_SHIELD_COLOUR);
  }
  for (int i = 0; i < RACER_SHIELD_SPARKS; i++) {
    const struct sprite_area at = shield_place(car, sparks[i].place);
    const int size = (int)fmaxf(2.0f, sparks[i].size * car->width);
    sprite_fill(&layer, (struct sprite_rect){(int)lroundf(at.x) - size / 2,
      (int)lroundf(at.y) - size / 2, size, size}, i % 2 ? WHITE : RACER_SHIELD_COLOUR);
  }
}

static struct sprite_area shield_place(const struct car_look *car,
  struct racer_shield_point point) {
  const float across = point.across * car->width;
  const float drop = across * tanf(car->tilt * HALF_TURN / 180.0f);
  return (struct sprite_area){car->centre + car->lean + across,
    car->bottom - point.up * car->width + drop - (float)layer_top, 0, 0};
}

static int draw_painted_player(float bottom, float lean, float tilt, int opacity) {
  const struct sprite_image *car = game.shields > 0
    ? racer_objects_charged_player((int)lroundf(tilt), scene.light)
    : racer_objects_player((int)lroundf(tilt), scene.light);
  if (!car) return 0;
  const float landing = (float)game.landing_ms / RACER_LANDING_MS * RACER_LANDING_SQUASH;
  const float width = (float)car->width * (1 + landing * 0.25f);
  const float height = (float)car->height * (1 - landing);
  const struct sprite_area area = {board_width() / 2 + lean - width / 2,
    bottom - height - (float)layer_top, width, height};
  draw_car_image(car, area, opacity);
  if (scene.night) draw_lamp_glows(area, racer_objects_player_lamps());
  draw_painted_flames(area, tilt, opacity);
  if (game.shields > 0 && !draw_painted_dome(area)) {
    const struct car_look dome = {area.x + area.width / 2, area.y + area.height + (float)layer_top,
      area.width, PRIMARY, 0, tilt, 0, 0, SPRITE_FULL_OPACITY, RECORD};
    draw_shield(&dome);
  }
  if (racer_braking(&game)) {
    draw_lights(area, racer_objects_player_lamps(), scene.night ? BRAND_YELLOW : RECORD, 2,
      RACER_BRAKE_GLOW_OPA * opacity / SPRITE_FULL_OPACITY);
  }
  return 1;
}

static int draw_painted_dome(struct sprite_area car) {
  const struct sprite_image *dome = racer_effects_dome(racer_shield_frame(hud.clock_ms));
  if (!dome) return 0;
  const float x = car.x + car.width / 2 - (float)dome->width / 2;
  const float y = car.y + car.height - (float)dome->height * RACER_DOME_FOOT;
  sprite_draw(&layer, dome, (int)lroundf(x), (int)lroundf(y), SPRITE_FULL_OPACITY);
  return 1;
}

static int draw_painted_dome_break(void) {
  const struct sprite_image *dome = racer_effects_dome(0);
  if (!dome) return 0;
  if (game.shield_break_ms <= 0) return 1;
  const int frame = (RACER_SHIELD_BREAK_MS - game.shield_break_ms) / DOME_BREAK_FRAME_MS;
  const struct sprite_image *image = racer_effects_dome_break(frame);
  if (!image) return 1;
  const float road_bottom = field_px(RACER_HEIGHT) - mock_px(RACER_PLAYER_LIFT) -
    mock_px(RACER_JUMP_LIFT) * racer_lift(&game);
  const float middle = road_bottom - (float)dome->height * (RACER_DOME_FOOT - 0.5f) -
    (float)layer_top;
  const float width = (float)image->width * RACER_DOME_BREAK_SCALE;
  const float height = (float)image->height * RACER_DOME_BREAK_SCALE;
  sprite_draw_scaled(&layer, image, (struct sprite_area){board_width() / 2 - width / 2,
    middle - height / 2, width, height}, SPRITE_FULL_OPACITY);
  return 1;
}

static void draw_car_image(const struct sprite_image *image, struct sprite_area area,
  int opacity) {
  const int own_size = lroundf(area.width) == image->width && lroundf(area.height) == image->height;
  if (!own_size) {
    sprite_draw_scaled(&layer, image, area, opacity);
    return;
  }
  sprite_draw(&layer, image, (int)lroundf(area.x), (int)lroundf(area.y), opacity);
}

static void draw_wreck_image(const struct sprite_image *image, float ground, float bottom) {
  const struct sprite_area area = {board_width() / 2 - (float)image->width / 2,
    bottom - ground - (float)layer_top, (float)image->width, (float)image->height};
  draw_car_image(image, area, SPRITE_FULL_OPACITY);
}

static void draw_painted_crash(float bottom) {
  const struct sprite_image *image = racer_objects_crash(crash_look, crash_frame(), scene.light);
  if (!image) return;
  draw_wreck_image(image, (float)racer_objects_crash_ground(crash_look, image), bottom);
}

static int draw_painted_traffic(const struct racer_item *item, float centre, float bottom,
  float width, int signal) {
  if (!racer_objects_ready()) return 0;
  const enum racer_object object = car_object(item);
  const float height = width * racer_objects_aspect(object);
  const struct sprite_area area = {centre - width / 2, bottom - height - (float)layer_top, width,
    height};
  racer_objects_draw_car(&layer, object, area, car_dress(item));
  if (scene.night) draw_lamp_glows(area, racer_objects_lamps(object));
  if (signal) draw_lights(area, racer_objects_lamps(object), BRAND_YELLOW, signal, SIGNAL_OPA);
  return 1;
}

static void draw_lamp_glows(struct sprite_area car, const struct racer_lamps *lamps) {
  if (!lamps) return;
  const float size = car.width * (lamps->left_to - lamps->left_from) * GLOW_REACH;
  const struct sprite_image *glow = racer_objects_glow(size);
  if (!glow) return;
  const float middle = car.y + car.height * (lamps->top + lamps->bottom) / 2;
  const float centres[2] = {car.x + car.width * (lamps->left_from + lamps->left_to) / 2,
    car.x + car.width * (lamps->right_from + lamps->right_to) / 2};
  const int half = glow->width / 2;
  for (int side = 0; side < 2; side++) {
    sprite_draw(&layer, glow, (int)lroundf(centres[side]) - half, (int)lroundf(middle) - half,
      SPRITE_FULL_OPACITY);
  }
}

static void draw_lights(struct sprite_area car, const struct racer_lamps *place, uint32_t colour,
  int sides, int opacity) {
  const float height = car.height * (place->bottom - place->top);
  const float top = car.y + car.height * place->top;
  for (int side = -1; side <= 1; side += 2) {
    if (sides != 2 && sides != side) continue;
    const float from = side < 0 ? place->left_from : place->right_from;
    const float to = side < 0 ? place->left_to : place->right_to;
    const float glow[4] = {car.x + car.width * from, top + (float)layer_top,
      car.width * (to - from), height};
    fill(glow, colour, (int)lroundf(height * 0.4f), opacity);
  }
}

static int draw_painted_jump(const struct racer_jump *jump) {
  if (!racer_objects_ready()) return 0;
  const int dashes = racer_tour_of(game.stage) < RACER_DASH_TOUR;
  const float lane_width = field_px(RACER_ROAD_HALF * RACER_LANE_WIDTH);
  for (int lane = 0; lane < RACER_LANES; lane++) {
    if (!(jump->ramps & 1u << lane)) continue;
    for (float back = RACER_DASH_REACH; dashes && back > RACER_RAMP_METRES + 1;
      back -= RACER_DASH_METRES) {
      struct racer_spot spot;
      const float ahead = jump->ahead - back;
      if (ahead < 0 || !racer_project_at(&game, ahead, racer_lane_x(lane), &spot)) continue;
      const float width = lane_width * 0.3f * spot.scale;
      const float height = width * racer_objects_aspect(RACER_OBJECT_CHEVRON) * 0.5f;
      const struct sprite_area area = {field_px(spot.x) - width / 2,
        field_px(spot.bottom) - height - (float)layer_top, width, height};
      racer_objects_draw(&layer, RACER_OBJECT_CHEVRON, area, shade_at(ahead), SPRITE_FULL_OPACITY);
    }
    draw_painted_ramp(jump, lane);
  }
  for (int cone = 0; jump->gap && cone < 2 * RACER_GAP_EDGE_CHIPS; cone++) {
    struct racer_spot spot;
    float ahead;
    if (!gap_cone_at(jump, cone, &spot, &ahead)) continue;
    draw_standing(RACER_OBJECT_CONE, field_px(spot.x), field_px(spot.bottom),
      mock_px(RACER_CHIP_SIZE) * GAP_CONE_SHARE * spot.scale, ahead);
  }
  return 1;
}

static void draw_painted_ramp(const struct racer_jump *jump, int lane) {
  struct sprite_area area;
  if (!ramp_area(jump, lane, &area)) return;
  racer_objects_draw(&layer, RACER_OBJECT_RAMP, area, shade_at(jump->ahead), SPRITE_FULL_OPACITY);
}

static int ramp_area(const struct racer_jump *jump, int lane, struct sprite_area *area) {
  struct racer_spot near_spot;
  struct racer_spot far_spot;
  const float x = racer_lane_x(lane);
  const float near = jump->ahead - RACER_RAMP_METRES;
  if (jump->ahead < 0 || !racer_project_at(&game, fmaxf(near, 0.0f), x, &near_spot)) return 0;
  if (!racer_project_at(&game, jump->ahead, x, &far_spot)) far_spot = near_spot;
  const float width = field_px(RACER_ROAD_HALF * RACER_LANE_WIDTH) * 0.75f * near_spot.scale;
  const float top = field_px(far_spot.bottom) - field_px(RACER_CAR_SIZE) * 0.1f * far_spot.scale;
  *area = (struct sprite_area){field_px(near_spot.x) - width / 2, top - (float)layer_top, width,
    field_px(near_spot.bottom) - top};
  return 1;
}

static enum racer_shade shade_at(float ahead) {
  return scene.night && ahead > RACER_NIGHT_SIGHT ? RACER_SHADE_FAR : RACER_SHADE_NONE;
}

static void draw_standing(enum racer_object object, float centre, float bottom, float width,
  float ahead) {
  const float height = width * racer_objects_aspect(object);
  const struct sprite_area area = {centre - width / 2, bottom - height - (float)layer_top, width,
    height};
  racer_objects_draw(&layer, object, area, shade_at(ahead), SPRITE_FULL_OPACITY);
}

static void draw_flames(const struct car_look *car) {
  const float width = car->width * (1 + car->squash * 0.25f);
  const float height = car->width * 0.55f * (1 - car->squash);
  const float left = car->centre - width / 2 + car->lean;
  const float top = car->bottom - height * 0.3f;
  const float pipes[2] = {left + width * 0.36f, left + width * 0.64f};
  for (int i = 0; i < 2; i++) {
    draw_flame_at(pipes[i], top, width, height, racer_flame_frame(&game, i), car->opacity);
  }
}

static void draw_painted_flames(struct sprite_area car, float tilt, int opacity) {
  const struct racer_exhausts *exhausts = racer_objects_player_exhausts();
  const float pipes[2] = {exhausts->left, exhausts->right};
  const float slope = sinf(tilt * HALF_TURN / 180.0f);
  for (int i = 0; i < 2; i++) {
    const struct racer_flame flame = racer_flame_frame(&game, i);
    const float x = car.x + car.width * pipes[i];
    const float y = car.y + car.height * exhausts->mouth + (pipes[i] - 0.5f) * car.width * slope;
    const struct sprite_image *image = racer_objects_flame(flame);
    if (!image) {
      draw_flame_at(x, y, car.width, car.width * 0.55f, flame, opacity);
      continue;
    }
    const float width = car.width * exhausts->flame_width;
    const float height = width * (float)image->height / (float)image->width;
    const struct sprite_area area = {x - width / 2, y, width, height};
    draw_car_image(image, area, opacity);
  }
}

static void draw_flame_at(float pipe, float top, float width, float height,
  struct racer_flame flame, int opacity) {
  const struct racer_flame_shape *shape = racer_flame_shape(flame);
  if (!shape) return;
  const struct { float width; float length; uint32_t colour; int opacity; } layers[] = {
    {RACER_FLAME_GLOW, 1.2f, BRAND_ORANGE, RACER_FLAME_GLOW_OPA}, {1.0f, 1.0f, BRAND_ORANGE, 0},
    {RACER_FLAME_CORE, 0.7f, BRAND_YELLOW, 0}, {RACER_FLAME_TIP, 0.35f, WHITE, 0},
  };
  const float length = height * (0.3f + RACER_FLAME_LENGTH) * shape->length;
  for (size_t j = 0; j < sizeof layers / sizeof layers[0]; j++) {
    const float flame_width = width * RACER_FLAME_WIDTH * layers[j].width * shape->width;
    const float spot[4] = {pipe - flame_width / 2, top, flame_width, length * layers[j].length};
    fill(spot, layers[j].colour, (int)lroundf(flame_width / 2),
      layers[j].opacity ? layers[j].opacity : opacity);
  }
}

static void draw_brake_glow(const struct car_look *car) {
  const float width = car->width * (1 + car->squash * 0.25f);
  const float height = car->width * 0.55f * (1 - car->squash);
  const float left = car->centre - width / 2 + car->lean;
  const float top = car->bottom - height;
  const float lights[2] = {left + width * 0.15f, left + width * 0.85f};
  for (int i = 0; i < 2; i++) {
    const float glow[4] = {lights[i] - width * 0.13f, top + height * 0.36f, width * 0.26f,
      height * 0.25f};
    fill(glow, car->lights, (int)lroundf(height * 0.1f), RACER_BRAKE_GLOW_OPA);
  }
}

static int gap_view_of(const struct racer_jump *jump, struct gap_view *view) {
  const float near = fmaxf(jump->ahead + jump->flight * RACER_GAP_FROM, PATCH_NEAREST_AHEAD);
  const float far = fminf(jump->ahead + jump->flight * RACER_GAP_TO, RACER_SPAWN_AHEAD);
  struct racer_spot near_middle;
  struct racer_spot near_edge;
  struct racer_spot far_middle;
  struct racer_spot far_edge;
  if (far <= near || !racer_project_at(&game, near, 0, &near_middle) ||
    !racer_project_at(&game, near, RACER_ROAD_EDGE, &near_edge) ||
    !racer_project_at(&game, far, 0, &far_middle) ||
    !racer_project_at(&game, far, RACER_ROAD_EDGE, &far_edge)) {
    return 0;
  }
  *view = (struct gap_view){field_px(near_middle.bottom) - (float)layer_top,
    field_px(far_middle.bottom) - (float)layer_top, field_px(near_middle.x),
    field_px(near_edge.x) - field_px(near_middle.x), field_px(far_middle.x),
    field_px(far_edge.x) - field_px(far_middle.x), land_ahead(far)};
  return 1;
}

static void draw_pits(void) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    if (game.jumps[i].ramps && game.jumps[i].gap) draw_pit(&game.jumps[i]);
  }
}

static void draw_pit(const struct racer_jump *jump) {
  struct gap_view view;
  if (!gap_view_of(jump, &view)) return;
  const int detailed = art.ready;
  const float wall = racer_effects_wall_rows(view.far_y, view.near_y, view.far_half, detailed);
  const uint32_t mean = detailed ? racer_ground_mean((struct racer_ground_key){view.land,
    scene.light}) : 0;
  const uint32_t ground = !detailed ? scene.look.ground_light : mean ? mean
    : art_ground(view.land);
  const int textured = detailed && !racer_effects_strip(0) && mirror_wall(&view, wall);
  const struct racer_pit pit = {view.far_y, view.near_y, view.far_centre, view.far_half,
    view.near_centre, view.near_half, wall, hud.clock_ms, detailed, textured,
    rocky(view.land), scene_dim(), ground,
    detailed ? lit_now(ROAD_ART) : SURFACE_2,
    detailed ? lit_now(LIP_LIGHT) : mix(scene.look.ground_light, WHITE, 90)};
  racer_effects_pit(&layer, &pit);
}

static int mirror_wall(const struct gap_view *view, float wall_rows) {
  const struct racer_ground_key key = {view->land, scene.light};
  const int top = (int)floorf(view->far_y);
  const int origin = (int)lroundf(view->far_centre);
  const int rows = (int)ceilf(wall_rows);
  for (int r = 0; r < rows; r++) {
    const int y = top + r;
    const int source = top - 1 - r / 2 + layer_top;
    struct racer_ground_row row;
    if (source <= (int)ceilf(horizon()) || !racer_ground_row(key, game.travelled, source, &row)) {
      return 0;
    }
    if (y < 0 || y >= layer.height) continue;
    racer_ground_put(&row, layer.pixels + (size_t)y * (size_t)layer.stride,
      (struct racer_ground_span){0, layer.width, origin});
  }
  return 1;
}

static void draw_kicks(void) {
  const int rolling = !game.air && !game.crash_ms && !game.over;
  track_kick(&patch_kick, rolling && game.on_patch,
    game.on_patch == RACER_ICE ? RACER_GRIT_SPRAY : RACER_GRIT_SAND);
  track_kick(&tyre_kick, rolling && racer_tyres_smoking(&game), RACER_GRIT_SMOKE);
  const float width = field_px(RACER_CAR_SIZE);
  const float bottom = field_px(RACER_HEIGHT) - mock_px(RACER_PLAYER_LIFT) - (float)layer_top;
  for (int wheel = 0; wheel < 2; wheel++) {
    const float side = wheel ? 1.0f : -1.0f;
    const float x = game.x + side * WHEEL_SHARE * RACER_CAR_WIDTH;
    struct kick_track *verge = &verge_kicks[wheel];
    track_kick(verge, rolling && fabsf(x) > RACER_RUMBLE_EDGE, verge_grit(game.land));
    if (verge->on) verge->side = x > 0 ? 1.0f : -1.0f;
    const float wheel_x = board_width() / 2 + side * WHEEL_SHARE * width;
    draw_kick(&tyre_kick, side, wheel_x, bottom, width);
    draw_kick(&patch_kick, side, wheel_x, bottom, width);
    draw_kick(verge, verge->side, wheel_x, bottom, width);
  }
}

static void track_kick(struct kick_track *track, int on, enum racer_grit grit) {
  if (on && !track->on) {
    track->since_ms = hud.clock_ms;
    track->until_ms = INT_MAX;
    track->grit = grit;
  }
  if (!on && track->on) track->until_ms = hud.clock_ms;
  track->on = on;
}

static void draw_kick(const struct kick_track *track, float side, float x, float y, float size) {
  if (!track->on && hud.clock_ms - track->until_ms >= racer_effects_kick_ms(track->grit)) return;
  const struct racer_kick kick = {track->grit, x, y, side, size, hud.clock_ms, track->since_ms,
    track->until_ms, art.ready, scene_dim(), grit_colours(track->grit)};
  racer_effects_kick(&layer, &kick);
}

static enum racer_grit verge_grit(int land) {
  if (land == RACER_FOREST) return RACER_GRIT_DIRT;
  if (land == RACER_CITY) return RACER_GRIT_GRAVEL;
  if (land == RACER_SNOW) return RACER_GRIT_SNOW;
  return RACER_GRIT_SAND;
}

static struct racer_grit_colours grit_colours(enum racer_grit grit) {
  const struct racer_grit_colours *base = &racer_grit_looks[grit];
  return (struct racer_grit_colours){half_lit(base->dust), half_lit(base->grain),
    half_lit(base->light), half_lit(base->fleck)};
}

static void draw_fall(float bottom) {
  const float spent = (float)(hud.clock_ms - fell_at_ms) / RACER_CRASH_MS;
  if (spent >= 1.0f) return;
  const float car_px = field_px(RACER_CAR_SIZE);
  const float tip = fminf(1.0f, spent / FALL_TIP_SHARE);
  const float plunge = fmaxf(0.0f, spent - FALL_TIP_SHARE) / (1.0f - FALL_TIP_SHARE);
  const float sunk = bottom + plunge * plunge * (field_px(RACER_HEIGHT) - bottom +
    car_px * FALL_HIDDEN_CARS);
  const uint32_t mean = art.ready ? racer_ground_mean((struct racer_ground_key){game.land,
    scene.light}) : 0;
  const uint32_t ground = !art.ready ? scene.look.ground_light : mean ? mean
    : art_ground(game.land);
  const uint32_t edge = art.ready ? lit_now(LIP_LIGHT) : mix(ground, WHITE, 90);
  const struct racer_drop drop = {board_width() / 2, sunk - (float)layer_top, car_px, spent,
    art.ready, rocky(game.land), scene_dim(), ground, edge};
  racer_effects_drop(&layer, &drop);
  if (draw_dive(sunk, tip)) return;
  if (draw_painted_fall(sunk, spent)) return;
  const struct car_look car = {board_width() / 2, sunk, car_px, PRIMARY, 0, 0,
    -FALL_PLAIN_RISE * tip, 0, SPRITE_FULL_OPACITY, RECORD};
  draw_car(&car);
}

static int draw_dive(float bottom, float tip) {
  const struct sprite_image *player = racer_objects_player(0, scene.light);
  if (!player) return 0;
  const int look = (int)fminf((float)(RACER_DIVE_FRAMES - 1), tip * RACER_DIVE_FRAMES);
  if (!look) {
    const struct sprite_area area = {board_width() / 2 - (float)player->width / 2,
      bottom - (float)player->height - (float)layer_top, (float)player->width,
      (float)player->height};
    draw_car_image(player, area, SPRITE_FULL_OPACITY);
    return 1;
  }
  const struct racer_dive dive = {look, board_width() / 2, bottom - (float)layer_top,
    (float)player->width, scene_dim()};
  return racer_effects_dive(&layer, &dive);
}

static int draw_painted_fall(float bottom, float spent) {
  if (!racer_objects_ready()) return 0;
  const int level = spent < FALL_TIP_FROM;
  const struct sprite_image *image = level ? racer_objects_player(0, scene.light)
    : racer_objects_crash(RACER_CRASH_FLIP, spent < FALL_TIP_MORE ? 0 : 1, scene.light);
  if (!image) return 0;
  const int ground = level ? image->height : racer_objects_crash_ground(RACER_CRASH_FLIP, image);
  draw_wreck_image(image, (float)ground, bottom);
  return 1;
}

static int rocky(int land) {
  return land == RACER_CITY || land == RACER_SNOW;
}

static int scene_dim(void) {
  const uint32_t white = lit_now(WHITE);
  const uint32_t brightest = (white >> 8 & 0xffU) > (white & 0xffU) ? white >> 8 & 0xffU
    : white & 0xffU;
  return (int)(SPRITE_FULL_OPACITY - brightest) * DIM_SHARE / SPRITE_FULL_OPACITY;
}

static uint32_t half_lit(uint32_t colour) {
  return mix(colour, lit_now(colour), GRIT_LIGHT_SHARE);
}

static uint32_t lit_now(uint32_t colour) {
  return lit(colour, game.last_light, game.light, scene.light_mix);
}

static void reset_effects(void) {
  racer_traffic_reset();
  fell = 0;
  const struct kick_track never = {0, 0, RACER_GRIT_SAND, KICK_NEVER, KICK_NEVER};
  patch_kick = never;
  tyre_kick = never;
  verge_kicks[0] = never;
  verge_kicks[1] = never;
}

static void draw_bursts(void) {
  if (!draw_painted_dome_break() && game.shield_break_ms > 0) {
    const float spread = ease_out(1.0f - (float)game.shield_break_ms / RACER_SHIELD_BREAK_MS);
    draw_shard_ring(board_width() / 2, field_px(RACER_HEIGHT) - mock_px(90), spread, 1.0f,
      RACER_SHIELD_COLOUR);
  }
  if (!game.burst.kind) return;
  struct racer_spot spot;
  if (!racer_project_at(&game, fmaxf(game.burst.ahead, 0.0f), game.burst.x, &spot)) return;
  const float spread = ease_out(1.0f - (float)game.burst.ms / RACER_BURST_MS);
  if (draw_painted_burst(spread, &spot)) return;
  const uint32_t colour = game.burst.kind == RACER_LOG_BURST ? RACER_LOG_COLOUR
    : game.burst.kind == RACER_WORKS_BURST ? BRAND_ORANGE
    : game.burst.car_kind == RACER_BLUE_CAR ? BRAND_BLUE : BRAND_ORANGE;
  draw_shard_ring(field_px(spot.x), field_px(spot.bottom) - mock_px(60) * spot.scale, spread,
    spot.scale, colour);
}

static int draw_painted_burst(float spread, const struct racer_spot *spot) {
  const int kind = game.burst.kind == RACER_LOG_BURST ? RACER_PIECE_WOOD : RACER_PIECE_TAR;
  const float x = field_px(spot->x);
  const float y = field_px(spot->bottom) - mock_px(60) * spot->scale - (float)layer_top;
  if (game.burst.kind == RACER_CAR_BURST) {
    if (!painted_shards()) return 0;
    draw_car_burst(x, y, spread, spot->scale);
    return 1;
  }
  const int turn = (RACER_BURST_MS - game.burst.ms) / BURST_TURN_MS;
  for (int i = 0; i < RACER_SHARD_COUNT * 2; i++) {
    const struct racer_shard *shard = &racer_shards[i % RACER_SHARD_COUNT];
    const float far = i < RACER_SHARD_COUNT ? 1.0f : 0.6f;
    const float side = i < RACER_SHARD_COUNT ? 1.0f : -1.0f;
    const struct racer_piece piece = {kind, i + turn,
      x + side * mock_px(shard->x) * spread * spot->scale * far,
      y + mock_px(shard->y) * spread * spot->scale * far,
      mock_px(shard->size) * PAINTED_SHARD_SCALE * spot->scale, scene_dim()};
    if (!racer_effects_piece(&layer, &piece)) return 0;
  }
  return 1;
}

static void draw_shard_ring(float x, float y, float spread, float scale, uint32_t colour) {
  for (int i = 0; i < RACER_SHARD_COUNT; i++) {
    const struct racer_shard *shard = &racer_shards[i];
    const float size = mock_px(shard->size) * scale;
    const float spot[4] = {x + mock_px(shard->x) * spread * scale - size / 2,
      y + mock_px(shard->y) * spread * scale - size / 2, size, size};
    fill(spot, colour, (int)lroundf(size * 0.25f), SPRITE_FULL_OPACITY);
  }
}

static void draw_shards(void) {
  draw_bursts();
  if (shards_gone()) return;
  const float spread = ease_out(crash_spent());
  const float side = game.crash_side < 0 ? -1.0f : 1.0f;
  const float from_x = board_width() / 2 + side * mock_px(RACER_SHARD_REACH);
  const float from_y = field_px(RACER_HEIGHT) - mock_px(90);
  for (int i = 0; i < RACER_SHARD_COUNT; i++) {
    const struct racer_shard *shard = &racer_shards[i];
    const float x = from_x + mock_px(shard->x) * spread;
    const float y = from_y + mock_px(shard->y) * spread;
    if (painted_shards()) {
      if (!part_left_out(i)) draw_crash_part(i, x, y);
      continue;
    }
    const float size = mock_px(shard->size);
    const float spot[4] = {x - size / 2, y - size / 2, size, size};
    fill(spot, shard->colour, (int)lroundf(size * 0.25f), SPRITE_FULL_OPACITY);
  }
}

static int painted_shards(void) {
  return racer_effects_strip(0) != NULL;
}

static int shards_gone(void) {
  if ((!game.crash_ms && !game.over) || fell) return 1;
  return painted_shards() && crash_spent() >= 1.0f;
}

static void draw_crash_part(int index, float x, float y) {
  static const int looks[RACER_SHARD_COUNT] = {RACER_PART_PANEL_1, RACER_PART_GLASS_1,
    RACER_PART_TRIM, RACER_PART_TWIST, RACER_PART_GLASS_3, RACER_PART_LAMP};
  const float way = index % 2 ? -1.0f : 1.0f;
  const struct racer_part part = {looks[index], x, y - (float)layer_top,
    mock_px(racer_shards[index].size) * CAR_PART_SCALE,
    way * ((float)index * 57.0f + CAR_PART_TURN * crash_spent()), scene_dim()};
  racer_damage_draw_part(&layer, &part);
}

static int part_left_out(int index) {
  return painted_shards() && racer_traffic_hit().kind == RACER_HIT_HAZARD && index % 2;
}

static void draw_car_burst(float x, float y, float spread, float scale) {
  static const int looks[2 * RACER_SHARD_COUNT] = {RACER_PART_STRIP, RACER_PART_GLASS_1,
    RACER_PART_TRIM, RACER_PART_GLASS_2, RACER_PART_SCRAP, RACER_PART_GLASS_5,
    RACER_PART_BUMPER, RACER_PART_GLASS_3, RACER_PART_BRACKET, RACER_PART_GLASS_4,
    RACER_PART_SCRAP, RACER_PART_GLASS_5};
  const float spent = 1.0f - (float)game.burst.ms / RACER_BURST_MS;
  for (int i = 0; i < 2 * RACER_SHARD_COUNT; i++) {
    const struct racer_shard *shard = &racer_shards[i % RACER_SHARD_COUNT];
    const float far = i < RACER_SHARD_COUNT ? 1.0f : 0.6f;
    const float side = i < RACER_SHARD_COUNT ? 1.0f : -1.0f;
    const struct racer_part part = {looks[i], x + side * mock_px(shard->x) * spread * scale * far,
      y + mock_px(shard->y) * spread * scale * far,
      mock_px(shard->size) * CAR_PART_SCALE * scale,
      side * ((float)i * 57.0f + CAR_PART_TURN * spent), scene_dim()};
    racer_damage_draw_part(&layer, &part);
  }
}

static void draw_car(const struct car_look *car) {
  const float width = car->width * (1 + car->squash * 0.25f);
  const float height = car->width * 0.55f * (1 - car->squash);
  const float left = car->centre - width / 2 + car->lean;
  const float top = car->bottom - height;
  const float wheel_width = width * 0.2f;
  const float wheel_height = height * 0.34f;
  const float wheel_top = top + height - wheel_height * 0.9f;
  const float wheels[2][4] = {{left + width * 0.03f, wheel_top, wheel_width, wheel_height},
    {left + width * 0.77f, wheel_top, wheel_width, wheel_height}};
  const float cabin[4] = {left + width * 0.2f + car->lean * 0.15f, top, width * 0.6f,
    height * 0.42f};
  const float body[4] = {left, top + height * 0.3f, width, height * 0.56f};
  const float lights[2][4] = {{left + width * 0.07f, top + height * 0.42f, width * 0.16f,
    height * 0.13f}, {left + width * 0.77f, top + height * 0.42f, width * 0.16f, height * 0.13f}};
  draw_part(car, wheels[0], RACER_WHEEL_COLOUR, height * 0.08f);
  draw_part(car, wheels[1], RACER_WHEEL_COLOUR, height * 0.08f);
  draw_part(car, cabin, mix(car->colour, WHITE, RACER_CABIN_TINT), height * 0.1f);
  draw_part(car, body, car->colour, height * 0.12f);
  draw_part(car, lights[0], car->signal < 0 ? BRAND_YELLOW : car->lights, height * 0.05f);
  draw_part(car, lights[1], car->signal > 0 ? BRAND_YELLOW : car->lights, height * 0.05f);
}

static void draw_part(const struct car_look *car, const float part[4], uint32_t colour,
  float rounding) {
  const float middle = part[0] + part[2] / 2 - car->centre;
  const float drop = middle * tanf(car->tilt * HALF_TURN / 180.0f);
  const float spot[4] = {part[0], part[1] + drop, part[2], part[3]};
  fill(spot, colour, (int)lroundf(rounding), car->opacity);
}

static void draw_pill(void) {
  const int staged = game.stage_shown_ms > 0;
  const int mode = game.over ? 0 : staged ? game.stage : racer_gap_due(&game) ? -1 : 0;
  hud.pill_mode = mode ? hud.pill_mode : 0;
  if (!mode) return;
  if (mode != hud.pill_mode) set_pill_text(mode);
  const int height = (int)lroundf(mock_px(RACER_PILL_HEIGHT));
  const int pad = (int)lroundf(mock_px(RACER_PILL_PAD));
  const int chip = mode < 0 ? (int)lroundf(mock_px(RACER_PILL_CHIP)) : 0;
  const int gap = chip ? (int)lroundf(mock_px(RACER_PILL_CHIP / 2)) : 0;
  const int width = 2 * pad + chip + gap + hud.pill_text.width;
  const int left = (board_px - width) / 2;
  const int top = (int)lroundf(mock_px(RACER_PILL_Y));
  sprite_fill_rounded(&layer, (struct sprite_rect){left, top, width, height}, height / 2,
    SURFACE_3);
  if (chip) {
    sprite_fill_rounded(&layer, (struct sprite_rect){left + pad, top + (height - chip) / 2, chip,
      chip}, (int)lroundf(mock_px(PILL_CHIP_RADIUS)), PRIMARY);
  }
  if (!hud.pill_text.pixels) return;
  sprite_draw(&layer, &hud.pill_text, left + pad + chip + gap,
    digits_top((float)top + (float)height / 2, SECTION_FONT_PX), SPRITE_FULL_OPACITY);
}

static void set_pill_text(int mode) {
  char text[TEXT_LIMIT];
  if (mode < 0) snprintf(text, sizeof text, "Jump ahead");
  else snprintf(text, sizeof text, "Stage %d \xc2\xb7 %s", mode, racer_land_names[game.land]);
  board_text_make(&hud.pill_text, text, ui_px(SECTION_FONT_PX), TEXT_1);
  hud.pill_mode = mode;
}

static void draw_toast(int elapsed_ms) {
  if (!hud.toast_ms) return;
  if (!count_down(&hud.toast_ms, elapsed_ms) || !hud.toast_text.pixels) return;
  const float age = 1.0f - (float)hud.toast_ms / RACER_TOAST_MS;
  const float rise = mock_px(RACER_TOAST_RISE) * ease_out(age);
  const int opacity = (int)lroundf(SPRITE_FULL_OPACITY * fminf(1.0f, 2 - 2 * age));
  sprite_draw(&layer, &hud.toast_text, (int)lroundf(mock_px(RACER_TOAST_X)),
    (int)lroundf(mock_px(RACER_TOAST_Y) - rise), opacity);
}

static void draw_strip(void) {
  const int current = game.over || game.crash_ms ? game.gear : racer_shown_gear(&game);
  const struct sprite_rect plate = {(int)lroundf(mock_px(RACER_GATE_X)),
    (int)lroundf(mock_px(RACER_GATE_TOP)), (int)lroundf(mock_px(RACER_GATE_WIDTH)),
    (int)lroundf(mock_px(RACER_GATE_HEIGHT))};
  const struct sprite_image *painted = racer_objects_gate();
  if (painted) {
    sprite_draw(&layer, painted, plate.x + (plate.width - painted->width) / 2,
      plate.y + (plate.height - painted->height) / 2, SPRITE_FULL_OPACITY);
  } else {
    draw_plain_gate(plate);
  }
  draw_knob(plate, current);
  draw_gear_key(current);
}

static void draw_plain_gate(struct sprite_rect plate) {
  sprite_fill_rounded(&layer, plate, (int)lroundf(mock_px(RACER_GATE_RADIUS)), SURFACE_3);
  for (int slot = 0; slot < RACER_SLOTS; slot++) {
    const float *part = racer_gate_slot(slot);
    const struct sprite_rect rect = {plate.x + (int)lroundf(part[0] * (float)plate.width),
      plate.y + (int)lroundf(part[1] * (float)plate.height),
      (int)lroundf(part[2] * (float)plate.width), (int)lroundf(part[3] * (float)plate.height)};
    const int narrow = rect.width < rect.height ? rect.width : rect.height;
    sprite_fill_rounded(&layer, rect, narrow / 2, RACER_GATE_SLOT);
  }
  for (int gear = 1; gear <= RACER_GEARS; gear++) {
    const struct sprite_image *text = numeral(gear, GEAR_SLOT);
    const struct racer_gate_spot *spot = racer_gate_number(gear);
    if (!text) continue;
    sprite_draw(&layer, text,
      plate.x + (int)lroundf(spot->x * (float)plate.width) - text->width / 2,
      digits_top((float)plate.y + spot->y * (float)plate.height, RACER_GATE_FONT_PX),
      SPRITE_FULL_OPACITY);
  }
}

static void draw_knob(struct sprite_rect plate, int current) {
  const struct racer_gate_spot *spot = racer_gate_spot(current);
  const int x = plate.x + (int)lroundf(spot->x * (float)plate.width);
  const int y = plate.y + (int)lroundf(spot->y * (float)plate.height);
  const struct sprite_image *knob = racer_objects_knob();
  if (knob) {
    sprite_draw(&layer, knob, x - knob->width / 2, y - knob->height / 2, SPRITE_FULL_OPACITY);
    return;
  }
  const float radius = mock_px(RACER_KNOB) / 2;
  sprite_disc(&layer, (float)x, (float)y, radius, RACER_GATE_KNOB_RIM, SPRITE_FULL_OPACITY);
  sprite_disc(&layer, (float)x, (float)y, radius - (float)ui_px(RACER_KNOB_RIM_PX),
    RACER_GATE_KNOB, SPRITE_FULL_OPACITY);
}

static void draw_gear_key(int current) {
  const int size = (int)lroundf(mock_px(RACER_GEAR_CURRENT));
  const int left = (int)lroundf(mock_px(racer_cap_left()));
  const int top = (int)lroundf(mock_px(RACER_GATE_TOP));
  const struct sprite_image *key = racer_objects_gear_key(current);
  if (key) {
    sprite_draw(&layer, key, left + (size - key->width) / 2, top + (size - key->height) / 2,
      SPRITE_FULL_OPACITY);
    return;
  }
  sprite_fill_rounded(&layer, (struct sprite_rect){left, top, size, size},
    (int)lroundf(mock_px(RACER_GEAR_RADIUS)), BRAND_YELLOW);
  const struct sprite_image *text = numeral(current, GEAR_NOW);
  if (!text) return;
  const float middle = (float)top + (float)size / 2 - mock_px(RACER_PIECE_FACE_LIFT);
  sprite_draw(&layer, text, left + (size - text->width) / 2,
    digits_top(middle, RACER_GEAR_CURRENT_FONT_PX), SPRITE_FULL_OPACITY);
}

static const struct sprite_image *numeral(int gear, enum gear_look look) {
  struct sprite_image *image = &hud.numerals[gear - 1][look];
  if (image->pixels) return image;
  const int px = look == GEAR_NOW ? RACER_GEAR_CURRENT_FONT_PX : RACER_GATE_FONT_PX;
  char text[2] = {(char)('0' + gear), 0};
  board_text_make(image, text, ui_px(px), look == GEAR_NOW ? BG : TEXT_2);
  return image->pixels ? image : NULL;
}

static void draw_speed(int elapsed_ms) {
  hud.speed_ms += elapsed_ms;
  const int kmh = racer_kmh(&game);
  const int due = hud.shown_kmh < 0 || kmh == 0 || hud.speed_ms >= RACER_SPEED_EVERY_MS;
  if (due && kmh != hud.shown_kmh) {
    char text[TEXT_LIMIT];
    snprintf(text, sizeof text, "%d", kmh);
    board_text_make(&hud.speed_digits, text, ui_px(RACER_SPEED_FONT_PX), TEXT_1);
    hud.shown_kmh = kmh;
  }
  if (due) hud.speed_ms = 0;
  if (!hud.speed_unit.pixels) {
    board_text_make(&hud.speed_unit, "km/h", ui_px(RACER_SPEED_FONT_PX), TEXT_2);
  }
  const int left = (int)lroundf(mock_px(racer_cap_left()));
  const int top = (int)lroundf(mock_px(RACER_SPEED_TOP));
  const int width = (int)lroundf(mock_px(RACER_SPEED_WIDTH));
  const int height = (int)lroundf(mock_px(RACER_SPEED_HEIGHT));
  const struct sprite_image *frame = racer_objects_speed_frame(game.crash_ms > 0 || game.over);
  if (frame) {
    sprite_draw(&layer, frame, left + (width - frame->width) / 2,
      top + (height - frame->height) / 2, SPRITE_FULL_OPACITY);
  } else {
    sprite_fill_rounded(&layer, (struct sprite_rect){left, top, width, height}, height / 2,
      SURFACE_3);
  }
  if (!hud.speed_digits.pixels || !hud.speed_unit.pixels) return;
  const int gap = ui_px(6);
  const int text_width = hud.speed_digits.width + gap + hud.speed_unit.width;
  const int x = left + (width - text_width) / 2;
  const float middle = (float)top + (float)height / 2 -
    (frame ? mock_px(RACER_PIECE_FACE_LIFT) : 0);
  const int text_top = digits_top(middle, RACER_SPEED_FONT_PX);
  sprite_draw(&layer, &hud.speed_digits, x, text_top, SPRITE_FULL_OPACITY);
  sprite_draw(&layer, &hud.speed_unit, x + hud.speed_digits.width + gap, text_top,
    SPRITE_FULL_OPACITY);
}

static int digits_top(float middle, float font_px) {
  return (int)lroundf(middle - board_text_digit_middle(BOARD_FONT_SEMIBOLD, ui_px(font_px)));
}

static void draw_rate(void) {
  const int gear = racer_shown_gear(&game);
  const char *text = game.over ? NULL : racer_rate_text(gear);
  if (!text || hud.shift_hint_ms) return;
  if (gear != hud.rate_gear || !hud.rate_text.pixels) {
    board_text_make(&hud.rate_text, text, ui_px(SECTION_FONT_PX), BRAND_YELLOW);
    hud.rate_gear = gear;
  }
  if (!hud.rate_text.pixels) return;
  const int height = (int)lroundf(mock_px(RACER_GEAR_CURRENT));
  const int pad = (int)lroundf(mock_px(RACER_RATE_PAD));
  const int top = (int)lroundf(mock_px(RACER_GATE_TOP));
  const int width = hud.rate_text.width + 2 * pad;
  sprite_fill_rounded(&layer, (struct sprite_rect){rate_left(), top, width, height}, height / 2,
    SURFACE_3);
  sprite_draw(&layer, &hud.rate_text, rate_left() + pad,
    digits_top((float)top + (float)height / 2, SECTION_FONT_PX), SPRITE_FULL_OPACITY);
}

static int rate_left(void) {
  return (int)lroundf(mock_px(racer_rate_left()));
}

static void draw_shift_hint(int elapsed_ms) {
  if (!hud.shift_hint_ms) return;
  if (game.shifted || game.over) {
    hud.shift_hint_ms = hud.shift_hint_ms < RACER_SHIFT_HINT_FADE_MS ? hud.shift_hint_ms
      : RACER_SHIFT_HINT_FADE_MS;
  }
  if (!count_down(&hud.shift_hint_ms, elapsed_ms)) return;
  if (!hud.hint_key.pixels) {
    board_text_make_in(&hud.hint_key, "OK", BOARD_FONT_MEDIUM, ui_px(META_FONT_PX), TEXT_1);
    board_text_make_in(&hud.hint_text, "Faster", BOARD_FONT_MEDIUM, ui_px(META_FONT_PX), TEXT_2);
  }
  const int opacity = shift_hint_opacity();
  const int left = rate_left();
  const int chip_height = ui_px(HINT_CHIP_HEIGHT_PX);
  const int chip_pad = ui_px(HINT_CHIP_PAD_PX);
  const int key_width = hud.hint_key.width + 2 * chip_pad;
  const int chip_width = key_width > chip_height ? key_width : chip_height;
  const int middle = (int)lroundf(mock_px(RACER_GATE_TOP + RACER_GEAR_CURRENT / 2));
  const int chip_top = middle - chip_height / 2;
  sprite_fill_rounded_blend(&layer, (struct sprite_rect){left, chip_top, chip_width, chip_height},
    ui_px(HINT_CHIP_RADIUS_PX), SURFACE_3, opacity);
  sprite_draw(&layer, &hud.hint_key, left + (chip_width - hud.hint_key.width) / 2,
    middle - hud.hint_key.height / 2, opacity);
  sprite_draw(&layer, &hud.hint_text, left + chip_width + ui_px(HINT_PART_GAP_PX),
    middle - hud.hint_text.height / 2, opacity);
}

static int shift_hint_opacity(void) {
  const float shown = fminf(1.0f, (float)hud.shift_hint_ms / RACER_SHIFT_HINT_FADE_MS);
  return (int)lroundf(SPRITE_FULL_OPACITY * shown);
}

static void fill(const float spot[4], uint32_t colour, int radius, int opacity) {
  if (spot[2] < 0.5f || spot[3] < 0.5f || opacity <= 0) return;
  const int x = (int)lroundf(spot[0]);
  const int y = (int)lroundf(spot[1]);
  const int right = (int)lroundf(spot[0] + spot[2]);
  const int bottom = (int)lroundf(spot[1] + spot[3]);
  if (right <= x || bottom <= y) return;
  const struct sprite_rect rect = {x, y - layer_top, right - x, bottom - y};
  if (radius > 0) sprite_fill_rounded_blend(&layer, rect, radius, colour, opacity);
  else sprite_fill_blend(&layer, rect, colour, opacity);
}

static int sky_offset(void) {
  return (int)lroundf(-game.heading * mock_px(RACER_SKY_SHIFT));
}

static float wrap(float x) {
  const float period = board_width() + mock_px(RACER_SKY_WRAP);
  return fmodf(fmodf(x, period) + period, period) - mock_px(RACER_SKY_WRAP) / 2;
}

static float mock_px(float mock) {
  return mock * board_width() / RACER_MOCK_WIDTH;
}

static float field_px(float units) {
  return units * board_width() / RACER_WIDTH;
}

static int ui_px(float design_px) {
  return (int)lroundf(design_px * board_width() / UI_BOARD_WIDTH);
}

static float board_width(void) {
  return (float)board_px;
}

static float horizon(void) {
  return field_px(RACER_HORIZON);
}

static float road_half(void) {
  return field_px(RACER_ROAD_HALF);
}

static uint32_t mix(uint32_t colour, uint32_t toward, int share) {
  return sprite_mix_colour(colour, toward, share);
}

static float ease_out(float t) {
  const float left = 1.0f - t;
  return 1.0f - left * left * left;
}

static int count_down(int *timer, int elapsed_ms) {
  *timer = *timer > elapsed_ms ? *timer - elapsed_ms : 0;
  return *timer;
}
