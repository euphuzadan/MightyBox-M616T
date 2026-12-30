#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "board_art.h"
#include "game_art_pack_files.h"
#include "lodepng/lodepng.h"
#include "racer_board.h"
#include "racer_damage.h"
#include "racer_ground.h"
#include "racer_objects.h"
#include "racer_shadow.h"
#include "sprite_core.h"
#include "ui_game_difficulty.h"
#include "ui_racer_look.h"

#define REFRESH_MS 20
#define WARM_FRAMES 100
#define TIMED_FRAMES 250
#define CLIP_FRAMES 750
#define CLIP_SEED 21
#define STAGE_LIMIT 40
#define INTO_STAGE 300.0f
#define PATH_LIMIT 512
#define NAME_LIMIT 96
#define LIGHT_FRAMES (RACER_LIGHTS * TIMED_FRAMES)
#define CHANGE_STAGE 2
#define CHANGE_FROM 840.0f
#define CHANGE_FRAMES 500
#define APPROACH_FRAMES 200
#define CRASH_STEPS 30
#define CRASH_SHOWN 6
#define QUIET_AHEAD 1e9f
#define EFFECT_FRAMES 90
#define FALL_FRAMES 170
#define BEND_FOREVER 1e6f
#define FLAME_STEP_MS 20
#define FLAME_FRAMES 50
#define FLAME_PRESS_FRAME 5
#define FLAME_RELEASE_FRAME 35
#define BODY_FRAME_STEP 20
#define JUMP_FRAMES 60
#define JUMP_SHOWN 4
#define WRECK_FRAMES 60
#define WRECK_SHOWN 5
#define SWEEP_FRAMES 240
#define FILM_FRAMES 250
#define HIT_FRAMES 70
#define PARADE_FRAMES 140
#define PARADE_NEAR 12.0f
#define PARADE_SPACE 15.0f
#define SHORT_FILM_FRAMES 150
#define FILM_LEAD_FRAMES 25
#define CORNER_FRAMES 400
#define CORNER_AHEAD 20.0f
#define CORNER_METRES 300.0f
#define CORNER_TOP_GEAR 5
#define CORNER_CATCH_MS 600
#define SHIELD_JUMP_FRAMES 52
#define SHIELD_BREAK_FRAMES 16

struct capture {
  const char *folder;
  const char *look;
  struct sprite_frame frame;
  uint32_t times[LIGHT_FRAMES];
  int ui_height;
};

struct shadow_tally {
  size_t total;
  size_t most;
  size_t frames;
};

struct hit_scene {
  const char *name;
  int land;
  int light;
  void (*stage)(void);
  int cars_before;
};

static struct shadow_tally shadow_pixels;
static const char *const land_names[RACER_LANDS] = {"coast", "desert", "forest", "city", "snow"};
static const char *const light_names[RACER_LIGHTS] = {"day", "dusk", "night", "dawn"};

static int play_lands(struct capture *capture);
static void play_land(struct capture *capture, int land);
static void play_gap(struct capture *capture);
static void play_changes(struct capture *capture);
static int play_bodies(struct capture *capture);
static void play_body_change(struct capture *capture, int stage);
static int play_clip(struct capture *capture);
static int play_objects(struct capture *capture);
static int play_flames(struct capture *capture);
static void play_object_scene(struct capture *capture, const char *name, int land, int light,
  void (*stage)(void));
static void stage_cars(void);
static void stage_hazards(void);
static void stage_road_works(void);
static void stage_ramps(void);
static void stage_braking(void);
static void stage_signal(void);
static void play_crash(struct capture *capture, const char *name, void (*stage)(void));
static void play_lights(struct capture *capture);
static void play_light_crash(struct capture *capture, int light);
static void stage_car_crash(void);
static void stage_log_crash(void);
static void stage_gap_crash(void);
static int play_approach(struct capture *capture);
static int play_shadows(struct capture *capture);
static void play_leans(struct capture *capture);
static void play_leap(struct capture *capture);
static void play_wrecks(struct capture *capture);
static void play_sweep(struct capture *capture);
static void stage_crowd(void);
static void stage_overlap(void);
static void stage_shield(void);
static void stage_last_crash(void);
static void stage_air_row(void);
static int play_film(struct capture *capture);
static int film_part(struct capture *capture, int from, int land, int light,
  void (*stage)(void), int frames);
static int play_damage(struct capture *capture);
static void play_hit(struct capture *capture, const struct hit_scene *scene);
static int play_parade(struct capture *capture);
static int play_corner(struct capture *capture, int hard, int catches);
static int play_shield(struct capture *capture);
static void shield_png(struct capture *capture, const char *name, int light, int shields);
static void stage_far_hit(void);
static void stage_blue_hit(void);
static void stage_orange_hit(void);
static void stage_side_hit(void);
static void stage_log_hit(void);
static void stage_works_hit(void);
static void stage_last_hit(void);
static void stage_shield_hit(void);
static void stage_left_verge(void);
static void stage_right_verge(void);
static void stage_left_lane_hit(void);
static void stage_right_lane_hit(void);
static void drive_at(float x);
static void stage_parade(void);
static void stage_film_jump(void);
static void stage_film_crash(void);
static void shadow_png(const struct capture *capture, const char *name, int step);
static int play_effects(struct capture *capture);
static void play_effect(struct capture *capture, const char *name, int land, int light,
  void (*stage)(void), int frames);
static void stage_pit_jump(void);
static void stage_pit_fall(void);
static void stage_pit_bend(void);
static void stage_last_fall(void);
static void stage_sand(void);
static void stage_ice(void);
static void stage_verge(void);
static void straight_road(void);
static void quiet_road(void);
static struct racer_item *place_item(int kind, int lane, float ahead);
static void place_hazard(int slot, int kind, int lane, float ahead, float length);
static void place_jump(int slot, unsigned ramps, int gap, float ahead);
static void stage_scene(int land, int light);
static int stage_of_land(int land);
static void keep_driving(void);
static uint32_t timed_step(struct capture *capture);
static uint32_t timed_frame(struct capture *capture);
static void report(const struct capture *capture, const char *place, int frames);
static void save_png(const struct capture *capture, const char *name, int quiet);
static uint32_t tallied(uint64_t started);
static uint64_t now_us(void);
static int ascending(const void *a, const void *b);

int main(int argc, char **argv) {
  if (argc < 6) {
    fprintf(stderr, "usage: racer-capture <folder> <width> <height> <plain|art> <lands|clip>\n");
    return 64;
  }
  const int width = atoi(argv[2]);
  const int height = atoi(argv[3]);
  const int plain = !strcmp(argv[4], "plain");
  static struct capture capture;
  capture = (struct capture){argv[1], plain ? "plain" : "art",
    {calloc((size_t)width * (size_t)height, sizeof(uint32_t)), width, height, width}, {0},
    height * 4 / 3};
  const uint64_t load_started = now_us();
  struct racer_art_files art;
  board_art_read_racer(plain ? NULL : GAME_ART_PACK_HOST_DIRECTORY, width, &art);
  const int failed = racer_board_start(width, height, &art);
  board_art_free_racer(&art);
  if (failed || !capture.frame.pixels) return 1;
  const uint64_t first_land_us = now_us() - load_started;
  racer_board_wait_for_art();
  printf("RACER CAPTURE LOAD_US=%llu ALL_LANDS_US=%llu ART=%d GROUND_BYTES=%zu "
    "LIT_CAR_BYTES=%zu SHADOW_BYTES=%zu DAMAGE_BYTES=%zu\n",
    (unsigned long long)first_land_us, (unsigned long long)(now_us() - load_started),
    racer_board_has_art(), racer_ground_bytes(), racer_objects_lit_bytes(),
    racer_objects_shadow_bytes(), racer_damage_bytes());
  if (!plain && !racer_board_has_art()) return 1;
  const int status = !strcmp(argv[5], "clip") ? play_clip(&capture)
    : !strcmp(argv[5], "objects") ? play_objects(&capture)
    : !strcmp(argv[5], "approach") ? play_approach(&capture)
    : !strcmp(argv[5], "effects") ? play_effects(&capture)
    : !strcmp(argv[5], "shadows") ? play_shadows(&capture)
    : !strcmp(argv[5], "film") ? play_film(&capture)
    : !strcmp(argv[5], "damage") ? play_damage(&capture)
    : !strcmp(argv[5], "parade") ? play_parade(&capture)
    : !strcmp(argv[5], "shield") ? play_shield(&capture)
    : !strcmp(argv[5], "corner") ? play_corner(&capture, 0, 0)
    : !strcmp(argv[5], "corner-push") ? play_corner(&capture, 1, 0)
    : !strcmp(argv[5], "corner-hold") ? play_corner(&capture, 1, 1)
    : !strcmp(argv[5], "flames") ? play_flames(&capture)
    : !strcmp(argv[5], "bodies") ? play_bodies(&capture) : play_lands(&capture);
  racer_board_stop();
  free(capture.frame.pixels);
  return status;
}

static int play_lands(struct capture *capture) {
  for (int land = 0; land < RACER_LANDS; land++) play_land(capture, land);
  play_gap(capture);
  play_changes(capture);
  return 0;
}

static void play_land(struct capture *capture, int land) {
  for (int light = 0; light < RACER_LIGHTS; light++) {
    racer_board_restart(CLIP_SEED + (uint32_t)(land * RACER_LIGHTS + light));
    stage_scene(land, light);
    for (int i = 0; i < WARM_FRAMES; i++) timed_step(capture);
    for (int i = 0; i < TIMED_FRAMES; i++) {
      capture->times[light * TIMED_FRAMES + i] = timed_step(capture);
    }
    char name[NAME_LIMIT];
    snprintf(name, sizeof name, "racer-sprites-%s-%dp-%s-%s", capture->look, capture->ui_height,
      land_names[land], light_names[light]);
    save_png(capture, name, 0);
  }
  report(capture, land_names[land], LIGHT_FRAMES);
}

static void play_gap(struct capture *capture) {
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_CITY, RACER_NIGHT);
  struct racer_game *game = racer_board_stage();
  game->stage = 20;
  struct racer_jump *jump = &game->jumps[0];
  memset(jump, 0, sizeof *jump);
  jump->ahead = 60;
  jump->flight = RACER_AIR_SECONDS * racer_cruise_speed(game);
  jump->ramps = 1u << 0 | 1u << 1 | 1u << 2;
  jump->gap = 1;
  for (int i = 0; i < TIMED_FRAMES && i < 40; i++) capture->times[i] = timed_step(capture);
  char name[NAME_LIMIT];
  snprintf(name, sizeof name, "racer-sprites-%s-%dp-city-night-gap", capture->look,
    capture->ui_height);
  save_png(capture, name, 0);
  report(capture, "city-night-gap", 40);
}

static void play_changes(struct capture *capture) {
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_COAST, racer_light_of(CHANGE_STAGE));
  struct racer_game *game = racer_board_stage();
  game->stage = CHANGE_STAGE;
  game->last_light = racer_light_of(CHANGE_STAGE - 1);
  game->travelled = (float)(CHANGE_STAGE - 1) * RACER_STAGE_METRES + CHANGE_FROM;
  game->distance = (int)game->travelled;
  for (int i = 0; i < CHANGE_FRAMES; i++) {
    capture->times[i] = timed_step(capture);
    if (i % 100) continue;
    char name[NAME_LIMIT];
    snprintf(name, sizeof name, "racer-sprites-%s-%dp-changes-%03d", capture->look,
      capture->ui_height, i);
    save_png(capture, name, 0);
  }
  report(capture, "land-and-light-change", CHANGE_FRAMES);
}

static int play_bodies(struct capture *capture) {
  for (int stage = CHANGE_STAGE; stage <= RACER_LIGHTS; stage += CHANGE_STAGE) {
    play_body_change(capture, stage);
  }
  return 0;
}

static void play_body_change(struct capture *capture, int stage) {
  racer_board_restart(CLIP_SEED);
  stage_scene(racer_land_of(stage), racer_light_of(stage));
  struct racer_game *game = racer_board_stage();
  game->stage = stage;
  game->last_light = racer_light_of(stage - 1);
  game->travelled = (float)(stage - 1) * RACER_STAGE_METRES + CHANGE_FROM;
  game->distance = (int)game->travelled;
  for (int i = 0; i < CHANGE_FRAMES; i++) {
    timed_step(capture);
    if (i % BODY_FRAME_STEP) continue;
    char name[NAME_LIMIT];
    snprintf(name, sizeof name, "racer-bodies-%s-%dp-stage-%d-%03d", capture->look,
      capture->ui_height, stage, i);
    save_png(capture, name, 1);
  }
}

static int play_clip(struct capture *capture) {
  racer_board_restart(CLIP_SEED);
  racer_board_draw(&capture->frame, 0);
  char name[NAME_LIMIT];
  for (int i = 0; i < CLIP_FRAMES; i++) {
    const struct racer_game *game = racer_board_game();
    const int due = racer_steer_due(game);
    if (due) racer_board_steer(due);
    const uint64_t started = now_us();
    racer_board_advance(REFRESH_MS);
    racer_board_draw(&capture->frame, REFRESH_MS);
    capture->times[i % LIGHT_FRAMES] = tallied(started);
    snprintf(name, sizeof name, "racer-clip-%s-%04d", capture->look, i);
    save_png(capture, name, 1);
  }
  report(capture, "clip", CLIP_FRAMES < LIGHT_FRAMES ? CLIP_FRAMES : LIGHT_FRAMES);
  return 0;
}

static int play_flames(struct capture *capture) {
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_COAST, RACER_DAY);
  quiet_road();
  racer_board_settle_ground();
  racer_board_advance(REFRESH_MS);
  for (int i = 0; i < FLAME_FRAMES; i++) {
    if (i == FLAME_PRESS_FRAME) racer_board_press_shift(RACER_KEY_UP, 1);
    if (i == FLAME_RELEASE_FRAME) racer_board_release_shift(RACER_KEY_UP);
    racer_board_advance(FLAME_STEP_MS);
    racer_board_draw(&capture->frame, FLAME_STEP_MS);
    char name[NAME_LIMIT];
    snprintf(name, sizeof name, "racer-flames-%s-%03d", capture->look, i);
    save_png(capture, name, 1);
  }
  return 0;
}

static int play_objects(struct capture *capture) {
  play_object_scene(capture, "cars-chips-boost", RACER_COAST, RACER_DAY, stage_cars);
  play_object_scene(capture, "log-sand-ice", RACER_DESERT, RACER_DUSK, stage_hazards);
  play_object_scene(capture, "road-works", RACER_CITY, RACER_DAY, stage_road_works);
  play_object_scene(capture, "ramps-gap", RACER_FOREST, RACER_DAY, stage_ramps);
  play_object_scene(capture, "brake", RACER_SNOW, RACER_DAY, stage_braking);
  play_object_scene(capture, "signal-night", RACER_CITY, RACER_NIGHT, stage_signal);
  play_crash(capture, "crash-car", stage_car_crash);
  play_crash(capture, "crash-log", stage_log_crash);
  play_crash(capture, "crash-gap", stage_gap_crash);
  play_crash(capture, "crash-car-again", stage_car_crash);
  play_crash(capture, "crash-car-third", stage_car_crash);
  play_lights(capture);
  return 0;
}

static void play_object_scene(struct capture *capture, const char *name, int land, int light,
  void (*stage)(void)) {
  racer_board_restart(CLIP_SEED);
  stage_scene(land, light);
  quiet_road();
  stage();
  racer_board_settle_ground();
  racer_board_advance(REFRESH_MS);
  racer_board_draw(&capture->frame, REFRESH_MS);
  char file[NAME_LIMIT];
  snprintf(file, sizeof file, "racer-objects-%s-%dp-%s", capture->look, capture->ui_height, name);
  save_png(capture, file, 0);
}

static void play_lights(struct capture *capture) {
  for (int light = 0; light < RACER_LIGHTS; light++) {
    racer_board_restart(CLIP_SEED);
    stage_scene(RACER_COAST, light);
    quiet_road();
    place_item(RACER_BLUE_CAR, 0, 18);
    place_item(RACER_ORANGE_CAR, 2, 30);
    racer_board_settle_ground();
    racer_board_advance(REFRESH_MS);
    racer_board_draw(&capture->frame, REFRESH_MS);
    char file[NAME_LIMIT];
    snprintf(file, sizeof file, "racer-lights-%s-%dp-%s-cars", capture->look, capture->ui_height,
      light_names[light]);
    save_png(capture, file, 0);
    play_light_crash(capture, light);
  }
}

static void play_light_crash(struct capture *capture, int light) {
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_COAST, light);
  quiet_road();
  stage_log_crash();
  racer_board_settle_ground();
  const struct racer_game *game = racer_board_game();
  for (int i = 0; i < 400 && !game->crash_ms; i++) racer_board_advance(REFRESH_MS);
  for (int step = 0; step < CRASH_SHOWN * 2; step++) racer_board_advance(REFRESH_MS);
  racer_board_draw(&capture->frame, REFRESH_MS);
  char file[NAME_LIMIT];
  snprintf(file, sizeof file, "racer-lights-%s-%dp-%s-crash", capture->look, capture->ui_height,
    light_names[light]);
  save_png(capture, file, 0);
}

static void stage_cars(void) {
  place_item(RACER_BLUE_CAR, 0, 22);
  place_item(RACER_ORANGE_CAR, 2, 40);
  place_item(RACER_BLUE_CAR, 2, 110);
  struct racer_item *line = place_item(RACER_CHIP, 1, 12);
  line->count = 5;
  line->spacing = 0.25f * racer_cruise_speed(racer_board_game());
  struct racer_game *game = racer_board_stage();
  game->gear = RACER_GEARS;
  game->last_gear = RACER_GEARS;
  game->throttle = racer_gear_share(RACER_GEARS);
  game->flame_phase = RACER_FLAME_BURN;
}

static void stage_hazards(void) {
  place_hazard(0, RACER_LOG, 1, 18, 2);
  place_hazard(1, RACER_SAND, 0, 8, 12);
  place_item(RACER_ORANGE_CAR, 0, 60);
}

static void stage_road_works(void) {
  place_hazard(0, RACER_ROAD_WORKS, 2, 14, 24);
  place_item(RACER_BLUE_CAR, 0, 35);
}

static void stage_ramps(void) {
  struct racer_game *game = racer_board_stage();
  game->stage = 3;
  place_jump(0, 1u << 0 | 1u << 1 | 1u << 2, 1, 45);
}

static void stage_braking(void) {
  struct racer_game *game = racer_board_stage();
  game->gear = 2;
  game->last_gear = 2;
  game->throttle = racer_gear_share(4);
  place_item(RACER_ORANGE_CAR, 1, 30);
  place_hazard(0, RACER_ICE, 2, 10, 14);
}

static void stage_signal(void) {
  struct racer_item *car = place_item(RACER_BLUE_CAR, 0, 24);
  car->to_lane = 1;
  car->signal_ms = RACER_SIGNAL_MS / 2 + 220;
  place_item(RACER_ORANGE_CAR, 2, 70);
  place_item(RACER_BLUE_CAR, 1, 160);
}

static void play_crash(struct capture *capture, const char *name, void (*stage)(void)) {
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_COAST, RACER_DAY);
  quiet_road();
  stage();
  racer_board_settle_ground();
  const struct racer_game *game = racer_board_game();
  for (int i = 0; i < 400 && !game->crash_ms; i++) {
    racer_board_advance(REFRESH_MS);
  }
  for (int step = 0; step < CRASH_STEPS; step++) {
    racer_board_advance(REFRESH_MS);
    racer_board_draw(&capture->frame, REFRESH_MS);
    if (step % CRASH_SHOWN) continue;
    char file[NAME_LIMIT];
    snprintf(file, sizeof file, "racer-objects-%s-%dp-%s-%02d", capture->look, capture->ui_height,
      name, step);
    save_png(capture, file, 0);
  }
}

static void stage_car_crash(void) {
  place_item(RACER_ORANGE_CAR, 1, 6);
}

static void stage_log_crash(void) {
  place_hazard(0, RACER_LOG, 1, 6, 2);
}

static void stage_gap_crash(void) {
  place_jump(0, 1u << 0, 1, 4);
}

static int play_approach(struct capture *capture) {
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_COAST, RACER_DAY);
  quiet_road();
  place_item(RACER_BLUE_CAR, 0, RACER_SPAWN_AHEAD);
  struct racer_game *game = racer_board_stage();
  game->curve = 0;
  game->bend_start = QUIET_AHEAD;
  racer_board_settle_ground();
  char file[NAME_LIMIT];
  for (int i = 0; i < APPROACH_FRAMES; i++) {
    game->lives = RACER_START_LIVES;
    racer_board_advance(REFRESH_MS);
    racer_board_draw(&capture->frame, REFRESH_MS);
    snprintf(file, sizeof file, "racer-approach-%s-%04d", capture->look, i);
    save_png(capture, file, 1);
  }
  return 0;
}

static int play_shadows(struct capture *capture) {
  play_object_scene(capture, "crowd", RACER_COAST, RACER_DAY, stage_crowd);
  play_object_scene(capture, "crowd-desert", RACER_DESERT, RACER_DUSK, stage_crowd);
  play_object_scene(capture, "crowd-forest", RACER_FOREST, RACER_DAY, stage_crowd);
  play_object_scene(capture, "crowd-city", RACER_CITY, RACER_DAY, stage_crowd);
  play_object_scene(capture, "crowd-snow", RACER_SNOW, RACER_DAY, stage_crowd);
  play_object_scene(capture, "crowd-night", RACER_CITY, RACER_NIGHT, stage_crowd);
  play_object_scene(capture, "crowd-dawn", RACER_SNOW, RACER_DAWN, stage_crowd);
  play_object_scene(capture, "overlap", RACER_COAST, RACER_DAY, stage_overlap);
  play_object_scene(capture, "shield", RACER_COAST, RACER_DAY, stage_shield);
  play_object_scene(capture, "ramps", RACER_COAST, RACER_DAY, stage_air_row);
  play_leans(capture);
  play_leap(capture);
  play_wrecks(capture);
  play_sweep(capture);
  return 0;
}

static void play_leans(struct capture *capture) {
  for (int step = -4; step <= 4; step++) {
    racer_board_restart(CLIP_SEED);
    stage_scene(RACER_COAST, RACER_DAY);
    quiet_road();
    struct racer_game *game = racer_board_stage();
    game->bend_start = -BEND_FOREVER;
    game->bend_length = 2 * BEND_FOREVER;
    game->bend_peak = (float)step / RACER_TILT_PER_CURVE;
    game->curve = game->bend_peak;
    racer_board_settle_ground();
    racer_board_advance(REFRESH_MS);
    game->tilt = (float)step;
    racer_board_draw(&capture->frame, REFRESH_MS);
    shadow_png(capture, "lean", step + 4);
  }
}

static void play_leap(struct capture *capture) {
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_COAST, RACER_DAY);
  quiet_road();
  straight_road();
  place_jump(0, 1u << 1, 1, 12);
  racer_board_settle_ground();
  for (int i = 0; i < JUMP_FRAMES; i++) {
    timed_frame(capture);
    if (i % JUMP_SHOWN == 0) shadow_png(capture, "leap", i);
  }
}

static void play_wrecks(struct capture *capture) {
  static const char *const names[RACER_CRASH_LOOKS] = {"wreck-a", "wreck-b", "wreck-c"};
  for (int look = 0; look < RACER_CRASH_LOOKS; look++) {
    racer_board_restart(CLIP_SEED);
    stage_scene(RACER_COAST, RACER_DAY);
    quiet_road();
    stage_car_crash();
    racer_board_settle_ground();
    const struct racer_game *game = racer_board_game();
    for (int i = 0; i < 400 && !game->crash_ms; i++) racer_board_advance(REFRESH_MS);
    for (int i = 0; i < WRECK_FRAMES; i++) {
      timed_frame(capture);
      if (i % WRECK_SHOWN == 0) shadow_png(capture, names[look], i);
    }
  }
  play_object_scene(capture, "last-crash", RACER_COAST, RACER_DAY, stage_last_crash);
}

static void play_sweep(struct capture *capture) {
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_COAST, RACER_DAY);
  quiet_road();
  straight_road();
  struct racer_item *car = place_item(RACER_BLUE_CAR, 0, 0);
  racer_board_settle_ground();
  for (int i = 0; i < SWEEP_FRAMES; i++) {
    car->ahead = RACER_SPAWN_AHEAD * (1.0f - (float)i / SWEEP_FRAMES) *
      (1.0f - (float)i / SWEEP_FRAMES);
    racer_board_draw(&capture->frame, 0);
    shadow_png(capture, "sweep", i);
  }
}

static void stage_crowd(void) {
  straight_road();
  place_item(RACER_BLUE_CAR, 0, 5);
  place_item(RACER_ORANGE_CAR, 2, 9);
  place_item(RACER_ORANGE_CAR, 0, 30);
  place_item(RACER_BLUE_CAR, 2, 48);
  place_item(RACER_BLUE_CAR, 1, 95);
  struct racer_item *coins = place_item(RACER_CHIP, 1, 7);
  coins->count = 6;
  coins->spacing = 9;
  coins->prize = RACER_SHIELD_PRIZE;
  coins->prize_chip = 1;
  place_hazard(0, RACER_LOG, 0, 17, 2);
  place_hazard(1, RACER_ROAD_WORKS, 2, 18, 20);
}

static void stage_overlap(void) {
  straight_road();
  place_item(RACER_BLUE_CAR, 1, 14);
  place_item(RACER_ORANGE_CAR, 1, 20);
  place_item(RACER_BLUE_CAR, 0, 9)->x = racer_lane_x(0) + 0.2f;
  struct racer_item *coins = place_item(RACER_CHIP, 1, 11);
  coins->count = 3;
  coins->spacing = 2;
}

static void stage_shield(void) {
  straight_road();
  racer_board_stage()->shields = 1;
  place_item(RACER_ORANGE_CAR, 0, 6);
}

static void stage_last_crash(void) {
  racer_board_stage()->lives = 1;
  stage_car_crash();
  for (int i = 0; i < 400 && !racer_board_game()->over; i++) racer_board_advance(REFRESH_MS);
}

static void stage_air_row(void) {
  straight_road();
  racer_board_stage()->stage = 3;
  place_jump(0, 1u << 0 | 1u << 2, 1, 14);
}

static int play_film(struct capture *capture) {
  int frame = film_part(capture, 0, RACER_COAST, RACER_DAY, NULL, FILM_FRAMES);
  frame = film_part(capture, frame, RACER_DESERT, RACER_DAY, stage_film_jump, SHORT_FILM_FRAMES);
  frame = film_part(capture, frame, RACER_FOREST, RACER_DAY, NULL, SHORT_FILM_FRAMES);
  frame = film_part(capture, frame, RACER_CITY, RACER_DAY, stage_film_crash, SHORT_FILM_FRAMES);
  frame = film_part(capture, frame, RACER_SNOW, RACER_DAY, NULL, FILM_FRAMES);
  film_part(capture, frame, RACER_CITY, RACER_NIGHT, NULL, SHORT_FILM_FRAMES);
  return 0;
}

static int film_part(struct capture *capture, int from, int land, int light,
  void (*stage)(void), int frames) {
  static uint32_t part;
  racer_board_restart(CLIP_SEED + part++);
  stage_scene(land, light);
  if (stage) stage();
  for (int i = 0; i < (stage ? FILM_LEAD_FRAMES : WARM_FRAMES * 2); i++) timed_step(capture);
  for (int i = 0; i < frames; i++) {
    if (stage == stage_film_crash) {
      racer_board_settle_ground();
      capture->times[i] = timed_frame(capture);
    } else {
      capture->times[i] = timed_step(capture);
    }
    char name[NAME_LIMIT];
    snprintf(name, sizeof name, "racer-film-%04d", from + i);
    save_png(capture, name, 1);
  }
  report(capture, land_names[land], frames);
  return from + frames;
}

static int play_damage(struct capture *capture) {
  static const struct hit_scene scenes[] = {
    {"blue", RACER_COAST, RACER_DAY, stage_blue_hit, 0},
    {"orange", RACER_DESERT, RACER_DAY, stage_orange_hit, 0},
    {"blue-red", RACER_CITY, RACER_DAY, stage_blue_hit, 1},
    {"orange-blue", RACER_SNOW, RACER_DAY, stage_side_hit, 1},
    {"blue-yellow", RACER_FOREST, RACER_DUSK, stage_blue_hit, 2},
    {"orange-red", RACER_COAST, RACER_DAWN, stage_orange_hit, 2},
    {"blue-violet", RACER_DESERT, RACER_DUSK, stage_blue_hit, 3},
    {"orange-lime", RACER_CITY, RACER_NIGHT, stage_side_hit, 3},
    {"log", RACER_FOREST, RACER_DAY, stage_log_hit, 0},
    {"works", RACER_CITY, RACER_DAY, stage_works_hit, 0},
    {"last", RACER_COAST, RACER_DAY, stage_last_hit, 0},
    {"shield", RACER_COAST, RACER_DAY, stage_shield_hit, 0},
    {"verge-left", RACER_SNOW, RACER_DAY, stage_left_verge, 0},
    {"verge-right", RACER_COAST, RACER_DUSK, stage_right_verge, 0},
    {"lane-left", RACER_SNOW, RACER_NIGHT, stage_left_lane_hit, 0},
    {"lane-right", RACER_DESERT, RACER_DAWN, stage_right_lane_hit, 0},
  };
  for (size_t i = 0; i < sizeof scenes / sizeof scenes[0]; i++) play_hit(capture, &scenes[i]);
  for (int land = 0; land < RACER_LANDS; land++) {
    for (int light = 0; light < RACER_LIGHTS; light++) {
      char name[NAME_LIMIT];
      snprintf(name, sizeof name, "parade-%s-%s", land_names[land], light_names[light]);
      play_object_scene(capture, name, land, light, stage_parade);
    }
  }
  return 0;
}

static void play_hit(struct capture *capture, const struct hit_scene *scene) {
  racer_board_restart(CLIP_SEED);
  stage_scene(scene->land, scene->light);
  quiet_road();
  straight_road();
  for (int i = 0; i < scene->cars_before; i++) {
    stage_far_hit();
    racer_board_draw(&capture->frame, 0);
    quiet_road();
    racer_board_draw(&capture->frame, 0);
  }
  scene->stage();
  racer_board_settle_ground();
  char file[NAME_LIMIT];
  for (int i = 0; i < HIT_FRAMES; i++) {
    capture->times[i] = timed_frame(capture);
    snprintf(file, sizeof file, "racer-damage-%dp-%s-%03d", capture->ui_height, scene->name, i);
    save_png(capture, file, 1);
  }
  report(capture, scene->name, HIT_FRAMES);
}

static int play_parade(struct capture *capture) {
  static const int lights[RACER_LANDS] = {RACER_DAY, RACER_DUSK, RACER_DAY, RACER_NIGHT,
    RACER_DAWN};
  char file[NAME_LIMIT];
  for (int land = 0; land < RACER_LANDS; land++) {
    racer_board_restart(CLIP_SEED);
    stage_scene(land, lights[land]);
    quiet_road();
    stage_parade();
    racer_board_settle_ground();
    for (int i = 0; i < PARADE_FRAMES; i++) {
      capture->times[i] = timed_frame(capture);
      snprintf(file, sizeof file, "racer-parade-%s-%03d", land_names[land], i);
      save_png(capture, file, 1);
    }
    report(capture, land_names[land], PARADE_FRAMES);
  }
  return 0;
}

static int play_shield(struct capture *capture) {
  static const float shown_tilts[] = {-4, -2, 0, 2, 4};
  for (int light = 0; light < RACER_LIGHTS; light++) {
    for (int shields = 0; shields <= 1; shields++) {
      for (size_t i = 0; i < sizeof shown_tilts / sizeof shown_tilts[0]; i++) {
        char name[NAME_LIMIT];
        snprintf(name, sizeof name, "%s-tilt%+d-shield%d", light_names[light],
          (int)shown_tilts[i], shields);
        racer_board_restart(CLIP_SEED);
        stage_scene(RACER_COAST, light);
        quiet_road();
        straight_road();
        racer_board_settle_ground();
        racer_board_advance(REFRESH_MS);
        racer_board_stage()->tilt = shown_tilts[i];
        shield_png(capture, name, light, shields);
      }
    }
  }
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_COAST, RACER_DAY);
  quiet_road();
  straight_road();
  place_jump(0, 1u << 1, 0, 1);
  racer_board_settle_ground();
  for (int i = 0; i < SHIELD_JUMP_FRAMES; i++) {
    racer_board_advance(REFRESH_MS);
    char name[NAME_LIMIT];
    snprintf(name, sizeof name, "jump-%02d", i);
    shield_png(capture, name, RACER_DAY, 1);
  }
  racer_board_stage()->throttle = RACER_TOP_SHARE;
  shield_png(capture, "brake", RACER_DAY, 1);
  for (int i = 0; i < TIMED_FRAMES; i++) {
    racer_board_stage()->shields = 1;
    capture->times[i] = timed_frame(capture);
  }
  report(capture, "shield", TIMED_FRAMES);
  for (int i = 0; i < SHIELD_BREAK_FRAMES; i++) {
    racer_board_stage()->shield_break_ms = RACER_SHIELD_BREAK_MS - i * REFRESH_MS;
    char name[NAME_LIMIT];
    snprintf(name, sizeof name, "break-%02d", i);
    shield_png(capture, name, RACER_DAY, 0);
  }
  return 0;
}

static void shield_png(struct capture *capture, const char *name, int light, int shields) {
  struct racer_game *game = racer_board_stage();
  game->light = light;
  game->last_light = light;
  game->shields = shields;
  racer_board_draw(&capture->frame, REFRESH_MS);
  char file[NAME_LIMIT];
  snprintf(file, sizeof file, "racer-shield-%s", name);
  save_png(capture, file, 1);
}

static int play_corner(struct capture *capture, int hard, int catches) {
  game_difficulty_set(hard ? GAME_DIFFICULTY_HARD : GAME_DIFFICULTY_NORMAL);
  racer_board_restart(CLIP_SEED);
  stage_scene(RACER_FOREST, RACER_DAY);
  quiet_road();
  struct racer_game *game = racer_board_stage();
  game->stage = RACER_TOP_STAGE;
  game->travelled = (float)(RACER_TOP_STAGE - 1) * RACER_STAGE_METRES;
  game->bend_start = game->travelled + CORNER_AHEAD;
  game->bend_length = CORNER_METRES;
  game->bend_peak = racer_sharpest_curve(RACER_TOP_STAGE);
  if (hard) {
    game->gear = CORNER_TOP_GEAR;
    game->last_gear = CORNER_TOP_GEAR;
    game->throttle = racer_gear_share(CORNER_TOP_GEAR);
  }
  racer_board_settle_ground();
  for (int i = 0; i < CORNER_FRAMES; i++) {
    const int due = hard ? catches && game->slip_ms >= CORNER_CATCH_MS : i == 125 ? 1 : i == 215 ? -1 : 0;
    if (due) racer_board_steer(due);
    game->bend_start = game->travelled > game->bend_start + CORNER_METRES ? QUIET_AHEAD
      : game->bend_start;
    capture->times[i] = timed_frame(capture);
    char file[NAME_LIMIT];
    snprintf(file, sizeof file, "racer-corner-%04d", i);
    save_png(capture, file, 1);
    printf("CORNER FRAME=%d X=%.4f CURVE=%.5f PRESS=%d\n", i, (double)game->x,
      (double)game->curve, due);
  }
  report(capture, "corner", CORNER_FRAMES);
  return 0;
}

static void stage_far_hit(void) {
  place_item(RACER_BLUE_CAR, 0, 90);
  place_item(RACER_ORANGE_CAR, 2, 90);
}

static void stage_blue_hit(void) {
  place_item(RACER_BLUE_CAR, 1, 16);
}

static void stage_orange_hit(void) {
  place_item(RACER_ORANGE_CAR, 1, 16);
}

static void stage_side_hit(void) {
  place_item(RACER_ORANGE_CAR, 2, 13)->x = racer_lane_x(1) + 0.4f;
}

static void stage_log_hit(void) {
  place_hazard(0, RACER_LOG, 1, 18, 2);
}

static void stage_works_hit(void) {
  place_hazard(0, RACER_ROAD_WORKS, 1, 18, 24);
}

static void stage_last_hit(void) {
  racer_board_stage()->lives = 1;
  place_item(RACER_ORANGE_CAR, 1, 16);
}

static void stage_shield_hit(void) {
  racer_board_stage()->shields = 1;
  place_item(RACER_BLUE_CAR, 1, 16);
}

static void stage_left_verge(void) {
  drive_at(-RACER_CRASH_EDGE - 0.01f);
}

static void stage_right_verge(void) {
  drive_at(RACER_CRASH_EDGE + 0.01f);
}

static void stage_left_lane_hit(void) {
  drive_at(racer_lane_x(0));
  place_item(RACER_ORANGE_CAR, 0, 13);
}

static void stage_right_lane_hit(void) {
  drive_at(racer_lane_x(RACER_LANES - 1));
  place_item(RACER_BLUE_CAR, RACER_LANES - 1, 13);
}

static void drive_at(float x) {
  struct racer_game *game = racer_board_stage();
  game->x = x;
  game->target = x;
}

static void stage_parade(void) {
  straight_road();
  for (int car = 0; car < RACER_PAINTS; car++) {
    place_item(RACER_BLUE_CAR, car % 2 ? 2 : 0, PARADE_NEAR + PARADE_SPACE * (float)car);
    place_item(RACER_ORANGE_CAR, car % 2 ? 0 : 2, PARADE_NEAR + PARADE_SPACE * (float)car);
  }
}

static void stage_film_jump(void) {
  place_jump(0, 1u << 0 | 1u << 1 | 1u << 2, 0, 62);
  place_item(RACER_BLUE_CAR, 0, 40);
}

static void stage_film_crash(void) {
  quiet_road();
  straight_road();
  place_item(RACER_ORANGE_CAR, 1, 34);
  place_item(RACER_BLUE_CAR, 0, 60);
  place_hazard(0, RACER_ROAD_WORKS, 2, 40, 24);
}

static void shadow_png(const struct capture *capture, const char *name, int step) {
  char file[NAME_LIMIT];
  snprintf(file, sizeof file, "racer-shadows-%s-%dp-%s-%03d", capture->look, capture->ui_height,
    name, step);
  save_png(capture, file, 1);
}

static int play_effects(struct capture *capture) {
  play_effect(capture, "pit", RACER_FOREST, RACER_DAY, stage_pit_jump, EFFECT_FRAMES);
  play_effect(capture, "pit-dusk", RACER_DESERT, RACER_DUSK, stage_pit_jump, EFFECT_FRAMES);
  play_effect(capture, "pit-night", RACER_CITY, RACER_NIGHT, stage_pit_jump, EFFECT_FRAMES);
  play_effect(capture, "pit-bend", RACER_SNOW, RACER_DAY, stage_pit_bend, EFFECT_FRAMES);
  play_effect(capture, "fall", RACER_FOREST, RACER_DAY, stage_pit_fall, FALL_FRAMES);
  play_effect(capture, "fall-coast", RACER_COAST, RACER_DAY, stage_pit_fall, FALL_FRAMES);
  play_effect(capture, "fall-last", RACER_FOREST, RACER_DAY, stage_last_fall, FALL_FRAMES);
  play_effect(capture, "sand", RACER_DESERT, RACER_DAY, stage_sand, EFFECT_FRAMES);
  play_effect(capture, "ice", RACER_SNOW, RACER_DAY, stage_ice, EFFECT_FRAMES);
  play_effect(capture, "verge-coast", RACER_COAST, RACER_DAY, stage_verge, EFFECT_FRAMES);
  play_effect(capture, "verge-forest", RACER_FOREST, RACER_DAY, stage_verge, EFFECT_FRAMES);
  play_effect(capture, "verge-city", RACER_CITY, RACER_NIGHT, stage_verge, EFFECT_FRAMES);
  play_effect(capture, "verge-snow", RACER_SNOW, RACER_DAY, stage_verge, EFFECT_FRAMES);
  return 0;
}

static void play_effect(struct capture *capture, const char *name, int land, int light,
  void (*stage)(void), int frames) {
  racer_board_restart(CLIP_SEED);
  stage_scene(land, light);
  quiet_road();
  straight_road();
  stage();
  racer_board_settle_ground();
  char file[NAME_LIMIT];
  const int last_life = stage == stage_last_fall;
  for (int i = 0; i < frames; i++) {
    if (!last_life) racer_board_stage()->lives = RACER_START_LIVES;
    capture->times[i] = timed_frame(capture);
    snprintf(file, sizeof file, "racer-fx-%s-%dp-%s-%04d", capture->look, capture->ui_height,
      name, i);
    save_png(capture, file, 1);
  }
  report(capture, name, frames);
}

static void stage_pit_jump(void) {
  struct racer_game *game = racer_board_stage();
  game->stage = 5;
  place_jump(0, 1u << 1, 1, 30);
}

static void stage_pit_bend(void) {
  stage_pit_jump();
  struct racer_game *game = racer_board_stage();
  game->bend_start = -BEND_FOREVER;
  game->bend_length = 2 * BEND_FOREVER;
  game->bend_peak = racer_sharpest_curve(game->stage);
  game->curve = game->bend_peak;
}

static void stage_pit_fall(void) {
  struct racer_game *game = racer_board_stage();
  game->stage = 5;
  place_jump(0, 1u << 0, 1, 2);
}

static void stage_last_fall(void) {
  stage_pit_fall();
  racer_board_stage()->lives = 1;
}

static void stage_sand(void) {
  place_hazard(0, RACER_SAND, 1, 12, 0.4f * racer_cruise_speed(racer_board_game()));
}

static void stage_ice(void) {
  place_hazard(0, RACER_ICE, 1, 12, 0.4f * racer_cruise_speed(racer_board_game()));
}

static void stage_verge(void) {
  struct racer_game *game = racer_board_stage();
  game->x = racer_lane_x(RACER_LANES - 1);
  game->target = game->x;
  racer_board_steer(1);
}

static void straight_road(void) {
  struct racer_game *game = racer_board_stage();
  game->curve = 0;
  game->bend_start = QUIET_AHEAD;
}

static void quiet_road(void) {
  struct racer_game *game = racer_board_stage();
  memset(game->items, 0, sizeof game->items);
  memset(game->hazards, 0, sizeof game->hazards);
  memset(game->jumps, 0, sizeof game->jumps);
  game->traffic_due = QUIET_AHEAD;
  game->chip_due = QUIET_AHEAD;
  game->hazard_due = QUIET_AHEAD;
  game->next_jump_at = QUIET_AHEAD;
  game->x = racer_lane_x(1);
  game->target = game->x;
  game->sliding = 0;
}

static struct racer_item *place_item(int kind, int lane, float ahead) {
  struct racer_game *game = racer_board_stage();
  for (int i = 0; i < RACER_ITEMS; i++) {
    struct racer_item *item = &game->items[i];
    if (item->kind != RACER_EMPTY) continue;
    memset(item, 0, sizeof *item);
    item->kind = (uint8_t)kind;
    item->lane = (uint8_t)lane;
    item->to_lane = (uint8_t)lane;
    item->x = racer_lane_x(lane);
    item->ahead = ahead;
    item->count = 1;
    return item;
  }
  return &game->items[0];
}

static void place_hazard(int slot, int kind, int lane, float ahead, float length) {
  struct racer_hazard *hazard = &racer_board_stage()->hazards[slot];
  memset(hazard, 0, sizeof *hazard);
  hazard->kind = (uint8_t)kind;
  hazard->lane = (uint8_t)lane;
  hazard->ahead = ahead;
  hazard->length = length;
}

static void place_jump(int slot, unsigned ramps, int gap, float ahead) {
  struct racer_game *game = racer_board_stage();
  struct racer_jump *jump = &game->jumps[slot];
  memset(jump, 0, sizeof *jump);
  jump->ahead = ahead;
  jump->flight = RACER_AIR_SECONDS * racer_cruise_speed(game);
  jump->ramps = (uint8_t)ramps;
  jump->gap = (uint8_t)gap;
}

static void stage_scene(int land, int light) {
  struct racer_game *game = racer_board_stage();
  const int stage = stage_of_land(land);
  memset(game->items, 0, sizeof game->items);
  memset(game->hazards, 0, sizeof game->hazards);
  memset(game->jumps, 0, sizeof game->jumps);
  game->stage = stage;
  game->land = land;
  game->light = light;
  game->last_light = light;
  game->travelled = (float)(stage - 1) * RACER_STAGE_METRES + INTO_STAGE;
  game->distance = (int)game->travelled;
  game->stage_shown_ms = 0;
  game->traffic_due = 0;
  game->chip_due = 0;
  game->hazard_due = 0;
  game->next_jump_at = game->travelled + 2 * RACER_STAGE_METRES;
}

static int stage_of_land(int land) {
  for (int stage = 3; stage < STAGE_LIMIT; stage++) {
    if (racer_land_of(stage) == land) return stage;
  }
  return 1;
}

static void keep_driving(void) {
  struct racer_game *game = racer_board_stage();
  game->lives = RACER_START_LIVES;
  game->over = 0;
  const int due = racer_steer_due(game);
  if (due) racer_board_steer(due);
  racer_board_settle_ground();
}

static uint32_t timed_step(struct capture *capture) {
  keep_driving();
  const uint64_t started = now_us();
  racer_board_advance(REFRESH_MS);
  racer_board_draw(&capture->frame, REFRESH_MS);
  return tallied(started);
}

static uint32_t timed_frame(struct capture *capture) {
  const uint64_t started = now_us();
  racer_board_advance(REFRESH_MS);
  racer_board_draw(&capture->frame, REFRESH_MS);
  return tallied(started);
}

static uint32_t tallied(uint64_t started) {
  const uint32_t spent = (uint32_t)(now_us() - started);
  const size_t pixels = racer_shadow_take_pixel_count();
  shadow_pixels.total += pixels;
  shadow_pixels.most = pixels > shadow_pixels.most ? pixels : shadow_pixels.most;
  shadow_pixels.frames++;
  return spent;
}

static void report(const struct capture *capture, const char *place, int frames) {
  static uint32_t sorted[LIGHT_FRAMES];
  memcpy(sorted, capture->times, (size_t)frames * sizeof sorted[0]);
  uint64_t total = 0;
  for (int i = 0; i < frames; i++) total += sorted[i];
  qsort(sorted, (size_t)frames, sizeof sorted[0], ascending);
  printf("BOARD CAPTURE SCENE=game:racer-sprites LOOK=%s WIDTH=%d HEIGHT=%d PLACE=%s FRAMES=%d "
    "RENDER_US_MEAN=%llu RENDER_US_P95=%u RENDER_US_MAX=%u SHADOW_PX_MEAN=%zu "
    "SHADOW_PX_MAX=%zu\n", capture->look, capture->frame.width,
    capture->frame.height, place, frames, (unsigned long long)(total / (uint64_t)frames),
    sorted[(frames * 95 + 99) / 100 - 1], sorted[frames - 1],
    shadow_pixels.frames ? shadow_pixels.total / shadow_pixels.frames : 0, shadow_pixels.most);
  shadow_pixels = (struct shadow_tally){0};
}

static void save_png(const struct capture *capture, const char *name, int quiet) {
  const struct sprite_frame *frame = &capture->frame;
  const size_t count = (size_t)frame->width * (size_t)frame->height;
  unsigned char *rgba = malloc(count * 4);
  if (!rgba) return;
  for (size_t i = 0; i < count; i++) {
    const uint32_t pixel = frame->pixels[i];
    rgba[i * 4] = (unsigned char)(pixel >> 16);
    rgba[i * 4 + 1] = (unsigned char)(pixel >> 8);
    rgba[i * 4 + 2] = (unsigned char)pixel;
    rgba[i * 4 + 3] = 0xff;
  }
  char path[PATH_LIMIT];
  snprintf(path, sizeof path, "%s/%s.png", capture->folder, name);
  if (!lodepng_encode32_file(path, rgba, (unsigned)frame->width, (unsigned)frame->height)) {
    if (!quiet) printf("%s\n", path);
  }
  free(rgba);
}

static uint64_t now_us(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * 1000000u + (uint64_t)now.tv_nsec / 1000u;
}

static int ascending(const void *a, const void *b) {
  const uint32_t left = *(const uint32_t *)a;
  const uint32_t right = *(const uint32_t *)b;
  return (left > right) - (left < right);
}
