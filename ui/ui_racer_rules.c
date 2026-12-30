#include <math.h>
#include <string.h>
#include "ui_racer_rules.h"
#include "ui_game_difficulty.h"

#define STEP_MS 4
#define NORMAL_HIT_WIDTH 0.5f
#define EASY_HIT_WIDTH 0.42f
#define EASY_SPEED_SHARE 0.85f
#define HARD_SPEED_SHARE 1.1f
#define EASY_LIVES 5
#define PI_F 3.14159265f
#define ALL_LANES 7u
#define CENTRE_LANE 1
#define STEER_SLACK 0.05f
#define TILT_PER_SECOND 60.0f
#define SQUEAL_LOAD_SPAN 0.9f
#define BEND_PUSH 40.0f
#define SNOW_PUSH 1.5f
#define FIRST_STRAIGHT 250.0f
#define SHORTEST_STRAIGHT 150.0f
#define LONGEST_STRAIGHT 350.0f
#define DESERT_STRAIGHT 1.5f
#define FOREST_STRAIGHT 0.5f
#define SHORTEST_BEND 250.0f
#define LONGEST_BEND 400.0f
#define BEND_GROWTH 40.0f
#define GENTLEST_SHARE 0.6f
#define FIRST_CURVE 0.01f
#define SHARPEST_CURVE 0.024f
#define CITY_CURVE 0.3f
#define FAST_STAGE 8
#define TOP_SPEED_STAGE 24
#define STAGE_GAIN 2.0f
#define LATE_GAIN 1.0f
#define FIRST_ROW_GAP 2.4f
#define ROW_GAP_SHRINK 0.9f
#define MID_ROW_GAP 1.1f
#define MID_ROW_STAGE 9
#define LATE_ROW_SHRINK 0.97f
#define CLOSEST_ROW_GAP 0.8f
#define CITY_ROW_GAP 0.85f
#define FOREST_ROW_GAP 1.2f
#define ROW_JITTER 0.15f
#define OPEN_WINDOW 1.0f
#define WINDOW_SHRINK 0.03f
#define GONE_BEHIND 8.0f
#define SAME_LANE_GAP 12.0f
#define CAR_LENGTH 4.0f
#define OVERRUN_MARGIN 0.3f
#define STAGE_GAIN_MARGIN 0.05f
#define CHANGE_STAGE 3
#define CHANGE_SOONEST 2.0f
#define CHANGE_LATEST 3.5f
#define TOUR_CHANGE_SHARE 60u
#define CITY_CHANGE_SHARE 20u
#define PAIR_SHARE 15u
#define CLEARED_TIME 1.2f
#define JUMP_CLEARED_TIME 2.0f
#define LOOK_AHEAD 1.4f
#define PASS_MARGIN 0.2f
#define DRIFT_SLACK 0.1f
#define SLIDE_SNAP 1e-4f
#define START_CHIPS_AHEAD 40.0f
#define START_CAR_AHEAD 90.0f
#define START_LINE 3
#define LINE_SHORTEST 3
#define LINE_SOONEST 8.0f
#define LINE_LATEST 12.0f
#define CHIP_SPACING 0.25f
#define CHIP_JUMP_CLEAR 1.0f
#define RETRY_SECONDS 0.3f
#define RAMP_STAGE 2
#define GAP_STAGE 4
#define FIRST_JUMP_AT 1200.0f
#define LAND_METRES ((float)(RACER_LAND_STAGES * RACER_STAGE_METRES))
#define AFTER_LAND 100.0f
#define FIRST_HAZARD_AFTER 350.0f
#define FIRST_HAZARD_ROOM 700.0f
#define HAZARD_ALONE 1.5f
#define PATCH_SECONDS 0.4f
#define WORKS_SECONDS 1.5f
#define LOG_METRES 2.0f
#define HAZARD_SOONEST 5.0f
#define HAZARD_LATEST 8.0f
#define LATE_HAZARD_SOONEST 3.5f
#define LATE_HAZARD_LATEST 6.0f
#define PEAK_CLEAR 1.5f
#define BEND_JUMP_CLEAR 20.0f

struct blocker {
  float from;
  float to;
  unsigned lanes;
};

#define MOST_BLOCKERS (RACER_ITEMS + RACER_HAZARDS + RACER_JUMPS + 1)

static unsigned advance_step(struct racer_game *game, int ms);
static void hold_shift_key(struct racer_game *game, int ms);
static void change_gear(struct racer_game *game, int step);
static int shift_direction(const struct racer_game *game);
static unsigned note_gear_change(struct racer_game *game);
static void ease_throttle(struct racer_game *game, float seconds);
static float upshift_rate(float throttle);
static void play_flame(struct racer_game *game, int ms, int upshifted);
static void enter_flame(struct racer_game *game, int phase);
static float gear_progress(const struct racer_game *game);
static float engine_load(const struct racer_game *game);
static float tyre_squeal(const struct racer_game *game);
static void count_burst(struct racer_game *game, int ms);
static void count_down(int *timer, int ms);
static void drive(struct racer_game *game, float metres);
static void follow_bends(struct racer_game *game);
static void plan_bend(struct racer_game *game, float from);
static float clear_of_reserved(const struct racer_game *game, float start, float length);
static void move_car(struct racer_game *game, float seconds, float speed);
static void drift_on_grass(struct racer_game *game, float seconds, float speed);
static void keep_lane(struct racer_game *game);
static unsigned lose_grip(struct racer_game *game, int ms);
static void settle_bend(struct racer_game *game);
static int grip_checked(const struct racer_game *game);
static unsigned push_outward(struct racer_game *game);
static int warned_inward(const struct racer_game *game);
static void lean(struct racer_game *game, float seconds);
static float wanted_tilt(const struct racer_game *game);
static float bend_squeal(const struct racer_game *game);
static int slide_time_ms(const struct racer_game *game);
static unsigned check_verge(struct racer_game *game, int ms);
static void move_items(struct racer_game *game, float closing, float road, int ms);
static void move_lane_change(struct racer_item *item, int ms);
static void try_lane_change(struct racer_game *game, int index);
static unsigned move_jumps(struct racer_game *game, float road);
static unsigned take_off(struct racer_game *game, int index);
static unsigned touch_down(struct racer_game *game);
static void move_hazards(struct racer_game *game, float road);
static void spawn(struct racer_game *game, float closing, float road);
static void spawn_row(struct racer_game *game, float ahead);
static int place_car(struct racer_game *game, int lane, float ahead);
static int car_allowed(const struct racer_game *game, int lane, float ahead);
static void spawn_chip_line(struct racer_game *game, float ahead);
static int line_first_lane(struct racer_game *game, float ahead);
static int line_allowed(const struct racer_game *game, const struct racer_item *line);
static void spawn_hazard(struct racer_game *game, float ahead);
static int hazard_allowed(const struct racer_game *game, const struct racer_hazard *hazard);
static void place_first_hazard(struct racer_game *game, float land_start);
static void plan_jump(struct racer_game *game);
static float jump_spot(const struct racer_game *game, float at, float flight);
static int jump_kind_is_gap(const struct racer_game *game, int stage);
static uint8_t pick_ramps(struct racer_game *game, int count);
static int ramp_count(struct racer_game *game, int stage);
static float jump_interval(struct racer_game *game, int stage);
static unsigned collide(struct racer_game *game);
static unsigned break_shield(struct racer_game *game);
static unsigned shield_car(struct racer_game *game, int index);
static unsigned shield_hazard(struct racer_game *game, int index);
static unsigned fall(struct racer_game *game);
static unsigned carry_over(struct racer_game *game, int index);
static unsigned collect(struct racer_game *game);
static unsigned take_prize(struct racer_game *game, int prize);
static void place_prize(struct racer_game *game, struct racer_item *line);
static int line_life_wanted(const struct racer_game *game, const struct racer_item *line,
  float at);
static int shield_wanted(const struct racer_game *game, float at);
static float shield_interval(float at);
static int prize_on_road(const struct racer_game *game, int prize);
static unsigned collect_line(struct racer_game *game, struct racer_item *item);
static unsigned collect_air(struct racer_game *game);
static unsigned update_stage(struct racer_game *game);
static void coast(struct racer_game *game, int ms);
static unsigned crash(struct racer_game *game, int side, unsigned cause);
static unsigned revive(struct racer_game *game);
static void check_patch(struct racer_game *game);
static int touching(const struct racer_game *game, float ahead, float x);
static int in_lane(const struct racer_game *game, int lane, float half_width);
static int over_ramp(const struct racer_game *game, const struct racer_jump *jump);
static int fair_with(const struct racer_game *game, int skip, struct blocker added);
static int gather_blockers(const struct racer_game *game, int skip, struct blocker *list);
static int window_full(const struct blocker *list, int count, int centre, float window);
static int blockers_near(struct blocker a, struct blocker b, float window);
static int jump_keeps_clear(const struct racer_game *game, unsigned lanes, float from, float to);
static int patch_keeps_clear(const struct racer_game *game, int lane, float arrival);
static int cars_follow_patch(const struct racer_game *game, const struct racer_hazard *hazard);
static int quiet_at(float from, float to);
static int overruns(const struct racer_game *game, float car_ahead, float from, float to);
static int fixed_overruns_car(const struct racer_game *game, int lane, float car_ahead);
static int cars_overrun_by(const struct racer_game *game, int lane, float from, float to);
static int lane_clear(const struct racer_game *game, int skip, int lane, float ahead, float gap);
static float lane_room(const struct racer_game *game, int lane, int patches);
static struct racer_item *free_item(struct racer_game *game);
static struct racer_hazard *free_hazard(struct racer_game *game);
static struct racer_jump *free_jump(struct racer_game *game);
static void fill_item(struct racer_item *item, enum racer_kind kind, int lane, float ahead);
static void fill_line(struct racer_item *item, int lane, int to_lane, int count, int turn,
  float spacing, float ahead);
static void fill_hazard(struct racer_hazard *hazard, int kind, int lane, float ahead, float speed);
static float line_end(const struct racer_item *item, int lane);
static float line_start(const struct racer_item *item, int lane);
static int hazard_kind(struct racer_game *game);
static float hazard_length(int kind, float speed);
static float hazard_interval(struct racer_game *game);
static int nearest_lane(float x);
static int steer_to_verge(struct racer_game *game, int delta, float base);
static float closing_speed(const struct racer_game *game);
static float speed_at(float position);
static int stage_at(float position);
static int capped_stage(int stage);
static float smooth(float t);
static float between(struct racer_game *game, float low, float high);
static uint32_t next_random(struct racer_game *game);

void racer_start(struct racer_game *game, uint32_t seed) {
  memset(game, 0, sizeof *game);
  game->seed = seed ? seed : 1;
  game->lives = racer_start_lives();
  game->stage = 1;
  game->land = RACER_COAST;
  game->light = RACER_DAY;
  game->last_light = RACER_DAY;
  game->stage_shown_ms = RACER_STAGE_SHOWN_MS;
  game->next_jump_at = FIRST_JUMP_AT;
  game->gear = RACER_START_GEAR;
  game->last_gear = RACER_START_GEAR;
  game->throttle = racer_gear_share(RACER_START_GEAR);
  game->shield_due = RACER_FIRST_SHIELD_METRES;
  game->life_due = RACER_FIRST_LIFE_METRES;
  plan_bend(game, FIRST_STRAIGHT - SHORTEST_STRAIGHT);
  fill_line(free_item(game), CENTRE_LANE, CENTRE_LANE, START_LINE, START_LINE,
    CHIP_SPACING * racer_cruise_speed(game), START_CHIPS_AHEAD);
  const int car_lane = next_random(game) % 2 ? 0 : RACER_LANES - 1;
  fill_item(free_item(game), next_random(game) % 2 ? RACER_ORANGE_CAR : RACER_BLUE_CAR, car_lane,
    START_CAR_AHEAD);
  const float first_arrival = racer_arrival(game, START_CAR_AHEAD, 0);
  game->traffic_due = (first_arrival + racer_row_gap(1, RACER_COAST)) * closing_speed(game) -
    RACER_SPAWN_AHEAD;
  game->chip_due = START_CHIPS_AHEAD + between(game, LINE_SOONEST, LINE_LATEST) *
    racer_cruise_speed(game) - RACER_SPAWN_AHEAD;
  game->hazard_due = 0;
  plan_jump(game);
}

int racer_steer(struct racer_game *game, int delta) {
  if (game->over || game->crash_ms > 0 || !delta) return 0;
  const int side = delta < 0 ? -1 : 1;
  const int holds_lane = side == warned_inward(game);
  settle_bend(game);
  if (holds_lane) return 1;
  game->pushed = 0;
  const float base = game->sliding ? game->target : game->x;
  const int lane = nearest_lane(base);
  const int back_from_grass = fabsf(base) > RACER_ROAD_EDGE && (float)side * base < 0;
  const int wanted = back_from_grass ? lane : lane + side;
  if (wanted < 0 || wanted >= RACER_LANES) return steer_to_verge(game, delta, base);
  game->steady_ms = 0;
  game->target = racer_lane_x(wanted);
  game->sliding = 1;
  return 1;
}

static int steer_to_verge(struct racer_game *game, int delta, float base) {
  const float side = delta < 0 ? -1.0f : 1.0f;
  if (side * base >= RACER_VERGE_X - STEER_SLACK) return 0;
  game->steady_ms = 0;
  game->target = side * RACER_VERGE_X;
  game->sliding = 1;
  return 1;
}

unsigned racer_advance(struct racer_game *game, int elapsed_ms) {
  unsigned events = 0;
  for (int spent = 0; spent < elapsed_ms; spent += STEP_MS) {
    if (game->over && !game->fall_speed) break;
    const int step = elapsed_ms - spent < STEP_MS ? elapsed_ms - spent : STEP_MS;
    events |= advance_step(game, step);
  }
  return events;
}

int racer_steer_due(const struct racer_game *game) {
  if (game->over || game->crash_ms > 0 || game->sliding || game->air) return 0;
  if (game->on_patch == RACER_ICE) return 0;
  if (game->slip_ms) return warned_inward(game);
  const int lane = nearest_lane(game->x);
  const float drift = game->x - racer_lane_x(lane);
  if (fabsf(drift) > DRIFT_SLACK) return drift > 0 ? -1 : 1;
  const float here = lane_room(game, lane, 1);
  const struct racer_jump *gap = racer_gap_due(game);
  const int off_ramp = gap && !(gap->ramps & 1u << lane);
  if (here > LOOK_AHEAD && !off_ramp) return 0;
  const int slide_ms = game->land == RACER_SNOW ? RACER_SNOW_SLIDE_MS : RACER_SLIDE_MS;
  const float pass_room = 2.0f * (float)slide_ms / 1000.0f + PASS_MARGIN;
  int best = lane;
  float best_room = here;
  for (int step = -1; step <= 1; step += 2) {
    for (int other = lane + step; other >= 0 && other < RACER_LANES; other += step) {
      const float room = lane_room(game, other, 0);
      if (room < pass_room) break;
      if (room > best_room) {
        best = other;
        best_room = room;
      }
    }
  }
  return best == lane ? 0 : best < lane ? -1 : 1;
}

float racer_lane_x(int lane) {
  return (float)(lane - CENTRE_LANE) * RACER_LANE_WIDTH;
}

void racer_press_shift(struct racer_game *game, int key, int sends_release) {
  if (!key || game->over || game->crash_ms > 0) return;
  if (sends_release && key == game->shift_key) return;
  game->shift_key = sends_release ? key : RACER_KEY_NONE;
  game->shift_ms = sends_release ? RACER_SHIFT_LIMIT_MS : 0;
  if (shift_direction(game) == key) {
    game->shift_queued = key;
    return;
  }
  game->shift_queued = RACER_KEY_NONE;
  change_gear(game, key);
}

void racer_release_shift(struct racer_game *game, int key) {
  if (!key || key != game->shift_key) return;
  game->shift_key = RACER_KEY_NONE;
  game->shift_ms = 0;
}

void racer_release_shift_keys(struct racer_game *game) {
  game->shift_key = RACER_KEY_NONE;
  game->shift_ms = 0;
  game->shift_queued = RACER_KEY_NONE;
}

float racer_gear_share(int gear) {
  static const float shares[RACER_GEARS] = {RACER_LOWEST_SHARE, 0.85f, 1.0f, 1.2f, RACER_TOP_SHARE};
  const int index = gear < 1 ? 0 : gear > RACER_GEARS ? RACER_GEARS - 1 : gear - 1;
  return shares[index];
}

int racer_shown_gear(const struct racer_game *game) {
  int nearest = 1;
  for (int gear = 2; gear <= RACER_GEARS; gear++) {
    const float off = fabsf(racer_gear_share(gear) - game->throttle);
    if (off < fabsf(racer_gear_share(nearest) - game->throttle)) nearest = gear;
  }
  return nearest;
}

int racer_shifting(const struct racer_game *game) {
  return shift_direction(game) != 0;
}

int racer_braking(const struct racer_game *game) {
  return shift_direction(game) < 0;
}

int racer_kmh(const struct racer_game *game) {
  if (game->crash_ms > 0 || game->over) {
    return (int)lroundf(game->crash_speed * (1.0f - racer_crash_share(game)) * RACER_KMH_PER_MPS);
  }
  return (int)lroundf(racer_speed(game) * RACER_KMH_PER_MPS);
}

float racer_score_rate(const struct racer_game *game) {
  static const float rates[RACER_GEARS] = {1.0f, 1.0f, 1.0f, 1.5f, 2.0f};
  return rates[racer_shown_gear(game) - 1];
}

struct racer_flame racer_flame_frame(const struct racer_game *game, int pipe) {
  const int ms = game->flame_ms;
  if (game->flame_phase == RACER_FLAME_IGNITE) {
    return (struct racer_flame){RACER_FLAME_IGNITE,
      ms * RACER_FLAME_IGNITE_FRAMES / (RACER_FLAME_IGNITE_MS + 1)};
  }
  if (game->flame_phase == RACER_FLAME_CUT) {
    return (struct racer_flame){RACER_FLAME_CUT,
      ms * RACER_FLAME_CUT_FRAMES / (RACER_FLAME_CUT_MS + 1)};
  }
  if (game->flame_phase != RACER_FLAME_BURN) return (struct racer_flame){RACER_FLAME_OFF, 0};
  const int beat = ms / RACER_FLAME_BURN_FRAME_MS + pipe * (RACER_FLAME_BURN_FRAMES / 2);
  return (struct racer_flame){RACER_FLAME_BURN, beat % RACER_FLAME_BURN_FRAMES};
}

struct racer_engine racer_engine_sound(const struct racer_game *game) {
  if (game->over) return (struct racer_engine){0};
  if (game->crash_ms > 0) {
    return (struct racer_engine){RACER_ENGINE_IDLE_REV, RACER_ENGINE_CRASH_LOAD, 0};
  }
  const float stage_pitch = sqrtf(racer_cruise_speed(game) / RACER_START_SPEED);
  const float note = RACER_ENGINE_LOWEST_REV + RACER_ENGINE_GEAR_STEP * (float)(game->gear - 1) +
    RACER_ENGINE_CLIMB * gear_progress(game);
  const float rev = fminf(RACER_ENGINE_HIGHEST_REV, stage_pitch * note);
  return (struct racer_engine){rev, engine_load(game), tyre_squeal(game)};
}

float racer_speed(const struct racer_game *game) {
  const int slowed = fabsf(game->x) > RACER_ROAD_EDGE || game->on_patch == RACER_SAND;
  const float cruise = racer_cruise_speed(game);
  const float base = slowed && !game->air ? cruise / 2 : cruise;
  return base * game->throttle;
}

float racer_cruise_speed(const struct racer_game *game) {
  const float boost = game->land == RACER_DESERT ? RACER_DESERT_BOOST : 0.0f;
  return racer_stage_speed(game->stage) + boost;
}

float racer_stage_speed(int stage) {
  const int early = stage < FAST_STAGE ? stage : FAST_STAGE;
  const int last_faster_stage = game_difficulty_free_play() ? FAST_STAGE : TOP_SPEED_STAGE;
  const int late = stage < last_faster_stage ? stage : last_faster_stage;
  const int late_steps = late > FAST_STAGE ? (late - FAST_STAGE) / 2 : 0;
  const float speed = RACER_START_SPEED + STAGE_GAIN * (float)(early - 1) +
    LATE_GAIN * (float)late_steps;
  return speed * game_difficulty_pick(EASY_SPEED_SHARE, 1.0f, HARD_SPEED_SHARE);
}

float racer_road_half(void) {
  return game_difficulty_easy() ? RACER_EASY_ROAD_HALF : RACER_NORMAL_ROAD_HALF;
}

float racer_hit_width(void) {
  return game_difficulty_easy() ? EASY_HIT_WIDTH : NORMAL_HIT_WIDTH;
}

int racer_start_lives(void) {
  return game_difficulty_easy() ? EASY_LIVES : RACER_START_LIVES;
}

float racer_row_gap(int stage, int land) {
  const float gap = stage <= MID_ROW_STAGE
    ? fmaxf(FIRST_ROW_GAP * powf(ROW_GAP_SHRINK, (float)(stage - 1)), MID_ROW_GAP)
    : fmaxf(MID_ROW_GAP * powf(LATE_ROW_SHRINK, (float)(stage - MID_ROW_STAGE)), CLOSEST_ROW_GAP);
  if (land == RACER_CITY) return gap * CITY_ROW_GAP;
  if (land == RACER_FOREST) return fmaxf(gap, FOREST_ROW_GAP);
  return gap;
}

float racer_open_window(int stage, int land) {
  const int late = stage > RACER_TOUR_STAGES ? stage - RACER_TOUR_STAGES : 0;
  const float window = fmaxf(OPEN_WINDOW - WINDOW_SHRINK * (float)late, RACER_NARROWEST_WINDOW);
  return land == RACER_SNOW ? fmaxf(window, RACER_SNOW_WINDOW) : window;
}

float racer_sharpest_curve(int stage) {
  const float share = (float)(capped_stage(stage) - 1) / (RACER_TOP_STAGE - 1);
  return FIRST_CURVE + (SHARPEST_CURVE - FIRST_CURVE) * share;
}

float racer_jump_warning(int stage) {
  return stage <= 5 ? 4.0f : stage <= 7 ? 3.5f : 3.0f;
}

int racer_land_of(int stage) {
  return (stage - 1) / RACER_LAND_STAGES % RACER_LANDS;
}

int racer_light_of(int stage) {
  const int tour = racer_tour_of(stage);
  if (tour >= 5) return RACER_NIGHT;
  if (tour == 4) return stage % 2 ? RACER_DUSK : RACER_NIGHT;
  return (stage - 1) % RACER_LIGHTS;
}

int racer_tour_of(int stage) {
  return (stage - 1) / RACER_TOUR_STAGES + 1;
}

int racer_chip_value(int stage) {
  const int doubled = racer_tour_of(stage) - 4;
  return RACER_CHIP_POINTS << (doubled < 0 ? 0 : doubled > 8 ? 8 : doubled);
}

float racer_arrival(const struct racer_game *game, float ahead, int fixed) {
  const float cruise = racer_cruise_speed(game);
  return ahead / (fixed ? cruise : cruise - RACER_TRAFFIC_SPEED);
}

float racer_sight(const struct racer_game *game) {
  return game->land == RACER_FOREST ? RACER_FOREST_AHEAD : RACER_SPAWN_AHEAD;
}

float racer_road_offset(const struct racer_game *game, float depth) {
  const float beyond = depth - 1.0f;
  return game->curve * beyond * beyond - game->x;
}

int racer_stripe(const struct racer_game *game, float depth) {
  const float along = game->travelled + (depth - 1.0f) * RACER_DEPTH_METRES;
  return (int)floorf(along / RACER_STRIPE_METRES) & 1;
}

int racer_project(const struct racer_game *game, const struct racer_item *item,
  struct racer_spot *spot) {
  if (item->kind == RACER_EMPTY) return 0;
  return racer_project_at(game, item->ahead, item->x, spot);
}

int racer_project_at(const struct racer_game *game, float ahead, float x,
  struct racer_spot *spot) {
  const float depth = 1.0f + ahead / RACER_DEPTH_METRES;
  if (depth > RACER_FAR_DEPTH || depth < 0.5f) return 0;
  const float scale = 1.0f / depth;
  const float beyond = depth - 1.0f;
  spot->scale = scale;
  spot->bottom = RACER_HORIZON + (RACER_HEIGHT - RACER_HORIZON) * scale;
  const float across = x + game->curve * beyond * beyond - game->x;
  spot->x = RACER_WIDTH / 2 + across * RACER_ROAD_HALF * scale;
  return 1;
}

unsigned racer_item_lanes(const struct racer_item *item) {
  if (item->kind == RACER_EMPTY) return 0;
  const unsigned lane = 1u << item->lane;
  const int changing = item->signal_ms > 0 || item->change_ms > 0 || item->kind == RACER_CHIP;
  return changing ? lane | 1u << item->to_lane : lane;
}

int racer_is_car(const struct racer_item *item) {
  return item->kind == RACER_BLUE_CAR || item->kind == RACER_ORANGE_CAR;
}

int racer_blocks(const struct racer_hazard *hazard) {
  return hazard->kind == RACER_LOG || hazard->kind == RACER_ROAD_WORKS;
}

float racer_chip_ahead(const struct racer_item *item, int chip) {
  return item->ahead + item->spacing * (float)(chip + (chip >= item->turn));
}

int racer_chip_lane(const struct racer_item *item, int chip) {
  return chip < item->turn ? item->lane : item->to_lane;
}

float racer_air_chip_ahead(const struct racer_jump *jump, int chip) {
  return jump->ahead + jump->flight * (float)(chip + 1) / (RACER_AIR_CHIPS + 1);
}

const struct racer_jump *racer_gap_due(const struct racer_game *game) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game->jumps[i];
    if (!jump->ramps || !jump->gap || jump->ahead < 0) continue;
    if (racer_arrival(game, jump->ahead, 1) <= racer_jump_warning(game->stage)) return jump;
  }
  return NULL;
}

float racer_bend_load(const struct racer_game *game) {
  return fabsf(game->curve) / SHARPEST_CURVE * game->throttle * game->throttle;
}

float racer_grip_load(const struct racer_game *game) {
  const float grip = game->stage > 1 ? RACER_GRIP : RACER_GRIP_FIRST;
  return fabsf(game->curve) / racer_sharpest_curve(game->stage) * game->throttle *
    game->throttle / grip;
}

int racer_warning_ms(int stage) {
  return stage <= 2 ? RACER_FIRST_SLIP_MS : stage <= 4 ? RACER_NEXT_SLIP_MS : RACER_SLIP_MS;
}

int racer_tyres_smoking(const struct racer_game *game) {
  return game->slip_ms > 0 || (game->pushed && game->sliding);
}

float racer_crash_share(const struct racer_game *game) {
  if (game->crash_length_ms <= 0) return 1.0f;
  return 1.0f - (float)game->crash_ms / (float)game->crash_length_ms;
}

float racer_lift(const struct racer_game *game) {
  if (!game->air) return 0.0f;
  const struct racer_jump *jump = &game->jumps[game->air - 1];
  const float from = game->carried ? jump->flight * RACER_GAP_FROM : 0.0f;
  const float done = fminf(1.0f, fmaxf(0.0f, (-jump->ahead - from) / (jump->flight - from)));
  return sinf(PI_F * done);
}

int racer_prize_at(const struct racer_item *item, int chip) {
  return item->prize && item->prize_chip == chip ? item->prize : RACER_NO_PRIZE;
}

int racer_air_prize_at(const struct racer_jump *jump, int chip) {
  return jump->life && chip == RACER_AIR_CHIPS / 2 ? RACER_LIFE_PRIZE : RACER_NO_PRIZE;
}

static unsigned advance_step(struct racer_game *game, int ms) {
  count_down(&game->stage_shown_ms, ms);
  count_burst(game, ms);
  if (game->crash_ms > 0) {
    coast(game, ms);
    count_down(&game->crash_ms, ms);
    if (game->crash_ms) return 0;
    game->fall_speed = 0;
    return game->over ? 0 : revive(game);
  }
  count_down(&game->blink_ms, ms);
  count_down(&game->carry_ms, ms);
  count_down(&game->shield_break_ms, ms);
  count_down(&game->landing_ms, ms);
  count_down(&game->steady_ms, ms);
  const float seconds = (float)ms / 1000.0f;
  hold_shift_key(game, ms);
  unsigned events = note_gear_change(game);
  ease_throttle(game, seconds);
  play_flame(game, ms, (events & RACER_GEAR_UP) != 0);
  const float speed = racer_speed(game);
  const int kmh = (int)lroundf(speed * RACER_KMH_PER_MPS);
  if (kmh > game->top_kmh) game->top_kmh = kmh;
  drive(game, speed * seconds);
  events |= lose_grip(game, ms);
  move_car(game, seconds, speed);
  lean(game, seconds);
  events |= check_verge(game, ms);
  if (game->crash_ms) return events;
  const float closing = speed - RACER_TRAFFIC_SPEED;
  move_items(game, closing * seconds, speed * seconds, ms);
  move_hazards(game, speed * seconds);
  events |= move_jumps(game, speed * seconds);
  check_patch(game);
  spawn(game, closing * seconds, speed * seconds);
  events |= collide(game) | fall(game);
  if (game->crash_ms) return events;
  events |= collect(game);
  return events | update_stage(game);
}

static void hold_shift_key(struct racer_game *game, int ms) {
  if (game->shift_key) {
    count_down(&game->shift_ms, ms);
    if (!game->shift_ms) game->shift_key = RACER_KEY_NONE;
  }
  if (racer_shifting(game)) return;
  const int step = game->shift_queued ? game->shift_queued : game->shift_key;
  game->shift_queued = RACER_KEY_NONE;
  if (step) change_gear(game, step);
}

static void change_gear(struct racer_game *game, int step) {
  const int gear = game->gear + step;
  if (gear < 1 || gear > RACER_GEARS) return;
  game->gear = gear;
  game->shifted = 1;
}

static int shift_direction(const struct racer_game *game) {
  const float wanted = racer_gear_share(game->gear);
  return game->throttle < wanted ? 1 : game->throttle > wanted ? -1 : 0;
}

static unsigned note_gear_change(struct racer_game *game) {
  if (game->gear == game->last_gear) return 0;
  const int up = game->gear > game->last_gear;
  game->last_gear = game->gear;
  return up ? RACER_GEAR_UP : RACER_GEAR_DOWN;
}

static void ease_throttle(struct racer_game *game, float seconds) {
  const float wanted = racer_gear_share(game->gear);
  const float left = wanted - game->throttle;
  const float step = (left > 0 ? upshift_rate(game->throttle) : RACER_DOWNSHIFT_RATE) * seconds;
  if (fabsf(left) <= step) game->throttle = wanted;
  else game->throttle += left > 0 ? step : -step;
}

static float upshift_rate(float throttle) {
  static const float seconds[RACER_GEARS - 1] = {0.3f, 0.4f, 0.6f, 0.8f};
  int gear = 1;
  while (gear < RACER_GEARS - 1 && throttle >= racer_gear_share(gear + 1)) gear++;
  return (racer_gear_share(gear + 1) - racer_gear_share(gear)) / seconds[gear - 1];
}

static void play_flame(struct racer_game *game, int ms, int upshifted) {
  const int burning = game->gear == RACER_GEARS;
  const int phase = game->flame_phase;
  if (burning) game->flame_pop = 0;
  const int unlit = phase == RACER_FLAME_OFF || phase == RACER_FLAME_CUT;
  const int lit_alone = phase == RACER_FLAME_BURN || (phase == RACER_FLAME_IGNITE &&
    !game->flame_pop);
  if (upshifted && !burning) {
    enter_flame(game, RACER_FLAME_IGNITE);
    game->flame_pop = 1;
  } else if (burning && unlit) {
    enter_flame(game, RACER_FLAME_IGNITE);
  } else if (!burning && lit_alone) {
    enter_flame(game, RACER_FLAME_CUT);
  } else {
    game->flame_ms += ms;
  }
  if (game->flame_phase == RACER_FLAME_IGNITE && game->flame_ms >= RACER_FLAME_IGNITE_MS) {
    enter_flame(game, game->flame_pop ? RACER_FLAME_CUT : RACER_FLAME_BURN);
    game->flame_pop = 0;
  }
  if (game->flame_phase == RACER_FLAME_CUT && game->flame_ms >= RACER_FLAME_CUT_MS) {
    enter_flame(game, RACER_FLAME_OFF);
  }
  if (game->flame_phase == RACER_FLAME_BURN) {
    game->flame_ms %= RACER_FLAME_BURN_FRAME_MS * RACER_FLAME_BURN_FRAMES;
  }
}

static void enter_flame(struct racer_game *game, int phase) {
  game->flame_phase = phase;
  game->flame_ms = 0;
}

static float gear_progress(const struct racer_game *game) {
  if (game->gear <= 1) return 1.0f;
  const float low = racer_gear_share(game->gear - 1);
  const float high = racer_gear_share(game->gear);
  return fminf(1.0f, fmaxf(0.0f, (game->throttle - low) / (high - low)));
}

static float engine_load(const struct racer_game *game) {
  if (game->air) return RACER_ENGINE_AIR_LOAD;
  const int direction = shift_direction(game);
  if (direction > 0) return RACER_ENGINE_PULL_LOAD;
  return direction < 0 ? RACER_ENGINE_BRAKE_LOAD : RACER_ENGINE_CRUISE_LOAD;
}

static float tyre_squeal(const struct racer_game *game) {
  if (game->air) return 0.0f;
  if (!racer_braking(game)) return bend_squeal(game);
  const float slowing = (game->throttle - racer_gear_share(game->gear)) / RACER_SQUEAL_SPAN;
  return RACER_SQUEAL_HELD + (1 - RACER_SQUEAL_HELD) * fminf(1.0f, fmaxf(0.0f, slowing));
}

static float bend_squeal(const struct racer_game *game) {
  if (racer_tyres_smoking(game)) {
    const float warned = game->pushed ? 1.0f : (float)game->slip_ms / (float)racer_warning_ms(game->stage);
    return RACER_SQUEAL_WARNING + (1.0f - RACER_SQUEAL_WARNING) * warned;
  }
  if (game_difficulty_hard() || fabsf(game->x) > RACER_ROAD_EDGE) return 0.0f;
  const float over = (racer_bend_load(game) - RACER_SLIP_LOAD) / SQUEAL_LOAD_SPAN;
  return RACER_SQUEAL_BEND * fminf(1.0f, fmaxf(0.0f, over));
}

static void count_burst(struct racer_game *game, int ms) {
  if (!game->burst.kind) return;
  count_down(&game->burst.ms, ms);
  if (!game->burst.ms) game->burst.kind = RACER_NO_BURST;
}

static void count_down(int *timer, int ms) {
  *timer = *timer > ms ? *timer - ms : 0;
}

static void drive(struct racer_game *game, float metres) {
  game->travelled += metres;
  game->heading += game->curve * metres;
  game->metre_part += metres * racer_score_rate(game);
  while (game->metre_part >= 1.0f) {
    game->metre_part -= 1.0f;
    game->distance++;
  }
  follow_bends(game);
}

static void follow_bends(struct racer_game *game) {
  const float bend_end = game->bend_start + game->bend_length;
  if (game->travelled >= bend_end) plan_bend(game, bend_end);
  const float into = game->travelled - game->bend_start;
  game->curve = into <= 0 ? 0.0f : game->bend_peak * sinf(PI_F * into / game->bend_length);
}

static void plan_bend(struct racer_game *game, float from) {
  const int stage = game->stage;
  const float growth = BEND_GROWTH * (float)(capped_stage(stage) - 1);
  const float land_curve = game->land == RACER_CITY ? CITY_CURVE : 1.0f;
  const float sharpness = between(game, GENTLEST_SHARE, 1.0f) * racer_sharpest_curve(stage) *
    land_curve;
  const float straight_share = game->land == RACER_DESERT ? DESERT_STRAIGHT
    : game->land == RACER_FOREST ? FOREST_STRAIGHT : 1.0f;
  const float straight = between(game, SHORTEST_STRAIGHT, LONGEST_STRAIGHT) * straight_share;
  game->bend_length = between(game, SHORTEST_BEND, LONGEST_BEND) + growth;
  game->bend_start = clear_of_reserved(game, from + straight, game->bend_length);
  game->bend_peak = next_random(game) % 2 ? sharpness : -sharpness;
}

static float clear_of_reserved(const struct racer_game *game, float start, float length) {
  for (int pass = 0; pass < RACER_JUMPS + RACER_HAZARDS; pass++) {
    int moved = 0;
    for (int i = 0; i < RACER_JUMPS; i++) {
      const struct racer_jump *jump = &game->jumps[i];
      if (!jump->ramps || !jump->gap) continue;
      const float ramp = game->travelled + jump->ahead;
      const float speed = jump->flight / RACER_AIR_SECONDS;
      const float from = ramp - PEAK_CLEAR * speed;
      const float to = ramp + jump->flight + BEND_JUMP_CLEAR;
      if (start + length <= from || start >= to) continue;
      start = to;
      moved = 1;
    }
    for (int i = 0; i < RACER_HAZARDS; i++) {
      const struct racer_hazard *hazard = &game->hazards[i];
      if (!hazard->kind || !hazard->alone) continue;
      const float from = game->travelled + hazard->ahead - BEND_JUMP_CLEAR;
      const float to = game->travelled + hazard->ahead + hazard->length + BEND_JUMP_CLEAR;
      if (start + length <= from || start >= to) continue;
      start = to;
      moved = 1;
    }
    if (!moved) break;
  }
  return start;
}

static void move_car(struct racer_game *game, float seconds, float speed) {
  drift_on_grass(game, seconds, speed);
  keep_lane(game);
  if (!game->sliding) return;
  const float slide = RACER_LANE_WIDTH * 1000.0f / (float)slide_time_ms(game) * seconds;
  const float left = game->target - game->x;
  if (fabsf(left) <= slide + SLIDE_SNAP) {
    game->x = game->target;
    game->sliding = 0;
  } else {
    game->x += left > 0 ? slide : -slide;
  }
}

static void drift_on_grass(struct racer_game *game, float seconds, float speed) {
  const int on_grass = fabsf(game->x) > RACER_ROAD_EDGE;
  if (!on_grass || game->sliding || game->air || game->steady_ms) return;
  const float push = game->land == RACER_SNOW ? SNOW_PUSH : 1.0f;
  game->x -= game->curve * BEND_PUSH * push * speed / racer_cruise_speed(game) * seconds;
}

static void keep_lane(struct racer_game *game) {
  if (game->sliding || fabsf(game->x) > RACER_ROAD_EDGE) return;
  game->target = racer_lane_x(nearest_lane(game->x));
  game->sliding = game->x != game->target;
}

static unsigned lose_grip(struct racer_game *game, int ms) {
  if (!game->sliding) game->pushed = 0;
  if (game->curve == 0.0f) game->bend_settled = 0;
  if (!grip_checked(game) || racer_grip_load(game) <= 1.0f) {
    game->slip_ms = 0;
    return 0;
  }
  if (racer_braking(game)) {
    settle_bend(game);
    return 0;
  }
  if (game->sliding) return 0;
  game->slip_ms += ms;
  return game->slip_ms < racer_warning_ms(game->stage) ? 0 : push_outward(game);
}

static void settle_bend(struct racer_game *game) {
  if (game->slip_ms) game->bend_settled = 1;
  game->slip_ms = 0;
}

static int grip_checked(const struct racer_game *game) {
  if (!game_difficulty_hard() || game->bend_settled || game->blink_ms) return 0;
  if (game->air || game->on_patch == RACER_ICE || racer_gap_due(game)) return 0;
  return fabsf(game->x) <= RACER_ROAD_EDGE;
}

static unsigned push_outward(struct racer_game *game) {
  const int outward = -warned_inward(game);
  const int wanted = nearest_lane(game->x) + outward;
  const int on_road = wanted >= 0 && wanted < RACER_LANES;
  game->target = on_road ? racer_lane_x(wanted) : (float)outward * RACER_VERGE_X;
  game->sliding = 1;
  game->pushed = 1;
  game->steady_ms = RACER_PUSH_SLIDE_MS + RACER_STEADY_MS;
  game->slip_ms = 0;
  game->bend_settled = 1;
  return RACER_PUSHED;
}

static int warned_inward(const struct racer_game *game) {
  if (!game->slip_ms) return 0;
  return game->curve > 0 ? 1 : -1;
}

static void lean(struct racer_game *game, float seconds) {
  const float left = wanted_tilt(game) - game->tilt;
  const float step = TILT_PER_SECOND * seconds;
  game->tilt += fmaxf(-step, fminf(step, left));
}

static float wanted_tilt(const struct racer_game *game) {
  const float steer = !game->sliding ? 0.0f : game->target < game->x ? -RACER_STEER_TILT
    : RACER_STEER_TILT;
  const float most = racer_tyres_smoking(game) ? RACER_MOST_TILT : RACER_BEND_TILT;
  const float bend = fmaxf(-most, fminf(most, game->curve * RACER_TILT_PER_CURVE));
  return fmaxf(-RACER_MOST_TILT, fminf(RACER_MOST_TILT, bend + steer));
}

static int slide_time_ms(const struct racer_game *game) {
  if (game->pushed) return RACER_PUSH_SLIDE_MS;
  if (game->air || game->on_patch == RACER_ICE) return RACER_LOOSE_SLIDE_MS;
  return game->land == RACER_SNOW ? RACER_SNOW_SLIDE_MS : RACER_SLIDE_MS;
}

static unsigned check_verge(struct racer_game *game, int ms) {
  const float out = fabsf(game->x);
  unsigned events = 0;
  if (out > RACER_CRASH_EDGE) {
    const int side = game->x > 0 ? 1 : -1;
    if (!game->blink_ms && !game->shields) return crash(game, side, RACER_ROADSIDE);
    if (!game->blink_ms) events = break_shield(game);
    game->x = game->x > 0 ? RACER_CRASH_EDGE : -RACER_CRASH_EDGE;
  }
  const int on_grass = out > RACER_ROAD_EDGE;
  const int arrived = on_grass && !game->offroad;
  game->offroad = on_grass;
  if (!on_grass) {
    game->rumble_ms = 0;
    return events;
  }
  if (arrived) {
    game->rumble_ms = RACER_RUMBLE_MS;
    return events | RACER_OFFROAD | RACER_RUMBLE;
  }
  count_down(&game->rumble_ms, ms);
  if (game->rumble_ms) return events;
  game->rumble_ms = RACER_RUMBLE_MS;
  return events | RACER_RUMBLE;
}

static void move_items(struct racer_game *game, float closing, float road, int ms) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    struct racer_item *item = &game->items[i];
    if (item->kind == RACER_EMPTY) continue;
    item->ahead -= item->kind == RACER_CHIP ? road : closing;
    const float last = item->kind == RACER_CHIP ? racer_chip_ahead(item, item->count - 1)
      : item->ahead;
    if (last < -GONE_BEHIND) {
      memset(item, 0, sizeof *item);
      continue;
    }
    if (item->kind == RACER_CHIP) continue;
    move_lane_change(item, ms);
    if (item->change_at > 0 && item->ahead <= item->change_at) try_lane_change(game, i);
  }
}

static void move_lane_change(struct racer_item *item, int ms) {
  if (item->signal_ms > 0) {
    count_down(&item->signal_ms, ms);
    if (!item->signal_ms) item->change_ms = RACER_CHANGE_MS;
    return;
  }
  if (!item->change_ms) return;
  count_down(&item->change_ms, ms);
  const float done = smooth(1.0f - (float)item->change_ms / RACER_CHANGE_MS);
  const float from = racer_lane_x(item->lane);
  item->x = from + (racer_lane_x(item->to_lane) - from) * done;
  if (item->change_ms) return;
  item->lane = item->to_lane;
  item->x = racer_lane_x(item->lane);
}

static void try_lane_change(struct racer_game *game, int index) {
  struct racer_item *item = &game->items[index];
  item->change_at = 0;
  const int step = next_random(game) % 2 ? 1 : -1;
  const int to = item->lane == 0 ? 1 : item->lane == RACER_LANES - 1 ? RACER_LANES - 2
    : item->lane + step;
  const unsigned lanes = 1u << item->lane | 1u << to;
  if (!lane_clear(game, index, to, item->ahead, SAME_LANE_GAP)) return;
  if (!car_allowed(game, to, item->ahead)) return;
  const float arrival = racer_arrival(game, item->ahead, 0);
  if (!fair_with(game, index, (struct blocker){arrival, arrival, lanes})) return;
  item->to_lane = (uint8_t)to;
  item->signal_ms = RACER_SIGNAL_MS;
}

static unsigned move_jumps(struct racer_game *game, float road) {
  unsigned events = 0;
  for (int i = 0; i < RACER_JUMPS; i++) {
    struct racer_jump *jump = &game->jumps[i];
    if (!jump->ramps) continue;
    const float before = jump->ahead;
    jump->ahead -= road;
    if (before > 0 && jump->ahead <= 0 && !game->air && over_ramp(game, jump)) {
      events |= take_off(game, i);
    }
    if (game->air == i + 1 && jump->ahead + jump->flight <= 0) events |= touch_down(game);
    if (jump->ahead + jump->flight < -GONE_BEHIND && game->air != i + 1) {
      memset(jump, 0, sizeof *jump);
    }
  }
  return events;
}

static unsigned take_off(struct racer_game *game, int index) {
  game->air = index + 1;
  if (game->sliding) return RACER_TAKE_OFF;
  game->x = racer_lane_x(nearest_lane(game->x));
  game->target = game->x;
  return RACER_TAKE_OFF;
}

static unsigned touch_down(struct racer_game *game) {
  game->air = 0;
  game->carried = 0;
  game->landing_ms = RACER_LANDING_MS;
  return RACER_TOUCH_DOWN;
}

static void move_hazards(struct racer_game *game, float road) {
  for (int i = 0; i < RACER_HAZARDS; i++) {
    struct racer_hazard *hazard = &game->hazards[i];
    if (!hazard->kind) continue;
    hazard->ahead -= road;
    if (hazard->ahead + hazard->length < -GONE_BEHIND) memset(hazard, 0, sizeof *hazard);
  }
}

static void spawn(struct racer_game *game, float closing, float road) {
  const float sight = racer_sight(game);
  game->traffic_due -= closing;
  while (game->traffic_due <= 0) {
    spawn_row(game, sight + game->traffic_due);
    const float jitter = between(game, 1.0f - ROW_JITTER, 1.0f + ROW_JITTER);
    game->traffic_due += racer_row_gap(game->stage, game->land) * jitter * closing_speed(game);
  }
  game->chip_due -= road;
  if (game->chip_due <= 0) spawn_chip_line(game, sight + game->chip_due);
  game->hazard_due -= road;
  if (game->hazard_due <= 0) spawn_hazard(game, sight + game->hazard_due);
  plan_jump(game);
}

static void spawn_row(struct racer_game *game, float ahead) {
  const int stage = capped_stage(game->stage);
  const uint32_t pair_share = PAIR_SHARE * (uint32_t)(stage - 1);
  const int first = (int)(next_random(game) % RACER_LANES);
  const int second = (first + 1 + (int)(next_random(game) % 2)) % RACER_LANES;
  const int pair = next_random(game) % 100 < pair_share;
  const unsigned both = 1u << first | 1u << second;
  const float arrival = racer_arrival(game, ahead, 0);
  const int pair_fair = pair && fair_with(game, -1, (struct blocker){arrival, arrival, both});
  if (pair_fair && car_allowed(game, first, ahead) && car_allowed(game, second, ahead) &&
    place_car(game, first, ahead)) {
    place_car(game, second, ahead);
    return;
  }
  for (int i = 0; i < RACER_LANES; i++) {
    const int lane = (first + i) % RACER_LANES;
    const struct blocker one = {arrival, arrival, 1u << lane};
    if (!car_allowed(game, lane, ahead) || !fair_with(game, -1, one)) continue;
    if (place_car(game, lane, ahead)) return;
  }
}

static int place_car(struct racer_game *game, int lane, float ahead) {
  if (!lane_clear(game, -1, lane, ahead, SAME_LANE_GAP)) return 0;
  struct racer_item *item = free_item(game);
  if (!item) return 0;
  const int stage = capped_stage(game->stage);
  const uint32_t early_share = game->stage >= CHANGE_STAGE
    ? 20u + 10u * (uint32_t)(stage - CHANGE_STAGE) : 0;
  const uint32_t tour_share = racer_tour_of(game->stage) > 1 ? TOUR_CHANGE_SHARE : early_share;
  const uint32_t change_share = tour_share + (game->land == RACER_CITY ? CITY_CHANGE_SHARE : 0);
  fill_item(item, next_random(game) % 2 ? RACER_ORANGE_CAR : RACER_BLUE_CAR, lane, ahead);
  if (next_random(game) % 100 < change_share) {
    item->change_at = between(game, CHANGE_SOONEST, CHANGE_LATEST) * closing_speed(game);
  }
  return 1;
}

static int car_allowed(const struct racer_game *game, int lane, float ahead) {
  const float arrival = racer_arrival(game, ahead, 0);
  if (!jump_keeps_clear(game, 1u << lane, arrival, arrival)) return 0;
  if (!patch_keeps_clear(game, lane, arrival)) return 0;
  const float position = game->travelled + arrival * racer_cruise_speed(game);
  if (quiet_at(position, position)) return 0;
  return !fixed_overruns_car(game, lane, ahead);
}

static void spawn_chip_line(struct racer_game *game, float ahead) {
  struct racer_item line;
  const uint32_t lengths = RACER_LINE_MOST - LINE_SHORTEST + 1;
  const int count = LINE_SHORTEST + (int)(next_random(game) % lengths);
  const int crossing = game->stage >= CHANGE_STAGE && next_random(game) % 2;
  const int turn = crossing ? 1 + (int)(next_random(game) % (uint32_t)(count - 1)) : count;
  const int first = line_first_lane(game, ahead);
  const float spacing = CHIP_SPACING * racer_cruise_speed(game);
  game->chip_due += RETRY_SECONDS * racer_cruise_speed(game);
  for (int i = 0; i < RACER_LANES; i++) {
    const int lane = (first + i) % RACER_LANES;
    const int to_lane = !crossing ? lane : lane == 0 ? 1 : lane == RACER_LANES - 1
      ? RACER_LANES - 2 : (int)(next_random(game) % 2) * 2;
    fill_line(&line, lane, to_lane, count, turn, spacing, ahead);
    if (!line_allowed(game, &line)) continue;
    struct racer_item *item = free_item(game);
    if (!item) return;
    *item = line;
    place_prize(game, item);
    game->chip_due = between(game, LINE_SOONEST, LINE_LATEST) * racer_cruise_speed(game);
    return;
  }
}

static int line_first_lane(struct racer_game *game, float ahead) {
  const uint32_t pick = next_random(game);
  const float into = game->travelled + ahead - game->bend_start;
  if (into < 0 || into > game->bend_length) return (int)(pick % RACER_LANES);
  const int right_lane = (pick & 1) == (game->bend_peak > 0);
  return right_lane ? RACER_LANES - 1 : 0;
}

static int line_allowed(const struct racer_game *game, const struct racer_item *line) {
  const float first = line->ahead;
  const float last = racer_chip_ahead(line, line->count - 1);
  const float from = racer_arrival(game, first, 1) - CHIP_JUMP_CLEAR;
  const float to = racer_arrival(game, last, 1) + CHIP_JUMP_CLEAR;
  if (!jump_keeps_clear(game, ALL_LANES, from, to)) return 0;
  if (quiet_at(game->travelled + first, game->travelled + last)) return 0;
  for (int side = 0; side < 2; side++) {
    const int lane = side ? line->to_lane : line->lane;
    const float start = line_start(line, lane);
    const float end = line_end(line, lane);
    if (end < start) continue;
    if (cars_overrun_by(game, lane, start, end)) return 0;
    for (int i = 0; i < RACER_HAZARDS; i++) {
      const struct racer_hazard *hazard = &game->hazards[i];
      if (!hazard->kind || hazard->lane != lane) continue;
      if (hazard->ahead < end + SAME_LANE_GAP && hazard->ahead + hazard->length > start - SAME_LANE_GAP) {
        return 0;
      }
    }
    for (int i = 0; i < RACER_ITEMS; i++) {
      const struct racer_item *other = &game->items[i];
      if (other->kind != RACER_CHIP || !(racer_item_lanes(other) & 1u << lane)) continue;
      if (line_end(other, lane) + SAME_LANE_GAP > start) return 0;
    }
  }
  return 1;
}

static void spawn_hazard(struct racer_game *game, float ahead) {
  const int kind = hazard_kind(game);
  game->hazard_due = RETRY_SECONDS * racer_cruise_speed(game);
  if (!kind) return;
  struct racer_hazard *slot = free_hazard(game);
  if (!slot) return;
  const int first = (int)(next_random(game) % RACER_LANES);
  for (int i = 0; i < RACER_LANES; i++) {
    struct racer_hazard hazard;
    fill_hazard(&hazard, kind, (first + i) % RACER_LANES, ahead, racer_cruise_speed(game));
    if (!hazard_allowed(game, &hazard)) continue;
    *slot = hazard;
    game->hazard_due = hazard_interval(game) * racer_cruise_speed(game);
    return;
  }
}

static int hazard_allowed(const struct racer_game *game, const struct racer_hazard *hazard) {
  const float from = racer_arrival(game, hazard->ahead, 1);
  const float to = racer_arrival(game, hazard->ahead + hazard->length, 1);
  if (!jump_keeps_clear(game, ALL_LANES, from - RACER_RAMP_CLEAR, to)) return 0;
  const float start = game->travelled + hazard->ahead;
  if (quiet_at(start, start + hazard->length)) return 0;
  if (floorf((start + hazard->length) / LAND_METRES) != floorf(game->travelled / LAND_METRES)) {
    return 0;
  }
  if (cars_overrun_by(game, hazard->lane, hazard->ahead, hazard->ahead + hazard->length)) return 0;
  if (cars_follow_patch(game, hazard)) return 0;
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *line = &game->items[i];
    if (line->kind != RACER_CHIP || !(racer_item_lanes(line) & 1u << hazard->lane)) continue;
    if (line_end(line, hazard->lane) + SAME_LANE_GAP > hazard->ahead) return 0;
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *other = &game->hazards[i];
    if (other == hazard || !other->kind) continue;
    const float other_to = racer_arrival(game, other->ahead + other->length, 1);
    if (other->alone && other_to + HAZARD_ALONE > from) return 0;
  }
  return fair_with(game, -1, (struct blocker){from, to, 1u << hazard->lane});
}

static void place_first_hazard(struct racer_game *game, float land_start) {
  const int kind = hazard_kind(game);
  struct racer_hazard *slot = free_hazard(game);
  if (!kind || !slot) return;
  struct racer_hazard hazard;
  fill_hazard(&hazard, kind, (int)(next_random(game) % RACER_LANES), 0, racer_cruise_speed(game));
  const float length = hazard.length;
  float at = land_start + FIRST_HAZARD_AFTER;
  const float bend_end = game->bend_start + game->bend_length;
  if (at + length > game->bend_start && at < bend_end) at = bend_end + BEND_JUMP_CLEAR;
  if (at > land_start + FIRST_HAZARD_ROOM - length) at = land_start + FIRST_HAZARD_AFTER;
  hazard.ahead = at - game->travelled;
  hazard.alone = 1;
  *slot = hazard;
  game->hazard_due = at - game->travelled - racer_sight(game) +
    hazard_interval(game) * racer_cruise_speed(game);
}

static void plan_jump(struct racer_game *game) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game->jumps[i];
    if (jump->ramps && jump->ahead > racer_sight(game)) return;
  }
  struct racer_jump *slot = free_jump(game);
  if (!slot) return;
  const float earliest = game->travelled + RACER_SPAWN_AHEAD * 2;
  const float wanted = fmaxf(game->next_jump_at, earliest);
  const float flight = RACER_AIR_SECONDS * speed_at(wanted);
  const float at = jump_spot(game, wanted, flight);
  const int stage = stage_at(at);
  const int gap = jump_kind_is_gap(game, stage);
  const int ramps = gap ? (game->gaps_placed ? ramp_count(game, stage) : 2) : 1;
  memset(slot, 0, sizeof *slot);
  slot->ahead = at - game->travelled;
  slot->flight = RACER_AIR_SECONDS * speed_at(at);
  slot->gap = (uint8_t)gap;
  slot->ramps = pick_ramps(game, ramps);
  slot->life = !gap && game->lives < RACER_MOST_LIVES && at >= game->life_due;
  if (slot->life) game->life_due = at + RACER_LIFE_METRES;
  game->jumps_placed++;
  game->gaps_placed += gap;
  game->next_jump_at = at + jump_interval(game, stage) * speed_at(at);
}

static float jump_spot(const struct racer_game *game, float at, float flight) {
  for (int pass = 0; pass < 4; pass++) {
    const float speed = flight / RACER_AIR_SECONDS;
    const float from = at - RACER_RAMP_CLEAR * speed;
    const float to = at + flight + RACER_LANDING_CLEAR * speed;
    const float boundary = ceilf(from / LAND_METRES) * LAND_METRES;
    const float previous = boundary - LAND_METRES;
    int moved = 0;
    if (to > boundary - RACER_QUIET_METRES) {
      at = boundary + AFTER_LAND + RACER_RAMP_CLEAR * speed;
      moved = 1;
    } else if (from < previous + AFTER_LAND && previous > 0) {
      at = previous + AFTER_LAND + RACER_RAMP_CLEAR * speed;
      moved = 1;
    }
    const int first_hazard_land = stage_at(at) <= RACER_TOUR_STAGES &&
      racer_land_of(stage_at(at)) != RACER_COAST;
    const float land_start = floorf(at / LAND_METRES) * LAND_METRES;
    const float clear_from = at - RACER_RAMP_CLEAR * speed;
    if (!moved && first_hazard_land && clear_from < land_start + FIRST_HAZARD_ROOM) {
      at = land_start + FIRST_HAZARD_ROOM + RACER_RAMP_CLEAR * speed;
      moved = 1;
    }
    const float peak = game->bend_start + game->bend_length / 2;
    if (!moved && at + flight > peak && at < peak + PEAK_CLEAR * speed) {
      at = peak + PEAK_CLEAR * speed;
      moved = 1;
    }
    if (!moved) break;
  }
  return at;
}

static int jump_kind_is_gap(const struct racer_game *game, int stage) {
  if (stage < GAP_STAGE) return 0;
  if (racer_tour_of(stage) >= 3) return 1;
  return game->jumps_placed % 2 == 1 || (stage == GAP_STAGE && !game->gaps_placed);
}

static uint8_t pick_ramps(struct racer_game *game, int count) {
  const int first = (int)(next_random(game) % RACER_LANES);
  if (count < 2) return (uint8_t)(1u << first);
  const int second = (first + 1 + (int)(next_random(game) % 2)) % RACER_LANES;
  return (uint8_t)(1u << first | 1u << second);
}

static int ramp_count(struct racer_game *game, int stage) {
  if (stage <= 5) return 2;
  if (stage <= 7) return 1 + (int)(next_random(game) % 2);
  return 1;
}

static float jump_interval(struct racer_game *game, int stage) {
  const int tour = racer_tour_of(stage);
  if (tour == 1) return between(game, 9.0f, 11.0f);
  if (tour == 2) return between(game, 7.0f, 8.0f);
  return between(game, 9.5f, 10.5f);
}

static unsigned collide(struct racer_game *game) {
  if (game->blink_ms || game->air) return 0;
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    if (!racer_is_car(item) || !touching(game, item->ahead, item->x)) continue;
    if (game->shields) return shield_car(game, i);
    return crash(game, item->x > game->x ? 1 : -1, RACER_CRASH);
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    if (!racer_blocks(hazard) || !in_lane(game, hazard->lane, RACER_HIT_WIDTH)) continue;
    if (hazard->ahead > RACER_HIT_AHEAD || hazard->ahead + hazard->length < -RACER_HIT_BEHIND) {
      continue;
    }
    if (game->shields) return shield_hazard(game, i);
    return crash(game, racer_lane_x(hazard->lane) > game->x ? 1 : -1, RACER_CRASH);
  }
  return 0;
}

static unsigned break_shield(struct racer_game *game) {
  game->shields--;
  game->blink_ms = RACER_BLINK_MS;
  game->carry_ms = RACER_BLINK_MS;
  game->shield_break_ms = RACER_SHIELD_BREAK_MS;
  return RACER_SHIELD_BREAK;
}

static unsigned shield_car(struct racer_game *game, int index) {
  struct racer_item *item = &game->items[index];
  game->burst = (struct racer_burst){item->ahead, item->x, RACER_CAR_BURST, item->kind,
    RACER_BURST_MS};
  memset(item, 0, sizeof *item);
  return break_shield(game);
}

static unsigned shield_hazard(struct racer_game *game, int index) {
  struct racer_hazard *hazard = &game->hazards[index];
  const int kind = hazard->kind == RACER_LOG ? RACER_LOG_BURST : RACER_WORKS_BURST;
  game->burst = (struct racer_burst){fmaxf(hazard->ahead, 0.0f), racer_lane_x(hazard->lane), kind,
    hazard->kind, RACER_BURST_MS};
  memset(hazard, 0, sizeof *hazard);
  return break_shield(game);
}

static unsigned fall(struct racer_game *game) {
  if (game->air) return 0;
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game->jumps[i];
    if (!jump->ramps || !jump->gap) continue;
    const float from = jump->ahead + jump->flight * RACER_GAP_FROM;
    const float to = jump->ahead + jump->flight * RACER_GAP_TO;
    if (from > 0 || to <= 0) continue;
    if (game->carry_ms) return carry_over(game, i);
    if (game->shields) return break_shield(game) | carry_over(game, i);
    return crash(game, 1, RACER_FALL);
  }
  return 0;
}

static unsigned carry_over(struct racer_game *game, int index) {
  game->air = index + 1;
  game->carried = 1;
  return 0;
}

static unsigned collect(struct racer_game *game) {
  unsigned events = collect_air(game);
  if (game->air) return events;
  for (int i = 0; i < RACER_ITEMS; i++) {
    struct racer_item *item = &game->items[i];
    if (item->kind == RACER_CHIP) events |= collect_line(game, item);
  }
  return events;
}

static unsigned collect_line(struct racer_game *game, struct racer_item *item) {
  unsigned events = 0;
  const int value = racer_chip_value(game->stage);
  for (int chip = 0; chip < item->count; chip++) {
    if (item->taken & 1u << chip) continue;
    const float ahead = racer_chip_ahead(item, chip);
    if (!touching(game, ahead, racer_lane_x(racer_chip_lane(item, chip)))) continue;
    item->taken |= (uint8_t)(1u << chip);
    game->chips++;
    game->distance += value;
    game->last_points = value;
    events |= RACER_CHIP_TAKEN | take_prize(game, racer_prize_at(item, chip));
  }
  const int whole = item->taken == (1u << item->count) - 1;
  const int passed = racer_chip_ahead(item, item->count - 1) < -RACER_HIT_BEHIND;
  if (item->done || (!passed && !whole)) return events;
  if (!whole || item->count < LINE_SHORTEST) {
    item->done = passed;
    return events;
  }
  item->done = 1;
  game->distance += RACER_LINE_BONUS;
  game->line_points = item->count * value + RACER_LINE_BONUS;
  return events | RACER_LINE_DONE;
}

static unsigned collect_air(struct racer_game *game) {
  if (!game->air) return 0;
  struct racer_jump *jump = &game->jumps[game->air - 1];
  if (!over_ramp(game, jump)) return 0;
  const int value = racer_chip_value(game->stage);
  unsigned events = 0;
  for (int chip = 0; chip < RACER_AIR_CHIPS; chip++) {
    const float ahead = racer_air_chip_ahead(jump, chip);
    if (jump->taken & 1u << chip || ahead > 0 || ahead < -RACER_HIT_BEHIND) continue;
    jump->taken |= (uint8_t)(1u << chip);
    game->chips++;
    game->distance += value;
    game->last_points = value;
    events |= RACER_CHIP_TAKEN | take_prize(game, racer_air_prize_at(jump, chip));
  }
  if (jump->taken != (1u << RACER_AIR_CHIPS) - 1 || events == 0) return events;
  game->distance += RACER_LINE_BONUS;
  game->line_points = RACER_AIR_CHIPS * value + RACER_LINE_BONUS;
  return events | RACER_LINE_DONE;
}

static unsigned take_prize(struct racer_game *game, int prize) {
  if (prize == RACER_NO_PRIZE) return 0;
  const int shield = prize == RACER_SHIELD_PRIZE;
  int *count = shield ? &game->shields : &game->lives;
  const int most = shield ? RACER_MOST_SHIELDS : RACER_MOST_LIVES;
  const int counted = shield || !game_difficulty_free_play();
  if (counted && *count < most) (*count)++;
  else game->distance += RACER_CAP_POINTS;
  return shield ? RACER_SHIELD_TAKEN : RACER_LIFE_TAKEN;
}

static void place_prize(struct racer_game *game, struct racer_item *line) {
  const float at = game->travelled + line->ahead;
  if (line_life_wanted(game, line, at)) {
    line->prize = RACER_LIFE_PRIZE;
    line->prize_chip = (uint8_t)(line->count - 1);
    game->life_due = at + RACER_LIFE_METRES;
    return;
  }
  if (!shield_wanted(game, at)) return;
  line->prize = RACER_SHIELD_PRIZE;
  line->prize_chip = (uint8_t)(line->count / 2);
  game->shield_due = at + shield_interval(at);
}

static float shield_interval(float at) {
  uint32_t mixed = (uint32_t)at * 2654435761u;
  mixed ^= mixed >> 15;
  const float share = (float)(mixed % 1000) / 1000.0f;
  return RACER_SHIELD_SOONEST + (RACER_SHIELD_LATEST - RACER_SHIELD_SOONEST) * share;
}

static int line_life_wanted(const struct racer_game *game, const struct racer_item *line,
  float at) {
  if (stage_at(at) < RACER_LINE_LIFE_STAGE || line->turn >= line->count) return 0;
  return game->lives < RACER_MOST_LIVES && at >= game->life_due &&
    !prize_on_road(game, RACER_LIFE_PRIZE);
}

static int shield_wanted(const struct racer_game *game, float at) {
  return game->shields < RACER_MOST_SHIELDS && at >= game->shield_due &&
    !prize_on_road(game, RACER_SHIELD_PRIZE);
}

static int prize_on_road(const struct racer_game *game, int prize) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    if (item->kind == RACER_CHIP && item->prize == prize &&
      !(item->taken & 1u << item->prize_chip)) return 1;
  }
  return 0;
}

static unsigned update_stage(struct racer_game *game) {
  const int reached = 1 + (int)(game->travelled / RACER_STAGE_METRES);
  if (reached <= game->stage) return 0;
  const int land = racer_land_of(reached);
  const int new_land = land != game->land;
  game->stage = reached;
  game->land = land;
  game->last_light = game->light;
  game->light = racer_light_of(reached);
  game->stage_shown_ms = RACER_STAGE_SHOWN_MS;
  unsigned events = RACER_STAGE;
  if (!new_land || reached > RACER_TOUR_STAGES) return events;
  place_first_hazard(game, (float)(reached - 1) * RACER_STAGE_METRES);
  return events;
}

static void coast(struct racer_game *game, int ms) {
  if (!game->fall_speed) return;
  const float coasted = (float)(game->crash_length_ms - game->crash_ms) / RACER_CRASH_MS;
  const float share = fmaxf(0.0f, 1.0f - coasted);
  const float road = game->fall_speed * share * (float)ms / 1000.0f;
  game->travelled += road;
  game->heading += game->curve * road;
  follow_bends(game);
  move_items(game, road - RACER_TRAFFIC_SPEED * (float)ms / 1000.0f, road, ms);
  move_hazards(game, road);
  for (int i = 0; i < RACER_JUMPS; i++) {
    if (game->jumps[i].ramps) game->jumps[i].ahead -= road;
  }
}

static unsigned crash(struct racer_game *game, int side, unsigned cause) {
  game->fall_speed = cause == RACER_FALL ? racer_speed(game) : 0.0f;
  game->crash_speed = racer_speed(game);
  if (!game_difficulty_free_play()) game->lives--;
  game->crash_length_ms = cause == RACER_FALL ? RACER_FALL_MS : RACER_CRASH_MS;
  game->crash_ms = game->crash_length_ms;
  game->crash_side = side;
  game->sliding = 0;
  game->pushed = 0;
  game->slip_ms = 0;
  game->tilt = 0;
  racer_release_shift_keys(game);
  enter_flame(game, RACER_FLAME_OFF);
  game->flame_pop = 0;
  game->rumble_ms = 0;
  if (game->lives > 0) return cause | RACER_LIFE_LOST;
  game->over = 1;
  return cause | RACER_LIFE_LOST | RACER_GAME_OVER;
}

static unsigned revive(struct racer_game *game) {
  const float cleared = CLEARED_TIME * closing_speed(game);
  for (int i = 0; i < RACER_ITEMS; i++) {
    struct racer_item *item = &game->items[i];
    if (item->kind != RACER_EMPTY && item->ahead < cleared) memset(item, 0, sizeof *item);
  }
  const float road_cleared = CLEARED_TIME * racer_cruise_speed(game);
  for (int i = 0; i < RACER_HAZARDS; i++) {
    struct racer_hazard *hazard = &game->hazards[i];
    if (hazard->kind && hazard->ahead < road_cleared) memset(hazard, 0, sizeof *hazard);
  }
  const float jump_cleared = JUMP_CLEARED_TIME * racer_cruise_speed(game);
  for (int i = 0; i < RACER_JUMPS; i++) {
    struct racer_jump *jump = &game->jumps[i];
    if (jump->ramps && jump->ahead < jump_cleared) memset(jump, 0, sizeof *jump);
  }
  game->air = 0;
  game->carried = 0;
  game->on_patch = 0;
  game->gear = RACER_START_GEAR;
  game->last_gear = RACER_START_GEAR;
  game->throttle = racer_gear_share(RACER_START_GEAR);
  racer_release_shift_keys(game);
  game->x = racer_lane_x(CENTRE_LANE);
  game->target = game->x;
  game->sliding = 0;
  game->offroad = 0;
  game->crash_side = 0;
  game->blink_ms = RACER_BLINK_MS;
  return RACER_BACK;
}

static void check_patch(struct racer_game *game) {
  game->on_patch = 0;
  for (int i = 0; i < RACER_HAZARDS && !game->air; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    if (hazard->kind != RACER_SAND && hazard->kind != RACER_ICE) continue;
    if (hazard->ahead > 0 || hazard->ahead + hazard->length < 0) continue;
    if (in_lane(game, hazard->lane, RACER_LANE_WIDTH / 2)) game->on_patch = hazard->kind;
  }
}

static int touching(const struct racer_game *game, float ahead, float x) {
  const int level = ahead <= RACER_HIT_AHEAD && ahead >= -RACER_HIT_BEHIND;
  return level && fabsf(x - game->x) < RACER_HIT_WIDTH;
}

static int in_lane(const struct racer_game *game, int lane, float half_width) {
  return fabsf(racer_lane_x(lane) - game->x) < half_width;
}

static int over_ramp(const struct racer_game *game, const struct racer_jump *jump) {
  return (jump->ramps & 1u << nearest_lane(game->x)) != 0;
}

static int fair_with(const struct racer_game *game, int skip, struct blocker added) {
  struct blocker list[MOST_BLOCKERS];
  const int count = gather_blockers(game, skip, list);
  list[count] = added;
  const int later = stage_at(game->travelled + added.to * racer_cruise_speed(game));
  const float window = fmaxf(racer_open_window(game->stage, game->land),
    racer_open_window(later, racer_land_of(later)));
  for (int i = 0; i <= count; i++) {
    if (i < count && !blockers_near(list[i], added, window)) continue;
    if (window_full(list, count + 1, i, window)) return 0;
  }
  return 1;
}

static int gather_blockers(const struct racer_game *game, int skip, struct blocker *list) {
  int count = 0;
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    if (i == skip || !racer_is_car(item)) continue;
    const float arrival = racer_arrival(game, item->ahead, 0);
    list[count++] = (struct blocker){arrival, arrival, racer_item_lanes(item)};
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    if (!hazard->kind) continue;
    list[count++] = (struct blocker){racer_arrival(game, hazard->ahead, 1),
      racer_arrival(game, hazard->ahead + hazard->length, 1), 1u << hazard->lane};
  }
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game->jumps[i];
    if (!jump->ramps || !jump->gap) continue;
    const float arrival = racer_arrival(game, jump->ahead, 1);
    list[count++] = (struct blocker){arrival, arrival, ALL_LANES & ~(unsigned)jump->ramps};
  }
  return count;
}

static int window_full(const struct blocker *list, int count, int centre, float window) {
  unsigned lanes = 0;
  for (int i = 0; i < count; i++) {
    if (blockers_near(list[centre], list[i], window)) lanes |= list[i].lanes;
  }
  return lanes == ALL_LANES;
}

static int blockers_near(struct blocker a, struct blocker b, float window) {
  return a.from - window < b.to && b.from - window < a.to;
}

static int jump_keeps_clear(const struct racer_game *game, unsigned lanes, float from, float to) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game->jumps[i];
    if (!jump->ramps) continue;
    const float ramp = racer_arrival(game, jump->ahead, 1);
    const float landing = racer_arrival(game, jump->ahead + jump->flight, 1) + RACER_LANDING_CLEAR;
    const float clear_from = ramp - RACER_RAMP_CLEAR - STAGE_GAIN_MARGIN;
    if ((lanes & jump->ramps) && from < landing && to > clear_from) return 0;
    if (jump->gap && from < landing && to > ramp - RACER_REACH_CLEAR) return 0;
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    if (!hazard->kind || !hazard->alone) continue;
    const float hazard_from = racer_arrival(game, hazard->ahead, 1) - HAZARD_ALONE;
    const float hazard_to = racer_arrival(game, hazard->ahead + hazard->length, 1) + HAZARD_ALONE;
    if (from < hazard_to && to > hazard_from) return 0;
  }
  return 1;
}

static int patch_keeps_clear(const struct racer_game *game, int lane, float arrival) {
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    if (!hazard->kind || racer_blocks(hazard) || hazard->lane != lane) continue;
    const float from = racer_arrival(game, hazard->ahead, 1) - OVERRUN_MARGIN;
    const float to = racer_arrival(game, hazard->ahead + hazard->length, 1) +
      racer_open_window(game->stage, game->land);
    if (arrival > from && arrival < to) return 0;
  }
  return 1;
}

static int cars_follow_patch(const struct racer_game *game, const struct racer_hazard *hazard) {
  if (racer_blocks(hazard)) return 0;
  const float from = racer_arrival(game, hazard->ahead, 1) - OVERRUN_MARGIN;
  const float to = racer_arrival(game, hazard->ahead + hazard->length, 1) +
    racer_open_window(game->stage, game->land);
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    if (!racer_is_car(item) || !(racer_item_lanes(item) & 1u << hazard->lane)) continue;
    const float arrival = racer_arrival(game, item->ahead, 0);
    if (arrival > from && arrival < to) return 1;
  }
  return 0;
}

static int quiet_at(float from, float to) {
  const float boundary = ceilf(from / LAND_METRES) * LAND_METRES;
  return to > boundary - RACER_QUIET_METRES && from <= boundary;
}

static int overruns(const struct racer_game *game, float car_ahead, float from, float to) {
  if (car_ahead > to + CAR_LENGTH) return 0;
  return racer_arrival(game, car_ahead, 0) > racer_arrival(game, from, 1) - OVERRUN_MARGIN;
}

static int fixed_overruns_car(const struct racer_game *game, int lane, float car_ahead) {
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    if (!hazard->kind || hazard->lane != lane) continue;
    if (overruns(game, car_ahead, hazard->ahead, hazard->ahead + hazard->length)) return 1;
  }
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *line = &game->items[i];
    if (line->kind != RACER_CHIP || !(racer_item_lanes(line) & 1u << lane)) continue;
    const float start = line_start(line, lane);
    const float end = line_end(line, lane);
    if (end >= start && overruns(game, car_ahead, start, end)) return 1;
  }
  return 0;
}

static int cars_overrun_by(const struct racer_game *game, int lane, float from, float to) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    if (!racer_is_car(item) || !(racer_item_lanes(item) & 1u << lane)) continue;
    if (item->ahead > -RACER_HIT_BEHIND && overruns(game, item->ahead, from, to)) return 1;
  }
  return 0;
}

static int lane_clear(const struct racer_game *game, int skip, int lane, float ahead, float gap) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    if (i == skip || !racer_is_car(item) || !(racer_item_lanes(item) & 1u << lane)) continue;
    if (fabsf(item->ahead - ahead) < gap) return 0;
  }
  return 1;
}

static float lane_room(const struct racer_game *game, int lane, int patches) {
  float room = INFINITY;
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    if (!racer_is_car(item) || !(racer_item_lanes(item) & 1u << lane)) continue;
    if (item->ahead < -RACER_HIT_BEHIND) continue;
    room = fminf(room, racer_arrival(game, item->ahead - RACER_HIT_AHEAD, 0));
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &game->hazards[i];
    if (!hazard->kind || hazard->lane != lane || (!patches && !racer_blocks(hazard))) continue;
    if (hazard->ahead + hazard->length < -RACER_HIT_BEHIND) continue;
    room = fminf(room, racer_arrival(game, fmaxf(hazard->ahead, 0.0f), 1));
  }
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &game->jumps[i];
    if (!jump->ramps || !jump->gap || jump->ahead < 0 || jump->ramps & 1u << lane) continue;
    room = fminf(room, racer_arrival(game, jump->ahead, 1));
  }
  return room;
}

static struct racer_item *free_item(struct racer_game *game) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    if (game->items[i].kind == RACER_EMPTY) return &game->items[i];
  }
  return NULL;
}

static struct racer_hazard *free_hazard(struct racer_game *game) {
  for (int i = 0; i < RACER_HAZARDS; i++) {
    if (!game->hazards[i].kind) return &game->hazards[i];
  }
  return NULL;
}

static struct racer_jump *free_jump(struct racer_game *game) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    if (!game->jumps[i].ramps && game->air != i + 1) return &game->jumps[i];
  }
  return NULL;
}

static void fill_item(struct racer_item *item, enum racer_kind kind, int lane, float ahead) {
  memset(item, 0, sizeof *item);
  item->ahead = ahead;
  item->x = racer_lane_x(lane);
  item->kind = (uint8_t)kind;
  item->lane = (uint8_t)lane;
  item->to_lane = (uint8_t)lane;
  item->count = 1;
  item->turn = 1;
}

static void fill_line(struct racer_item *item, int lane, int to_lane, int count, int turn,
  float spacing, float ahead) {
  fill_item(item, RACER_CHIP, lane, ahead);
  item->to_lane = (uint8_t)to_lane;
  item->count = (uint8_t)count;
  item->turn = (uint8_t)turn;
  item->spacing = spacing;
}

static void fill_hazard(struct racer_hazard *hazard, int kind, int lane, float ahead, float speed) {
  memset(hazard, 0, sizeof *hazard);
  hazard->ahead = ahead;
  hazard->length = hazard_length(kind, speed);
  hazard->kind = (uint8_t)kind;
  hazard->lane = (uint8_t)lane;
}

static float line_start(const struct racer_item *item, int lane) {
  if (lane == item->lane) return item->ahead;
  return item->turn < item->count ? racer_chip_ahead(item, item->turn) : INFINITY;
}

static float line_end(const struct racer_item *item, int lane) {
  if (lane == item->to_lane && item->turn < item->count) {
    return racer_chip_ahead(item, item->count - 1);
  }
  if (lane != item->lane) return -INFINITY;
  return racer_chip_ahead(item, (item->turn < item->count ? item->turn : item->count) - 1);
}

static int hazard_kind(struct racer_game *game) {
  static const uint8_t own[RACER_LANDS] = {RACER_NO_HAZARD, RACER_SAND, RACER_LOG,
    RACER_ROAD_WORKS, RACER_ICE};
  static const uint8_t guest[RACER_LANDS] = {RACER_LOG, RACER_ROAD_WORKS, RACER_ICE, RACER_SAND,
    RACER_LOG};
  const int kind = own[game->land];
  if (racer_tour_of(game->stage) < 3) return kind;
  return !kind || next_random(game) % 2 ? guest[game->land] : kind;
}

static float hazard_length(int kind, float speed) {
  if (kind == RACER_LOG) return LOG_METRES;
  if (kind == RACER_ROAD_WORKS) return WORKS_SECONDS * speed;
  return PATCH_SECONDS * speed;
}

static float hazard_interval(struct racer_game *game) {
  if (racer_tour_of(game->stage) == 1) return between(game, HAZARD_SOONEST, HAZARD_LATEST);
  return between(game, LATE_HAZARD_SOONEST, LATE_HAZARD_LATEST);
}

static int nearest_lane(float x) {
  const int lane = (int)lroundf(x / RACER_LANE_WIDTH) + CENTRE_LANE;
  return lane < 0 ? 0 : lane >= RACER_LANES ? RACER_LANES - 1 : lane;
}

static float closing_speed(const struct racer_game *game) {
  return racer_cruise_speed(game) - RACER_TRAFFIC_SPEED;
}

static float speed_at(float position) {
  const int stage = stage_at(position);
  const float boost = racer_land_of(stage) == RACER_DESERT ? RACER_DESERT_BOOST : 0.0f;
  return racer_stage_speed(stage) + boost;
}

static int stage_at(float position) {
  return 1 + (int)(position / RACER_STAGE_METRES);
}

static int capped_stage(int stage) {
  return stage < RACER_TOP_STAGE ? stage : RACER_TOP_STAGE;
}

static float smooth(float t) {
  return t * t * (3.0f - 2.0f * t);
}

static float between(struct racer_game *game, float low, float high) {
  const float share = (float)(next_random(game) % 1000) / 1000.0f;
  return low + (high - low) * share;
}

static uint32_t next_random(struct racer_game *game) {
  uint32_t value = game->seed;
  value ^= value << 13;
  value ^= value >> 17;
  value ^= value << 5;
  game->seed = value;
  return value;
}
