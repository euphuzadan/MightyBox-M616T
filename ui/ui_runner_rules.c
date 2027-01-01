#include <limits.h>
#include <math.h>
#include <string.h>
#include "ui_runner_rules.h"
#include "ui_game_difficulty.h"

#define STEP_MS 4
#define EASY_PACE 0.85f
#define HARD_PACE 1.1f
#define EASY_LIVES 5
#define FIRST_SPEED 8.0f
#define TOP_SPEED 16.0f
#define TOP_SPEED_METRES 800
#define SPACING_SECONDS 1.0f
#define TOP_SPACING_SECONDS 0.8f
#define JUMP_SECONDS (2.0f * RUNNER_JUMP_SPEED / RUNNER_GRAVITY)
#define DOUBLE_FLIGHT_SECONDS 1.05f
#define SPRING_SECONDS (2.0f * RUNNER_SPRING_SPEED / RUNNER_GRAVITY)
#define SPRING_EXTRA_SECONDS 0.4f
#define WIDEST_GAP_SHARE 0.55f
#define NARROWEST_GAP 64.0f
#define SHORT_GAP 96.0f
#define SHORTEST_BAR 120.0f
#define LONGEST_BAR 200.0f
#define SINGLE_LEAD_SECONDS 0.5f
#define DOUBLE_LEAD_SECONDS 0.46f
#define TALL_LEAD_SECONDS 0.65f
#define GAP_LEAD_SECONDS 0.34f
#define AIR_CLEARANCE 4.0f
#define LEAD_SLACK_SECONDS 0.02f
#define FLOOR_SECONDS 0.25f
#define TOP_FLOOR_SECONDS 0.2f
#define CUE_SLACK_SECONDS 0.04f
#define GROUND_MARGIN_SECONDS 0.1f
#define CLEARED_SECONDS 1.2f
#define CUE_ITEM_SECONDS 0.8f
#define LEDGE_REACH 24.0f
#define LEDGE_STAY_SECONDS 0.5f
#define LEDGE_STEP_SECONDS 0.2f
#define LEDGE_END_SLACK 20.0f
#define CHASM_SHARE 1.1f
#define WIDEST_CHASM 540.0f
#define ROPE_EDGE_SECONDS 0.36f
#define ROPE_MEET_SECONDS 0.5f
#define ROPE_CUE_SECONDS 0.1f
#define ROPE_REACH 30.0f
#define ROPE_BEAT (2.0f * RUNNER_ROPE_LENGTH * sinf(RUNNER_ROPE_SWING))
#define HIGH_ROPE_LENGTH 250.0f
#define SHORT_SWING 0.55f
#define PULL_IN_SPEED 400.0f
#define FORECAST_REACH 27.0f
#define FORECAST_STEPS 200
#define LINK_REACH 220.0f
#define LINK_SECONDS 0.2f
#define NEXT_LINK_REACH 90.0f
#define NEXT_LINK_SECONDS 0.22f
#define HIGH_LINK_REACH 60.0f
#define HIGH_LINK_SECONDS 0.375f
#define HIGH_MEET_SECONDS 0.57f
#define HIGH_AIR_JUMP_SECONDS 0.3f
#define WALKWAY_FROM_ANCHOR 40.0f
#define WALKWAY_LANDING 260.0f
#define WALKWAY_OVER_CHASM 120.0f
#define LAST_SWING 4
#define LEAP_SECONDS 0.38f
#define LEAP_TRAIL_CHIPS 4
#define LEAP_TRAIL_STEP 0.09f
#define MOST_LEAPS_IN_ROW 2
#define ROPE_LANDING_STEPS 7
#define NORMAL_ROPE_WEIGHT 1
#define HARD_ROPE_WEIGHT 2
#define NEVER INT_MAX
#define ROPE_HANG (RUNNER_GROUND_Y - RUNNER_ROPE_TOP)
#define PI 3.14159265f
#define CHIP_INSET 3.0f
#define FALL_DEPTH 36.0f
#define COURSE_AHEAD 160.0f
#define BEHIND_FIELD -80.0f
#define CUE_BEHIND 200.0f
#define PICKUP_UNDER_BAR 8.0f
#define TRAIL_SPACING 60.0f
#define TRAIL_LOWEST 40.0f
#define TRAIL_SHARE 60
#define FIRST_SHIELD_METRES 250
#define SHIELD_METRES 300
#define LAST_PLAIN_ZONE 4
#define FASTEST_ZONE 12
#define ZONE_SPEED_STEP 0.25f
#define ZONE_FLOOR_STEP 0.005f
#define LOWEST_FLOOR_SECONDS 0.15f
#define BEAM_LIGHT_PERCENT 20
#define BEAM_DROP_PERCENT 15
#define BEAM_LAND_PERCENT 60
#define ZONE_REST_STEP 0.05f
#define SHORTEST_REST_SECONDS 0.5f
#define ZONE_JOIN_STEP 10
#define ZONE_PLAIN_SECONDS 2.0f
#define ZONE_TRAIL_CHIPS 6
#define ZONE_TRAIL_FROM 160.0f
#define FIRST_THEME_ZONE 5
#define ZONE_ONE_PICKUPS 12
#define DECK_SHORTEST_SECONDS 1.2f
#define DECK_LONGEST_SECONDS 2.0f
#define DECK_FEWEST_CHIPS 8
#define DECK_MOST_CHIPS 10
#define DECK_BUSY_ZONE 5
#define PAD_SECONDS 0.35f
#define PAD_FROM_SECONDS 0.38f
#define DECK_FROM_PAD 0.5f
#define AIR_CUE_SECONDS 0.27f
#define AIR_LANDING_STEPS 9
#define FLYER_STILL_SECONDS 0.3f
#define FLYER_WAVE 45.0f
#define FLYER_WAVE_LENGTH 420.0f
#define FLYER_RIPPLE 15.0f
#define FLYER_RIPPLE_LENGTH 170.0f
#define FLYER_LOW_MIDDLE 50.0f
#define FLYER_HIGH_MIDDLE 57.0f
#define FLYER_DIVE_MIDDLE 145.0f
#define FLYER_INSET 4.0f
#define SWOOP_CRUISE 300.0f
#define SWOOP_REACH 560.0f
#define ARC_MIDDLE 120.0f
#define ARC_SWING 120.0f
#define ARC_LENGTH 1200.0f
#define ARC_LOW_TURN 0.3f
#define ARC_HIGH_EARLIEST 1.75f
#define ARC_HIGH_LATEST 2.65f
#define BOUNCE_EARLIEST 0.67f
#define BOUNCE_LATEST 0.6f
#define BOUNCE_SECONDS 0.67f
#define BOUNCE_TOP_REACH 14.0f
#define PORTAL_LEAD 0.5f
#define DOWN_PORTAL_EARLIEST 0.36f
#define DOWN_PORTAL_LATEST 0.2f
#define DOWN_PORTAL_REST 0.5f
#define DOWN_PORTAL_FROM_END 0.15f
#define PORTAL_DECK_BEFORE 20.0f
#define AIR_TRAIL_DELAY 0.1f
#define AIR_TRAIL_FIRST 0.12f
#define AIR_TRAIL_STEP 0.12f
#define THEME_WEIGHT 3
#define FIRST_DENSE_ZONE 3
#define DENSE_WEIGHT_MOST 6
#define DENSE_WEIGHT_STEP 1
#define BAIT_FROM_METRES 400
#define BAIT_CALM_METRES 1000
#define BAIT_FIRST_SHARE 25
#define BAIT_SHARE_STEP 5
#define BAIT_MOST_SHARE 50
#define BAIT_BAR_SHARE 0.4f
#define BAIT_FRONT_SECONDS 0.22f
#define BAIT_PRESS_SECONDS 0.08f
#define BAIT_AIR_EARLIEST 0.22f
#define BAIT_AIR_LATEST 0.44f
#define BAIT_AIR_PLAN 0.34f
#define BAIT_LEAST_CHIPS 3
#define BAIT_MOST_CHIPS 5
#define BAIT_LANDING_STEPS 8
#define HIT_INSET ((RUNNER_SIZE - RUNNER_HIT_SIZE) / 2)
#define RUNNER_CENTRE (RUNNER_X + RUNNER_SIZE / 2)
#define LIFT ((RUNNER_SIZE - RUNNER_PICKUP_SIZE) / 2)

enum item {
  ITEM_STACK,
  ITEM_STACK_TWO,
  ITEM_TALL,
  ITEM_SHORT_GAP,
  ITEM_GAP,
  ITEM_BAR,
  ITEM_LEDGE,
  ITEM_LEDGE_STACK,
  ITEM_STAIR,
  ITEM_SPRING,
  ITEM_SPRING_TALL,
  ITEM_SPRING_HIGH,
  ITEM_SPRING_CHASM,
  ITEM_ROPE,
  ITEM_ROPE_HIGH,
  ITEM_CHAIN,
  ITEM_CHAIN_STEP,
  ITEM_DECK_STAIR,
  ITEM_ROPE_PAD,
  ITEM_LOW_FLYER,
  ITEM_HIGH_FLYER,
  ITEM_DIVER,
  ITEM_UP_PORTAL,
  ITEM_DECK_DOWN,
  ITEM_PORTAL_CHASM,
  ITEM_SWOOPER,
  ITEM_ARC_LOW,
  ITEM_ARC_HIGH,
  ITEM_HIGH_ROPE,
  ITEM_HIGH_ROPE_LEDGE,
  ITEM_HIGH_ROPE_CHASM,
  ITEM_ROPE_PAIR,
  ITEM_ROPE_PAIR_CHASM,
  ITEM_ROPE_TRIPLE,
  ITEM_ROPE_MIX,
  ITEM_LEAP,
  ITEM_LEAP_CHASM,
  ITEM_LEAP_THEN_NEXT,
};

enum lesson {
  LESSON_SPRING = 1 << 0,
  LESSON_LEDGE = 1 << 1,
  LESSON_ROPE = 1 << 2,
  LESSON_CHAIN = 1 << 3,
  LESSON_DECK = 1 << 4,
  LESSON_ROPE_PAD = 1 << 5,
  LESSON_LOW_FLYER = 1 << 6,
  LESSON_HIGH_FLYER = 1 << 7,
  LESSON_BOUNCE = 1 << 8,
  LESSON_UP_PORTAL = 1 << 9,
  LESSON_DOWN_PORTAL = 1 << 10,
  LESSON_SWOOPER = 1 << 11,
  LESSON_ARC_LOW = 1 << 12,
  LESSON_ARC_HIGH = 1 << 13,
  LESSON_HIGH_ROPE = 1 << 14,
  LESSON_LINKED_ROPES = 1 << 15,
  LESSON_LEAP = 1 << 16,
};

enum family {
  FAMILY_NONE, FAMILY_HIGH, FAMILY_FLYERS, FAMILY_ISLANDS, FAMILY_PORTALS, FAMILY_PLAIN
};

struct phrase {
  int from_metres;
  int lesson;
  int count;
  uint8_t items[4];
};

struct rope_start {
  int easy;
  int hard;
};

struct span {
  float left;
  float right;
};

struct arc {
  float x;
  float height;
  float rise;
};

struct flight {
  float x;
  float height;
  float rise;
  float across;
};

struct placing {
  float speed;
  float window;
  int metres;
  int trail;
};

static const struct phrase phrases[] = {
  {0, 0, 1, {ITEM_STACK}},
  {0, 0, 1, {ITEM_SHORT_GAP}},
  {100, LESSON_SPRING, 1, {ITEM_SPRING}},
  {130, LESSON_LEDGE, 1, {ITEM_LEDGE}},
  {150, 0, 1, {ITEM_STACK_TWO}},
  {150, 0, 1, {ITEM_GAP}},
  {150, 0, 1, {ITEM_BAR}},
  {150, 0, 1, {ITEM_LEDGE_STACK}},
  {150, 0, 2, {ITEM_STACK, ITEM_GAP}},
  {250, LESSON_ROPE, 1, {ITEM_ROPE}},
  {250, 0, 2, {ITEM_STACK, ITEM_STACK}},
  {250, 0, 2, {ITEM_BAR, ITEM_GAP}},
  {250, 0, 3, {ITEM_STACK, ITEM_STACK_TWO, ITEM_GAP}},
  {400, 0, 1, {ITEM_TALL}},
  {400, 0, 2, {ITEM_GAP, ITEM_TALL}},
  {400, 0, 1, {ITEM_STAIR}},
  {400, 0, 1, {ITEM_SPRING_HIGH}},
  {400, 0, 1, {ITEM_SPRING_TALL}},
  {400, 0, 3, {ITEM_STACK_TWO, ITEM_BAR, ITEM_STACK}},
  {600, LESSON_CHAIN, 1, {ITEM_CHAIN}},
  {600, 0, 1, {ITEM_CHAIN_STEP}},
  {600, 0, 1, {ITEM_ROPE_HIGH}},
  {600, 0, 1, {ITEM_SPRING_CHASM}},
  {600, 0, 3, {ITEM_STACK, ITEM_STACK_TWO, ITEM_TALL}},
  {600, 0, 4, {ITEM_GAP, ITEM_STACK_TWO, ITEM_GAP, ITEM_STACK}},
  {1500, LESSON_DECK, 1, {ITEM_DECK_STAIR}},
  {2000, LESSON_ROPE_PAD, 1, {ITEM_ROPE_PAD}},
  {1000, LESSON_LOW_FLYER, 1, {ITEM_LOW_FLYER}},
  {1200, LESSON_HIGH_FLYER, 1, {ITEM_HIGH_FLYER}},
  {2500, LESSON_BOUNCE, 1, {ITEM_LOW_FLYER}},
  {2800, LESSON_SWOOPER, 1, {ITEM_SWOOPER}},
  {3000, LESSON_UP_PORTAL, 1, {ITEM_UP_PORTAL}},
  {3500, LESSON_DOWN_PORTAL, 1, {ITEM_DECK_DOWN}},
  {4000, LESSON_ARC_LOW, 1, {ITEM_ARC_LOW}},
  {4200, LESSON_ARC_HIGH, 1, {ITEM_ARC_HIGH}},
  {1500, 0, 2, {ITEM_STACK, ITEM_LOW_FLYER}},
  {2000, 0, 2, {ITEM_HIGH_FLYER, ITEM_GAP}},
  {4000, 0, 2, {ITEM_LOW_FLYER, ITEM_STACK_TWO}},
  {5000, 0, 1, {ITEM_PORTAL_CHASM}},
  {5000, 0, 2, {ITEM_SHORT_GAP, ITEM_LOW_FLYER}},
  {6000, 0, 1, {ITEM_DIVER}},
  {6000, 0, 2, {ITEM_LOW_FLYER, ITEM_HIGH_FLYER}},
  {6000, 0, 2, {ITEM_DIVER, ITEM_LOW_FLYER}},
  {4500, 0, 2, {ITEM_STACK, ITEM_SWOOPER}},
  {5500, 0, 2, {ITEM_ARC_LOW, ITEM_STACK}},
  {5500, 0, 2, {ITEM_GAP, ITEM_ARC_HIGH}},
  {7000, 0, 2, {ITEM_SWOOPER, ITEM_HIGH_FLYER}},
  {8000, 0, 2, {ITEM_ARC_HIGH, ITEM_LOW_FLYER}},
  {8000, 0, 2, {ITEM_LOW_FLYER, ITEM_ARC_LOW}},
  {900, LESSON_HIGH_ROPE, 1, {ITEM_HIGH_ROPE}},
  {1400, LESSON_LINKED_ROPES, 1, {ITEM_ROPE_PAIR}},
  {1700, 0, 1, {ITEM_HIGH_ROPE_LEDGE}},
  {2100, 0, 1, {ITEM_HIGH_ROPE_CHASM}},
  {1900, 0, 1, {ITEM_ROPE_PAIR_CHASM}},
  {2800, 0, 1, {ITEM_ROPE_TRIPLE}},
  {3400, 0, 1, {ITEM_ROPE_MIX}},
  {1800, LESSON_LEAP, 1, {ITEM_LEAP}},
  {2300, 0, 1, {ITEM_LEAP_CHASM}},
  {3100, 0, 1, {ITEM_LEAP_THEN_NEXT}},
};

static const struct rope_start rope_starts[] = {
  [ITEM_HIGH_ROPE - ITEM_HIGH_ROPE] = {2200, 650},
  [ITEM_HIGH_ROPE_LEDGE - ITEM_HIGH_ROPE] = {3800, 1100},
  [ITEM_HIGH_ROPE_CHASM - ITEM_HIGH_ROPE] = {NEVER, 1400},
  [ITEM_ROPE_PAIR - ITEM_HIGH_ROPE] = {3200, 900},
  [ITEM_ROPE_PAIR_CHASM - ITEM_HIGH_ROPE] = {NEVER, 1300},
  [ITEM_ROPE_TRIPLE - ITEM_HIGH_ROPE] = {NEVER, 1900},
  [ITEM_ROPE_MIX - ITEM_HIGH_ROPE] = {NEVER, 2500},
  [ITEM_LEAP - ITEM_HIGH_ROPE] = {3600, 1100},
  [ITEM_LEAP_CHASM - ITEM_HIGH_ROPE] = {NEVER, 1600},
  [ITEM_LEAP_THEN_NEXT - ITEM_HIGH_ROPE] = {NEVER, 2200},
};

#define PHRASE_COUNT ((int)(sizeof phrases / sizeof phrases[0]))

static void add_first_hazard(struct runner_game *game);
static void extend_course(struct runner_game *game);
static int add_item(struct runner_game *game);
static void choose_phrase(struct runner_game *game, int metres);
static int phrase_fits(const struct runner_game *game, int index, int metres);
static int phrase_from(int index);
static int item_known(const struct runner_game *game, int item);
static int leap_rests(const struct runner_game *game, int item);
static int rope_item(int item);
static int leap_item(int item);
static int item_fits(const struct runner_game *game, int item);
static void place_item(struct runner_game *game, int item, struct placing at);
static void finish_phrase(struct runner_game *game, int metres, float speed);
static void count_leaps(struct runner_game *game);
static void take_forced_phrase(struct runner_game *game);
static void start_zone(struct runner_game *game, int zone, float speed);
static int pick_theme(struct runner_game *game, int zone);
static int phrase_weight(const struct runner_game *game, int index, int metres);
static int phrase_all_presses(int index);
static int phrase_family(int index);
static int item_family(int item);
static int longest_run(int metres);
static int next_shield_at(const struct runner_game *game, int metres);
static void add_stack(struct runner_game *game, struct placing at, int height, float x);
static void add_gap(struct runner_game *game, struct placing at, float width);
static void add_bar(struct runner_game *game, struct placing at);
static int baited(struct runner_game *game, int metres);
static int bait_share(int metres);
static void add_bait(struct runner_game *game, struct placing at);
static void add_bait_chips(struct runner_game *game, float takeoff, float bar_x, float width,
  float speed);
static float bait_height(float seconds);
static float bait_landing_seconds(void);
static void add_ledge(struct runner_game *game, struct placing at);
static void add_ledge_stack(struct runner_game *game, struct placing at);
static void add_stair(struct runner_game *game, struct placing at, int over_chasm);
static void add_spring(struct runner_game *game, struct placing at, int item);
static void add_rope(struct runner_game *game, struct placing at, int high);
static struct runner_rope *hang_rope(struct runner_game *game, int slot, float meets,
  enum runner_rope_kind kind);
static void add_high_rope(struct runner_game *game, struct placing at, int item);
static void add_walkway(struct runner_game *game, struct placing at, float x);
static void add_high_ledge(struct runner_game *game, struct placing at, float opens, float end);
static void add_double_jump_trail(struct runner_game *game, float takeoff, float speed);
static void add_linked_ropes(struct runner_game *game, struct placing at, int item);
static void close_linked_ropes(struct runner_game *game, const struct runner_rope *last,
  float opens, float speed);
static void add_leap_ropes(struct runner_game *game, struct placing at, int item);
static void add_rope_after_leap(struct runner_game *game, struct runner_rope *second, float opens,
  float speed);
static void add_walkway_after_leap(struct runner_game *game, struct placing at,
  const struct runner_rope *second, float opens);
static void add_leap_trail(struct runner_game *game, struct flight leave);
static float next_meets(const struct runner_rope *rope, float speed);
static void add_link_trail(struct runner_game *game, const struct runner_rope *rope, float to,
  float speed);
static void add_chain(struct runner_game *game, struct placing at);
static void add_deck_stair(struct runner_game *game, struct placing at, int down);
static void add_flyer(struct runner_game *game, struct placing at, int kind, float phase);
static void add_up_portal(struct runner_game *game, struct placing at, int over_chasm);
static void add_down_portal(struct runner_game *game, float end, float speed);
static void push_flyer(struct runner_game *game, float x, int kind, float phase);
static int flyers_shown(const struct runner_game *game);
static int flyer_item(int item);
static int low_flyer_item(int item);
static float weaving_height(const struct runner_game *game, const struct runner_flyer *flyer,
  float ahead);
static float swoop_height(float ahead);
static float arc_height(const struct runner_flyer *flyer, float ahead);
static unsigned pass_portal(struct runner_game *game);
static unsigned meet_flyers(struct runner_game *game);
static void add_rope_pad(struct runner_game *game, struct placing at);
static void add_deck(struct runner_game *game, struct placing at, float x, float landing,
  float busy_from, int down);
static float air_jump_landing(struct flight leave);
static void add_busy_ground(struct runner_game *game, struct placing at, float from, float to);
static void add_deck_chips(struct runner_game *game, float level, float from, float to,
  int shield_metres);
static void add_air_trail(struct runner_game *game, struct flight leave);
static void add_air_jump_chip(struct runner_game *game, struct flight leave, float after);
static int item_platforms(int item);
static float item_start(const struct runner_game *game, float before);
static void close_item(struct runner_game *game, float end, float after, float speed);
static void push_hazard(struct runner_game *game, struct runner_hazard hazard);
static void push_platform(struct runner_game *game, float x, float width, float height);
static void push_cue(struct runner_game *game, struct runner_cue cue);
static void add_ledge_end_cue(struct runner_game *game, float end, float level, float speed);
static void add_arc(struct runner_game *game, struct arc arc, float speed, int shield_metres);
static void add_ledge_trail(struct runner_game *game, float x, float width, float level,
  int shield_metres);
static void add_rope_trail(struct runner_game *game, const struct runner_rope *rope);
static struct runner_pickup *add_pickup(struct runner_game *game, float x, float y, int kind);
static int shield_due(const struct runner_game *game, int metres);
static int upper_shield_due(const struct runner_game *game, int metres);
static float rope_landing(const struct runner_rope *rope, float phase, float speed);
static float shortest_rope_landing(const struct runner_rope *rope, float speed);
static struct flight rope_flight(const struct runner_rope *rope, float phase, float speed);
static float rope_swing(const struct runner_rope *rope);
static float rope_span(const struct runner_rope *rope);
static int rope_shown(const struct runner_game *game);
static struct runner_rope *held_rope(struct runner_game *game);
static int rope_ready(const struct runner_rope *rope);
static int rope_press_due(const struct runner_game *game, int needed);
static int flies_to_rope(const struct runner_game *game);
static const struct runner_rope *high_rope_ahead(const struct runner_game *game);
static int flight_meets_rope(const struct runner_game *game, struct flight flight, float reach);
static void place_free_rope(struct runner_rope *rope);
static int rope_within(const struct runner_rope *rope, float height, float reach);
static unsigned advance_step(struct runner_game *game, int ms);
static void count_down(int *timer, int ms);
static unsigned count_beam(int *timer, int ms, int duration_ms);
static unsigned count_start_beam(struct runner_game *game, int ms);
static int beam_landing_ms(int duration_ms);
static int crossed(int was, int now, int mark);
static unsigned advance_respawn(struct runner_game *game, int ms);
static void clear_landing(struct runner_game *game);
static float course_speed(const struct runner_game *game);
static void scroll(struct runner_game *game, float distance);
static unsigned count_score(struct runner_game *game, unsigned events);
static void drop_passed(struct runner_game *game);
static unsigned move_runner(struct runner_game *game, float seconds);
static int standing(const struct runner_game *game);
static float ledge_crossed(const struct runner_game *game, float was);
static unsigned land(struct runner_game *game, float level);
static unsigned bounce(struct runner_game *game);
static int spring_under(const struct runner_game *game);
static unsigned take_off(struct runner_game *game, float speed);
static int lands_soon(const struct runner_game *game);
static int surface_under(const struct runner_game *game, float level, float ahead);
static int ground_under(const struct runner_game *game, float ahead);
static unsigned swing(struct runner_game *game, struct runner_rope *rope, float seconds);
static void sway_ropes(struct runner_game *game, float seconds);
static unsigned catch_rope(struct runner_game *game);
static unsigned hold_rope(struct runner_game *game, struct runner_rope *rope, float phase);
static unsigned press_on_rope(struct runner_game *game, struct runner_rope *rope);
static int may_let_go(const struct runner_game *game, const struct runner_rope *rope);
static unsigned let_go(struct runner_game *game, struct runner_rope *rope);
static float rope_angle(const struct runner_rope *rope, float phase);
static float rope_turn_rate(const struct runner_rope *rope, float phase, float speed);
static unsigned collide(struct runner_game *game);
static int hits(const struct runner_game *game, const struct runner_hazard *hazard);
static unsigned collect(struct runner_game *game);
static unsigned finish_deck(struct runner_game *game, int slot);
static unsigned count_metres(struct runner_game *game);
static unsigned lose_life(struct runner_game *game, unsigned cause);
static void revive(struct runner_game *game);
static float item_reach(const struct runner_game *game, struct span cleared);
static struct span rope_reach(const struct runner_rope *rope);
static const struct runner_cue *cue_due(const struct runner_game *game, int extra);
static const struct runner_cue *bait_cue_due(const struct runner_game *game);
static int bait_cue(const struct runner_cue *cue);
static void use_cue(struct runner_game *game, const struct runner_cue *cue);
static int air_jump_due(const struct runner_game *game);
static float air_height(const struct runner_game *game, float seconds);
static const struct runner_hazard *next_hazard(const struct runner_game *game);
static float hazard_centre(const struct runner_hazard *hazard);
static float stack_lead(int height);
static float stack_flight(int height);
static float climb_seconds(float rise, float climb);
static float rest_seconds(int metres);
static float spacing_seconds(int metres);
static int join_share(int metres);
static int metres_at(const struct runner_game *game, float x);
static int widest_gap(float speed);
static float chasm_width(float speed);
static int overlaps(struct span one, struct span other);
static float between(struct runner_game *game, float low, float high);
static uint32_t next_random(struct runner_game *game);
static int paced_ms(struct runner_game *game, int elapsed_ms);

void runner_start(struct runner_game *game, uint32_t seed) {
  memset(game, 0, sizeof *game);
  game->seed = seed ? seed : 1;
  game->grounded = 1;
  game->lives = runner_start_lives();
  game->next_milestone = RUNNER_MILESTONE_METRES;
  game->next_bonus = RUNNER_BONUS_LIFE_METRES;
  game->next_shield = FIRST_SHIELD_METRES;
  game->zone = 1;
  game->course_zone = 1;
  game->zone_post = BEHIND_FIELD;
  game->phrase = -1;
  game->last_phrase = -1;
  add_first_hazard(game);
  extend_course(game);
}

void runner_start_phrases(struct runner_game *game, uint32_t seed, int metres, int first,
  int second) {
  runner_start(game, seed);
  game->running = 1;
  game->metres = metres;
  game->zone = runner_zone_at(metres);
  game->course_zone = game->zone;
  game->next_milestone = metres + RUNNER_MILESTONE_METRES;
  game->next_bonus = metres * 2;
  game->next_shield = metres * 2;
  game->lessons = -1;
  game->hazard_count = 0;
  game->platform_count = 0;
  game->cue_count = 0;
  memset(game->pickups, 0, sizeof game->pickups);
  memset(game->ropes, 0, sizeof game->ropes);
  game->course_end = RUNNER_WIDTH;
  game->clear_from = RUNNER_WIDTH;
  game->item_end = RUNNER_WIDTH;
  game->phrase = -1;
  game->forced[0] = first;
  game->forced[1] = second;
  game->forced_count = 2;
  extend_course(game);
}

int runner_phrase_count(void) {
  return PHRASE_COUNT;
}

void runner_beam_in(struct runner_game *game) {
  if (game->running || game->over) return;
  game->beam_ms = RUNNER_START_MS;
}

struct runner_beam runner_beam(const struct runner_game *game) {
  if (!game->running && game->beam_ms > 0) {
    return runner_beam_at(RUNNER_START_MS - game->beam_ms, RUNNER_BEAM_MS);
  }
  const int respawning = !game->over && game->respawn_ms > 0 &&
    game->respawn_ms <= RUNNER_RESPAWN_BEAM_MS;
  if (!respawning) return (struct runner_beam){0};
  return runner_beam_at(RUNNER_RESPAWN_BEAM_MS - game->respawn_ms, RUNNER_RESPAWN_BEAM_MS);
}

struct runner_beam runner_beam_at(int age_ms, int duration_ms) {
  struct runner_beam beam = {0};
  if (age_ms < 0 || age_ms >= duration_ms) return beam;
  const int light_ms = duration_ms * BEAM_LIGHT_PERCENT / 100;
  const int drop_ms = duration_ms * BEAM_DROP_PERCENT / 100;
  const int land_ms = beam_landing_ms(duration_ms);
  beam.shown = 1;
  beam.hero_shown = age_ms >= drop_ms;
  beam.landed = age_ms >= land_ms;
  if (age_ms < light_ms) beam.light = (float)age_ms / (float)light_ms;
  else if (beam.landed) beam.light = (float)(duration_ms - age_ms) / (float)(duration_ms - land_ms);
  else beam.light = 1.0f;
  if (beam.landed) return beam;
  const float fall = beam.hero_shown ? (float)(age_ms - drop_ms) / (float)(land_ms - drop_ms) : 0;
  beam.drop = RUNNER_BEAM_DROP * (1.0f - fall * fall);
  return beam;
}

unsigned runner_press(struct runner_game *game) {
  if (game->over || game->respawn_ms > 0) return 0;
  if (!game->running) {
    if (game->beam_ms > 0 && RUNNER_START_MS - game->beam_ms < RUNNER_BEAM_SKIP_MS) return 0;
    game->beam_ms = 0;
    game->running = 1;
    return 0;
  }
  struct runner_rope *held = held_rope(game);
  if (held) return press_on_rope(game, held);
  use_cue(game, cue_due(game, 0));
  use_cue(game, cue_due(game, 1));
  use_cue(game, bait_cue_due(game));
  if (game->grounded || game->coyote_ms > 0) {
    if (game->grounded && spring_under(game)) return 0;
    return take_off(game, RUNNER_JUMP_SPEED);
  }
  const int reaches_rope = rope_press_due(game, 0) || rope_press_due(game, 1);
  if (lands_soon(game) && !reaches_rope) {
    game->buffer_ms = RUNNER_BUFFER_MS;
    return 0;
  }
  if (game->air_jumped || flies_to_rope(game)) return 0;
  return take_off(game, RUNNER_AIR_JUMP_SPEED);
}

unsigned runner_advance(struct runner_game *game, int elapsed_ms) {
  unsigned events = 0;
  if (!game->running && game->beam_ms > 0) {
    const int spent = elapsed_ms < game->beam_ms ? elapsed_ms : game->beam_ms;
    events |= count_start_beam(game, spent);
    if (game->beam_ms) return events;
    game->running = 1;
    elapsed_ms -= spent;
  }
  const int game_ms = paced_ms(game, elapsed_ms);
  for (int spent = 0; spent < game_ms; spent += STEP_MS) {
    if (!game->running || game->over) break;
    const int step = game_ms - spent < STEP_MS ? game_ms - spent : STEP_MS;
    events |= advance_step(game, step);
  }
  return events;
}

static int paced_ms(struct runner_game *game, int elapsed_ms) {
  if (game_difficulty() == GAME_DIFFICULTY_NORMAL) return elapsed_ms;
  game->pace_part += (float)elapsed_ms * game_difficulty_pick(EASY_PACE, 1.0f, HARD_PACE);
  const int whole = (int)game->pace_part;
  game->pace_part -= (float)whole;
  return whole;
}

float runner_speed(const struct runner_game *game) {
  return runner_speed_at(game->metres);
}

int runner_score_full(const struct runner_game *game) {
  return game->score >= RUNNER_TOP_SCORE;
}

float runner_speed_at(int metres) {
  const int capped = metres < TOP_SPEED_METRES ? metres : TOP_SPEED_METRES;
  const int zone = runner_zone_at(metres);
  const int faster = zone < FASTEST_ZONE ? zone : FASTEST_ZONE;
  const int steps = faster > LAST_PLAIN_ZONE && !game_difficulty_free_play()
    ? faster - LAST_PLAIN_ZONE : 0;
  const float zone_gain = ZONE_SPEED_STEP * (float)steps;
  const float metres_per_second = FIRST_SPEED +
    (TOP_SPEED - FIRST_SPEED) * (float)capped / TOP_SPEED_METRES + zone_gain;
  return metres_per_second * RUNNER_UNITS_PER_METRE;
}

int runner_start_lives(void) {
  return game_difficulty_easy() ? EASY_LIVES : RUNNER_START_LIVES;
}

int runner_press_due(const struct runner_game *game) {
  if (!game->running || game->over || game->respawn_ms > 0) return 0;
  if (rope_press_due(game, 1)) return 1;
  if (runner_rope_held(game)) return 0;
  return air_jump_due(game) || cue_due(game, 0) != NULL;
}

int runner_extra_due(const struct runner_game *game) {
  if (!game->running || game->over || game->respawn_ms > 0) return 0;
  if (rope_press_due(game, 0)) return 1;
  return !runner_rope_held(game) && cue_due(game, 1) != NULL;
}

int runner_bait_due(const struct runner_game *game) {
  if (!game->running || game->over || game->respawn_ms > 0 || runner_rope_held(game)) return 0;
  return bait_cue_due(game) != NULL;
}

float runner_press_floor(int metres) {
  if (metres < TOP_SPEED_METRES) return FLOOR_SECONDS;
  const int zone = runner_zone_at(metres);
  if (zone <= LAST_PLAIN_ZONE) return TOP_FLOOR_SECONDS;
  const float shorter = ZONE_FLOOR_STEP * (float)(zone - LAST_PLAIN_ZONE);
  return fmaxf(LOWEST_FLOOR_SECONDS, TOP_FLOOR_SECONDS - shorter);
}

int runner_zone_at(int metres) {
  return metres / RUNNER_ZONE_METRES + 1;
}

float runner_best_flag_x(const struct runner_game *game) {
  const float ahead = (float)(game->best_metres - game->metres) * RUNNER_UNITS_PER_METRE;
  return RUNNER_CENTRE + ahead - game->metre_part;
}

float runner_flyer_height(const struct runner_game *game, const struct runner_flyer *flyer) {
  const float ahead = flyer->x + RUNNER_FLYER_SIZE / 2 - RUNNER_CENTRE;
  if (flyer->kind == RUNNER_SWOOPER) return swoop_height(ahead);
  if (flyer->kind == RUNNER_ARC_FLYER) return arc_height(flyer, ahead);
  return weaving_height(game, flyer, ahead);
}

int runner_flyer_passes_over(const struct runner_flyer *flyer) {
  if (flyer->kind == RUNNER_ARC_FLYER) return cosf(flyer->phase) < 0;
  return flyer->kind == RUNNER_HIGH_FLYER;
}

static float weaving_height(const struct runner_game *game, const struct runner_flyer *flyer,
  float ahead) {
  const float speed = runner_speed(game);
  const float still = FLYER_STILL_SECONDS * speed;
  const float share = fminf(1, fmaxf(0, (ahead - still) / (RUNNER_WIDTH - RUNNER_CENTRE - still)));
  const float weave = FLYER_WAVE * sinf(2 * PI * ahead / FLYER_WAVE_LENGTH) +
    FLYER_RIPPLE * sinf(2 * PI * ahead / FLYER_RIPPLE_LENGTH);
  const int high = flyer->kind == RUNNER_HIGH_FLYER;
  const float settled = high ? RUNNER_BAR_LOW : 0;
  const float middle = high ? FLYER_HIGH_MIDDLE
    : flyer->kind == RUNNER_DIVER ? FLYER_DIVE_MIDDLE : FLYER_LOW_MIDDLE;
  return fmaxf(0, settled + share * share * (middle + weave));
}

const struct runner_rope *runner_rope_held(const struct runner_game *game) {
  for (int i = 0; i < RUNNER_ROPES; i++) {
    if (game->ropes[i].held) return &game->ropes[i];
  }
  return NULL;
}

const struct runner_rope *runner_rope_near(const struct runner_game *game) {
  const struct runner_rope *held = runner_rope_held(game);
  if (held) return held;
  for (int i = 0; i < RUNNER_ROPES; i++) {
    const struct runner_rope *rope = &game->ropes[i];
    if (rope->shown && fabsf(rope->x - RUNNER_X) <= RUNNER_ROPE_LENGTH) return rope;
  }
  return NULL;
}

int runner_rope_swings_on(const struct runner_rope *rope) {
  return rope->linked && !rope->leap && !game_difficulty_easy();
}

struct runner_rope runner_rope_hung(float meets, enum runner_rope_kind kind) {
  struct runner_rope rope = {.back = meets, .shown = 1, .kind = (uint8_t)kind};
  rope.angle = -rope_swing(&rope);
  rope.x = meets + rope_span(&rope) / 2;
  place_free_rope(&rope);
  return rope;
}

float runner_rope_length(const struct runner_rope *rope) {
  return rope->kind == RUNNER_HIGH_ROPE ? HIGH_ROPE_LENGTH : RUNNER_ROPE_LENGTH;
}

float runner_rope_end_x(const struct runner_rope *rope) {
  return rope->x + sinf(rope->angle) * runner_rope_length(rope);
}

float runner_rope_end_height(const struct runner_rope *rope) {
  return ROPE_HANG - cosf(rope->angle) * runner_rope_length(rope);
}

static float rope_swing(const struct runner_rope *rope) {
  return rope->kind == RUNNER_ROPE ? RUNNER_ROPE_SWING : SHORT_SWING;
}

static float rope_span(const struct runner_rope *rope) {
  return 2.0f * runner_rope_length(rope) * sinf(rope_swing(rope));
}

static int rope_shown(const struct runner_game *game) {
  for (int i = 0; i < RUNNER_ROPES; i++) {
    if (game->ropes[i].shown) return 1;
  }
  return 0;
}

static struct runner_rope *held_rope(struct runner_game *game) {
  for (int i = 0; i < RUNNER_ROPES; i++) {
    if (game->ropes[i].held) return &game->ropes[i];
  }
  return NULL;
}

static int rope_ready(const struct runner_rope *rope) {
  return rope->phase >= RUNNER_ROPE_HOLD && rope->phase <= RUNNER_ROPE_LATEST;
}

static int rope_press_due(const struct runner_game *game, int needed) {
  const struct runner_rope *held = runner_rope_held(game);
  if (held) {
    if (!runner_rope_swings_on(held) || held->needed != needed || !rope_ready(held)) return 0;
    const struct flight leave = rope_flight(held, held->phase, runner_speed(game));
    return flight_meets_rope(game, leave, FORECAST_REACH);
  }
  if (game->grounded || game->coyote_ms > 0 || game->air_jumped) return 0;
  const struct runner_rope *high = high_rope_ahead(game);
  if (!high || high->needed != needed || flies_to_rope(game)) return 0;
  return flight_meets_rope(game, (struct flight){RUNNER_CENTRE, game->height,
    RUNNER_AIR_JUMP_SPEED, course_speed(game)}, FORECAST_REACH);
}

static int flies_to_rope(const struct runner_game *game) {
  return flight_meets_rope(game, (struct flight){RUNNER_CENTRE, game->height, game->rise,
    course_speed(game)}, ROPE_REACH);
}

static const struct runner_rope *high_rope_ahead(const struct runner_game *game) {
  for (int i = 0; i < RUNNER_ROPES; i++) {
    const struct runner_rope *rope = &game->ropes[i];
    if (rope->shown && !rope->spent && rope->kind == RUNNER_HIGH_ROPE) return rope;
  }
  return NULL;
}

static int flight_meets_rope(const struct runner_game *game, struct flight flight, float reach) {
  const float seconds = STEP_MS / 1000.0f;
  float moved = 0;
  for (int step = 0; step < FORECAST_STEPS && flight.height > 0; step++) {
    flight.rise -= RUNNER_GRAVITY * seconds;
    flight.height += flight.rise * seconds;
    moved += flight.across * seconds;
    for (int i = 0; i < RUNNER_ROPES; i++) {
      struct runner_rope rope = game->ropes[i];
      if (!rope.shown || rope.spent || rope.held) continue;
      rope.x -= moved;
      rope.back -= moved;
      place_free_rope(&rope);
      if (rope_within(&rope, flight.height, reach) &&
        rope.phase < RUNNER_ROPE_LET_GO) return 1;
    }
  }
  return 0;
}

static void place_free_rope(struct runner_rope *rope) {
  rope->phase = (RUNNER_CENTRE - rope->back) / rope_span(rope);
  rope->angle = rope_angle(rope, rope->phase);
}

static int rope_within(const struct runner_rope *rope, float height, float reach) {
  const float across = runner_rope_end_x(rope) - RUNNER_CENTRE;
  const float up = runner_rope_end_height(rope) - (height + RUNNER_SIZE / 2);
  return fabsf(across) <= reach && fabsf(up) <= reach;
}

static void add_first_hazard(struct runner_game *game) {
  const float speed = runner_speed_at(0);
  const float arrives = (float)RUNNER_FIRST_HAZARD_MS / 1000.0f * speed;
  const struct placing at = {speed, runner_press_floor(0) + CUE_SLACK_SECONDS, 0, 1};
  add_stack(game, at, 1, RUNNER_X + RUNNER_SIZE + arrives);
  finish_phrase(game, 0, speed);
}

static void extend_course(struct runner_game *game) {
  while (game->course_end < RUNNER_WIDTH + COURSE_AHEAD && add_item(game)) continue;
}

static int add_item(struct runner_game *game) {
  const int metres = metres_at(game, game->course_end);
  const float speed = runner_speed_at(metres);
  const int zone = runner_zone_at(metres);
  if (game->phrase < 0 && game->forced_count) take_forced_phrase(game);
  if (game->phrase < 0 && zone > game->course_zone) start_zone(game, zone, speed);
  if (game->phrase < 0) choose_phrase(game, metres);
  if (game->phrase < 0) return 0;
  const struct phrase *phrase = &phrases[game->phrase];
  const int item = phrase->items[game->phrase_step];
  if (!item_fits(game, item)) return 0;
  const int lesson = phrase->lesson && phrase->count == 1 && game->phrase_step == 0;
  const int trail = lesson || metres < RUNNER_MILESTONE_METRES ||
    (int)(next_random(game) % 100) < TRAIL_SHARE;
  const struct placing at = {speed, runner_press_floor(metres) + CUE_SLACK_SECONDS, metres, trail};
  place_item(game, item, at);
  game->phrase_step++;
  if (game->phrase_step >= phrase->count) finish_phrase(game, metres, speed);
  return 1;
}

static void choose_phrase(struct runner_game *game, int metres) {
  for (int i = 0; i < PHRASE_COUNT; i++) {
    const int lesson = phrases[i].lesson;
    if (!lesson || game->lessons & lesson || metres < phrase_from(i)) continue;
    if (!phrase_fits(game, i, metres)) break;
    game->lessons |= lesson;
    game->phrase = i;
    game->phrase_step = 0;
    return;
  }
  int pool[PHRASE_COUNT * THEME_WEIGHT * (DENSE_WEIGHT_MOST + 1)];
  int count = 0;
  for (int i = 0; i < PHRASE_COUNT; i++) {
    const int taught = (!phrases[i].lesson || game->lessons & phrases[i].lesson) &&
      item_known(game, phrases[i].items[0]) && !leap_rests(game, phrases[i].items[0]);
    if (!taught || !phrase_fits(game, i, metres) || i == game->last_phrase) continue;
    const int weight = phrase_weight(game, i, metres);
    for (int copy = 0; copy < weight; copy++) pool[count++] = i;
  }
  if (!count) return;
  game->phrase = pool[next_random(game) % (uint32_t)count];
  game->phrase_step = 0;
}

static int phrase_fits(const struct runner_game *game, int index, int metres) {
  const struct phrase *phrase = &phrases[index];
  if (metres < phrase_from(index)) return 0;
  for (int i = 0; i < phrase->count; i++) {
    if (!item_fits(game, phrase->items[i])) return 0;
  }
  return 1;
}

static int phrase_from(int index) {
  const struct phrase *phrase = &phrases[index];
  if (phrase->items[0] < ITEM_HIGH_ROPE) return phrase->from_metres;
  const struct rope_start *start = &rope_starts[phrase->items[0] - ITEM_HIGH_ROPE];
  if (game_difficulty_easy()) return start->easy;
  return game_difficulty_hard() ? start->hard : phrase->from_metres;
}

static int item_known(const struct runner_game *game, int item) {
  if (item == ITEM_HIGH_ROPE_LEDGE || item == ITEM_HIGH_ROPE_CHASM) {
    return game->lessons & LESSON_HIGH_ROPE;
  }
  if (item == ITEM_ROPE_PAIR_CHASM || item == ITEM_ROPE_TRIPLE) {
    return game->lessons & LESSON_LINKED_ROPES;
  }
  if (item == ITEM_LEAP_CHASM) return game->lessons & LESSON_LEAP;
  const int both = LESSON_HIGH_ROPE | LESSON_LINKED_ROPES;
  if (item == ITEM_ROPE_MIX) return (game->lessons & both) == both;
  const int all = both | LESSON_LEAP;
  return item != ITEM_LEAP_THEN_NEXT || (game->lessons & all) == all;
}

static int leap_rests(const struct runner_game *game, int item) {
  return leap_item(item) && game->leaps_in_row >= MOST_LEAPS_IN_ROW;
}

static int rope_item(int item) {
  return item == ITEM_ROPE || item == ITEM_ROPE_HIGH || item == ITEM_ROPE_PAD ||
    item >= ITEM_HIGH_ROPE;
}

static int leap_item(int item) {
  return item >= ITEM_LEAP;
}

static int item_fits(const struct runner_game *game, int item) {
  const int decked = item == ITEM_DECK_STAIR || item == ITEM_ROPE_PAD || item == ITEM_UP_PORTAL ||
    item == ITEM_DECK_DOWN || item == ITEM_PORTAL_CHASM;
  const int portal = item == ITEM_UP_PORTAL || item == ITEM_DECK_DOWN || item == ITEM_PORTAL_CHASM;
  if (portal && game->portal.shown) return 0;
  if (flyer_item(item) && flyers_shown(game) >= RUNNER_FLYERS) return 0;
  const int room = decked ? 8 : 0;
  if (game->hazard_count > RUNNER_HAZARDS - 3 - room / 2) return 0;
  if (game->cue_count > RUNNER_CUES - 4 - room) return 0;
  if (rope_item(item) && rope_shown(game)) return 0;
  int springs = 0;
  for (int i = 0; i < game->hazard_count; i++) springs += game->hazards[i].kind == RUNNER_SPRING;
  const int spring = item >= ITEM_SPRING && item <= ITEM_SPRING_CHASM;
  if (spring && springs >= 2) return 0;
  return game->platform_count <= RUNNER_PLATFORMS - item_platforms(item);
}

static int item_platforms(int item) {
  return item == ITEM_DECK_STAIR || item == ITEM_DECK_DOWN ? 3 : 2;
}

static void place_item(struct runner_game *game, int item, struct placing at) {
  const float least_gap = NARROWEST_GAP;
  const float short_gap = at.metres < 150 ? SHORT_GAP : (float)widest_gap(at.speed);
  if (item == ITEM_STACK) add_stack(game, at, 1, -1);
  if (item == ITEM_STACK_TWO) add_stack(game, at, 2, -1);
  if (item == ITEM_TALL) add_stack(game, at, RUNNER_TALLEST_STACK, -1);
  if (item == ITEM_SHORT_GAP) add_gap(game, at, between(game, least_gap, SHORT_GAP));
  if (item == ITEM_GAP) add_gap(game, at, between(game, least_gap, short_gap));
  if (item == ITEM_BAR && baited(game, at.metres)) add_bait(game, at);
  else if (item == ITEM_BAR) add_bar(game, at);
  if (item == ITEM_LEDGE) add_ledge(game, at);
  if (item == ITEM_LEDGE_STACK) add_ledge_stack(game, at);
  if (item == ITEM_STAIR) add_stair(game, at, 0);
  if (item == ITEM_CHAIN_STEP) add_stair(game, at, 1);
  if (item == ITEM_CHAIN) add_chain(game, at);
  if (item >= ITEM_SPRING && item <= ITEM_SPRING_CHASM) add_spring(game, at, item);
  if (item == ITEM_ROPE) add_rope(game, at, 0);
  if (item == ITEM_ROPE_HIGH) add_rope(game, at, 1);
  if (item == ITEM_DECK_STAIR) add_deck_stair(game, at, 0);
  if (item == ITEM_ROPE_PAD) add_rope_pad(game, at);
  if (item == ITEM_LOW_FLYER) add_flyer(game, at, RUNNER_LOW_FLYER, 0);
  if (item == ITEM_HIGH_FLYER) add_flyer(game, at, RUNNER_HIGH_FLYER, 0);
  if (item == ITEM_DIVER) add_flyer(game, at, RUNNER_DIVER, 0);
  if (item == ITEM_SWOOPER) add_flyer(game, at, RUNNER_SWOOPER, 0);
  if (item == ITEM_ARC_LOW) {
    add_flyer(game, at, RUNNER_ARC_FLYER, between(game, -ARC_LOW_TURN, ARC_LOW_TURN));
  }
  if (item == ITEM_ARC_HIGH) {
    add_flyer(game, at, RUNNER_ARC_FLYER, between(game, ARC_HIGH_EARLIEST, ARC_HIGH_LATEST));
  }
  if (item >= ITEM_HIGH_ROPE && item <= ITEM_HIGH_ROPE_CHASM) add_high_rope(game, at, item);
  if (item >= ITEM_ROPE_PAIR && item <= ITEM_ROPE_MIX) add_linked_ropes(game, at, item);
  if (leap_item(item)) add_leap_ropes(game, at, item);
  if (item == ITEM_UP_PORTAL) add_up_portal(game, at, 0);
  if (item == ITEM_PORTAL_CHASM) add_up_portal(game, at, 1);
  if (item == ITEM_DECK_DOWN) add_deck_stair(game, at, 1);
}

static void finish_phrase(struct runner_game *game, int metres, float speed) {
  const int join = game->forced_count > 0 || (game->joined < longest_run(metres) - 1 &&
    (int)(next_random(game) % 100) < join_share(metres));
  const float rest = join ? spacing_seconds(metres) : rest_seconds(metres);
  game->course_end = game->item_end + rest * speed;
  game->joined = join ? game->joined + 1 : 0;
  game->last_phrase = game->phrase;
  count_leaps(game);
  game->phrase = -1;
}

static void count_leaps(struct runner_game *game) {
  if (game->last_phrase < 0) return;
  const int item = phrases[game->last_phrase].items[0];
  if (rope_item(item)) game->leaps_in_row = leap_item(item) ? game->leaps_in_row + 1 : 0;
}

static void take_forced_phrase(struct runner_game *game) {
  game->phrase = game->forced[0];
  game->forced[0] = game->forced[1];
  game->forced_count--;
  game->phrase_step = 0;
}

static void start_zone(struct runner_game *game, int zone, float speed) {
  game->course_zone = zone;
  game->course_theme = zone >= FIRST_THEME_ZONE ? pick_theme(game, zone) : RUNNER_NO_THEME;
  game->joined = 0;
  const float start = fmaxf(game->course_end, game->clear_from);
  const float end = start + ZONE_PLAIN_SECONDS * speed;
  for (int i = 0; i < ZONE_TRAIL_CHIPS; i++) {
    const float centre = start + ZONE_TRAIL_FROM + TRAIL_SPACING * (float)i;
    add_pickup(game, centre - RUNNER_PICKUP_SIZE / 2, LIFT, RUNNER_YELLOW_CHIP);
  }
  game->zone_post = start;
  game->course_end = end;
  game->item_end = end;
  game->clear_from = fmaxf(game->clear_from, end);
}

static int pick_theme(struct runner_game *game, int zone) {
  const int last = zone > FIRST_THEME_ZONE ? game->course_theme : RUNNER_NO_THEME;
  const int choices = RUNNER_THEMES - 1 - (last != RUNNER_NO_THEME);
  int pick = 1 + (int)(next_random(game) % (uint32_t)choices);
  if (last != RUNNER_NO_THEME && pick >= last) pick++;
  return pick;
}

static int phrase_weight(const struct runner_game *game, int index, int metres) {
  const int themed = game->course_theme && phrase_family(index) == game->course_theme;
  const int zone = runner_zone_at(metres);
  const int dense = zone >= FIRST_DENSE_ZONE && phrase_all_presses(index);
  const int extra = DENSE_WEIGHT_STEP * (zone - FIRST_DENSE_ZONE + 1);
  const int roped = phrases[index].items[0] >= ITEM_HIGH_ROPE;
  if (roped) return (int)game_difficulty_pick(1, NORMAL_ROPE_WEIGHT, HARD_ROPE_WEIGHT);
  const int dense_weight = dense ? 1 + (extra < DENSE_WEIGHT_MOST ? extra : DENSE_WEIGHT_MOST) : 1;
  return (themed ? THEME_WEIGHT : 1) * dense_weight;
}

static int phrase_all_presses(int index) {
  const struct phrase *phrase = &phrases[index];
  for (int i = 0; i < phrase->count; i++) {
    const int item = phrase->items[i];
    if (item > ITEM_GAP && !low_flyer_item(item)) return 0;
  }
  return 1;
}

static int phrase_family(int index) {
  const struct phrase *phrase = &phrases[index];
  int family = FAMILY_PLAIN;
  for (int i = 0; i < phrase->count; i++) {
    const int found = item_family(phrase->items[i]);
    if (found != FAMILY_PLAIN) family = found;
  }
  return family;
}

static int item_family(int item) {
  if (item == ITEM_LEDGE || item == ITEM_LEDGE_STACK || item == ITEM_STAIR) return FAMILY_HIGH;
  if (item == ITEM_SPRING_HIGH || item == ITEM_ROPE_HIGH) return FAMILY_HIGH;
  if (item == ITEM_DECK_STAIR || item == ITEM_ROPE_PAD) return FAMILY_HIGH;
  if (item >= ITEM_HIGH_ROPE && item <= ITEM_HIGH_ROPE_CHASM) return FAMILY_HIGH;
  if (item >= ITEM_ROPE_PAIR) return FAMILY_ISLANDS;
  if (flyer_item(item)) return FAMILY_FLYERS;
  if (item == ITEM_UP_PORTAL || item == ITEM_DECK_DOWN || item == ITEM_PORTAL_CHASM) {
    return FAMILY_PORTALS;
  }
  if (item == ITEM_CHAIN || item == ITEM_CHAIN_STEP || item == ITEM_ROPE) return FAMILY_ISLANDS;
  if (item == ITEM_SPRING_CHASM) return FAMILY_ISLANDS;
  if (item == ITEM_SPRING || item == ITEM_SPRING_TALL) return FAMILY_NONE;
  return FAMILY_PLAIN;
}

static void add_stack(struct runner_game *game, struct placing at, int height, float x) {
  const float lead = stack_lead(height);
  const float speed = at.speed;
  if (x < 0) x = item_start(game, (lead + LEAD_SLACK_SECONDS) * speed - RUNNER_CHIP / 2);
  push_hazard(game, (struct runner_hazard){x, RUNNER_CHIP, RUNNER_STACK, (uint8_t)height, 0});
  const float centre = x + RUNNER_CHIP / 2;
  const float opens = centre - lead * speed;
  push_cue(game, (struct runner_cue){opens, at.window * speed, 0, 0, 0});
  close_item(game, x + RUNNER_CHIP,
    (stack_flight(height) - lead + at.window) * speed - RUNNER_CHIP / 2, speed);
  if (!at.trail || height == RUNNER_TALLEST_STACK) return;
  const struct arc arc = {opens + at.window * speed / 2, 0, RUNNER_JUMP_SPEED};
  const int low_route = runner_zone_at(at.metres) < 3;
  const int shield = height == 1 && low_route && shield_due(game, at.metres);
  add_arc(game, arc, speed, shield ? at.metres : 0);
}

static void add_gap(struct runner_game *game, struct placing at, float width) {
  const float speed = at.speed;
  const float x = item_start(game, (GAP_LEAD_SECONDS + LEAD_SLACK_SECONDS) * speed - width / 2);
  push_hazard(game, (struct runner_hazard){x, width, RUNNER_GAP, 0, 0});
  const float opens = x + width / 2 - GAP_LEAD_SECONDS * speed;
  push_cue(game, (struct runner_cue){opens, at.window * speed, 0, 0, 0});
  close_item(game, x + width,
    (JUMP_SECONDS - GAP_LEAD_SECONDS + at.window) * speed - width / 2, speed);
  if (!at.trail) return;
  const struct arc arc = {opens + at.window * speed / 2, 0, RUNNER_JUMP_SPEED};
  add_arc(game, arc, speed, 0);
}

static void add_bar(struct runner_game *game, struct placing at) {
  const float width = between(game, SHORTEST_BAR, LONGEST_BAR);
  const float x = item_start(game, RUNNER_HIT_SIZE / 2);
  push_hazard(game, (struct runner_hazard){x, width, RUNNER_BAR, 0, 0});
  close_item(game, x + width, RUNNER_HIT_SIZE / 2, at.speed);
  if (!at.trail) return;
  for (int i = -1; i <= 1; i++) {
    const float centre = x + width / 2 + (float)i * TRAIL_SPACING;
    add_pickup(game, centre - RUNNER_PICKUP_SIZE / 2, PICKUP_UNDER_BAR, RUNNER_YELLOW_CHIP);
  }
}

static int baited(struct runner_game *game, int metres) {
  if (metres < BAIT_FROM_METRES || phrases[game->phrase].count != 1) return 0;
  if (metres < BAIT_CALM_METRES && game->joined) return 0;
  if (rope_shown(game) || game->portal.shown) return 0;
  return (int)(next_random(game) % 100) < bait_share(metres);
}

static int bait_share(int metres) {
  const int share = BAIT_FIRST_SHARE + BAIT_SHARE_STEP * (runner_zone_at(metres) - 1);
  return share < BAIT_MOST_SHARE ? share : BAIT_MOST_SHARE;
}

static void add_bait(struct runner_game *game, struct placing at) {
  const float speed = at.speed;
  const float width = BAIT_BAR_SHARE * speed;
  const float runway = (BAIT_FRONT_SECONDS + BAIT_PRESS_SECONDS / 2 + LEAD_SLACK_SECONDS) * speed;
  const float x = item_start(game, RUNNER_HIT_SIZE / 2 + runway);
  push_hazard(game, (struct runner_hazard){x, width, RUNNER_BAR, 0, 0});
  const float takeoff = x - RUNNER_HIT_SIZE / 2 - BAIT_FRONT_SECONDS * speed;
  push_cue(game, (struct runner_cue){takeoff - BAIT_PRESS_SECONDS / 2 * speed,
    BAIT_PRESS_SECONDS * speed, 0, RUNNER_BAIT_CUE, 0});
  push_cue(game, (struct runner_cue){takeoff + BAIT_AIR_EARLIEST * speed,
    (BAIT_AIR_LATEST - BAIT_AIR_EARLIEST) * speed, 0, RUNNER_BAIT_AIR_CUE, 0});
  add_bait_chips(game, takeoff, x, width, speed);
  const float landing = takeoff + bait_landing_seconds() * speed + RUNNER_HIT_SIZE / 2;
  close_item(game, x + width, landing - x - width, speed);
}

static void add_bait_chips(struct runner_game *game, float takeoff, float bar_x, float width,
  float speed) {
  const int fits = (int)lroundf((width + TRAIL_SPACING) / TRAIL_SPACING);
  const int count = fits < BAIT_LEAST_CHIPS ? BAIT_LEAST_CHIPS
    : fits > BAIT_MOST_CHIPS ? BAIT_MOST_CHIPS : fits;
  for (int i = 0; i < count; i++) {
    const float centre = bar_x + RUNNER_PICKUP_SIZE / 2 + TRAIL_SPACING * (float)i;
    const float height = bait_height((centre - takeoff) / speed);
    add_pickup(game, centre - RUNNER_PICKUP_SIZE / 2, height + LIFT, RUNNER_YELLOW_CHIP);
  }
}

static float bait_height(float seconds) {
  const float first = fminf(seconds, BAIT_AIR_PLAN);
  const float jumped = RUNNER_JUMP_SPEED * first - RUNNER_GRAVITY * first * first / 2;
  const float after = fmaxf(0, seconds - BAIT_AIR_PLAN);
  return jumped + RUNNER_AIR_JUMP_SPEED * after - RUNNER_GRAVITY * after * after / 2;
}

static float bait_landing_seconds(void) {
  float latest = 0;
  for (int step = 0; step <= BAIT_LANDING_STEPS; step++) {
    const float shift = BAIT_PRESS_SECONDS * ((float)step / BAIT_LANDING_STEPS - 0.5f);
    const float pressed = BAIT_AIR_LATEST + shift;
    const float height = RUNNER_JUMP_SPEED * pressed - RUNNER_GRAVITY * pressed * pressed / 2;
    const float fall = climb_seconds(RUNNER_AIR_JUMP_SPEED, -fmaxf(0, height));
    latest = fmaxf(latest, BAIT_AIR_LATEST + fall);
  }
  return latest;
}

static void add_ledge(struct runner_game *game, struct placing at) {
  const float speed = at.speed;
  const float board = climb_seconds(RUNNER_JUMP_SPEED, RUNNER_LEDGE_LOW);
  const float x = item_start(game, (board + LEAD_SLACK_SECONDS) * speed - LEDGE_REACH);
  const float width = LEDGE_REACH + (at.window + LEDGE_STAY_SECONDS) * speed;
  const float opens = x + LEDGE_REACH - board * speed;
  push_platform(game, x, width, RUNNER_LEDGE_LOW);
  push_cue(game, (struct runner_cue){opens, at.window * speed, 0, 1, 0});
  add_ledge_end_cue(game, x + width, RUNNER_LEDGE_LOW, speed);
  const float edge = climb_seconds(RUNNER_JUMP_SPEED, -RUNNER_LEDGE_LOW);
  close_item(game, x + width, (edge + GROUND_MARGIN_SECONDS) * speed, speed);
  const struct arc arc = {opens + at.window * speed / 2, 0, RUNNER_JUMP_SPEED};
  add_arc(game, arc, speed, 0);
  const int shield = upper_shield_due(game, at.metres);
  add_ledge_trail(game, x + width / 2, width / 2, RUNNER_LEDGE_LOW, shield ? at.metres : 0);
}

static void add_ledge_stack(struct runner_game *game, struct placing at) {
  const float speed = at.speed;
  add_stack(game, (struct placing){speed, at.window, at.metres, 0}, 1, -1);
  const float centre = game->hazards[game->hazard_count - 1].x + RUNNER_CHIP / 2;
  const float board = climb_seconds(RUNNER_JUMP_SPEED, RUNNER_LEDGE_LOW);
  const float latest = centre + (board - SINGLE_LEAD_SECONDS + at.window) * speed;
  const float x = centre - GROUND_MARGIN_SECONDS * speed;
  const float end = latest + LEDGE_STAY_SECONDS * speed;
  push_platform(game, x, end - x, RUNNER_LEDGE_LOW);
  add_ledge_end_cue(game, end, RUNNER_LEDGE_LOW, speed);
  const float edge = climb_seconds(RUNNER_JUMP_SPEED, -RUNNER_LEDGE_LOW);
  close_item(game, end, (edge + GROUND_MARGIN_SECONDS) * speed, speed);
  add_ledge_trail(game, latest, end - latest, RUNNER_LEDGE_LOW, 0);
}

static void add_stair(struct runner_game *game, struct placing at, int over_chasm) {
  const float speed = at.speed;
  const float window = at.window * speed;
  const float board = climb_seconds(RUNNER_JUMP_SPEED, RUNNER_LEDGE_LOW) * speed;
  const float x = item_start(game, board + LEAD_SLACK_SECONDS * speed - LEDGE_REACH);
  const float opens = x + LEDGE_REACH - board;
  const float step_opens = x + LEDGE_REACH + window + GROUND_MARGIN_SECONDS * speed;
  const float high_x = step_opens + board - LEDGE_REACH;
  const float low_end = high_x + LEDGE_STEP_SECONDS * speed;
  const float high_end = high_x + LEDGE_REACH + window + LEDGE_STAY_SECONDS * speed;
  if (over_chasm) {
    const float edge = opens + window + GROUND_MARGIN_SECONDS * speed / 2;
    push_hazard(game, (struct runner_hazard){edge, high_end - LEDGE_END_SLACK - edge,
      RUNNER_CHASM, 0, 0});
  }
  push_platform(game, x, low_end - x, RUNNER_LEDGE_LOW);
  push_platform(game, high_x, high_end - high_x, RUNNER_LEDGE_HIGH);
  push_cue(game, (struct runner_cue){opens, window, 0, (uint8_t)!over_chasm, 0});
  push_cue(game, (struct runner_cue){step_opens, window, RUNNER_LEDGE_LOW, (uint8_t)!over_chasm,
    0});
  add_ledge_end_cue(game, high_end, RUNNER_LEDGE_HIGH, speed);
  const float edge_jump = climb_seconds(RUNNER_JUMP_SPEED, -RUNNER_LEDGE_HIGH);
  close_item(game, high_end, (edge_jump + GROUND_MARGIN_SECONDS) * speed, speed);
  const struct arc arc = {opens + window / 2, 0, RUNNER_JUMP_SPEED};
  if (at.trail) add_arc(game, arc, speed, 0);
  add_ledge_trail(game, high_x + LEDGE_REACH + window, high_end - high_x - LEDGE_REACH - window,
    RUNNER_LEDGE_HIGH, !over_chasm && upper_shield_due(game, at.metres) ? at.metres : 0);
}

static void add_chain(struct runner_game *game, struct placing at) {
  const float speed = at.speed;
  const float window = at.window * speed;
  const float board = climb_seconds(RUNNER_JUMP_SPEED, RUNNER_LEDGE_LOW) * speed;
  const float x = item_start(game, board + LEAD_SLACK_SECONDS * speed - LEDGE_REACH);
  const float opens = x + LEDGE_REACH - board;
  const float edge = opens + window + GROUND_MARGIN_SECONDS * speed / 2;
  const float gap = between(game, NARROWEST_GAP, fminf(SHORT_GAP * 1.5f, widest_gap(speed)));
  const float hop_opens = x + LEDGE_REACH + window + GROUND_MARGIN_SECONDS * speed;
  const float first_end = fmaxf(hop_opens + GAP_LEAD_SECONDS * speed - gap / 2,
    x + LEDGE_STAY_SECONDS * speed);
  const float centre = first_end + gap / 2;
  const float latest = centre + (JUMP_SECONDS - GAP_LEAD_SECONDS) * speed + window;
  const float second_end = latest + LEDGE_STAY_SECONDS * speed;
  push_hazard(game, (struct runner_hazard){edge, second_end - LEDGE_END_SLACK - edge,
    RUNNER_CHASM, 0, 0});
  push_platform(game, x, first_end - x, RUNNER_LEDGE_LOW);
  push_platform(game, first_end + gap, second_end - first_end - gap, RUNNER_LEDGE_LOW);
  push_cue(game, (struct runner_cue){opens, window, 0, 0, 0});
  push_cue(game, (struct runner_cue){centre - GAP_LEAD_SECONDS * speed, window, RUNNER_LEDGE_LOW,
    0, 0});
  add_ledge_end_cue(game, second_end, RUNNER_LEDGE_LOW, speed);
  const float edge_jump = climb_seconds(RUNNER_JUMP_SPEED, -RUNNER_LEDGE_LOW);
  close_item(game, second_end, (edge_jump + GROUND_MARGIN_SECONDS) * speed, speed);
  const struct arc hop = {centre - (GAP_LEAD_SECONDS * speed) + window / 2, RUNNER_LEDGE_LOW,
    RUNNER_JUMP_SPEED};
  add_arc(game, hop, speed, 0);
}

static void add_spring(struct runner_game *game, struct placing at, int item) {
  const float speed = at.speed;
  const float x = item_start(game, GROUND_MARGIN_SECONDS * speed + RUNNER_HIT_SIZE / 2);
  push_hazard(game, (struct runner_hazard){x, RUNNER_SPRING_WIDTH, RUNNER_SPRING, 0, 0});
  const float contact = x - RUNNER_HIT_SIZE / 2;
  const float apex = RUNNER_SPRING_SPEED / RUNNER_GRAVITY;
  float end = contact + SPRING_SECONDS * speed;
  if (item == ITEM_SPRING_TALL) {
    const float centre = contact + apex * speed;
    push_hazard(game, (struct runner_hazard){centre - RUNNER_CHIP / 2, RUNNER_CHIP, RUNNER_STACK,
      RUNNER_TALLEST_STACK, 1});
  }
  if (item == ITEM_SPRING_CHASM) {
    const float edge = x + RUNNER_SPRING_WIDTH + GROUND_MARGIN_SECONDS * speed;
    const float far = contact + (SPRING_SECONDS - 2 * GROUND_MARGIN_SECONDS) * speed;
    push_hazard(game, (struct runner_hazard){edge, far - edge, RUNNER_CHASM, 0, 1});
  }
  if (item == ITEM_SPRING_HIGH) {
    const float lands = climb_seconds(RUNNER_SPRING_SPEED, RUNNER_LEDGE_HIGH);
    const float high_x = contact + (apex + 0.07f) * speed;
    end = contact + (lands + LEDGE_STAY_SECONDS) * speed;
    push_platform(game, high_x, end - high_x, RUNNER_LEDGE_HIGH);
    add_ledge_end_cue(game, end, RUNNER_LEDGE_HIGH, speed);
    add_ledge_trail(game, contact + lands * speed, LEDGE_STAY_SECONDS * speed,
      RUNNER_LEDGE_HIGH, 0);
    const float edge_jump = climb_seconds(RUNNER_JUMP_SPEED, -RUNNER_LEDGE_HIGH);
    close_item(game, end, (edge_jump + GROUND_MARGIN_SECONDS) * speed, speed);
    return;
  }
  close_item(game, end, SPRING_EXTRA_SECONDS * speed, speed);
  const struct arc arc = {contact, 0, RUNNER_SPRING_SPEED};
  if (at.trail || item != ITEM_SPRING) add_arc(game, arc, speed, 0);
}

static void add_rope(struct runner_game *game, struct placing at, int high) {
  const float speed = at.speed;
  const float window = at.window * speed;
  const float opens = item_start(game, LEAD_SLACK_SECONDS * speed);
  const float edge = opens + ROPE_EDGE_SECONDS * speed;
  const float meets = opens + window / 2 + ROPE_MEET_SECONDS * speed;
  const float width = chasm_width(speed);
  push_hazard(game, (struct runner_hazard){edge, width, RUNNER_CHASM, 0, 0});
  push_cue(game, (struct runner_cue){opens + ROPE_CUE_SECONDS * speed, window, 0, 0, 0});
  const struct runner_rope *rope = hang_rope(game, 0, meets, RUNNER_ROPE);
  const float lands = fmaxf(rope_landing(rope, RUNNER_ROPE_LET_GO, speed), edge + width);
  add_rope_trail(game, rope);
  if (!high) {
    close_item(game, lands, GROUND_MARGIN_SECONDS * speed, speed);
    return;
  }
  const float high_x = lands + GROUND_MARGIN_SECONDS * speed;
  const float high_end = high_x + (at.window + LEDGE_STAY_SECONDS) * speed;
  push_platform(game, high_x, high_end - high_x, RUNNER_LEDGE_HIGH);
  add_ledge_trail(game, high_x, high_end - high_x, RUNNER_LEDGE_HIGH, 0);
  const float edge_jump = climb_seconds(RUNNER_JUMP_SPEED, -RUNNER_LEDGE_HIGH);
  close_item(game, high_end, (edge_jump + GROUND_MARGIN_SECONDS) * speed, speed);
}

static struct runner_rope *hang_rope(struct runner_game *game, int slot, float meets,
  enum runner_rope_kind kind) {
  game->ropes[slot] = runner_rope_hung(meets, kind);
  return &game->ropes[slot];
}

static void add_high_rope(struct runner_game *game, struct placing at, int item) {
  const float speed = at.speed;
  const float window = at.window * speed;
  const float opens = item_start(game, LEAD_SLACK_SECONDS * speed);
  const float takeoff = opens + window / 2;
  struct runner_rope *rope = hang_rope(game, 0, takeoff + HIGH_MEET_SECONDS * speed,
    RUNNER_HIGH_ROPE);
  rope->needed = item == ITEM_HIGH_ROPE_CHASM;
  push_cue(game, (struct runner_cue){opens, window, 0,
    item == ITEM_HIGH_ROPE ? RUNNER_EXTRA_CUE : RUNNER_NEEDED_CUE, 0});
  const float walkway_x = rope->x + WALKWAY_FROM_ANCHOR;
  const float chasm_end = walkway_x + WALKWAY_OVER_CHASM;
  if (item != ITEM_HIGH_ROPE) {
    const float edge = opens + ROPE_EDGE_SECONDS * speed;
    push_hazard(game, (struct runner_hazard){edge, chasm_end - edge, RUNNER_CHASM, 0, 0});
  }
  if (item == ITEM_HIGH_ROPE_LEDGE) add_high_ledge(game, at, opens, chasm_end);
  add_double_jump_trail(game, takeoff, speed);
  add_walkway(game, at, walkway_x);
}

static void add_high_ledge(struct runner_game *game, struct placing at, float opens, float end) {
  const float board = climb_seconds(RUNNER_JUMP_SPEED, RUNNER_LEDGE_LOW) * at.speed;
  const float x = opens + board - LEDGE_REACH;
  push_platform(game, x, end + LEDGE_END_SLACK - x, RUNNER_LEDGE_LOW);
}

static void add_double_jump_trail(struct runner_game *game, float takeoff, float speed) {
  static const float times[] = {0.14f, 0.26f, 0.38f, 0.48f};
  const float jump = HIGH_AIR_JUMP_SECONDS;
  const float jumps_at = RUNNER_JUMP_SPEED * jump - RUNNER_GRAVITY * jump * jump / 2;
  for (size_t i = 0; i < sizeof times / sizeof times[0]; i++) {
    const float after = times[i] - jump;
    const float up = after < 0
      ? RUNNER_JUMP_SPEED * times[i] - RUNNER_GRAVITY * times[i] * times[i] / 2
      : jumps_at + RUNNER_AIR_JUMP_SPEED * after - RUNNER_GRAVITY * after * after / 2;
    add_pickup(game, takeoff + times[i] * speed - RUNNER_PICKUP_SIZE / 2, up + LIFT,
      RUNNER_YELLOW_CHIP);
  }
}

static void add_walkway(struct runner_game *game, struct placing at, float x) {
  const float speed = at.speed;
  const float landing = x + WALKWAY_LANDING;
  const float end = landing + DECK_FEWEST_CHIPS * TRAIL_SPACING + LEDGE_REACH;
  push_platform(game, x, end - x, RUNNER_LEDGE_HIGH);
  add_ledge_end_cue(game, end, RUNNER_LEDGE_HIGH, speed);
  add_deck_chips(game, RUNNER_LEDGE_HIGH, landing, end - LEDGE_REACH, 0);
  const float edge_jump = climb_seconds(RUNNER_JUMP_SPEED, -RUNNER_LEDGE_HIGH);
  close_item(game, end, (edge_jump + GROUND_MARGIN_SECONDS) * speed, speed);
}

static void add_linked_ropes(struct runner_game *game, struct placing at, int item) {
  const float speed = at.speed;
  const float window = at.window * speed;
  const int needed = item != ITEM_ROPE_PAIR;
  const int high = item == ITEM_ROPE_MIX;
  const int count = item == ITEM_ROPE_TRIPLE ? 3 : 2;
  const float opens = item_start(game, LEAD_SLACK_SECONDS * speed);
  const float takeoff = opens + window / 2;
  const float cue = opens + (high ? 0 : ROPE_CUE_SECONDS * speed);
  push_cue(game, (struct runner_cue){cue, window, 0,
    needed ? RUNNER_NEEDED_CUE : RUNNER_EXTRA_CUE, 0});
  if (high) add_double_jump_trail(game, takeoff, speed);
  float meets = takeoff + (high ? HIGH_MEET_SECONDS : ROPE_MEET_SECONDS) * speed;
  for (int i = 0; i < count; i++) {
    struct runner_rope *rope = hang_rope(game, i, meets,
      i ? RUNNER_NEXT_ROPE : high ? RUNNER_HIGH_ROPE : RUNNER_ROPE);
    rope->needed = (uint8_t)needed;
    rope->linked = i < count - 1;
    add_rope_trail(game, rope);
    meets = next_meets(rope, speed);
    if (rope->linked) add_link_trail(game, rope, meets, speed);
  }
  close_linked_ropes(game, &game->ropes[count - 1], opens, speed);
}

static void close_linked_ropes(struct runner_game *game, const struct runner_rope *last,
  float opens, float speed) {
  const float lands = rope_landing(last, RUNNER_ROPE_LET_GO, speed);
  if (last->needed) {
    const float edge = opens + ROPE_EDGE_SECONDS * speed;
    const float far = shortest_rope_landing(last, speed) - GROUND_MARGIN_SECONDS * speed;
    push_hazard(game, (struct runner_hazard){edge, far - edge, RUNNER_CHASM, 0, 0});
  }
  close_item(game, lands, GROUND_MARGIN_SECONDS * speed, speed);
}

static void add_leap_ropes(struct runner_game *game, struct placing at, int item) {
  const float speed = at.speed;
  const float window = at.window * speed;
  const int needed = item != ITEM_LEAP;
  const float opens = item_start(game, LEAD_SLACK_SECONDS * speed);
  push_cue(game, (struct runner_cue){opens + ROPE_CUE_SECONDS * speed, window, 0,
    needed ? RUNNER_NEEDED_CUE : RUNNER_EXTRA_CUE, 0});
  struct runner_rope *first = hang_rope(game, 0, opens + window / 2 + ROPE_MEET_SECONDS * speed,
    RUNNER_ROPE);
  first->needed = (uint8_t)needed;
  first->linked = 1;
  first->leap = 1;
  const struct flight leave = rope_flight(first, RUNNER_ROPE_LET_GO, speed);
  struct runner_rope *second = hang_rope(game, 1, leave.x + LEAP_SECONDS * leave.across,
    RUNNER_HIGH_ROPE);
  second->needed = (uint8_t)needed;
  add_leap_trail(game, leave);
  add_rope_trail(game, first);
  if (item == ITEM_LEAP_THEN_NEXT) add_rope_after_leap(game, second, opens, speed);
  else add_walkway_after_leap(game, at, second, opens);
}

static void add_rope_after_leap(struct runner_game *game, struct runner_rope *second, float opens,
  float speed) {
  second->linked = 1;
  const float meets = next_meets(second, speed);
  struct runner_rope *third = hang_rope(game, 2, meets, RUNNER_NEXT_ROPE);
  third->needed = second->needed;
  add_link_trail(game, second, meets, speed);
  add_rope_trail(game, second);
  add_rope_trail(game, third);
  close_linked_ropes(game, third, opens, speed);
}

static void add_walkway_after_leap(struct runner_game *game, struct placing at,
  const struct runner_rope *second, float opens) {
  const float walkway_x = second->x + WALKWAY_FROM_ANCHOR;
  const float edge = opens + ROPE_EDGE_SECONDS * at.speed;
  if (second->needed) {
    push_hazard(game, (struct runner_hazard){edge, walkway_x + WALKWAY_OVER_CHASM - edge,
      RUNNER_CHASM, 0, 0});
  }
  add_walkway(game, at, walkway_x);
}

static void add_leap_trail(struct runner_game *game, struct flight leave) {
  for (int i = 0; i < LEAP_TRAIL_CHIPS; i++) {
    add_air_jump_chip(game, leave, LEAP_TRAIL_STEP * (float)i);
  }
}

static float next_meets(const struct runner_rope *rope, float speed) {
  if (rope->kind == RUNNER_HIGH_ROPE) return rope->x + HIGH_LINK_REACH + HIGH_LINK_SECONDS * speed;
  if (rope->kind == RUNNER_NEXT_ROPE) return rope->x + NEXT_LINK_REACH + NEXT_LINK_SECONDS * speed;
  return rope->x + LINK_REACH + LINK_SECONDS * speed;
}

static void add_link_trail(struct runner_game *game, const struct runner_rope *rope, float to,
  float speed) {
  const struct flight leave = rope_flight(rope, RUNNER_ROPE_LET_GO, speed);
  const float seconds = (to - leave.x) / leave.across / 2;
  const float up = leave.height + leave.rise * seconds - RUNNER_GRAVITY * seconds * seconds / 2;
  add_pickup(game, (leave.x + to - RUNNER_PICKUP_SIZE) / 2, up + LIFT, RUNNER_YELLOW_CHIP);
}

static void add_deck_stair(struct runner_game *game, struct placing at, int down) {
  const float speed = at.speed;
  const float window = at.window * speed;
  const float board = climb_seconds(RUNNER_JUMP_SPEED, RUNNER_LEDGE_LOW) * speed;
  const float x = item_start(game, board + LEAD_SLACK_SECONDS * speed - LEDGE_REACH);
  const float opens = x + LEDGE_REACH - board;
  const float step = window + GROUND_MARGIN_SECONDS * speed;
  const float middle_opens = x + LEDGE_REACH + step;
  const float middle_x = middle_opens + board - LEDGE_REACH;
  const float top_opens = middle_x + LEDGE_REACH + step;
  const float deck_x = top_opens + board - LEDGE_REACH;
  push_platform(game, x, middle_x + LEDGE_STEP_SECONDS * speed - x, RUNNER_LEDGE_LOW);
  push_platform(game, middle_x, deck_x + LEDGE_STEP_SECONDS * speed - middle_x, RUNNER_LEDGE_HIGH);
  push_cue(game, (struct runner_cue){opens, window, 0, 1, 0});
  push_cue(game, (struct runner_cue){middle_opens, window, RUNNER_LEDGE_LOW, 1, 0});
  push_cue(game, (struct runner_cue){top_opens, window, RUNNER_LEDGE_HIGH, 1, 0});
  if (at.trail) add_arc(game, (struct arc){opens + window / 2, 0, RUNNER_JUMP_SPEED}, speed, 0);
  add_deck(game, at, deck_x, deck_x + LEDGE_REACH + window, deck_x, down);
}

static void add_flyer(struct runner_game *game, struct placing at, int kind, float phase) {
  const float speed = at.speed;
  if (runner_flyer_passes_over(&(struct runner_flyer){0, (uint8_t)kind, 0, phase})) {
    const float x = item_start(game, RUNNER_HIT_SIZE / 2);
    push_flyer(game, x, kind, phase);
    close_item(game, x + RUNNER_FLYER_SIZE, RUNNER_HIT_SIZE / 2, speed);
    if (!at.trail) return;
    for (int i = -1; i <= 1; i++) {
      const float centre = x + RUNNER_FLYER_SIZE / 2 + (float)i * TRAIL_SPACING;
      add_pickup(game, centre - RUNNER_PICKUP_SIZE / 2, PICKUP_UNDER_BAR, RUNNER_YELLOW_CHIP);
    }
    return;
  }
  const float lead = SINGLE_LEAD_SECONDS;
  const float x = item_start(game, (BOUNCE_EARLIEST + LEAD_SLACK_SECONDS) * speed -
    RUNNER_FLYER_SIZE / 2);
  push_flyer(game, x, kind, phase);
  const float centre = x + RUNNER_FLYER_SIZE / 2;
  const float opens = centre - lead * speed;
  push_cue(game, (struct runner_cue){opens, at.window * speed, 0, 0, 0});
  const float bounce_opens = centre - BOUNCE_EARLIEST * speed;
  const float bounce_width = (BOUNCE_EARLIEST - BOUNCE_LATEST) * speed;
  push_cue(game, (struct runner_cue){bounce_opens, bounce_width, 0, RUNNER_EXTRA_CUE, 0});
  const float landing = (JUMP_SECONDS - lead + at.window) * speed;
  const float bounced = (BOUNCE_SECONDS + GROUND_MARGIN_SECONDS) * speed;
  close_item(game, x + RUNNER_FLYER_SIZE, fmaxf(landing, bounced) - RUNNER_FLYER_SIZE / 2, speed);
  if (!at.trail) return;
  const int bounce_lesson = phrases[game->phrase].lesson == LESSON_BOUNCE;
  const float launch = bounce_lesson ? bounce_opens + bounce_width / 2
    : opens + at.window * speed / 2;
  add_arc(game, (struct arc){launch, 0, RUNNER_JUMP_SPEED}, speed, 0);
}

static void push_flyer(struct runner_game *game, float x, int kind, float phase) {
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    if (game->flyers[i].shown) continue;
    game->flyers[i] = (struct runner_flyer){x, (uint8_t)kind, 1, phase};
    return;
  }
}

static int flyers_shown(const struct runner_game *game) {
  int shown = 0;
  for (int i = 0; i < RUNNER_FLYERS; i++) shown += game->flyers[i].shown;
  return shown;
}

static int flyer_item(int item) {
  return item == ITEM_HIGH_FLYER || item == ITEM_ARC_HIGH || low_flyer_item(item);
}

static int low_flyer_item(int item) {
  return item == ITEM_LOW_FLYER || item == ITEM_DIVER || item == ITEM_SWOOPER ||
    item == ITEM_ARC_LOW;
}

static float swoop_height(float ahead) {
  const float reach = fminf(1, fabsf(ahead) / SWOOP_REACH);
  const float ripple = FLYER_RIPPLE * reach * reach * sinf(2 * PI * ahead / FLYER_RIPPLE_LENGTH);
  return SWOOP_CRUISE * (1 - cosf(PI * reach)) / 2 + ripple;
}

static float arc_height(const struct runner_flyer *flyer, float ahead) {
  return ARC_MIDDLE - ARC_SWING * cosf(2 * PI * ahead / ARC_LENGTH + flyer->phase);
}

static void add_up_portal(struct runner_game *game, struct placing at, int over_chasm) {
  const float speed = at.speed;
  const float window = at.window * speed;
  const float ring_x = item_start(game, (PORTAL_LEAD + LEAD_SLACK_SECONDS) * speed);
  const float centre = ring_x + RUNNER_RING_WIDTH / 2;
  const float opens = centre - PORTAL_LEAD * speed;
  game->portal = (struct runner_portal){ring_x, RUNNER_RING_LOW,
    RUNNER_RING_LOW + RUNNER_PORTAL_LIFT, 1, 0};
  push_cue(game, (struct runner_cue){opens, window, 0, over_chasm ? 0 : RUNNER_EXTRA_CUE, 0});
  add_arc(game, (struct arc){opens + window / 2, 0, RUNNER_JUMP_SPEED}, speed, 0);
  const float flight = (DOUBLE_FLIGHT_SECONDS + GROUND_MARGIN_SECONDS) * speed;
  const float landing = centre + flight;
  const float deck_end_least = landing + DECK_FEWEST_CHIPS * TRAIL_SPACING + LEDGE_REACH;
  if (over_chasm) {
    const float edge = ring_x + RUNNER_RING_WIDTH;
    push_hazard(game, (struct runner_hazard){edge, deck_end_least - LEDGE_END_SLACK - edge,
      RUNNER_CHASM, 0, 0});
  }
  add_deck(game, at, ring_x - PORTAL_DECK_BEFORE, landing,
    over_chasm ? deck_end_least : landing, 0);
}

static void add_down_portal(struct runner_game *game, float end, float speed) {
  const float ring_x = end - RUNNER_RING_WIDTH - DOWN_PORTAL_FROM_END * speed;
  game->portal = (struct runner_portal){ring_x, RUNNER_DECK_HIGH, 0, 1, 0};
  const float reaches = ring_x - RUNNER_HIT_SIZE / 2;
  push_cue(game, (struct runner_cue){reaches - DOWN_PORTAL_EARLIEST * speed,
    (DOWN_PORTAL_EARLIEST - DOWN_PORTAL_LATEST) * speed, RUNNER_DECK_HIGH, RUNNER_EXTRA_CUE, 0});
}

static void add_rope_pad(struct runner_game *game, struct placing at) {
  add_rope(game, at, 0);
  const float speed = at.speed;
  const struct flight leave = rope_flight(&game->ropes[0], RUNNER_ROPE_LET_GO, speed);
  const float pad_x = leave.x + PAD_FROM_SECONDS * leave.across;
  const float pad_end = pad_x + PAD_SECONDS * speed;
  push_platform(game, pad_x, pad_end - pad_x, RUNNER_LEDGE_HIGH);
  push_cue(game, (struct runner_cue){leave.x - ROPE_REACH,
    AIR_CUE_SECONDS * leave.across + ROPE_REACH, 0, RUNNER_AIR_CUE, 0});
  push_cue(game, (struct runner_cue){pad_x, pad_end - pad_x + RUNNER_HIT_SIZE / 2,
    RUNNER_LEDGE_HIGH, 1, 0});
  add_air_trail(game, leave);
  const float board = climb_seconds(RUNNER_JUMP_SPEED, RUNNER_DECK_HIGH - RUNNER_LEDGE_HIGH);
  const float deck_x = pad_x + DECK_FROM_PAD * PAD_SECONDS * speed;
  const float busy_from = air_jump_landing(leave) + GROUND_MARGIN_SECONDS * speed;
  add_deck(game, at, deck_x, pad_end + (board + GROUND_MARGIN_SECONDS) * speed, busy_from, 0);
}

static float air_jump_landing(struct flight leave) {
  float farthest = leave.x;
  for (int step = 0; step <= AIR_LANDING_STEPS; step++) {
    const float delay = AIR_CUE_SECONDS * (float)step / AIR_LANDING_STEPS;
    const float height = leave.height + leave.rise * delay - RUNNER_GRAVITY * delay * delay / 2;
    const float flight = delay + climb_seconds(RUNNER_AIR_JUMP_SPEED, -fmaxf(0, height));
    farthest = fmaxf(farthest, leave.x + leave.across * flight);
  }
  return farthest;
}

static void add_deck(struct runner_game *game, struct placing at, float x, float landing,
  float busy_from, int down) {
  const float speed = at.speed;
  const float length = between(game, DECK_SHORTEST_SECONDS, DECK_LONGEST_SECONDS) * speed;
  const float end = fmaxf(x + length, landing + DECK_FEWEST_CHIPS * TRAIL_SPACING + LEDGE_REACH);
  push_platform(game, x, end - x, RUNNER_DECK_HIGH);
  add_ledge_end_cue(game, end, RUNNER_DECK_HIGH, speed);
  const int shield = upper_shield_due(game, at.metres);
  add_deck_chips(game, RUNNER_DECK_HIGH, landing, end - LEDGE_REACH, shield ? at.metres : 0);
  const float ring_room = (DOWN_PORTAL_FROM_END + DOWN_PORTAL_REST) * speed + RUNNER_RING_WIDTH;
  const float busy_to = down ? end - ring_room : end;
  if (down) add_down_portal(game, end, speed);
  if (runner_zone_at(at.metres) >= DECK_BUSY_ZONE) add_busy_ground(game, at, busy_from, busy_to);
  const float edge_jump = climb_seconds(RUNNER_JUMP_SPEED, -RUNNER_DECK_HIGH);
  game->clear_from = fmaxf(game->clear_from, end);
  close_item(game, end, (edge_jump + GROUND_MARGIN_SECONDS) * speed, speed);
}

static void add_busy_ground(struct runner_game *game, struct placing at, float from, float to) {
  const float speed = at.speed;
  const float stack_room = (LEAD_SLACK_SECONDS + JUMP_SECONDS + at.window +
    GROUND_MARGIN_SECONDS) * speed + RUNNER_CHIP;
  game->clear_from = fmaxf(game->clear_from, from);
  game->course_end = fmaxf(game->course_end, from);
  const struct placing quiet = {speed, at.window, at.metres, 0};
  for (;;) {
    const float start = fmaxf(game->course_end, game->clear_from);
    const int bar = next_random(game) % 3 == 0;
    const float room = bar ? LONGEST_BAR + RUNNER_HIT_SIZE + GROUND_MARGIN_SECONDS * speed
      : stack_room;
    if (start + room > to || game->hazard_count > RUNNER_HAZARDS - 3) return;
    if (bar) add_bar(game, quiet);
    else add_stack(game, quiet, 1, -1);
  }
}

static void add_deck_chips(struct runner_game *game, float level, float from, float to,
  int shield_metres) {
  const int fits = (int)((to - from) / TRAIL_SPACING);
  const int count = fits < DECK_MOST_CHIPS ? fits : DECK_MOST_CHIPS;
  const int slot = 1 + game->deck_slot;
  game->deck_slot = (game->deck_slot + 1) % (RUNNER_DECKS - 1);
  game->deck_left[slot] = 0;
  game->deck_points[slot] = 0;
  for (int i = 0; i < count; i++) {
    const float centre = from + TRAIL_SPACING * ((float)i + 0.5f);
    const int shield = shield_metres && i == count / 2;
    const float size = shield ? RUNNER_SHIELD_SIZE : RUNNER_PICKUP_SIZE;
    const int kind = shield ? RUNNER_SHIELD_CHIP : RUNNER_YELLOW_CHIP;
    struct runner_pickup *added = add_pickup(game, centre - size / 2,
      level + (RUNNER_SIZE - size) / 2, kind);
    if (!added || shield) continue;
    game->pickup_decks[added - game->pickups] = (uint8_t)slot;
    game->deck_left[slot]++;
  }
  if (shield_metres) game->next_shield = next_shield_at(game, shield_metres);
}

static void add_air_trail(struct runner_game *game, struct flight leave) {
  for (int i = 0; i < 2; i++) {
    add_air_jump_chip(game, leave, AIR_TRAIL_FIRST + AIR_TRAIL_STEP * (float)i);
  }
}

static void add_air_jump_chip(struct runner_game *game, struct flight leave, float after) {
  const float delay = AIR_TRAIL_DELAY;
  const float jumps_at = leave.height + leave.rise * delay - RUNNER_GRAVITY * delay * delay / 2;
  const float up = jumps_at + RUNNER_AIR_JUMP_SPEED * after - RUNNER_GRAVITY * after * after / 2;
  const float centre = leave.x + leave.across * (delay + after);
  add_pickup(game, centre - RUNNER_PICKUP_SIZE / 2, up + LIFT, RUNNER_YELLOW_CHIP);
}

static float item_start(const struct runner_game *game, float before) {
  return fmaxf(game->course_end, game->clear_from + before);
}

static void close_item(struct runner_game *game, float end, float after, float speed) {
  const int metres = metres_at(game, end);
  game->clear_from = fmaxf(game->clear_from, end + after + GROUND_MARGIN_SECONDS * speed);
  game->item_end = end;
  game->course_end = end + spacing_seconds(metres) * speed;
}

static void push_hazard(struct runner_game *game, struct runner_hazard hazard) {
  if (game->hazard_count < RUNNER_HAZARDS) game->hazards[game->hazard_count++] = hazard;
}

static void push_platform(struct runner_game *game, float x, float width, float height) {
  if (game->platform_count >= RUNNER_PLATFORMS) return;
  game->platforms[game->platform_count++] = (struct runner_platform){x, width, height};
}

static void push_cue(struct runner_game *game, struct runner_cue cue) {
  if (game->cue_count < RUNNER_CUES) game->cues[game->cue_count++] = cue;
}

static void add_ledge_end_cue(struct runner_game *game, float end, float level, float speed) {
  const float leaves = end + RUNNER_HIT_SIZE / 2;
  const float width = GROUND_MARGIN_SECONDS * speed;
  push_cue(game, (struct runner_cue){leaves - width, width, level, 1, 0});
}

static void add_arc(struct runner_game *game, struct arc arc, float speed, int metres) {
  const float apex = arc.rise / RUNNER_GRAVITY;
  for (int step = -2; step <= 2; step++) {
    const float seconds = apex + (float)step * TRAIL_SPACING / speed;
    const float up = arc.rise * seconds - RUNNER_GRAVITY * seconds * seconds / 2;
    if (seconds <= 0 || up < TRAIL_LOWEST) continue;
    const float centre = arc.x + speed * seconds;
    const int middle = step == 0 && metres;
    const float size = middle ? RUNNER_SHIELD_SIZE : RUNNER_PICKUP_SIZE;
    const float y = arc.height + up + (RUNNER_SIZE - size) / 2;
    add_pickup(game, centre - size / 2, y, middle ? RUNNER_SHIELD_CHIP : RUNNER_YELLOW_CHIP);
    if (middle) game->next_shield = next_shield_at(game, metres);
  }
}

static void add_ledge_trail(struct runner_game *game, float x, float width, float level,
  int metres) {
  const int count = (int)fminf(4, fmaxf(2, width / TRAIL_SPACING));
  for (int i = 0; i < count; i++) {
    const float centre = x + TRAIL_SPACING * ((float)i + 0.5f);
    const int middle = metres && i == count / 2;
    const float size = middle ? RUNNER_SHIELD_SIZE : RUNNER_PICKUP_SIZE;
    add_pickup(game, centre - size / 2, level + (RUNNER_SIZE - size) / 2,
      middle ? RUNNER_SHIELD_CHIP : RUNNER_YELLOW_CHIP);
  }
  if (metres) game->next_shield = next_shield_at(game, metres);
}

static void add_rope_trail(struct runner_game *game, const struct runner_rope *rope) {
  static const float phases[] = {0.35f, 0.55f, 0.75f};
  for (size_t i = 0; i < sizeof phases / sizeof phases[0]; i++) {
    struct runner_rope at = *rope;
    at.angle = rope_angle(rope, phases[i]);
    const float centre = runner_rope_end_x(&at);
    const float y = runner_rope_end_height(&at) - RUNNER_PICKUP_SIZE / 2;
    add_pickup(game, centre - RUNNER_PICKUP_SIZE / 2, y, RUNNER_YELLOW_CHIP);
  }
}

static struct runner_pickup *add_pickup(struct runner_game *game, float x, float y, int kind) {
  const int slots = metres_at(game, x) < RUNNER_ZONE_METRES ? ZONE_ONE_PICKUPS : RUNNER_PICKUPS;
  for (int i = 0; i < slots; i++) {
    if (game->pickups[i].shown) continue;
    game->pickups[i] = (struct runner_pickup){x, y, 1, (uint8_t)kind, 0};
    game->pickup_decks[i] = 0;
    return &game->pickups[i];
  }
  return NULL;
}

static int shield_due(const struct runner_game *game, int metres) {
  if (metres < game->next_shield || game->shields >= RUNNER_MOST_SHIELDS) return 0;
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    const struct runner_pickup *pickup = &game->pickups[i];
    if (pickup->shown && pickup->kind == RUNNER_SHIELD_CHIP) return 0;
  }
  return 1;
}

static int upper_shield_due(const struct runner_game *game, int metres) {
  return runner_zone_at(metres) >= 3 && shield_due(game, metres);
}

static int next_shield_at(const struct runner_game *game, int metres) {
  const int zone = runner_zone_at(metres);
  if (zone < 3) return game->next_shield + SHIELD_METRES;
  return metres + SHIELD_METRES * (zone - 1) * (zone - 1) / 2;
}

static float rope_landing(const struct runner_rope *rope, float phase, float speed) {
  const struct flight leave = rope_flight(rope, phase, speed);
  return leave.x + leave.across * climb_seconds(leave.rise, -leave.height);
}

static float shortest_rope_landing(const struct runner_rope *rope, float speed) {
  float nearest = rope_landing(rope, RUNNER_ROPE_LET_GO, speed);
  for (int step = 0; step < ROPE_LANDING_STEPS; step++) {
    const float phase = RUNNER_ROPE_HOLD + (RUNNER_ROPE_LET_GO - RUNNER_ROPE_HOLD) *
      (float)step / ROPE_LANDING_STEPS;
    nearest = fminf(nearest, rope_landing(rope, phase, speed));
  }
  return nearest;
}

static struct flight rope_flight(const struct runner_rope *rope, float phase, float speed) {
  struct runner_rope at = *rope;
  at.angle = rope_angle(rope, phase);
  const float length = runner_rope_length(rope);
  const float turn = rope_turn_rate(rope, phase, speed);
  const float rise = fmaxf(0, length * sinf(at.angle) * turn);
  const float across = fmaxf(speed, length * cosf(at.angle) * turn);
  const float height = runner_rope_end_height(&at) - RUNNER_SIZE / 2;
  return (struct flight){runner_rope_end_x(&at), height, rise, across};
}

static unsigned advance_step(struct runner_game *game, int ms) {
  if (game->respawn_ms > 0) return advance_respawn(game, ms);
  count_down(&game->blinking_ms, ms);
  const float seconds = (float)ms / 1000.0f;
  unsigned events = 0;
  struct runner_rope *held = held_rope(game);
  if (held) events |= swing(game, held, seconds);
  else scroll(game, course_speed(game) * seconds);
  events |= count_metres(game);
  if (!held && !(events & RUNNER_LET_GO)) events |= move_runner(game, seconds);
  sway_ropes(game, seconds);
  count_down(&game->coyote_ms, ms);
  count_down(&game->buffer_ms, ms);
  if (game->respawn_ms || game->over) return events;
  events |= catch_rope(game);
  events |= pass_portal(game);
  events |= meet_flyers(game);
  if (game->respawn_ms || game->over) return events;
  events |= collide(game);
  if (game->respawn_ms || game->over) return events;
  events |= collect(game);
  return events | count_score(game, events);
}

static unsigned count_score(struct runner_game *game, unsigned events) {
  const int was_full = runner_score_full(game);
  if (was_full && events & (RUNNER_BOUNCE | RUNNER_CHIP_TAKEN)) game->last_points = 0;
  if (was_full && events & RUNNER_DECK_BONUS) game->last_bonus = 0;
  if (game->chip_points > RUNNER_TOP_SCORE) game->chip_points = RUNNER_TOP_SCORE;
  if (game->metre_points > RUNNER_TOP_SCORE - game->chip_points) {
    game->metre_points = RUNNER_TOP_SCORE - game->chip_points;
  }
  game->score = game->metre_points + game->chip_points;
  return runner_score_full(game) && !was_full ? RUNNER_SCORE_FULL : 0;
}

static void count_down(int *timer, int ms) {
  *timer = *timer > ms ? *timer - ms : 0;
}

static unsigned count_beam(int *timer, int ms, int duration_ms) {
  const int was = *timer;
  count_down(timer, ms);
  return crossed(was, *timer, duration_ms - beam_landing_ms(duration_ms)) ? RUNNER_BEAM_LANDED : 0;
}

static unsigned count_start_beam(struct runner_game *game, int ms) {
  const int was = game->beam_ms;
  count_down(&game->beam_ms, ms);
  const int landing_left = RUNNER_START_MS - beam_landing_ms(RUNNER_BEAM_MS);
  return crossed(was, game->beam_ms, landing_left) ? RUNNER_BEAM_LANDED : 0;
}

static int beam_landing_ms(int duration_ms) {
  return duration_ms * BEAM_LAND_PERCENT / 100;
}

static int crossed(int was, int now, int mark) {
  return was > mark && now <= mark;
}

static unsigned advance_respawn(struct runner_game *game, int ms) {
  const int was = game->respawn_ms;
  unsigned events = count_beam(&game->respawn_ms, ms, RUNNER_RESPAWN_BEAM_MS);
  if (crossed(was, game->respawn_ms, RUNNER_RESPAWN_BEAM_MS)) {
    clear_landing(game);
    events |= RUNNER_BEAM_START;
  }
  if (!game->respawn_ms) revive(game);
  return events;
}

static float course_speed(const struct runner_game *game) {
  return fmaxf(runner_speed(game), game->carry);
}

static void scroll(struct runner_game *game, float distance) {
  for (int i = 0; i < game->hazard_count; i++) game->hazards[i].x -= distance;
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    struct runner_pickup *pickup = &game->pickups[i];
    pickup->x -= distance;
    if (pickup->x + RUNNER_PICKUP_SIZE < BEHIND_FIELD) pickup->shown = 0;
    const int behind = pickup->x + RUNNER_PICKUP_SIZE < RUNNER_X;
    const int missed = pickup->shown && !pickup->passed && behind;
    if (!missed) continue;
    pickup->passed = 1;
    if (pickup->kind == RUNNER_YELLOW_CHIP) game->streak = 0;
    if (game->pickup_decks[i]) game->deck_left[game->pickup_decks[i]] = -1;
  }
  for (int i = 0; i < game->platform_count; i++) game->platforms[i].x -= distance;
  for (int i = 0; i < game->cue_count; i++) game->cues[i].x -= distance;
  game->zone_post -= distance;
  game->portal.x -= distance;
  if (game->portal.x + RUNNER_RING_WIDTH < BEHIND_FIELD) game->portal.shown = 0;
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    struct runner_flyer *flyer = &game->flyers[i];
    flyer->x -= distance;
    if (flyer->x + RUNNER_FLYER_SIZE < BEHIND_FIELD) flyer->shown = 0;
  }
  for (int i = 0; i < RUNNER_ROPES; i++) {
    struct runner_rope *rope = &game->ropes[i];
    rope->x -= distance;
    rope->back -= distance;
    if (rope->x + RUNNER_ROPE_LENGTH < BEHIND_FIELD) rope->shown = 0;
  }
  game->course_end -= distance;
  game->clear_from -= distance;
  game->item_end -= distance;
  game->scenery += distance / 2;
  game->metre_part += distance;
  while (game->metre_part >= RUNNER_UNITS_PER_METRE) {
    game->metre_part -= RUNNER_UNITS_PER_METRE;
    game->metre_points += game->zone;
    game->metres++;
  }
  drop_passed(game);
  extend_course(game);
}

static void drop_passed(struct runner_game *game) {
  int kept = 0;
  for (int i = 0; i < game->hazard_count; i++) {
    const struct runner_hazard *hazard = &game->hazards[i];
    if (hazard->x + hazard->width >= BEHIND_FIELD) game->hazards[kept++] = *hazard;
  }
  game->hazard_count = kept;
  kept = 0;
  for (int i = 0; i < game->platform_count; i++) {
    const struct runner_platform *platform = &game->platforms[i];
    if (platform->x + platform->width >= BEHIND_FIELD) game->platforms[kept++] = *platform;
  }
  game->platform_count = kept;
  kept = 0;
  for (int i = 0; i < game->cue_count; i++) {
    const struct runner_cue *cue = &game->cues[i];
    if (cue->x + cue->width >= RUNNER_CENTRE - CUE_BEHIND) game->cues[kept++] = *cue;
  }
  game->cue_count = kept;
}

static unsigned move_runner(struct runner_game *game, float seconds) {
  if (game->grounded) {
    if (standing(game)) return bounce(game);
    game->grounded = 0;
    game->coyote_ms = RUNNER_COYOTE_MS;
    game->rise = 0;
    game->fell = game->height;
  }
  const float was = game->height;
  game->rise -= RUNNER_GRAVITY * seconds;
  game->height += game->rise * seconds;
  if (game->height > RUNNER_CEILING) {
    game->height = RUNNER_CEILING;
    game->rise = fminf(game->rise, 0);
  }
  game->fell = fmaxf(game->fell, game->height);
  const float ledge = ledge_crossed(game, was);
  if (ledge > 0) return land(game, ledge);
  if (game->height > 0) return 0;
  const int supported = ground_under(game, 0);
  if (was >= 0 && supported) return land(game, 0) | bounce(game);
  if (supported || game->height <= -FALL_DEPTH) {
    game->height = fmaxf(game->height, -FALL_DEPTH);
    return lose_life(game, RUNNER_FALL);
  }
  return 0;
}

static int standing(const struct runner_game *game) {
  if (game->height > 0) return surface_under(game, game->height, 0);
  return ground_under(game, 0);
}

static float ledge_crossed(const struct runner_game *game, float was) {
  if (game->rise > 0) return 0;
  float highest = 0;
  for (int i = 0; i < game->platform_count; i++) {
    const struct runner_platform *platform = &game->platforms[i];
    const int crossed = was >= platform->height && game->height <= platform->height;
    if (crossed && platform->height > highest && surface_under(game, platform->height, 0)) {
      highest = platform->height;
    }
  }
  return highest;
}

static unsigned land(struct runner_game *game, float level) {
  game->height = level;
  game->rise = 0;
  game->grounded = 1;
  game->air_jumped = 0;
  game->coyote_ms = 0;
  game->sprung = 0;
  game->carry = 0;
  game->fell -= level;
  if (!game->buffer_ms) return RUNNER_LAND;
  game->buffer_ms = 0;
  return RUNNER_LAND | take_off(game, RUNNER_JUMP_SPEED);
}

static unsigned bounce(struct runner_game *game) {
  if (!game->grounded || game->height > 0 || !spring_under(game)) return 0;
  game->rise = RUNNER_SPRING_SPEED;
  game->grounded = 0;
  game->air_jumped = 0;
  game->coyote_ms = 0;
  game->buffer_ms = 0;
  game->sprung = 1;
  game->fell = 0;
  return RUNNER_SPRUNG;
}

static int spring_under(const struct runner_game *game) {
  if (game->height > 0) return 0;
  const struct span across = {RUNNER_X + HIT_INSET, RUNNER_X + HIT_INSET + RUNNER_HIT_SIZE};
  for (int i = 0; i < game->hazard_count; i++) {
    const struct runner_hazard *hazard = &game->hazards[i];
    const struct span spring = {hazard->x, hazard->x + hazard->width};
    if (hazard->kind == RUNNER_SPRING && overlaps(across, spring)) return 1;
  }
  return 0;
}

static unsigned take_off(struct runner_game *game, float speed) {
  const int from_ground = game->grounded || game->coyote_ms > 0;
  if (from_ground) game->fell = game->height;
  game->rise = speed;
  game->grounded = 0;
  game->coyote_ms = 0;
  game->buffer_ms = 0;
  if (from_ground) return RUNNER_JUMP;
  game->air_jumped = 1;
  return RUNNER_AIR_JUMP;
}

static int lands_soon(const struct runner_game *game) {
  if (game->height < 0) return 0;
  const float rise = game->rise;
  const float speed = course_speed(game);
  for (int i = -1; i < game->platform_count; i++) {
    const float level = i < 0 ? 0 : game->platforms[i].height;
    if (level > game->height) continue;
    const float drop = game->height - level;
    const float seconds = (rise + sqrtf(rise * rise + 2 * RUNNER_GRAVITY * drop)) / RUNNER_GRAVITY;
    if (seconds * 1000.0f > RUNNER_BUFFER_MS) continue;
    const float ahead = seconds * speed;
    if (i < 0 ? ground_under(game, ahead) : surface_under(game, level, ahead)) return 1;
  }
  return 0;
}

static int surface_under(const struct runner_game *game, float level, float ahead) {
  const float left = RUNNER_X + HIT_INSET + ahead;
  const float right = left + RUNNER_HIT_SIZE;
  for (int i = 0; i < game->platform_count; i++) {
    const struct runner_platform *platform = &game->platforms[i];
    if (fabsf(platform->height - level) > 0.5f) continue;
    if (platform->x < right && platform->x + platform->width > left) return 1;
  }
  return 0;
}

static int ground_under(const struct runner_game *game, float ahead) {
  const float left = RUNNER_X + HIT_INSET + ahead;
  const float right = left + RUNNER_HIT_SIZE;
  for (int i = 0; i < game->hazard_count; i++) {
    const struct runner_hazard *hazard = &game->hazards[i];
    if (hazard->kind != RUNNER_GAP && hazard->kind != RUNNER_CHASM) continue;
    if (hazard->x <= left && hazard->x + hazard->width >= right) return 0;
  }
  return 1;
}

static unsigned swing(struct runner_game *game, struct runner_rope *rope, float seconds) {
  const float was = sinf(rope->angle);
  const int swings_on = runner_rope_swings_on(rope);
  rope->phase += seconds * runner_speed(game) / ROPE_BEAT;
  if (!swings_on) rope->phase = fminf(rope->phase, RUNNER_ROPE_LET_GO);
  if (rope->phase >= 2) {
    rope->phase -= 2;
    rope->swings++;
  }
  rope->angle = rope_angle(rope, rope->phase);
  const float apart = runner_rope_end_x(rope) - RUNNER_CENTRE;
  const float swung = runner_rope_length(rope) * (sinf(rope->angle) - was);
  const float most = PULL_IN_SPEED * seconds;
  scroll(game, swung + fmaxf(-most, fminf(most, apart - swung)));
  game->height = runner_rope_end_height(rope) - RUNNER_SIZE / 2;
  const int swing_over = !swings_on && rope->phase >= RUNNER_ROPE_LET_GO;
  if (swing_over || may_let_go(game, rope)) return let_go(game, rope);
  return 0;
}

static void sway_ropes(struct runner_game *game, float seconds) {
  for (int i = 0; i < RUNNER_ROPES; i++) {
    struct runner_rope *rope = &game->ropes[i];
    if (!rope->shown || rope->held) continue;
    if (!rope->spent) {
      place_free_rope(rope);
      continue;
    }
    rope->phase += seconds * runner_speed(game) / ROPE_BEAT;
    rope->angle = rope_angle(rope, rope->phase);
  }
}

static unsigned catch_rope(struct runner_game *game) {
  if (game->grounded || game->respawn_ms || runner_rope_held(game)) return 0;
  for (int i = 0; i < RUNNER_ROPES; i++) {
    struct runner_rope *rope = &game->ropes[i];
    if (!rope->shown || rope->spent || !rope_within(rope, game->height, ROPE_REACH)) continue;
    const float reach = (RUNNER_CENTRE - rope->x) / runner_rope_length(rope);
    const float limit = sinf(rope_swing(rope));
    const float angle = asinf(fmaxf(-limit, fminf(limit, reach)));
    const float phase = acosf(fmaxf(-1, fminf(1, -angle / rope_swing(rope)))) / PI;
    if (phase < RUNNER_ROPE_LET_GO) return hold_rope(game, rope, phase);
  }
  return 0;
}

static unsigned hold_rope(struct runner_game *game, struct runner_rope *rope, float phase) {
  rope->held = 1;
  rope->swings = 1;
  rope->phase = phase;
  rope->angle = rope_angle(rope, phase);
  game->height = runner_rope_end_height(rope) - RUNNER_SIZE / 2;
  game->rise = 0;
  game->air_jumped = 0;
  game->coyote_ms = 0;
  game->buffer_ms = 0;
  game->sprung = 0;
  return RUNNER_CATCH;
}

static unsigned press_on_rope(struct runner_game *game, struct runner_rope *rope) {
  if (!rope_ready(rope)) return 0;
  rope->asked = 1;
  return may_let_go(game, rope) ? let_go(game, rope) : 0;
}

static int may_let_go(const struct runner_game *game, const struct runner_rope *rope) {
  if (!rope->asked && rope->swings < LAST_SWING) return 0;
  if (rope->leap || !rope_ready(rope)) return 0;
  return !rope->linked || flight_meets_rope(game, rope_flight(rope, rope->phase,
    runner_speed(game)), FORECAST_REACH);
}

static unsigned let_go(struct runner_game *game, struct runner_rope *rope) {
  const struct flight leave = rope_flight(rope, rope->phase, runner_speed(game));
  game->rise = leave.rise;
  game->carry = leave.across;
  game->fell = game->height;
  rope->held = 0;
  rope->spent = 1;
  const int jumps = rope->leap && rope->asked;
  return RUNNER_LET_GO | (jumps ? take_off(game, RUNNER_AIR_JUMP_SPEED) : 0);
}

static float rope_angle(const struct runner_rope *rope, float phase) {
  return -rope_swing(rope) * cosf(PI * phase);
}

static float rope_turn_rate(const struct runner_rope *rope, float phase, float speed) {
  return rope_swing(rope) * PI * sinf(PI * phase) * speed / ROPE_BEAT;
}

static unsigned pass_portal(struct runner_game *game) {
  struct runner_portal *portal = &game->portal;
  if (!portal->shown || portal->used || runner_rope_held(game)) return 0;
  const struct span across = {RUNNER_X + HIT_INSET, RUNNER_X + HIT_INSET + RUNNER_HIT_SIZE};
  const struct span up = {game->height + HIT_INSET, game->height + HIT_INSET + RUNNER_HIT_SIZE};
  const struct span ring_across = {portal->x, portal->x + RUNNER_RING_WIDTH};
  const struct span ring_up = {portal->entry, portal->entry + RUNNER_RING_HEIGHT};
  if (!overlaps(across, ring_across) || !overlaps(up, ring_up)) return 0;
  portal->used = 1;
  game->height = fminf(RUNNER_CEILING, game->height + portal->exit - portal->entry);
  game->fell = game->height;
  game->air_jumped = 0;
  game->buffer_ms = 0;
  return RUNNER_PORTAL;
}

static unsigned meet_flyers(struct runner_game *game) {
  if (runner_rope_held(game)) return 0;
  const struct span across = {RUNNER_X + HIT_INSET, RUNNER_X + HIT_INSET + RUNNER_HIT_SIZE};
  const struct span up = {game->height + HIT_INSET, game->height + HIT_INSET + RUNNER_HIT_SIZE};
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    struct runner_flyer *flyer = &game->flyers[i];
    if (!flyer->shown) continue;
    const float low = runner_flyer_height(game, flyer);
    const float top = low + RUNNER_FLYER_SIZE - FLYER_INSET;
    const struct span body_across = {flyer->x + FLYER_INSET,
      flyer->x + RUNNER_FLYER_SIZE - FLYER_INSET};
    const struct span body_up = {low + FLYER_INSET, top};
    if (!overlaps(across, body_across) || !overlaps(up, body_up)) continue;
    const int from_above = game->rise < 0 && up.left >= top - BOUNCE_TOP_REACH;
    if (!from_above) {
      if (game->blinking_ms > 0) continue;
      return lose_life(game, RUNNER_CRASH);
    }
    flyer->shown = 0;
    game->rise = RUNNER_AIR_JUMP_SPEED;
    game->air_jumped = 0;
    game->fell = game->height;
    game->buffer_ms = 0;
    game->last_points = RUNNER_BOUNCE_POINTS * game->zone;
    game->chip_points += game->last_points;
    return RUNNER_BOUNCE;
  }
  return 0;
}

static unsigned collide(struct runner_game *game) {
  if (game->blinking_ms > 0 || runner_rope_held(game)) return 0;
  for (int i = 0; i < game->hazard_count; i++) {
    if (hits(game, &game->hazards[i])) return lose_life(game, RUNNER_CRASH);
  }
  return 0;
}

static int hits(const struct runner_game *game, const struct runner_hazard *hazard) {
  const struct span across = {RUNNER_X + HIT_INSET, RUNNER_X + HIT_INSET + RUNNER_HIT_SIZE};
  const struct span up = {game->height + HIT_INSET, game->height + HIT_INSET + RUNNER_HIT_SIZE};
  if (hazard->kind == RUNNER_STACK) {
    const struct span stack_across = {hazard->x + CHIP_INSET, hazard->x + RUNNER_CHIP - CHIP_INSET};
    const struct span stack_up = {0, hazard->height * RUNNER_CHIP - CHIP_INSET};
    return overlaps(across, stack_across) && overlaps(up, stack_up);
  }
  if (hazard->kind != RUNNER_BAR) return 0;
  const struct span bar_across = {hazard->x, hazard->x + hazard->width};
  const struct span bar_up = {RUNNER_BAR_LOW, RUNNER_BAR_LOW + RUNNER_BAR_HEIGHT};
  return overlaps(across, bar_across) && overlaps(up, bar_up);
}

static unsigned collect(struct runner_game *game) {
  const struct span across = {RUNNER_X, RUNNER_X + RUNNER_SIZE};
  const struct span up = {game->height, game->height + RUNNER_SIZE};
  unsigned events = 0;
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    struct runner_pickup *pickup = &game->pickups[i];
    if (!pickup->shown) continue;
    const float size = pickup->kind == RUNNER_SHIELD_CHIP ? RUNNER_SHIELD_SIZE : RUNNER_PICKUP_SIZE;
    const struct span pickup_across = {pickup->x, pickup->x + size};
    const struct span pickup_up = {pickup->y, pickup->y + size};
    if (!overlaps(across, pickup_across) || !overlaps(up, pickup_up)) continue;
    pickup->shown = 0;
    if (pickup->kind == RUNNER_SHIELD_CHIP) {
      if (game->shields < RUNNER_MOST_SHIELDS) game->shields++;
      events |= RUNNER_SHIELD_TAKEN;
      continue;
    }
    if (game->streak < RUNNER_STREAK_TOP) game->streak++;
    game->last_points = RUNNER_CHIP_POINTS * game->streak * game->zone;
    game->chip_points += game->last_points;
    game->chips++;
    events |= RUNNER_CHIP_TAKEN | finish_deck(game, game->pickup_decks[i]);
  }
  return events;
}

static unsigned finish_deck(struct runner_game *game, int slot) {
  if (!slot || game->deck_left[slot] <= 0) return 0;
  game->deck_points[slot] += game->last_points;
  if (--game->deck_left[slot]) return 0;
  game->last_bonus = game->deck_points[slot];
  game->chip_points += game->last_bonus;
  return RUNNER_DECK_BONUS;
}

static unsigned count_metres(struct runner_game *game) {
  unsigned events = 0;
  while (game->metres >= game->next_milestone) {
    game->next_milestone += RUNNER_MILESTONE_METRES;
    events |= RUNNER_MILESTONE;
  }
  if (game->zone < game->course_zone && game->zone_post <= RUNNER_CENTRE) {
    game->zone = game->course_zone;
    game->theme = game->course_theme;
    events |= RUNNER_ZONE;
  }
  while (game->metres >= game->next_bonus) {
    game->next_bonus *= 2;
    if (game->lives >= RUNNER_MOST_LIVES || game_difficulty_free_play()) continue;
    game->lives++;
    events |= RUNNER_LIFE_GAINED;
  }
  const int flagged = game->best_metres >= RUNNER_BEST_FLAG_METRES;
  if (flagged && !game->best_passed && game->metres >= game->best_metres) {
    game->best_passed = 1;
    events |= RUNNER_BEST_PASSED;
  }
  return events;
}

static unsigned lose_life(struct runner_game *game, unsigned cause) {
  game->buffer_ms = 0;
  game->streak = 0;
  if (game->shields > 0) {
    game->shields--;
    if (cause == RUNNER_CRASH) game->blinking_ms = RUNNER_BLINKING_MS;
    else game->respawn_ms = RUNNER_SHIELD_FALL_MS;
    return cause | RUNNER_SHIELD_BROKEN;
  }
  if (!game_difficulty_free_play()) game->lives--;
  if (game->lives > 0) {
    game->respawn_ms = RUNNER_RESPAWN_MS;
    return cause | RUNNER_LIFE_LOST;
  }
  game->over = 1;
  return cause | RUNNER_LIFE_LOST | RUNNER_GAME_OVER;
}

static void revive(struct runner_game *game) {
  clear_landing(game);
  game->height = 0;
  game->rise = 0;
  game->carry = 0;
  game->grounded = 1;
  game->air_jumped = 0;
  game->sprung = 0;
  game->coyote_ms = 0;
  game->blinking_ms = RUNNER_BLINKING_MS;
}

static void clear_landing(struct runner_game *game) {
  struct span cleared = {RUNNER_X - RUNNER_CHIP,
    RUNNER_X + RUNNER_SIZE + CLEARED_SECONDS * runner_speed(game)};
  for (float was = 0; was != cleared.right;) {
    was = cleared.right;
    cleared.right = item_reach(game, cleared);
  }
  int kept = 0;
  for (int i = 0; i < game->hazard_count; i++) {
    const struct runner_hazard *hazard = &game->hazards[i];
    const struct span spot = {hazard->x, hazard->x + hazard->width};
    if (!overlaps(spot, cleared)) game->hazards[kept++] = *hazard;
  }
  game->hazard_count = kept;
  kept = 0;
  for (int i = 0; i < game->platform_count; i++) {
    const struct runner_platform *platform = &game->platforms[i];
    const struct span spot = {platform->x, platform->x + platform->width};
    if (!overlaps(spot, cleared)) game->platforms[kept++] = *platform;
  }
  game->platform_count = kept;
  kept = 0;
  for (int i = 0; i < game->cue_count; i++) {
    const struct runner_cue *cue = &game->cues[i];
    const struct span spot = {cue->x, cue->x + cue->width};
    if (!overlaps(spot, cleared)) game->cues[kept++] = *cue;
  }
  game->cue_count = kept;
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    struct runner_pickup *pickup = &game->pickups[i];
    const struct span spot = {pickup->x, pickup->x + RUNNER_SHIELD_SIZE};
    if (overlaps(spot, cleared)) pickup->shown = 0;
  }
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    struct runner_flyer *flyer = &game->flyers[i];
    const struct span spot = {flyer->x, flyer->x + RUNNER_FLYER_SIZE};
    if (overlaps(spot, cleared)) flyer->shown = 0;
  }
  const struct span ring = {game->portal.x, game->portal.x + RUNNER_RING_WIDTH};
  if (overlaps(ring, cleared)) game->portal.shown = 0;
  for (int i = 0; i < RUNNER_ROPES; i++) {
    struct runner_rope *rope = &game->ropes[i];
    if (!rope->shown || !overlaps(rope_reach(rope), cleared)) continue;
    rope->shown = 0;
    rope->held = 0;
    rope->spent = 1;
  }
}

static float item_reach(const struct runner_game *game, struct span cleared) {
  const float speed = runner_speed(game);
  float right = cleared.right;
  for (int i = 0; i < game->hazard_count; i++) {
    const struct runner_hazard *hazard = &game->hazards[i];
    const struct span spot = {hazard->x, hazard->x + hazard->width};
    const int cut = overlaps(spot, cleared) || (hazard->inside && i > 0 &&
      game->hazards[i - 1].x < cleared.right);
    if (cut) right = fmaxf(right, spot.right);
  }
  for (int i = 0; i < game->platform_count; i++) {
    const struct runner_platform *platform = &game->platforms[i];
    const struct span spot = {platform->x, platform->x + platform->width};
    if (overlaps(spot, cleared)) right = fmaxf(right, spot.right);
  }
  for (int i = 0; i < game->cue_count; i++) {
    const struct runner_cue *cue = &game->cues[i];
    const struct span spot = {cue->x, cue->x + cue->width};
    if (overlaps(spot, cleared)) right = fmaxf(right, spot.right + CUE_ITEM_SECONDS * speed);
  }
  for (int i = 0; i < RUNNER_ROPES; i++) {
    const struct span hanging = rope_reach(&game->ropes[i]);
    if (game->ropes[i].shown && overlaps(hanging, cleared)) right = fmaxf(right, hanging.right);
  }
  return right;
}

static struct span rope_reach(const struct runner_rope *rope) {
  return (struct span){rope->x - 2 * RUNNER_ROPE_LENGTH, rope->x + RUNNER_ROPE_LENGTH};
}

static const struct runner_cue *cue_due(const struct runner_game *game, int extra) {
  for (int i = 0; i < game->cue_count; i++) {
    const struct runner_cue *cue = &game->cues[i];
    if (cue->used || bait_cue(cue) || (cue->extra != RUNNER_NEEDED_CUE) != extra) continue;
    if (RUNNER_CENTRE < cue->x || RUNNER_CENTRE >= cue->x + cue->width) continue;
    if (cue->extra == RUNNER_AIR_CUE) {
      const int airborne = !game->grounded && !game->coyote_ms && !game->air_jumped;
      if (airborne && !runner_rope_held(game)) return cue;
      continue;
    }
    const float off = fabsf(game->height - cue->level);
    const int on_level = game->grounded ? off < 0.5f : game->coyote_ms > 0 && off < 20.0f;
    if (on_level && !runner_rope_held(game)) return cue;
  }
  return NULL;
}

static const struct runner_cue *bait_cue_due(const struct runner_game *game) {
  for (int i = 0; i < game->cue_count; i++) {
    const struct runner_cue *cue = &game->cues[i];
    if (cue->used || !bait_cue(cue)) continue;
    if (RUNNER_CENTRE < cue->x || RUNNER_CENTRE >= cue->x + cue->width) continue;
    const int airborne = !game->grounded && !game->coyote_ms && !game->air_jumped;
    const int on_ground = game->grounded && fabsf(game->height) < 0.5f;
    if (cue->extra == RUNNER_BAIT_AIR_CUE ? airborne : on_ground) return cue;
  }
  return NULL;
}

static int bait_cue(const struct runner_cue *cue) {
  return cue->extra == RUNNER_BAIT_CUE || cue->extra == RUNNER_BAIT_AIR_CUE;
}

static void use_cue(struct runner_game *game, const struct runner_cue *cue) {
  if (cue) game->cues[cue - game->cues].used = 1;
}

static int air_jump_due(const struct runner_game *game) {
  if (game->grounded || game->sprung || game->air_jumped || game->coyote_ms > 0) return 0;
  if (game->carry > 0) return 0;
  const struct runner_hazard *hazard = next_hazard(game);
  if (!hazard || hazard->kind != RUNNER_STACK || hazard->height != RUNNER_TALLEST_STACK) return 0;
  const float speed = runner_speed(game);
  const float ahead = hazard_centre(hazard) - RUNNER_CENTRE;
  if (ahead <= 0 || ahead > TALL_LEAD_SECONDS * speed) return 0;
  const float top = hazard->height * RUNNER_CHIP - CHIP_INSET - HIT_INSET + AIR_CLEARANCE;
  const float reaches = hazard->x + CHIP_INSET - (RUNNER_X + HIT_INSET + RUNNER_HIT_SIZE);
  const float leaves = hazard->x + RUNNER_CHIP - CHIP_INSET - (RUNNER_X + HIT_INSET);
  return air_height(game, reaches / speed) >= top && air_height(game, leaves / speed) >= top;
}

static float air_height(const struct runner_game *game, float seconds) {
  const float after = fmaxf(0, seconds);
  return game->height + RUNNER_AIR_JUMP_SPEED * after - RUNNER_GRAVITY * after * after / 2;
}

static const struct runner_hazard *next_hazard(const struct runner_game *game) {
  for (int i = 0; i < game->hazard_count; i++) {
    const struct runner_hazard *hazard = &game->hazards[i];
    if (hazard->x + hazard->width > RUNNER_X) return hazard;
  }
  return NULL;
}

static float hazard_centre(const struct runner_hazard *hazard) {
  return hazard->x + hazard->width / 2;
}

static float stack_lead(int height) {
  if (height == RUNNER_TALLEST_STACK) return TALL_LEAD_SECONDS;
  return height > 1 ? DOUBLE_LEAD_SECONDS : SINGLE_LEAD_SECONDS;
}

static float stack_flight(int height) {
  return height == RUNNER_TALLEST_STACK ? DOUBLE_FLIGHT_SECONDS : JUMP_SECONDS;
}

static float climb_seconds(float rise, float climb) {
  const float room = rise * rise - 2 * RUNNER_GRAVITY * climb;
  return (rise + sqrtf(fmaxf(0, room))) / RUNNER_GRAVITY;
}

static float rest_seconds(int metres) {
  const int zone = runner_zone_at(metres);
  const float shorter = ZONE_REST_STEP * (float)(zone - 3);
  if (zone >= 3) return fmaxf(SHORTEST_REST_SECONDS, TOP_SPACING_SECONDS - shorter);
  if (metres < 150) return 1.5f;
  if (metres < 250) return 1.4f;
  if (metres < 400) return 1.3f;
  if (metres < 600) return 1.2f;
  if (metres < 800) return 1.1f;
  if (metres < 1200) return 1.0f;
  if (metres < 1600) return 1.0f - 0.2f * (float)(metres - 1200) / 400.0f;
  return 0.8f;
}

static float spacing_seconds(int metres) {
  return metres >= TOP_SPEED_METRES ? TOP_SPACING_SECONDS : SPACING_SECONDS;
}

static int join_share(int metres) {
  if (metres < TOP_SPEED_METRES) return 0;
  if (metres < 1200) return 20;
  if (metres < 2000) return 20 + 40 * (metres - 1200) / 800;
  const int share = 60 + ZONE_JOIN_STEP * (runner_zone_at(metres) - 3);
  return share < 100 ? share : 100;
}

static int longest_run(int metres) {
  return 2 + (runner_zone_at(metres) - 1) / 4;
}

static int metres_at(const struct runner_game *game, float x) {
  return game->metres + (int)((x - RUNNER_X) / RUNNER_UNITS_PER_METRE);
}

static int widest_gap(float speed) {
  return (int)(WIDEST_GAP_SHARE * JUMP_SECONDS * speed);
}

static float chasm_width(float speed) {
  return fminf(CHASM_SHARE * DOUBLE_FLIGHT_SECONDS * speed, WIDEST_CHASM);
}

static int overlaps(struct span one, struct span other) {
  return one.left < other.right && other.left < one.right;
}

static float between(struct runner_game *game, float low, float high) {
  const float share = (float)(next_random(game) % 1000) / 1000.0f;
  return low + (high - low) * share;
}

static uint32_t next_random(struct runner_game *game) {
  uint32_t value = game->seed;
  value ^= value << 13;
  value ^= value >> 17;
  value ^= value << 5;
  game->seed = value;
  return value;
}
