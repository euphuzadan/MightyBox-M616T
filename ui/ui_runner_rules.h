#ifndef FREETVBOX_UI_RUNNER_RULES_H
#define FREETVBOX_UI_RUNNER_RULES_H

#include <stdint.h>

#define RUNNER_WIDTH 1000.0f
#define RUNNER_HEIGHT 600.0f
#define RUNNER_GROUND_Y 520.0f
#define RUNNER_GROUND_DEPTH 80.0f
#define RUNNER_X 220.0f
#define RUNNER_SIZE 44.0f
#define RUNNER_HIT_SIZE 32.0f
#define RUNNER_CHIP 40.0f
#define RUNNER_BAR_LOW 88.0f
#define RUNNER_BAR_HEIGHT 30.0f
#define RUNNER_PICKUP_SIZE 26.0f
#define RUNNER_SHIELD_SIZE 30.0f
#define RUNNER_UNITS_PER_METRE 40
#define RUNNER_GRAVITY 2800.0f
#define RUNNER_JUMP_SPEED 950.0f
#define RUNNER_AIR_JUMP_SPEED 760.0f
#define RUNNER_SPRING_SPEED 1200.0f
#define RUNNER_START_LIVES 3
#define RUNNER_MOST_LIVES 5
#define RUNNER_MOST_SHIELDS 3
#define RUNNER_BONUS_LIFE_METRES 500
#define RUNNER_MILESTONE_METRES 100
#define RUNNER_CHIP_POINTS 10
#define RUNNER_TOP_SCORE 9999999
#define RUNNER_STREAK_TOP 5
#define RUNNER_BUFFER_MS 120
#define RUNNER_COYOTE_MS 100
#define RUNNER_FIRST_HAZARD_MS 2000
#define RUNNER_RESPAWN_MS 1500
#define RUNNER_SHIELD_FALL_MS 600
#define RUNNER_BLINKING_MS 1000
#define RUNNER_ROPE_HOLD 0.5f
#define RUNNER_HAZARDS 24
#define RUNNER_PICKUPS 20
#define RUNNER_CUES 24
#define RUNNER_TALLEST_STACK 4
#define RUNNER_PLATFORMS 6
#define RUNNER_PLATFORM_DEPTH 40.0f
#define RUNNER_LEDGE_LOW 100.0f
#define RUNNER_LEDGE_HIGH 200.0f
#define RUNNER_DECK_HIGH 300.0f
#define RUNNER_CEILING (RUNNER_GROUND_Y - RUNNER_SIZE)
#define RUNNER_DECKS 3
#define RUNNER_FLYERS 3
#define RUNNER_FLYER_SIZE 36.0f
#define RUNNER_RING_WIDTH 44.0f
#define RUNNER_RING_HEIGHT 136.0f
#define RUNNER_RING_LOW 50.0f
#define RUNNER_PORTAL_LIFT 300.0f
#define RUNNER_BOUNCE_POINTS 100
#define RUNNER_SPRING_WIDTH 40.0f
#define RUNNER_SPRING_HEIGHT 16.0f
#define RUNNER_ROPE_TOP 40.0f
#define RUNNER_ROPE_LENGTH 400.0f
#define RUNNER_ROPE_SWING 0.7f
#define RUNNER_ROPE_LET_GO 0.85f
#define RUNNER_ROPE_LATEST 1.1f
#define RUNNER_ROPES 3
#define RUNNER_BEST_FLAG_METRES 50
#define RUNNER_ZONE_METRES 1000
#define RUNNER_BEAM_MS 1000
#define RUNNER_BEAM_HOLD_MS 400
#define RUNNER_START_MS (RUNNER_BEAM_MS + RUNNER_BEAM_HOLD_MS)
#define RUNNER_RESPAWN_BEAM_MS 500
#define RUNNER_BEAM_SKIP_MS 300
#define RUNNER_BEAM_DROP RUNNER_GROUND_Y

enum runner_kind { RUNNER_STACK, RUNNER_BAR, RUNNER_GAP, RUNNER_CHASM, RUNNER_SPRING };

enum runner_theme {
  RUNNER_NO_THEME, RUNNER_HIGH_ROAD, RUNNER_SWARM, RUNNER_ISLANDS, RUNNER_DOORS, RUNNER_CLASSIC,
  RUNNER_THEMES
};

enum runner_flyer_kind {
  RUNNER_LOW_FLYER, RUNNER_HIGH_FLYER, RUNNER_DIVER, RUNNER_SWOOPER, RUNNER_ARC_FLYER
};

enum runner_cue_kind {
  RUNNER_NEEDED_CUE, RUNNER_EXTRA_CUE, RUNNER_AIR_CUE, RUNNER_BAIT_CUE, RUNNER_BAIT_AIR_CUE
};

enum runner_rope_kind { RUNNER_ROPE, RUNNER_HIGH_ROPE, RUNNER_NEXT_ROPE };

enum runner_pickup_kind { RUNNER_YELLOW_CHIP, RUNNER_SHIELD_CHIP };

enum runner_event {
  RUNNER_JUMP = 1 << 0,
  RUNNER_AIR_JUMP = 1 << 1,
  RUNNER_LAND = 1 << 2,
  RUNNER_CHIP_TAKEN = 1 << 3,
  RUNNER_MILESTONE = 1 << 4,
  RUNNER_CRASH = 1 << 5,
  RUNNER_FALL = 1 << 6,
  RUNNER_LIFE_LOST = 1 << 7,
  RUNNER_LIFE_GAINED = 1 << 8,
  RUNNER_GAME_OVER = 1 << 9,
  RUNNER_CATCH = 1 << 10,
  RUNNER_LET_GO = 1 << 11,
  RUNNER_SPRUNG = 1 << 12,
  RUNNER_SHIELD_TAKEN = 1 << 13,
  RUNNER_SHIELD_BROKEN = 1 << 14,
  RUNNER_BEST_PASSED = 1 << 15,
  RUNNER_ZONE = 1 << 16,
  RUNNER_DECK_BONUS = 1 << 17,
  RUNNER_BOUNCE = 1 << 18,
  RUNNER_PORTAL = 1 << 19,
  RUNNER_BEAM_START = 1 << 20,
  RUNNER_BEAM_LANDED = 1 << 21,
  RUNNER_SCORE_FULL = 1 << 22,
};

struct runner_hazard {
  float x;
  float width;
  uint8_t kind;
  uint8_t height;
  uint8_t inside;
};

struct runner_pickup {
  float x;
  float y;
  uint8_t shown;
  uint8_t kind;
  uint8_t passed;
};

struct runner_platform {
  float x;
  float width;
  float height;
};

struct runner_rope {
  float x;
  float angle;
  float back;
  float phase;
  uint8_t shown;
  uint8_t held;
  uint8_t spent;
  uint8_t kind;
  uint8_t linked;
  uint8_t needed;
  uint8_t leap;
  uint8_t asked;
  uint8_t swings;
};

struct runner_flyer {
  float x;
  uint8_t kind;
  uint8_t shown;
  float phase;
};

struct runner_portal {
  float x;
  float entry;
  float exit;
  uint8_t shown;
  uint8_t used;
};

struct runner_beam {
  uint8_t shown;
  uint8_t hero_shown;
  uint8_t landed;
  float light;
  float drop;
};

struct runner_cue {
  float x;
  float width;
  float level;
  uint8_t extra;
  uint8_t used;
};

struct runner_game {
  struct runner_hazard hazards[RUNNER_HAZARDS];
  struct runner_pickup pickups[RUNNER_PICKUPS];
  struct runner_platform platforms[RUNNER_PLATFORMS];
  struct runner_cue cues[RUNNER_CUES];
  struct runner_rope ropes[RUNNER_ROPES];
  struct runner_flyer flyers[RUNNER_FLYERS];
  struct runner_portal portal;
  int platform_count;
  int hazard_count;
  int cue_count;
  uint32_t seed;
  int metres;
  float metre_part;
  float pace_part;
  float course_end;
  float clear_from;
  float item_end;
  float height;
  float rise;
  float carry;
  float fell;
  float scenery;
  float zone_post;
  int grounded;
  int air_jumped;
  int sprung;
  int coyote_ms;
  int buffer_ms;
  int respawn_ms;
  int beam_ms;
  int blinking_ms;
  int shields;
  int running;
  int over;
  int lives;
  int chips;
  int streak;
  int chip_points;
  int last_points;
  int last_bonus;
  int deck_slot;
  int deck_left[RUNNER_DECKS];
  int deck_points[RUNNER_DECKS];
  uint8_t pickup_decks[RUNNER_PICKUPS];
  int score;
  int metre_points;
  int zone;
  int course_zone;
  int theme;
  int course_theme;
  int next_milestone;
  int next_bonus;
  int next_shield;
  int best_metres;
  int best_passed;
  int phrase;
  int phrase_step;
  int last_phrase;
  int joined;
  int leaps_in_row;
  int lessons;
  int forced[2];
  int forced_count;
};

void runner_start(struct runner_game *game, uint32_t seed);
void runner_start_phrases(struct runner_game *game, uint32_t seed, int metres, int first,
  int second);
int runner_phrase_count(void);
void runner_beam_in(struct runner_game *game);
struct runner_beam runner_beam(const struct runner_game *game);
struct runner_beam runner_beam_at(int age_ms, int duration_ms);
unsigned runner_press(struct runner_game *game);
unsigned runner_advance(struct runner_game *game, int elapsed_ms);
int runner_score_full(const struct runner_game *game);
float runner_speed(const struct runner_game *game);
float runner_speed_at(int metres);
int runner_start_lives(void);
int runner_press_due(const struct runner_game *game);
int runner_extra_due(const struct runner_game *game);
int runner_bait_due(const struct runner_game *game);
float runner_press_floor(int metres);
float runner_best_flag_x(const struct runner_game *game);
int runner_zone_at(int metres);
const struct runner_rope *runner_rope_held(const struct runner_game *game);
const struct runner_rope *runner_rope_near(const struct runner_game *game);
int runner_rope_swings_on(const struct runner_rope *rope);
struct runner_rope runner_rope_hung(float meets, enum runner_rope_kind kind);
float runner_rope_length(const struct runner_rope *rope);
float runner_rope_end_x(const struct runner_rope *rope);
float runner_rope_end_height(const struct runner_rope *rope);
float runner_flyer_height(const struct runner_game *game, const struct runner_flyer *flyer);
int runner_flyer_passes_over(const struct runner_flyer *flyer);

#endif
