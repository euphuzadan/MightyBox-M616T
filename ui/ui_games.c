#include "network_library.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ui_bricks_break.h"
#include "ui_bricks_look.h"
#include "ui_bricks_rules.h"
#include "ui_clock.h"
#include "ui_digit_groups.h"
#include "ui_game_look.h"
#include "ui_golf_look.h"
#include "ui_golf_match.h"
#include "ui_golf_roll.h"
#include "ui_golf_rules.h"
#include "ui_internal.h"
#include "ui_kids.h"
#include "ui_racer_rules.h"
#include "ui_runner_rules.h"
#include "ui_runner_look.h"
#include "ui_snake_bumper.h"
#include "ui_snake_chomp.h"
#include "ui_snake_fence.h"
#include "ui_snake_gems.h"
#include "ui_snake_look.h"
#include "ui_snake_rules.h"
#include "ui_hold_rules.h"
#include "ui_tennis_look.h"
#include "ui_tennis_rules.h"

#define ROW_HEIGHT ui_px(68)
#define SNAKE_SWALLOWED_IDLE_COLOUR 0x000000
#define SNAKE_GRID_BITE_MS 165
#define ROW_GAP ui_px(8)
#define VISIBLE_ROWS 6
#define ROW_SLOTS (VISIBLE_ROWS + UI_ROW_POOL_SPARE)
#define ICON_X ui_px(14)
#define ICON_SIZE ui_px(44)
#define TEXT_X (ICON_X + ICON_SIZE + ui_px(16))
#define TEXT_WIDTH (CONTENT_WIDTH - TEXT_X - ui_px(36))
#define NAME_TOP ui_px(8)
#define DETAIL_TOP ui_px(36)
#define HEADING_Y ui_px(6)
#define TABBED_LIST_Y (TAB_BAR_TOP + TAB_HEIGHT + ui_px(16))
#define HOSTED_TAB_BAR_Y ((LIST_ROW_HEIGHT - TAB_HEIGHT) / 2)
#define NOTE_GAP ui_px(20)
#define HINT_SPACE (ui_px(26) + ROW_GAP)
#define FRAME_MS 20
#define CATCH_UP_FRAMES 5
#define HINT_MS 5000
#define MUSIC_NOTE_MS 3000
#define TENNIS_LONG_RALLY_HITS 8
#define BRICKS_NICE_BREAKS 3
#define SNAKE_LEVEL_UP_EVERY 10
#define SNAKE_HISS_EVERY 7
#define FENCE_SIDES 4
#define FENCE_CELL_POINTS 16
#define FENCE_LINE_POINTS (SNAKE_COLUMNS * FENCE_CELL_POINTS + 1)
#define FENCE_COUNT_GAP ui_px(6)
#define FENCE_DASH_SHARE 0.55f
#define BOARD_TOP ui_px(120)
#define FIELD_RIM_COLOUR 0x05080b
#define FIELD_BAND_WIDTH ui_px(8)
#define CELL ui_px(SNAKE_CELL_PX)
#define CHIP_INSET ui_px(3)
#define FIELD_SCALE_NUMERATOR 9
#define FIELD_SCALE_DENOMINATOR 10
#define SHEET_WIDTH ui_px(480)
#define SHEET_PAD ui_px(24)
#define CHOICE_HEIGHT ui_px(52)
#define CHOICE_GAP ui_px(6)
#define TEXT_LIMIT 96
#define HIDDEN_BRICK 0
#define LAST_BALL_END_MS 800
#define FULL_TURN 6.2831853f
#define HUD_SCRIM_HIGH ui_px(120)
#define HUD_SCRIM_LOW ui_px(72)
#define HUD_SCRIM_OPA 215
#define TENNIS_TAPE_PX ui_px(TENNIS_TAPE_WIDTH)
#define ROLL_MS 180
#define ROLL_RISE 0.3f
#define HEADER_GAP ui_px(12)
#define SCORE_Y ui_px(40)
#define LIFE_BALL ui_px(14)
#define LIFE_GAP ui_px(8)
#define LIFE_ROW_GAP ui_px(10)
#define LEVEL_BEST_GAP ui_px(12)
#define USED_LIFE_COLOUR 0x3d4853
#define BRICK_BREAK_SLOTS 8
#define LIFE_SLOTS RUNNER_MOST_LIVES
#define FREE_PLAY_IDLE_CRASHES 3
#define LIFE_POP_MS 900
#define LIFE_POP_IN_MS 300
#define LIFE_POP_RISE ui_px(16)
#define REPLAY_GUARD_MS 700
#define ENGINE_RESEND_MS 60
#define ENGINE_REV_STEP 0.01f
#define ENGINE_SHARE_STEP 0.02f
#define GAME_OVER_GUARD_MS 300
#define OK_HINT_DELAY_MS 1000
#define OK_HINT_FADE_MS 250
#define CARD_HINT_GAP ui_px(12)
#define COVER_WAIT_MS 4000
#define CHIPS_AFTER_MS 250
#define FILE_WAIT_MS 5000
#define PRELOAD_REST_MS 400
#define PRELOAD_KEEP_MS 60000
#define STAND_WAIT_LIMIT_MS 3000
#define RUNNER_END_MS 1000
#define RUNNER_FAR_SLOTS 6
#define RUNNER_GROUND_SLOTS 6
#define RUNNER_SHIELD_COLOUR COLOUR_TEXT_1
#define RACER_SHIELD_COLOUR 0xbff3ff
#define RUNNER_SHIELD_BORDER 4.0f
#define RUNNER_DISTANCE_NAME "Runner distance"
#define RUNNER_SCORE_NAME "Runner zones"
#define RUNNER_COUNT_MS 40
#define RUNNER_MILLION_MS 600
#define RUNNER_COMPACT_SCORE 100000000
#define RUNNER_FAR_WAVE_STEP_MS 20
#define RUNNER_FAR_WAVE_MS 200
#define SCORE_TEXT 24
#define RUNNER_FLYER_STRETCH 0.1f
#define RUNNER_FLYER_SWING 12.0f
#define GOLF_STARS_FRONT_NAME "Mini golf stars front"
#define GOLF_STARS_BACK_NAME "Mini golf stars back"
#define RUNNER_FLAG_PARTS 3
#define RUNNER_FLAG_LIFT 3.0f
#define RUNNER_SKY_SLOTS 6
#define RUNNER_SKY_SPACING 190.0f
#define RUNNER_TINT_MIX 40
#define RUNNER_BACKDROP_GROW 1.35f
#define RUNNER_SKY_SHADE 95
#define RUNNER_SKY_FOOT 150
#define RUNNER_SKY_FADE_FROM 90
#define RUNNER_HILL_TINT 16
#define RUNNER_STAR_SMALLEST 3
#define RUNNER_SKYLINE_STEP_MS 40
#define RUNNER_STAR_DIMMEST 32
#define RUNNER_STAR_BRIGHTEST 125
#define RUNNER_HILL_SINK 0.35f
#define RUNNER_STAR_TWINKLE_SHARE 7u
#define RUNNER_STAR_TWINKLE_MS 2400
#define RUNNER_STAR_OPA_STEP 32
#define RUNNER_STAR_LIGHT 0x8a97a5
#define RUNNER_SKY_BEHIND 8.0f
#define RUNNER_SKY_KINDS 3
#define RUNNER_SKY_GAP_SHARE 5u
#define SHIELD_MARK_BORDER ui_px(3)
#define SHIELD_MARK_GAP ui_px(18)
#define SHIELD_LEAVE_MS 450
#define SHIELD_BLINK_MS (SHIELD_LEAVE_MS / 6)
#define PILL_CHIPS 4
#define PILL_CHIP ui_px(12)
#define GOLF_LINES (3 * GOLF_PIECES + GOLF_HOLE_WALLS + 2 * GOLF_BLOCKERS + GOLF_WINDMILL_BARS + \
  GOLF_BURST_CHIPS)
#define GOLF_BAR_GAP ui_px(54)
#define GOLF_BAR_DROP ui_px(80)
#define GOLF_BAR_WIDTH ui_px(27)
#define GOLF_BAR_HEIGHT ui_px(373)
#define GOLF_BAR_RADIUS ui_px(8)
#define GOLF_BAR_BOX ui_px(80)
#define GOLF_MARK_WIDTH ui_px(37)
#define GOLF_MARK_HEIGHT ui_px(5)
#define GOLF_BAR_TOP ui_px(24)
#define GOLF_YELLOW_FRAC 102
#define GOLF_META_DROP ui_px(29)
#define RACER_END_MS 1000
#define METRES_TEXT 24
#define CHILD_SKIP_FRAMES 2

struct rolling_number {
  lv_obj_t *labels[2];
  int current;
  int value;
  int roll_ms;
  int right;
};

struct golf_band {
  const lv_area_t *area;
  const lv_area_t *shown;
  const uint32_t *colours;
  const uint8_t *fracs;
  int radius;
};

struct snake_piece {
  lv_obj_t *object;
  float x;
  float y;
  float across;
  float down;
  int size;
  int age_ms;
};

struct box {
  int x;
  int y;
  int width;
  int height;
};

enum sort_order {
  SORT_BY_CONSOLE, SORT_A_TO_Z, SORT_Z_TO_A, SORT_LAST_PLAYED, SORT_NEWEST, SORT_OLDEST,
  SORT_COUNT
};
enum tab { TAB_BUILT_IN, TAB_YOURS, TAB_NETWORK, TAB_COUNT };
enum built_in {
  GAME_SNAKE, GAME_TENNIS, GAME_BRICKS, GAME_RUNNER, GAME_GOLF, GAME_RACER, BUILT_IN_COUNT
};
enum choice { CHOICE_RESUME, CHOICE_OPTIONS, CHOICE_RESTART, CHOICE_QUIT, CHOICE_CHEATS, CHOICE_DATABASE, CHOICE_COUNT };
enum mode { MODE_NONE, MODE_BUILT_IN, MODE_FILE };
enum cover_state { COVER_NONE, COVER_WAITS, COVER_READY, COVER_PLAIN };

static const char *const built_in_names[BUILT_IN_COUNT] = {"Snake", "Tennis", "Bricks", "Runner",
  "Mini golf", "Racer"};
static const char *const built_in_details[BUILT_IN_COUNT] = {
  "Steer the line to the chips",
  "First to 7, then more balls",
  "Clear the walls, then more balls",
  "Jump the gaps and stacks",
  "18 holes, fewest strokes wins",
  "Dodge the cars, stay on the road",
};
static const uint8_t ok_is_action[BUILT_IN_COUNT] = {
  [GAME_TENNIS] = 1, [GAME_RUNNER] = 1, [GAME_GOLF] = 1, [GAME_RACER] = 1,
};
static const uint8_t offers_two_players[BUILT_IN_COUNT] = {[GAME_GOLF] = 1};
static const uint32_t player_colours[BUILT_IN_COUNT][GAME_PLAYERS_MOST] = {
  [GAME_GOLF] = {GOLF_FIRST_PLAYER_COLOUR, GOLF_SECOND_PLAYER_COLOUR},
};
static const uint8_t lower_score_wins[BUILT_IN_COUNT] = {[GAME_GOLF] = 1};
static const char *const add_row_name = "Add your own games";
static const char *const add_hint_name = "Add games";
static const char *const add_steps[] = {
  "Web app: on a phone or computer, open {address}, choose Games, then Add games.",
  ("USB stick: copy the files to a folder called `Games` on a FAT32 or exFAT stick, then plug it "
    "into the box."),
  "The games then show under Your games.",
};
static const char *const add_files_text =
  ("Games for NES, Super Nintendo, Game Boy, Game Boy Advance, Mega Drive, Master System, "
    "Game Gear, PlayStation and Atari 2600. The web app lists the file types.");
static const char *const add_rights_text = "Use only copies you have the right to play.";
static const char *const sort_names[SORT_COUNT] = {"By console", "A–Z", "Z–A", "Last played", "Newest first",
  "Oldest first"};
static const char *const tab_names[TAB_COUNT] = {"Built-in", "Your games", "Network"};
static const char *const choice_names[CHOICE_COUNT] = {"Resume", "Options", "Restart",
  "Quit","Cheats","Browse codes"};
static const char *const best_names[BUILT_IN_COUNT] = {"Snake fence level", "Tennis", "Bricks",
  RUNNER_SCORE_NAME, "Mini golf v2", "Racer"};
static const char *const game_tunes[BUILT_IN_COUNT] = {"snake", "tennis", "bricks", "runner",
  "golf", "racer"};
static const char *const game_scenes[BUILT_IN_COUNT] = {"game:snake", "game:tennis", "game:bricks",
  "game:runner", "game:golf", "game:racer"};
static const char *const child_scenes[BUILT_IN_COUNT] = {[GAME_SNAKE] = "game:snake-sprites",
  [GAME_TENNIS] = "game:tennis-sprites", [GAME_BRICKS] = "game:bricks-sprites",
  [GAME_RUNNER] = "game:runner-sprites", [GAME_GOLF] = "game:golf-sprites",
  [GAME_RACER] = "game:racer-sprites"};
static const int tile_percents[BUILT_IN_COUNT] = {38, 35, 50, 50, 70, 50};
static const char *const system_names[UI_GAME_SYSTEM_COUNT] = {
  [UI_GAME_NES] = "NES", [UI_GAME_GAME_BOY] = "Game Boy",
  [UI_GAME_GAME_BOY_COLOR] = "Game Boy Color", [UI_GAME_SUPER_NINTENDO] = "Super Nintendo",
  [UI_GAME_GAME_BOY_ADVANCE] = "Game Boy Advance", [UI_GAME_MEGA_DRIVE] = "Mega Drive",
  [UI_GAME_MASTER_SYSTEM] = "Master System", [UI_GAME_GAME_GEAR] = "Game Gear",
  [UI_GAME_PLAYSTATION] = "PlayStation", [UI_GAME_ATARI_2600] = "Atari 2600",
};
static const enum ui_game_icon system_icons[UI_GAME_SYSTEM_COUNT] = {
  [UI_GAME_NES] = UI_GAME_ICON_NES, [UI_GAME_GAME_BOY] = UI_GAME_ICON_GAME_BOY,
  [UI_GAME_GAME_BOY_COLOR] = UI_GAME_ICON_GAME_BOY, [UI_GAME_SUPER_NINTENDO] = UI_GAME_ICON_NES,
  [UI_GAME_GAME_BOY_ADVANCE] = UI_GAME_ICON_GAME_BOY, [UI_GAME_MEGA_DRIVE] = UI_GAME_ICON_NES,
  [UI_GAME_MASTER_SYSTEM] = UI_GAME_ICON_NES, [UI_GAME_GAME_GEAR] = UI_GAME_ICON_GAME_BOY,
  [UI_GAME_PLAYSTATION] = UI_GAME_ICON_NES, [UI_GAME_ATARI_2600] = UI_GAME_ICON_NES,
};
static const enum ui_game_icon built_in_icons[BUILT_IN_COUNT] = {
  UI_GAME_ICON_SNAKE, UI_GAME_ICON_TENNIS, UI_GAME_ICON_BRICKS, UI_GAME_ICON_RUNNER,
  UI_GAME_ICON_GOLF,
  UI_GAME_ICON_RACER,
};
static const char *const yours_note = "Add or remove games under Games in the web app {address}";
static const char *const hosted_yours_note =
  "Add games under Games in the web app {address}, or from a USB stick.";
static const char *const no_games_note =
  "No games added yet. Add games under Games in the web app {address}, or from a USB stick.";

static lv_obj_t *panel;
static lv_obj_t *view;
static lv_obj_t *tab_track;
static lv_obj_t *tab_boxes[TAB_COUNT];
static lv_obj_t *tab_labels[TAB_COUNT];
static lv_obj_t *row_boxes[ROW_SLOTS];
static lv_obj_t *row_names[ROW_SLOTS];
static lv_obj_t *row_details[ROW_SLOTS];
static lv_obj_t *row_icons[ROW_SLOTS];
static lv_obj_t *page_hints;
static lv_obj_t *page_hint;
static lv_obj_t *search_hint;
static lv_obj_t *sort_hint;
static lv_obj_t *sort_label;
static int hosted;
static enum ui_games_view hosted_view;
static lv_obj_t *note;
static lv_obj_t *add_page;
static int add_open;
static int mt_setup, mt_typing;
static void mt_close_setup(void);
static void mt_setup_key(enum ui_key key);
static int page_focused;
static int tabs_focused;
static enum tab active_tab;
static int selected[TAB_COUNT];
static int top[TAB_COUNT];
static struct ui_row_pool row_pool;
static struct ui_game_file received[UI_GAME_FILE_LIMIT];
static struct ui_game_file files[UI_GAME_FILE_LIMIT];
static enum sort_order sort_order;
static int file_count;
static int level_bests[GAME_DIFFICULTY_COUNT][BUILT_IN_COUNT];
static struct ui_games_handlers handlers;
static int menu_sounds;

static lv_obj_t *stage;
static lv_obj_t *hud_scrims[2];
static lv_image_dsc_t tile_image;
static lv_image_dsc_t tennis_stand;
static int tennis_painted;
static int tennis_backdrop_court;
static lv_image_dsc_t golf_field_image;
static int intro_open;
static enum cover_state cover_state;
static uint32_t cover_asked_at;
static struct ui_game_cover cover_art;
static int game_prepared;
static int file_asked;
static uint32_t file_asked_at;
static int (*file_ready)(void);
static void (*preload_cover)(const struct ui_game_art_request *request);
static lv_timer_t *preload_timer;
static int preload_row = -1;
static void (*note_stage)(const char *game, const char *stage);
static int tip_over_intro;
static int (*load_thumbs)(int game, struct ui_game_thumbs *out);
static int best_in_reach(int game, int best);
static int current_level(void);
static int level_of_best_name(const char *saved_name, char *game, size_t size);
static void save_level_best(const char *game, int best);
static const char *const difficulty_names[GAME_DIFFICULTY_COUNT] = {"Easy", "Normal", "Hard",
  "Free play"};
static lv_obj_t *stage_title;
static lv_obj_t *stage_score;
static struct rolling_number score_rolls[2];
static lv_obj_t *score_dash;
static lv_obj_t *life_balls[LIFE_SLOTS];
static int life_lit[LIFE_SLOTS];
static lv_obj_t *bumper_marks[SNAKE_MOST_BUMPERS];
static uint32_t *plain_bumper_pixels[2];
static lv_image_dsc_t plain_bumper_images[2];
static lv_obj_t *fence_bands[FENCE_SIDES];
static lv_obj_t *fence_lines[FENCE_SIDES];
static lv_obj_t *fence_posts[FENCE_SIDES];
static lv_point_precise_t fence_points[FENCE_SIDES][FENCE_LINE_POINTS];
static lv_obj_t *fence_mark;
static lv_obj_t *fence_count;
static uint32_t *plain_fence_pixels[SNAKE_FENCE_KINDS][2];
static lv_image_dsc_t plain_fence_images[SNAKE_FENCE_KINDS][2];
static int snake_fence_ms;
static int snake_zap_death;
static int snake_killing;
static enum snake_fence_kind snake_kill_kind;
static int snake_kill_length;
static lv_point_t snake_kill_spots[SNAKE_CELLS];
static lv_obj_t *snake_bumper;
static uint32_t *board_bumper_pixels[2];
static lv_image_dsc_t board_bumper_images[2];
static lv_obj_t *life_pop;
static int life_pop_ms;
static lv_obj_t *unlimited_mark;
static int idle_crashes;
static lv_obj_t *stage_hint;
static lv_obj_t *stage_pill;
static lv_obj_t *stage_pill_label;
static lv_obj_t *stage_pill_chips[PILL_CHIPS];
static lv_obj_t *stage_pill_extra;
static lv_obj_t *level_pill;
static lv_obj_t *level_pill_label;
static lv_obj_t *level_best;
static lv_obj_t *board;
static lv_obj_t *board_rim;
static lv_obj_t *message;
static lv_obj_t *message_detail;
static lv_obj_t *card_hints;
static lv_obj_t *ok_hint;
static int64_t ok_hint_shown_at;
static lv_obj_t *tint;
static lv_obj_t *sheet;
static lv_obj_t *sheet_title;
static lv_obj_t *sheet_detail;
static lv_obj_t *choice_boxes[CHOICE_COUNT];
static lv_obj_t *choice_labels[CHOICE_COUNT];
static lv_timer_t *frame_timer;
static enum mode mode;
static enum built_in playing;
static int (*game_gate)(const char *game);
static struct ui_game_file playing_file;
static int paused;
static int finished;
static int best_before;
static int best_beaten;
static int best_kept;
static enum ui_game_place file_place;
static lv_obj_t *game_over;
static int choice;
static int file_page;
static int pause_options_open;
static unsigned play_art_waiting;
static uint32_t frame_due_ms;
static ui_refresh_fn game_refresh;
static uint32_t frame_refresh;
static int frame_refresh_known;
static int64_t hint_until;
static int ending_ms;
static int ending_won;
static int stage_won;
static int64_t replay_at;

static struct snake_game snake;
static lv_obj_t *snake_cells[SNAKE_CELLS];
static int snake_ring_head;
static int snake_shown;
static lv_obj_t *snake_food;
static lv_obj_t *snake_swallowed;
static struct snake_chomp snake_chomp;
static struct snake_chomp rival_chomps[SNAKE_RIVALS];
static int snake_chomp_shown;
static struct snake_gems snake_gems;
static struct snake_gem_burst snake_gem_burst;
static lv_obj_t *snake_gem_chips[SNAKE_GEM_PIECES];
static int bonus_chip_gems[SNAKE_BONUS_MOST];
static int snake_food_age_ms;
static int snake_settled;
static int snake_lost_ms;
static struct snake_piece snake_pieces[SNAKE_BURST_POOL];
static int snake_next_piece;
static int snake_burst_ms;
static int snake_popped;
static int snake_burst_length;
static uint32_t snake_burst_random;
static int snake_bursting;
static struct snake_burst_plan snake_plan;
static lv_obj_t *rival_cells[SNAKE_RIVALS][SNAKE_RIVAL_LONGEST];
static lv_obj_t *rival_entries[SNAKE_RIVALS];
static lv_obj_t *bonus_chips[SNAKE_BONUS_MOST];
static int rival_blink_ms;

static struct hold paddle_hold;
static int press_sends_release;
static int press_held;
static struct tennis_game tennis;
static lv_obj_t *tennis_player;
static lv_obj_t *tennis_computer;
static lv_obj_t *tennis_balls[TENNIS_BALLS_MAX];
static lv_obj_t *tennis_trails[TENNIS_BALLS_MAX][TENNIS_TRAIL_CHIPS];
static lv_obj_t *tennis_shadows[TENNIS_BALLS_MAX];
static lv_obj_t *tennis_bounce_marks[TENNIS_BALLS_MAX];
static struct tennis_bounce {
  float x;
  float y;
  int left_ms;
  int bounces;
} tennis_bounces[TENNIS_BALLS_MAX];
static struct tennis_trail {
  float x[TENNIS_TRAIL_FRAMES];
  float y[TENNIS_TRAIL_FRAMES];
  int filled;
} tennis_paths[TENNIS_BALLS_MAX];
static int swing_missed;
static int tennis_hits_in_point;
static int tennis_smash_in_point;
static int tennis_match_point_called;
static int golf_voice_called;
static int bricks_breaks_since_paddle;
static int recoil_ms[2];
static int smash_glow_ms;

static struct bricks_game bricks;
static lv_obj_t *brick_chips[BRICKS_COUNT];
static uint32_t shown_brick_colours[BRICKS_COUNT];
static lv_obj_t *bricks_paddle;
static lv_obj_t *bricks_balls[BRICKS_BALLS_MAX];
static lv_obj_t *brick_break_pieces[BRICK_BREAK_SLOTS][BRICKS_BREAK_PIECES];
static int brick_break_ms[BRICK_BREAK_SLOTS];
static int brick_break_at[BRICK_BREAK_SLOTS];
static uint32_t brick_break_colours[BRICK_BREAK_SLOTS];
static int next_brick_break;
static int wall_settled;
static int wall_shown_age;
static int squash_ms;

static struct runner_game runner;
static int board_in_child;
static int board_frame_ready;
static uint32_t load_cover_at;
static lv_image_dsc_t board_still;
static lv_image_dsc_t bezel_image;
static struct ui_board_handlers board_handlers;
static int (*board_ready)(const char *game);
static struct game_players wanted_players = {.count = 1};
static int press_player;
static void (*board_timing)(struct ui_board_timing *timing);
static lv_obj_t *runner_far[RUNNER_FAR_SLOTS];
static lv_obj_t *runner_ground[RUNNER_GROUND_SLOTS];
static lv_obj_t *runner_stacks[RUNNER_STACK_SLOTS];
static lv_obj_t *runner_bars[RUNNER_BAR_SLOTS];
static lv_obj_t *runner_pickups[RUNNER_PICKUPS];
static lv_obj_t *runner_body;
static lv_obj_t *runner_platforms[RUNNER_PLATFORMS];
static lv_obj_t *runner_ropes[RUNNER_ROPES];
static lv_obj_t *runner_rope_knots[RUNNER_ROPES];
static lv_point_precise_t runner_rope_points[RUNNER_ROPES][2];
static lv_obj_t *runner_burst[RUNNER_BURST_PIECES];
static int runner_burst_ms;
static float runner_burst_height;
static int runner_lives_lost;
static int runner_blink_ms;
static int runner_burst_pieces;
static lv_obj_t *runner_springs[RUNNER_SPRING_SLOTS];
static lv_obj_t *runner_spring_bases[RUNNER_SPRING_SLOTS];
static int runner_spring_ms;
static lv_obj_t *runner_flag_pole;
static int runner_flag_pop_ms;
static lv_obj_t *runner_pops[RUNNER_POPS];
static int runner_pop_ms[RUNNER_POPS];
static float runner_pop_height[RUNNER_POPS];
static lv_obj_t *runner_dust[2];
static int runner_dust_ms;
static int runner_kick_ms;
static uint8_t runner_pickup_kinds[RUNNER_PICKUPS];
static int runner_bests[GAME_DIFFICULTY_COUNT];
static lv_obj_t *runner_flag_parts[RUNNER_FLAG_PARTS];
static int runner_flag_wave_ms;
static int runner_glow_ms;
static int runner_glowing;
static lv_obj_t *runner_units;
static lv_obj_t *runner_millions;
static struct rolling_number runner_thousands;
static int runner_shown_score;
static int runner_count_ms;
static int runner_million_ms;
static int runner_shown_millions;
static lv_obj_t *runner_stars[RUNNER_STAR_SLOTS];
static uint32_t runner_star_looks[RUNNER_STAR_SLOTS];
static uint8_t runner_star_opas[RUNNER_STAR_SLOTS];
static int runner_star_ms;
static lv_obj_t *runner_sky[RUNNER_SKY_SLOTS];
static uint8_t runner_sky_themes[RUNNER_SKY_SLOTS];
static uint32_t runner_sky_colours[RUNNER_SKY_SLOTS];
static int runner_sky_base;
static lv_obj_t *runner_flyer_bodies[RUNNER_FLYERS];
static lv_obj_t *runner_flyer_caps[RUNNER_FLYERS];
static float runner_flyer_last[RUNNER_FLYERS];
static lv_obj_t *runner_rings[2];
static lv_obj_t *runner_ring_chips[2];
static lv_obj_t *runner_ring_joins[RUNNER_RING_JOINS];
static int runner_ring_ms;
static int runner_pass_ms;
static uint32_t runner_burst_colour = COLOUR_PRIMARY;
static uint32_t runner_portal_colour = RUNNER_PORTAL_COLOUR;
static lv_obj_t *runner_post;
static lv_obj_t *runner_beam_glow;
static lv_obj_t *runner_beam_core;
static int runner_beam_level = -1;
static int runner_flash_level = -1;
static int runner_beam_shock_ms;

enum runner_art_part {
  RUNNER_ART_RUN,
  RUNNER_ART_JUMP = RUNNER_ART_RUN + RUNNER_RUN_FRAMES,
  RUNNER_ART_LAND,
  RUNNER_ART_COIN,
  RUNNER_ART_FLYER = RUNNER_ART_COIN + RUNNER_COIN_FRAMES,
  RUNNER_ART_GIRDER = RUNNER_ART_FLYER + RUNNER_FLYER_FRAMES,
  RUNNER_ART_GROUND_RIM,
  RUNNER_ART_GROUND_BODY,
  RUNNER_ART_SHIELD,
  RUNNER_ART_CRATE = RUNNER_ART_SHIELD + RUNNER_SHIELD_FRAMES,
  RUNNER_ART_BAR = RUNNER_ART_CRATE + RUNNER_CRATE_LOOKS,
  RUNNER_ART_BAR_LEFT,
  RUNNER_ART_BAR_RIGHT,
  RUNNER_ART_SPRING_REST,
  RUNNER_ART_SPRING_SQUASHED,
  RUNNER_ART_SPRING_FIRED,
  RUNNER_ART_POST,
  RUNNER_ART_FLAG_POLE,
  RUNNER_ART_FLAG,
  RUNNER_ART_ROPE_ANCHOR = RUNNER_ART_FLAG + RUNNER_FLAG_FRAMES,
  RUNNER_ART_ROPE_GRIP,
  RUNNER_ART_ROPE_COLLAR,
  RUNNER_ART_PORTAL,
  RUNNER_ART_PORTAL_ORB = RUNNER_ART_PORTAL + RUNNER_PORTAL_FRAMES,
  RUNNER_ART_BUBBLE,
  RUNNER_ART_SPARKLE = RUNNER_ART_BUBBLE + RUNNER_BUBBLE_FRAMES,
  RUNNER_ART_IMPACT = RUNNER_ART_SPARKLE + RUNNER_EFFECT_FRAMES,
  RUNNER_ART_SHATTER = RUNNER_ART_IMPACT + RUNNER_EFFECT_FRAMES,
  RUNNER_ART_DEATH = RUNNER_ART_SHATTER + RUNNER_EFFECT_FRAMES,
  RUNNER_ART_DUST = RUNNER_ART_DEATH + RUNNER_DEATH_FRAMES,
  RUNNER_ART_BEAM = RUNNER_ART_DUST + RUNNER_DUST_FRAMES,
  RUNNER_ART_BEAM_BASE = RUNNER_ART_BEAM + RUNNER_BEAM_FRAMES,
  RUNNER_ART_SHIMMER = RUNNER_ART_BEAM_BASE + RUNNER_BEAM_BASE_FRAMES,
  RUNNER_ART_SHOCK = RUNNER_ART_SHIMMER + RUNNER_EFFECT_FRAMES,
  RUNNER_ART_HERO_WHITE = RUNNER_ART_SHOCK + RUNNER_EFFECT_FRAMES,
  RUNNER_ART_DEBRIS = RUNNER_ART_HERO_WHITE + RUNNER_WHITE_FRAMES,
  RUNNER_ART_SPARK = RUNNER_ART_DEBRIS + RUNNER_DEBRIS_KINDS * RUNNER_TURNS,
  RUNNER_ART_HERO_HANG = RUNNER_ART_SPARK + RUNNER_TURNS,
  RUNNER_ART_SHIELD_MARK,
  RUNNER_ART_LIFE,
  RUNNER_ART_LIFE_LOST,
  RUNNER_ART_UNLIMITED,
  RUNNER_ART_PARTS,
};

static const uint8_t runner_art_opaque[RUNNER_ART_PARTS] = {
  [RUNNER_ART_GROUND_RIM] = 1, [RUNNER_ART_GROUND_BODY] = 1, [RUNNER_ART_CRATE] = 1,
  [RUNNER_ART_CRATE + 1] = 1,
};

enum runner_skin {
  RUNNER_SKIN_POST,
  RUNNER_SKIN_FLAG_POLE,
  RUNNER_SKIN_FLAG,
  RUNNER_SKIN_SPRING,
  RUNNER_SKIN_ANCHOR = RUNNER_SKIN_SPRING + RUNNER_SPRING_SLOTS,
  RUNNER_SKIN_GRIP = RUNNER_SKIN_ANCHOR + RUNNER_ROPES,
  RUNNER_SKIN_COLLAR = RUNNER_SKIN_GRIP + RUNNER_ROPES,
  RUNNER_SKIN_RING = RUNNER_SKIN_COLLAR + RUNNER_ROPES * RUNNER_ROPE_COLLARS,
  RUNNER_SKIN_ORB = RUNNER_SKIN_RING + 2,
  RUNNER_SKIN_BUBBLE = RUNNER_SKIN_ORB + 2 + RUNNER_RING_JOINS,
  RUNNER_SKIN_EFFECT,
  RUNNER_SKIN_FLASH,
  RUNNER_SKIN_SHOCK,
  RUNNER_SKIN_PARTICLE,
  RUNNER_SKIN_DUST = RUNNER_SKIN_PARTICLE + RUNNER_PARTICLES,
  RUNNER_SKIN_SPARKLE = RUNNER_SKIN_DUST + 2,
  RUNNER_SKIN_BEAM_SHOCK,
  RUNNER_SKIN_BEAM,
  RUNNER_SKIN_BEAM_BASE,
  RUNNER_SKIN_SHIMMER,
  RUNNER_SKINS,
};

struct runner_skin_sprite {
  lv_obj_t *image;
  int16_t part;
  int16_t opa;
};

static struct runner_skin_sprite runner_skins[RUNNER_SKINS];
static lv_obj_t *runner_rope_shades[RUNNER_ROPES];
static lv_obj_t *runner_bar_caps[RUNNER_BAR_SLOTS][2];
static int8_t runner_crate_looks[RUNNER_STACK_SLOTS];
static int runner_effect_first;
static int runner_floor_seat;
static int runner_ledge_seat;

struct runner_particle {
  float x;
  float height;
  float across;
  float up;
  float spin;
  int life_ms;
  int16_t first;
  int8_t turn;
};

static struct runner_particle runner_particles[RUNNER_PARTICLES];
static int runner_sparkle_ms;

static lv_image_dsc_t runner_art[RUNNER_ART_PARTS];
static lv_image_dsc_t runner_backdrop;
static int runner_backdrop_shown;
static lv_image_dsc_t runner_sky_part;
static lv_image_dsc_t runner_skyline_part;
static lv_obj_t *runner_sky_band;
static lv_obj_t *runner_skyline_band;
static int runner_skyline_wait_ms;
static int runner_skyline_held;
static int runner_skyline_step_ms;
static int runner_board_ready;
static int runner_art_ms;
static lv_obj_t *runner_hero;
static lv_obj_t *runner_coins[RUNNER_PICKUPS];
static lv_obj_t *runner_flyer_art[RUNNER_FLYERS];
static lv_obj_t *runner_ground_rims[RUNNER_GROUND_SLOTS];
static int16_t runner_hero_part;
static int16_t runner_coin_parts[RUNNER_PICKUPS];
static int16_t runner_flyer_parts[RUNNER_FLYERS];
static int runner_hero_tint;
static lv_obj_t *runner_post_cap;
static int runner_far_wave_ms;
static uint8_t runner_far_themes[RUNNER_FAR_SLOTS];
static uint8_t runner_far_lit[RUNNER_FAR_SLOTS];
static lv_obj_t *shield_marks[RUNNER_MOST_SHIELDS];
static int runner_child_sprites;
static int hud_marks_kept;
static int shield_leave_ms;
static int shield_leaving;

static struct golf_game golf;
static struct golf_match golf_match = {.players = 1};
static struct golf_turn golf_turn;
static lv_obj_t *golf_meta;
static lv_obj_t *golf_power_box;
static lv_obj_t *golf_power_track;
static lv_obj_t *golf_power_fill;
static lv_obj_t *golf_power_mark;
static lv_obj_t *golf_course;
static lv_obj_t *golf_ball;
static lv_obj_t *golf_pole;
static lv_obj_t *golf_flag;
static lv_obj_t *golf_aim_dots[GOLF_AIM_DOTS];
static lv_obj_t *golf_splash;
static lv_obj_t *golf_blockers[GOLF_BLOCKERS];
static lv_obj_t *golf_windmill[GOLF_WINDMILL_BARS];
static lv_obj_t *golf_tunnel_dot;
static lv_obj_t *golf_burst[GOLF_BURST_CHIPS];
static lv_point_precise_t golf_points[GOLF_LINES][2];
static int golf_lines_used;
static int golf_lines_overflowed;
static struct golf_roll golf_roll;
static int golf_splash_ms;
static lv_obj_t *golf_halo;
static lv_obj_t *golf_coin;
static float golf_shown_aim;
static int golf_aim_visible;
static struct golf_spot golf_aim_from;
static int golf_shown_power_ms;
static int golf_hit_sent;
static int golf_fill_height;
static int golf_burst_ms;
static int golf_hole_age_ms;
static int golf_stars_bests[GAME_DIFFICULTY_COUNT][GOLF_HOLES];
static struct racer_game racer;
static struct ui_engine_sound engine_sent;
static uint32_t engine_sent_ms;
static uint32_t racer_seed;
static uint32_t snake_seed;

static int paddle_direction(enum ui_key key);
static int racer_shift_key(enum ui_key key);
static void move_paddle(int direction);
static int swing_key(enum ui_key key);
static int tennis_in_child(void);
static void swing_tennis(void);
static void build_page(void);
static void build_tabs(void);
static void build_sort_label(void);
static void build_rows(void);
static void render(void);
static void render_tabs(void);
static void size_rows(void);
static void render_rows(void);
static void render_note(void);
static int row_count(enum tab tab);
static enum ui_game_icon describe_row(enum tab tab, int index, char *name, char *detail);
static int tabs_shown(void);
static int list_y(void);
static int tab_bar_y(void);
static int visible_rows(void);
static int list_handle_key(enum ui_key key);
static int tab_bar_handle_key(enum ui_key key);
static void move_selection(int delta);
static void page_selection(int step);
static void activate(void);
static int has_your_games(void);
static void cycle_sort(void);
static void apply_sort(void);
static int compare_a_to_z(const void *one, const void *other);
static int compare_z_to_a(const void *one, const void *other);
static int compare_last_played(const void *one, const void *other);
static int compare_newest(const void *one, const void *other);
static int compare_oldest(const void *one, const void *other);
static int sort_offered(void);
static void build_add_page(void);
static void build_page_hints(void);
static void render_page_hints(void);
static void show_add_page(int open);
static void build_stage(lv_obj_t *screen);
static void build_sheet(lv_obj_t *screen);
static void show_stage(const char *title);
static void hide_stage(void);
static void start_built_in(enum built_in game);
static int handle_intro_key(enum ui_key key);
static int cover_settled(void);
static void reveal_cover(void);
static void prepare_game(void);
static void note_black(void);
static void note_chips(void);
static void show_art_cover(void);
static void plan_preload(void);
static int preload_wanted_row(void);
static void preload_step(lv_timer_t *timer);
static void end_preload(void);
static struct ui_game_art_request art_request(enum built_in game);
static void play_waiting_file(void);
static int file_load_done(void);
static void begin_loaded_file(void);
static int load_art(enum built_in game);
static void close_intro(void);
static void open_intro(enum built_in game);
static void show_tip(void);
static void show_tip_again(void);
static void load_game_thumbs(struct ui_game_thumbs *thumbs);
static int handle_tip_key(enum ui_key key);
static void open_options(void);
static void close_options(void);
static struct ui_game_choices playing_choices(void);
static int two_players_offered(void);
static void ask_players(void);
static void answer_players(enum ui_key key);
static void start_with_players(void);
static int for_two(void);
static void show_player_pills(void);
static uint32_t player_colour(int player);
static void build_hud_scrims(void);
static void show_tile(void);
static void forget_tile(void);
static void show_golf_field(void);
static void forget_golf_field(void);
static void show_bezel(void);
static void forget_bezel(void);
static void begin_built_in(enum built_in game);
static int board_load_done(void);
static int play_load_done(void);
static int play_art_settled(void);
static void begin_loaded_play(void);
static void pause_under_page(void);
static void restart_hints(void);
static int tennis_stand_settled(void);
static int handle_load_key(enum ui_key key);
static void open_plain_cover(void);
static void show_play_hints(void);
static void win_stage(void);
static void next_stage(void);
static void start_file(int index);
static void open_sheet(void);
static void close_sheet(void);
static void render_sheet(void);
static void choose(void);
static void quit_game(void);
static void restart_game(void);
static int choice_shown(int index);
static int next_choice(int step);
static void open_pause_options(void);
static int handle_pause_options_key(enum ui_key key);
static void close_pause_options(enum ui_key key);
static void apply_pause_choices(const struct ui_game_choices *before,
  const struct ui_game_choices *after);
static void hide_pause_options(void);
static void show_sheet_again(void);
static void restart_with_choices(void);
static void enter_built_in(enum built_in game);
static void toggle_music(void);
static void show_music_state(void);
static void start_music(void);
static void play_chosen_music(void);
static void set_music(int music);
static void stop_music(void);
static void sound_racer_engine(void);
static void quiet_engine(void);
static void send_engine_sound(struct ui_engine_sound sound);
static int engine_sound_moved(const struct ui_engine_sound *sound);
static void pause_music(int paused);
static void frame(lv_timer_t *timer);
static int frames_due(uint32_t now);
static int refreshes_due(uint32_t refresh, uint32_t now);
static void advance(int elapsed_ms);
static void advance_on_lvgl(int elapsed_ms);
static void end_after(int beat_ms, int won, int score);
static void keep_best(void);
static int score_so_far(void);
static int beats(int score, int best);
static void keep_runner_distance(void);
static void advance_ending(int elapsed_ms);
static void finish(void);
static void show_stage_card(void);
static void play_sound(const char *event);
static void play_cue(const char *name);
static int play_big_cue(const char *name);
static void cue_golf_event(enum golf_event event);
static int cue_golf_holed(void);
static void cue_tennis_event(enum tennis_event event);
static void cue_tennis_point(void);
static int tennis_match_point_now(void);
static void cue_bricks_event(enum bricks_event event);
static void cue_racer_events(unsigned events);
static void cue_snake_ate(unsigned extras);
static void cue_runner_events(unsigned events);
static void show_message(const char *text);
static void hide_message(void);
static void wait_with_ok_hint(lv_obj_t *hint);
static void forget_ok_hint(lv_event_t *event);
static void fade_ok_hint(void);
static void show_game_over(void);
static void describe_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best);
static void describe_snake_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best);
static void describe_tennis_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best);
static void describe_bricks_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best);
static void describe_runner_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best);
static void describe_golf_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best);
static void describe_racer_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best);
static void format_level(int value, char *text, size_t size);
static void format_points(int value, char *text, size_t size);
static void format_grouped(int value, char *text, size_t size);
static void format_strokes(int value, char *text, size_t size);
static void format_metres(int value, char *text, size_t size);
static void build_golf_grid(lv_obj_t *block);
static void update_score(void);
static void update_game_score(void);
static void clear_board(void);
static lv_obj_t *chip(lv_obj_t *parent, uint32_t colour, int radius);
static void place(lv_obj_t *object, int x, int y, int width, int height);
static void place_scaled(lv_obj_t *object, int x, int y, int width, int height, float scale);
static void place_stretched(lv_obj_t *object, struct box cell, float across, float down);
static void place_brick(int index, float across, float down);
static float progress(int elapsed_ms, int duration_ms);
static float ease_back(float t);
static float ease_spring(float t);
static int count_down(int *timer, int elapsed_ms);
static int field_px(float units);
static int board_width(void);
static int board_height(void);
static void size_board(void);
static void edge_board(void);
static void forget_titles(void);
static enum ui_end_title golf_hole_title(void);
static void build_snake(void);
static void advance_snake(int elapsed_ms);
static void step_snake(void);
static void step_snake_rivals(void);
static void follow_snake_gems(enum snake_event event);
static void burst_snake_gem(struct snake_cell cell, float scale, int gem);
static void style_snake_food(void);
static void build_snake_gem_chips(void);
static void move_snake_gem_chips(void);
static void follow_staged_snake_gems(void);
static void end_snake(int filled);
static void spring_snake(void);
static void build_snake_cells(void);
static void clear_snake_cells(void);
static void lose_snake_life(void);
static void play_snake_death(void);
static void advance_snake_respawn(int elapsed_ms);
static void count_snake_respawn(int elapsed_ms);
static void revive_snake(void);
static void build_snake_pieces(void);
static int start_snake_burst(void);
static void advance_snake_burst(int elapsed_ms);
static void pop_snake_segment(int index);
static void launch_snake_piece(lv_area_t segment, int piece, uint32_t colour);
static float snake_burst_between(float low, float high);
static void move_snake_piece(struct snake_piece *piece);
static void end_snake_burst(void);
static int snake_burst_skippable(void);
static void skip_snake_burst(void);
static void skip_snake_burst_in_child(void);
static int snake_life_slots(void);
static void build_bumper_marks(void);
static void make_bumper_image(lv_image_dsc_t *image, uint32_t **pixels, int width, int height,
  uint32_t colour);
static void show_bumper_marks(void);
static void hide_bumper_marks(void);
static void place_bumper_mark(int index, int x, int top, int lit);
static int bumper_mark_x(int index, int slots);
static void build_snake_bumper(void);
static void show_snake_bumper(void);
static void snake_bumper_events(unsigned extras);
static void snake_fence_events(unsigned extras);
static void build_snake_fence(void);
static void advance_snake_fence(int elapsed_ms);
static void show_snake_fence(void);
static void hide_snake_fence(void);
static lv_area_t fence_band_area(int side, int outside);
static void show_fence_band(int side, enum snake_fence_look look, int outside);
static int fence_band_painted(int side, enum snake_fence_look look, int outside);
static void place_painted_band(int side, lv_area_t area);
static void draw_fence_band_line(int side, enum snake_fence_look look, lv_area_t area);
static int fence_zigzag_points(int side, int upright, float cell, float swing, int phase);
static int fence_dash_points(int side, int upright, float length, float thickness, float cell,
  int phase);
static void show_fence_posts(int shown);
static void show_fence_hud(void);
static void hide_fence_hud(void);
static const struct snake_fence_style *current_fence_style(void);
static int fence_band_px(void);
static void start_snake_kill(void);
static void draw_snake_kill(void);
static void place_kill_cell(int index, struct snake_kill_part part);
static int place_kill_effect(int used, int index, struct snake_kill_part part);
static int place_kill_piece(int used, lv_point_t centre, int size, uint32_t colour, int round);
static int life_slots(void);
static void build_score_header(void);
static void build_stage_pill(void);
static void build_level_row(void);
static void show_level_row(void);
static int describe_level_best(char *out, size_t size);
static void format_level_best(int value, char *text, size_t size);
static void place_stage_pill(void);
static int hud_row_middle(void);
static void render_stage_pill(void);
static void show_stage_pill(const char *label, int chips, uint32_t colour, const char *extra);
static void dress_pill_chip(lv_obj_t *chip_object, uint32_t colour);
static void reset_score_header(void);
static int anchor_label(lv_obj_t *label, int right);
static void roll_text(struct rolling_number *roll, int value, const char *text);
static void roll_to(struct rolling_number *roll, int value);
static int anchor_roll(struct rolling_number *roll, int right);
static void advance_roll(struct rolling_number *roll, int elapsed_ms);
static void draw_roll(const struct rolling_number *roll);
static void place_roll_label(lv_obj_t *label, int right, int rise, float shown);
static void show_life_balls(int slots);
static void show_lives(int slots, int lit);
static void show_unlimited_mark(void);
static int unlimited_slots(void);
static int unlimited_mark_left(void);
static void note_idle_crash(void);
static void end_free_play(void);
static const char *stage_card_action(void);
static void place_life_ball(int index, int x, int top);
static void paint_life_ball(int index, int lit);
static int lives_slots(int start, int lives);
static void light_lives(int slots, int lit);
static void pop_life(void);
static void advance_life_pop(int elapsed_ms);
static float ease_out(float t);
static void place_snake_cell(lv_obj_t *cell, struct snake_cell where);
static void place_snake_scaled(lv_obj_t *cell, struct snake_cell where, float scale);
static void place_snake_stretched(lv_obj_t *cell, struct snake_cell where,
  struct snake_stretch stretch, struct snake_cell toward);
static void build_snake_swallow(void);
static void start_snake_chomps(enum snake_event event, struct snake_cell food, int food_gem,
  int food_kind);
static void age_snake_chomps(int elapsed_ms);
static void scatter_snake_gem(struct snake_cell head, enum snake_direction heading, int gem,
  uint32_t seed);
static void chomp_snake(void);
static void place_snake_swallowed(void);
static void style_snake_head(void);
static void snake_key(enum ui_key key);
static void build_rivals(void);
static void rival_sound(unsigned extras);
static void draw_rivals(int elapsed_ms);
static void draw_rival(int index);
static void place_rival_cell(int index, int i);
static void draw_bonus_chips(void);
static void build_tennis(void);
static void build_tennis_court(void);
static void tennis_court_line(float x1, float y1, float x2, float y2);
static void draw_tennis_net(lv_event_t *event);
static void draw_tennis_net_shadow(lv_layer_t *layer, const lv_area_t *cords);
static void draw_tennis_net_mesh(lv_layer_t *layer, const lv_area_t *cords);
static void draw_tennis_net_tape(lv_layer_t *layer, const lv_area_t *cords);
static void draw_tennis_net_post(lv_layer_t *layer, const lv_area_t *area, int top);
static void draw_tennis(int elapsed_ms);
static void draw_tennis_paddle(lv_obj_t *paddle, enum tennis_side side, float top);
static void draw_swing(void);
static void draw_smash_glow(int elapsed_ms);
static void show_smashes_left(void);
static uint32_t lit_life_colour(void);
static void draw_trail(int index, const struct tennis_ball *ball, int elapsed_ms);
static void hide_trail(int index);
static void build_tennis_ground(void);
static void draw_tennis_ball(int index, const struct tennis_ball *ball);
static void draw_tennis_shadow(int index, const struct tennis_ball *ball, float height);
static void draw_bounce_mark(int index, const struct tennis_ball *ball, int elapsed_ms);
static void hide_tennis_ball(int index);
static float tennis_ball_scale(const struct tennis_ball *ball);
static void tennis_sound(enum tennis_event event);
static void build_bricks(void);
static void draw_bricks(int elapsed_ms);
static void draw_wall(int elapsed_ms);
static void spring_wall(void);
static void join_brick_slot(lv_area_t *moved, int column, int row);
static void start_brick_break(int index, uint32_t colour);
static void break_bricks(int elapsed_ms);
static void draw_brick_break(int slot);
static void hide_brick_break(int slot);
static void draw_bricks_paddle(void);
static float bricks_ball_scale(const struct bricks_ball *ball);
static int bricks_ball_shown(int index);
static void bricks_sound(enum bricks_event event);
static uint32_t brick_colour(const struct bricks_game *game, int index);
static void build_runner(void);
static int start_board_child(void);
static void start_runner_in_child(void);
static void start_racer_in_child(void);
static void start_tennis_in_child(void);
static void advance_board_child(int elapsed_ms);
static void advance_tennis_child(void);
static int tennis_state_fits(const struct tennis_game *state);
static enum tennis_event loudest_tennis_event(uint32_t events);
static void want_tennis_backdrop(void);
static void request_tennis_stand(int court);
static int tennis_stand_wanted(void);
static void fall_back_to_tennis_tile(void);
static void forget_tennis_stand(void);
static void release_board_paddle(void);
static void start_snake_in_child(void);
static void advance_snake_child(int elapsed_ms);
static int snake_state_fits(const struct snake_game *state);
static void snake_child_events(unsigned events);
static void advance_bricks_child(void);
static int bricks_state_fits(const struct bricks_game *state);
static enum bricks_event loudest_bricks_event(unsigned events);
static void next_stage_in_child(void);
static void advance_runner_child(int elapsed_ms);
static void advance_racer_child(void);
static void start_golf_in_child(void);
static void advance_golf_child(void);
static void release_golf_card(void);
static int racer_state_fits(const struct racer_game *state);
static void play_racer_sounds(unsigned events);
static void settle_racer_events(unsigned events);
static void runner_child_events(unsigned events);
static void take_runner_child_state(void);
static int runner_state_fits(const struct runner_game *state);
static void play_runner_child_sounds(unsigned events);
static void hold_board_still(void);
static void drop_board_still(void);
static void stop_board_child(void);
static void runner_key(void);
static void runner_sound(unsigned events);
static int runner_life_slots(void);
static void draw_runner(int elapsed_ms);
static void draw_runner_scenery(int elapsed_ms);
static void draw_runner_ground(void);
static void draw_runner_hazards(void);
static void draw_runner_pickups(void);
static void draw_runner_body(int elapsed_ms);
static void draw_runner_beam(int elapsed_ms);
static int runner_part_ready(int part);
static void draw_runner_beam_art(int elapsed_ms);
static int runner_beam_frame(struct runner_beam beam);
static int runner_beam_base_frame(struct runner_beam beam);
static int runner_shimmer_frame(struct runner_beam beam);
static void dress_runner_beam(void);
static lv_obj_t *runner_beam_part(uint32_t colour);
static void blink_runner_body(void);
static void flash_runner_body(float share);
static float runner_feet(void);
static void draw_runner_platforms(void);
static void draw_runner_ropes(void);
static void draw_runner_rope(int slot);
static void hide_runner_rope(int slot);
static void start_runner_burst(void);
static void draw_runner_burst(int elapsed_ms);
static void place_burst_piece(int index, float seconds, float shrink);
static void runner_moments(unsigned events);
static void draw_runner_springs(int elapsed_ms);
static void draw_runner_flag(int elapsed_ms);
static void draw_runner_pops(int elapsed_ms);
static void draw_runner_dust(int elapsed_ms);
static void start_runner_pop(int slot, const char *text, uint32_t colour);
static void start_runner_points_pop(int points, uint32_t colour);
static void style_runner_pickup(int index, int kind);
static void glow_runner(int elapsed_ms);
static float runner_glow(void);
static void show_shield_marks(void);
static int shield_mark_top(void);
static void place_shield_mark(int index);
static void plain_shield_marks(void);
static void keep_hud_marks(const struct ui_game_cover *sprites);
static void plain_hud_marks(void);
static void forget_hud_marks(void);
static void break_shield_mark(void);
static void drop_child_sprites(void);
static void advance_shield_leave(int elapsed_ms);
static void place_flag_parts(float pole, int wave);
static float runner_pop_x(lv_obj_t *pop);
static float runner_ground_kick(void);
static int runner_burst_index(int piece);
static void count_runner_score(int elapsed_ms);
static void show_runner_score(void);
static void fill_runner_score(void);
static int place_runner_group(lv_obj_t *label, int right);
static void light_runner_score(void);
static void start_runner_wave(void);
static void draw_runner_post(void);
static void build_runner_movers(void);
static void draw_runner_flyers(void);
static void draw_runner_portal(int elapsed_ms);
static void place_runner_ring(lv_obj_t *ring, lv_obj_t *inner, float bottom, float grown, int up);
static void build_runner_sky(void);
static void draw_runner_sky(void);
static lv_color_t runner_layer_colour(lv_color_t base, int theme);
static lv_color_t runner_hill_colour(int theme, int lit);
static void colour_runner_building(int slot, lv_color_t colour);
static void place_runner_hill(int slot, int theme, float drift);
static void build_runner_stars(void);
static void draw_runner_stars(int elapsed_ms);
static void style_runner_star(int slot, uint32_t hash);
static void twinkle_runner_star(int slot, uint32_t hash);
static void theme_new_sky_tiles(int base);
static int sky_kind_at(int tile);
static uint32_t runner_tile_hash(int tile);
static void show_runner_backdrop(void);
static void show_runner_art(void);
static void cut_runner_backdrop(void);
static lv_color_t runner_pit_colour(void);
static void tally_pit_pixel(uint32_t pixel, uint32_t *counts, uint32_t (*totals)[3]);
static lv_color_t darkest_pit_share(const uint32_t *counts, uint32_t (*totals)[3],
  uint32_t wanted);
static lv_obj_t *runner_band(const lv_image_dsc_t *part, int top);
static void draw_runner_skyline(int elapsed_ms);
static lv_obj_t *runner_art_image(lv_obj_t *below);
static void dress_runner_ledge(lv_obj_t *ledge);
static void dress_runner_ground(int slot);
static void draw_runner_art(int elapsed_ms);
static void draw_runner_hero(int elapsed_ms, float lift, int falling);
static int8_t runner_falling_pose(float lift);
static int8_t runner_hero_pose(void);
static void ring_runner_hero(int elapsed_ms);
static void hide_runner_shapes(void);
static void place_runner_block(lv_obj_t *block, float x, float y, float width, float height,
  int seat);
static int runner_surface_row(const lv_image_dsc_t *picture);
static int runner_seat_at(float height);
static int runner_hero_seat(void);
static void hang_runner_skin(int skin, int part, float x, float height);
static void base_runner_skin(int skin, int part, float x, float height, int seat);
static void scatter_runner_debris(void);
static float runner_scatter(int index, int salt);
static void draw_runner_crash(int spent_ms);
static void draw_runner_particle(int index, int spent_ms);
static void make_runner_skins(int first, int count, lv_obj_t *below);
static void show_runner_skin(int skin, int part);
static void stand_runner_skin(int skin, int part, float x, float height);
static void centre_runner_skin(int skin, int part, float x, float middle, int seat);
static void fade_runner_skin(int skin, int opa);
static void dress_runner_rope(int slot);
static void dress_runner_bar(int slot);
static void dress_runner_crate(int slot, int look);
static void draw_runner_flag_art(int shown, float x, float fade, int wave);
static void draw_runner_rope_art(int slot);
static void turn_runner_image(lv_obj_t *image, float angle);
static void hang_runner_hero(const struct runner_rope *rope);
static void draw_runner_portal_art(int on_field, float passed, int up);
static float runner_orb_middle(float bottom, int up);
static void draw_runner_effect(void);
static void draw_runner_dust_art(float t, float out);
static void draw_runner_sparkle(int elapsed_ms);
static void draw_runner_coins(void);
static void draw_runner_flyer_art(void);
static void draw_runner_ground_rims(void);
static void show_runner_part(lv_obj_t *image, int16_t *shown, int part);
static void place_runner_art(lv_obj_t *image, int x, int y);
static void forget_runner_art(void);
static void strip_runner_art(void);
static void group_digits(int value, char *text, size_t size);
static void place_field_chip(lv_obj_t *object, float x, float y, float width, float height);
static void hide_from(lv_obj_t *const *objects, int from, int count);
static float ground_top(float height);
static int replay_allowed(void);
static void set_sheet_detail(void);
static void build_golf_hud(void);
static void dress_golf_power(void);
static void plain_golf_power(void);
static void build_golf(void);
static void build_golf_hole(void);
static void build_golf_course_shapes(const struct golf_hole *hole);
static void build_golf_tubes(const struct golf_hole *hole);
static void build_golf_lane(const struct golf_hole *hole);
static void golf_lane_pass(const struct golf_hole *hole, uint32_t colour, int grow);
static void golf_piece(const struct golf_piece *piece, uint32_t colour, int grow);
static void golf_strip_chip(const struct golf_piece *piece, uint32_t colour, int grow);
static void golf_arc(const struct golf_piece *piece, uint32_t colour, int width);
static void build_golf_zones(const struct golf_hole *hole);
static void build_golf_slope(const struct golf_slope *slope);
static void build_golf_tunnels(const struct golf_hole *hole);
static void build_golf_solids(const struct golf_hole *hole);
static void build_golf_movers(const struct golf_hole *hole);
static void build_golf_coin(const struct golf_hole *hole);
static void build_golf_cup(const struct golf_hole *hole);
static lv_obj_t *golf_sketch(float x, float y, float width, float height, lv_event_cb_t draw,
  lv_event_code_t code, const void *data);
static void draw_golf_tube(lv_event_t *event);
static void draw_golf_ramp(lv_event_t *event);
static void draw_golf_exit(lv_event_t *event);
static void draw_golf_chevron(lv_layer_t *layer, lv_point_precise_t tip, float angle, float arm,
  lv_opa_t opa);
static void build_golf_marks(void);
static void forget_golf_objects(void);
static void forget_golf_course(void);
static lv_obj_t *golf_chip(uint32_t colour, float x, float y, float width, float height);
static lv_obj_t *golf_ring(uint32_t colour, int border);
static lv_obj_t *golf_line(const struct golf_wall *wall, uint32_t colour, lv_opa_t opa);
static lv_obj_t *golf_line_px(const struct golf_wall *wall, uint32_t colour, lv_opa_t opa,
  int width);
static void place_golf_line(lv_obj_t *line, const struct golf_wall *wall);
static struct golf_wall golf_blocker_sweep(const struct golf_blocker *blocker);
static void place_golf_circle(lv_obj_t *object, float x, float y, float radius);
static void draw_golf_flag(lv_event_t *event);
static void draw_golf_flag_over_ball(lv_event_t *event);
static void draw_golf_cloth(lv_layer_t *layer, lv_area_t area);
static void place_golf_power(void);
static void draw_golf_power_fill(lv_event_t *event);
static void draw_golf_power_band(lv_layer_t *layer, const struct golf_band *band);
static void draw_golf_power_art(lv_layer_t *layer, const lv_area_t *shown,
  const lv_image_dsc_t *fill);
static void golf_key(enum ui_key key);
static void golf_sound(enum golf_event event);
static void play_golf_sound(enum golf_event event);
static void settle_golf_event(enum golf_event event);
static void take_golf_coin(void);
static int golf_mark_shown(lv_obj_t *mark);
static void clear_golf_marks(void);
static void draw_golf(int elapsed_ms);
static void draw_golf_movers(void);
static void draw_golf_tunnel(void);
static void turn_golf_ball(int elapsed_ms);
static void draw_golf_dimples(lv_event_t *event);
static void age_golf_splash(int elapsed_ms);
static void draw_golf_aim(void);
static float golf_step_of(enum ui_key key);
static void draw_golf_power(void);
static int golf_power_ms_now(void);
static void show_golf_art_fill(const lv_image_dsc_t *fill, int height);
static void draw_golf_burst(int elapsed_ms);
static void place_golf_confetti(float flight, float fall);
static void fade_golf_confetti(lv_opa_t opa);
static void show_golf_splash(void);
static void burst_golf_cup(void);
static void show_golf_card(void);
static void add_golf_card_stars(lv_obj_t *card, int stars);
static void name_golf_hole(char *title, char *detail);
static void describe_par(int difference, char *text);
static void end_golf_round(void);
static void save_golf_stars(void);
static int golf_star_total(const int *stars);
static void add_golf_star_row(lv_obj_t *card, int first, int top);
static void draw_golf_stars(lv_event_t *event);
static void draw_golf_star(lv_layer_t *layer, float x, float y, float radius, uint32_t colour);
static void draw_golf_star_art(lv_layer_t *layer, float x, float y, int earned);
static void clear_golf_course(void);
static void hide_golf_hud(void);
static void show_golf_progress(void);
static lv_obj_t *build_golf_score_card(lv_obj_t *parent, const char *heading);
static int golf_round_stars(void);
static const char *golf_coins_text(void);
static void add_golf_nine(lv_obj_t *card, int first, int top);
static void add_golf_strokes(lv_obj_t *card, int strokes, int par, int x, int middle);
static lv_obj_t *golf_cell(lv_obj_t *card, const lv_font_t *font, uint32_t colour, int x,
  int middle);
static int golf_row_middle(int top, int row);
static int digit_ink_middle(const lv_font_t *font);
static int digit_ink_shift(const lv_font_t *font, char digit);
static void show_golf_header(void);
static int golf_par_now(void);
static void take_golf_match(const struct golf_match *state);
static void describe_golf_match_over(struct ui_game_over *over);
static void build_golf_match_grid(lv_obj_t *block);
static void add_golf_match_row(lv_obj_t *card, struct golf_match_row row, int middle);
static void add_golf_match_label(lv_obj_t *card, struct golf_match_row row, int middle);
static void refuse_two_players(void);
static void build_racer(void);
static void racer_sound(unsigned events);
static void show_racer_score(void);
static void show_racer_shield_marks(int life_slots);

lv_obj_t *ui_games_create(lv_obj_t *screen) {
  panel = ui_panel(screen);
  lv_obj_set_y(panel, CONTENT_Y - RECORDINGS_RAISE);
  lv_obj_set_height(panel, RECORDINGS_PANEL_HEIGHT);
  build_page();
  render();
  return panel;
}

void ui_games_host_in(lv_obj_t *host, enum ui_games_view shown) {
  if (mt_setup) mt_close_setup();
  hosted = host != NULL;
  hosted_view = hosted ? shown : UI_GAMES_ALL;
  if (add_open) show_add_page(0);
  lv_obj_set_parent(view, hosted ? host : panel);
  size_rows();
  page_focused = hosted;
  tabs_focused = 0;
  if (hosted_view == UI_GAMES_YOURS) active_tab = TAB_YOURS;
  else if (hosted || !has_your_games()) active_tab = TAB_BUILT_IN;
  render();
}

const char *ui_game_system_name(enum ui_game_system system) {
  return system >= 0 && system < UI_GAME_SYSTEM_COUNT ? system_names[system] : "";
}

const struct ui_game_file *ui_games_file_at(int index) {
  return index >= 0 && index < file_count ? &files[index] : NULL;
}

const char *ui_games_file_name(const char *path) {
  for (int i = 0; i < file_count; i++) if (!strcmp(files[i].path, path)) return files[i].name;
  return NULL;
}

const char *ui_games_built_in_name(int game) {
  return game >= 0 && game < BUILT_IN_COUNT ? built_in_names[game] : "";
}

int ui_games_file_count(void) {
  return file_count;
}

const struct ui_game_file *ui_games_focused_file(void) {
  const int focused_on_file = hosted_view == UI_GAMES_YOURS && active_tab == TAB_YOURS &&
    selected[TAB_YOURS] < file_count;
  return focused_on_file ? &files[selected[TAB_YOURS]] : NULL;
}

void ui_games_delete_file(const struct ui_game_file *file) {
  if (handlers.delete_file) handlers.delete_file(file);
}

void ui_games_clear_progress(const struct ui_game_file *file) {
  if (handlers.clear_progress) handlers.clear_progress(file);
}

void ui_games_build_add_steps(lv_obj_t *parent) {
  for (size_t i = 0; i < sizeof add_steps / sizeof add_steps[0]; i++) {
    ui_web_text_set(ui_web_text_create(parent, ui_fonts.body, COLOUR_TEXT_1,
      CONTENT_WIDTH - ui_px(60)), add_steps[i]);
  }
  lv_obj_t *files_line = ui_text(parent, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_obj_set_width(files_line, CONTENT_WIDTH - ui_px(60));
  lv_obj_set_style_margin_top(files_line, ui_px(12), 0);
  ui_set_wrapped_text(files_line, add_files_text);
  lv_obj_t *rights = ui_text(parent, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_obj_set_width(rights, CONTENT_WIDTH - ui_px(60));
  ui_set_wrapped_text(rights, add_rights_text);
}

void ui_games_create_stage(lv_obj_t *screen) {
  build_stage(screen);
  ui_game_intro_build(screen);
  build_sheet(screen);
  ui_game_options_build(screen);
  ui_game_players_build(screen);
  ui_game_tip_build(screen);
}

void ui_games_cover_ready(const struct ui_game_cover *cover) {
  if (cover_state != COVER_WAITS) return;
  cover_art = *cover;
  cover_state = COVER_READY;
  ui_game_load_end_if_blank();
}

void ui_games_cover_failed(void) {
  if (cover_state != COVER_WAITS) return;
  cover_state = COVER_PLAIN;
  ui_game_load_end_if_blank();
}

void ui_game_cover_size(int *width, int *height) {
  *width = SCREEN_WIDTH;
  *height = SCREEN_HEIGHT;
}

int ui_game_cover_holds_decode(void) {
  return intro_open && (cover_state != COVER_NONE || ui_game_intro_entering());
}

int ui_games_refresh(uint32_t *count) {
  return game_refresh && game_refresh(count);
}

void ui_games_note_stage(const char *stage) {
  if (note_stage) note_stage(ui_game_log_name(), stage);
}

void ui_set_game_stage_note(void (*note)(const char *game, const char *stage)) {
  note_stage = note;
}

void ui_set_game_file_ready(int (*ready)(void)) {
  file_ready = ready;
}

void ui_set_game_cover_preloader(void (*preload)(const struct ui_game_art_request *request)) {
  if (preload_cover) end_preload();
  preload_cover = preload;
}

void ui_games_sprites_ready(const struct ui_game_cover *sprites) {
  if (mode != MODE_BUILT_IN) return;
  keep_hud_marks(sprites);
  play_art_waiting &= ~(1u << UI_GAME_ART_SPRITES);
  const int usable = playing == GAME_RUNNER && sprites->image_count >= RUNNER_ART_PARTS;
  if (!usable || board_in_child) return;
  for (int i = 0; i < RUNNER_ART_PARTS; i++) {
    const struct ui_cover_picture *picture = &sprites->images[i];
    if (runner_art_opaque[i]) {
      ui_describe_xrgb(&runner_art[i], picture->pixels, picture->width, picture->height);
    } else {
      ui_describe_argb(&runner_art[i], picture->pixels, picture->width, picture->height);
    }
  }
  if (!intro_open) show_runner_art();
}

void ui_games_titles_ready(const struct ui_game_cover *titles) {
  if (mode == MODE_BUILT_IN) ui_game_modal_set_titles((int)playing, titles);
}

void ui_games_art_ready(enum ui_game_art kind, const uint32_t *pixels, int width, int height) {
  if (mode != MODE_BUILT_IN) return;
  if (kind == UI_GAME_ART_FIELD && playing == GAME_GOLF && !board_in_child) {
    ui_describe_xrgb(&golf_field_image, pixels, width, height);
    if (!intro_open) show_golf_field();
    return;
  }
  if (kind == UI_GAME_ART_FIELD && tennis_stand_wanted()) {
    if (tennis_stand.data) lv_image_cache_drop(&tennis_stand);
    ui_describe_xrgb(&tennis_stand, pixels, width, height);
    if (!intro_open) show_tile();
    return;
  }
  if (kind == UI_GAME_ART_FIELD && playing == GAME_BRICKS) {
    ui_describe_xrgb(&bezel_image, pixels, width, height);
    if (!intro_open) show_bezel();
    return;
  }
  if (kind == UI_GAME_ART_FIELD && playing == GAME_RUNNER && !board_in_child) {
    ui_describe_xrgb(&runner_backdrop, pixels, width, height);
    if (!intro_open) show_runner_backdrop();
    return;
  }
  if (kind != UI_GAME_ART_TILE) return;
  play_art_waiting &= ~(1u << UI_GAME_ART_TILE);
  ui_describe_xrgb(&tile_image, pixels, width, height);
  if (!intro_open) show_tile();
}

int ui_games_intro_open(void) {
  return intro_open;
}

int ui_game_cover_open(void) {
  return intro_open;
}

void ui_game_close_cover(void) {
  if (intro_open) quit_game();
}

lv_obj_t *ui_games_stage(void) {
  return stage;
}

void ui_games_runner_hold_skyline(int held) {
  runner_skyline_held = held;
}

void ui_games_runner_space_skyline(int step_ms) {
  runner_skyline_step_ms = step_ms;
}

int ui_games_runner_hero_shown(void) {
  return runner_hero && !lv_obj_has_flag(runner_hero, LV_OBJ_FLAG_HIDDEN);
}

int ui_games_runner_shown(void) {
  lv_obj_t *runner_look = runner_hero ? runner_hero : runner_body;
  return runner_look && !lv_obj_has_flag(runner_look, LV_OBJ_FLAG_HIDDEN);
}

int ui_games_runner_beam_shown(void) {
  if (runner_part_ready(RUNNER_ART_BEAM)) return runner_skins[RUNNER_SKIN_BEAM].part >= 0;
  return runner_beam_glow && !lv_obj_has_flag(runner_beam_glow, LV_OBJ_FLAG_HIDDEN);
}

int ui_games_card_hint_opa(void) {
  if (lv_obj_has_flag(message, LV_OBJ_FLAG_HIDDEN)) return 0;
  if (lv_obj_has_flag(card_hints, LV_OBJ_FLAG_HIDDEN)) return 0;
  return lv_obj_get_style_opa(card_hints, 0);
}

uint32_t ui_games_runner_pit_colour(void) {
  return lv_color_to_u32(lv_obj_get_style_bg_color(board, 0)) & 0xffffff;
}

int ui_games_runner_art_shown(void) {
  return runner_hero && runner_backdrop_shown;
}

int ui_games_tile_shown(void) {
  return lv_obj_get_style_bg_image_src(stage, 0) == &tile_image;
}

int ui_games_play_hints_shown(void) {
  return !lv_obj_has_flag(stage_hint, LV_OBJ_FLAG_HIDDEN);
}

int ui_games_tennis_stand_shown(void) {
  return tennis_stand.data && lv_obj_get_style_bg_image_src(stage, 0) == &tennis_stand;
}

int ui_games_golf_field_shown(void) {
  return lv_obj_get_style_bg_image_src(board, 0) == &golf_field_image;
}

void ui_set_game_thumbs_loader(int (*load)(int game, struct ui_game_thumbs *out)) {
  load_thumbs = load;
}

void ui_set_games_handlers(const struct ui_games_handlers *fresh) {
  handlers = *fresh;
}

void ui_set_game_files(const struct ui_game_file *fresh, int count) {
  if (count > UI_GAME_FILE_LIMIT) count = UI_GAME_FILE_LIMIT;
  if (count < 0) count = 0;
  memcpy(received, fresh, sizeof received[0] * (size_t)count);
  file_count = count;
  ui_kids_content_changed();
  apply_sort();
  if (!has_your_games() && active_tab == TAB_YOURS) {
    active_tab = TAB_BUILT_IN;
    tabs_focused = 0;
  }
  if (hosted_view == UI_GAMES_YOURS) active_tab = TAB_YOURS;
  if (selected[TAB_YOURS] >= file_count) selected[TAB_YOURS] = file_count ? file_count - 1 : 0;
  if (panel) render();
  ui_settings_refresh_games();
  ui_scroll_refit();
}

void ui_set_game_best(const char *saved_name, int best) {
  char game[TEXT_LIMIT];
  const int level = level_of_best_name(saved_name, game, sizeof game);
  if (!strcmp(game, RUNNER_DISTANCE_NAME)) runner_bests[level] = best;
  if (!strcmp(game, GOLF_STARS_FRONT_NAME)) {
    golf_unpack_stars(best, golf_stars_bests[level], 0, GOLF_FRONT_NINE);
  }
  if (!strcmp(game, GOLF_STARS_BACK_NAME)) {
    golf_unpack_stars(best, golf_stars_bests[level], GOLF_FRONT_NINE, GOLF_FRONT_NINE);
  }
  for (int i = 0; i < BUILT_IN_COUNT; i++) {
    if (!strcmp(game, best_names[i])) level_bests[level][i] = best_in_reach(i, best);
  }
  if (panel) render();
}

static int best_in_reach(int game, int best) {
  return game == GAME_RUNNER ? LV_MIN(best, RUNNER_TOP_SCORE) : best;
}

static int current_level(void) {
  const int playing_now = mode == MODE_BUILT_IN && !intro_open;
  return playing_now ? (int)game_difficulty() : (int)playing_choices().difficulty;
}

static int level_of_best_name(const char *saved_name, char *game, size_t size) {
  snprintf(game, size, "%s", saved_name);
  for (int level = 0; level < GAME_DIFFICULTY_COUNT; level++) {
    if (level == GAME_DIFFICULTY_NORMAL) continue;
    char suffix[TEXT_LIMIT];
    snprintf(suffix, sizeof suffix, " %s", difficulty_names[level]);
    const size_t length = strlen(game);
    const size_t suffix_length = strlen(suffix);
    if (length <= suffix_length || strcmp(game + length - suffix_length, suffix)) continue;
    game[length - suffix_length] = '\0';
    return level;
  }
  return GAME_DIFFICULTY_NORMAL;
}

static void save_level_best(const char *game, int best) {
  if (!handlers.save_best || game_difficulty_free_play() || for_two()) return;
  const int level = current_level();
  if (level == GAME_DIFFICULTY_NORMAL) {
    handlers.save_best(game, best);
    return;
  }
  char saved_name[TEXT_LIMIT];
  snprintf(saved_name, sizeof saved_name, "%s %s", game, difficulty_names[level]);
  handlers.save_best(saved_name, best);
}

void ui_set_menu_sounds(int enabled) {
  menu_sounds = enabled != 0;
  ui_settings_set_menu_sounds(menu_sounds);
}

void ui_play_menu_sound(const char *event) {
  if (menu_sounds && event) play_sound(event);
}

const struct runner_game *ui_games_runner(void) {
  return &runner;
}

void ui_games_runner_portal_colour(uint32_t colour) {
  runner_portal_colour = colour;
  if (mode != MODE_BUILT_IN || playing != GAME_RUNNER || !runner_rings[0]) return;
  for (int i = 0; i < 2; i++) {
    lv_obj_set_style_border_color(runner_rings[i], lv_color_hex(colour), 0);
    lv_obj_set_style_bg_color(runner_ring_chips[i], lv_color_hex(colour), 0);
  }
  for (int i = 0; i < RUNNER_RING_JOINS; i++) {
    lv_obj_set_style_bg_color(runner_ring_joins[i], lv_color_hex(colour), 0);
  }
}

int ui_games_board_objects(void) {
  return (int)lv_obj_get_child_count(board);
}

void ui_games_runner_header_room(int *title_right, int *score_left) {
  lv_obj_update_layout(stage);
  *title_right = lv_obj_get_x(stage_title) + lv_obj_get_width(stage_title);
  *score_left = lv_obj_get_x(stage_score);
}

void ui_games_runner_settle_score(void) {
  runner_shown_score = runner.score;
  runner_shown_millions = runner.score / 1000000;
  runner_thousands.value = -1;
  update_score();
}

struct snake_game *ui_games_snake(void) {
  return &snake;
}

struct tennis_game *ui_games_tennis(void) {
  return &tennis;
}

void ui_games_jump_to_stage(int stage, int at_card) {
  if (mode != MODE_BUILT_IN) return;
  if (playing == GAME_SNAKE) snake_jump_to_level(&snake, stage);
  while (playing == GAME_TENNIS && tennis.match < stage - at_card) tennis_next_match(&tennis);
  while (playing == GAME_BRICKS && bricks.round < stage - at_card) bricks_next_round(&bricks);
  update_score();
  if (!at_card) return;
  tennis.over = bricks.over = bricks.won = 1;
  tennis.winner = TENNIS_PLAYER;
  win_stage();
}

const struct racer_game *ui_games_racer(void) {
  return &racer;
}

void ui_games_set_racer_seed(uint32_t seed) {
  racer_seed = seed;
}

void ui_games_set_snake_seed(uint32_t seed) {
  snake_seed = seed;
}

const struct bricks_game *ui_games_bricks(void) {
  return &bricks;
}

int ui_game_playing(void) {
  return mode != MODE_NONE;
}

int ui_game_file_showing(void) {
  return mode == MODE_FILE && !paused && !ui_game_load_showing();
}

int ui_game_paused(void) {
  return mode != MODE_NONE && paused;
}

int ui_game_ok_pauses(void) {
  const int ends = playing == GAME_SNAKE && ending_ms;
  return ui_game_built_in_showing() && !ok_is_action[playing] && !ends;
}

int ui_game_board_showing(void) {
  return board_in_child && ui_game_built_in_showing();
}

int ui_game_built_in_showing(void) {
  return mode == MODE_BUILT_IN && !intro_open && !paused && !finished && !ui_game_load_showing();
}

void ui_games_board_frame_ready(void) {
  board_frame_ready = 1;
}

const struct golf_game *ui_games_golf(void) {
  return &golf;
}

void ui_games_golf_show(const struct golf_hole *hole) {
  golf_start_hole(&golf, hole);
  build_golf_hole();
  draw_golf(0);
}

int ui_games_snake_pieces_shown(void) {
  int shown = 0;
  for (int i = 0; i < SNAKE_BURST_POOL; i++) {
    shown += snake_pieces[i].object && !lv_obj_has_flag(snake_pieces[i].object, LV_OBJ_FLAG_HIDDEN);
  }
  return shown;
}

lv_obj_t *ui_games_golf_power_fill(void) {
  return golf_power_fill;
}

lv_obj_t *ui_games_board(void) {
  return board;
}

lv_obj_t *ui_games_golf_meta(void) {
  return golf_meta;
}

lv_obj_t *ui_games_golf_power_mark(void) {
  return golf_power_mark;
}

int ui_games_golf_line_overflow(void) {
  return golf_lines_overflowed;
}

int ui_games_golf_marks_shown(void) {
  int shown = golf_mark_shown(golf_halo);
  shown += golf_mark_shown(golf_splash);
  for (int i = 0; i < GOLF_BURST_CHIPS; i++) shown += golf_mark_shown(golf_burst[i]);
  return shown;
}

void ui_set_board_handlers(const struct ui_board_handlers *fresh) {
  board_handlers = *fresh;
}

void ui_set_board_ready(int (*ready)(const char *game)) {
  board_ready = ready;
}

void ui_games_note_press_player(int player) {
  press_player = player;
}

void ui_games_note_pads(int two_pads) {
  ui_game_players_note_pads(two_pads);
}

int ui_game_for_two(void) {
  return !intro_open && for_two();
}

int ui_game_player_to_play(void) {
  return ui_game_for_two() && playing == GAME_GOLF ? golf_match_player_to_play(&golf_match) : 0;
}

void ui_set_board_timing(void (*read)(struct ui_board_timing *timing)) {
  board_timing = read;
}

void ui_set_game_refresh(ui_refresh_fn refresh) {
  game_refresh = refresh;
}

const char *ui_game_scene(void) {
  if (ui_game_file_showing()) return "emulator";
  if (ui_game_board_showing()) return child_scenes[playing];
  return mode == MODE_BUILT_IN && !intro_open && !paused && !finished ? game_scenes[playing] : NULL;
}

void ui_game_file_failed(const char *message) {
  if (mode != MODE_FILE && !board_in_child) return;
  hide_stage();
  lv_obj_set_style_bg_color(stage, lv_color_hex(COLOUR_BG), 0);
  ui_show_refusal(message);
}

void ui_game_interrupt(void) {
  hold_end(&paddle_hold);
  if (mode == MODE_NONE || paused || finished || intro_open || ui_game_load_showing()) return;
  open_sheet();
}

void ui_game_show_pause_menu(int shown) {
  if (mode == MODE_NONE || !paused) return;
  lv_obj_set_flag(tint, LV_OBJ_FLAG_HIDDEN, !shown);
}

int ui_game_runs_alone(void) {
  if (mode == MODE_NONE || intro_open || paused || finished || ui_game_load_showing()) return 0;
  return mode == MODE_FILE || playing != GAME_GOLF;
}

void ui_game_set_place(enum ui_game_place fresh) {
  if (mode != MODE_FILE || fresh == file_place) return;
  file_place = fresh;
  if (paused && !file_page) set_sheet_detail();
}

enum ui_game_place ui_game_place(void) {
  return file_place;
}

int ui_game_is_file(void) {
  return mode == MODE_FILE;
}

const char *ui_game_log_name(void) {
  return mode == MODE_FILE ? "file" : game_tunes[playing];
}

void ui_game_quit(void) {
  if (mode != MODE_NONE) quit_game();
}

void ui_set_game_gate(int (*allowed)(const char *game)) {
  game_gate = allowed;
}

void ui_games_open_place(int game) {
  if (mt_setup) mt_close_setup();
  if (add_open) show_add_page(0);
  active_tab = TAB_BUILT_IN;
  tabs_focused = 0;
  if (game >= 0 && game < BUILT_IN_COUNT) selected[TAB_BUILT_IN] = game;
  render();
  if (game >= 0 && game < BUILT_IN_COUNT) start_built_in((enum built_in)game);
}

void ui_games_play_built_in(int game) {
  if (game >= 0 && game < BUILT_IN_COUNT) start_built_in((enum built_in)game);
}

void ui_games_play_path(const char *path) {
  for (int i = 0; i < file_count; i++) {
    if (strcmp(files[i].path, path)) continue;
    start_file(i);
    return;
  }
}

void ui_games_focus(int focused) {
  if (hosted) return;
  const int arriving = focused && !page_focused;
  page_focused = focused;
  if (!focused && mt_setup) mt_close_setup();
  if (!focused && add_open) show_add_page(0);
  if (arriving) tabs_focused = 0;
  render();
}

int ui_games_handle_key(enum ui_key key) {
  if (mt_setup) {
    mt_setup_key(key);
    render();
    return 1;
  }
  if (add_open) {
    const int closing = key == UI_KEY_BACK || key == UI_KEY_LEFT || key == UI_KEY_OK;
    if (closing) show_add_page(0);
    render();
    return 1;
  }
  if (key == UI_KEY_YELLOW && !hosted) {
    show_add_page(1);
    render();
    return 1;
  }
  if (key == UI_KEY_GREEN && sort_offered()) cycle_sort();
  const int kept = tabs_focused ? tab_bar_handle_key(key) : list_handle_key(key);
  render();
  return kept;
}

void ui_games_note_press_source(int sends_release, int held) {
  press_sends_release = sends_release;
  press_held = held;
}

void ui_games_handle_play_release(enum ui_key key) {
  const int direction = paddle_direction(key);
  if (direction) hold_release(&paddle_hold, direction);
  if (direction && tennis_in_child()) {
    board_handlers.key_board(key, UI_BOARD_KEY_RELEASED, press_sends_release);
  }
  const int racing = mode == MODE_BUILT_IN && playing == GAME_RACER;
  const int held_in_child = mode == MODE_BUILT_IN && board_in_child &&
    (playing == GAME_RACER || playing == GAME_BRICKS || playing == GAME_GOLF);
  const int turning = mode == MODE_BUILT_IN && playing == GAME_GOLF && !board_in_child;
  if (turning && golf_step_of(key)) golf_turn_release(&golf_turn, golf_step_of(key));
  if (held_in_child) board_handlers.key_board(key, UI_BOARD_KEY_RELEASED, press_sends_release);
  else if (racing) racer_release_shift(&racer, racer_shift_key(key));
}

static int file_slot, file_flags, file_confirm, file_pending;
static void (*file_send)(unsigned, unsigned);
void ui_file_controls(void (*send)(unsigned, unsigned)) { file_send = send; }
static int cheat_kind, digit, length, editing;
static char draft[17], manual[17];
static void (*cheat_sink)(unsigned,const char*);
void ui_cheat_sink(void (*send)(unsigned,const char*)) { cheat_sink=send; }
#include "catalog109.h"
static const struct catalog_game *match_game;
static int browse_index, manual_slot;
static char slots[16][17];
static int origins[16]; /* zero means manual, otherwise catalogue index + 1 */
static int active_count(void) {
  int n=0;
  for(int i=0;i<16;i++) n+=!!slots[i][0];
  return n;
}
static int lookup_slot(const char *code) {
  for(int i=0;i<16;i++) if(!strcmp(slots[i],code))return i;
  return -1;
}
static void send_slots(void){
  cheat_sink(active_count()?8:0,(const char*)slots);
}
static void remove_slot(int i){
  memset(slots[i],0,17);origins[i]=0;
}
static int add_slot(const char *code,int origin){
  int i=lookup_slot("");
  if(i<0 || active_count()>=16 || !code[0] || strlen(code)>16 || lookup_slot(code)>=0)return -1;
  strcpy(slots[i],code);origins[i]=origin;
  return i;
}
static void reset_slots(void){
  memset(slots,0,sizeof slots);memset(origins,0,sizeof origins);
  manual_slot=-1;
}
static const struct catalog_game *find_catalog(int kind,const char *name) {
  char key[202];
  const char *dot=strrchr(name,'.');
  if(!dot || !kind) return NULL;
  if(kind==1 && dot-name>=10 && !memcmp(dot-10," (Lock-On)",10)) dot-=10;
  unsigned n=1;
  key[0]='0'+kind;
  for(;name<dot;name++){
    unsigned char c=*name;
    if(c>='A' && c<='Z') c+='a'-'A';
    if((c>='a' && c<='z')||(c>='0' && c<='9')){
      if(n>=sizeof key-1)return NULL;
      key[n++]=(char)c;
    }
  }
  key[n]=0;
  size_t lo=0,hi=sizeof catalog_games/sizeof catalog_games[0];
  while(lo<hi){
    size_t mid=lo+(hi-lo)/2;
    int cmp=strcmp(key,catalog_games[mid].key);
    if(!cmp)return catalog_games+mid;
    if(cmp<0)hi=mid;else lo=mid+1;
  }
  return NULL;
}
static void browse_draw(void){
  const struct catalog_item *item=&catalog_items[match_game->start+browse_index];
  lv_label_set_text_fmt(sheet_title,"Codes %d/%u   %d/16 on",browse_index+1,match_game->count,active_count());
  lv_label_set_text(sheet_detail,"Left/right moves, up/down skips 10");
  lv_label_set_text(choice_labels[0],lookup_slot(item->code)>=0?"On - OK to disable":active_count()==16?"Full - disable one":"Off - OK to enable");
  lv_label_set_text(choice_labels[1],item->desc);
  lv_label_set_long_mode(choice_labels[1],LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
  lv_obj_set_width(choice_labels[1],LV_PCT(90));
  lv_label_set_text(choice_labels[2],item->code);
  lv_label_set_long_mode(choice_labels[2],LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
  lv_obj_set_width(choice_labels[2],LV_PCT(90));
}
static void browse_key(enum ui_key key){
  int count=(int)match_game->count;
  int step=key==UI_KEY_LEFT?-1:key==UI_KEY_RIGHT?1:key==UI_KEY_UP?-10:key==UI_KEY_DOWN?10:0;
  browse_index=(browse_index+count+step%count)%count;
  if(key==UI_KEY_BACK || key==UI_KEY_PLAY_PAUSE){file_page=3;choice=5;}
  if(key==UI_KEY_OK){
    const char *code=catalog_items[match_game->start+browse_index].code;
    int i=lookup_slot(code);
    if(i>=0){remove_slot(i);if(manual_slot==i)manual_slot=-1;}
    else if(add_slot(code,browse_index+1)<0)return;
    send_slots();
  }
  render_sheet();
}

static void cheat_init(const struct ui_game_file *f) {
  const char *name=strrchr(f->path,'/');
  name=name?name+1:f->path;
  cheat_kind=f->system==UI_GAME_MEGA_DRIVE?1:f->system==UI_GAME_NES?2:
    f->system==UI_GAME_GAME_BOY_ADVANCE?3:f->system==UI_GAME_PLAYSTATION?4:0;
  match_game=find_catalog(cheat_kind,name);
  reset_slots(); browse_index=0;
  editing=digit=0;
  manual[0]=0;
}
static const char *alphabet(void) {
  return cheat_kind==2 ? "APZLGITYEOXUKSVN" : "0123456789ABCDEF";
}
static const char *format_name(void) {
  if (cheat_kind==1) return "Action Replay FF + 8 hex";
  if (cheat_kind==2) return "NES Game Genie";
  if (cheat_kind==3) return "GBA GameShark";
  return "PS1 GameShark 80 or 30";
}
static void draw_cheats(void) {
  char text[64];
  lv_label_set_text_fmt(sheet_title,"%s   %d/16 on",editing?"Enter code":"Cheats",active_count());
  lv_label_set_text(sheet_detail,editing ? "Left/right moves, up/down edits" : format_name());
  if (editing) {
    snprintf(text,sizeof text,"%s%.*s[%c]%s",cheat_kind==1?"FF":"",digit,draft,draft[digit],draft+digit+1);
    lv_label_set_text(choice_labels[0],text);
    lv_label_set_text(choice_labels[1],digit+1==length?"OK to enable":"OK advances");
    lv_label_set_text(choice_labels[2],"Back cancels");
    return;
  }
  if(manual_slot>=0) lv_label_set_text_fmt(choice_labels[3],"Off? %s",slots[manual_slot]);
  else lv_label_set_text(choice_labels[3],active_count()==16?"16 active - full":"Enter code");
  if(choice==3)lv_label_set_text(sheet_detail,"Left cycles manual codes, OK selects");
  lv_label_set_text(choice_labels[4],"All off");
  if(match_game) lv_label_set_text_fmt(choice_labels[5],"Browse %u codes",match_game->count);
}
static void cheat_key(enum ui_key key) {
  int back=key==UI_KEY_BACK || key==UI_KEY_PLAY_PAUSE;
  if (editing) {
    if (back) {editing=0;choice=3;}
    else if (key==UI_KEY_LEFT && digit) digit--;
    else if (key==UI_KEY_RIGHT && digit+1<length) digit++;
    else if (key==UI_KEY_UP || key==UI_KEY_DOWN) {
      const char *chars=alphabet();
      int at=(int)(strchr(chars,draft[digit])-chars);
      draft[digit]=chars[(at+(key==UI_KEY_UP?1:15))%16];
    } else if (key==UI_KEY_OK && ++digit==length) {
      if (cheat_kind==4 && strncmp(draft,"80",2) && strncmp(draft,"30",2)) {
        digit=0; lv_label_set_text(sheet_detail,"Start with 80 or 30");return;
      }
      if(add_slot(draft,0)<0){digit=0;lv_label_set_text(sheet_detail,"Already active or full");return;}
      strcpy(manual,draft);editing=0;choice=3;
      send_slots();
    }
  } else if (back) {file_page=1;choice=4;}
  else if (key==UI_KEY_UP || key==UI_KEY_DOWN) choice=next_choice(key==UI_KEY_UP?-1:1);
  else if(choice==3 && key==UI_KEY_LEFT){
    do {manual_slot++;if(manual_slot==16)manual_slot=-1;}
    while(manual_slot>=0 && (!slots[manual_slot][0] || origins[manual_slot]));
  }
  else if (key==UI_KEY_OK || (choice==3 && key==UI_KEY_RIGHT)) {
    if(choice==5 && match_game) {
      choice=0;file_page=4;
    } else if(choice==3 && manual_slot>=0){
      remove_slot(manual_slot);manual_slot=-1;send_slots();
    } else if (choice==3) {
      if(active_count()>=16)return;
      length=cheat_kind==2?(key==UI_KEY_RIGHT?8:6):cheat_kind==3?16:cheat_kind==4?12:8;
      memset(draft,alphabet()[0],length); draft[length]=0;
      if ((int)strlen(manual)==length) strcpy(draft,manual);
      else if (cheat_kind==4) draft[0]='8';
      digit=0;editing=1;choice=0;
    } else {
      if (choice==4) reset_slots();
      send_slots();
    }
  }
  render_sheet();
}

static void file_draw(void) {
  if(file_page==4){browse_draw();return;}
  if(file_page==3){draw_cheats();return;}
  lv_label_set_text(choice_labels[4],"Cheats");
  const char *rows[4];
  const char *help = "Left or right changes a setting";
  if (file_page == 1) {
    rows[0] = file_slot ? "Slot 2" : "Slot 1";
    rows[1] = file_confirm == 1 ? "Confirm save" : "Save state";
    rows[2] = file_confirm == 2 ? "Confirm load" : "Load state";
    rows[3] = "More settings";
    help = file_pending ? "Working..." : file_confirm == 1 ? "OK replaces this slot" :
      file_confirm == 2 ? "OK replaces current play" : "Back returns to pause";
  } else {
    rows[0] = (file_flags&1) ? "Rewind off" : "Rewind on";
    rows[1] = (file_flags&2) ? "Speed 2x" : "Speed 1x";
    rows[2] = (file_flags&4) ? "Volume off" : (file_flags&16) ? "Volume 50%" : "Volume 100%";
    rows[3] = (file_flags&8) ? "A/B swapped" : "A/B normal";
    help = choice==0 ? "Hold L3 to rewind" : choice==1 ? "2x mutes game sound" :
      choice==2 ? "Game sound at 1x" : "Applies to both players";
  }
  lv_label_set_text(sheet_title,file_page==1 ? "Game options" : "Game settings");
  lv_label_set_text(sheet_detail,help);
  for(int i=0;i<4;i++) lv_label_set_text(choice_labels[i],rows[i]);
}
void ui_file_result(const char *text) {
  if (!file_pending) return;
  file_pending=0;
  if (paused && file_page==1) lv_label_set_text(sheet_detail,text);
}
static void file_menu_key(enum ui_key key) {
  if(file_page==4){browse_key(key);return;}
  if(file_page==3){cheat_key(key);return;}
  if (key==UI_KEY_BACK || key==UI_KEY_PLAY_PAUSE) {
    if (file_confirm) file_confirm=0;
    else if (file_page==2) { file_page=1; choice=3; }
    else {
      file_page=0;
      choice=CHOICE_OPTIONS;
      lv_label_set_text(sheet_title,lv_label_get_text(stage_title));
      set_sheet_detail();
    }
  } else if (!file_pending) {
    if (key==UI_KEY_UP || key==UI_KEY_DOWN) {
      choice=next_choice(key==UI_KEY_UP ? -1 : 1);
      file_confirm=0;
    } else if (key==UI_KEY_OK || key==UI_KEY_LEFT || key==UI_KEY_RIGHT) {
      if (file_page==2) {
        if (choice==2) {
          int level=(file_flags&4)?0:(file_flags&16)?1:2;
          level=(level+(key==UI_KEY_LEFT ? 2:1))%3;
          file_flags=(file_flags&~20)|(level==0 ? 4 : level==1 ? 16 : 0);
        } else file_flags ^= 1<<choice;
        file_send(0,file_flags);
      } else if (choice==0) file_slot ^= 1;
      else if (key==UI_KEY_OK) {
        if(choice==4){file_page=3; choice=3;}
        else if (choice==3) {file_page=2; choice=0;}
        else if (file_confirm!=choice) file_confirm=choice;
        else {
          file_confirm=0;
          file_pending=1;
          file_send(2*file_slot+choice,file_flags);
        }
      }
    }
  }
  render_sheet();
}

void ui_open_file_options(void) {
  if (!ui_game_file_showing() || !file_send) return;
  open_sheet();
  choice=CHOICE_OPTIONS;
  choose();
  render_sheet();
}
static unsigned test_request;
static void test_cheats(unsigned bits,const char *code) {
  test_request=bits;
  (void)code;
}
static void test_send(unsigned request,unsigned flags) {test_request=request+16*flags;}
static int mt_ui_test(void);
int check_file_menu(void) {
  if(mt_ui_test())return 25;
  lv_init();
  lv_display_t *display=lv_display_create(1280,720);
  if (!display) return 1;
  lv_obj_t *root=lv_screen_active();
  sheet_title=lv_label_create(root);
  stage_title=lv_label_create(root);
  sheet_detail=lv_label_create(root);
  for (int i=0;i<CHOICE_COUNT;i++) {
    choice_boxes[i]=lv_obj_create(root);
    choice_labels[i]=lv_label_create(choice_boxes[i]);
  }
  mode=MODE_FILE; paused=0;
  tint=lv_obj_create(root); sheet=lv_obj_create(tint);
  ui_file_controls(test_send);
  ui_open_file_options();
  if (!paused || file_page!=1 || choice!=0) return 8;
  puts("Direct pause to game options OK");
  if (!file_page || strcmp(lv_label_get_text(choice_labels[0]),"Slot 1")) return 2;
  file_menu_key(UI_KEY_RIGHT);
  file_menu_key(UI_KEY_DOWN);
  file_menu_key(UI_KEY_OK);
  if(test_request || !file_confirm) return 3;
  file_menu_key(UI_KEY_OK);
  if(test_request!=3 || !file_pending) return 4;
  ui_file_result("Slot 2 saved");
  file_menu_key(UI_KEY_DOWN);
  file_menu_key(UI_KEY_OK);file_menu_key(UI_KEY_OK);
  if(test_request!=4) return 5;
  ui_file_result("Slot 2 loaded");
  file_menu_key(UI_KEY_DOWN);file_menu_key(UI_KEY_OK);
  for(int i=0;i<4;i++){file_menu_key(UI_KEY_OK);file_menu_key(UI_KEY_DOWN);}
  if(test_request!=240) return 6;
  file_menu_key(UI_KEY_BACK);file_menu_key(UI_KEY_BACK);
  if(file_page || choice!=CHOICE_OPTIONS || strcmp(lv_label_get_text(choice_labels[0]),"Resume"))return 7;
  ui_cheat_sink(test_cheats);
  file_page=1; choice=4; cheat_kind=3; reset_slots();
  file_menu_key(UI_KEY_OK);
  if(file_page!=3 || choice!=3)return 9;
  file_menu_key(UI_KEY_OK);
  file_menu_key(UI_KEY_UP);
  for(int i=0;i<16;i++) file_menu_key(UI_KEY_OK);
  if(test_request!=8 || editing || strcmp(manual,"1000000000000000")) return 11;
  file_menu_key(UI_KEY_BACK);
  if(file_page!=1 || choice!=4) return 12;
  file_menu_key(UI_KEY_OK);
  choice=4;file_menu_key(UI_KEY_OK);
  if(test_request || active_count())return 10;
  for(unsigned i=0;i<16;i++){
    char sample[17];
    snprintf(sample,sizeof sample,"%016X",i);
    if(add_slot(sample,0)<0)return 21;
  }
  if(active_count()!=16 || add_slot("12345678",0)>=0)return 22;
  remove_slot(0);
  if(active_count()!=15)return 23;
  reset_slots();
  puts("Manual GameShark entry, Back, all off, limit and removal OK");
  puts("LVGL game options, confirmations, flags and back navigation OK");
  return 0;
}
int ui_games_handle_play_held(enum ui_key key) {
  if (playing != GAME_GOLF || !golf_step_of(key) || !ui_game_built_in_showing()) return 0;
  if (board_in_child) board_handlers.key_board(key, UI_BOARD_KEY_HELD, press_sends_release);
  else golf_turn_hold(&golf_turn, golf_step_of(key));
  return 1;
}

int ui_games_handle_play_key(enum ui_key key) {
  if (mode == MODE_NONE) return 0;
  if (intro_open) return handle_intro_key(key);
  if (ui_game_load_showing()) return handle_load_key(key);
  idle_crashes = 0;
  if (!paddle_direction(key) && !swing_key(key)) {
    hold_end(&paddle_hold);
    release_board_paddle();
  }
  if (paused && mode==MODE_FILE && file_page && key!=UI_KEY_EXIT) {
    file_menu_key(key);
    return 1;
  }
  if (paused && pause_options_open) return handle_pause_options_key(key);
  if (paused) {
    const int chosen_before = choice;
    if (key == UI_KEY_UP) choice = next_choice(-1);
    if (key == UI_KEY_DOWN) choice = next_choice(1);
    if (key == UI_KEY_TEXT && mode == MODE_BUILT_IN) toggle_music();
    if (choice != chosen_before) ui_play_menu_sound("focus");
    if (key == UI_KEY_OK) ui_play_menu_sound("select");
    if (key == UI_KEY_BACK || key == UI_KEY_PLAY_PAUSE) ui_play_menu_sound("back");
    if (key == UI_KEY_EXIT) quit_game();
    else if (key == UI_KEY_OK) choose();
    else if (key == UI_KEY_BACK || key == UI_KEY_PLAY_PAUSE) close_sheet();
    if (mode != MODE_NONE && paused) render_sheet();
    return 1;
  }
  if (key == UI_KEY_EXIT) {
    quit_game();
    return 1;
  }
  if (key == UI_KEY_TEXT && mode == MODE_BUILT_IN) {
    toggle_music();
    if (!finished) show_music_state();
    return 1;
  }
  if (key == UI_KEY_BACK && game_over) {
    quit_game();
    return 1;
  }
  if (key == UI_KEY_BACK || key == UI_KEY_MENU) {
    open_sheet();
    return 1;
  }
  if (key == UI_KEY_OK && playing == GAME_SNAKE && mode == MODE_BUILT_IN && ending_ms) {
    if (snake_burst_skippable()) skip_snake_burst();
    return 1;
  }
  const int pause_key = key == UI_KEY_PLAY_PAUSE || (key == UI_KEY_OK && ui_game_ok_pauses());
  if (mode != MODE_FILE && !finished && pause_key) {
    open_sheet();
    return 1;
  }
  if (mode == MODE_FILE) {
    if (handlers.press_file_key) handlers.press_file_key(key);
    return 1;
  }
  if (finished) {
    if (key == UI_KEY_OK && ui_game_over_animating()) ui_game_over_skip();
    else if (key == UI_KEY_OK && stage_won && replay_allowed()) next_stage();
    else if (key == UI_KEY_OK && replay_allowed()) restart_game();
    return 1;
  }
  if (board_in_child && (playing == GAME_SNAKE || playing == GAME_BRICKS)) {
    board_handlers.key_board(key, UI_BOARD_KEY_PRESSED, press_sends_release);
    return 1;
  }
  if (playing == GAME_SNAKE) snake_key(key);
  if (tennis_in_child()) {
    board_handlers.key_board(key, UI_BOARD_KEY_PRESSED, press_sends_release);
    return 1;
  }
  if (paddle_direction(key)) move_paddle(paddle_direction(key));
  if (swing_key(key)) swing_tennis();
  if (playing == GAME_RUNNER && (key == UI_KEY_OK || key == UI_KEY_UP)) runner_key();
  if (playing == GAME_GOLF && board_in_child) {
    golf_hit_sent |= key == UI_KEY_OK;
    board_handlers.key_board(key, UI_BOARD_KEY_PRESSED, press_sends_release);
    return 1;
  }
  if (playing == GAME_GOLF) golf_key(key);
  const int steers = playing == GAME_RACER && (key == UI_KEY_LEFT || key == UI_KEY_RIGHT);
  if (steers && press_held) return 1;
  if (playing == GAME_RACER && board_in_child) {
    board_handlers.key_board(key, UI_BOARD_KEY_PRESSED, press_sends_release);
    return 1;
  }
  if (steers) racer_steer(&racer, key == UI_KEY_LEFT ? -1 : 1);
  if (playing == GAME_RACER) racer_press_shift(&racer, racer_shift_key(key), press_sends_release);
  return 1;
}

static int racer_shift_key(enum ui_key key) {
  if (key == UI_KEY_UP || key == UI_KEY_OK) return RACER_KEY_UP;
  return key == UI_KEY_DOWN ? RACER_KEY_DOWN : RACER_KEY_NONE;
}

static int paddle_direction(enum ui_key key) {
  if (mode != MODE_BUILT_IN) return 0;
  if (playing == GAME_TENNIS) return key == UI_KEY_UP ? -1 : key == UI_KEY_DOWN ? 1 : 0;
  if (playing == GAME_BRICKS) return key == UI_KEY_LEFT ? -1 : key == UI_KEY_RIGHT ? 1 : 0;
  return 0;
}

static int tennis_in_child(void) {
  return mode == MODE_BUILT_IN && playing == GAME_TENNIS && board_in_child;
}

static int swing_key(enum ui_key key) {
  return mode == MODE_BUILT_IN && playing == GAME_TENNIS && key == UI_KEY_OK;
}

static void swing_tennis(void) {
  if (!tennis_smashes_left(&tennis)) {
    play_sound("denied");
    return;
  }
  if (tennis_swing(&tennis)) swing_missed = 1;
}

static void move_paddle(int direction) {
  const int step = hold_press(&paddle_hold, direction, press_sends_release);
  if (!step) return;
  if (playing == GAME_TENNIS) tennis_step(&tennis, step);
  if (playing == GAME_BRICKS) bricks_step(&bricks, step);
}

static void build_page(void) {
  view = lv_obj_create(panel);
  lv_obj_remove_style_all(view);
  lv_obj_remove_flag(view, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(view, LV_PCT(100), LV_PCT(100));
  build_tabs();
  build_sort_label();
  build_rows();
  note = ui_web_text_create(view, ui_fonts.meta, COLOUR_TEXT_2, CONTENT_WIDTH - ui_px(8));
  build_page_hints();
  build_add_page();
}

static void build_page_hints(void) {
  page_hints = ui_hint_bar(panel, CONTENT_WIDTH, 0);
  sort_hint = ui_colour_hint(page_hints, COLOUR_KEY_GREEN, "Sort");
  ui_colour_hint(page_hints, COLOUR_KEY_YELLOW, add_hint_name);
  search_hint = ui_key_hint(page_hints, "Text", "Search");
  page_hint = ui_page_hint_slot(page_hints);
  lv_obj_align(page_hints, LV_ALIGN_BOTTOM_LEFT, ui_px(8), 0);
}

static void build_add_page(void) {
  add_page = lv_obj_create(view);
  lv_obj_remove_style_all(add_page);
  lv_obj_remove_flag(add_page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(add_page, CONTENT_WIDTH, CONTENT_HEIGHT);
  lv_obj_set_y(add_page, RECORDINGS_RAISE);
  lv_obj_set_flex_flow(add_page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(add_page, ui_px(16), 0);
  lv_obj_set_style_pad_left(add_page, ui_px(4), 0);
  lv_obj_set_style_pad_top(add_page, HEADING_Y, 0);
  lv_obj_t *title = ui_text(add_page, ui_fonts.title, COLOUR_TEXT_1, add_row_name);
  lv_obj_set_style_margin_bottom(title, ui_px(8), 0);
  ui_games_build_add_steps(add_page);
  lv_obj_t *hints = ui_hint_bar(add_page, CONTENT_WIDTH, 0);
  lv_obj_add_flag(hints, LV_OBJ_FLAG_IGNORE_LAYOUT);
  ui_key_hint(hints, "Back", "Games");
  lv_obj_align(hints, LV_ALIGN_BOTTOM_LEFT, ui_px(4), 0);
  lv_obj_add_flag(add_page, LV_OBJ_FLAG_HIDDEN);
}

static void show_add_page(int open) {
  add_open = open;
  if (open) lv_obj_remove_flag(add_page, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(add_page, LV_OBJ_FLAG_HIDDEN);
}

static void build_tabs(void) {
  tab_track = lv_obj_create(view);
  lv_obj_remove_style_all(tab_track);
  lv_obj_remove_flag(tab_track, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(tab_track, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(tab_track, TAB_GAP, 0);
  lv_obj_set_size(tab_track, LV_SIZE_CONTENT, TAB_HEIGHT);
  lv_obj_set_pos(tab_track, ui_px(4), tab_bar_y());
  for (int i = 0; i < TAB_COUNT; i++) {
    tab_boxes[i] = lv_obj_create(tab_track);
    lv_obj_remove_style_all(tab_boxes[i]);
    lv_obj_remove_flag(tab_boxes[i], LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(tab_boxes[i], LV_SIZE_CONTENT, TAB_HEIGHT);
    lv_obj_set_style_radius(tab_boxes[i], TAB_RADIUS, 0);
    lv_obj_set_style_bg_color(tab_boxes[i], lv_color_hex(COLOUR_PRIMARY), 0);
    lv_obj_set_style_pad_hor(tab_boxes[i], TAB_PAD, 0);
    lv_obj_set_style_pad_top(tab_boxes[i], ui_tab_label_pad_top(), 0);
    tab_labels[i] = ui_text(tab_boxes[i], ui_fonts.section, COLOUR_TEXT_1, tab_names[i]);
  }
}

static void build_sort_label(void) {
  sort_label = ui_text(view, ui_fonts.meta, COLOUR_TEXT_3, "");
  const int tab_text_top = TAB_BAR_TOP + ui_tab_label_pad_top();
  const int sort_y = ui_top_on_baseline(ui_fonts.meta, ui_fonts.section, tab_text_top);
  lv_obj_align(sort_label, LV_ALIGN_TOP_RIGHT, -ROW_INSET, sort_y);
}

static void build_rows(void) {
  ui_row_pool_create(&row_pool, view, VISIBLE_ROWS, ROW_HEIGHT, ROW_GAP);
  for (int i = 0; i < ROW_SLOTS; i++) {
    lv_obj_t *row = lv_obj_create(row_pool.holder);
    lv_obj_remove_style_all(row);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(row, CONTENT_WIDTH - ui_px(8));
    lv_obj_set_style_radius(row, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    row_icons[i] = ui_game_icon_create(row, ICON_SIZE);
    lv_obj_align(row_icons[i], LV_ALIGN_LEFT_MID, ICON_X, 0);
    row_names[i] = ui_text(row, ui_fonts.section, COLOUR_TEXT_1, "");
    lv_obj_set_x(row_names[i], TEXT_X);
    lv_obj_set_width(row_names[i], TEXT_WIDTH);
    lv_label_set_long_mode(row_names[i], LV_LABEL_LONG_MODE_DOTS);
    row_details[i] = ui_text(row, ui_fonts.meta, COLOUR_TEXT_2, "");
    lv_obj_set_x(row_details[i], TEXT_X);
    lv_obj_set_width(row_details[i], TEXT_WIDTH);
    lv_label_set_long_mode(row_details[i], LV_LABEL_LONG_MODE_DOTS);
    row_boxes[i] = row;
  }
  size_rows();
}

static void size_rows(void) {
  const int row_height = hosted ? LIST_ROW_HEIGHT : ROW_HEIGHT;
  ui_row_pool_resize(&row_pool, row_height, hosted ? LIST_ROW_GAP : ROW_GAP);
  for (int i = 0; i < ROW_SLOTS; i++) {
    lv_obj_set_height(row_boxes[i], row_height);
    lv_obj_set_y(row_names[i], hosted ? LIST_NAME_TOP : NAME_TOP);
    lv_obj_set_y(row_details[i], hosted ? LIST_DETAIL_TOP : DETAIL_TOP);
  }
}

static void render(void) {
  render_page_hints();
  if (add_open) {
    lv_obj_add_flag(tab_track, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(note, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < ROW_SLOTS; i++) lv_obj_add_flag(row_boxes[i], LV_OBJ_FLAG_HIDDEN);
    return;
  }
  render_tabs();
  render_rows();
  render_note();
  plan_preload();
}

static void plan_preload(void) {
  if (!preload_cover) return;
  const int row = preload_wanted_row();
  if (row == preload_row) return;
  end_preload();
  preload_row = row;
  if (row >= 0) preload_timer = lv_timer_create(preload_step, PRELOAD_REST_MS, NULL);
}

static int preload_wanted_row(void) {
  if (mode == MODE_BUILT_IN && ui_game_tip_showing() && !tip_over_intro) return (int)playing;
  const int on_list = page_focused && !tabs_focused && !add_open && mode == MODE_NONE;
  const int row = selected[TAB_BUILT_IN];
  if (!on_list || active_tab != TAB_BUILT_IN || row >= BUILT_IN_COUNT) return -1;
  return ui_settings_game_choices(row).simple ? -1 : row;
}

static void preload_step(lv_timer_t *timer) {
  if (lv_timer_get_user_data(timer) || preload_wanted_row() != preload_row) {
    end_preload();
    return;
  }
  const struct ui_game_art_request request = art_request((enum built_in)preload_row);
  preload_cover(&request);
  lv_timer_set_user_data(timer, timer);
  lv_timer_set_period(timer, PRELOAD_KEEP_MS);
}

static void end_preload(void) {
  if (preload_timer) lv_timer_delete(preload_timer);
  preload_timer = NULL;
  preload_row = -1;
  preload_cover(NULL);
}

static void render_page_hints(void) {
  if (hosted || add_open || mt_setup) lv_obj_add_flag(page_hints, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(page_hints, LV_OBJ_FLAG_HIDDEN);
  ui_page_hint_fit(page_hint, row_count(active_tab), visible_rows());
  if (ui_games_search_offered()) lv_obj_remove_flag(search_hint, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(search_hint, LV_OBJ_FLAG_HIDDEN);
  if (sort_offered()) lv_obj_remove_flag(sort_hint, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(sort_hint, LV_OBJ_FLAG_HIDDEN);
  if (sort_offered()) lv_obj_remove_flag(sort_label, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(sort_label, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(sort_label, sort_names[sort_order]);
}

static int sort_offered(void) {
  return !hosted && !add_open && active_tab == TAB_YOURS && file_count > 1;
}

static void cycle_sort(void) {
  sort_order = (enum sort_order)((sort_order + 1) % SORT_COUNT);
  apply_sort();
  selected[TAB_YOURS] = 0;
  top[TAB_YOURS] = 0;
  ui_sort_changed();
}

void ui_games_set_sort(int order) {
  if (order < 0 || order >= SORT_COUNT) return;
  sort_order = (enum sort_order)order;
  apply_sort();
  if (panel) render();
}

int ui_games_sort(void) {
  return sort_order;
}

static void apply_sort(void) {
  memcpy(files, received, sizeof files[0] * (size_t)file_count);
  if (sort_order == SORT_A_TO_Z) qsort(files, (size_t)file_count, sizeof files[0], compare_a_to_z);
  if (sort_order == SORT_Z_TO_A) qsort(files, (size_t)file_count, sizeof files[0], compare_z_to_a);
  if (sort_order == SORT_LAST_PLAYED) {
    qsort(files, (size_t)file_count, sizeof files[0], compare_last_played);
  }
  if (sort_order == SORT_NEWEST) qsort(files, (size_t)file_count, sizeof files[0], compare_newest);
  if (sort_order == SORT_OLDEST) qsort(files, (size_t)file_count, sizeof files[0], compare_oldest);
}

static int compare_a_to_z(const void *one, const void *other) {
  const struct ui_game_file *first = one;
  const struct ui_game_file *second = other;
  const int by_name = strcasecmp(first->name, second->name);
  return by_name ? by_name : strcmp(first->path, second->path);
}

static int compare_z_to_a(const void *one, const void *other) {
  return compare_a_to_z(other, one);
}

static int compare_newest(const void *one, const void *other) {
  const struct ui_game_file *first = one;
  const struct ui_game_file *second = other;
  if (first->added != second->added) return first->added < second->added ? 1 : -1;
  return compare_a_to_z(one, other);
}

static int compare_oldest(const void *one, const void *other) {
  const struct ui_game_file *first = one;
  const struct ui_game_file *second = other;
  if (first->added != second->added) return first->added < second->added ? -1 : 1;
  return compare_a_to_z(one, other);
}

static int compare_last_played(const void *one, const void *other) {
  const struct ui_game_file *first = one;
  const struct ui_game_file *second = other;
  if (first->last_played != second->last_played) {
    return first->last_played < second->last_played ? 1 : -1;
  }
  return compare_a_to_z(one, other);
}

int ui_games_search_offered(void) {
  const int rows_in_two_pages = 2 * visible_rows();
  return !hosted && !add_open && active_tab == TAB_YOURS && file_count > rows_in_two_pages;
}

int ui_games_row_count(void) {
  return row_count(active_tab);
}

int ui_games_row(void) {
  return selected[active_tab];
}

int ui_games_page_rows(void) {
  return visible_rows();
}

static void render_tabs(void) {
  if (!tabs_shown()) {
    lv_obj_add_flag(tab_track, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_set_y(tab_track, tab_bar_y());
  lv_obj_remove_flag(tab_track, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < TAB_COUNT; i++) {
    const int active = i == (int)active_tab;
    const int lit = active && tabs_focused && page_focused;
    const uint32_t text = lit ? COLOUR_ON_PRIMARY : active ? COLOUR_TEXT_1 : COLOUR_TAB_INACTIVE;
    lv_obj_set_style_bg_opa(tab_boxes[i], lit ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(tab_labels[i], lv_color_hex(text), 0);
  }
}

static int mt_system=-1,mt_groups[UI_GAME_SYSTEM_COUNT],mt_start[UI_GAME_SYSTEM_COUNT],mt_sizes[UI_GAME_SYSTEM_COUNT],mt_group_count;
static int mt_wanted=-1;
static void launch_file(const struct ui_game_file *file);
static void mt_group(void) {
  memset(mt_sizes,0,sizeof mt_sizes);
  mt_group_count=0;
  for(int i=0;i<mt_count;i++){
    int k=mt_list[i].system;
    if(!mt_sizes[k]){mt_groups[mt_group_count++]=k;mt_start[k]=i;}
    mt_sizes[k]++;
  }
  mt_system=-1;
  if (!mt_setup) selected[TAB_NETWORK]=top[TAB_NETWORK]=0;
}
static struct mt_config mt_form;
static lv_obj_t *mt_keys, *mt_heading;
static int mt_confirm;
static const char *mt_error;
enum mt_option { MT_PROTOCOL, MT_IP, MT_USER, MT_PASSWORD, MT_SHARE, MT_FOLDER, MT_SAVE, MT_FORGET };
static const char *const mt_labels[] = {
  "Library source", "Server IPv4 address", "Username", "Password", "Share name",
  "Folder (optional)", "Test and save", "Forget login"
};
static char *const mt_fields[] = {
  NULL, mt_form.ip, mt_form.user, mt_form.password, mt_form.share, mt_form.folder
};
static int mt_option_at(int row) {
  return mt_form.smb || !row ? row : row + MT_SAVE - 1;
}

static void mt_end_input(void) {
  ui_keyboard_wipe();
  lv_obj_add_flag(mt_keys, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(mt_heading, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(view, LV_OBJ_FLAG_HIDDEN);
  mt_typing = 0;
}

static void mt_close_setup(void) {
  if (mt_typing) mt_end_input();
  memset(&mt_form, 0, sizeof mt_form);
  mt_setup = mt_confirm = 0;
  mt_error = NULL;
  selected[TAB_NETWORK] = top[TAB_NETWORK] = 0;
}

static void mt_setup_key(enum ui_key key) {
  int option = mt_option_at(selected[TAB_NETWORK]);
  if (mt_typing) {
    enum ui_keyboard_result result = ui_keyboard_handle_key(key);
    if (result == UI_KEYBOARD_DONE) {
      /* IP is limited to 15 characters, all other fields to 63. */
      strcpy(mt_fields[option], ui_keyboard_text());
    }
    if (result != UI_KEYBOARD_EDITING) mt_end_input();
    return;
  }
  mt_error = NULL;
  if (key != UI_KEY_OK) mt_confirm = 0;
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) mt_close_setup();
  else if (key == UI_KEY_UP || key == UI_KEY_DOWN) move_selection(key == UI_KEY_UP ? -1 : 1);
  else if (option == MT_PROTOCOL && (key == UI_KEY_OK || key == UI_KEY_LEFT || key == UI_KEY_RIGHT)) {
    mt_form.smb = !mt_form.smb;
  } else if (key == UI_KEY_OK && option >= MT_IP && option <= MT_FOLDER) {
    if (!mt_keys) {
      mt_heading = ui_text(panel, ui_fonts.title, COLOUR_TEXT_1, "");
      lv_obj_set_pos(mt_heading, ui_px(4), RECORDINGS_RAISE);
      mt_keys = ui_keyboard_create(panel);
      lv_obj_set_pos(mt_keys, ui_px(4), RECORDINGS_RAISE + ui_px(66));
    }
    mt_typing = 1;
    lv_obj_add_flag(view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(mt_heading, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(mt_keys, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(mt_heading, mt_labels[option]);
    ui_keyboard_show_in(mt_keys);
    ui_keyboard_open("Done", 0, option == MT_IP ? 15 : 63, option == MT_PASSWORD);
    if (option != MT_PASSWORD) ui_keyboard_set_text(mt_fields[option]);
  } else if (key == UI_KEY_OK && option >= MT_SAVE) {
    if (mt_busy) {
      mt_error = "Library busy. Try again shortly.";
      return;
    }
    if (option == MT_FORGET && !mt_confirm) {
      mt_confirm = 1;
      return;
    }
    if (option == MT_FORGET ? !mt_config_forget() : !mt_config_save(&mt_form)) {
      mt_error = option == MT_SAVE ? "Cannot save. Check connection details." : "Cannot forget login.";
      return;
    }
    mt_close_setup();
    mt_group();
    mt_wanted = -1;
    if (option == MT_FORGET) mt_request(-1);
  }
}

static enum ui_game_icon mt_setting_row(int index, char *name, char *detail) {
  int option = mt_option_at(index);
  const char *value;
  if (option == MT_PROTOCOL) value = mt_form.smb ? "SMB 2/3   (OK to change)" : "HTTPS   (OK to change)";
  else if (option == MT_PASSWORD) value = mt_form.password[0] ? "New password entered" : "Blank keeps password for same IP and user";
  else if (option == MT_SAVE) value = mt_form.smb ? "Save only after a successful list" : "Test HTTPS and keep any saved SMB login";
  else if (option == MT_FORGET) value = mt_confirm ? "Press OK again to remove the saved login" : "Remove saved SMB settings";
  else value = mt_fields[option][0] ? mt_fields[option] : "OK to enter";
  if (mt_error && selected[TAB_NETWORK] == index) value = mt_error;
  snprintf(name, TEXT_LIMIT, "%s", mt_labels[option]);
  snprintf(detail, TEXT_LIMIT, "%.*s", TEXT_LIMIT - 1, value);
  return system_icons[UI_GAME_NES];
}

static int mt_rows(void){
  if (mt_setup) return mt_form.smb ? MT_FORGET + 1 : 3;
  return mt_system<0 ? 2+mt_group_count : 1+mt_sizes[mt_system];
}
static enum ui_game_icon mt_describe(int index,char *name,char *detail){
  if (mt_setup) return mt_setting_row(index, name, detail);
  if (mt_system < 0 && index == 1) {
    snprintf(name, TEXT_LIMIT, "Connection settings");
    snprintf(detail, TEXT_LIMIT, "SMB 2/3 login or HTTPS");
    return system_icons[UI_GAME_NES];
  }
  if(!index){
    snprintf(name,TEXT_LIMIT,"%s",mt_system<0?mt_status:"All consoles");
    snprintf(detail,TEXT_LIMIT,"%s",mt_system<0?"Network library":system_names[mt_system]);
    return system_icons[mt_system<0?UI_GAME_NES:mt_system];
  }
  if(mt_system<0){
    int k=mt_groups[index-2];
    snprintf(name,TEXT_LIMIT,"%s",system_names[k]);
    snprintf(detail,TEXT_LIMIT,"%d games",mt_sizes[k]);
    return system_icons[k];
  }
  int pos=mt_start[mt_system]+index-1;
  snprintf(name,TEXT_LIMIT,"%s",mt_list[pos].name);
  snprintf(detail,TEXT_LIMIT,"%s",pos==mt_ready?"Ready to play":pos==mt_wanted?mt_status:"OK to load from Network");
  return system_icons[mt_system];
}
static void mt_launch(int pos){
  if(pos<0||pos>=mt_count||pos!=mt_ready)return;
  struct ui_game_file game={0};
  /* The catalogue groups by extension. The downloaded header decides GB vs GBC. */
  game.system=mt_list[pos].detected-1;
  snprintf(game.name,sizeof game.name,"%.63s",mt_list[pos].name);
  snprintf(game.path,sizeof game.path,MT_CACHE "%s",mt_list[pos].name);
  launch_file(&game);
}
static void mt_open(int index){
  if (mt_system < 0 && index == 1) {
    if (!mt_config_load(&mt_form)) memset(&mt_form, 0, sizeof mt_form);
    memset(mt_form.password, 0, sizeof mt_form.password);
    mt_setup = 1;
    selected[TAB_NETWORK] = top[TAB_NETWORK] = 0;
    return;
  }
  if(mt_busy)return;
  if(!index){
    if(mt_system>=0)mt_group();
    else {mt_wanted=-1;mt_request(-1);}
  } else if(mt_system<0){
    mt_system=mt_groups[index-2];top[TAB_NETWORK]=0;selected[TAB_NETWORK]=1;
  } else {
    int pos=mt_start[mt_system]+index-1;
    if(pos==mt_ready)mt_launch(pos);
    else {mt_wanted=pos;mt_request(pos);}
  }
}
void ui_mt_tick(void){
  int event=mt_collect();
  if(!event)return;
  if(event==1)mt_group();
  if(active_tab!=TAB_NETWORK || hosted || !page_focused || mode!=MODE_NONE)return;
  if(event==2 && mt_system>=0 && !tabs_focused && !add_open && selected[TAB_NETWORK]>0 &&
     mt_ready==mt_start[mt_system]+selected[TAB_NETWORK]-1) mt_launch(mt_ready);
  else render();
}

static void render_rows(void) {
  const int count = row_count(active_tab);
  int *first = &top[active_tab];
  const int chosen = selected[active_tab];
  const int shown = visible_rows();
  if (chosen < *first) *first = chosen;
  if (chosen >= *first + shown) *first = chosen - shown + 1;
  ui_row_pool_place(&row_pool, 0, list_y(), CONTENT_WIDTH, shown);
  ui_row_pool_show_list(&row_pool, *first, count);
  for (int i = 0; i < ROW_SLOTS; i++) {
    const int index = ui_row_pool_index(&row_pool, i);
    if (index < 0 || index >= count) {
      lv_obj_add_flag(row_boxes[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(row_boxes[i], LV_OBJ_FLAG_HIDDEN);
    char name[TEXT_LIMIT];
    char detail[TEXT_LIMIT];
    const enum ui_game_icon icon = describe_row(active_tab, index, name, detail);
    const int lit = page_focused && !tabs_focused && index == chosen;
    lv_obj_set_pos(row_boxes[i], ROW_INSET, ui_row_pool_slot_y(&row_pool, i));
    lv_label_set_text(row_names[i], name);
    lv_label_set_text(row_details[i], detail);
    ui_style_row(row_boxes[i], lit);
    ui_game_icon_set(row_icons[i], icon, lit);
  }
}

static void render_note(void) {
  const int count = row_count(active_tab);
  const int shown = count < visible_rows() ? count : visible_rows();
  const int gap = shown ? NOTE_GAP : 0;
  lv_obj_set_pos(note, ui_px(4), list_y() + shown * row_pool.pitch + gap);
  lv_obj_remove_flag(note, LV_OBJ_FLAG_HIDDEN);
  if (active_tab == TAB_YOURS && count >= visible_rows() && !hosted) {
    lv_obj_add_flag(note, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  if (active_tab == TAB_YOURS) {
    const char *filled_note = hosted ? hosted_yours_note : yours_note;
    ui_web_text_set(note, count ? filled_note : no_games_note);
    return;
  }
  lv_obj_add_flag(note, LV_OBJ_FLAG_HIDDEN);
}

static int row_count(enum tab tab) {
  return tab==TAB_NETWORK ? mt_rows() : tab == TAB_YOURS ? file_count : BUILT_IN_COUNT;
}

static enum ui_game_icon describe_row(enum tab tab, int index, char *name, char *detail) {
  if(tab==TAB_NETWORK)return mt_describe(index,name,detail);
  if (tab == TAB_BUILT_IN) {
    snprintf(name, TEXT_LIMIT, "%s", built_in_names[index]);
    snprintf(detail, TEXT_LIMIT, "%s", built_in_details[index]);
    return built_in_icons[index];
  }
  const struct ui_game_file *file = &files[index];
  snprintf(name, TEXT_LIMIT, "%s", file->name);
  snprintf(detail, TEXT_LIMIT, "%s%s%s", system_names[file->system],
    file->on_usb ? " · USB stick" : "", file->saved ? " · Continues where you left off" : "");
  return system_icons[file->system];
}

static int tabs_shown(void) {
  return !hosted || (has_your_games() && hosted_view != UI_GAMES_YOURS);
}

static int list_y(void) {
  if (hosted) return tabs_shown() ? LIST_ROW_STEP : 0;
  return tabs_shown() ? TABBED_LIST_Y : RECORDINGS_RAISE;
}

static int tab_bar_y(void) {
  return hosted ? HOSTED_TAB_BAR_Y : TAB_BAR_TOP;
}

static int visible_rows(void) {
  lv_obj_update_layout(view);
  const int footer = hosted ? 0 : HINT_SPACE;
  const int room = lv_obj_get_height(view) - list_y() - footer + row_pool.gap;
  const int fit = room / row_pool.pitch;
  return fit < VISIBLE_ROWS ? fit : VISIBLE_ROWS;
}

static int list_handle_key(enum ui_key key) {
  if(active_tab==TAB_NETWORK && (key==UI_KEY_LEFT||key==UI_KEY_BACK)){
    if(mt_system>=0)mt_group();else tabs_focused=1;
    return 1;
  }
  if (key == UI_KEY_LEFT || key == UI_KEY_BACK) return 0;
  const int up = key == UI_KEY_UP || ui_page_step(key) < 0;
  if (up && selected[active_tab] == 0 && tabs_shown()) {
    tabs_focused = 1;
    return 1;
  }
  if (key == UI_KEY_UP) move_selection(-1);
  if (key == UI_KEY_DOWN) move_selection(1);
  if (ui_page_step(key)) page_selection(ui_page_step(key));
  if (key == UI_KEY_OK) activate();
  if (key == UI_KEY_RIGHT && active_tab == TAB_BUILT_IN) activate();
  return 1;
}

static int tab_bar_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || (key == UI_KEY_LEFT && active_tab == TAB_BUILT_IN)) return 0;
  if(key==UI_KEY_LEFT)active_tab=active_tab==TAB_NETWORK?TAB_YOURS:TAB_BUILT_IN;
  if(key==UI_KEY_RIGHT) {
    active_tab=(hosted||active_tab==TAB_BUILT_IN)?TAB_YOURS:TAB_NETWORK;
    if(active_tab==TAB_NETWORK && !mt_count && !mt_busy)mt_request(-1);
  }
  if ((key == UI_KEY_DOWN || key == UI_KEY_OK) && row_count(active_tab)) tabs_focused = 0;
  if (key == UI_KEY_UP && row_count(active_tab)) {
    tabs_focused = 0;
    selected[active_tab] = row_count(active_tab) - 1;
    ui_row_pool_glide(&row_pool);
  }
  if (ui_page_step(key) > 0 && row_count(active_tab)) {
    tabs_focused = 0;
    page_selection(1);
  }
  return 1;
}

static void move_selection(int delta) {
  const int count = row_count(active_tab);
  if (!count) return;
  selected[active_tab] = ui_step_row(selected[active_tab], count, delta);
  ui_row_pool_glide(&row_pool);
}

static void page_selection(int step) {
  const int count = row_count(active_tab);
  if (!count) return;
  const struct ui_page_spot at = {selected[active_tab], top[active_tab]};
  const struct ui_page_spot spot = ui_page_turn(at, count, visible_rows(), step);
  selected[active_tab] = spot.row;
  top[active_tab] = spot.top;
  ui_row_pool_glide(&row_pool);
}

static void activate(void) {
  const int index = selected[active_tab];
  if (index >= row_count(active_tab)) return;
  if(active_tab==TAB_NETWORK){mt_open(index);return;}
  if (active_tab == TAB_BUILT_IN) start_built_in((enum built_in)index);
  else start_file(index);
}

static int has_your_games(void) {
  return file_count > 0;
}

static void build_stage(lv_obj_t *screen) {
  stage = lv_obj_create(screen);
  lv_obj_remove_style_all(stage);
  lv_obj_set_size(stage, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(stage, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(stage, LV_OPA_COVER, 0);
  lv_obj_remove_flag(stage, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_image_tiled(stage, true, 0);
  build_hud_scrims();
  stage_title = ui_text(stage, ui_fonts.title, COLOUR_TEXT_1, "");
  lv_obj_set_pos(stage_title, SCREEN_PAD, ui_px(40));
  stage_score = ui_text(stage, ui_fonts.title, COLOUR_TEXT_1, "");
  lv_obj_align(stage_score, LV_ALIGN_TOP_RIGHT, -SCREEN_PAD, SCORE_Y);
  build_golf_hud();
  build_score_header();
  board_rim = lv_obj_create(stage);
  lv_obj_remove_style_all(board_rim);
  lv_obj_remove_flag(board_rim, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(board_rim, lv_color_hex(FIELD_RIM_COLOUR), 0);
  lv_obj_set_style_bg_opa(board_rim, LV_OPA_COVER, 0);
  lv_obj_add_flag(board_rim, LV_OBJ_FLAG_HIDDEN);
  board = lv_obj_create(stage);
  lv_obj_remove_style_all(board);
  lv_obj_remove_flag(board, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(board, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_set_style_bg_opa(board, LV_OPA_COVER, 0);
  build_snake_fence();
  stage_hint = ui_hint_bar(stage, SCREEN_WIDTH - 2 * SCREEN_PAD, 0);
  lv_obj_align(stage_hint, LV_ALIGN_BOTTOM_LEFT, SCREEN_PAD, -ui_px(24));
  message = ui_card(stage, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  ui_game_modal_dress(message);
  lv_obj_set_style_pad_hor(message, ui_px(32), 0);
  lv_obj_set_style_pad_ver(message, ui_px(18), 0);
  lv_obj_set_flex_flow(message, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(message, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(message, ui_px(4), 0);
  ui_text(message, ui_fonts.section, COLOUR_TEXT_1, "");
  message_detail = ui_text(message, ui_fonts.meta, COLOUR_TEXT_2, "");
  card_hints = ui_hint_bar(message, LV_SIZE_CONTENT, 0);
  lv_obj_set_style_margin_top(card_hints, CARD_HINT_GAP, 0);
  lv_obj_add_event_cb(card_hints, forget_ok_hint, LV_EVENT_DELETE, NULL);
  lv_obj_add_flag(card_hints, LV_OBJ_FLAG_HIDDEN);
  hide_message();
  lv_obj_add_flag(stage, LV_OBJ_FLAG_HIDDEN);
}

static void build_sheet(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  sheet = ui_card(tint, SHEET_WIDTH, LV_SIZE_CONTENT);
  ui_game_modal_dress(sheet);
  lv_obj_set_style_pad_all(sheet, SHEET_PAD, 0);
  lv_obj_set_flex_flow(sheet, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(sheet, CHOICE_GAP, 0);
  sheet_title = ui_text(sheet, ui_fonts.section, COLOUR_TEXT_1, "");
  sheet_detail = ui_text(sheet, ui_fonts.meta, COLOUR_TEXT_2, "Paused");
  lv_obj_set_style_margin_bottom(sheet_detail, ui_px(12), 0);
  for (int i = 0; i < CHOICE_COUNT; i++) {
    lv_obj_t *box = lv_obj_create(sheet);
    lv_obj_remove_style_all(box);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(box, LV_PCT(100), CHOICE_HEIGHT);
    lv_obj_set_style_bg_color(box, lv_color_hex(COLOUR_PRIMARY), 0);
    choice_labels[i] = ui_text(box, ui_fonts.section, COLOUR_TEXT_1, choice_names[i]);
    lv_obj_align(choice_labels[i], LV_ALIGN_LEFT_MID, ui_px(18), 0);
    choice_boxes[i] = box;
  }
  lv_obj_center(sheet);
}

static void show_stage(const char *title) {
  lv_label_set_text(stage_title, title);
  lv_obj_remove_flag(stage_title, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(stage_score, "");
  lv_obj_remove_flag(stage_score, LV_OBJ_FLAG_HIDDEN);
  hide_message();
  lv_obj_clean(stage_hint);
  ui_key_hint(stage_hint, mode == MODE_FILE ? "Back" : "OK", "Pause");
  hint_until = ui_clock_ms() + HINT_MS;
  lv_obj_remove_flag(stage_hint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(stage, LV_OBJ_FLAG_HIDDEN);
  paused = 0;
  finished = 0;
  hold_end(&paddle_hold);
  frame_due_ms = lv_tick_get() + FRAME_MS;
  frame_refresh_known = 0;
  if (!frame_timer) frame_timer = lv_timer_create(frame, FRAME_MS, NULL);
}

static void hide_stage(void) {
  keep_best();
  const struct game_players one = {1, {game_difficulty(), game_difficulty()}};
  game_players_set(&one);
  ui_still_there_game_closed();
  ui_game_load_drop();
  hide_pause_options();
  play_art_waiting = 0;
  quiet_engine();
  stop_board_child();
  close_intro();
  forget_tile();
  if (mode == MODE_BUILT_IN) stop_music();
  if (frame_timer) lv_timer_delete(frame_timer);
  frame_timer = NULL;
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(stage, LV_OBJ_FLAG_HIDDEN);
  clear_board();
  forget_titles();
  mode = MODE_NONE;
  paused = 0;
}

static void start_built_in(enum built_in game) {
  if (game_gate && !game_gate(game_tunes[game])) return;
  enter_built_in(game);
  wanted_players.count = 1;
  intro_open = 1;
  if (!ui_settings_game_tip_seen((int)game)) {
    show_tip();
    return;
  }
  open_intro(game);
}

static void enter_built_in(enum built_in game) {
  ui_end_waiting_tv();
  if (mode != MODE_NONE) quit_game();
  mode = MODE_BUILT_IN;
  playing = game;
  if (handlers.game_sounds) handlers.game_sounds(game_tunes[game]);
  paused = 0;
  finished = 0;
  ui_settings_play_game((int)game);
}

static void open_intro(enum built_in game) {
  if (!handlers.load_art) {
    begin_built_in(game);
    return;
  }
  ui_games_note_stage("ASKED");
  if (load_art(game)) {
    open_plain_cover();
    return;
  }
  cover_state = COVER_WAITS;
  cover_asked_at = lv_tick_get();
  game_prepared = 0;
  ui_game_load_show(&(struct ui_game_load){cover_settled, prepare_game, note_chips, reveal_cover,
    CHIPS_AFTER_MS});
}

static int cover_settled(void) {
  if (cover_state == COVER_WAITS && lv_tick_elaps(cover_asked_at) >= COVER_WAIT_MS) {
    cover_state = COVER_PLAIN;
  }
  return cover_state != COVER_WAITS;
}

static void reveal_cover(void) {
  if (cover_state == COVER_READY) show_art_cover();
  else open_plain_cover();
}

static void show_art_cover(void) {
  cover_state = COVER_NONE;
  if (!game_prepared) ui_prepare_for_game();
  if (ui_game_intro_open((int)playing, &cover_art)) {
    open_plain_cover();
    return;
  }
  ui_games_note_stage("COVER");
  start_music();
}

static void prepare_game(void) {
  note_black();
  ui_prepare_for_game();
  game_prepared = 1;
}

static void note_black(void) {
  ui_games_note_stage("BLACK");
}

static void note_chips(void) {
  ui_games_note_stage("CHIPS");
}

static void open_plain_cover(void) {
  cover_state = COVER_NONE;
  if (handlers.drop_art) handlers.drop_art(UI_GAME_ART_COVER);
  ui_prepare_for_game();
  ui_game_intro_open_plain(built_in_icons[playing], built_in_names[playing]);
  ui_games_note_stage("COVER");
  start_music();
}

static int handle_intro_key(enum ui_key key) {
  if (ui_game_tip_showing()) return handle_tip_key(key);
  if (ui_game_options_showing()) {
    if (ui_game_options_handle_key(key)) close_options();
    else play_chosen_music();
    return 1;
  }
  if (ui_game_players_showing()) {
    answer_players(key);
    return 1;
  }
  if (cover_state != COVER_NONE) {
    if (key == UI_KEY_BACK || key == UI_KEY_MENU || key == UI_KEY_EXIT) quit_game();
    return 1;
  }
  if (key == UI_KEY_YELLOW) {
    open_options();
    return 1;
  }
  if (key == UI_KEY_BLUE) {
    show_tip_again();
    return 1;
  }
  if (key == UI_KEY_OK && !ui_game_intro_try_ok()) return 1;
  if (key == UI_KEY_OK) {
    ui_play_menu_sound("select");
    if (two_players_offered()) ask_players();
    else begin_built_in(playing);
  } else if (key == UI_KEY_BACK || key == UI_KEY_MENU || key == UI_KEY_EXIT) {
    ui_play_menu_sound("back");
    quit_game();
  } else if (key == UI_KEY_TEXT) {
    toggle_music();
  }
  return 1;
}

static int two_players_offered(void) {
  return offers_two_players[playing] && board_handlers.start_board &&
    (!board_ready || board_ready(game_tunes[playing]));
}

static void ask_players(void) {
  struct ui_game_players_card card = {.title = built_in_names[playing],
    .chosen = playing_choices().players,
    .free_play_offered = playing != GAME_GOLF && ui_settings_free_play_allowed()};
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    card.colours[player] = player_colour(player + 1);
  }
  ui_game_players_show(&card);
}

static void answer_players(enum ui_key key) {
  const enum ui_players_answer answer = ui_game_players_handle_key(key, press_player);
  if (answer == UI_PLAYERS_WAIT) return;
  ui_play_menu_sound(answer == UI_PLAYERS_START ? "select" : "back");
  if (answer == UI_PLAYERS_START) {
    start_with_players();
    return;
  }
  ui_game_players_hide();
  ui_game_intro_hold_ok();
}

static void start_with_players(void) {
  struct ui_game_choices choices = playing_choices();
  choices.players = ui_game_players_chosen();
  ui_settings_save_game_choices((int)playing, &choices);
  wanted_players = playing_choices().players;
  begin_built_in(playing);
}

static int for_two(void) {
  return mode == MODE_BUILT_IN && game_players().count == GAME_PLAYERS_MOST;
}

static uint32_t player_colour(int player) {
  return player_colours[playing][player - 1];
}

static void show_tip(void) {
  ui_prepare_for_game();
  ui_settings_note_game_tip_seen((int)playing);
  tip_over_intro = 0;
  struct ui_game_thumbs thumbs;
  load_game_thumbs(&thumbs);
  ui_game_tip_show(&thumbs, playing_choices().simple || !thumbs.detailed.pixels);
}

static void show_tip_again(void) {
  tip_over_intro = 1;
  struct ui_game_thumbs thumbs;
  load_game_thumbs(&thumbs);
  ui_game_tip_show(&thumbs, playing_choices().simple || !thumbs.detailed.pixels);
}

static void load_game_thumbs(struct ui_game_thumbs *thumbs) {
  memset(thumbs, 0, sizeof *thumbs);
  if (load_thumbs) load_thumbs((int)playing, thumbs);
}

static int handle_tip_key(enum ui_key key) {
  if (!ui_game_tip_takes_keys()) {
    ui_game_tip_hold_keys();
    return 1;
  }
  const int leaves = key == UI_KEY_BACK || key == UI_KEY_MENU || key == UI_KEY_EXIT;
  if (key != UI_KEY_OK && !leaves) return 1;
  ui_game_tip_hide();
  ui_play_menu_sound(leaves ? "back" : "select");
  if (tip_over_intro) ui_game_intro_hold_ok();
  else if (leaves) quit_game();
  else open_intro(playing);
  return 1;
}

static void open_options(void) {
  struct ui_game_thumbs thumbs;
  load_game_thumbs(&thumbs);
  const struct ui_game_choices choices = playing_choices();
  ui_play_menu_sound("select");
  const int free_play_offered = playing != GAME_GOLF && ui_settings_free_play_allowed();
  ui_game_options_show(built_in_names[playing], &choices, &thumbs, free_play_offered);
}

static void close_options(void) {
  const struct ui_game_choices before = playing_choices();
  const struct ui_game_choices after = ui_game_options_chosen();
  ui_game_options_hide();
  ui_play_menu_sound("back");
  ui_settings_save_game_choices((int)playing, &after);
  ui_game_intro_hold_ok();
  if (after.simple != before.simple) {
    start_built_in(playing);
    return;
  }
}

static struct ui_game_choices playing_choices(void) {
  return ui_settings_game_choices((int)playing);
}

static struct ui_game_art_request art_request(enum built_in game) {
  return (struct ui_game_art_request){(int)game, SCREEN_WIDTH, SCREEN_HEIGHT,
    tile_percents[game], 0};
}

static int load_art(enum built_in game) {
  const struct ui_game_art_request request = art_request(game);
  const int failed = handlers.load_art(&request);
  const int stand_loads = game == GAME_TENNIS && board_handlers.load_backdrop;
  if (!failed && stand_loads) request_tennis_stand(TENNIS_COURT_OF(1));
  return failed;
}

static void close_intro(void) {
  if (!intro_open) return;
  intro_open = 0;
  cover_state = COVER_NONE;
  ui_game_tip_hide();
  ui_game_options_hide();
  ui_game_players_hide();
  ui_game_intro_hide();
  if (handlers.drop_art) handlers.drop_art(UI_GAME_ART_COVER);
}

static void build_hud_scrims(void) {
  for (int i = 0; i < 2; i++) {
    lv_obj_t *scrim = lv_obj_create(stage);
    lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, SCREEN_WIDTH, i ? HUD_SCRIM_LOW : HUD_SCRIM_HIGH);
    lv_obj_align(scrim, i ? LV_ALIGN_BOTTOM_MID : LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(scrim, lv_color_hex(COLOUR_BG), 0);
    lv_obj_set_style_bg_grad_color(scrim, lv_color_hex(COLOUR_BG), 0);
    lv_obj_set_style_bg_grad_dir(scrim, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_opa(scrim, i ? LV_OPA_TRANSP : HUD_SCRIM_OPA, 0);
    lv_obj_set_style_bg_grad_opa(scrim, i ? HUD_SCRIM_OPA : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_COVER, 0);
    lv_obj_add_flag(scrim, LV_OBJ_FLAG_HIDDEN);
    hud_scrims[i] = scrim;
  }
}

static void show_tile(void) {
  const lv_image_dsc_t *backdrop = tennis_stand_wanted() ? &tennis_stand : &tile_image;
  if (!backdrop->data) return;
  lv_obj_set_style_bg_image_src(stage, backdrop, 0);
  for (int i = 0; i < 2; i++) lv_obj_remove_flag(hud_scrims[i], LV_OBJ_FLAG_HIDDEN);
  show_bezel();
}

static void show_bezel(void) {
  if (!bezel_image.data || !board_in_child || playing != GAME_BRICKS) return;
  lv_obj_set_style_bg_image_src(stage, &bezel_image, 0);
  lv_obj_add_flag(board_rim, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < 2; i++) lv_obj_remove_flag(hud_scrims[i], LV_OBJ_FLAG_HIDDEN);
}

static void forget_bezel(void) {
  if (!bezel_image.data) return;
  lv_obj_set_style_bg_image_src(stage, NULL, 0);
  lv_image_cache_drop(&bezel_image);
  memset(&bezel_image, 0, sizeof bezel_image);
}

static void forget_tile(void) {
  forget_tennis_stand();
  tennis_painted = 0;
  tennis_backdrop_court = 0;
  forget_hud_marks();
  forget_runner_art();
  forget_bezel();
  forget_golf_field();
  for (int i = 0; i < 2; i++) lv_obj_add_flag(hud_scrims[i], LV_OBJ_FLAG_HIDDEN);
  if (tile_image.data) {
    lv_obj_set_style_bg_image_src(stage, NULL, 0);
    lv_image_cache_drop(&tile_image);
    memset(&tile_image, 0, sizeof tile_image);
  }
  if (handlers.drop_art) handlers.drop_art(UI_GAME_ART_TILE);
}

static void begin_built_in(enum built_in game) {
  const enum game_difficulty level = playing_choices().difficulty;
  const struct game_players one = {1, {level, level}};
  game_players_set(wanted_players.count == GAME_PLAYERS_MOST ? &wanted_players : &one);
  close_intro();
  ui_prepare_for_game();
  mode = MODE_BUILT_IN;
  playing = game;
  show_stage(built_in_names[game]);
  show_tile();
  lv_obj_remove_flag(board, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_opa(stage, LV_OPA_COVER, 0);
  clear_board();
  ending_ms = 0;
  stage_won = 0;
  best_kept = 0;
  start_music();
  if (game == GAME_SNAKE && !start_board_child()) build_snake();
  if (game == GAME_TENNIS && !start_board_child()) build_tennis();
  if (game == GAME_BRICKS && !start_board_child()) build_bricks();
  if (game == GAME_RUNNER && !start_board_child()) build_runner();
  if (game == GAME_GOLF && !start_board_child()) {
    if (for_two()) {
      refuse_two_players();
      return;
    }
    build_golf();
  }
  if (game == GAME_RACER && !start_board_child()) build_racer();
  show_play_hints();
  update_score();
  load_cover_at = lv_tick_get();
  ui_games_note_stage("START");
  if (!play_load_done()) {
    ui_game_load_show(&(struct ui_game_load){play_load_done, NULL, note_chips, begin_loaded_play, 0});
  }
}

static void refuse_two_players(void) {
  quit_game();
  ui_show_refusal("The game for two players didn't start");
}

static int play_load_done(void) {
  return (!board_in_child || board_load_done()) && play_art_settled();
}

static int play_art_settled(void) {
  return !play_art_waiting || lv_tick_elaps(load_cover_at) >= STAND_WAIT_LIMIT_MS;
}

static int board_load_done(void) {
  return board_frame_ready && tennis_stand_settled() && !ui_help_showing();
}

static void begin_loaded_play(void) {
  ui_games_note_stage("PLAY");
  restart_hints();
  if (ui_page_over_game()) pause_under_page();
}

static void pause_under_page(void) {
  open_sheet();
  lv_obj_move_to_index(tint, lv_obj_get_index(stage) + 1);
}

static void restart_hints(void) {
  hint_until = ui_clock_ms() + HINT_MS;
  lv_obj_remove_flag(stage_hint, LV_OBJ_FLAG_HIDDEN);
}

static int tennis_stand_settled(void) {
  if (!tennis_stand_wanted() || tennis_stand.data) return 1;
  return lv_tick_elaps(load_cover_at) >= STAND_WAIT_LIMIT_MS;
}

static int handle_load_key(enum ui_key key) {
  if (key != UI_KEY_BACK && key != UI_KEY_MENU && key != UI_KEY_EXIT) return 1;
  ui_play_menu_sound("back");
  quit_game();
  return 1;
}

static void show_play_hints(void) {
  const enum built_in game = playing;
  const char *arrows = game == GAME_SNAKE ? "Arrows" : game == GAME_TENNIS ? "Up, Down"
    : "Left, Right";
  lv_obj_clean(stage_hint);
  if (playing == GAME_RUNNER) {
    ui_key_hint(stage_hint, "OK, Up", "Jump");
    ui_key_hint(stage_hint, "Back", "Pause");
  } else if (playing == GAME_RACER) {
    ui_key_hint(stage_hint, arrows, "Steer");
    ui_key_hint(stage_hint, "OK", "Faster");
    ui_key_hint(stage_hint, "Down", "Slower");
    ui_key_hint(stage_hint, "Back", "Pause");
  } else {
    const char *move = game == GAME_GOLF ? "Aim" : "Move";
    ui_key_hint(stage_hint, arrows, move);
    ui_key_hint(stage_hint, "OK", game == GAME_GOLF ? "Hit" : game == GAME_TENNIS ? "Swing"
      : "Pause");
    if (ok_is_action[game]) ui_key_hint(stage_hint, "Back", "Pause");
  }
  ui_key_hint(stage_hint, "Text", "Music");
}

static void win_stage(void) {
  stage_won = 1;
  play_sound("win");
  const int score = playing == GAME_TENNIS ? tennis.run_points : bricks.score;
  end_after(LAST_BALL_END_MS, 1, score);
}

static void next_stage(void) {
  ui_end_waiting_tv();
  stage_won = 0;
  finished = 0;
  hold_end(&paddle_hold);
  ending_ms = 0;
  hide_message();
  if (playing == GAME_TENNIS) tennis_next_match(&tennis);
  if (tennis_in_child()) {
    drop_board_still();
    if (board_handlers.next_stage_board) board_handlers.next_stage_board();
  }
  if (playing == GAME_BRICKS) {
    bricks_next_round(&bricks);
    wall_settled = 0;
    wall_shown_age = -1;
  }
  show_play_hints();
  hint_until = ui_clock_ms() + HINT_MS;
  update_score();
  start_music();
  play_sound("serve");
  if (playing == GAME_TENNIS && !board_in_child) draw_tennis(0);
  if (playing == GAME_BRICKS && board_in_child) next_stage_in_child();
  else if (playing == GAME_BRICKS) draw_bricks(0);
}

static void start_file(int index) { launch_file(&files[index]); }
static void launch_file(const struct ui_game_file *file) {
  if (game_gate && !game_gate(file->path)) return;
  ui_end_waiting_tv();
  if (mode != MODE_NONE) quit_game();
  close_intro();
  forget_tile();
  forget_titles();
  mode = MODE_FILE;
  file_page=file_flags=file_pending=file_confirm=file_slot=0;
  cheat_init(file);
  playing_file = *file;
  file_place = UI_GAME_PLACE_UNKNOWN;
  show_stage(file->name);
  lv_obj_add_flag(stage_title, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(board, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(board_rim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_color(stage, lv_color_hex(0x000000), 0);
  if (!file_ready) {
    play_waiting_file();
    return;
  }
  ui_games_note_stage("ASKED");
  file_asked = 0;
  ui_game_load_show(&(struct ui_game_load){file_load_done, play_waiting_file, note_chips,
    begin_loaded_file, CHIPS_AFTER_MS});
}

static void play_waiting_file(void) {
  if (file_ready) note_black();
  ui_prepare_for_game();
  file_asked = 1;
  file_asked_at = lv_tick_get();
  if (handlers.play_file) handlers.play_file(&playing_file);
}

static int file_load_done(void) {
  return file_asked && (file_ready() || lv_tick_elaps(file_asked_at) >= FILE_WAIT_MS);
}

static void begin_loaded_file(void) {
  ui_games_note_stage("PLAY");
  restart_hints();
  if (ui_page_over_game()) pause_under_page();
}

static void open_sheet(void) {
  file_page=file_confirm=0;
  hold_end(&paddle_hold);
  racer_release_shift_keys(&racer);
  golf_turn_end(&golf_turn);
  paused = 1;
  keep_best();
  pause_music(1);
  quiet_engine();
  choice = CHOICE_RESUME;
  lv_label_set_text(sheet_title, lv_label_get_text(stage_title));
  set_sheet_detail();
  render_sheet();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(tint);
  lv_obj_center(sheet);
  if (mode == MODE_FILE && handlers.pause_file) handlers.pause_file(1);
  if (board_in_child) {
    hold_board_still();
    board_handlers.pause_board(1);
  }
}

static void close_sheet(void) {
  ui_end_waiting_tv();
  paused = 0;
  pause_music(0);
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  if (mode == MODE_FILE && handlers.pause_file) handlers.pause_file(0);
  if (board_in_child && !finished) board_handlers.pause_board(0);
}

static void render_sheet(void) {
  if (file_page && mode==MODE_FILE) file_draw();
  else for(int j=0;j<CHOICE_COUNT;j++) lv_label_set_text(choice_labels[j],choice_names[j]);
  for (int i = 0; i < CHOICE_COUNT; i++) {
    if (choice_shown(i)) lv_obj_remove_flag(choice_boxes[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(choice_boxes[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < CHOICE_COUNT; i++) {
    const int focused = i == choice;
    lv_obj_set_style_bg_opa(choice_boxes[i], focused ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(choice_labels[i],
      lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1), 0);
  }
}

static void choose(void) {
  if (choice == CHOICE_RESUME) close_sheet();
  else if (choice == CHOICE_RESTART) restart_game();
  else if (choice == CHOICE_OPTIONS && mode==MODE_FILE) {file_page=1; choice=0;}
  else if (choice == CHOICE_OPTIONS) open_pause_options();
  else if (mode == MODE_BUILT_IN && game_difficulty_free_play()) end_free_play();
  else quit_game();
}

static void end_free_play(void) {
  paused = 0;
  hide_message();
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  stop_music();
  stage_won = 0;
  ending_ms = 0;
  ending_won = 0;
  best_before = 0;
  best_beaten = 0;
  finish();
}

static int choice_shown(int index) {
  if(mode==MODE_FILE && file_page==4)return index<3;
  if(index==CHOICE_DATABASE)return mode==MODE_FILE && file_page==3 && !editing && match_game;
  if (mode==MODE_FILE && file_page==3)
    return editing ? index<3 : index>=3;
  if (index==CHOICE_CHEATS) return mode==MODE_FILE && file_page==1 && cheat_sink && cheat_kind;
  return index != CHOICE_OPTIONS || mode == MODE_BUILT_IN || (mode==MODE_FILE && file_send);
}

static void open_pause_options(void) {
  struct ui_game_thumbs thumbs;
  load_game_thumbs(&thumbs);
  struct ui_game_choices running = playing_choices();
  if (!for_two()) running.difficulty = game_difficulty();
  const int free_play_offered = playing != GAME_GOLF && ui_settings_free_play_allowed();
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  ui_game_options_show_in_game(built_in_names[playing], &running, &thumbs, free_play_offered);
  if (for_two()) ui_game_options_leave_out_difficulty();
  pause_options_open = 1;
}

static int handle_pause_options_key(enum ui_key key) {
  if (key == UI_KEY_EXIT) {
    quit_game();
    return 1;
  }
  if (ui_game_options_handle_key(key)) close_pause_options(key);
  return 1;
}

static void close_pause_options(enum ui_key key) {
  const struct ui_game_choices before = playing_choices();
  const struct ui_game_choices after = ui_game_options_chosen();
  const int restarts = ui_game_options_needs_restart();
  hide_pause_options();
  ui_play_menu_sound(key == UI_KEY_OK ? "select" : "back");
  if (restarts && key != UI_KEY_OK) {
    show_sheet_again();
    return;
  }
  ui_settings_save_game_choices((int)playing, &after);
  if (restarts) {
    restart_with_choices();
    return;
  }
  apply_pause_choices(&before, &after);
  show_sheet_again();
}

static void apply_pause_choices(const struct ui_game_choices *before,
  const struct ui_game_choices *after) {
  if (after->music && !before->music) start_music();
  if (!after->music && before->music) stop_music();
  if (after->voice != before->voice && handlers.game_sounds) {
    handlers.game_sounds(game_tunes[playing]);
  }
}

static void hide_pause_options(void) {
  if (!pause_options_open) return;
  pause_options_open = 0;
  ui_game_options_hide();
}

static void show_sheet_again(void) {
  render_sheet();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(tint);
}

static void restart_with_choices(void) {
  enter_built_in(playing);
  intro_open = 1;
  const int art_coming = handlers.load_art && !load_art(playing);
  play_art_waiting = art_coming ? 1u << UI_GAME_ART_TILE | 1u << UI_GAME_ART_SPRITES : 0;
  begin_built_in(playing);
}

static int next_choice(int step) {
  int next = ui_step_row(choice, CHOICE_COUNT, step);
  while (next != choice && !choice_shown(next)) next = ui_step_row(next, CHOICE_COUNT, step);
  return next;
}

static void toggle_music(void) {
  set_music(!playing_choices().music);
}

static void play_chosen_music(void) {
  const int music = ui_game_options_chosen().music;
  if (music != playing_choices().music) set_music(music);
}

static void set_music(int music) {
  struct ui_game_choices choices = playing_choices();
  choices.music = music;
  ui_settings_save_game_choices((int)playing, &choices);
  if (music) start_music();
  else stop_music();
}

static void show_music_state(void) {
  lv_obj_clean(stage_hint);
  const char *state = playing_choices().music ? "Music on" : "Music off";
  ui_text(stage_hint, ui_fonts.meta, COLOUR_TEXT_1, state);
  hint_until = ui_clock_ms() + MUSIC_NOTE_MS;
  lv_obj_remove_flag(stage_hint, LV_OBJ_FLAG_HIDDEN);
}

static void start_music(void) {
  if (mode != MODE_BUILT_IN || finished || !handlers.music || !playing_choices().music) return;
  handlers.music(game_tunes[playing]);
  if (paused) pause_music(1);
}

static void stop_music(void) {
  if (handlers.music) handlers.music(NULL);
}

static void sound_racer_engine(void) {
  if (intro_open) {
    quiet_engine();
    return;
  }
  const struct racer_engine engine = racer_engine_sound(&racer);
  send_engine_sound((struct ui_engine_sound){engine.rev, engine.load, engine.squeal});
}

static void quiet_engine(void) {
  send_engine_sound((struct ui_engine_sound){0});
}

static void send_engine_sound(struct ui_engine_sound sound) {
  if (!handlers.engine_sound || (sound.rev <= 0 && engine_sent.rev <= 0)) return;
  const uint32_t now = lv_tick_get();
  if (!engine_sound_moved(&sound) && now - engine_sent_ms < ENGINE_RESEND_MS) return;
  handlers.engine_sound(&sound);
  engine_sent = sound;
  engine_sent_ms = now;
}

static int engine_sound_moved(const struct ui_engine_sound *sound) {
  return fabsf(sound->rev - engine_sent.rev) >= ENGINE_REV_STEP ||
    fabsf(sound->load - engine_sent.load) >= ENGINE_SHARE_STEP ||
    fabsf(sound->squeal - engine_sent.squeal) >= ENGINE_SHARE_STEP;
}

static void pause_music(int paused_now) {
  if (mode == MODE_BUILT_IN && handlers.pause_music) handlers.pause_music(paused_now);
}

static void quit_game(void) {
  const enum mode was = mode;
  quiet_engine();
  hide_stage();
  lv_obj_set_style_bg_color(stage, lv_color_hex(COLOUR_BG), 0);
  if (panel) render();
  if (was == MODE_FILE && handlers.quit_file) handlers.quit_file();
  if (was == MODE_BUILT_IN && handlers.game_sounds) handlers.game_sounds(NULL);
}

static void restart_game(void) {
  ui_end_waiting_tv();
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  if (mode == MODE_FILE) {
    paused = 0;
    if (handlers.restart_file) handlers.restart_file();
    return;
  }
  stop_music();
  quiet_engine();
  start_built_in(playing);
}

static void frame(lv_timer_t *timer) {
  const uint32_t now = lv_tick_get();
  const int frames = frames_due(now);
  lv_timer_set_period(timer, frame_due_ms - now);
  if (ui_clock_ms() >= hint_until) lv_obj_add_flag(stage_hint, LV_OBJ_FLAG_HIDDEN);
  fade_ok_hint();
  if (!frames || mode != MODE_BUILT_IN || paused) return;
  if (!board_in_child && ui_game_load_showing()) return;
  if (finished) ui_game_over_advance(frames * FRAME_MS);
  else advance(frames * FRAME_MS);
  lv_timer_ready(lv_display_get_refr_timer(lv_display_get_default()));
}

static int frames_due(uint32_t now) {
  uint32_t refresh;
  if (game_refresh && game_refresh(&refresh)) return refreshes_due(refresh, now);
  frame_refresh_known = 0;
  if ((int32_t)(now - frame_due_ms) < 0) return 0;
  const uint32_t frames = (now - frame_due_ms) / FRAME_MS + 1;
  frame_due_ms += frames * FRAME_MS;
  return frames > CATCH_UP_FRAMES ? CATCH_UP_FRAMES : (int)frames;
}

static int refreshes_due(uint32_t refresh, uint32_t now) {
  const uint32_t refreshes = frame_refresh_known ? refresh - frame_refresh : 0;
  frame_refresh = refresh;
  frame_refresh_known = 1;
  frame_due_ms = now;
  return refreshes > CATCH_UP_FRAMES ? CATCH_UP_FRAMES : (int)refreshes;
}

static void advance(int elapsed_ms) {
  if (board_in_child) advance_board_child(elapsed_ms);
  else advance_on_lvgl(elapsed_ms);
  if (playing == GAME_SNAKE) advance_snake_fence(elapsed_ms);
  advance_roll(&score_rolls[0], elapsed_ms);
  advance_roll(&score_rolls[1], elapsed_ms);
  advance_life_pop(elapsed_ms);
  advance_ending(elapsed_ms);
}

static void advance_on_lvgl(int elapsed_ms) {
  if (playing == GAME_SNAKE) advance_snake(elapsed_ms);
  if (playing == GAME_TENNIS && !board_in_child) {
    tennis_run(&tennis, hold_run_ms(&paddle_hold, elapsed_ms));
    tennis_sound(tennis_advance(&tennis, elapsed_ms));
    draw_tennis(elapsed_ms);
  }
  if (playing == GAME_BRICKS) {
    bricks_run(&bricks, hold_run_ms(&paddle_hold, elapsed_ms));
    bricks_sound(bricks_advance(&bricks, elapsed_ms));
    draw_bricks(elapsed_ms);
  }
  if (playing == GAME_GOLF && !board_in_child) {
    golf_turn_advance(&golf_turn, &golf, elapsed_ms);
    golf_sound(golf_advance(&golf, elapsed_ms));
    draw_golf(elapsed_ms);
  }
  if (playing == GAME_RUNNER) {
    runner_sound(runner_advance(&runner, elapsed_ms));
    count_runner_score(elapsed_ms);
    draw_runner(elapsed_ms);
    advance_shield_leave(elapsed_ms);
  }
  if (playing == GAME_RACER) {
    racer_sound(racer_advance(&racer, elapsed_ms));
    sound_racer_engine();
    if (racer.distance != score_rolls[0].value) update_score();
    ui_racer_draw(&racer, elapsed_ms);
  }
}

static void end_after(int beat_ms, int won, int score) {
  stop_music();
  ending_ms = beat_ms;
  if (for_two()) {
    ending_won = 0;
    best_before = 0;
    best_beaten = 0;
    return;
  }
  ending_won = won;
  if (!best_kept) best_before = level_bests[current_level()][playing];
  best_kept = 0;
  best_beaten = !game_difficulty_free_play() && beats(score, best_before);
  if (!best_beaten) return;
  level_bests[current_level()][playing] = score;
  save_level_best(best_names[playing], score);
}

static void keep_best(void) {
  if (mode != MODE_BUILT_IN || intro_open || game_difficulty_free_play() || for_two()) return;
  const int score = score_so_far();
  const int best = level_bests[current_level()][playing];
  if (score && beats(score, best)) {
    if (!best_kept) best_before = best;
    best_kept = 1;
    level_bests[current_level()][playing] = score;
    save_level_best(best_names[playing], score);
  }
  if (playing == GAME_RUNNER) keep_runner_distance();
  if (playing == GAME_GOLF) save_golf_stars();
}

static int score_so_far(void) {
  if (playing == GAME_SNAKE) return snake.foods_eaten ? snake.foods_eaten + 1 : 0;
  if (playing == GAME_TENNIS) return tennis.run_points;
  if (playing == GAME_BRICKS) return bricks.score;
  if (playing == GAME_RUNNER) return runner.score;
  if (playing == GAME_RACER) return racer.distance;
  return golf_round_done(&golf) ? golf_strokes_between(&golf, 0, GOLF_HOLES) : 0;
}

static void keep_runner_distance(void) {
  if (runner.metres <= runner_bests[current_level()]) return;
  runner_bests[current_level()] = runner.metres;
  save_level_best(RUNNER_DISTANCE_NAME, runner.metres);
}

static void advance_ending(int elapsed_ms) {
  if (!ending_ms) return;
  if (playing == GAME_SNAKE) advance_snake_burst(elapsed_ms);
  if (count_down(&ending_ms, elapsed_ms)) return;
  if (playing == GAME_SNAKE) end_snake_burst();
  finish();
}

static void finish(void) {
  quiet_engine();
  if (board_in_child) {
    hold_board_still();
    board_handlers.pause_board(1);
  }
  finished = 1;
  if (!stage_won) {
    show_game_over();
    return;
  }
  show_stage_card();
  replay_at = ui_clock_ms() + REPLAY_GUARD_MS;
  hint_until = 0;
  lv_obj_add_flag(stage_hint, LV_OBJ_FLAG_HIDDEN);
}

static void show_stage_card(void) {
  char title[TEXT_LIMIT];
  char detail[TEXT_LIMIT];
  if (playing == GAME_TENNIS) {
    const int match = tennis.match + 1;
    snprintf(title, sizeof title, "Match %d", match);
    if (tennis_match_balls(match) > tennis.ball_count) {
      snprintf(detail, sizeof detail, "%d balls", tennis_match_balls(match));
    } else {
      snprintf(detail, sizeof detail, "%d balls, faster", tennis_match_balls(match));
    }
  } else {
    const int round = bricks.round + 1;
    snprintf(title, sizeof title, "Round %d", round);
    snprintf(detail, sizeof detail, "%d balls · points ×%d%s", bricks_round_balls(round), round,
      round >= BRICKS_HARD_GOLD_ROUND ? " · gold chips take 3 hits" : "");
  }
  show_message(title);
  lv_label_set_text(message_detail, detail);
  lv_obj_remove_flag(message_detail, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clean(card_hints);
  ui_key_hint(card_hints, "OK", stage_card_action());
  ui_key_hint(card_hints, "Back", "Options");
  lv_obj_remove_flag(card_hints, LV_OBJ_FLAG_HIDDEN);
  wait_with_ok_hint(card_hints);
  lv_obj_update_layout(message);
  lv_obj_align_to(message, board, LV_ALIGN_CENTER, 0, 0);
}

static const char *stage_card_action(void) {
  return playing == GAME_TENNIS ? "Next match" : "Next round";
}

static void hide_message(void) {
  lv_obj_add_flag(message, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clean(card_hints);
}

static void wait_with_ok_hint(lv_obj_t *hint) {
  ok_hint = hint;
  ok_hint_shown_at = ui_clock_ms();
  lv_obj_set_style_opa(hint, LV_OPA_TRANSP, 0);
}

static void forget_ok_hint(lv_event_t *event) {
  if (lv_event_get_target(event) == ok_hint) ok_hint = NULL;
}

static void fade_ok_hint(void) {
  if (!ok_hint) return;
  const int64_t age = ui_clock_ms() - ok_hint_shown_at - OK_HINT_DELAY_MS;
  const int64_t shown = age < 0 ? 0 : age > OK_HINT_FADE_MS ? OK_HINT_FADE_MS : age;
  const lv_opa_t opa = (lv_opa_t)(LV_OPA_COVER * shown / OK_HINT_FADE_MS);
  if (lv_obj_get_style_opa(ok_hint, 0) != opa) lv_obj_set_style_opa(ok_hint, opa, 0);
  if (opa == LV_OPA_COVER) ok_hint = NULL;
}

static void play_sound(const char *event) {
  if (handlers.sound) handlers.sound(event);
}

static void play_cue(const char *name) {
  if (handlers.cue) handlers.cue(name, 0);
}

static int play_big_cue(const char *name) {
  return handlers.cue ? handlers.cue(name, 1) : 0;
}

static void cue_golf_event(enum golf_event event) {
  if (event == GOLF_HOLED) golf_voice_called = cue_golf_holed();
  if (event == GOLF_SPLASH) play_cue("c-ooh");
  if (event == GOLF_COIN) play_cue("v-great-shot");
}

static int cue_golf_holed(void) {
  if (!golf.course || golf.hole < 0 || golf.hole >= GOLF_HOLES) return 0;
  const int strokes = golf.strokes[golf.hole];
  const int under_par = golf_par_now() - strokes;
  int called = 0;
  if (strokes == 1) called = play_big_cue("v-hole-in-one");
  else if (under_par >= 2) called = play_big_cue("v-great-shot");
  else if (under_par == 1) called = play_big_cue("v-birdie");
  else if (under_par == 0) called = play_big_cue("v-par");
  play_cue(under_par > 0 ? "c-applause" : "c-clap");
  return called;
}

static void cue_tennis_event(enum tennis_event event) {
  if (event == TENNIS_SERVE && !tennis.scores[TENNIS_PLAYER] && !tennis.scores[TENNIS_COMPUTER]) {
    tennis_match_point_called = 0;
  }
  if (event == TENNIS_HIT || event == TENNIS_SMASH) tennis_hits_in_point++;
  if (event == TENNIS_SMASH && tennis.last_hit == TENNIS_PLAYER) tennis_smash_in_point = 1;
  if (event == TENNIS_POINT) cue_tennis_point();
  if (event == TENNIS_WON && tennis.winner == TENNIS_PLAYER) {
    play_big_cue("v-game");
    play_cue("c-applause");
  }
}

static void cue_tennis_point(void) {
  const int won = tennis.last_point == TENNIS_PLAYER;
  const int long_rally = tennis_hits_in_point >= TENNIS_LONG_RALLY_HITS;
  const int great = won && (tennis_smash_in_point || long_rally);
  tennis_hits_in_point = 0;
  tennis_smash_in_point = 0;
  if (won) play_cue("c-cheer");
  if (tennis_match_point_now()) play_big_cue("v-match-point");
  else if (great) play_cue("v-what-a-shot");
  else if (!won) play_cue("v-out");
}

static int tennis_match_point_now(void) {
  const int player = tennis.scores[TENNIS_PLAYER];
  const int computer = tennis.scores[TENNIS_COMPUTER];
  const int leader = player > computer ? player : computer;
  if (game_difficulty_free_play() || tennis_match_point_called) return 0;
  if (leader != TENNIS_WINNING_SCORE - 1) return 0;
  tennis_match_point_called = 1;
  return 1;
}

static void cue_bricks_event(enum bricks_event event) {
  if (event == BRICKS_HIT || event == BRICKS_SERVE) bricks_breaks_since_paddle = 0;
  if (event == BRICKS_BREAK && ++bricks_breaks_since_paddle == BRICKS_NICE_BREAKS) {
    play_cue("v-nice");
  }
  if (event == BRICKS_LOST_BALL) {
    play_cue("c-ooh");
    if (bricks.lives == 1) play_big_cue("v-last-ball");
  }
  if (event == BRICKS_CLEARED) {
    play_big_cue("v-round-clear");
    play_cue("c-cheer");
  }
}

static void cue_racer_events(unsigned events) {
  if (events & RACER_STAGE) {
    play_big_cue("v-stage-clear");
    play_cue("c-roar");
  }
  if (events & RACER_SHIELD_TAKEN) play_cue("v-shield");
  if (events & RACER_LIFE_TAKEN) play_cue("v-extra-life");
}

static void cue_snake_ate(unsigned extras) {
  const int level = snake_level(&snake);
  if (extras & SNAKE_FENCE_OFF) play_cue("v-fence-down");
  else if (level % SNAKE_LEVEL_UP_EVERY == 0) play_cue("v-level-up");
  if (level % SNAKE_HISS_EVERY == 0) play_cue("c-hiss");
}

static void cue_runner_events(unsigned events) {
  if (events & RUNNER_BEST_PASSED) {
    play_big_cue("v-new-best");
    play_cue("c-cheer");
  } else if (events & RUNNER_ZONE) {
    play_cue("v-you-did-it");
  }
  if ((events & RUNNER_LIFE_LOST) && !(events & RUNNER_GAME_OVER)) play_cue("v-come-on");
}

static void show_message(const char *text) {
  lv_label_set_text(lv_obj_get_child(message, 0), text);
  lv_obj_add_flag(message_detail, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(card_hints, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(message, LV_OBJ_FLAG_HIDDEN);
  lv_obj_update_layout(message);
  lv_obj_align_to(message, board, LV_ALIGN_CENTER, 0, 0);
}

static void update_score(void) {
  update_game_score();
  place_stage_pill();
  show_level_row();
}

static void update_game_score(void) {
  if (playing == GAME_GOLF) {
    show_golf_header();
    return;
  }
  render_stage_pill();
  if (playing == GAME_TENNIS) {
    roll_to(&score_rolls[0], tennis.scores[TENNIS_PLAYER]);
    roll_to(&score_rolls[1], tennis.scores[TENNIS_COMPUTER]);
    lv_label_set_text(stage_score, "");
    lv_label_set_text(score_dash, "–");
    show_life_balls(TENNIS_SMASHES_PER_POINT);
    show_smashes_left();
    const int dash_right = anchor_roll(&score_rolls[1], SCREEN_PAD);
    anchor_roll(&score_rolls[0], anchor_label(score_dash, dash_right));
    return;
  }
  if (playing == GAME_RACER) {
    show_racer_score();
    return;
  }
  if (playing == GAME_RUNNER) {
    show_runner_score();
    show_lives(runner_life_slots(), runner.lives);
    show_shield_marks();
    return;
  }
  const int snake_level = snake.foods_eaten + 1;
  roll_to(&score_rolls[0], playing == GAME_SNAKE ? snake_level : bricks.score);
  lv_label_set_text(stage_score, playing == GAME_SNAKE ? "Level:" : "Score:");
  anchor_label(stage_score, anchor_roll(&score_rolls[0], SCREEN_PAD));
  if (playing == GAME_BRICKS && game_difficulty_free_play()) show_lives(0, 0);
  else if (playing == GAME_BRICKS) show_life_balls(bricks_start_lives());
  if (playing == GAME_SNAKE) {
    show_lives(snake_life_slots(), snake.lives);
    show_bumper_marks();
  }
}

static void build_level_row(void) {
  level_pill = ui_game_pill(stage);
  level_pill_label = ui_text(level_pill, ui_fonts.meta, COLOUR_TEXT_1, "");
  level_best = ui_text(stage, ui_fonts.meta, COLOUR_TEXT_2, "");
  lv_obj_add_flag(level_best, LV_OBJ_FLAG_HIDDEN);
}

static void build_stage_pill(void) {
  stage_pill = ui_game_pill(stage);
  stage_pill_label = ui_text(stage_pill, ui_fonts.meta, COLOUR_TEXT_2, "");
  lv_obj_set_style_margin_right(stage_pill_label, ui_px(4), 0);
  for (int i = 0; i < PILL_CHIPS; i++) {
    stage_pill_chips[i] = chip(stage_pill, COLOUR_BRAND_YELLOW, ui_px(3));
    lv_obj_set_size(stage_pill_chips[i], PILL_CHIP, PILL_CHIP);
  }
  stage_pill_extra = ui_text(stage_pill, ui_fonts.meta, COLOUR_TEXT_1, "");
}

static void show_player_pills(void) {
  const struct game_players players = game_players();
  const uint32_t *colours = player_colours[playing];
  const int player = ui_game_player_to_play();
  const int centre = lv_obj_get_x(board) + lv_obj_get_width(board) / 2;
  ui_game_player_pills_show(&players, colours, SCREEN_PAD, hud_row_middle());
  ui_game_player_pills_show_turn(player, player ? player_colour(player) : 0, centre,
    hud_row_middle());
}

static void show_level_row(void) {
  const int shown = mode == MODE_BUILT_IN && !lv_obj_has_flag(stage_title, LV_OBJ_FLAG_HIDDEN);
  if (shown && for_two()) show_player_pills();
  else ui_game_player_pills_hide();
  if (!shown || for_two()) {
    lv_obj_add_flag(level_pill, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(level_best, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_label_set_text(level_pill_label, difficulty_names[current_level()]);
  lv_obj_remove_flag(level_pill, LV_OBJ_FLAG_HIDDEN);
  lv_obj_update_layout(level_pill);
  const int middle = hud_row_middle();
  lv_obj_set_pos(level_pill, SCREEN_PAD, middle - lv_obj_get_height(level_pill) / 2);
  char best[TEXT_LIMIT];
  if (!describe_level_best(best, sizeof best)) {
    lv_obj_add_flag(level_best, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_label_set_text(level_best, best);
  lv_obj_remove_flag(level_best, LV_OBJ_FLAG_HIDDEN);
  lv_obj_update_layout(level_best);
  const int left = SCREEN_PAD + lv_obj_get_width(level_pill) + LEVEL_BEST_GAP;
  lv_obj_set_pos(level_best, left, middle - lv_obj_get_height(level_best) / 2);
}

static int describe_level_best(char *out, size_t size) {
  const int best = level_bests[current_level()][playing];
  if (game_difficulty_free_play() || !best) return 0;
  if (playing == GAME_GOLF) {
    snprintf(out, size, "Best round: %d", best);
    return 1;
  }
  char value[TEXT_LIMIT];
  format_level_best(best, value, sizeof value);
  snprintf(out, size, "Best: %s", value);
  return 1;
}

static void format_level_best(int value, char *text, size_t size) {
  if (playing == GAME_SNAKE) format_level(value, text, size);
  else if (playing == GAME_TENNIS) format_points(value, text, size);
  else if (playing == GAME_RACER) format_metres(value, text, size);
  else format_grouped(value, text, size);
}

static int hud_row_middle(void) {
  return SCORE_Y + lv_font_get_line_height(ui_fonts.title) + LIFE_ROW_GAP + LIFE_BALL / 2;
}

static void place_stage_pill(void) {
  if (lv_obj_has_flag(stage_pill, LV_OBJ_FLAG_HIDDEN)) return;
  lv_obj_update_layout(stage);
  const int width = lv_obj_get_width(stage_pill);
  const int top = hud_row_middle() - lv_obj_get_height(stage_pill) / 2;
  const int centre = lv_obj_get_x(board) + lv_obj_get_width(board) / 2;
  lv_obj_set_pos(stage_pill, centre - width / 2, top);
}

static void render_stage_pill(void) {
  char extra[TEXT_LIMIT];
  if (playing == GAME_TENNIS && tennis.match > 1) {
    snprintf(extra, sizeof extra, "Match: %d", tennis.match);
    show_stage_pill(extra, tennis.ball_count, COLOUR_BRAND_YELLOW, "");
  } else if (playing == GAME_BRICKS && bricks.round > 1) {
    char label[TEXT_LIMIT];
    snprintf(label, sizeof label, "Round: %d", bricks.round);
    snprintf(extra, sizeof extra, "×%d", bricks.round);
    show_stage_pill(label, bricks.ball_count, COLOUR_PRIMARY, extra);
  } else if (playing == GAME_RUNNER && runner.zone > 1) {
    char label[TEXT_LIMIT];
    snprintf(label, sizeof label, "Zone: %d", runner.zone);
    snprintf(extra, sizeof extra, "×%d", runner.zone);
    show_stage_pill(label, 0, COLOUR_PRIMARY, extra);
  } else if (playing == GAME_SNAKE && snake_rivals_due(snake.foods_eaten)) {
    show_stage_pill("Rival snakes", snake_rivals_due(snake.foods_eaten), COLOUR_BRAND_BLUE, "");
  } else {
    lv_obj_add_flag(stage_pill, LV_OBJ_FLAG_HIDDEN);
  }
}

static void show_stage_pill(const char *label, int chips, uint32_t colour, const char *extra) {
  lv_label_set_text(stage_pill_label, label);
  for (int i = 0; i < PILL_CHIPS; i++) {
    dress_pill_chip(stage_pill_chips[i], colour);
    if (i < chips) lv_obj_remove_flag(stage_pill_chips[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(stage_pill_chips[i], LV_OBJ_FLAG_HIDDEN);
  }
  lv_label_set_text(stage_pill_extra, extra);
  if (*extra) lv_obj_remove_flag(stage_pill_extra, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(stage_pill_extra, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(stage_pill, LV_OBJ_FLAG_HIDDEN);
}

static void dress_pill_chip(lv_obj_t *chip_object, uint32_t colour) {
  const lv_image_dsc_t *art = ui_game_mark(UI_MARK_CHIP);
  lv_obj_set_style_bg_image_src(chip_object, art, 0);
  lv_obj_set_style_bg_opa(chip_object, art ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(chip_object, lv_color_hex(colour), 0);
  if (art) lv_obj_set_size(chip_object, (int)art->header.w, (int)art->header.h);
  else lv_obj_set_size(chip_object, PILL_CHIP, PILL_CHIP);
}

static void build_score_header(void) {
  for (int i = 0; i < 2; i++) {
    for (int j = 0; j < 2; j++) {
      score_rolls[i].labels[j] = ui_text(stage, ui_fonts.title, COLOUR_TEXT_1, "");
    }
  }
  score_dash = ui_text(stage, ui_fonts.title, COLOUR_TEXT_1, "");
  runner_units = ui_text(stage, ui_fonts.title, COLOUR_TEXT_1, "");
  runner_millions = ui_text(stage, ui_fonts.title, COLOUR_TEXT_1, "");
  for (int j = 0; j < 2; j++) {
    runner_thousands.labels[j] = ui_text(stage, ui_fonts.title, COLOUR_TEXT_1, "");
  }
  for (int i = 0; i < LIFE_SLOTS; i++) {
    life_balls[i] = chip(stage, COLOUR_TEXT_1, LV_RADIUS_CIRCLE);
  }
  unlimited_mark = chip(stage, COLOUR_TEXT_1, 0);
  lv_obj_set_style_bg_opa(unlimited_mark, LV_OPA_TRANSP, 0);
  build_bumper_marks();
  for (int i = 0; i < RUNNER_MOST_SHIELDS; i++) {
    shield_marks[i] = chip(stage, RUNNER_SHIELD_COLOUR, ui_px(3));
    lv_obj_set_style_bg_opa(shield_marks[i], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(shield_marks[i], lv_color_hex(RUNNER_SHIELD_COLOUR), 0);
    lv_obj_set_style_border_width(shield_marks[i], SHIELD_MARK_BORDER, 0);
  }
  life_pop = ui_card(stage, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(life_pop, lv_color_hex(COLOUR_PRIMARY), 0);
  lv_obj_set_style_pad_hor(life_pop, ui_px(10), 0);
  lv_obj_set_style_pad_ver(life_pop, ui_px(2), 0);
  ui_text(life_pop, ui_fonts.meta, COLOUR_ON_PRIMARY, "+1");
  build_stage_pill();
  build_level_row();
  ui_game_player_pills_build(stage);
  reset_score_header();
}

static void reset_score_header(void) {
  for (int i = 0; i < 2; i++) {
    score_rolls[i].value = -1;
    score_rolls[i].roll_ms = 0;
    for (int j = 0; j < 2; j++) lv_obj_add_flag(score_rolls[i].labels[j], LV_OBJ_FLAG_HIDDEN);
  }
  lv_label_set_text(score_dash, "");
  lv_obj_add_flag(runner_units, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(runner_millions, LV_OBJ_FLAG_HIDDEN);
  runner_thousands.value = -1;
  runner_thousands.roll_ms = 0;
  for (int j = 0; j < 2; j++) lv_obj_add_flag(runner_thousands.labels[j], LV_OBJ_FLAG_HIDDEN);
  runner_shown_score = 0;
  runner_shown_millions = 0;
  runner_count_ms = 0;
  runner_million_ms = 0;
  for (int i = 0; i < LIFE_SLOTS; i++) {
    life_lit[i] = 1;
    lv_obj_set_style_bg_color(life_balls[i], lv_color_hex(COLOUR_TEXT_1), 0);
    lv_obj_add_flag(life_balls[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < RUNNER_MOST_SHIELDS; i++) lv_obj_add_flag(shield_marks[i], LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(unlimited_mark, LV_OBJ_FLAG_HIDDEN);
  idle_crashes = 0;
  hide_bumper_marks();
  hide_fence_hud();
  shield_leave_ms = 0;
  lv_obj_add_flag(stage_pill, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(level_pill, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(level_best, LV_OBJ_FLAG_HIDDEN);
  ui_game_player_pills_hide();
  life_pop_ms = 0;
  lv_obj_add_flag(life_pop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(golf_meta, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(golf_power_box, LV_OBJ_FLAG_HIDDEN);
}

static int anchor_label(lv_obj_t *label, int right) {
  lv_obj_update_layout(label);
  lv_obj_align(label, LV_ALIGN_TOP_RIGHT, -right, SCORE_Y);
  return right + lv_obj_get_width(label) + HEADER_GAP;
}

static void roll_to(struct rolling_number *roll, int value) {
  char text[SCORE_TEXT];
  group_digits(value, text, sizeof text);
  roll_text(roll, value, text);
}

static void roll_text(struct rolling_number *roll, int value, const char *text) {
  if (value == roll->value) return;
  if (roll->value >= 0) {
    roll->current = 1 - roll->current;
    roll->roll_ms = ROLL_MS;
  }
  roll->value = value;
  lv_label_set_text(roll->labels[roll->current], text);
}

static int anchor_roll(struct rolling_number *roll, int right) {
  roll->right = right;
  draw_roll(roll);
  lv_obj_t *shown = roll->labels[roll->current];
  lv_obj_update_layout(shown);
  return right + lv_obj_get_width(shown) + HEADER_GAP;
}

static void advance_roll(struct rolling_number *roll, int elapsed_ms) {
  if (!roll->roll_ms) return;
  count_down(&roll->roll_ms, elapsed_ms);
  draw_roll(roll);
}

static void draw_roll(const struct rolling_number *roll) {
  const float t = roll->roll_ms ? ease_out(progress(ROLL_MS - roll->roll_ms, ROLL_MS)) : 1.0f;
  const float rise = (float)lv_font_get_line_height(ui_fonts.title) * ROLL_RISE;
  lv_obj_t *incoming = roll->labels[roll->current];
  lv_obj_t *outgoing = roll->labels[1 - roll->current];
  place_roll_label(incoming, roll->right, (int)lroundf(rise * (1.0f - t)), t);
  if (t < 1.0f) place_roll_label(outgoing, roll->right, -(int)lroundf(rise * t), 1.0f - t);
  else lv_obj_add_flag(outgoing, LV_OBJ_FLAG_HIDDEN);
}

static void place_roll_label(lv_obj_t *label, int right, int rise, float shown) {
  lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
  lv_obj_align(label, LV_ALIGN_TOP_RIGHT, -right, SCORE_Y + rise);
  lv_obj_set_style_text_opa(label, (lv_opa_t)lroundf(LV_OPA_COVER * shown), 0);
}

static void show_life_balls(int slots) {
  const int top = SCORE_Y + lv_font_get_line_height(ui_fonts.title) + LIFE_ROW_GAP;
  for (int i = 0; i < LIFE_SLOTS; i++) {
    if (i >= slots) {
      lv_obj_add_flag(life_balls[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    const int from_right = slots - 1 - i;
    const int x = SCREEN_WIDTH - SCREEN_PAD - LIFE_BALL - from_right * (LIFE_BALL + LIFE_GAP);
    place_life_ball(i, x, top);
    lv_obj_remove_flag(life_balls[i], LV_OBJ_FLAG_HIDDEN);
    paint_life_ball(i, life_lit[i]);
  }
}

static void show_lives(int slots, int lit) {
  if (game_difficulty_free_play()) {
    show_life_balls(0);
    show_unlimited_mark();
    return;
  }
  show_life_balls(slots);
  light_lives(slots, lit);
}

static void show_unlimited_mark(void) {
  const lv_image_dsc_t *image = ui_game_mark_unlimited(LIFE_BALL);
  if (!game_difficulty_free_play() || !image) {
    lv_obj_add_flag(unlimited_mark, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const int width = (int)image->header.w;
  const int height = (int)image->header.h;
  const int top = SCORE_Y + lv_font_get_line_height(ui_fonts.title) + LIFE_ROW_GAP;
  lv_obj_set_style_bg_image_src(unlimited_mark, image, 0);
  place(unlimited_mark, unlimited_mark_left(), top + (LIFE_BALL - height) / 2, width, height);
  lv_obj_remove_flag(unlimited_mark, LV_OBJ_FLAG_HIDDEN);
}

static int unlimited_mark_left(void) {
  const lv_image_dsc_t *image = ui_game_mark_unlimited(LIFE_BALL);
  const int width = (int)image->header.w;
  const int overhang = ((int)image->header.h - LIFE_BALL) / 2;
  return SCREEN_WIDTH - SCREEN_PAD - width + overhang;
}

static int unlimited_slots(void) {
  const lv_image_dsc_t *image = ui_game_mark_unlimited(LIFE_BALL);
  if (!image) return 1;
  const int overhang = ((int)image->header.h - LIFE_BALL) / 2;
  const int reach = (int)image->header.w - overhang + LIFE_GAP;
  const int slot = LIFE_BALL + LIFE_GAP;
  return (reach + slot - 1) / slot;
}

static void note_idle_crash(void) {
  if (!game_difficulty_free_play() || ++idle_crashes < FREE_PLAY_IDLE_CRASHES) return;
  idle_crashes = 0;
  open_sheet();
}

static void place_life_ball(int index, int x, int top) {
  const lv_image_dsc_t *art = ui_game_mark(UI_MARK_LIFE);
  lv_obj_set_style_bg_opa(life_balls[index], art ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
  if (!art) {
    lv_obj_set_style_bg_image_src(life_balls[index], NULL, 0);
    place(life_balls[index], x, top, LIFE_BALL, LIFE_BALL);
    return;
  }
  const int width = (int)art->header.w;
  const int height = (int)art->header.h;
  place(life_balls[index], x + (LIFE_BALL - width) / 2, top + (LIFE_BALL - height) / 2, width,
    height);
}

static void paint_life_ball(int index, int lit) {
  const lv_image_dsc_t *art = ui_game_mark(lit ? UI_MARK_LIFE : UI_MARK_LIFE_LOST);
  if (art) {
    lv_obj_set_style_bg_image_src(life_balls[index], art, 0);
    return;
  }
  const uint32_t colour = lit ? lit_life_colour() : USED_LIFE_COLOUR;
  lv_obj_set_style_bg_color(life_balls[index], lv_color_hex(colour), 0);
}

static int lives_slots(int start, int lives) {
  const int held = lives > start ? lives : start;
  return held < LIFE_SLOTS ? held : LIFE_SLOTS;
}

static void show_smashes_left(void) {
  light_lives(TENNIS_SMASHES_PER_POINT, tennis_smashes_left(&tennis));
}

static uint32_t lit_life_colour(void) {
  return playing == GAME_TENNIS ? COLOUR_BRAND_ORANGE : COLOUR_TEXT_1;
}

static int shield_mark_x(int index) {
  const int lives_left = SCREEN_WIDTH - SCREEN_PAD - runner_life_slots() * (LIFE_BALL + LIFE_GAP) +
    LIFE_GAP;
  return lives_left - SHIELD_MARK_GAP - LIFE_BALL - index * (LIFE_BALL + LIFE_GAP);
}

static void show_shield_marks(void) {
  for (int i = 0; i < RUNNER_MOST_SHIELDS; i++) {
    if (shield_leave_ms && i == shield_leaving) continue;
    if (i >= runner.shields) {
      lv_obj_add_flag(shield_marks[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_set_style_opa(shield_marks[i], LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(shield_marks[i], lv_color_hex(RUNNER_SHIELD_COLOUR), 0);
    place_shield_mark(i);
    lv_obj_remove_flag(shield_marks[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static int shield_mark_top(void) {
  return SCORE_Y + lv_font_get_line_height(ui_fonts.title) + LIFE_ROW_GAP;
}

static void place_shield_mark(int index) {
  lv_obj_t *mark = shield_marks[index];
  const lv_image_dsc_t *art = ui_game_mark(UI_MARK_SHIELD);
  lv_obj_set_style_bg_image_src(mark, art, 0);
  lv_obj_set_style_border_width(mark, art ? 0 : SHIELD_MARK_BORDER, 0);
  if (!art) {
    place(mark, shield_mark_x(index), shield_mark_top(), LIFE_BALL, LIFE_BALL);
    return;
  }
  const int width = (int)art->header.w;
  const int height = (int)art->header.h;
  place(mark, shield_mark_x(index) + (LIFE_BALL - width) / 2,
    shield_mark_top() + (LIFE_BALL - height) / 2, width, height);
}

static void plain_shield_marks(void) {
  for (int i = 0; i < RUNNER_MOST_SHIELDS; i++) {
    lv_obj_set_style_bg_image_src(shield_marks[i], NULL, 0);
    lv_obj_set_style_border_width(shield_marks[i], SHIELD_MARK_BORDER, 0);
  }
}

static void keep_hud_marks(const struct ui_game_cover *sprites) {
  plain_hud_marks();
  ui_game_marks_keep((int)playing, sprites);
  hud_marks_kept = 1;
  dress_golf_power();
  if (!intro_open) update_score();
}

static void plain_hud_marks(void) {
  plain_shield_marks();
  for (int i = 0; i < LIFE_SLOTS; i++) lv_obj_set_style_bg_image_src(life_balls[i], NULL, 0);
  for (int i = 0; i < PILL_CHIPS; i++) lv_obj_set_style_bg_image_src(stage_pill_chips[i], NULL, 0);
  plain_golf_power();
}

static void forget_hud_marks(void) {
  plain_hud_marks();
  ui_game_marks_forget();
  hud_marks_kept = 0;
  dress_golf_power();
}

static void break_shield_mark(void) {
  if (ui_game_mark(UI_MARK_SHIELD)) {
    show_shield_marks();
    return;
  }
  shield_leaving = runner.shields;
  shield_leave_ms = SHIELD_LEAVE_MS;
  lv_obj_remove_flag(shield_marks[shield_leaving], LV_OBJ_FLAG_HIDDEN);
}

static void drop_child_sprites(void) {
  if (!runner_child_sprites || !hud_marks_kept) return;
  runner_child_sprites = 0;
  if (handlers.drop_art) handlers.drop_art(UI_GAME_ART_SPRITES);
}

static void advance_shield_leave(int elapsed_ms) {
  if (!shield_leave_ms) return;
  lv_obj_t *mark = shield_marks[shield_leaving];
  if (!count_down(&shield_leave_ms, elapsed_ms)) {
    lv_obj_add_flag(mark, LV_OBJ_FLAG_HIDDEN);
    show_shield_marks();
    return;
  }
  const int blink = (SHIELD_LEAVE_MS - shield_leave_ms) / SHIELD_BLINK_MS;
  const uint32_t colour = blink % 2 ? USED_LIFE_COLOUR : RUNNER_SHIELD_COLOUR;
  lv_obj_set_style_border_color(mark, lv_color_hex(colour), 0);
}

static void light_lives(int slots, int lit) {
  for (int i = 0; i < slots; i++) {
    const int wanted = i >= slots - lit;
    if (wanted == life_lit[i]) continue;
    life_lit[i] = wanted;
    paint_life_ball(i, wanted);
  }
}

static void pop_life(void) {
  life_pop_ms = LIFE_POP_MS;
  lv_obj_remove_flag(life_pop, LV_OBJ_FLAG_HIDDEN);
  advance_life_pop(0);
}

static void advance_life_pop(int elapsed_ms) {
  if (!life_pop_ms) return;
  if (!count_down(&life_pop_ms, elapsed_ms)) {
    lv_obj_add_flag(life_pop, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const int age = LIFE_POP_MS - life_pop_ms;
  const float rise = ease_back(progress(age, LIFE_POP_IN_MS));
  const int top = SCORE_Y + lv_font_get_line_height(ui_fonts.title) + LIFE_ROW_GAP;
  const int slots = life_slots();
  const int lives_left = SCREEN_WIDTH - SCREEN_PAD - slots * (LIFE_BALL + LIFE_GAP);
  lv_obj_update_layout(life_pop);
  const int x = lives_left - lv_obj_get_width(life_pop);
  const int y = top + LIFE_BALL / 2 - lv_obj_get_height(life_pop) / 2 +
    (int)lroundf((float)LIFE_POP_RISE * (1.0f - rise));
  lv_obj_set_pos(life_pop, x, y);
}

static void clear_board(void) {
  lv_obj_clean(board);
  lv_obj_set_style_bg_color(board, lv_color_hex(COLOUR_SURFACE_1), 0);
  if (game_over) lv_obj_delete(game_over);
  game_over = NULL;
  ui_game_over_forget();
  memset(snake_cells, 0, sizeof snake_cells);
  snake_bumper = NULL;
  memset(snake_pieces, 0, sizeof snake_pieces);
  memset(rival_cells, 0, sizeof rival_cells);
  memset(rival_entries, 0, sizeof rival_entries);
  memset(bonus_chips, 0, sizeof bonus_chips);
  memset(tennis_balls, 0, sizeof tennis_balls);
  memset(tennis_trails, 0, sizeof tennis_trails);
  memset(tennis_shadows, 0, sizeof tennis_shadows);
  memset(tennis_bounce_marks, 0, sizeof tennis_bounce_marks);
  memset(bricks_balls, 0, sizeof bricks_balls);
  reset_score_header();
  memset(brick_chips, 0, sizeof brick_chips);
  memset(shown_brick_colours, 0, sizeof shown_brick_colours);
  memset(brick_break_pieces, 0, sizeof brick_break_pieces);
  memset(brick_break_ms, 0, sizeof brick_break_ms);
  next_brick_break = 0;
  memset(recoil_ms, 0, sizeof recoil_ms);
  smash_glow_ms = 0;
  squash_ms = 0;
  snake_shown = 0;
  snake_bursting = 0;
  forget_golf_objects();
  memset(runner_far, 0, sizeof runner_far);
  memset(runner_ground, 0, sizeof runner_ground);
  memset(runner_stacks, 0, sizeof runner_stacks);
  memset(runner_bars, 0, sizeof runner_bars);
  memset(runner_pickups, 0, sizeof runner_pickups);
  runner_body = NULL;
  memset(runner_platforms, 0, sizeof runner_platforms);
  memset(runner_ropes, 0, sizeof runner_ropes);
  memset(runner_rope_knots, 0, sizeof runner_rope_knots);
  memset(runner_burst, 0, sizeof runner_burst);
  runner_burst_ms = 0;
  runner_lives_lost = 0;
  runner_blink_ms = 0;
  memset(runner_springs, 0, sizeof runner_springs);
  memset(runner_spring_bases, 0, sizeof runner_spring_bases);
  memset(runner_pops, 0, sizeof runner_pops);
  memset(runner_dust, 0, sizeof runner_dust);
  runner_flag_pole = NULL;
  memset(runner_flag_parts, 0, sizeof runner_flag_parts);
  runner_post = NULL;
  runner_post_cap = NULL;
  runner_beam_glow = NULL;
  runner_beam_core = NULL;
  memset(runner_flyer_bodies, 0, sizeof runner_flyer_bodies);
  memset(runner_flyer_caps, 0, sizeof runner_flyer_caps);
  memset(runner_rings, 0, sizeof runner_rings);
  memset(runner_ring_chips, 0, sizeof runner_ring_chips);
  memset(runner_ring_joins, 0, sizeof runner_ring_joins);
  ui_racer_forget();
}

static lv_obj_t *chip(lv_obj_t *parent, uint32_t colour, int radius) {
  lv_obj_t *object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(object, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(object, radius, 0);
  return object;
}

static void place(lv_obj_t *object, int x, int y, int width, int height) {
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, width, height);
}

static void place_scaled(lv_obj_t *object, int x, int y, int width, int height, float scale) {
  place_stretched(object, (struct box){x, y, width, height}, scale, scale);
}

static void place_stretched(lv_obj_t *object, struct box cell, float across, float down) {
  const int scaled_width = (int)lroundf((float)cell.width * across);
  const int scaled_height = (int)lroundf((float)cell.height * down);
  const int x = cell.x + (cell.width - scaled_width) / 2;
  const int y = cell.y + (cell.height - scaled_height) / 2;
  place(object, x, y, scaled_width, scaled_height);
}

static float progress(int elapsed_ms, int duration_ms) {
  if (elapsed_ms <= 0) return 0.0f;
  return elapsed_ms >= duration_ms ? 1.0f : (float)elapsed_ms / (float)duration_ms;
}

static float ease_back(float t) {
  const float u = t - 1.0f;
  return 1.0f + (BACK_OVERSHOOT + 1.0f) * u * u * u + BACK_OVERSHOOT * u * u;
}

static float ease_out(float t) {
  const float left = 1.0f - t;
  return 1.0f - left * left * left;
}

static float ease_spring(float t) {
  if (t >= 1.0f) return 1.0f;
  return 1.0f - expf(-SPRING_DAMPING * t) * cosf(FULL_TURN * SPRING_TURNS * t);
}

static int count_down(int *timer, int elapsed_ms) {
  *timer = *timer > elapsed_ms ? *timer - elapsed_ms : 0;
  return *timer;
}

static int field_px(float units) {
  const float field_scale = ui_px(1000) / 1000.0f * FIELD_SCALE_NUMERATOR / FIELD_SCALE_DENOMINATOR;
  return (int)lroundf(units * field_scale);
}

static int board_width(void) {
  return playing == GAME_SNAKE ? CELL * SNAKE_COLUMNS : field_px(TENNIS_WIDTH);
}

static int board_height(void) {
  return playing == GAME_SNAKE ? CELL * SNAKE_ROWS : field_px(TENNIS_HEIGHT);
}

static void size_board(void) {
  lv_obj_set_size(board, board_width(), board_height());
  edge_board();
  lv_obj_set_pos(board, (SCREEN_WIDTH - board_width()) / 2, BOARD_TOP);
}

static void edge_board(void) {
  const int reach = FIELD_BAND_WIDTH;
  lv_obj_set_size(board_rim, board_width() + 2 * reach, board_height() + 2 * reach);
  lv_obj_set_pos(board_rim, (SCREEN_WIDTH - board_width()) / 2 - reach, BOARD_TOP - reach);
  lv_obj_remove_flag(board_rim, LV_OBJ_FLAG_HIDDEN);
}

static void forget_titles(void) {
  ui_game_modal_forget_titles();
  if (handlers.drop_art) handlers.drop_art(UI_GAME_ART_TITLES);
}

static void build_snake(void) {
  size_board();
  snake_start(&snake, snake_seed ? snake_seed : lv_tick_get() | 1);
  build_snake_cells();
  snake_lost_ms = 0;
  snake_gems_start(&snake_gems, &snake);
  snake_food = chip(board, snake_gem_colours[snake_gems.food_gem], LV_RADIUS_CIRCLE);
  lv_obj_set_style_border_color(snake_food, lv_color_hex(SNAKE_GEM_RING_COLOUR), 0);
  style_snake_food();
  build_rivals();
  build_snake_pieces();
  build_snake_gem_chips();
  build_snake_swallow();
  build_snake_bumper();
  style_snake_head();
  snake_food_age_ms = 0;
  snake_settled = 0;
  spring_snake();
  play_sound("serve");
}

static void advance_snake(int elapsed_ms) {
  snake_food_age_ms += elapsed_ms;
  snake_gem_burst_age(&snake_gem_burst, elapsed_ms);

  snake_pass_time(&snake, elapsed_ms);
  advance_snake_respawn(elapsed_ms);
  age_snake_chomps(elapsed_ms);
  while (!snake.over && snake_step_due(&snake)) step_snake();
  while (!snake.over && snake_rival_step_due(&snake)) step_snake_rivals();
  follow_staged_snake_gems();
  spring_snake();
  chomp_snake();
  draw_rivals(elapsed_ms);
  move_snake_gem_chips();
  show_snake_bumper();
}

static void follow_staged_snake_gems(void) {
  const int food_gem = snake_gems.food_gem;
  const enum snake_food food_kind = snake_gems.food_kind;
  snake_gems_follow(&snake_gems, &snake, 0);
  if (snake_gems.food_gem != food_gem || snake_gems.food_kind != food_kind) style_snake_food();
}

static void step_snake(void) {
  const int length_before = snake.length;
  snake_gems_follow(&snake_gems, &snake, 0);
  const struct snake_cell food = snake.food;
  const int food_gem = snake_gems.food_gem;
  const int food_kind = snake.food_kind;
  const enum snake_event event = snake_step(&snake);
  follow_snake_gems(event);
  start_snake_chomps(event, food, food_gem, food_kind);
  rival_sound(snake.extras);
  snake_bumper_events(snake.extras);
  snake_fence_events(snake.extras);
  if (event == SNAKE_LIFE_LOST) {
    lose_snake_life();
    return;
  }
  if (event == SNAKE_CRASHED || event == SNAKE_FILLED) {
    end_snake(event == SNAKE_FILLED);
    return;
  }
  if (snake.extras & SNAKE_BUMPED) return;
  lv_obj_t *head_cell = NULL;
  if (snake.length > length_before) {
    head_cell = chip(board, COLOUR_PRIMARY, ui_px(SNAKE_CHIP_RADIUS_PX));
    snake_shown++;
  } else {
    const int tail_slot = (snake_ring_head + length_before - 1) % SNAKE_CELLS;
    head_cell = snake_cells[tail_slot];
    snake_cells[tail_slot] = NULL;
  }
  lv_obj_t *old_head = snake_cells[snake_ring_head];
  if (old_head) lv_obj_set_style_bg_color(old_head, lv_color_hex(COLOUR_PRIMARY), 0);
  snake_ring_head = (snake_ring_head + SNAKE_CELLS - 1) % SNAKE_CELLS;
  snake_cells[snake_ring_head] = head_cell;
  place_snake_cell(head_cell, snake.body[0]);
  style_snake_head();
  if (event == SNAKE_ATE || (snake.extras & SNAKE_RIVAL_ATE)) {
    const int life_gained = (snake.extras & SNAKE_LIFE_GAINED) != 0;
    if (event == SNAKE_ATE) play_sound(life_gained ? "snake-life" : "eat");
    if (event == SNAKE_ATE) cue_snake_ate(snake.extras);
    style_snake_food();
    snake_food_age_ms = 0;
    place_snake_scaled(snake_food, snake.food, 0.0f);
    update_score();
    if (life_gained) pop_life();
  }
}

static void step_snake_rivals(void) {
  snake_gems_follow(&snake_gems, &snake, 0);
  const struct snake_cell food = snake.food;
  const int food_gem = snake_gems.food_gem;
  const int food_kind = snake.food_kind;
  snake_rival_step(&snake);
  follow_snake_gems(SNAKE_MOVED);
  start_snake_chomps(SNAKE_MOVED, food, food_gem, food_kind);
  rival_sound(snake.extras);
  if (!(snake.extras & SNAKE_RIVAL_ATE)) return;
  style_snake_food();
  snake_food_age_ms = 0;
  place_snake_scaled(snake_food, snake.food, 0.0f);
  update_score();
}

static void follow_snake_gems(enum snake_event event) {
  const int food_eaten = event == SNAKE_ATE || (snake.extras & SNAKE_RIVAL_ATE);
  if (snake.extras & SNAKE_BONUS_EATEN) {
    const int gem = snake_gems_pellet(&snake_gems, snake.body[0]);
    if (gem >= 0) burst_snake_gem(snake.body[0], SNAKE_BONUS_SCALE, gem);
  }
  snake_gems_follow(&snake_gems, &snake, food_eaten);
}

static void burst_snake_gem(struct snake_cell cell, float scale, int gem) {
  const int inset = ui_px(SNAKE_CHIP_INSET_PX);
  const int width = CELL - 2 * inset;
  const int scaled = (int)lroundf((float)width * scale);
  const int offset = inset + (width - scaled) / 2;
  snake_gem_burst_launch(&snake_gem_burst, (struct snake_gem_launch){cell.x * CELL + offset,
    cell.y * CELL + offset, scaled, (int)lroundf((float)ui_px(SNAKE_PIECE_INSET_PX) * scale),
    (float)ui_px(1000) / 1000.0f, gem});
}

static void style_snake_food(void) {
  const int ringed = snake.food_kind == SNAKE_FOOD_ORANGE;
  lv_obj_set_style_bg_color(snake_food, lv_color_hex(snake_gem_colours[snake_gems.food_gem]), 0);
  lv_obj_set_style_border_width(snake_food, ringed ? ui_px(SNAKE_GEM_RING_PX) : 0, 0);
}

static void build_snake_gem_chips(void) {
  snake_gem_burst_start(&snake_gem_burst);
  for (int i = 0; i < SNAKE_GEM_PIECES; i++) {
    snake_gem_chips[i] = chip(board, snake_gem_colours[0], ui_px(SNAKE_PIECE_RADIUS_PX));
    lv_obj_add_flag(snake_gem_chips[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void move_snake_gem_chips(void) {
  for (int i = 0; i < SNAKE_GEM_PIECES; i++) {
    const struct snake_gem_piece *piece = &snake_gem_burst.pieces[i];
    lv_obj_t *object = snake_gem_chips[i];
    if (!piece->live) {
      if (!lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    const struct snake_gem_pose pose = snake_gem_piece_pose(piece);
    lv_obj_set_style_bg_color(object, lv_color_hex(snake_gem_colours[piece->gem]), 0);
    lv_obj_set_style_bg_opa(object, (lv_opa_t)lroundf(LV_OPA_COVER * pose.opacity), 0);
    place(object, pose.x, pose.y, pose.size, pose.size);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  }
}

static void end_snake(int filled) {
  update_score();
  if (filled) play_sound("win");
  else play_snake_death();
  end_after(filled ? LAST_BALL_END_MS : start_snake_burst() + SNAKE_BURST_HOLD_MS, filled,
    snake.foods_eaten + 1);
}

static void build_snake_cells(void) {
  snake_ring_head = 0;
  for (int i = 0; i < snake.length; i++) {
    lv_obj_t *cell = chip(board, COLOUR_PRIMARY, ui_px(SNAKE_CHIP_RADIUS_PX));
    place_snake_cell(cell, snake.body[i]);
    snake_cells[i] = cell;
  }
  snake_shown = snake.length;
}

static void clear_snake_cells(void) {
  for (int i = 0; i < SNAKE_CELLS; i++) {
    if (snake_cells[i]) lv_obj_delete(snake_cells[i]);
    snake_cells[i] = NULL;
  }
}

static void lose_snake_life(void) {
  snake_lost_ms = SNAKE_RESPAWN_MS;
  play_snake_death();
  start_snake_burst();
  update_score();
}

static void play_snake_death(void) {
  if (!snake_zap_death) play_sound("snake-die");
}

static void advance_snake_respawn(int elapsed_ms) {
  if (!snake_lost_ms) return;
  advance_snake_burst(elapsed_ms);
  if (count_down(&snake_lost_ms, elapsed_ms)) return;
  end_snake_burst();
  revive_snake();
  play_sound("respawn");
}

static void count_snake_respawn(int elapsed_ms) {
  if (snake_lost_ms && !count_down(&snake_lost_ms, elapsed_ms)) play_sound("respawn");
}

static void revive_snake(void) {
  clear_snake_cells();
  build_snake_cells();
  style_snake_head();
  snake_settled = 0;
}

static int snake_life_slots(void) {
  if (game_difficulty_free_play()) return unlimited_slots();
  return lives_slots(snake_start_lives(), snake.lives);
}

static void build_bumper_marks(void) {
  make_bumper_image(&plain_bumper_images[0], &plain_bumper_pixels[0], LIFE_BALL, LIFE_BALL,
    SNAKE_BUMPER_USED_COLOUR);
  make_bumper_image(&plain_bumper_images[1], &plain_bumper_pixels[1], LIFE_BALL, LIFE_BALL,
    SNAKE_BUMPER_COLOUR);
  for (int i = 0; i < SNAKE_MOST_BUMPERS; i++) {
    bumper_marks[i] = chip(stage, COLOUR_TEXT_1, 0);
    lv_obj_set_style_bg_opa(bumper_marks[i], LV_OPA_TRANSP, 0);
    lv_obj_add_flag(bumper_marks[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void make_bumper_image(lv_image_dsc_t *image, uint32_t **pixels, int width, int height,
  uint32_t colour) {
  if (!*pixels) *pixels = malloc((size_t)width * (size_t)height * sizeof **pixels);
  if (!*pixels) return;
  snake_bumper_glyph(*pixels, width, height, colour);
  ui_describe_argb(image, *pixels, width, height);
}

static void show_bumper_marks(void) {
  if (!snake_fence_met(&snake)) {
    hide_bumper_marks();
    return;
  }
  const int held = snake.bumpers > snake_start_bumpers() ? snake.bumpers : snake_start_bumpers();
  const int slots = held < SNAKE_MOST_BUMPERS ? held : SNAKE_MOST_BUMPERS;
  const int top = SCORE_Y + lv_font_get_line_height(ui_fonts.title) + LIFE_ROW_GAP;
  for (int i = 0; i < SNAKE_MOST_BUMPERS; i++) {
    if (i >= slots) {
      lv_obj_add_flag(bumper_marks[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    place_bumper_mark(i, bumper_mark_x(i, slots), top, i >= slots - snake.bumpers);
    lv_obj_remove_flag(bumper_marks[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void hide_bumper_marks(void) {
  for (int i = 0; i < SNAKE_MOST_BUMPERS; i++) {
    if (bumper_marks[i]) lv_obj_add_flag(bumper_marks[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void place_bumper_mark(int index, int x, int top, int lit) {
  const lv_image_dsc_t *art = ui_game_mark(lit ? UI_MARK_BUMPER : UI_MARK_BUMPER_USED);
  const lv_image_dsc_t *image = art ? art : &plain_bumper_images[lit];
  lv_obj_set_style_bg_image_src(bumper_marks[index], image->data ? image : NULL, 0);
  const int width = (int)image->header.w;
  const int height = (int)image->header.h;
  place(bumper_marks[index], x + (LIFE_BALL - width) / 2, top + (LIFE_BALL - height) / 2, width,
    height);
}

static int bumper_mark_x(int index, int slots) {
  const int lives_left = SCREEN_WIDTH - SCREEN_PAD - snake_life_slots() * (LIFE_BALL + LIFE_GAP) +
    LIFE_GAP;
  const int from_right = slots - 1 - index;
  return lives_left - SHIELD_MARK_GAP - LIFE_BALL - from_right * (LIFE_BALL + LIFE_GAP);
}

static void build_snake_bumper(void) {
  const int tall = CELL - 2 * ui_px(SNAKE_CHIP_INSET_PX);
  const int wide = tall * 4 / 5;
  make_bumper_image(&board_bumper_images[0], &board_bumper_pixels[0], wide, tall,
    SNAKE_BUMPER_COLOUR);
  make_bumper_image(&board_bumper_images[1], &board_bumper_pixels[1], wide, tall,
    SNAKE_BUMPER_LIT_COLOUR);
  snake_bumper = chip(board, COLOUR_TEXT_1, 0);
  lv_obj_set_style_bg_opa(snake_bumper, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(snake_bumper, LV_OBJ_FLAG_HIDDEN);
}

static void show_snake_bumper(void) {
  if (!snake_bumper) return;
  if (snake.bumper_steps <= 0) {
    lv_obj_add_flag(snake_bumper, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const lv_image_dsc_t *image = &board_bumper_images[snake_bumper_lit(&snake)];
  if (!image->data) return;
  lv_obj_set_style_bg_image_src(snake_bumper, image, 0);
  const int width = (int)image->header.w;
  const int height = (int)image->header.h;
  place(snake_bumper, snake.bumper.x * CELL + (CELL - width) / 2,
    snake.bumper.y * CELL + (CELL - height) / 2, width, height);
  lv_obj_remove_flag(snake_bumper, LV_OBJ_FLAG_HIDDEN);
}

static void snake_bumper_events(unsigned extras) {
  if (extras & SNAKE_BUMPED) play_sound("bump");
  if (extras & SNAKE_BUMPER_TAKEN) play_sound("bumper-get");
  if (extras & (SNAKE_BUMPED | SNAKE_BUMPER_TAKEN)) update_score();
}

static void snake_fence_events(unsigned extras) {
  const int first = snake.fence.finished == 0 && snake_level(&snake) == SNAKE_FENCE_FIRST_LEVEL;
  if ((extras & SNAKE_FENCE_WARNED) && first) play_sound("bumper-get");
  if (extras & SNAKE_FENCE_WARNED) play_cue("v-watch-fence");
  if (extras & SNAKE_FENCE_TICKED) play_sound("fence-tick");
  const struct snake_fence_style *style = current_fence_style();
  if (extras & SNAKE_FENCE_ON) play_sound(style->on_sound);
  const int ended = (snake.fence.finished + SNAKE_FENCE_KINDS - 1) % SNAKE_FENCE_KINDS;
  if (extras & SNAKE_FENCE_OFF) {
    play_sound(snake_fence_style((enum snake_fence_kind)ended)->off_sound);
  }
  if (extras & SNAKE_CROSSED) play_sound("cross");
  if (extras & SNAKE_ZAPPED) play_sound(style->kill_sound);
  if (extras & SNAKE_ZAPPED) snake_zap_death = 1;
  if (extras & (SNAKE_FENCE_WARNED | SNAKE_FENCE_ON | SNAKE_FENCE_OFF)) update_score();
}

static void build_snake_fence(void) {
  for (int side = 0; side < FENCE_SIDES; side++) {
    fence_bands[side] = chip(stage, COLOUR_TEXT_1, 0);
    lv_obj_set_style_bg_opa(fence_bands[side], LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_image_tiled(fence_bands[side], true, 0);
    lv_obj_add_flag(fence_bands[side], LV_OBJ_FLAG_HIDDEN);
    fence_lines[side] = lv_line_create(fence_bands[side]);
    lv_obj_set_style_line_rounded(fence_lines[side], true, 0);
    fence_posts[side] = chip(stage, COLOUR_TEXT_1, LV_RADIUS_CIRCLE);
    lv_obj_add_flag(fence_posts[side], LV_OBJ_FLAG_HIDDEN);
  }
  fence_mark = chip(stage, COLOUR_TEXT_1, 0);
  lv_obj_set_style_bg_opa(fence_mark, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(fence_mark, LV_OBJ_FLAG_HIDDEN);
  fence_count = ui_text(stage, ui_fonts.meta, COLOUR_TEXT_1, "");
  lv_obj_add_flag(fence_count, LV_OBJ_FLAG_HIDDEN);
  for (int kind = 0; kind < SNAKE_FENCE_KINDS; kind++) {
    const struct snake_fence_style *style = snake_fence_style((enum snake_fence_kind)kind);
    const uint32_t colours[2] = {style->dark_colour, style->colour};
    for (int lit = 0; lit < 2; lit++) {
      uint32_t **pixels = &plain_fence_pixels[kind][lit];
      if (!*pixels) *pixels = malloc((size_t)LIFE_BALL * (size_t)LIFE_BALL * sizeof(uint32_t));
      if (!*pixels) continue;
      snake_fence_bolt_glyph(*pixels, LIFE_BALL, LIFE_BALL, colours[lit]);
      ui_describe_argb(&plain_fence_images[kind][lit], *pixels, LIFE_BALL, LIFE_BALL);
    }
  }
}

static const struct snake_fence_style *current_fence_style(void) {
  return snake_fence_style(snake_fence_kind(&snake));
}

static int fence_band_px(void) {
  return ui_px(current_fence_style()->band_px);
}

static void advance_snake_fence(int elapsed_ms) {
  snake_fence_ms += elapsed_ms;
  show_snake_fence();
  show_fence_hud();
}

static void show_snake_fence(void) {
  const int outside = SNAKE_FENCE_OUTSIDE;
  const int drawn = (outside || !board_in_child) && !snake.over && !ending_ms;
  for (int side = 0; side < FENCE_SIDES; side++) {
    const enum snake_fence_look look = drawn ? snake_fence_look(&snake, 1u << side)
      : SNAKE_FENCE_OPEN;
    if (look == SNAKE_FENCE_OPEN) {
      lv_obj_add_flag(fence_bands[side], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    show_fence_band(side, look, outside);
  }
  show_fence_posts(drawn && outside);
}

static void hide_snake_fence(void) {
  for (int side = 0; side < FENCE_SIDES; side++) {
    if (fence_bands[side]) lv_obj_add_flag(fence_bands[side], LV_OBJ_FLAG_HIDDEN);
    if (fence_posts[side]) lv_obj_add_flag(fence_posts[side], LV_OBJ_FLAG_HIDDEN);
  }
}

static lv_area_t fence_band_area(int side, int outside) {
  const int x = (SCREEN_WIDTH - board_width()) / 2;
  const int y = BOARD_TOP;
  const int width = board_width();
  const int height = board_height();
  const int band = outside ? fence_band_px()
    : LV_MAX(1, (int)lroundf((float)CELL * SNAKE_FENCE_BAND_SHARE));
  const int reach = outside ? band : 0;
  const unsigned bit = 1u << side;
  if (bit == SNAKE_SIDE_TOP) {
    return (lv_area_t){x - reach, y - reach, x + width + reach - 1, y - reach + band - 1};
  }
  if (bit == SNAKE_SIDE_BOTTOM) {
    const int top = outside ? y + height : y + height - band;
    return (lv_area_t){x - reach, top, x + width + reach - 1, top + band - 1};
  }
  const int left = bit == SNAKE_SIDE_LEFT ? x - reach : outside ? x + width : x + width - band;
  return (lv_area_t){left, y, left + band - 1, y + height - 1};
}

static void show_fence_band(int side, enum snake_fence_look look, int outside) {
  const lv_area_t area = fence_band_area(side, outside);
  lv_obj_t *band = fence_bands[side];
  lv_obj_remove_flag(band, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(band);
  if (fence_band_painted(side, look, outside)) {
    lv_obj_add_flag(fence_lines[side], LV_OBJ_FLAG_HIDDEN);
    place_painted_band(side, area);
    return;
  }
  place(band, area.x1, area.y1, lv_area_get_width(&area), lv_area_get_height(&area));
  lv_obj_set_style_bg_image_src(band, NULL, 0);
  draw_fence_band_line(side, look, area);
}

static void place_painted_band(int side, lv_area_t area) {
  const lv_image_dsc_t *image = lv_obj_get_style_bg_image_src(fence_bands[side], 0);
  const int upright = (1u << side) & SNAKE_SIDES_UPRIGHT ? 1 : 0;
  const int width = lv_area_get_width(&area);
  const int height = lv_area_get_height(&area);
  const int thickness = LV_MIN(upright ? height : width, upright ? (int)image->header.h
    : (int)image->header.w);
  if (upright) {
    place(fence_bands[side], area.x1, area.y1 + (height - thickness) / 2, width, thickness);
    return;
  }
  place(fence_bands[side], area.x1 + (width - thickness) / 2, area.y1, thickness, height);
}

static int fence_band_painted(int side, enum snake_fence_look look, int outside) {
  if (!outside || !board_in_child) return 0;
  const int across = (1u << side) & SNAKE_SIDES_ACROSS ? 1 : 0;
  const enum snake_fence_kind kind = snake_fence_kind(&snake);
  const int frame = snake_fence_frame(kind, look, snake_fence_ms);
  const int part = look == SNAKE_FENCE_LIVE
    ? (across ? UI_FENCE_LIVE_UPRIGHT : UI_FENCE_LIVE) + frame
    : (across ? UI_FENCE_WARN_UPRIGHT : UI_FENCE_WARN) + frame;
  const enum ui_game_mark mark = UI_FENCE_MARK(kind, part);
  const lv_image_dsc_t *image = ui_game_mark(mark);
  if (!image) return 0;
  if (lv_obj_get_style_bg_image_src(fence_bands[side], 0) != image) {
    lv_obj_set_style_bg_image_src(fence_bands[side], image, 0);
  }
  return 1;
}

static void draw_fence_band_line(int side, enum snake_fence_look look, lv_area_t area) {
  const int upright = (1u << side) & SNAKE_SIDES_UPRIGHT ? 1 : 0;
  const float length = (float)(upright ? lv_area_get_width(&area) : lv_area_get_height(&area));
  const float thickness = (float)(upright ? lv_area_get_height(&area) : lv_area_get_width(&area));
  const enum snake_fence_kind kind = snake_fence_kind(&snake);
  const struct snake_fence_style *style = snake_fence_style(kind);
  const int phase = snake_fence_frame(kind, look, snake_fence_ms) % 2;
  const int cells = upright ? SNAKE_COLUMNS : SNAKE_ROWS;
  const float cell = length / (float)cells;
  const int live = look == SNAKE_FENCE_LIVE;
  const int solid = live && kind == SNAKE_FENCE_STONE;
  const int width = solid ? (int)thickness
    : LV_MAX(1, (int)lroundf(thickness * SNAKE_FENCE_LINE_SHARE));
  lv_obj_t *line = fence_lines[side];
  lv_obj_set_style_line_width(line, width, 0);
  lv_obj_set_style_line_color(line, lv_color_hex(live ? style->colour : style->dark_colour), 0);
  lv_obj_set_style_line_rounded(line, !solid, 0);
  const int count = solid ? fence_dash_points(side, upright, length, thickness, length, 0)
    : live ? fence_zigzag_points(side, upright, cell, thickness - (float)width, phase)
    : fence_dash_points(side, upright, length, thickness, cell, phase);
  lv_line_set_points(line, fence_points[side], (uint32_t)count);
  lv_obj_remove_flag(line, LV_OBJ_FLAG_HIDDEN);
}

static int fence_zigzag_points(int side, int upright, float cell, float swing, int phase) {
  const int cells = upright ? SNAKE_COLUMNS : SNAKE_ROWS;
  const float inset = (float)lv_obj_get_style_line_width(fence_lines[side], 0) / 2.0f;
  lv_obj_set_style_line_dash_width(fence_lines[side], 0, 0);
  int count = 0;
  for (int index = 0; index < cells; index++) {
    const struct snake_fence_points piece = snake_fence_zigzag(cell, swing, phase);
    for (int i = index ? 1 : 0; i < piece.count && count < FENCE_LINE_POINTS; i++) {
      const float along = (float)index * cell + piece.points[i][0];
      const float across = inset + piece.points[i][1];
      fence_points[side][count++] = upright ? (lv_point_precise_t){along, across}
        : (lv_point_precise_t){across, along};
    }
  }
  return count;
}

static int fence_dash_points(int side, int upright, float length, float thickness, float cell,
  int phase) {
  const int period = LV_MAX(2, (int)lroundf(cell / 2.0f));
  const int dash = LV_MAX(1, (int)lroundf((float)period * FENCE_DASH_SHARE));
  lv_obj_set_style_line_dash_width(fence_lines[side], dash, 0);
  lv_obj_set_style_line_dash_gap(fence_lines[side], period - dash, 0);
  const float start = phase ? -(float)period / 2.0f : 0.0f;
  const float middle = thickness / 2.0f;
  fence_points[side][0] = upright ? (lv_point_precise_t){start, middle}
    : (lv_point_precise_t){middle, start};
  fence_points[side][1] = upright ? (lv_point_precise_t){length, middle}
    : (lv_point_precise_t){middle, length};
  return 2;
}

static void show_fence_posts(int shown) {
  static const unsigned corners[FENCE_SIDES][2] = {{SNAKE_SIDE_TOP, SNAKE_SIDE_LEFT},
    {SNAKE_SIDE_TOP, SNAKE_SIDE_RIGHT}, {SNAKE_SIDE_BOTTOM, SNAKE_SIDE_LEFT},
    {SNAKE_SIDE_BOTTOM, SNAKE_SIDE_RIGHT}};
  const int band = fence_band_px();
  const struct snake_fence_style *style = current_fence_style();
  const int size = ui_px(style->post_px);
  const enum snake_fence_kind kind = snake_fence_kind(&snake);
  const int left = (SCREEN_WIDTH - board_width()) / 2 - band / 2;
  const int top = BOARD_TOP - band / 2;
  for (int i = 0; i < FENCE_SIDES; i++) {
    lv_obj_t *post = fence_posts[i];
    const enum snake_fence_look look = snake_fence_look(&snake, corners[i][0]);
    const int both = look != SNAKE_FENCE_OPEN &&
      snake_fence_look(&snake, corners[i][1]) != SNAKE_FENCE_OPEN;
    if (!shown || !both) {
      lv_obj_add_flag(post, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    const int x = corners[i][1] == SNAKE_SIDE_LEFT ? left : left + board_width() + band;
    const int y = corners[i][0] == SNAKE_SIDE_TOP ? top : top + board_height() + band;
    const lv_image_dsc_t *art = board_in_child ? ui_game_mark(UI_FENCE_MARK(kind,
      look == SNAKE_FENCE_LIVE ? UI_FENCE_POST_LIVE : UI_FENCE_POST_WARN)) : NULL;
    lv_obj_set_style_bg_image_src(post, art, 0);
    lv_obj_set_style_bg_color(post, lv_color_hex(look == SNAKE_FENCE_LIVE ? style->colour
      : style->dark_colour), 0);
    lv_obj_set_style_bg_opa(post, art ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    place(post, x - size / 2, y - size / 2, size, size);
    lv_obj_remove_flag(post, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(post);
  }
}

static void show_fence_hud(void) {
  if (playing != GAME_SNAKE || !snake.fence.sides || snake.over) {
    hide_fence_hud();
    return;
  }
  const int warning = snake.fence.warning_steps > 0;
  const enum snake_fence_kind kind = snake_fence_kind(&snake);
  const int lit = !warning || snake_fence_frame(kind, SNAKE_FENCE_WARNING, snake_fence_ms) == 0;
  const lv_image_dsc_t *art = ui_game_mark(UI_FENCE_MARK(kind,
    lit ? UI_FENCE_HUD : UI_FENCE_HUD_WARN));
  const lv_image_dsc_t *image = art ? art : &plain_fence_images[kind][lit];
  if (lv_obj_get_style_bg_image_src(fence_mark, 0) != image) {
    lv_obj_set_style_bg_image_src(fence_mark, image->data ? image : NULL, 0);
  }
  char count[TEXT_LIMIT];
  snprintf(count, sizeof count, "%d", snake.fence.gems_left);
  if (strcmp(lv_label_get_text(fence_count), count)) lv_label_set_text(fence_count, count);
  lv_obj_update_layout(fence_count);
  const int held = snake.bumpers > snake_start_bumpers() ? snake.bumpers : snake_start_bumpers();
  const int slots = held < SNAKE_MOST_BUMPERS ? held : SNAKE_MOST_BUMPERS;
  const int right = bumper_mark_x(0, slots) - SHIELD_MARK_GAP;
  const int top = SCORE_Y + lv_font_get_line_height(ui_fonts.title) + LIFE_ROW_GAP;
  const int count_width = lv_obj_get_width(fence_count);
  const int count_x = right - count_width;
  lv_obj_set_pos(fence_count, count_x, top + LIFE_BALL / 2 - lv_obj_get_height(fence_count) / 2);
  const int width = (int)image->header.w;
  const int height = (int)image->header.h;
  const int mark_x = count_x - FENCE_COUNT_GAP - LIFE_BALL;
  place(fence_mark, mark_x + (LIFE_BALL - width) / 2, top + (LIFE_BALL - height) / 2, width,
    height);
  lv_obj_remove_flag(fence_mark, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(fence_count, LV_OBJ_FLAG_HIDDEN);
}

static void hide_fence_hud(void) {
  if (fence_mark) lv_obj_add_flag(fence_mark, LV_OBJ_FLAG_HIDDEN);
  if (fence_count) lv_obj_add_flag(fence_count, LV_OBJ_FLAG_HIDDEN);
  hide_snake_fence();
}

static int life_slots(void) {
  return playing == GAME_SNAKE ? snake_life_slots() : runner_life_slots();
}

static void spring_snake(void) {
  if (snake_food_age_ms <= CHIP_SPRING_MS + FRAME_MS * CATCH_UP_FRAMES) {
    place_snake_scaled(snake_food, snake.food, ease_back(progress(snake_food_age_ms,
      CHIP_SPRING_MS)));
  }
  if (snake_settled || snake_lost_ms) return;
  const int age = SNAKE_START_WAIT_MS - snake.wait_ms;
  for (int i = 0; i < snake.length; i++) {
    lv_obj_t *cell = snake_cells[(snake_ring_head + i) % SNAKE_CELLS];
    const float t = progress(age - i * SNAKE_CELL_DELAY_MS, CHIP_SPRING_MS);
    place_snake_scaled(cell, snake.body[i], ease_back(t));
  }
  snake_settled = snake.wait_ms == 0;
}

static void place_snake_cell(lv_obj_t *cell, struct snake_cell where) {
  place_snake_scaled(cell, where, 1.0f);
}

static void place_snake_stretched(lv_obj_t *cell, struct snake_cell where,
  struct snake_stretch stretch, struct snake_cell toward) {
  const int inset = ui_px(SNAKE_CHIP_INSET_PX);
  const struct box box = {where.x * CELL + inset, where.y * CELL + inset, CELL - 2 * inset,
    CELL - 2 * inset};
  const int upright = toward.x == where.x;
  place_stretched(cell, box, upright ? stretch.across : stretch.along,
    upright ? stretch.along : stretch.across);
}

static void build_snake_swallow(void) {
  snake_chomp = (struct snake_chomp){0};
  memset(rival_chomps, 0, sizeof rival_chomps);
  snake_chomp_shown = 0;
  snake_swallowed = chip(board, SNAKE_SWALLOWED_IDLE_COLOUR, LV_RADIUS_CIRCLE);
  lv_obj_move_background(snake_swallowed);
  lv_obj_add_flag(snake_swallowed, LV_OBJ_FLAG_HIDDEN);
}

static void start_snake_chomps(enum snake_event event, struct snake_cell food, int food_gem,
  int food_kind) {
  const struct snake_meal meal = {food, food_gem, food_kind};
  if (event == SNAKE_ATE) snake_chomp_start(&snake_chomp, meal, SNAKE_GRID_BITE_MS, 0);
  if (!(snake.extras & SNAKE_RIVAL_ATE)) return;
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &snake.rivals[r];
    if (rival->state != SNAKE_RIVAL_ACTIVE || !rival->length) continue;
    if (rival->body[0].x == food.x && rival->body[0].y == food.y) {
      snake_chomp_start(&rival_chomps[r], meal, SNAKE_GRID_BITE_MS, 0);
    }
  }
}

static void age_snake_chomps(int elapsed_ms) {
  if (snake_chomp_age(&snake_chomp, elapsed_ms) && snake.length && !snake_lost_ms) {
    scatter_snake_gem(snake.body[0], snake_chomp_next_heading(&snake), snake_chomp.meal.gem,
      snake_chomp_seed(snake.foods_eaten, 0));
  }
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &snake.rivals[r];
    if (!snake_chomp_age(&rival_chomps[r], elapsed_ms) || !rival->length) continue;
    scatter_snake_gem(rival->body[0], rival->heading, rival_chomps[r].meal.gem,
      snake_chomp_seed(snake.foods_eaten, r + 1));
  }
}

static void scatter_snake_gem(struct snake_cell head, enum snake_direction heading, int gem,
  uint32_t seed) {
  const struct snake_cell mouth = snake_chomp_mouth(head, heading);
  const int inset = ui_px(SNAKE_CHIP_INSET_PX);
  snake_gem_burst_scatter(&snake_gem_burst, (struct snake_gem_launch){mouth.x * CELL + inset,
    mouth.y * CELL + inset, CELL - 2 * inset, ui_px(SNAKE_PIECE_INSET_PX),
    (float)ui_px(1000) / 1000.0f, gem}, seed);
}

static void chomp_snake(void) {
  const int live = snake_chomp_live(&snake_chomp) && !snake_lost_ms;
  if (!live && !snake_chomp_shown) return;
  const int reach = snake.length < SNAKE_CHOMP_SEGMENTS + 2 ? snake.length
    : SNAKE_CHOMP_SEGMENTS + 2;
  for (int i = 0; i < reach; i++) {
    lv_obj_t *cell = snake_cells[(snake_ring_head + i) % SNAKE_CELLS];
    if (!cell) continue;
    const struct snake_cell toward = i ? snake.body[i - 1] : snake.body[i + (snake.length > 1)];
    const struct snake_stretch stretch = live ? snake_chomp_stretch(&snake_chomp, i)
      : (struct snake_stretch){1.0f, 1.0f};
    place_snake_stretched(cell, snake.body[i], stretch, toward);
  }
  snake_chomp_shown = live;
  place_snake_swallowed();
}

static void place_snake_swallowed(void) {
  const struct snake_chomp_gem pose = snake_chomp_gem_pose(&snake_chomp);
  if (!pose.shown || snake.length < 2 || snake_lost_ms) {
    if (!lv_obj_has_flag(snake_swallowed, LV_OBJ_FLAG_HIDDEN)) {
      lv_obj_add_flag(snake_swallowed, LV_OBJ_FLAG_HIDDEN);
      lv_obj_set_style_bg_color(snake_swallowed, lv_color_hex(SNAKE_SWALLOWED_IDLE_COLOUR), 0);
    }
    return;
  }
  const struct snake_cell head = snake.body[0];
  const struct snake_cell neck = snake.body[1];
  const float step_x = (float)(head.x - neck.x) * pose.ahead;
  const float step_y = (float)(head.y - neck.y) * pose.ahead;
  const struct snake_stretch stretch = {pose.size * pose.stretch,
    pose.size / sqrtf(pose.stretch)};
  const int inset = ui_px(SNAKE_CHIP_INSET_PX);
  const struct box box = {head.x * CELL + inset + (int)lroundf(step_x * (float)CELL),
    head.y * CELL + inset + (int)lroundf(step_y * (float)CELL), CELL - 2 * inset,
    CELL - 2 * inset};
  const int upright = head.x == neck.x;
  lv_obj_set_style_bg_color(snake_swallowed, lv_color_hex(snake_gem_colours[snake_chomp.meal.gem]),
    0);
  place_stretched(snake_swallowed, box, upright ? stretch.across : stretch.along,
    upright ? stretch.along : stretch.across);
  lv_obj_remove_flag(snake_swallowed, LV_OBJ_FLAG_HIDDEN);
}

static void place_snake_scaled(lv_obj_t *cell, struct snake_cell where, float scale) {
  const int inset = ui_px(SNAKE_CHIP_INSET_PX);
  place_scaled(cell, where.x * CELL + inset, where.y * CELL + inset, CELL - 2 * inset,
    CELL - 2 * inset, scale);
}

static void style_snake_head(void) {
  lv_obj_t *head = snake_cells[snake_ring_head];
  if (head) lv_obj_set_style_bg_color(head, lv_color_hex(SNAKE_HEAD_COLOUR), 0);
}

static void build_snake_pieces(void) {
  for (int i = 0; i < SNAKE_BURST_POOL; i++) {
    snake_pieces[i] = (struct snake_piece){.object = chip(board, COLOUR_PRIMARY,
      ui_px(SNAKE_PIECE_RADIUS_PX))};
    lv_obj_add_flag(snake_pieces[i].object, LV_OBJ_FLAG_HIDDEN);
  }
  snake_next_piece = 0;
  snake_burst_ms = 0;
  snake_popped = 0;
  snake_bursting = 0;
}

static int start_snake_burst(void) {
  if (snake_zap_death) {
    start_snake_kill();
    return SNAKE_KILL_MS;
  }
  snake_burst_length = LV_MIN(snake_shown, SNAKE_CELLS);
  snake_plan = snake_burst_plan(snake_burst_length);
  snake_burst_random = SNAKE_BURST_SEED ^ (uint32_t)snake_burst_length;
  snake_burst_ms = 0;
  snake_popped = 0;
  snake_bursting = 1;
  return snake_plan.span_ms;
}

static void advance_snake_burst(int elapsed_ms) {
  if (!snake_bursting) return;
  snake_burst_ms += elapsed_ms;
  if (board_in_child) return;
  if (snake_killing) {
    draw_snake_kill();
    return;
  }
  for (int i = 0; i < SNAKE_BURST_POOL; i++) {
    struct snake_piece *piece = &snake_pieces[i];
    if (lv_obj_has_flag(piece->object, LV_OBJ_FLAG_HIDDEN)) continue;
    piece->age_ms += elapsed_ms;
    move_snake_piece(piece);
  }
  while (snake_popped < snake_burst_length && snake_burst_ms >= snake_popped * snake_plan.pop_ms) {
    pop_snake_segment(snake_popped++);
  }
}

static void pop_snake_segment(int index) {
  lv_obj_t *cell = snake_cells[(snake_ring_head + index) % SNAKE_CELLS];
  if (!cell) return;
  lv_area_t segment;
  lv_obj_update_layout(cell);
  segment.x1 = lv_obj_get_x(cell);
  segment.y1 = lv_obj_get_y(cell);
  segment.x2 = segment.x1 + lv_obj_get_width(cell) - 1;
  segment.y2 = segment.y1 + lv_obj_get_height(cell) - 1;
  lv_obj_add_flag(cell, LV_OBJ_FLAG_HIDDEN);
  if (!snake_burst_bursts(&snake_plan, index)) return;
  const uint32_t colour = index ? COLOUR_PRIMARY : SNAKE_HEAD_COLOUR;
  for (int piece = 0; piece < snake_plan.pieces; piece++) {
    launch_snake_piece(segment, (piece * SNAKE_BURST_MOST_PIECES / snake_plan.pieces + index) %
      SNAKE_BURST_MOST_PIECES, colour);
  }
}

static void launch_snake_piece(lv_area_t segment, int quarter, uint32_t colour) {
  struct snake_piece *piece = &snake_pieces[snake_next_piece];
  snake_next_piece = (snake_next_piece + 1) % SNAKE_BURST_POOL;
  const int half = lv_area_get_width(&segment) / 2;
  const int column = quarter % 2;
  const int row = quarter / 2;
  const float px = (float)ui_px(1000) / 1000.0f;
  const float corner = atan2f(row ? 1.0f : -1.0f, column ? 1.0f : -1.0f);
  const float heading = corner + snake_burst_between(-SNAKE_PIECE_TURN, SNAKE_PIECE_TURN);
  const float speed = SNAKE_PIECE_SPEED * px *
    snake_burst_between(SNAKE_PIECE_SLOWEST, SNAKE_PIECE_FASTEST);
  piece->x = (float)(segment.x1 + column * half);
  piece->y = (float)(segment.y1 + row * half);
  piece->across = cosf(heading) * speed;
  piece->down = sinf(heading) * speed;
  piece->size = (int)lroundf((float)(half - ui_px(SNAKE_PIECE_INSET_PX)) *
    snake_burst_between(1.0f - SNAKE_PIECE_SIZE_SPREAD, 1.0f + SNAKE_PIECE_SIZE_SPREAD));
  piece->age_ms = 0;
  lv_obj_set_style_radius(piece->object, ui_px(SNAKE_PIECE_RADIUS_PX), 0);
  lv_obj_set_style_bg_color(piece->object, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(piece->object, LV_OPA_COVER, 0);
  lv_obj_remove_flag(piece->object, LV_OBJ_FLAG_HIDDEN);
  move_snake_piece(piece);
}

static float snake_burst_between(float low, float high) {
  snake_burst_random ^= snake_burst_random << 13;
  snake_burst_random ^= snake_burst_random >> 17;
  snake_burst_random ^= snake_burst_random << 5;
  return low + (high - low) * (float)(snake_burst_random >> 8) / (float)(1u << 24);
}

static void move_snake_piece(struct snake_piece *piece) {
  if (piece->age_ms >= SNAKE_PIECE_LIFE_MS) {
    lv_obj_add_flag(piece->object, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const float t = progress(piece->age_ms, SNAKE_PIECE_LIFE_MS);
  const float travelled = (float)SNAKE_PIECE_LIFE_MS / 1000.0f * (t - t * t / 2);
  const float left = 1.0f - t;
  const int size = (int)lroundf((float)piece->size * (1.0f - SNAKE_PIECE_SHRINK * t));
  const int inset = (piece->size - size) / 2;
  place(piece->object, (int)lroundf(piece->x + piece->across * travelled) + inset,
    (int)lroundf(piece->y + piece->down * travelled) + inset, size, size);
  lv_obj_set_style_bg_opa(piece->object, (lv_opa_t)lroundf(LV_OPA_COVER * left * left), 0);
}

static void start_snake_kill(void) {
  snake_zap_death = 0;
  snake_kill_kind = snake_fence_kind(&snake);
  snake_kill_length = LV_MIN(snake_shown, SNAKE_CELLS);
  for (int i = 0; i < snake_kill_length; i++) {
    lv_obj_t *cell = snake_cells[(snake_ring_head + i) % SNAKE_CELLS];
    if (!cell) continue;
    lv_obj_update_layout(cell);
    snake_kill_spots[i] = (lv_point_t){lv_obj_get_x(cell) + lv_obj_get_width(cell) / 2,
      lv_obj_get_y(cell) + lv_obj_get_height(cell) / 2};
  }
  snake_burst_ms = 0;
  snake_popped = 0;
  snake_bursting = 1;
  snake_killing = 1;
  if (!board_in_child) draw_snake_kill();
}

static void draw_snake_kill(void) {
  int used = 0;
  for (int i = 0; i < snake_kill_length; i++) {
    const struct snake_kill_part part = snake_kill_part(snake_kill_kind, snake_burst_ms, i,
      snake_kill_length);
    place_kill_cell(i, part);
    used = place_kill_effect(used, i, part);
  }
  for (int i = used; i < SNAKE_BURST_POOL; i++) {
    if (snake_pieces[i].object) lv_obj_add_flag(snake_pieces[i].object, LV_OBJ_FLAG_HIDDEN);
  }
}

static void place_kill_cell(int index, struct snake_kill_part part) {
  lv_obj_t *cell = snake_cells[(snake_ring_head + index) % SNAKE_CELLS];
  if (!cell) return;
  if (part.skin == SNAKE_SKIN_GONE) {
    lv_obj_add_flag(cell, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const uint32_t normal = index ? COLOUR_PRIMARY : SNAKE_HEAD_COLOUR;
  const uint32_t colour = part.skin == SNAKE_SKIN_NORMAL ? normal
    : snake_kill_skin_colour(part.skin);
  const int side = CELL - 2 * ui_px(SNAKE_CHIP_INSET_PX);
  const int wide = (int)lroundf((float)side * (1.0f + 0.3f * part.squash));
  const int tall = part.skin == SNAKE_SKIN_ASH ? side / 2
    : (int)lroundf((float)side * (1.0f - 0.45f * part.squash));
  const lv_point_t at = snake_kill_spots[index];
  lv_obj_set_style_bg_color(cell, lv_color_hex(colour), 0);
  place(cell, at.x + (int)lroundf(part.shake_x * (float)CELL) - wide / 2,
    at.y + (int)lroundf(part.shake_y * (float)CELL) - tall / 2, wide, tall);
  lv_obj_remove_flag(cell, LV_OBJ_FLAG_HIDDEN);
}

static int place_kill_effect(int used, int index, struct snake_kill_part part) {
  if (part.effect == SNAKE_EFFECT_NONE) return used;
  const lv_point_t at = snake_kill_spots[index];
  const uint32_t colour = snake_kill_effect_colour(part.effect);
  if (part.effect != SNAKE_EFFECT_ROCKS) {
    const int size = (int)lroundf((float)CELL * 0.64f *
      snake_kill_effect_size(part.effect, part.effect_frame));
    return place_kill_piece(used, at, size, colour, 1);
  }
  const int out = (int)lroundf((float)CELL * (0.1f + 0.4f * part.rocks_reach));
  const int rock = LV_MAX(2, CELL / 6);
  for (int corner = 0; corner < 4; corner++) {
    const lv_point_t spot = {at.x + (corner % 2 ? out : -out), at.y + (corner / 2 ? out : -out)};
    used = place_kill_piece(used, spot, rock, colour, 0);
  }
  return used;
}

static int place_kill_piece(int used, lv_point_t centre, int size, uint32_t colour, int round) {
  if (used >= SNAKE_BURST_POOL || !snake_pieces[used].object) return used;
  lv_obj_t *piece = snake_pieces[used].object;
  lv_obj_set_style_bg_color(piece, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(piece, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(piece, round ? LV_RADIUS_CIRCLE : 0, 0);
  place(piece, centre.x - size / 2, centre.y - size / 2, size, size);
  lv_obj_remove_flag(piece, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(piece);
  return used + 1;
}

static void end_snake_burst(void) {
  snake_bursting = 0;
  snake_killing = 0;
  for (int i = 0; i < SNAKE_BURST_POOL; i++) {
    if (snake_pieces[i].object) lv_obj_add_flag(snake_pieces[i].object, LV_OBJ_FLAG_HIDDEN);
  }
}

static void skip_snake_burst(void) {
  if (board_in_child) {
    skip_snake_burst_in_child();
    return;
  }
  ending_ms = 0;
  end_snake_burst();
  finish();
}

static void skip_snake_burst_in_child(void) {
  snake_bursting = 0;
  board_handlers.key_board(UI_KEY_OK, UI_BOARD_KEY_PRESSED, press_sends_release);
  ending_ms = CHILD_SKIP_FRAMES * FRAME_MS;
}

static int snake_burst_skippable(void) {
  return playing == GAME_SNAKE && ending_ms && snake_bursting &&
    snake_burst_ms >= SNAKE_BURST_SKIP_MS;
}

static void build_rivals(void) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    for (int i = 0; i < SNAKE_RIVAL_LONGEST; i++) {
      rival_cells[r][i] = chip(board, i ? COLOUR_BRAND_BLUE : SNAKE_RIVAL_HEAD_COLOUR,
        ui_px(SNAKE_CHIP_RADIUS_PX));
      lv_obj_add_flag(rival_cells[r][i], LV_OBJ_FLAG_HIDDEN);
    }
    rival_entries[r] = chip(board, COLOUR_BRAND_BLUE, ui_px(SNAKE_CHIP_RADIUS_PX));
    lv_obj_set_style_bg_opa(rival_entries[r], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(rival_entries[r], lv_color_hex(COLOUR_BRAND_BLUE), 0);
    lv_obj_set_style_border_width(rival_entries[r], ui_px(SNAKE_ENTRY_BORDER_PX), 0);
    lv_obj_add_flag(rival_entries[r], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < SNAKE_BONUS_MOST; i++) {
    bonus_chips[i] = chip(board, snake_gem_colours[0], LV_RADIUS_CIRCLE);
    bonus_chip_gems[i] = 0;
    lv_obj_add_flag(bonus_chips[i], LV_OBJ_FLAG_HIDDEN);
  }
  rival_blink_ms = 0;
}

static void rival_sound(unsigned extras) {
  if (extras & SNAKE_RIVAL_WARNED) play_sound("serve");
  if (extras & SNAKE_RIVAL_WARNED) play_cue("v-challenger");
  if (extras & SNAKE_RIVAL_ENTERED) play_sound("warp");
  if (extras & SNAKE_RIVAL_ENTERED) play_cue("c-hiss");
  if (extras & SNAKE_RIVAL_ATE) play_sound("wall");
  if (extras & SNAKE_RIVAL_BROKE) play_sound("brick");
  if (extras & SNAKE_BONUS_EATEN) play_sound("eat");
}

static void draw_rivals(int elapsed_ms) {
  rival_blink_ms += elapsed_ms;
  for (int r = 0; r < SNAKE_RIVALS; r++) draw_rival(r);
  draw_bonus_chips();
}

static void draw_rival(int index) {
  const struct snake_rival *rival = &snake.rivals[index];
  const int blink_on = rival_blink_ms / SNAKE_RIVAL_BLINK_MS % 2 == 0;
  if (rival->state == SNAKE_RIVAL_WARNING && blink_on) {
    place_snake_cell(rival_entries[index], rival->entry);
    lv_obj_remove_flag(rival_entries[index], LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(rival_entries[index], LV_OBJ_FLAG_HIDDEN);
  }
  const int shown = rival->state == SNAKE_RIVAL_ACTIVE ? rival->length : 0;
  for (int i = 0; i < SNAKE_RIVAL_LONGEST; i++) {
    if (i >= shown) {
      lv_obj_add_flag(rival_cells[index][i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    place_rival_cell(index, i);
    lv_obj_remove_flag(rival_cells[index][i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void place_rival_cell(int index, int i) {
  const struct snake_rival *rival = &snake.rivals[index];
  const struct snake_chomp *chomp = &rival_chomps[index];
  if (!snake_chomp_live(chomp) || i > SNAKE_CHOMP_SEGMENTS || rival->length < 2) {
    place_snake_cell(rival_cells[index][i], rival->body[i]);
    return;
  }
  const struct snake_cell toward = i ? rival->body[i - 1] : rival->body[1];
  place_snake_stretched(rival_cells[index][i], rival->body[i], snake_chomp_stretch(chomp, i),
    toward);
}

static void draw_bonus_chips(void) {
  for (int i = 0; i < SNAKE_BONUS_MOST; i++) {
    if (i >= snake.bonus_count) {
      lv_obj_add_flag(bonus_chips[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    const int gem = snake_gems_pellet(&snake_gems, snake.bonus[i]);
    if (gem >= 0 && gem != bonus_chip_gems[i]) {
      lv_obj_set_style_bg_color(bonus_chips[i], lv_color_hex(snake_gem_colours[gem]), 0);
      bonus_chip_gems[i] = gem;
    }
    place_snake_scaled(bonus_chips[i], snake.bonus[i], SNAKE_BONUS_SCALE);
    lv_obj_remove_flag(bonus_chips[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void snake_key(enum ui_key key) {
  int turned = 0;
  if (key == UI_KEY_UP) turned = snake_turn(&snake, SNAKE_UP);
  if (key == UI_KEY_DOWN) turned = snake_turn(&snake, SNAKE_DOWN);
  if (key == UI_KEY_LEFT) turned = snake_turn(&snake, SNAKE_LEFT);
  if (key == UI_KEY_RIGHT) turned = snake_turn(&snake, SNAKE_RIGHT);
  if (turned && !snake_turn_crosses(&snake)) play_sound("turn");
}

static void build_tennis(void) {
  fall_back_to_tennis_tile();
  size_board();
  tennis_start(&tennis);
  build_tennis_court();
  tennis_player = chip(board, TENNIS_PLAYER_COLOUR, ui_px(TENNIS_PADDLE_RADIUS));
  tennis_computer = chip(board, TENNIS_COMPUTER_COLOUR, ui_px(TENNIS_PADDLE_RADIUS));
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) {
    for (int t = 0; t < TENNIS_TRAIL_CHIPS; t++) {
      tennis_trails[i][t] = chip(board, TENNIS_BALL_COLOUR, LV_RADIUS_CIRCLE);
      lv_obj_set_style_bg_opa(tennis_trails[i][t], t ? TENNIS_TRAIL_FAR_OPA : TENNIS_TRAIL_NEAR_OPA,
        0);
    }
    tennis_balls[i] = chip(board, TENNIS_BALL_COLOUR, ui_px(TENNIS_BALL_RADIUS));
  }
  memset(tennis_paths, 0, sizeof tennis_paths);
  swing_missed = 0;
  draw_tennis(0);
  play_sound("serve");
}

static void build_tennis_court(void) {
  lv_obj_set_style_bg_color(board, lv_color_hex(TENNIS_SURROUND_COLOUR), 0);
  const float left = TENNIS_COURT_EDGE;
  const float right = TENNIS_WIDTH - TENNIS_COURT_EDGE;
  const float top = TENNIS_COURT_EDGE;
  const float bottom = TENNIS_HEIGHT - TENNIS_COURT_EDGE;
  const float middle = TENNIS_HEIGHT / 2;
  const float net = TENNIS_WIDTH / 2;
  lv_obj_t *court = chip(board, TENNIS_COURT_COLOUR, 0);
  place(court, field_px(left), field_px(top), field_px(right - left), field_px(bottom - top));
  tennis_court_line(left, top, right, top);
  tennis_court_line(left, bottom, right, bottom);
  tennis_court_line(left, top + TENNIS_ALLEY, right, top + TENNIS_ALLEY);
  tennis_court_line(left, bottom - TENNIS_ALLEY, right, bottom - TENNIS_ALLEY);
  tennis_court_line(left, top, left, bottom);
  tennis_court_line(right, top, right, bottom);
  const float near_service = net - TENNIS_SERVICE_REACH;
  const float far_service = net + TENNIS_SERVICE_REACH;
  tennis_court_line(near_service, top + TENNIS_ALLEY, near_service, bottom - TENNIS_ALLEY);
  tennis_court_line(far_service, top + TENNIS_ALLEY, far_service, bottom - TENNIS_ALLEY);
  tennis_court_line(near_service, middle, far_service, middle);
  build_tennis_ground();
  lv_obj_t *mesh = lv_obj_create(board);
  lv_obj_remove_style_all(mesh);
  lv_obj_remove_flag(mesh, LV_OBJ_FLAG_SCROLLABLE);
  const int mesh_width = field_px(TENNIS_NET_WIDTH);
  place(mesh, (board_width() - mesh_width) / 2, 0, mesh_width, board_height());
  lv_obj_add_event_cb(mesh, draw_tennis_net, LV_EVENT_DRAW_MAIN, NULL);
}

static void build_tennis_ground(void) {
  memset(tennis_bounces, 0, sizeof tennis_bounces);
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) {
    tennis_bounce_marks[i] = chip(board, TENNIS_LINE_COLOUR, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(tennis_bounce_marks[i], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(tennis_bounce_marks[i], lv_color_hex(TENNIS_LINE_COLOUR), 0);
    lv_obj_set_style_border_width(tennis_bounce_marks[i], ui_px(TENNIS_BOUNCE_MARK_BORDER), 0);
    lv_obj_add_flag(tennis_bounce_marks[i], LV_OBJ_FLAG_HIDDEN);
    tennis_shadows[i] = chip(board, TENNIS_SHADOW_COLOUR, LV_RADIUS_CIRCLE);
    lv_obj_add_flag(tennis_shadows[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void tennis_court_line(float x1, float y1, float x2, float y2) {
  const int half = field_px(TENNIS_LINE_WIDTH) / 2;
  const int left = field_px(x1) - half;
  const int top = field_px(y1) - half;
  const int width = field_px(x2) - field_px(x1) + 2 * half;
  const int height = field_px(y2) - field_px(y1) + 2 * half;
  lv_obj_t *line = chip(board, TENNIS_LINE_COLOUR, 0);
  lv_obj_set_style_bg_opa(line, TENNIS_LINE_OPA, 0);
  place(line, left, top, width, height);
}

static void draw_tennis_net(lv_event_t *event) {
  lv_obj_t *mesh = lv_event_get_current_target(event);
  lv_layer_t *layer = lv_event_get_layer(event);
  lv_area_t area;
  lv_obj_get_coords(mesh, &area);
  const int post = field_px(TENNIS_NET_POST);
  const lv_area_t cords = {area.x1, area.y1 + post, area.x2, area.y2 - post};
  draw_tennis_net_shadow(layer, &cords);
  draw_tennis_net_mesh(layer, &cords);
  draw_tennis_net_tape(layer, &cords);
  draw_tennis_net_post(layer, &area, area.y1);
  draw_tennis_net_post(layer, &area, area.y2 - post + 1);
}

static void draw_tennis_net_shadow(lv_layer_t *layer, const lv_area_t *cords) {
  lv_draw_rect_dsc_t shadow;
  lv_draw_rect_dsc_init(&shadow);
  shadow.bg_color = lv_color_hex(TENNIS_NET_SHADOW_COLOUR);
  shadow.bg_opa = TENNIS_NET_SHADOW_OPA;
  lv_draw_rect(layer, &shadow, cords);
}

static void draw_tennis_net_mesh(lv_layer_t *layer, const lv_area_t *cords) {
  lv_draw_line_dsc_t cord;
  lv_draw_line_dsc_init(&cord);
  cord.color = lv_color_hex(TENNIS_LINE_COLOUR);
  cord.opa = TENNIS_MESH_OPA;
  cord.width = 1;
  const int gap = field_px(TENNIS_MESH_GAP);
  const int width = lv_area_get_width(cords);
  for (int y = cords->y1; y + width <= cords->y2; y += gap) {
    cord.p1 = (lv_point_precise_t){cords->x1, y};
    cord.p2 = (lv_point_precise_t){cords->x2, y + width};
    lv_draw_line(layer, &cord);
    cord.p1 = (lv_point_precise_t){cords->x2, y};
    cord.p2 = (lv_point_precise_t){cords->x1, y + width};
    lv_draw_line(layer, &cord);
  }
}

static void draw_tennis_net_tape(lv_layer_t *layer, const lv_area_t *cords) {
  lv_draw_rect_dsc_t tape;
  lv_draw_rect_dsc_init(&tape);
  tape.bg_color = lv_color_hex(TENNIS_LINE_COLOUR);
  tape.bg_opa = LV_OPA_COVER;
  const int centre = (cords->x1 + cords->x2) / 2;
  const lv_area_t band = {centre - TENNIS_TAPE_PX / 2, cords->y1,
    centre - TENNIS_TAPE_PX / 2 + TENNIS_TAPE_PX - 1, cords->y2};
  lv_draw_rect(layer, &tape, &band);
}

static void draw_tennis_net_post(lv_layer_t *layer, const lv_area_t *area, int top) {
  lv_draw_rect_dsc_t post;
  lv_draw_rect_dsc_init(&post);
  post.bg_color = lv_color_hex(TENNIS_POST_COLOUR);
  post.bg_opa = LV_OPA_COVER;
  post.radius = ui_px(TENNIS_POST_RADIUS);
  const int size = field_px(TENNIS_NET_POST);
  const lv_area_t square = {area->x1, top, area->x2, top + size - 1};
  lv_draw_rect(layer, &post, &square);
}

static void draw_tennis(int elapsed_ms) {
  count_down(&recoil_ms[TENNIS_PLAYER], elapsed_ms);
  count_down(&recoil_ms[TENNIS_COMPUTER], elapsed_ms);
  draw_smash_glow(elapsed_ms);
  draw_tennis_paddle(tennis_player, TENNIS_PLAYER, tennis.player_y);
  draw_tennis_paddle(tennis_computer, TENNIS_COMPUTER, tennis.computer_y);
  draw_swing();
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) {
    const struct tennis_ball *ball = &tennis.balls[i];
    if (i >= tennis.ball_count) {
      hide_tennis_ball(i);
      continue;
    }
    draw_tennis_ball(i, ball);
    draw_bounce_mark(i, ball, elapsed_ms);
    draw_trail(i, ball, elapsed_ms);
  }
}

static void draw_tennis_ball(int index, const struct tennis_ball *ball) {
  const float height = tennis_ball_height(ball);
  const int step = tennis_ball_size_step(height);
  const float scale = tennis_ball_scale(ball) * tennis_ball_size_scale(step);
  const float across = ball->power ? scale * TENNIS_POWER_STRETCH : scale;
  const uint32_t colour = ball->power ? TENNIS_POWER_COLOUR : TENNIS_BALL_COLOUR;
  lv_obj_t *shown = tennis_balls[index];
  lv_obj_remove_flag(shown, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_color(shown, lv_color_hex(colour), 0);
  lv_obj_set_style_radius(shown,
    (int)lroundf(ui_px(TENNIS_BALL_RADIUS) * tennis_ball_size_scale(step)), 0);
  const struct box cell = {field_px(ball->x), field_px(ball->y), field_px(TENNIS_BALL_SIZE),
    field_px(TENNIS_BALL_SIZE)};
  place_stretched(shown, cell, across, scale);
  draw_tennis_shadow(index, ball, height);
}

static void draw_tennis_shadow(int index, const struct tennis_ball *ball, float height) {
  const float lift = fminf(height / TENNIS_ARC_PEAK, 1.0f);
  const float slant = height * TENNIS_SHADOW_SLANT;
  const float size = tennis_ball_scale(ball) * (1.0f - TENNIS_SHADOW_SHRINK * lift);
  const lv_opa_t opa = (lv_opa_t)lroundf(TENNIS_SHADOW_OPA -
    (TENNIS_SHADOW_OPA - TENNIS_SHADOW_HIGH_OPA) * lift);
  lv_obj_t *shadow = tennis_shadows[index];
  lv_obj_remove_flag(shadow, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_opa(shadow, opa, 0);
  const struct box cell = {field_px(ball->x + slant), field_px(ball->y + slant),
    field_px(TENNIS_BALL_SIZE), field_px(TENNIS_BALL_SIZE)};
  place_stretched(shadow, cell, size, size);
}

static void draw_bounce_mark(int index, const struct tennis_ball *ball, int elapsed_ms) {
  struct tennis_bounce *bounce = &tennis_bounces[index];
  const int bounces = tennis_ball_bounces(ball);
  if (bounces > bounce->bounces) {
    bounce->x = ball->x;
    bounce->y = ball->y;
    bounce->left_ms = TENNIS_BOUNCE_MARK_MS;
  }
  bounce->bounces = bounces;
  lv_obj_t *mark = tennis_bounce_marks[index];
  if (!count_down(&bounce->left_ms, elapsed_ms)) {
    lv_obj_add_flag(mark, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const float spread = ease_out(1.0f - (float)bounce->left_ms / TENNIS_BOUNCE_MARK_MS);
  const float size = 1.0f + TENNIS_BOUNCE_MARK_GROWTH * spread;
  lv_obj_remove_flag(mark, LV_OBJ_FLAG_HIDDEN);
  const lv_opa_t opa = (lv_opa_t)lroundf(TENNIS_BOUNCE_MARK_OPA * (1.0f - spread));
  lv_obj_set_style_border_opa(mark, opa, 0);
  const struct box cell = {field_px(bounce->x), field_px(bounce->y), field_px(TENNIS_BALL_SIZE),
    field_px(TENNIS_BALL_SIZE)};
  place_stretched(mark, cell, size, size);
}

static void hide_tennis_ball(int index) {
  lv_obj_add_flag(tennis_balls[index], LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(tennis_shadows[index], LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(tennis_bounce_marks[index], LV_OBJ_FLAG_HIDDEN);
  hide_trail(index);
}

static void draw_swing(void) {
  const int swing_ms = tennis.swing_ms;
  const int dimmed = swing_missed && tennis_swing_resting(&tennis) &&
    swing_ms > TENNIS_SWING_WINDOW_MS;
  lv_obj_set_style_bg_opa(tennis_player, dimmed ? TENNIS_MISSED_OPA : LV_OPA_COVER, 0);
  if (swing_ms >= TENNIS_LUNGE_MS) return;
  const float reach = TENNIS_LUNGE_UNITS * sinf(3.14159265f * (float)swing_ms / TENNIS_LUNGE_MS);
  lv_obj_set_x(tennis_player, field_px(TENNIS_PADDLE_INSET + reach));
}

static void draw_trail(int index, const struct tennis_ball *ball, int elapsed_ms) {
  struct tennis_trail *path = &tennis_paths[index];
  if (elapsed_ms > 0) {
    memmove(path->x + 1, path->x, sizeof path->x - sizeof path->x[0]);
    memmove(path->y + 1, path->y, sizeof path->y - sizeof path->y[0]);
    path->x[0] = ball->x;
    path->y[0] = ball->y;
    if (path->filled < TENNIS_TRAIL_FRAMES) path->filled++;
  }
  const int shown = ball->curve_direction && tennis_ball_in_play(ball);
  for (int t = 0; t < TENNIS_TRAIL_CHIPS; t++) {
    const int back = (t + 1) * TENNIS_TRAIL_FRAMES / TENNIS_TRAIL_CHIPS - 1;
    lv_obj_t *trail = tennis_trails[index][t];
    if (!shown || back >= path->filled) {
      lv_obj_add_flag(trail, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(trail, LV_OBJ_FLAG_HIDDEN);
    const struct box cell = {field_px(path->x[back]), field_px(path->y[back]),
      field_px(TENNIS_BALL_SIZE), field_px(TENNIS_BALL_SIZE)};
    const float size = t ? TENNIS_TRAIL_FAR_SIZE : TENNIS_TRAIL_NEAR_SIZE;
    place_stretched(trail, cell, size, size);
  }
}

static void hide_trail(int index) {
  for (int t = 0; t < TENNIS_TRAIL_CHIPS; t++) {
    lv_obj_add_flag(tennis_trails[index][t], LV_OBJ_FLAG_HIDDEN);
  }
}

static void draw_smash_glow(int elapsed_ms) {
  count_down(&smash_glow_ms, elapsed_ms);
  const uint32_t colour = smash_glow_ms ? TENNIS_POWER_COLOUR : TENNIS_PLAYER_COLOUR;
  lv_obj_set_style_bg_color(tennis_player, lv_color_hex(colour), 0);
}

static void draw_tennis_paddle(lv_obj_t *paddle, enum tennis_side side, float top) {
  const float push = (float)recoil_ms[side] / TENNIS_RECOIL_MS;
  const float recoil = TENNIS_RECOIL_UNITS * push * push;
  const float left = side == TENNIS_PLAYER ? TENNIS_PADDLE_INSET - recoil
    : TENNIS_WIDTH - TENNIS_PADDLE_INSET - TENNIS_PADDLE_WIDTH + recoil;
  place(paddle, field_px(left), field_px(top), field_px(TENNIS_PADDLE_WIDTH),
    field_px(TENNIS_PADDLE_HEIGHT));
}

static float tennis_ball_scale(const struct tennis_ball *ball) {
  if (ball->away_ms > 0 || ball->serve_wait_ms <= 0) return 1.0f;
  return ease_spring(progress(TENNIS_SERVE_WAIT_MS - ball->serve_wait_ms, TENNIS_BALL_SPRING_MS));
}

static void tennis_sound(enum tennis_event event) {
  cue_tennis_event(event);
  if (event == TENNIS_SERVE) play_sound("serve");
  if (event == TENNIS_WALL) play_sound("wall");
  if (event == TENNIS_SMASH) {
    swing_missed = 0;
    smash_glow_ms = TENNIS_SMASH_GLOW_MS;
    show_smashes_left();
  }
  if (event == TENNIS_HIT || event == TENNIS_SMASH) {
    play_sound(event == TENNIS_SMASH ? "smash" : "hit");
    recoil_ms[tennis.last_hit] = TENNIS_RECOIL_MS;
  }
  if (event == TENNIS_POINT) {
    play_sound(tennis.last_point == TENNIS_PLAYER ? "point" : "lose");
    update_score();
  }
  if (event != TENNIS_WON) return;
  update_score();
  if (tennis.winner == TENNIS_PLAYER) {
    win_stage();
    return;
  }
  play_sound("lose");
  end_after(LAST_BALL_END_MS, 0, tennis.run_points);
}

static void build_bricks(void) {
  size_board();
  bricks_start(&bricks);
  for (int i = 0; i < BRICKS_COUNT; i++) {
    shown_brick_colours[i] = brick_colour(&bricks, i);
    brick_chips[i] = chip(board, shown_brick_colours[i], ui_px(BRICKS_CHIP_RADIUS_PX));
    place(brick_chips[i], field_px(bricks_brick_x(i % BRICKS_COLUMNS)),
      field_px(bricks_brick_y(i / BRICKS_COLUMNS)), field_px(bricks_brick_width()),
      field_px(BRICKS_BRICK_HEIGHT));
  }
  for (int slot = 0; slot < BRICK_BREAK_SLOTS; slot++) {
    for (int i = 0; i < BRICKS_BREAK_PIECES; i++) {
      brick_break_pieces[slot][i] = chip(board, COLOUR_TEXT_1, ui_px(BRICKS_CHIP_RADIUS_PX));
      lv_obj_add_flag(brick_break_pieces[slot][i], LV_OBJ_FLAG_HIDDEN);
    }
    brick_break_ms[slot] = 0;
  }
  bricks_paddle = chip(board, COLOUR_TEXT_1, ui_px(BRICKS_PADDLE_RADIUS_PX));
  for (int i = 0; i < BRICKS_BALLS_MAX; i++) {
    bricks_balls[i] = chip(board, COLOUR_PRIMARY, ui_px(BRICKS_BALL_RADIUS_PX));
  }
  wall_settled = 0;
  wall_shown_age = -1;
  draw_bricks(0);
}

static void draw_bricks(int elapsed_ms) {
  draw_wall(elapsed_ms);
  draw_bricks_paddle();
  count_down(&squash_ms, elapsed_ms);
  for (int i = 0; i < BRICKS_BALLS_MAX; i++) {
    const struct bricks_ball *ball = &bricks.balls[i];
    if (!bricks_ball_shown(i)) {
      lv_obj_add_flag(bricks_balls[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(bricks_balls[i], LV_OBJ_FLAG_HIDDEN);
    place_scaled(bricks_balls[i], field_px(ball->x), field_px(ball->y),
      field_px(BRICKS_BALL_SIZE), field_px(BRICKS_BALL_SIZE), bricks_ball_scale(ball));
  }
}

static int bricks_ball_shown(int index) {
  if (index >= bricks.ball_count) return 0;
  return bricks.balls[index].live || bricks.wall_ms > 0;
}

static void draw_wall(int elapsed_ms) {
  for (int i = 0; i < BRICKS_COUNT; i++) {
    const int empty = bricks.kinds[i] == BRICKS_EMPTY;
    const uint32_t colour = empty ? HIDDEN_BRICK : brick_colour(&bricks, i);
    if (colour == shown_brick_colours[i]) continue;
    const int breaking = empty && shown_brick_colours[i] != HIDDEN_BRICK;
    if (breaking) start_brick_break(i, shown_brick_colours[i]);
    shown_brick_colours[i] = colour;
    if (empty) continue;
    lv_obj_set_style_bg_color(brick_chips[i], lv_color_hex(colour), 0);
    lv_obj_set_style_bg_opa(brick_chips[i], LV_OPA_COVER, 0);
    lv_obj_remove_flag(brick_chips[i], LV_OBJ_FLAG_HIDDEN);
  }
  if (bricks.wall_ms > 0 && wall_settled) {
    wall_settled = 0;
    wall_shown_age = -1;
  }
  spring_wall();
  break_bricks(elapsed_ms);
}

static void spring_wall(void) {
  if (wall_settled) return;
  const int age = BRICKS_WALL_MS - bricks.wall_ms;
  lv_area_t moved = {0, 0, -1, -1};
  lv_display_t *display = lv_obj_get_display(board);
  lv_display_enable_invalidation(display, false);
  for (int i = 0; i < BRICKS_COUNT; i++) {
    const int column = i % BRICKS_COLUMNS;
    const int row = i / BRICKS_COLUMNS;
    const int from_middle = abs(2 * column - (BRICKS_COLUMNS - 1)) / 2;
    const int delay = from_middle * BRICKS_COLUMN_DELAY_MS + row * BRICKS_ROW_DELAY_MS;
    const float t = progress(age - delay, BRICKS_SPRING_MS);
    const int still = wall_shown_age >= 0 && t == progress(wall_shown_age - delay, BRICKS_SPRING_MS);
    if (still) continue;
    const float spring = ease_back(t);
    place_brick(i, fminf(spring, 1.0f), spring);
    join_brick_slot(&moved, column, row);
  }
  lv_display_enable_invalidation(display, true);
  if (moved.x2 >= moved.x1) lv_obj_invalidate_area(board, &moved);
  wall_shown_age = age;
  wall_settled = bricks.wall_ms <= 0;
}

static void join_brick_slot(lv_area_t *moved, int column, int row) {
  lv_area_t board_area;
  lv_obj_get_coords(board, &board_area);
  const lv_area_t slot = {
    board_area.x1 + field_px(bricks_brick_x(column) - BRICKS_GAP),
    board_area.y1 + field_px(bricks_brick_y(row) - BRICKS_GAP),
    board_area.x1 + field_px(bricks_brick_x(column) + bricks_brick_width() + BRICKS_GAP),
    board_area.y1 + field_px(bricks_brick_y(row) + BRICKS_BRICK_HEIGHT + BRICKS_GAP),
  };
  if (moved->x2 < moved->x1) {
    *moved = slot;
    return;
  }
  moved->x1 = LV_MIN(moved->x1, slot.x1);
  moved->y1 = LV_MIN(moved->y1, slot.y1);
  moved->x2 = LV_MAX(moved->x2, slot.x2);
  moved->y2 = LV_MAX(moved->y2, slot.y2);
}

static void place_brick(int index, float across, float down) {
  const int column = index % BRICKS_COLUMNS;
  const int row = index / BRICKS_COLUMNS;
  const struct box cell = {field_px(bricks_brick_x(column)), field_px(bricks_brick_y(row)),
    field_px(bricks_brick_width()), field_px(BRICKS_BRICK_HEIGHT)};
  place_stretched(brick_chips[index], cell, across, down);
}

static void start_brick_break(int index, uint32_t colour) {
  const int slot = next_brick_break;
  next_brick_break = (next_brick_break + 1) % BRICK_BREAK_SLOTS;
  brick_break_ms[slot] = BRICKS_BREAK_MS;
  brick_break_at[slot] = index;
  brick_break_colours[slot] = colour;
  lv_obj_add_flag(brick_chips[index], LV_OBJ_FLAG_HIDDEN);
  draw_brick_break(slot);
}

static void break_bricks(int elapsed_ms) {
  for (int slot = 0; slot < BRICK_BREAK_SLOTS; slot++) {
    if (!brick_break_ms[slot]) continue;
    if (count_down(&brick_break_ms[slot], elapsed_ms)) draw_brick_break(slot);
    else hide_brick_break(slot);
  }
}

static void draw_brick_break(int slot) {
  const int index = brick_break_at[slot];
  const int frame = bricks_break_frame(brick_break_ms[slot], BRICKS_BREAK_DRAWN_FRAMES);
  const lv_color_t base = lv_color_hex(brick_break_colours[slot]);
  const lv_color_t colour = frame ? base
    : lv_color_mix(lv_color_white(), base, BRICKS_BREAK_FLASH_SHARE);
  const float x = bricks_brick_x(index % BRICKS_COLUMNS);
  const float y = bricks_brick_y(index / BRICKS_COLUMNS);
  const float width = bricks_brick_width();
  for (int i = 0; i < BRICKS_BREAK_PIECES; i++) {
    const struct bricks_break_piece *piece = &bricks_break_pieces[frame][i];
    lv_obj_t *chip_piece = brick_break_pieces[slot][i];
    if (piece->width <= 0.0f) {
      lv_obj_add_flag(chip_piece, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_set_style_bg_color(chip_piece, colour, 0);
    place(chip_piece, field_px(x + piece->x * width), field_px(y + piece->y * BRICKS_BRICK_HEIGHT),
      field_px(piece->width * width), field_px(piece->height * BRICKS_BRICK_HEIGHT));
    lv_obj_remove_flag(chip_piece, LV_OBJ_FLAG_HIDDEN);
  }
}

static void hide_brick_break(int slot) {
  for (int i = 0; i < BRICKS_BREAK_PIECES; i++) {
    lv_obj_add_flag(brick_break_pieces[slot][i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void draw_bricks_paddle(void) {
  const float push = (float)squash_ms / SQUASH_MS;
  const float squash = push * push;
  const float height = BRICKS_PADDLE_HEIGHT * (1.0f - SQUASH_DEPTH * squash);
  const float width = bricks.paddle_width * (1.0f + SQUASH_SPREAD * squash);
  const float left = bricks.paddle_x - (width - bricks.paddle_width) / 2;
  place(bricks_paddle, field_px(left), field_px(BRICKS_PADDLE_Y + BRICKS_PADDLE_HEIGHT - height),
    field_px(width), field_px(height));
}

static float bricks_ball_scale(const struct bricks_ball *ball) {
  if (bricks.over) return 1.0f;
  if (bricks.wall_ms > 0) return 0.0f;
  if (bricks.away_ms > 0 && bricks.next_wall) {
    return 1.0f - progress(BRICKS_CLEARED_AWAY_MS - bricks.away_ms, POP_MS);
  }
  if (bricks.away_ms > 0 || ball->launch_wait_ms <= 0) return 1.0f;
  return ease_spring(progress(BRICKS_LAUNCH_WAIT_MS - ball->launch_wait_ms, BALL_SPRING_MS));
}

static void bricks_sound(enum bricks_event event) {
  if (event == BRICKS_NOTHING) return;
  cue_bricks_event(event);
  static const char *const names[] = {
    "", "serve", "wall", "hit", "wall", "brick", "lose", "point", "",
  };
  if (event == BRICKS_HIT) squash_ms = SQUASH_MS;
  if (event == BRICKS_SERVE || event == BRICKS_GAME_OVER) {
    light_lives(bricks_start_lives(), bricks.lives);
  }
  if (event != BRICKS_GAME_OVER) play_sound(names[event]);
  update_score();
  if (event != BRICKS_GAME_OVER) return;
  if (bricks.won) {
    win_stage();
    return;
  }
  play_sound("lose");
  end_after(LAST_BALL_END_MS, 0, bricks.score);
}

static uint32_t brick_colour(const struct bricks_game *game, int index) {
  if (game->kinds[index] == BRICKS_ORANGE) return COLOUR_BRAND_ORANGE;
  if (game->kinds[index] == BRICKS_BLUE) return COLOUR_BRAND_BLUE;
  if (game->hits_left[index] >= bricks_gold_hits(game->round)) return COLOUR_BRAND_YELLOW;
  return game->hits_left[index] > 1 ? BRICKS_HALF_HIT_GOLD : BRICKS_DIM_GOLD;
}

static void build_runner(void) {
  size_board();
  runner_board_ready = 0;
  runner_hero = NULL;
  runner_backdrop_shown = 0;
  runner_sky_band = NULL;
  runner_skyline_band = NULL;
  runner_start(&runner, lv_tick_get() | 1);
  runner_beam_in(&runner);
  runner.best_metres = runner_bests[current_level()];
  for (int i = 0; i < RUNNER_FAR_SLOTS; i++) {
    runner_far[i] = chip(board, COLOUR_SURFACE_2, LV_RADIUS_CIRCLE);
    runner_far_themes[i] = RUNNER_NO_THEME;
    runner_far_lit[i] = 0;
  }
  runner_far_wave_ms = -1;
  runner_post = chip(board, COLOUR_PRIMARY, ui_px(2));
  runner_post_cap = chip(board, COLOUR_BRAND_YELLOW, ui_px(4));
  runner_flag_pole = chip(board, COLOUR_SURFACE_3, ui_px(2));
  lv_obj_set_style_bg_color(runner_flag_pole, lv_color_hex(RUNNER_FLAG_POLE_COLOUR), 0);
  for (int i = 0; i < RUNNER_FLAG_PARTS; i++) {
    runner_flag_parts[i] = chip(board, COLOUR_BRAND_YELLOW, ui_px(2));
    lv_obj_add_flag(runner_flag_parts[i], LV_OBJ_FLAG_HIDDEN);
  }
  runner_flag_wave_ms = 0;
  for (int i = 0; i < RUNNER_GROUND_SLOTS; i++) {
    runner_ground[i] = chip(board, COLOUR_SURFACE_3, ui_px(8));
  }
  for (int i = 0; i < RUNNER_PLATFORMS; i++) {
    runner_platforms[i] = chip(board, COLOUR_SURFACE_3, ui_px(8));
    lv_obj_add_flag(runner_platforms[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < RUNNER_ROPES; i++) {
    runner_ropes[i] = lv_line_create(board);
    lv_obj_remove_style_all(runner_ropes[i]);
    lv_obj_set_style_line_color(runner_ropes[i], lv_color_hex(COLOUR_TEXT_2), 0);
    lv_obj_set_style_line_width(runner_ropes[i], field_px(RUNNER_ROPE_WIDTH), 0);
    lv_obj_set_style_line_rounded(runner_ropes[i], true, 0);
    lv_obj_add_flag(runner_ropes[i], LV_OBJ_FLAG_HIDDEN);
    runner_rope_knots[i] = chip(board, COLOUR_SURFACE_3, LV_RADIUS_CIRCLE);
    lv_obj_add_flag(runner_rope_knots[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < RUNNER_SPRING_SLOTS; i++) {
    runner_spring_bases[i] = chip(board, COLOUR_SURFACE_3, ui_px(3));
    runner_springs[i] = chip(board, COLOUR_PRIMARY, ui_px(4));
    lv_obj_set_style_bg_opa(runner_springs[i], RUNNER_SPRING_OPA, 0);
  }
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    runner_pickups[i] = chip(board, COLOUR_BRAND_YELLOW, ui_px(4));
    runner_pickup_kinds[i] = RUNNER_YELLOW_CHIP;
  }
  for (int i = 0; i < RUNNER_BAR_SLOTS; i++) {
    runner_bars[i] = chip(board, COLOUR_BRAND_ORANGE, ui_px(6));
  }
  for (int i = 0; i < RUNNER_STACK_SLOTS; i++) {
    runner_stacks[i] = chip(board, COLOUR_BRAND_BLUE, ui_px(6));
  }
  build_runner_movers();
  runner_beam_glow = runner_beam_part(COLOUR_PRIMARY);
  runner_beam_core = runner_beam_part(COLOUR_TEXT_1);
  runner_beam_level = -1;
  runner_flash_level = -1;
  runner_body = chip(board, COLOUR_PRIMARY, ui_px(7));
  for (int i = 0; i < RUNNER_BURST_PIECES; i++) {
    runner_burst[i] = chip(board, COLOUR_PRIMARY, ui_px(3));
    lv_obj_add_flag(runner_burst[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < 2; i++) {
    runner_dust[i] = chip(board, COLOUR_SURFACE_3, ui_px(2));
    lv_obj_add_flag(runner_dust[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < RUNNER_POPS; i++) {
    runner_pops[i] = ui_text(board, ui_fonts.section, COLOUR_TEXT_1, "");
    lv_obj_add_flag(runner_pops[i], LV_OBJ_FLAG_HIDDEN);
    runner_pop_ms[i] = 0;
  }
  build_runner_sky();
  build_runner_stars();
  runner_burst_ms = 0;
  runner_burst_pieces = RUNNER_BURST_PIECES;
  runner_lives_lost = 0;
  runner_blink_ms = 0;
  runner_spring_ms = 0;
  runner_flag_pop_ms = 0;
  runner_dust_ms = 0;
  runner_beam_shock_ms = 0;
  runner_sparkle_ms = 0;
  runner_kick_ms = 0;
  runner_glow_ms = 0;
  runner_glowing = -1;
  runner_board_ready = 1;
  show_runner_backdrop();
  show_runner_art();
  draw_runner(0);
  play_sound("serve");
}

static void runner_key(void) {
  if (ending_ms) return;
  if (board_in_child) {
    board_handlers.key_board(UI_KEY_OK, UI_BOARD_KEY_PRESSED, press_sends_release);
    return;
  }
  runner_sound(runner_press(&runner));
}

static void runner_sound(unsigned events) {
  if (!events) return;
  cue_runner_events(events);
  if (events & RUNNER_LAND) squash_ms = SQUASH_MS;
  if (events & RUNNER_LIFE_LOST) {
    runner_lives_lost++;
    note_idle_crash();
    runner_burst_pieces = RUNNER_BURST_PIECES;
    start_runner_burst();
    play_sound("lose");
  } else {
    if (events & RUNNER_JUMP) play_sound("jump");
    if (events & RUNNER_AIR_JUMP) play_sound("hop");
    if (events & RUNNER_CHIP_TAKEN) play_sound("chip");
    if (events & RUNNER_LIFE_GAINED) play_sound("life");
    else if (events & RUNNER_MILESTONE) play_sound("point");
  }
  runner_moments(events);
  if (events & RUNNER_GAME_OVER) runner_shown_score = runner.score;
  if (events & RUNNER_SCORE_FULL) fill_runner_score();
  update_score();
  if (events & RUNNER_LIFE_GAINED) pop_life();
  if (events & RUNNER_GAME_OVER) end_after(RUNNER_END_MS, 0, runner.score);
}

static void runner_moments(unsigned events) {
  if (events & RUNNER_SPRUNG) {
    runner_spring_ms = RUNNER_SPRING_SQUASH_MS + RUNNER_SPRING_STAND_MS;
    play_sound("jump");
  }
  if (events & (RUNNER_CATCH | RUNNER_SHIELD_TAKEN)) play_sound("hop");
  if (events & (RUNNER_CHIP_TAKEN | RUNNER_SHIELD_TAKEN) && runner_hero) {
    runner_sparkle_ms = RUNNER_SPARKLE_MS;
  }
  if (events & (RUNNER_CRASH | RUNNER_FALL)) runner_kick_ms = RUNNER_KICK_MS;
  if (events & RUNNER_SHIELD_BROKEN) {
    break_shield_mark();
    runner_burst_pieces = RUNNER_BREAK_PIECES;
    runner_burst_colour = RUNNER_SHIELD_COLOUR;
    start_runner_burst();
    play_sound("wall");
  }
  if (events & RUNNER_LAND && runner.fell >= RUNNER_DUST_FALL) runner_dust_ms = RUNNER_DUST_MS;
  if (events & RUNNER_BOUNCE) {
    runner_burst_pieces = RUNNER_BREAK_PIECES;
    runner_burst_colour = COLOUR_BRAND_BLUE;
    start_runner_burst();
    start_runner_points_pop(runner.last_points, COLOUR_BRAND_YELLOW);
    play_sound("hop");
  }
  if (events & RUNNER_PORTAL) {
    runner_pass_ms = RUNNER_PASS_MS;
    play_sound("serve");
  }
  if (events & RUNNER_BEAM_START) play_sound("serve");
  if (events & RUNNER_BEAM_LANDED) {
    squash_ms = SQUASH_MS;
    runner_dust_ms = RUNNER_DUST_MS;
    runner_beam_shock_ms = RUNNER_SHOCK_MS;
    play_sound("hop");
  }
  if (events & RUNNER_SCORE_FULL) {
    runner_burst_pieces = RUNNER_BREAK_PIECES;
    runner_burst_colour = COLOUR_BRAND_YELLOW;
    start_runner_burst();
  }
  if (events & RUNNER_ZONE) {
    start_runner_wave();
    play_sound("point");
  }
  if (events & RUNNER_CHIP_TAKEN) {
    const int top = runner.last_points >= RUNNER_CHIP_POINTS * RUNNER_STREAK_TOP;
    start_runner_points_pop(runner.last_points, top ? COLOUR_BRAND_YELLOW : COLOUR_TEXT_1);
  }
  if (events & RUNNER_DECK_BONUS) {
    start_runner_points_pop(runner.last_bonus, COLOUR_BRAND_YELLOW);
    play_sound("point");
  }
  if (events & RUNNER_BEST_PASSED) {
    char text[SCORE_TEXT];
    group_digits(runner.best_metres, text, sizeof text);
    start_runner_pop(RUNNER_BEST_POP, text, COLOUR_BRAND_YELLOW);
    runner_flag_pop_ms = RUNNER_FLAG_POP_MS;
    play_sound("point");
  }
  if (events & RUNNER_GAME_OVER) keep_runner_distance();
}

static void start_runner_pop(int slot, const char *text, uint32_t colour) {
  lv_label_set_text(runner_pops[slot], text);
  lv_obj_set_style_text_color(runner_pops[slot], lv_color_hex(colour), 0);
  lv_obj_remove_flag(runner_pops[slot], LV_OBJ_FLAG_HIDDEN);
  runner_pop_ms[slot] = RUNNER_POP_MS;
  const float above = slot == RUNNER_BEST_POP ? RUNNER_FLAG_HEIGHT + RUNNER_FLAG_REACH / 2 : 0;
  const float tall = runner_hero ? RUNNER_HERO_TALL : RUNNER_SIZE;
  runner_pop_height[slot] = fmaxf(runner.height + tall, above);
}

static void start_runner_points_pop(int points, uint32_t colour) {
  char number[SCORE_TEXT];
  char text[SCORE_TEXT];
  group_digits(points, number, sizeof number);
  snprintf(text, sizeof text, "+%s", number);
  start_runner_pop(RUNNER_CHIP_POP, text, colour);
}

static int runner_life_slots(void) {
  if (game_difficulty_free_play()) return unlimited_slots();
  return lives_slots(runner_start_lives(), runner.lives);
}

static void draw_runner(int elapsed_ms) {
  draw_runner_stars(elapsed_ms);
  draw_runner_sky();
  draw_runner_scenery(elapsed_ms);
  draw_runner_post();
  draw_runner_flag(elapsed_ms);
  count_down(&runner_kick_ms, elapsed_ms);
  draw_runner_ground();
  draw_runner_platforms();
  draw_runner_springs(elapsed_ms);
  draw_runner_ropes();
  draw_runner_pickups();
  draw_runner_hazards();
  draw_runner_flyers();
  draw_runner_portal(elapsed_ms);
  draw_runner_beam(elapsed_ms);
  draw_runner_body(elapsed_ms);
  draw_runner_burst(elapsed_ms);
  draw_runner_dust(elapsed_ms);
  draw_runner_pops(elapsed_ms);
  draw_runner_art(elapsed_ms);
}

enum sky_kind { SKY_SLAB, SKY_MID, SKY_TOWER, SKY_SPIRE, SKY_LOW, SKY_KINDS };

struct sky_size {
  float narrowest;
  float widest;
  float lowest;
  float highest;
};

static const struct sky_size sky_sizes[SKY_KINDS] = {
  [SKY_SLAB] = {44.0f, 68.0f, 30.0f, 54.0f},
  [SKY_MID] = {26.0f, 40.0f, 56.0f, 100.0f},
  [SKY_TOWER] = {16.0f, 24.0f, 90.0f, 160.0f},
  [SKY_SPIRE] = {12.0f, 16.0f, 120.0f, 180.0f},
  [SKY_LOW] = {70.0f, 100.0f, 14.0f, 24.0f},
};

static const uint8_t sky_theme_kinds[RUNNER_THEMES][RUNNER_SKY_KINDS] = {
  [RUNNER_NO_THEME] = {SKY_SLAB, SKY_MID, SKY_TOWER},
  [RUNNER_HIGH_ROAD] = {SKY_TOWER, SKY_SPIRE, SKY_MID},
  [RUNNER_SWARM] = {SKY_MID, SKY_SLAB, SKY_LOW},
  [RUNNER_ISLANDS] = {SKY_LOW, SKY_SLAB, SKY_LOW},
  [RUNNER_DOORS] = {SKY_MID, SKY_TOWER, SKY_SLAB},
  [RUNNER_CLASSIC] = {SKY_SLAB, SKY_MID, SKY_TOWER},
};

static void build_runner_sky(void) {
  const lv_color_t shade = lv_color_mix(lv_color_hex(COLOUR_SURFACE_2),
    lv_color_hex(COLOUR_SURFACE_1), RUNNER_SKY_SHADE);
  for (int i = 0; i < RUNNER_SKY_SLOTS; i++) {
    runner_sky[i] = chip(board, COLOUR_SURFACE_2, ui_px(4));
    lv_obj_set_style_bg_color(runner_sky[i], shade, 0);
    lv_obj_set_style_bg_grad_color(runner_sky[i], shade, 0);
    lv_obj_set_style_bg_grad_dir(runner_sky[i], LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_stop(runner_sky[i], RUNNER_SKY_FADE_FROM, 0);
    lv_obj_add_flag(runner_sky[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_to_index(runner_sky[i], 0);
    runner_sky_themes[i] = RUNNER_NO_THEME;
    runner_sky_colours[i] = 0;
  }
  runner_sky_base = 0;
}

static void draw_runner_sky(void) {
  if (runner_backdrop_shown) return;
  const float scroll = runner.scenery / 2;
  const int base = (int)(scroll / RUNNER_SKY_SPACING);
  theme_new_sky_tiles(base);
  const float offset = fmodf(scroll, RUNNER_SKY_SPACING);
  for (int i = 0; i < RUNNER_SKY_SLOTS; i++) {
    const int tile = base + i;
    const uint32_t hash = runner_tile_hash(tile);
    if (hash % RUNNER_SKY_GAP_SHARE == 0) {
      lv_obj_add_flag(runner_sky[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    const struct sky_size *size = &sky_sizes[sky_kind_at(tile)];
    const float width = size->narrowest + (size->widest - size->narrowest) *
      (float)(hash / 7 % 100) / 100.0f;
    const float height = size->lowest + (size->highest - size->lowest) *
      (float)(hash / 700 % 100) / 100.0f;
    const float left = RUNNER_SKY_SPACING * (float)i - offset + (float)(hash / 70000 % 110);
    const int theme = runner_sky_themes[tile % RUNNER_SKY_SLOTS];
    const lv_color_t colour = runner_layer_colour(lv_color_mix(lv_color_hex(COLOUR_SURFACE_2),
      lv_color_hex(COLOUR_SURFACE_1), RUNNER_SKY_SHADE), theme);
    colour_runner_building(i, colour);
    lv_obj_remove_flag(runner_sky[i], LV_OBJ_FLAG_HIDDEN);
    const float tall = height * RUNNER_BACKDROP_GROW;
    place_field_chip(runner_sky[i], left, ground_top(tall), width * RUNNER_BACKDROP_GROW,
      tall + RUNNER_SKY_BEHIND);
  }
}

static void theme_new_sky_tiles(int base) {
  if (base < runner_sky_base) {
    memset(runner_sky_themes, runner.theme, sizeof runner_sky_themes);
    runner_sky_base = base;
  }
  for (int tile = runner_sky_base + RUNNER_SKY_SLOTS; tile < base + RUNNER_SKY_SLOTS; tile++) {
    runner_sky_themes[tile % RUNNER_SKY_SLOTS] = (uint8_t)runner.theme;
  }
  runner_sky_base = base;
}

static const uint32_t theme_tints[RUNNER_THEMES] = {
  [RUNNER_HIGH_ROAD] = 0x7890b0, [RUNNER_SWARM] = 0x86a070, [RUNNER_ISLANDS] = 0xb09a74,
  [RUNNER_DOORS] = 0x9a7cb0,
};

static lv_color_t runner_layer_colour(lv_color_t base, int theme) {
  if (!theme_tints[theme]) return base;
  return lv_color_mix(lv_color_hex(theme_tints[theme]), base, RUNNER_TINT_MIX);
}

static lv_color_t runner_hill_colour(int theme, int lit) {
  if (lit) return lv_color_hex(COLOUR_SURFACE_3);
  const uint32_t tint = theme_tints[theme] ? theme_tints[theme] : COLOUR_SURFACE_3;
  return lv_color_mix(lv_color_hex(tint), lv_color_hex(RUNNER_HILL_COLOUR), RUNNER_HILL_TINT);
}

static void colour_runner_building(int slot, lv_color_t colour) {
  if (lv_color_to_u32(colour) == runner_sky_colours[slot]) return;
  runner_sky_colours[slot] = lv_color_to_u32(colour);
  lv_obj_set_style_bg_color(runner_sky[slot], colour, 0);
  lv_obj_set_style_bg_grad_color(runner_sky[slot], lv_color_mix(lv_color_hex(RUNNER_HILL_COLOUR),
    colour, RUNNER_SKY_FOOT), 0);
}

struct hill_size {
  float spacing;
  float narrowest;
  float widest;
  float lowest;
  float highest;
};

static const struct hill_size hill_sizes[RUNNER_THEMES] = {
  [RUNNER_NO_THEME] = {190.0f, 50.0f, 84.0f, 20.0f, 36.0f},
  [RUNNER_HIGH_ROAD] = {190.0f, 56.0f, 90.0f, 14.0f, 22.0f},
  [RUNNER_SWARM] = {190.0f, 30.0f, 48.0f, 24.0f, 40.0f},
  [RUNNER_ISLANDS] = {200.0f, 84.0f, 120.0f, 12.0f, 18.0f},
  [RUNNER_DOORS] = {190.0f, 34.0f, 56.0f, 28.0f, 44.0f},
  [RUNNER_CLASSIC] = {190.0f, 50.0f, 84.0f, 20.0f, 36.0f},
};

static void place_runner_hill(int slot, int theme, float drift) {
  const struct hill_size *size = &hill_sizes[theme];
  const int tile = (int)(drift / size->spacing) + slot;
  const uint32_t hash = runner_tile_hash(tile + 7919);
  const float width = size->narrowest + (size->widest - size->narrowest) *
    (float)(hash / 7 % 100) / 100.0f;
  const float height = size->lowest + (size->highest - size->lowest) *
    (float)(hash / 700 % 100) / 100.0f;
  const float left = size->spacing * (float)slot - fmodf(drift, size->spacing) +
    (float)(hash / 70000 % 40);
  const float tall = height * RUNNER_BACKDROP_GROW;
  place_field_chip(runner_far[slot], left, ground_top(tall), width * RUNNER_BACKDROP_GROW,
    tall * (1 + RUNNER_HILL_SINK));
}

static int sky_kind_at(int tile) {
  const uint8_t *kinds = sky_theme_kinds[runner_sky_themes[tile % RUNNER_SKY_SLOTS]];
  const int pick = (int)(runner_tile_hash(tile) / 13 % RUNNER_SKY_KINDS);
  const int before = (int)(runner_tile_hash(tile - 1) / 13 % RUNNER_SKY_KINDS);
  return kinds[pick == before ? (pick + 1) % RUNNER_SKY_KINDS : pick];
}

static uint32_t runner_tile_hash(int tile) {
  uint32_t hash = (uint32_t)tile * 2654435761u;
  hash ^= hash >> 15;
  hash *= 2246822519u;
  hash ^= hash >> 13;
  return hash;
}

static void draw_runner_scenery(int elapsed_ms) {
  if (runner_backdrop_shown) return;
  const int waving = runner_far_wave_ms >= 0;
  if (waving) runner_far_wave_ms += elapsed_ms;
  for (int i = 0; i < RUNNER_FAR_SLOTS; i++) {
    const int since = runner_far_wave_ms - i * RUNNER_FAR_WAVE_STEP_MS;
    if (waving && since >= 0) runner_far_themes[i] = (uint8_t)runner.theme;
    const int lit = waving && since >= 0 && since < RUNNER_FAR_WAVE_MS;
    const uint8_t shade = (uint8_t)(lit ? LV_OPA_COVER : runner_far_themes[i] + 1);
    if (shade != runner_far_lit[i]) {
      runner_far_lit[i] = shade;
      lv_obj_set_style_bg_color(runner_far[i], runner_hill_colour(runner_far_themes[i], lit), 0);
    }
    place_runner_hill(i, runner_far_themes[i], runner.scenery);
  }
  const int last = (RUNNER_FAR_SLOTS - 1) * RUNNER_FAR_WAVE_STEP_MS + RUNNER_FAR_WAVE_MS;
  if (waving && runner_far_wave_ms > last) runner_far_wave_ms = -1;
}

static void build_runner_stars(void) {
  for (int i = 0; i < RUNNER_STAR_SLOTS; i++) {
    runner_stars[i] = chip(board, COLOUR_SURFACE_2, ui_px(1));
    lv_obj_move_to_index(runner_stars[i], 0);
    runner_star_looks[i] = 0;
    runner_star_opas[i] = LV_OPA_COVER;
  }
  runner_star_ms = 0;
}

static void draw_runner_stars(int elapsed_ms) {
  if (runner_backdrop_shown) return;
  runner_star_ms += elapsed_ms;
  const float scroll = runner.scenery / RUNNER_STAR_SLOWER;
  const int base = (int)(scroll / RUNNER_STAR_SPACING);
  const float offset = fmodf(scroll, RUNNER_STAR_SPACING);
  for (int i = 0; i < RUNNER_STAR_SLOTS; i++) {
    const int tile = base + i;
    const uint32_t hash = runner_tile_hash(tile + 104729);
    style_runner_star(i, hash);
    twinkle_runner_star(i, hash);
    const float x = RUNNER_STAR_SPACING * ((float)i + (float)(hash % 100) / 100.0f) - offset;
    const float y = RUNNER_STAR_TOP + RUNNER_STAR_BAND * (float)(hash / 100 % 1000) / 1000.0f;
    const int side = ui_px(RUNNER_STAR_SMALLEST + (int)(hash / 100000 % 3));
    place(runner_stars[i], field_px(x), field_px(y), side, side);
  }
}

static void style_runner_star(int slot, uint32_t hash) {
  const uint8_t glow = (uint8_t)(RUNNER_STAR_DIMMEST +
    hash / 300000 % (RUNNER_STAR_BRIGHTEST - RUNNER_STAR_DIMMEST));
  const lv_color_t star = runner_layer_colour(lv_color_mix(lv_color_hex(RUNNER_STAR_LIGHT),
    lv_color_hex(COLOUR_SURFACE_1), glow), runner.theme);
  const uint32_t look = lv_color_to_u32(star);
  if (look == runner_star_looks[slot]) return;
  runner_star_looks[slot] = look;
  lv_obj_set_style_bg_color(runner_stars[slot], star, 0);
}

static void twinkle_runner_star(int slot, uint32_t hash) {
  const int twinkles = hash / 7 % RUNNER_STAR_TWINKLE_SHARE == 0;
  const int phase = (runner_star_ms + (int)(hash % RUNNER_STAR_TWINKLE_MS)) %
    RUNNER_STAR_TWINKLE_MS;
  const float wave = 0.5f + 0.5f * cosf(2.0f * 3.14159265f * (float)phase /
    RUNNER_STAR_TWINKLE_MS);
  const int opa = twinkles ? LV_OPA_COVER - (int)(wave * 160.0f) : LV_OPA_COVER;
  const uint8_t stepped = (uint8_t)(opa / RUNNER_STAR_OPA_STEP * RUNNER_STAR_OPA_STEP);
  if (stepped == runner_star_opas[slot]) return;
  runner_star_opas[slot] = stepped;
  lv_obj_set_style_bg_opa(runner_stars[slot], stepped, 0);
}

static void build_runner_movers(void) {
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    runner_flyer_bodies[i] = chip(board, COLOUR_BRAND_BLUE, LV_RADIUS_CIRCLE);
    runner_flyer_caps[i] = chip(board, COLOUR_SURFACE_3, ui_px(3));
    runner_flyer_last[i] = -1;
    lv_obj_add_flag(runner_flyer_bodies[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(runner_flyer_caps[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < RUNNER_RING_JOINS; i++) {
    runner_ring_joins[i] = chip(board, runner_portal_colour, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(runner_ring_joins[i], RUNNER_RING_JOIN_OPA, 0);
    lv_obj_add_flag(runner_ring_joins[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < 2; i++) {
    runner_rings[i] = chip(board, runner_portal_colour, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(runner_rings[i], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(runner_rings[i], lv_color_hex(runner_portal_colour), 0);
    lv_obj_set_style_border_width(runner_rings[i], field_px(RUNNER_RING_BORDER), 0);
    runner_ring_chips[i] = chip(board, runner_portal_colour, ui_px(3));
    lv_obj_add_flag(runner_rings[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(runner_ring_chips[i], LV_OBJ_FLAG_HIDDEN);
  }
  runner_ring_ms = 0;
  runner_pass_ms = 0;
}

static void draw_runner_flyers(void) {
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    const struct runner_flyer *flyer = &runner.flyers[i];
    const int on_field = flyer->shown && flyer->x < RUNNER_WIDTH &&
      flyer->x + RUNNER_FLYER_SIZE > 0;
    if (!on_field) {
      lv_obj_add_flag(runner_flyer_bodies[i], LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(runner_flyer_caps[i], LV_OBJ_FLAG_HIDDEN);
      runner_flyer_last[i] = -1;
      continue;
    }
    const float low = runner_flyer_height(&runner, flyer);
    const float moved = runner_flyer_last[i] < 0 ? 0 : low - runner_flyer_last[i];
    runner_flyer_last[i] = low;
    const float swing = fminf(1, fabsf(moved) / RUNNER_FLYER_SWING) * RUNNER_FLYER_STRETCH;
    const float across = RUNNER_FLYER_SIZE * (1 - swing);
    const float down = RUNNER_FLYER_SIZE * (1 + swing);
    const float left = flyer->x + (RUNNER_FLYER_SIZE - across) / 2;
    lv_obj_remove_flag(runner_flyer_bodies[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(runner_flyer_caps[i], LV_OBJ_FLAG_HIDDEN);
    place_field_chip(runner_flyer_bodies[i], left - 3, ground_top(low + down) - 3, across + 6,
      down + 6);
    const float cap_left = flyer->x + (RUNNER_FLYER_SIZE - RUNNER_FLYER_CAP) / 2;
    place_field_chip(runner_flyer_caps[i], cap_left - 3,
      ground_top(low + down + RUNNER_FLYER_CAP / 2) - 3, RUNNER_FLYER_CAP + 6,
      RUNNER_FLYER_CAP / 2 + 6);
  }
}

static void draw_runner_portal(int elapsed_ms) {
  const struct runner_portal *portal = &runner.portal;
  const int on_field = portal->shown && portal->x < RUNNER_WIDTH &&
    portal->x + RUNNER_RING_WIDTH > 0;
  const int skinned = runner_hero && runner_portal_colour == RUNNER_PORTAL_COLOUR;
  if (on_field) {
    runner_ring_ms += elapsed_ms;
    count_down(&runner_pass_ms, elapsed_ms);
  }
  const float passed = portal->used ? 1.0f - progress(runner_pass_ms, RUNNER_PASS_MS) : 0.0f;
  const int up = portal->exit > portal->entry;
  if (runner_hero) draw_runner_portal_art(on_field && skinned, passed, up);
  if (!on_field || skinned) {
    hide_from(runner_rings, 0, 2);
    hide_from(runner_ring_chips, 0, 2);
    hide_from(runner_ring_joins, 0, RUNNER_RING_JOINS);
    return;
  }
  place_runner_ring(runner_rings[0], runner_ring_chips[0], portal->entry, 1.0f - passed, up);
  place_runner_ring(runner_rings[1], runner_ring_chips[1], portal->exit, 1.0f, up);
  const float from = fminf(portal->entry, portal->exit) + RUNNER_RING_HEIGHT;
  const float to = fmaxf(portal->entry, portal->exit);
  const float centre = portal->x + RUNNER_RING_WIDTH / 2;
  for (int i = 0; i < RUNNER_RING_JOINS; i++) {
    const float middle = from + (to - from) * ((float)i + 1) / (RUNNER_RING_JOINS + 1);
    lv_obj_remove_flag(runner_ring_joins[i], LV_OBJ_FLAG_HIDDEN);
    place_field_chip(runner_ring_joins[i], centre - RUNNER_RING_JOIN / 2 - 3,
      ground_top(middle + RUNNER_RING_JOIN / 2) - 3, RUNNER_RING_JOIN + 6, RUNNER_RING_JOIN + 6);
  }
}

static void place_runner_ring(lv_obj_t *ring, lv_obj_t *inner, float bottom, float grown, int up) {
  if (grown <= 0) {
    lv_obj_add_flag(ring, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(inner, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const struct runner_portal *portal = &runner.portal;
  const float width = RUNNER_RING_WIDTH * grown;
  const float height = RUNNER_RING_HEIGHT * grown;
  const float left = portal->x + (RUNNER_RING_WIDTH - width) / 2;
  const float base = bottom + (RUNNER_RING_HEIGHT - height) / 2;
  lv_obj_remove_flag(ring, LV_OBJ_FLAG_HIDDEN);
  place_field_chip(ring, left - 3, ground_top(base + height) - 3, width + 6, height + 6);
  const int step = runner_ring_ms / RUNNER_RING_STEP_MS % RUNNER_RING_STEPS;
  const float share = (float)(up ? step : RUNNER_RING_STEPS - 1 - step) / (RUNNER_RING_STEPS - 1);
  const float room = height - 2 * RUNNER_RING_BORDER - RUNNER_RING_CHIP * grown;
  const float chip_bottom = base + RUNNER_RING_BORDER + room * share;
  const float chip_size = RUNNER_RING_CHIP * grown;
  lv_obj_remove_flag(inner, LV_OBJ_FLAG_HIDDEN);
  place_field_chip(inner, left + (width - chip_size) / 2 - 3,
    ground_top(chip_bottom + chip_size) - 3, chip_size + 6, chip_size + 6);
}

static void start_runner_wave(void) {
  runner_far_wave_ms = 0;
}

static void draw_runner_post(void) {
  const float x = runner.zone_post;
  const int shown = runner.course_zone > 1 && x < RUNNER_WIDTH && x + RUNNER_POST_CAP > 0;
  if (runner_hero) {
    stand_runner_skin(RUNNER_SKIN_POST, shown ? RUNNER_ART_POST : -1, x, 0);
    return;
  }
  if (!shown) {
    lv_obj_add_flag(runner_post, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(runner_post_cap, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(runner_post, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(runner_post_cap, LV_OBJ_FLAG_HIDDEN);
  place_field_chip(runner_post, x - RUNNER_POST_WIDTH / 2 - 3, ground_top(RUNNER_POST_HEIGHT),
    RUNNER_POST_WIDTH + 6, RUNNER_POST_HEIGHT + 6);
  place_field_chip(runner_post_cap, x - RUNNER_POST_CAP / 2,
    ground_top(RUNNER_POST_HEIGHT + RUNNER_POST_CAP), RUNNER_POST_CAP, RUNNER_POST_CAP);
}

static void draw_runner_ground(void) {
  int shown = 0;
  float left = 0;
  for (int i = 0; i <= runner.hazard_count && shown < RUNNER_GROUND_SLOTS; i++) {
    const int last = i == runner.hazard_count;
    const struct runner_hazard *hazard = last ? NULL : &runner.hazards[i];
    if (hazard && hazard->kind != RUNNER_GAP && hazard->kind != RUNNER_CHASM) continue;
    const float right = last ? RUNNER_WIDTH : fminf(hazard->x, RUNNER_WIDTH);
    if (right > left) {
      const float kick = runner_ground_kick();
      lv_obj_remove_flag(runner_ground[shown], LV_OBJ_FLAG_HIDDEN);
      place_field_chip(runner_ground[shown++], left, RUNNER_GROUND_Y + kick, right - left,
        RUNNER_GROUND_DEPTH);
    }
    if (hazard) left = fmaxf(left, hazard->x + hazard->width);
  }
  hide_from(runner_ground, shown, RUNNER_GROUND_SLOTS);
}

static void draw_runner_platforms(void) {
  for (int i = 0; i < RUNNER_PLATFORMS; i++) {
    const struct runner_platform *platform = &runner.platforms[i];
    const int on_field = i < runner.platform_count && platform->x < RUNNER_WIDTH &&
      platform->x + platform->width > 0;
    if (!on_field) {
      lv_obj_add_flag(runner_platforms[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(runner_platforms[i], LV_OBJ_FLAG_HIDDEN);
    place_field_chip(runner_platforms[i], platform->x, ground_top(platform->height),
      platform->width, RUNNER_PLATFORM_DEPTH);
  }
}

static void draw_runner_ropes(void) {
  for (int i = 0; i < RUNNER_ROPES; i++) {
    if (runner.ropes[i].shown) draw_runner_rope(i);
    else hide_runner_rope(i);
  }
}

static void hide_runner_rope(int slot) {
  lv_obj_add_flag(runner_ropes[slot], LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(runner_rope_knots[slot], LV_OBJ_FLAG_HIDDEN);
  if (runner_hero) draw_runner_rope_art(slot);
}

static void draw_runner_rope(int slot) {
  const struct runner_rope *rope = &runner.ropes[slot];
  const float hand = runner_hero
    ? RUNNER_HANG_REACH + RUNNER_GRIP_ABOVE_FIST + RUNNER_GRIP_RADIUS : 0;
  const float length = runner_rope_length(rope) - hand;
  const float end_x = rope->x + sinf(rope->angle) * length;
  const float end_y = RUNNER_ROPE_TOP + cosf(rope->angle) * length;
  const float reach = RUNNER_ROPE_WIDTH / 2;
  const float left = fminf(rope->x, end_x) - reach;
  const float top = RUNNER_ROPE_TOP - reach;
  lv_point_precise_t *points = runner_rope_points[slot];
  points[0] = (lv_point_precise_t){(float)(field_px(rope->x) - field_px(left)),
    (float)(field_px(RUNNER_ROPE_TOP) - field_px(top))};
  points[1] = (lv_point_precise_t){(float)(field_px(end_x) - field_px(left)),
    (float)(field_px(end_y) - field_px(top))};
  const int width = field_px(fabsf(end_x - rope->x) + 2 * reach) + 1;
  const int height = field_px(end_y - top + reach) + 1;
  place(runner_ropes[slot], field_px(left), field_px(top), width, height);
  lv_line_set_points(runner_ropes[slot], points, 2);
  lv_obj_remove_flag(runner_ropes[slot], LV_OBJ_FLAG_HIDDEN);
  if (runner_hero) {
    place(runner_rope_shades[slot], field_px(left), field_px(top), width, height);
    lv_line_set_points(runner_rope_shades[slot], points, 2);
    draw_runner_rope_art(slot);
    return;
  }
  const float knot = RUNNER_ROPE_KNOT;
  place(runner_rope_knots[slot], field_px(rope->x - knot / 2),
    field_px(RUNNER_ROPE_TOP - knot / 2), field_px(knot), field_px(knot));
  lv_obj_remove_flag(runner_rope_knots[slot], LV_OBJ_FLAG_HIDDEN);
}

static void draw_runner_hazards(void) {
  int stacks = 0;
  int bars = 0;
  for (int i = 0; i < runner.hazard_count; i++) {
    const struct runner_hazard *hazard = &runner.hazards[i];
    const int on_field = hazard->x < RUNNER_WIDTH && hazard->x + hazard->width > 0;
    const int drawn = hazard->kind == RUNNER_STACK || hazard->kind == RUNNER_BAR;
    if (!on_field || !drawn) continue;
    if (hazard->kind == RUNNER_BAR && bars < RUNNER_BAR_SLOTS) {
      lv_obj_remove_flag(runner_bars[bars], LV_OBJ_FLAG_HIDDEN);
      place_runner_block(runner_bars[bars++], hazard->x,
        ground_top(RUNNER_BAR_LOW + RUNNER_BAR_HEIGHT), hazard->width, RUNNER_BAR_HEIGHT, 0);
      continue;
    }
    for (int level = 1; level <= hazard->height && stacks < RUNNER_STACK_SLOTS; level++) {
      if (runner_hero) dress_runner_crate(stacks, level % 2 == 0);
      lv_obj_remove_flag(runner_stacks[stacks], LV_OBJ_FLAG_HIDDEN);
      place_runner_block(runner_stacks[stacks++], hazard->x, ground_top(level * RUNNER_CHIP),
        RUNNER_CHIP, RUNNER_CHIP, runner_floor_seat);
    }
  }
  hide_from(runner_bars, bars, RUNNER_BAR_SLOTS);
  hide_from(runner_stacks, stacks, RUNNER_STACK_SLOTS);
}

static void place_runner_block(lv_obj_t *block, float x, float y, float width, float height,
  int seat) {
  if (!runner_hero) {
    place_field_chip(block, x, y, width, height);
    return;
  }
  const int left = field_px(x);
  const int top = field_px(y);
  place(block, left, top + seat, field_px(x + width) - left, field_px(y + height) - top);
}

static void draw_runner_pickups(void) {
  if (runner_hero) return;
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    const struct runner_pickup *pickup = &runner.pickups[i];
    if (!pickup->shown || pickup->x >= RUNNER_WIDTH) {
      lv_obj_add_flag(runner_pickups[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(runner_pickups[i], LV_OBJ_FLAG_HIDDEN);
    style_runner_pickup(i, pickup->kind);
    const float size = pickup->kind == RUNNER_SHIELD_CHIP ? RUNNER_SHIELD_SIZE : RUNNER_PICKUP_SIZE;
    place_field_chip(runner_pickups[i], pickup->x, ground_top(pickup->y + size), size, size);
  }
}

static void draw_runner_body(int elapsed_ms) {
  count_down(&squash_ms, elapsed_ms);
  const struct runner_beam beam = runner_beam(&runner);
  const int hidden = beam.shown ? !beam.hero_shown : runner.respawn_ms > 0 || runner.over;
  if (hidden) {
    lv_obj_add_flag(runner_body, LV_OBJ_FLAG_HIDDEN);
    if (runner_hero) show_runner_part(runner_hero, &runner_hero_part, -1);
    return;
  }
  lv_obj_remove_flag(runner_body, LV_OBJ_FLAG_HIDDEN);
  const float lift = beam.shown ? beam.drop : runner.height;
  const int falling = beam.shown && !beam.landed;
  if (runner_hero) {
    draw_runner_hero(elapsed_ms, lift, falling);
    return;
  }
  runner_blink_ms = runner.blinking_ms ? runner_blink_ms + elapsed_ms : 0;
  const int blinked = runner.blinking_ms && runner_blink_ms / RUNNER_BLINK_MS % 2;
  if (blinked) blink_runner_body();
  else if (falling) flash_runner_body(beam.drop / RUNNER_BEAM_DROP);
  else glow_runner(elapsed_ms);
  const float push = (float)squash_ms / SQUASH_MS;
  const float most = runner.sprung ? RUNNER_SPRUNG_STRETCH : 1.0f;
  const float rising = fminf(fabsf(runner.rise) / RUNNER_JUMP_SPEED, most);
  const float airborne = runner.grounded ? 0.0f : rising;
  const float stretch = beam.shown ? (float)falling : airborne;
  const float squash = push * push;
  const float across = 1.0f - RUNNER_STRETCH_ACROSS * stretch + RUNNER_SQUASH * squash;
  const float down = 1.0f + RUNNER_STRETCH_DOWN * stretch - RUNNER_SQUASH * squash;
  const float width = RUNNER_SIZE * across;
  const float height = RUNNER_SIZE * down;
  place_field_chip(runner_body, RUNNER_X + (RUNNER_SIZE - width) / 2,
    ground_top(lift + height), width, height);
}

static void blink_runner_body(void) {
  runner_glowing = -1;
  runner_flash_level = -1;
  lv_obj_set_style_bg_color(runner_body, lv_color_hex(COLOUR_SURFACE_3), 0);
}

static void flash_runner_body(float share) {
  const int level = (int)lroundf(share * RUNNER_GLOW_LEVELS);
  runner_glowing = -1;
  if (level == runner_flash_level) return;
  runner_flash_level = level;
  lv_obj_set_style_bg_color(runner_body, lv_color_mix(lv_color_hex(COLOUR_TEXT_1),
    lv_color_hex(COLOUR_PRIMARY), (uint8_t)(LV_OPA_COVER * level / RUNNER_GLOW_LEVELS)), 0);
}

static void draw_runner_beam(int elapsed_ms) {
  if (runner_part_ready(RUNNER_ART_BEAM)) {
    draw_runner_beam_art(elapsed_ms);
    return;
  }
  const struct runner_beam beam = runner_beam(&runner);
  const int level = beam.shown ? (int)lroundf(beam.light * RUNNER_BEAM_LEVELS) : 0;
  if (level == runner_beam_level) return;
  runner_beam_level = level;
  if (!level) {
    lv_obj_add_flag(runner_beam_glow, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(runner_beam_core, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const float light = (float)level / RUNNER_BEAM_LEVELS;
  const float spread = RUNNER_BEAM_NARROW + (1.0f - RUNNER_BEAM_NARROW) * light;
  const float middle = RUNNER_X + RUNNER_SIZE / 2;
  lv_obj_t *const parts[2] = {runner_beam_glow, runner_beam_core};
  const float widths[2] = {RUNNER_BEAM_WIDTH * spread, RUNNER_BEAM_CORE * spread};
  const int opas[2] = {RUNNER_BEAM_GLOW_OPA, RUNNER_BEAM_CORE_OPA};
  for (int i = 0; i < 2; i++) {
    const int left = field_px(middle - widths[i] / 2);
    place(parts[i], left, 0, field_px(middle + widths[i] / 2) - left, field_px(RUNNER_GROUND_Y));
    lv_obj_set_style_bg_grad_opa(parts[i], (lv_opa_t)lroundf((float)opas[i] * light), 0);
    lv_obj_remove_flag(parts[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static int runner_part_ready(int part) {
  return runner_hero && runner_art[part].data;
}

static void draw_runner_beam_art(int elapsed_ms) {
  const struct runner_beam beam = runner_beam(&runner);
  const int level = beam.shown ? (int)lroundf(beam.light * RUNNER_BEAM_LEVELS) : 0;
  const int opa = LV_OPA_COVER * level / RUNNER_BEAM_LEVELS;
  const float middle = RUNNER_X + RUNNER_SIZE / 2;
  show_runner_skin(RUNNER_SKIN_BEAM, level ? runner_beam_frame(beam) : -1);
  if (level) {
    const int width = (int)runner_art[RUNNER_ART_BEAM].header.w;
    lv_obj_set_pos(runner_skins[RUNNER_SKIN_BEAM].image, field_px(middle) - width / 2, 0);
    fade_runner_skin(RUNNER_SKIN_BEAM, opa);
  }
  centre_runner_skin(RUNNER_SKIN_BEAM_BASE, level ? runner_beam_base_frame(beam) : -1, middle, 0,
    runner_floor_seat);
  fade_runner_skin(RUNNER_SKIN_BEAM_BASE, opa);
  centre_runner_skin(RUNNER_SKIN_SHIMMER, runner_shimmer_frame(beam), middle,
    beam.drop + RUNNER_HERO_TALL / 2, runner_floor_seat);
  const int spent_ms = RUNNER_SHOCK_MS - count_down(&runner_beam_shock_ms, elapsed_ms);
  const int shock = runner_beam_shock_ms > 0 ? RUNNER_ART_SHOCK + LV_MIN(RUNNER_EFFECT_FRAMES - 1,
    spent_ms * RUNNER_EFFECT_FRAMES / RUNNER_SHOCK_MS) : -1;
  centre_runner_skin(RUNNER_SKIN_BEAM_SHOCK, shock, middle, 0, runner_floor_seat);
}

static int runner_beam_frame(struct runner_beam beam) {
  if (beam.landed) return RUNNER_ART_BEAM + RUNNER_BEAM_FRAMES - 1;
  if (beam.light < 1.0f) return RUNNER_ART_BEAM;
  return RUNNER_ART_BEAM + 1 + runner_art_ms / RUNNER_BEAM_FRAME_MS % 2;
}

static int runner_beam_base_frame(struct runner_beam beam) {
  if (beam.landed) return RUNNER_ART_BEAM_BASE + 1;
  return beam.light < 1.0f ? -1 : RUNNER_ART_BEAM_BASE;
}

static int runner_shimmer_frame(struct runner_beam beam) {
  if (!beam.shown || !beam.hero_shown || beam.landed) return -1;
  const float fallen = 1.0f - beam.drop / RUNNER_BEAM_DROP;
  const int frame = (int)(fallen * RUNNER_EFFECT_FRAMES);
  return RUNNER_ART_SHIMMER + LV_MIN(RUNNER_EFFECT_FRAMES - 1, frame);
}

static void dress_runner_beam(void) {
  lv_obj_t *column = runner_skins[RUNNER_SKIN_BEAM].image;
  lv_image_set_inner_align(column, LV_IMAGE_ALIGN_TILE);
  lv_obj_set_size(column, (int)runner_art[RUNNER_ART_BEAM].header.w,
    field_px(ground_top(0)) + runner_floor_seat);
}

static lv_obj_t *runner_beam_part(uint32_t colour) {
  lv_obj_t *part = chip(board, colour, 0);
  lv_obj_set_style_bg_grad_color(part, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_grad_dir(part, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_main_opa(part, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(part, LV_OBJ_FLAG_HIDDEN);
  return part;
}

static float runner_feet(void) {
  return runner_beam(&runner).shown ? 0.0f : runner.height;
}

static void glow_runner(int elapsed_ms) {
  runner_glow_ms = runner.shields ? runner_glow_ms + elapsed_ms : 0;
  const float glow = runner.shields ? runner_glow() : 0.0f;
  const int level = (int)lroundf(glow * 16);
  if (level == runner_glowing) return;
  runner_glowing = level;
  lv_obj_set_style_bg_color(runner_body, lv_color_mix(lv_color_hex(RUNNER_SHIELD_COLOUR),
    lv_color_hex(COLOUR_PRIMARY), (uint8_t)lroundf(LV_OPA_COVER * glow)), 0);
}

static float runner_glow(void) {
  const float turn = FULL_TURN * (float)(runner_glow_ms % RUNNER_PULSE_MS) / RUNNER_PULSE_MS;
  return 0.5f - 0.5f * cosf(turn);
}

static void start_runner_burst(void) {
  runner_burst_ms = RUNNER_BURST_MS;
  runner_burst_height = runner.height;
  const int whole = runner_burst_pieces == RUNNER_BURST_PIECES;
  runner_effect_first = whole ? RUNNER_ART_DEATH
    : runner_burst_colour == RUNNER_SHIELD_COLOUR ? RUNNER_ART_SHATTER : RUNNER_ART_IMPACT;
  if (runner_hero && whole) scatter_runner_debris();
  if (runner_hero) return;
  hide_from(runner_burst, 0, RUNNER_BURST_PIECES);
  for (int piece = 0; piece < runner_burst_pieces; piece++) {
    lv_obj_t *object = runner_burst[runner_burst_index(piece)];
    const uint32_t colour = whole ? COLOUR_PRIMARY : runner_burst_colour;
    lv_obj_set_style_bg_color(object, lv_color_hex(colour), 0);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  }
}

static int runner_burst_index(int piece) {
  static const int corners[RUNNER_BREAK_PIECES] = {0, 2, 6, 8};
  return runner_burst_pieces == RUNNER_BURST_PIECES ? piece : corners[piece];
}

static void draw_runner_springs(int elapsed_ms) {
  count_down(&runner_spring_ms, elapsed_ms);
  int shown = 0;
  for (int i = 0; i < runner.hazard_count && shown < RUNNER_SPRING_SLOTS; i++) {
    const struct runner_hazard *hazard = &runner.hazards[i];
    if (hazard->kind != RUNNER_SPRING || hazard->x >= RUNNER_WIDTH) continue;
    if (hazard->x + hazard->width <= 0) continue;
    const int fired = runner_spring_ms > 0 && hazard->x < RUNNER_X + RUNNER_SIZE &&
      hazard->x + hazard->width > RUNNER_X;
    const int squashed = fired && runner_spring_ms > RUNNER_SPRING_STAND_MS;
    const float height = squashed ? RUNNER_SPRING_HEIGHT / 4
      : fired ? RUNNER_SPRING_HEIGHT * 2 : RUNNER_SPRING_HEIGHT;
    if (runner_hero) {
      const int part = squashed ? RUNNER_ART_SPRING_SQUASHED
        : fired ? RUNNER_ART_SPRING_FIRED : RUNNER_ART_SPRING_REST;
      stand_runner_skin(RUNNER_SKIN_SPRING + shown++, part, hazard->x + hazard->width / 2, 0);
      continue;
    }
    lv_obj_remove_flag(runner_spring_bases[shown], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(runner_springs[shown], LV_OBJ_FLAG_HIDDEN);
    place_field_chip(runner_spring_bases[shown], hazard->x - RUNNER_SPRING_BASE / 2,
      ground_top(RUNNER_SPRING_BASE), hazard->width + RUNNER_SPRING_BASE, RUNNER_SPRING_BASE + 6);
    place_field_chip(runner_springs[shown++], hazard->x, ground_top(RUNNER_SPRING_BASE + height),
      hazard->width, height + 6);
  }
  if (runner_hero) {
    for (int i = shown; i < RUNNER_SPRING_SLOTS; i++) show_runner_skin(RUNNER_SKIN_SPRING + i, -1);
    return;
  }
  hide_from(runner_spring_bases, shown, RUNNER_SPRING_SLOTS);
  hide_from(runner_springs, shown, RUNNER_SPRING_SLOTS);
}

static void draw_runner_flag(int elapsed_ms) {
  count_down(&runner_flag_pop_ms, elapsed_ms);
  runner_flag_wave_ms += elapsed_ms;
  const float x = runner_best_flag_x(&runner) - RUNNER_FLAG_WIDTH / 2;
  const int shown = runner.best_metres >= RUNNER_BEST_FLAG_METRES && x < RUNNER_WIDTH &&
    x + RUNNER_FLAG_REACH > 0;
  if (runner_hero) {
    const int popping = runner.best_passed && runner_flag_pop_ms > 0;
    const float t = progress(RUNNER_FLAG_POP_MS - runner_flag_pop_ms, RUNNER_FLAG_POP_MS);
    const float fade = !runner.best_passed ? 1.0f : popping ? 1.0f - t : 0.0f;
    draw_runner_flag_art(shown, x, fade, runner_flag_wave_ms / RUNNER_FLAG_WAVE_MS % 3);
    return;
  }
  if (!shown) {
    lv_obj_add_flag(runner_flag_pole, LV_OBJ_FLAG_HIDDEN);
    hide_from(runner_flag_parts, 0, RUNNER_FLAG_PARTS);
    return;
  }
  lv_obj_remove_flag(runner_flag_pole, LV_OBJ_FLAG_HIDDEN);
  place_field_chip(runner_flag_pole, x, ground_top(RUNNER_FLAG_HEIGHT), RUNNER_FLAG_WIDTH + 6,
    RUNNER_FLAG_HEIGHT + 6);
  const int popping = runner.best_passed && runner_flag_pop_ms > 0;
  if (runner.best_passed && !popping) {
    hide_from(runner_flag_parts, 0, RUNNER_FLAG_PARTS);
    return;
  }
  const float t = popping ? progress(RUNNER_FLAG_POP_MS - runner_flag_pop_ms, RUNNER_FLAG_POP_MS)
    : 0.0f;
  for (int i = 0; i < RUNNER_FLAG_PARTS; i++) {
    lv_obj_set_style_opa(runner_flag_parts[i], (lv_opa_t)lroundf(LV_OPA_COVER * (1.0f - t)), 0);
  }
  place_flag_parts(x + RUNNER_FLAG_WIDTH + 3, runner_flag_wave_ms / RUNNER_FLAG_WAVE_MS % 3);
}

static void place_flag_parts(float pole, int wave) {
  static const float lifts[3][3] = {{0, 1, 0}, {0, 0, 1}, {0, -1, 0}};
  const float top = RUNNER_FLAG_HEIGHT;
  static const float heights[RUNNER_FLAG_PARTS] = {48, 32, 16};
  for (int column = 0; column < RUNNER_FLAG_PARTS; column++) {
    const float lift = lifts[wave][column] * RUNNER_FLAG_LIFT;
    const float middle = top - 24 + lift;
    place_field_chip(runner_flag_parts[column], pole + 16.0f * (float)column,
      ground_top(middle + heights[column] / 2), 16 + 6, heights[column] + 6);
  }
  for (int i = 0; i < RUNNER_FLAG_PARTS; i++) {
    lv_obj_remove_flag(runner_flag_parts[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void draw_runner_pops(int elapsed_ms) {
  for (int i = 0; i < RUNNER_POPS; i++) {
    if (!runner_pop_ms[i]) continue;
    if (!count_down(&runner_pop_ms[i], elapsed_ms)) {
      lv_obj_add_flag(runner_pops[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    const float t = progress(RUNNER_POP_MS - runner_pop_ms[i], RUNNER_POP_MS);
    const float up = runner_pop_height[i] + RUNNER_POP_RISE * ease_out(t);
    lv_obj_set_style_text_opa(runner_pops[i], (lv_opa_t)lroundf(LV_OPA_COVER * (1.0f - t * t)), 0);
    lv_obj_set_pos(runner_pops[i], (int)runner_pop_x(runner_pops[i]),
      field_px(ground_top(up)) - ui_px(20));
  }
}

static float runner_pop_x(lv_obj_t *pop) {
  const float centre = (float)field_px(RUNNER_X + RUNNER_SIZE / 2);
  const float half = (float)lv_obj_get_width(pop) / 2;
  const struct runner_rope *rope = runner_rope_near(&runner);
  if (!rope) return centre - half;
  const float side = (float)field_px(RUNNER_SIZE / 2 + RUNNER_POP_SIDE);
  return rope->angle > 0 ? centre + side : centre - side - 2 * half;
}

static void draw_runner_dust(int elapsed_ms) {
  if (!runner_dust_ms) return;
  if (!count_down(&runner_dust_ms, elapsed_ms)) {
    hide_from(runner_dust, 0, 2);
    if (runner_hero) draw_runner_dust_art(1.0f, 0.0f);
    return;
  }
  const float t = progress(RUNNER_DUST_MS - runner_dust_ms, RUNNER_DUST_MS);
  const float out = RUNNER_DUST_SPREAD * (float)(RUNNER_DUST_MS - runner_dust_ms) / 1000.0f;
  if (runner_hero) {
    draw_runner_dust_art(t, out);
    return;
  }
  for (int i = 0; i < 2; i++) {
    const float side = i ? 1.0f : -1.0f;
    const float centre = RUNNER_X + RUNNER_SIZE / 2 + side * (RUNNER_SIZE / 2 + out);
    lv_obj_set_style_bg_opa(runner_dust[i], (lv_opa_t)lroundf(LV_OPA_COVER * (1.0f - t)), 0);
    lv_obj_remove_flag(runner_dust[i], LV_OBJ_FLAG_HIDDEN);
    place_field_chip(runner_dust[i], centre - RUNNER_DUST_SIZE / 2 - 3,
      ground_top(runner_feet() + RUNNER_DUST_SIZE + 6), RUNNER_DUST_SIZE + 6,
      RUNNER_DUST_SIZE + 6);
  }
}

static void style_runner_pickup(int index, int kind) {
  if (runner_pickup_kinds[index] == kind) return;
  runner_pickup_kinds[index] = (uint8_t)kind;
  lv_obj_t *object = runner_pickups[index];
  const int shield = kind == RUNNER_SHIELD_CHIP;
  lv_obj_set_style_bg_opa(object, shield ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(object, lv_color_hex(RUNNER_SHIELD_COLOUR), 0);
  lv_obj_set_style_border_width(object, shield ? field_px(RUNNER_SHIELD_BORDER) : 0, 0);
}

static float runner_ground_kick(void) {
  if (!runner_kick_ms) return 0;
  const float t = progress(RUNNER_KICK_MS - runner_kick_ms, RUNNER_KICK_MS);
  return RUNNER_KICK_DROP * sinf(FULL_TURN / 2 * t);
}


static void draw_runner_burst(int elapsed_ms) {
  if (!runner_burst_ms) return;
  count_down(&runner_burst_ms, elapsed_ms);
  if (runner_hero) {
    draw_runner_effect();
    return;
  }
  if (!runner_burst_ms) {
    hide_from(runner_burst, 0, RUNNER_BURST_PIECES);
    return;
  }
  const int spent_ms = RUNNER_BURST_MS - runner_burst_ms - RUNNER_HIT_PAUSE_MS;
  const float t = progress(spent_ms, RUNNER_BURST_MS - RUNNER_HIT_PAUSE_MS);
  for (int piece = 0; piece < runner_burst_pieces; piece++) {
    const int i = runner_burst_index(piece);
    lv_obj_set_style_bg_opa(runner_burst[i], LV_OPA_COVER, 0);
    place_burst_piece(i, (float)(spent_ms > 0 ? spent_ms : 0) / 1000.0f,
      1.0f - RUNNER_BURST_SHRINK * t);
  }
}

static void place_burst_piece(int index, float seconds, float shrink) {
  static const float kicks[RUNNER_BURST_PIECES] = {0.9f, 1.2f, 0.8f, 1.1f, 0.7f, 1.3f, 1.0f, 0.85f,
    1.15f};
  const float piece = RUNNER_SIZE / RUNNER_BURST_SIDE;
  const int column = index % RUNNER_BURST_SIDE;
  const int row = index / RUNNER_BURST_SIDE;
  const float outward = (float)(column - 1) + 0.35f * (kicks[index] - 1.0f);
  const float upward = (float)(1 - row);
  const float kick = kicks[index];
  const float across = RUNNER_X + (float)column * piece +
    outward * RUNNER_BURST_SPREAD * kick * seconds;
  const float rise = (RUNNER_BURST_LIFT + upward * RUNNER_BURST_SPREAD) * kick;
  const float up = runner_burst_height + (float)(RUNNER_BURST_SIDE - 1 - row) * piece +
    rise * seconds - RUNNER_BURST_GRAVITY * seconds * seconds / 2;
  const float size = (piece - RUNNER_BURST_GAP) * shrink;
  const float inset = (piece - size) / 2;
  const int left = field_px(across + inset);
  const int top = field_px(ground_top(up + inset + size));
  place(runner_burst[index], left, top, field_px(size), field_px(size));
}

static void show_runner_backdrop(void) {
  const int ready = runner_backdrop.data && runner_board_ready && playing == GAME_RUNNER &&
    !runner_sky_band;
  if (!ready) return;
  cut_runner_backdrop();
  runner_skyline_band = runner_band(&runner_skyline_part, field_px(RUNNER_SKYLINE_TOP));
  lv_image_set_inner_align(runner_skyline_band, LV_IMAGE_ALIGN_TILE);
  lv_obj_set_width(runner_skyline_band, board_width());
  runner_sky_band = runner_band(&runner_sky_part, 0);
  lv_obj_set_style_bg_color(board, runner_pit_colour(), 0);
  runner_skyline_wait_ms = 0;
  runner_backdrop_shown = 1;
  hide_from(runner_stars, 0, RUNNER_STAR_SLOTS);
  hide_from(runner_sky, 0, RUNNER_SKY_SLOTS);
  hide_from(runner_far, 0, RUNNER_FAR_SLOTS);
}

static void cut_runner_backdrop(void) {
  const int top = field_px(RUNNER_SKYLINE_TOP);
  const int stride = (int)runner_backdrop.header.stride;
  runner_sky_part = runner_backdrop;
  runner_sky_part.header.w = (uint32_t)LV_MIN(board_width(), (int)runner_backdrop.header.w);
  runner_sky_part.header.h = (uint32_t)top;
  runner_sky_part.data_size = (uint32_t)(stride * top);
  runner_skyline_part = runner_backdrop;
  runner_skyline_part.header.h = runner_backdrop.header.h - (uint32_t)top;
  runner_skyline_part.data = runner_backdrop.data + (size_t)stride * (size_t)top;
  runner_skyline_part.data_size = runner_backdrop.data_size - (uint32_t)(stride * top);
}

static lv_color_t runner_pit_colour(void) {
  static uint32_t counts[RUNNER_PIT_SHADES];
  static uint32_t totals[RUNNER_PIT_SHADES][3];
  memset(counts, 0, sizeof counts);
  memset(totals, 0, sizeof totals);
  const int rows = LV_MIN(RUNNER_PIT_ROWS, (int)runner_backdrop.header.h);
  const int width = (int)runner_backdrop.header.w;
  const size_t stride = runner_backdrop.header.stride;
  for (int row = (int)runner_backdrop.header.h - rows; row < (int)runner_backdrop.header.h; row++) {
    const uint32_t *pixels = (const uint32_t *)(runner_backdrop.data + stride * (size_t)row);
    for (int x = 0; x < width; x++) tally_pit_pixel(pixels[x], counts, totals);
  }
  return darkest_pit_share(counts, totals, (uint32_t)(rows * width) / RUNNER_PIT_SHARE + 1);
}

static void tally_pit_pixel(uint32_t pixel, uint32_t *counts, uint32_t (*totals)[3]) {
  const uint32_t red = pixel >> 16 & 0xff;
  const uint32_t green = pixel >> 8 & 0xff;
  const uint32_t blue = pixel & 0xff;
  const uint32_t shade = red + green + blue;
  counts[shade]++;
  totals[shade][0] += red;
  totals[shade][1] += green;
  totals[shade][2] += blue;
}

static lv_color_t darkest_pit_share(const uint32_t *counts, uint32_t (*totals)[3],
  uint32_t wanted) {
  uint32_t taken = 0;
  uint32_t sums[3] = {0, 0, 0};
  for (int shade = 0; shade < RUNNER_PIT_SHADES && taken < wanted; shade++) {
    taken += counts[shade];
    for (int channel = 0; channel < 3; channel++) sums[channel] += totals[shade][channel];
  }
  if (!taken) return lv_color_hex(COLOUR_SURFACE_1);
  return lv_color_make((uint8_t)(sums[0] / taken), (uint8_t)(sums[1] / taken),
    (uint8_t)(sums[2] / taken));
}

static lv_obj_t *runner_band(const lv_image_dsc_t *part, int top) {
  lv_obj_t *band = lv_image_create(board);
  lv_obj_remove_style_all(band);
  lv_image_set_src(band, part);
  lv_obj_set_style_bg_color(band, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
  lv_obj_set_pos(band, 0, top);
  lv_obj_move_to_index(band, 0);
  return band;
}

static void draw_runner_skyline(int elapsed_ms) {
  if (!runner_skyline_band || runner_skyline_held) return;
  runner_skyline_wait_ms += elapsed_ms;
  const int tile = (int)runner_skyline_part.header.w;
  const int travelled = field_px(runner.scenery * 2 / RUNNER_SKYLINE_SLOWER);
  const int offset = -(travelled % tile);
  if (offset == lv_image_get_offset_x(runner_skyline_band)) return;
  const int step_ms = runner_skyline_step_ms ? runner_skyline_step_ms
    : ui_px(1000) > 1000 ? RUNNER_SKYLINE_STEP_MS : 0;
  const int capped = runner_skyline_wait_ms < step_ms;
  if (capped) return;
  runner_skyline_wait_ms = 0;
  lv_image_set_offset_x(runner_skyline_band, offset);
}

static void show_runner_art(void) {
  const int ready = runner_art[RUNNER_ART_RUN].data && runner_board_ready &&
    playing == GAME_RUNNER && !runner_hero;
  if (!ready) return;
  runner_hero = runner_art_image(runner_body);
  runner_hero_part = -1;
  runner_hero_tint = -1;
  lv_obj_set_style_image_recolor(runner_hero, lv_color_hex(RUNNER_BLINK_TINT), 0);
  lv_obj_set_style_opa(runner_body, LV_OPA_TRANSP, 0);
  hide_runner_shapes();
  make_runner_skins(RUNNER_SKIN_POST, 1, runner_post_cap);
  make_runner_skins(RUNNER_SKIN_FLAG_POLE, 1, runner_flag_pole);
  make_runner_skins(RUNNER_SKIN_FLAG, 1, runner_flag_parts[RUNNER_FLAG_PARTS - 1]);
  for (int i = 0; i < RUNNER_SPRING_SLOTS; i++) {
    make_runner_skins(RUNNER_SKIN_SPRING + i, 1, runner_springs[i]);
  }
  for (int i = 0; i < RUNNER_ROPES; i++) {
    make_runner_skins(RUNNER_SKIN_ANCHOR + i, 1, runner_rope_knots[i]);
    make_runner_skins(RUNNER_SKIN_GRIP + i, 1, runner_ropes[i]);
    make_runner_skins(RUNNER_SKIN_COLLAR + i * RUNNER_ROPE_COLLARS, RUNNER_ROPE_COLLARS,
      runner_ropes[i]);
  }
  make_runner_skins(RUNNER_SKIN_RING, RUNNER_SKIN_BUBBLE - RUNNER_SKIN_RING, runner_ring_chips[1]);
  make_runner_skins(RUNNER_SKIN_BUBBLE, 1, runner_hero);
  make_runner_skins(RUNNER_SKIN_EFFECT, RUNNER_SKIN_DUST - RUNNER_SKIN_EFFECT,
    runner_burst[RUNNER_BURST_PIECES - 1]);
  make_runner_skins(RUNNER_SKIN_DUST, RUNNER_SKIN_BEAM - RUNNER_SKIN_DUST, runner_dust[1]);
  make_runner_skins(RUNNER_SKIN_BEAM, RUNNER_SKIN_SHIMMER - RUNNER_SKIN_BEAM, runner_beam_core);
  make_runner_skins(RUNNER_SKIN_SHIMMER, 1, runner_skins[RUNNER_SKIN_BUBBLE].image);
  for (int i = 0; i < RUNNER_ROPES; i++) dress_runner_rope(i);
  const int halo = (int)runner_art[RUNNER_ART_GROUND_RIM].header.h / RUNNER_HALO_SHARE;
  runner_floor_seat = CHIP_INSET + runner_surface_row(&runner_art[RUNNER_ART_GROUND_RIM]) + halo;
  runner_ledge_seat = CHIP_INSET + runner_surface_row(&runner_art[RUNNER_ART_GIRDER]) + halo;
  dress_runner_beam();
  for (int i = 0; i < RUNNER_BAR_SLOTS; i++) dress_runner_bar(i);
  for (int i = 0; i < RUNNER_STACK_SLOTS; i++) runner_crate_looks[i] = -1;
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    runner_coins[i] = runner_art_image(runner_pickups[i]);
    runner_coin_parts[i] = -1;
  }
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    runner_flyer_art[i] = runner_art_image(runner_flyer_caps[i]);
    runner_flyer_parts[i] = -1;
    lv_obj_set_style_opa(runner_flyer_bodies[i], LV_OPA_TRANSP, 0);
    lv_obj_set_style_opa(runner_flyer_caps[i], LV_OPA_TRANSP, 0);
  }
  for (int i = 0; i < RUNNER_PLATFORMS; i++) dress_runner_ledge(runner_platforms[i]);
  for (int i = 0; i < RUNNER_GROUND_SLOTS; i++) dress_runner_ground(i);
  runner_art_ms = 0;
}

static void hide_runner_shapes(void) {
  lv_obj_add_flag(runner_post, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(runner_post_cap, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(runner_flag_pole, LV_OBJ_FLAG_HIDDEN);
  hide_from(runner_rope_knots, 0, RUNNER_ROPES);
  hide_from(runner_flag_parts, 0, RUNNER_FLAG_PARTS);
  hide_from(runner_springs, 0, RUNNER_SPRING_SLOTS);
  hide_from(runner_spring_bases, 0, RUNNER_SPRING_SLOTS);
  hide_from(runner_pickups, 0, RUNNER_PICKUPS);
  hide_from(runner_burst, 0, RUNNER_BURST_PIECES);
  hide_from(runner_dust, 0, 2);
  lv_obj_add_flag(runner_beam_glow, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(runner_beam_core, LV_OBJ_FLAG_HIDDEN);
  runner_beam_level = -1;
}

static void make_runner_skins(int first, int count, lv_obj_t *below) {
  for (int skin = first; skin < first + count; skin++) {
    runner_skins[skin] = (struct runner_skin_sprite){runner_art_image(below), -1, LV_OPA_COVER};
    below = runner_skins[skin].image;
  }
}

static void dress_runner_rope(int slot) {
  lv_obj_set_style_line_color(runner_ropes[slot], lv_color_hex(RUNNER_ROPE_STEEL), 0);
  lv_obj_t *shade = lv_line_create(board);
  lv_obj_remove_style_all(shade);
  lv_obj_set_style_line_color(shade, lv_color_hex(RUNNER_ROPE_SHADE), 0);
  lv_obj_set_style_line_width(shade, field_px(RUNNER_ROPE_SHADE_WIDTH), 0);
  lv_obj_set_style_line_rounded(shade, true, 0);
  lv_obj_add_flag(shade, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_to_index(shade, lv_obj_get_index(runner_ropes[slot]));
  runner_rope_shades[slot] = shade;
}

static void dress_runner_bar(int slot) {
  lv_obj_t *bar = runner_bars[slot];
  lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
  lv_obj_set_style_radius(bar, 0, 0);
  lv_obj_set_style_bg_image_src(bar, &runner_art[RUNNER_ART_BAR], 0);
  lv_obj_set_style_bg_image_tiled(bar, true, 0);
  static const lv_align_t ends[2] = {LV_ALIGN_LEFT_MID, LV_ALIGN_RIGHT_MID};
  for (int side = 0; side < 2; side++) {
    lv_obj_t *cap = lv_image_create(bar);
    lv_obj_remove_style_all(cap);
    lv_image_set_src(cap, &runner_art[RUNNER_ART_BAR_LEFT + side]);
    lv_obj_align(cap, ends[side], 0, 0);
    runner_bar_caps[slot][side] = cap;
  }
}

static void dress_runner_crate(int slot, int look) {
  if (runner_crate_looks[slot] == look) return;
  if (runner_crate_looks[slot] < 0) {
    lv_obj_set_style_bg_opa(runner_stacks[slot], LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(runner_stacks[slot], 0, 0);
  }
  runner_crate_looks[slot] = (int8_t)look;
  lv_obj_set_style_bg_image_src(runner_stacks[slot], &runner_art[RUNNER_ART_CRATE + look], 0);
}

static void show_runner_skin(int skin, int part) {
  show_runner_part(runner_skins[skin].image, &runner_skins[skin].part, part);
}

static void stand_runner_skin(int skin, int part, float x, float height) {
  base_runner_skin(skin, part, x, height, runner_seat_at(height));
}

static void hang_runner_skin(int skin, int part, float x, float height) {
  base_runner_skin(skin, part, x, height, 0);
}

static void base_runner_skin(int skin, int part, float x, float height, int seat) {
  show_runner_skin(skin, part);
  if (part < 0) return;
  const lv_image_dsc_t *picture = &runner_art[part];
  lv_obj_set_pos(runner_skins[skin].image, field_px(x) - (int)picture->header.w / 2,
    field_px(ground_top(height)) - (int)picture->header.h + seat);
}

static void centre_runner_skin(int skin, int part, float x, float middle, int seat) {
  show_runner_skin(skin, part);
  if (part < 0) return;
  place_runner_art(runner_skins[skin].image, field_px(x), field_px(ground_top(middle)) + seat);
}

static int runner_surface_row(const lv_image_dsc_t *picture) {
  const int rows = (int)picture->header.h / 2;
  const int width = (int)picture->header.w;
  int light[64];
  int most = 0;
  for (int row = 0; row < rows && row < 64; row++) {
    const uint8_t *pixel = picture->data + (size_t)row * picture->header.stride;
    int sum = 0;
    for (int x = 0; x < width; x++) sum += pixel[4 * x] + pixel[4 * x + 1] + pixel[4 * x + 2];
    light[row] = sum / width;
    most = LV_MAX(most, light[row]);
  }
  for (int row = 0; row < rows && row < 64; row++) {
    if (light[row] >= most * RUNNER_SURFACE_SHARE) return row;
  }
  return 0;
}

static int runner_seat_at(float height) {
  return height > 0 ? runner_ledge_seat : runner_floor_seat;
}

static int runner_hero_seat(void) {
  return runner.grounded && runner.height > 0 ? runner_ledge_seat : runner_floor_seat;
}

static void fade_runner_skin(int skin, int opa) {
  if (runner_skins[skin].opa == opa) return;
  runner_skins[skin].opa = (int16_t)opa;
  lv_obj_set_style_image_opa(runner_skins[skin].image, (lv_opa_t)opa, 0);
}

static lv_obj_t *runner_art_image(lv_obj_t *below) {
  lv_obj_t *image = lv_image_create(board);
  lv_obj_remove_style_all(image);
  lv_obj_add_flag(image, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_to_index(image, lv_obj_get_index(below) + 1);
  return image;
}

static void dress_runner_ledge(lv_obj_t *ledge) {
  lv_obj_set_style_bg_opa(ledge, LV_OPA_TRANSP, 0);
  lv_obj_set_style_radius(ledge, 0, 0);
  lv_obj_set_style_bg_image_src(ledge, &runner_art[RUNNER_ART_GIRDER], 0);
  lv_obj_set_style_bg_image_tiled(ledge, true, 0);
}

static void dress_runner_ground(int slot) {
  lv_obj_t *ground = runner_ground[slot];
  lv_obj_set_style_bg_opa(ground, LV_OPA_TRANSP, 0);
  lv_obj_set_style_radius(ground, 0, 0);
  lv_obj_set_style_bg_image_src(ground, &runner_art[RUNNER_ART_GROUND_BODY], 0);
  lv_obj_set_style_bg_image_tiled(ground, true, 0);
  lv_obj_t *rim = lv_image_create(ground);
  lv_obj_remove_style_all(rim);
  lv_image_set_src(rim, &runner_art[RUNNER_ART_GROUND_RIM]);
  lv_image_set_inner_align(rim, LV_IMAGE_ALIGN_TILE);
  lv_obj_set_size(rim, lv_pct(100), (int32_t)runner_art[RUNNER_ART_GROUND_RIM].header.h);
  runner_ground_rims[slot] = rim;
}

static void draw_runner_art(int elapsed_ms) {
  draw_runner_skyline(elapsed_ms);
  if (!runner_hero) return;
  runner_art_ms += elapsed_ms;
  draw_runner_coins();
  ring_runner_hero(elapsed_ms);
  draw_runner_sparkle(elapsed_ms);
  draw_runner_flyer_art();
  draw_runner_ground_rims();
}

static void draw_runner_hero(int elapsed_ms, float lift, int falling) {
  runner_blink_ms = runner.blinking_ms ? runner_blink_ms + elapsed_ms : 0;
  const int blinked = runner.blinking_ms && runner_blink_ms / RUNNER_BLINK_MS % 2;
  const int tint = blinked ? RUNNER_BLINK_SHARE : LV_OPA_TRANSP;
  if (tint != runner_hero_tint) {
    runner_hero_tint = tint;
    lv_obj_set_style_image_recolor_opa(runner_hero, (lv_opa_t)tint, 0);
  }
  const struct runner_rope *rope = runner_rope_held(&runner);
  if (rope && runner_part_ready(RUNNER_ART_HERO_HANG)) {
    hang_runner_hero(rope);
    return;
  }
  turn_runner_image(runner_hero, 0);
  show_runner_part(runner_hero, &runner_hero_part,
    falling ? runner_falling_pose(lift) : runner_hero_pose());
  const lv_image_dsc_t *pose = &runner_art[runner_hero_part];
  const int left = field_px(RUNNER_X + RUNNER_SIZE / 2) - (int)pose->header.w / 2;
  const int top = field_px(ground_top(lift)) - (int)pose->header.h + runner_hero_seat();
  lv_obj_set_pos(runner_hero, left, top);
}

static int8_t runner_falling_pose(float lift) {
  if (!runner_part_ready(RUNNER_ART_HERO_WHITE)) return RUNNER_ART_LAND;
  const float fallen = 1.0f - lift / RUNNER_BEAM_DROP;
  return (int8_t)(RUNNER_ART_HERO_WHITE + LV_MIN(RUNNER_WHITE_FRAMES - 1,
    (int)(fallen * RUNNER_WHITE_FRAMES)));
}

static int8_t runner_hero_pose(void) {
  if (runner_rope_held(&runner)) return RUNNER_ART_JUMP;
  if (!runner.grounded) return runner.rise > 0 ? RUNNER_ART_JUMP : RUNNER_ART_LAND;
  if (squash_ms > 0) return RUNNER_ART_LAND;
  const int step = (int)(runner.scenery * 2 / RUNNER_RUN_STRIDE);
  return (int8_t)(RUNNER_ART_RUN + step % RUNNER_RUN_FRAMES);
}

static void ring_runner_hero(int elapsed_ms) {
  const int shown = runner_hero_part >= 0 && runner.shields;
  runner_glow_ms = shown ? runner_glow_ms + elapsed_ms : 0;
  if (!shown) {
    show_runner_skin(RUNNER_SKIN_BUBBLE, -1);
    return;
  }
  const int level = (int)lroundf(runner_glow() * RUNNER_GLOW_LEVELS);
  const int frame = runner_glow_ms / RUNNER_BUBBLE_FRAME_MS % RUNNER_BUBBLE_FRAMES;
  show_runner_skin(RUNNER_SKIN_BUBBLE, RUNNER_ART_BUBBLE + frame);
  fade_runner_skin(RUNNER_SKIN_BUBBLE,
    RUNNER_BUBBLE_DIMMEST + (LV_OPA_COVER - RUNNER_BUBBLE_DIMMEST) * level / RUNNER_GLOW_LEVELS);
  const int part = runner_rope_held(&runner) ? RUNNER_ART_JUMP : runner_hero_part;
  const int tall = (int)runner_art[part].header.h;
  place_runner_art(runner_skins[RUNNER_SKIN_BUBBLE].image, field_px(RUNNER_X + RUNNER_SIZE / 2),
    field_px(ground_top(runner.height)) - tall / 2 + runner_hero_seat());
}

static void draw_runner_coins(void) {
  static const int8_t spin[] = {0, 1, 2, 3, 2, 1};
  const int turn = runner_art_ms / RUNNER_COIN_FRAME_MS;
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    const struct runner_pickup *pickup = &runner.pickups[i];
    const int shown = pickup->shown && pickup->x < RUNNER_WIDTH;
    const int shield = pickup->kind == RUNNER_SHIELD_CHIP;
    const int first = shield ? RUNNER_ART_SHIELD : RUNNER_ART_COIN;
    const int part = shown ? first + spin[(turn + i) % 6] : -1;
    show_runner_part(runner_coins[i], &runner_coin_parts[i], part);
    if (!shown) continue;
    const float half = (shield ? RUNNER_SHIELD_SIZE : RUNNER_PICKUP_SIZE) / 2;
    place_runner_art(runner_coins[i], field_px(pickup->x + half),
      field_px(ground_top(pickup->y + half)));
  }
}

static void draw_runner_flag_art(int shown, float x, float fade, int wave) {
  const float pole = x + RUNNER_FLAG_WIDTH / 2;
  stand_runner_skin(RUNNER_SKIN_FLAG_POLE, shown ? RUNNER_ART_FLAG_POLE : -1, pole, 0);
  const int cloth = shown && fade > 0;
  show_runner_skin(RUNNER_SKIN_FLAG, cloth ? RUNNER_ART_FLAG + wave : -1);
  if (!cloth) return;
  fade_runner_skin(RUNNER_SKIN_FLAG, (int)lroundf(LV_OPA_COVER * fade));
  lv_obj_set_pos(runner_skins[RUNNER_SKIN_FLAG].image, field_px(pole),
    field_px(ground_top(RUNNER_FLAG_HEIGHT)) + runner_floor_seat);
}

static void draw_runner_rope_art(int slot) {
  const struct runner_rope *rope = &runner.ropes[slot];
  if (rope->shown) lv_obj_remove_flag(runner_rope_shades[slot], LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(runner_rope_shades[slot], LV_OBJ_FLAG_HIDDEN);
  hang_runner_skin(RUNNER_SKIN_ANCHOR + slot, rope->shown ? RUNNER_ART_ROPE_ANCHOR : -1, rope->x,
    RUNNER_GROUND_Y - RUNNER_ROPE_TOP - RUNNER_ANCHOR_HOOK);
  const float grip = runner_rope_length(rope) - RUNNER_HANG_REACH - RUNNER_GRIP_ABOVE_FIST;
  const float across = sinf(rope->angle);
  const float down = cosf(rope->angle);
  const float top = RUNNER_GROUND_Y - RUNNER_ROPE_TOP;
  centre_runner_skin(RUNNER_SKIN_GRIP + slot, rope->shown ? RUNNER_ART_ROPE_GRIP : -1,
    rope->x + across * grip, top - down * grip, 0);
  turn_runner_image(runner_skins[RUNNER_SKIN_GRIP + slot].image, rope->angle);
  for (int i = 0; i < RUNNER_ROPE_COLLARS; i++) {
    const float along = grip * (float)(i + 1) / (RUNNER_ROPE_COLLARS + 1);
    centre_runner_skin(RUNNER_SKIN_COLLAR + slot * RUNNER_ROPE_COLLARS + i,
      rope->shown ? RUNNER_ART_ROPE_COLLAR : -1, rope->x + across * along, top - down * along, 0);
  }
}

static void turn_runner_image(lv_obj_t *image, float angle) {
  lv_image_set_rotation(image, (int32_t)lroundf(-angle * RUNNER_DEGREES * 10));
}

static void hang_runner_hero(const struct runner_rope *rope) {
  const float along = runner_rope_length(rope) - RUNNER_HANG_REACH + RUNNER_HANG_MIDDLE;
  show_runner_part(runner_hero, &runner_hero_part, RUNNER_ART_HERO_HANG);
  turn_runner_image(runner_hero, rope->angle);
  place_runner_art(runner_hero, field_px(rope->x + sinf(rope->angle) * along),
    field_px(RUNNER_ROPE_TOP + cosf(rope->angle) * along));
}

static void draw_runner_portal_art(int on_field, float passed, int up) {
  const struct runner_portal *portal = &runner.portal;
  const float centre = portal->x + RUNNER_RING_WIDTH / 2;
  const int frame = runner_ring_ms / RUNNER_PORTAL_FRAME_MS;
  const float bottoms[2] = {portal->entry, portal->exit};
  const float left[2] = {1.0f - passed, 1.0f};
  for (int i = 0; i < 2; i++) {
    const int ring = on_field && left[i] > 0;
    const int opa = (int)lroundf(LV_OPA_COVER * left[i]);
    centre_runner_skin(RUNNER_SKIN_RING + i,
      ring ? RUNNER_ART_PORTAL + (frame + 2 * i) % RUNNER_PORTAL_FRAMES : -1, centre,
      bottoms[i] + RUNNER_RING_HEIGHT / 2, 0);
    centre_runner_skin(RUNNER_SKIN_ORB + i, ring ? RUNNER_ART_PORTAL_ORB : -1, centre,
      runner_orb_middle(bottoms[i], up), 0);
    fade_runner_skin(RUNNER_SKIN_RING + i, opa);
    fade_runner_skin(RUNNER_SKIN_ORB + i, opa);
  }
  const float from = fminf(portal->entry, portal->exit) + RUNNER_RING_HEIGHT;
  const float to = fmaxf(portal->entry, portal->exit);
  for (int i = 0; i < RUNNER_RING_JOINS; i++) {
    const int skin = RUNNER_SKIN_ORB + 2 + i;
    const float middle = from + (to - from) * ((float)i + 1) / (RUNNER_RING_JOINS + 1);
    centre_runner_skin(skin, on_field ? RUNNER_ART_PORTAL_ORB : -1, centre, middle, 0);
    fade_runner_skin(skin, RUNNER_RING_JOIN_OPA);
  }
}

static float runner_orb_middle(float bottom, int up) {
  const int step = runner_ring_ms / RUNNER_RING_STEP_MS % RUNNER_RING_STEPS;
  const float share = (float)(up ? step : RUNNER_RING_STEPS - 1 - step) / (RUNNER_RING_STEPS - 1);
  const float room = RUNNER_RING_HEIGHT - 2 * RUNNER_RING_BORDER - RUNNER_RING_CHIP;
  return bottom + RUNNER_RING_BORDER + room * share + RUNNER_RING_CHIP / 2;
}

static void draw_runner_effect(void) {
  const int death = runner_effect_first == RUNNER_ART_DEATH;
  const int spent_ms = RUNNER_BURST_MS - runner_burst_ms;
  const int span_ms = death ? RUNNER_DEATH_MS : RUNNER_EFFECT_MS;
  const int frames = death ? RUNNER_DEATH_FRAMES : RUNNER_EFFECT_FRAMES;
  const int shown = runner_burst_ms > 0 && spent_ms < span_ms;
  const int frame = LV_MIN(frames - 1, spent_ms * frames / span_ms);
  const int part = shown ? runner_effect_first + frame : -1;
  const float x = RUNNER_X + RUNNER_SIZE / 2;
  if (death) stand_runner_skin(RUNNER_SKIN_EFFECT, part, x, runner_burst_height);
  else {
    const int shatter = runner_effect_first == RUNNER_ART_SHATTER;
    centre_runner_skin(RUNNER_SKIN_EFFECT, part, x,
      runner_burst_height + (shatter ? RUNNER_HERO_TALL / 2 : 0), runner_seat_at(runner_burst_height));
  }
  fade_runner_skin(RUNNER_SKIN_EFFECT, LV_OPA_COVER);
  if (death) draw_runner_crash(spent_ms);
}

static void scatter_runner_debris(void) {
  for (int i = 0; i < RUNNER_PARTICLES; i++) {
    struct runner_particle *particle = &runner_particles[i];
    const int spark = i >= RUNNER_PARTICLES - RUNNER_SPARKS;
    const float angle = FULL_TURN * (0.03f + 0.44f * runner_scatter(i, 1));
    const float speed = spark ? 520.0f + 420.0f * runner_scatter(i, 2)
      : 260.0f + 380.0f * runner_scatter(i, 2);
    particle->across = cosf(angle) * speed;
    particle->up = sinf(angle) * speed;
    particle->x = RUNNER_X + RUNNER_SIZE / 2 + (runner_scatter(i, 3) - 0.5f) * RUNNER_SIZE * 0.6f;
    particle->height = runner_burst_height + RUNNER_SIZE * (0.2f + 0.6f * runner_scatter(i, 4));
    particle->life_ms = spark ? 300 + (int)(250.0f * runner_scatter(i, 5))
      : 650 + (int)(300.0f * runner_scatter(i, 5));
    particle->spin = spark ? 0.0f : (runner_scatter(i, 6) - 0.5f) * 2.0f * RUNNER_DEBRIS_SPIN;
    const float heading = atan2f(-particle->up, particle->across) * 360.0f / FULL_TURN;
    const int turn = (int)lroundf((heading - RUNNER_SPARK_HEADING) / (360.0f / RUNNER_TURNS));
    particle->turn = (int8_t)(spark ? ((turn % RUNNER_TURNS) + RUNNER_TURNS) % RUNNER_TURNS
      : i % RUNNER_TURNS);
    particle->first = (int16_t)(spark ? RUNNER_ART_SPARK
      : RUNNER_ART_DEBRIS + i % RUNNER_DEBRIS_KINDS * RUNNER_TURNS);
  }
}

static float runner_scatter(int index, int salt) {
  uint32_t value = (uint32_t)index * 7919u + (uint32_t)salt * 104729u +
    (uint32_t)runner_lives_lost * 15485863u;
  value ^= value >> 16;
  value *= 0x7feb352du;
  value ^= value >> 15;
  value *= 0x846ca68bu;
  value ^= value >> 16;
  return (float)(value & 0xffff) / 65535.0f;
}

static void draw_runner_crash(int spent_ms) {
  const int live = runner_burst_ms > 0;
  const float x = RUNNER_X + RUNNER_SIZE / 2;
  const int seat = runner_seat_at(runner_burst_height);
  const int flash = live && spent_ms < RUNNER_FLASH_MS;
  centre_runner_skin(RUNNER_SKIN_FLASH, flash ? RUNNER_ART_IMPACT + 1 : -1, x,
    runner_burst_height + RUNNER_HERO_TALL / 2, seat);
  fade_runner_skin(RUNNER_SKIN_FLASH, LV_OPA_COVER);
  const int shock = live && spent_ms < RUNNER_SHOCK_MS;
  centre_runner_skin(RUNNER_SKIN_SHOCK, shock ? RUNNER_ART_SHOCK + spent_ms * RUNNER_EFFECT_FRAMES /
    RUNNER_SHOCK_MS : -1, x, runner_burst_height, seat);
  for (int i = 0; i < RUNNER_PARTICLES; i++) draw_runner_particle(i, live ? spent_ms : -1);
}

static void draw_runner_particle(int index, int spent_ms) {
  const struct runner_particle *particle = &runner_particles[index];
  const int skin = RUNNER_SKIN_PARTICLE + index;
  if (spent_ms < 0 || spent_ms >= particle->life_ms) {
    show_runner_skin(skin, -1);
    return;
  }
  const float seconds = (float)spent_ms / 1000.0f;
  const float x = particle->x + particle->across * seconds;
  const float flight = particle->height + particle->up * seconds -
    RUNNER_DEBRIS_GRAVITY * seconds * seconds / 2;
  const float height = runner_burst_height < 0 ? flight : fmaxf(flight, RUNNER_DEBRIS_REST);
  const int spun = particle->turn + (int)floorf(particle->spin * seconds);
  const int turn = ((spun % RUNNER_TURNS) + RUNNER_TURNS) % RUNNER_TURNS;
  centre_runner_skin(skin, particle->first + turn, x, height, 0);
  fade_runner_skin(skin, LV_OPA_COVER);
}

static void draw_runner_dust_art(float t, float out) {
  const int shown = runner_dust_ms > 0;
  const int part = shown ? RUNNER_ART_DUST + LV_MIN(RUNNER_DUST_FRAMES - 1,
    (int)(t * RUNNER_DUST_FRAMES)) : -1;
  for (int i = 0; i < 2; i++) {
    const float side = i ? 1.0f : -1.0f;
    stand_runner_skin(RUNNER_SKIN_DUST + i, part,
      RUNNER_X + RUNNER_SIZE / 2 + side * (RUNNER_SIZE / 2 + out), runner.height);
  }
}

static void draw_runner_sparkle(int elapsed_ms) {
  const int spent_ms = RUNNER_SPARKLE_MS - count_down(&runner_sparkle_ms, elapsed_ms);
  const int frame = LV_MIN(RUNNER_EFFECT_FRAMES - 1, spent_ms * RUNNER_EFFECT_FRAMES /
    RUNNER_SPARKLE_MS);
  const int shown = runner_sparkle_ms > 0 && runner_hero_part >= 0;
  centre_runner_skin(RUNNER_SKIN_SPARKLE, shown ? RUNNER_ART_SPARKLE + frame : -1,
    RUNNER_X + RUNNER_SIZE / 2 + RUNNER_SPARKLE_AHEAD, runner.height + RUNNER_HERO_TALL / 2,
    runner_hero_seat());
}

static void draw_runner_flyer_art(void) {
  const int flicker = runner_art_ms / RUNNER_FLYER_FRAME_MS;
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    const struct runner_flyer *flyer = &runner.flyers[i];
    const int on_field = flyer->shown && flyer->x < RUNNER_WIDTH &&
      flyer->x + RUNNER_FLYER_SIZE > 0;
    show_runner_part(runner_flyer_art[i], &runner_flyer_parts[i],
      on_field ? RUNNER_ART_FLYER + (flicker + i) % RUNNER_FLYER_FRAMES : -1);
    if (!on_field) continue;
    const float half = RUNNER_FLYER_SIZE / 2;
    const int middle = field_px(ground_top(runner_flyer_height(&runner, flyer) + half));
    const int ball = (int)runner_art[runner_flyer_parts[i]].header.h;
    lv_obj_set_pos(runner_flyer_art[i], field_px(flyer->x + half) - ball / 2, middle - ball / 2);
  }
}

static void draw_runner_ground_rims(void) {
  const int tile = (int)runner_art[RUNNER_ART_GROUND_RIM].header.w;
  const int travelled = field_px(runner.scenery * 2);
  for (int i = 0; i < RUNNER_GROUND_SLOTS; i++) {
    const int start = lv_obj_get_x(runner_ground[i]) + travelled;
    const int offset = -(((start % tile) + tile) % tile);
    if (lv_image_get_offset_x(runner_ground_rims[i]) != offset) {
      lv_image_set_offset_x(runner_ground_rims[i], offset);
    }
  }
}

static void show_runner_part(lv_obj_t *image, int16_t *shown, int part) {
  if (part < 0) {
    if (*shown >= 0) lv_obj_add_flag(image, LV_OBJ_FLAG_HIDDEN);
    *shown = -1;
    return;
  }
  if (*shown == part) return;
  if (*shown < 0) lv_obj_remove_flag(image, LV_OBJ_FLAG_HIDDEN);
  *shown = (int16_t)part;
  lv_image_set_src(image, &runner_art[part]);
}

static void place_runner_art(lv_obj_t *image, int x, int y) {
  const lv_image_dsc_t *picture = lv_image_get_src(image);
  lv_obj_set_pos(image, x - (int)picture->header.w / 2, y - (int)picture->header.h / 2);
}

static void forget_runner_art(void) {
  strip_runner_art();
  runner_child_sprites = 0;
  if (runner_backdrop.data) {
    lv_image_cache_drop(&runner_sky_part);
    lv_image_cache_drop(&runner_skyline_part);
    lv_image_cache_drop(&runner_backdrop);
    memset(&runner_backdrop, 0, sizeof runner_backdrop);
  }
  if (runner_art[RUNNER_ART_RUN].data) {
    for (int i = 0; i < RUNNER_ART_PARTS; i++) lv_image_cache_drop(&runner_art[i]);
    memset(runner_art, 0, sizeof runner_art);
  }
  if (handlers.drop_art) handlers.drop_art(UI_GAME_ART_SPRITES);
}

static void strip_runner_art(void) {
  if (!runner_board_ready) return;
  runner_board_ready = 0;
  if (runner_sky_band) {
    lv_obj_delete(runner_sky_band);
    lv_obj_set_style_bg_color(board, lv_color_hex(COLOUR_SURFACE_1), 0);
  }
  if (runner_skyline_band) lv_obj_delete(runner_skyline_band);
  runner_sky_band = NULL;
  runner_skyline_band = NULL;
  runner_backdrop_shown = 0;
  if (!runner_hero) return;
  lv_obj_delete(runner_hero);
  runner_hero = NULL;
  for (int i = 0; i < RUNNER_PICKUPS; i++) lv_obj_delete(runner_coins[i]);
  for (int i = 0; i < RUNNER_FLYERS; i++) lv_obj_delete(runner_flyer_art[i]);
  for (int i = 0; i < RUNNER_PLATFORMS; i++) {
    lv_obj_set_style_bg_image_src(runner_platforms[i], NULL, 0);
  }
  for (int i = 0; i < RUNNER_GROUND_SLOTS; i++) {
    lv_obj_set_style_bg_image_src(runner_ground[i], NULL, 0);
    lv_obj_delete(runner_ground_rims[i]);
  }
  for (int i = 0; i < RUNNER_SKINS; i++) lv_obj_delete(runner_skins[i].image);
  for (int i = 0; i < RUNNER_ROPES; i++) lv_obj_delete(runner_rope_shades[i]);
  for (int i = 0; i < RUNNER_STACK_SLOTS; i++) {
    lv_obj_set_style_bg_image_src(runner_stacks[i], NULL, 0);
  }
  for (int i = 0; i < RUNNER_BAR_SLOTS; i++) {
    lv_obj_set_style_bg_image_src(runner_bars[i], NULL, 0);
    for (int side = 0; side < 2; side++) lv_obj_delete(runner_bar_caps[i][side]);
  }
}

static void place_field_chip(lv_obj_t *object, float x, float y, float width, float height) {
  const int left = field_px(x);
  const int top = field_px(y);
  place(object, left + CHIP_INSET, top + CHIP_INSET, field_px(x + width) - left - 2 * CHIP_INSET,
    field_px(y + height) - top - 2 * CHIP_INSET);
}

static void hide_from(lv_obj_t *const *objects, int from, int count) {
  for (int i = from; i < count; i++) lv_obj_add_flag(objects[i], LV_OBJ_FLAG_HIDDEN);
}

static float ground_top(float height) {
  return RUNNER_GROUND_Y - height;
}

static void count_runner_score(int elapsed_ms) {
  advance_roll(&runner_thousands, elapsed_ms);
  if (runner_million_ms && !count_down(&runner_million_ms, elapsed_ms)) light_runner_score();
  runner_count_ms += elapsed_ms;
  if (runner_count_ms < RUNNER_COUNT_MS) return;
  runner_count_ms = 0;
  const int behind = runner.score - runner_shown_score;
  if (behind <= 0) return;
  runner_shown_score += behind / 2 > 1 ? behind / 2 : 1;
  show_runner_score();
}

static void fill_runner_score(void) {
  runner_shown_score = RUNNER_TOP_SCORE;
  start_runner_wave();
  play_sound("win");
}

static void show_runner_score(void) {
  const int value = runner_shown_score;
  char text[SCORE_TEXT];
  const int groups = value >= 1000000 ? 3 : value >= 1000 ? 2 : 1;
  snprintf(text, sizeof text, groups > 1 ? "%03d" : "%d", value % 1000);
  lv_label_set_text(runner_units, text);
  int right = place_runner_group(runner_units, SCREEN_PAD);
  if (groups > 1) {
    const int thousands = value / 1000 % 1000;
    snprintf(text, sizeof text, groups > 2 ? "%03d," : "%d,", thousands);
    roll_text(&runner_thousands, thousands, text);
    right = anchor_roll(&runner_thousands, right) - HEADER_GAP;
  } else {
    runner_thousands.value = -1;
    runner_thousands.roll_ms = 0;
    for (int j = 0; j < 2; j++) lv_obj_add_flag(runner_thousands.labels[j], LV_OBJ_FLAG_HIDDEN);
  }
  if (groups > 2) {
    const int millions = value / 1000000;
    snprintf(text, sizeof text, "%d,", millions);
    lv_label_set_text(runner_millions, text);
    right = place_runner_group(runner_millions, right);
    if (millions != runner_shown_millions) {
      runner_million_ms = RUNNER_MILLION_MS;
      start_runner_wave();
      play_sound("win");
    }
    runner_shown_millions = millions;
  } else {
    lv_obj_add_flag(runner_millions, LV_OBJ_FLAG_HIDDEN);
  }
  light_runner_score();
  lv_label_set_text(stage_score, "Score:");
  anchor_label(stage_score, right + HEADER_GAP);
}

static int place_runner_group(lv_obj_t *label, int right) {
  lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
  lv_obj_update_layout(label);
  lv_obj_align(label, LV_ALIGN_TOP_RIGHT, -right, SCORE_Y);
  return right + lv_obj_get_width(label);
}

static void light_runner_score(void) {
  const int lit = runner_million_ms || runner_shown_score >= RUNNER_TOP_SCORE;
  const lv_color_t colour = lv_color_hex(lit ? COLOUR_BRAND_YELLOW : COLOUR_TEXT_1);
  lv_obj_set_style_text_color(runner_units, colour, 0);
  lv_obj_set_style_text_color(runner_millions, colour, 0);
  for (int j = 0; j < 2; j++) lv_obj_set_style_text_color(runner_thousands.labels[j], colour, 0);
}

static void group_digits(int value, char *text, size_t size) {
  if (value >= RUNNER_COMPACT_SCORE) {
    snprintf(text, size, "%d.%dM", value / 1000000, value / 100000 % 10);
  } else {
    ui_group_digits(value, text, size);
  }
}


static void build_racer(void) {
  size_board();
  racer_start(&racer, racer_seed ? racer_seed : lv_tick_get() | 1);
  ui_racer_build(board);
  ui_racer_draw(&racer, 0);
  play_sound("serve");
  play_cue("v-lets-go");
}

static void racer_sound(unsigned events) {
  if (!events) return;
  play_racer_sounds(events);
  if (events & RACER_LINE_DONE) ui_racer_take_chip(racer.line_points);
  else if (events & RACER_CHIP_TAKEN) ui_racer_take_chip(racer.last_points);
  settle_racer_events(events);
}

static void play_racer_sounds(unsigned events) {
  if (events & RACER_FALL) play_sound("fall");
  else if (events & RACER_LIFE_LOST) play_sound("crash");
  else if (events & RACER_SHIELD_BREAK) play_sound("wall");
  else if (events & RACER_LIFE_TAKEN) play_sound("life");
  else if (events & RACER_SHIELD_TAKEN) play_sound("hop");
  else if (events & RACER_CHIP_TAKEN) play_sound("eat");
  else if (events & RACER_GEAR_UP) play_sound("shift-up");
  else if (events & RACER_GEAR_DOWN) play_sound("shift-down");
  else if (events & (RACER_STAGE | RACER_TAKE_OFF)) play_sound("point");
  else if (events & RACER_RUMBLE) play_sound("wall");
  cue_racer_events(events);
}

static void settle_racer_events(unsigned events) {
  const unsigned header = RACER_LIFE_LOST | RACER_LIFE_TAKEN | RACER_SHIELD_TAKEN |
    RACER_SHIELD_BREAK | RACER_CHIP_TAKEN;
  if (events & header) update_score();
  if (events & RACER_LIFE_LOST) note_idle_crash();
  if (events & RACER_GAME_OVER) {
    end_after(events & RACER_FALL ? RACER_FALL_MS : RACER_END_MS, 0, racer.distance);
  }
}

static void show_racer_score(void) {
  struct rolling_number *roll = &score_rolls[0];
  if (racer.distance != roll->value) {
    char metres[METRES_TEXT];
    ui_racer_metres(racer.distance, metres, sizeof metres);
    roll->value = racer.distance;
    roll->roll_ms = 0;
    lv_label_set_text_fmt(roll->labels[roll->current], "%s m", metres);
  }
  lv_label_set_text(stage_score, "");
  anchor_roll(roll, SCREEN_PAD);
  const int slots = game_difficulty_free_play() ? unlimited_slots()
    : lives_slots(racer_start_lives(), racer.lives);
  show_lives(slots, racer.lives);
  show_racer_shield_marks(slots);
}

static void show_racer_shield_marks(int life_slots) {
  const lv_image_dsc_t *art = ui_game_mark(UI_MARK_SHIELD);
  const int lives_left = SCREEN_WIDTH - SCREEN_PAD - life_slots * (LIFE_BALL + LIFE_GAP) + LIFE_GAP;
  const int width = art ? (int)art->header.w : LIFE_BALL;
  const int height = art ? (int)art->header.h : LIFE_BALL * 2 / 3;
  for (int i = 0; i < RUNNER_MOST_SHIELDS; i++) {
    lv_obj_t *mark = shield_marks[i];
    if (i >= racer.shields) {
      lv_obj_add_flag(mark, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    const int x = lives_left - SHIELD_MARK_GAP - width - i * (width + LIFE_GAP);
    lv_obj_set_style_opa(mark, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_image_src(mark, art, 0);
    lv_obj_set_style_border_width(mark, art ? 0 : SHIELD_MARK_BORDER, 0);
    lv_obj_set_style_border_color(mark, lv_color_hex(RACER_SHIELD_COLOUR), 0);
    place(mark, x, shield_mark_top() + (LIFE_BALL - height) / 2, width, height);
    lv_obj_remove_flag(mark, LV_OBJ_FLAG_HIDDEN);
  }
}

static int replay_allowed(void) {
  return !ok_is_action[playing] || ui_clock_ms() >= replay_at;
}

static int beats(int score, int best) {
  return lower_score_wins[playing] ? golf_new_best(score, best) : score > best;
}

static void set_sheet_detail(void) {
  char paused[UI_TEXT] = "Paused";
  const int marked = mode == MODE_BUILT_IN && !for_two() &&
    game_difficulty() != GAME_DIFFICULTY_NORMAL;
  if (marked) snprintf(paused, sizeof paused, "Paused · %s", difficulty_names[game_difficulty()]);
  if (mode == MODE_FILE && file_place == UI_GAME_PLACE_LOST) {
    lv_label_set_text(sheet_detail, "Paused\n" UI_PLACE_LOST_TEXT);
    return;
  }
  if (mode != MODE_BUILT_IN || playing != GAME_GOLF) {
    lv_label_set_text(sheet_detail, paused);
    return;
  }
  const int player = ui_game_player_to_play();
  if (for_two()) {
    if (player) {
      lv_label_set_text_fmt(sheet_detail, "Paused · hole %d · Player %d's turn", golf.hole + 1,
        player);
    } else {
      lv_label_set_text_fmt(sheet_detail, "Paused · hole %d", golf.hole + 1);
    }
    return;
  }
  const int strokes = golf_strokes_between(&golf, 0, GOLF_HOLES);
  lv_label_set_text_fmt(sheet_detail, "%s · hole %d · %d stroke%s", paused, golf.hole + 1,
    strokes, strokes == 1 ? "" : "s");
}

static void build_golf_hud(void) {
  golf_meta = ui_text(stage, ui_fonts.meta, COLOUR_TEXT_2, "");
  golf_power_box = lv_obj_create(stage);
  lv_obj_remove_style_all(golf_power_box);
  lv_obj_remove_flag(golf_power_box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(golf_power_box, GOLF_BAR_BOX, GOLF_BAR_TOP + GOLF_BAR_HEIGHT + ui_px(40));
  lv_obj_add_flag(golf_power_box, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  golf_power_track = chip(golf_power_box, COLOUR_SURFACE_3, GOLF_BAR_RADIUS);
  golf_power_fill = lv_obj_create(golf_power_box);
  lv_obj_remove_style_all(golf_power_fill);
  lv_obj_add_event_cb(golf_power_fill, draw_golf_power_fill, LV_EVENT_DRAW_MAIN, NULL);
  golf_power_mark = chip(golf_power_box, COLOUR_TEXT_1, ui_px(3));
  lv_obj_t *label = ui_text(golf_power_box, ui_fonts.meta, COLOUR_TEXT_2, "Power");
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, GOLF_BAR_TOP + GOLF_BAR_HEIGHT + ui_px(14));
  plain_golf_power();
}

static void dress_golf_power(void) {
  const lv_image_dsc_t *frame = ui_game_mark(UI_MARK_GAUGE_FRAME);
  if (!golf_power_track || !frame) {
    plain_golf_power();
    return;
  }
  const int width = (int)frame->header.w;
  const int height = (int)frame->header.h;
  lv_obj_set_style_bg_opa(golf_power_track, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_image_src(golf_power_track, frame, 0);
  place(golf_power_track, (GOLF_BAR_BOX - width) / 2, GOLF_BAR_TOP + (GOLF_BAR_HEIGHT - height) / 2,
    width, height);
  lv_obj_set_style_bg_opa(golf_power_mark, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_image_src(golf_power_mark, ui_game_mark(UI_MARK_GAUGE_MARKER), 0);
  golf_shown_power_ms = -1;
  lv_obj_invalidate(golf_power_fill);
}

static void plain_golf_power(void) {
  if (!golf_power_track) return;
  lv_obj_set_style_bg_image_src(golf_power_track, NULL, 0);
  lv_obj_set_style_bg_opa(golf_power_track, LV_OPA_COVER, 0);
  place(golf_power_track, (GOLF_BAR_BOX - GOLF_BAR_WIDTH) / 2, GOLF_BAR_TOP, GOLF_BAR_WIDTH,
    GOLF_BAR_HEIGHT);
  lv_obj_set_style_bg_image_src(golf_power_mark, NULL, 0);
  lv_obj_set_style_bg_opa(golf_power_mark, LV_OPA_COVER, 0);
  golf_shown_power_ms = -1;
  lv_obj_invalidate(golf_power_fill);
}

static void build_golf(void) {
  size_board();
  show_golf_field();
  golf_turn_end(&golf_turn);
  golf_start(&golf);
  golf_ball = chip(board, COLOUR_TEXT_1, LV_RADIUS_CIRCLE);
  lv_obj_add_event_cb(golf_ball, draw_golf_dimples, LV_EVENT_DRAW_MAIN_END, NULL);
  lv_obj_add_event_cb(golf_ball, draw_golf_flag_over_ball, LV_EVENT_DRAW_MAIN_END, NULL);
  lv_obj_set_style_shadow_color(golf_ball, lv_color_hex(0x000000), 0);
  lv_obj_set_style_shadow_opa(golf_ball, GOLF_SHADOW_OPA, 0);
  lv_obj_set_style_shadow_width(golf_ball, field_px(GOLF_SHADOW_SOFT), 0);
  lv_obj_set_style_shadow_offset_x(golf_ball, field_px(GOLF_SHADOW_ACROSS), 0);
  lv_obj_set_style_shadow_offset_y(golf_ball, field_px(GOLF_SHADOW_DOWN), 0);
  golf_roll_reset(&golf_roll);
  build_golf_hole();
  place_golf_power();
  draw_golf(0);
}

static void show_golf_field(void) {
  if (!golf_field_image.data || playing != GAME_GOLF) return;
  lv_obj_set_style_bg_image_src(board, &golf_field_image, 0);
}

static void forget_golf_field(void) {
  if (golf_field_image.data) {
    lv_obj_set_style_bg_image_src(board, NULL, 0);
    lv_image_cache_drop(&golf_field_image);
    memset(&golf_field_image, 0, sizeof golf_field_image);
  }
  if (handlers.drop_art) handlers.drop_art(UI_GAME_ART_FIELD);
}

static void build_golf_hole(void) {
  if (golf_course) lv_obj_delete(golf_course);
  golf_course = lv_obj_create(board);
  lv_obj_remove_style_all(golf_course);
  lv_obj_remove_flag(golf_course, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(golf_course, board_width(), board_height());
  golf_lines_used = 0;
  memset(golf_burst, 0, sizeof golf_burst);
  memset(golf_blockers, 0, sizeof golf_blockers);
  memset(golf_windmill, 0, sizeof golf_windmill);
  golf_halo = NULL;
  golf_coin = NULL;
  build_golf_course_shapes(golf.course);
  build_golf_marks();
  lv_obj_move_foreground(golf_ball);
  lv_obj_remove_flag(golf_ball, LV_OBJ_FLAG_HIDDEN);
  golf_burst_ms = 0;
  golf_hole_age_ms = 0;
  golf_shown_power_ms = -1;
  golf_aim_visible = 1;
  clear_golf_marks();
}

static void build_golf_course_shapes(const struct golf_hole *hole) {
  build_golf_tubes(hole);
  build_golf_lane(hole);
  build_golf_zones(hole);
  lv_obj_t *tee = golf_chip(COLOUR_SURFACE_3, hole->tee.x - GOLF_TEE_SIZE / 2,
    hole->tee.y - GOLF_TEE_SIZE / 2, GOLF_TEE_SIZE, GOLF_TEE_SIZE);
  lv_obj_set_style_radius(tee, ui_px(8), 0);
  build_golf_tunnels(hole);
  build_golf_solids(hole);
  build_golf_movers(hole);
  build_golf_coin(hole);
  build_golf_cup(hole);
}

static void build_golf_coin(const struct golf_hole *hole) {
  if (!golf_has_coin(hole)) return;
  golf_coin = golf_chip(COLOUR_BRAND_YELLOW, 0, 0, 0, 0);
  lv_obj_set_style_radius(golf_coin, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_color(golf_coin, lv_color_hex(GOLF_COIN_RIM_COLOUR), 0);
  lv_obj_set_style_border_width(golf_coin, GOLF_COIN_RIM, 0);
  place_golf_circle(golf_coin, hole->coin.x, hole->coin.y, GOLF_COIN_RADIUS);
}

static void build_golf_tubes(const struct golf_hole *hole) {
  for (int i = 0; i < golf_tunnel_count(hole); i++) {
    const struct golf_tunnel *tunnel = &hole->tunnels[i];
    const float left = fminf(tunnel->mouth.x, tunnel->exit.x) - GOLF_TUBE_DOT;
    const float top = fminf(tunnel->mouth.y, tunnel->exit.y) - GOLF_TUBE_DOT;
    golf_sketch(left, top, fabsf(tunnel->exit.x - tunnel->mouth.x) + 2 * GOLF_TUBE_DOT,
      fabsf(tunnel->exit.y - tunnel->mouth.y) + 2 * GOLF_TUBE_DOT, draw_golf_tube,
      LV_EVENT_DRAW_MAIN, tunnel);
  }
}

static void build_golf_lane(const struct golf_hole *hole) {
  golf_lane_pass(hole, GOLF_OUTLINE_COLOUR, GOLF_EDGE_PX + GOLF_OUTLINE_PX);
  golf_lane_pass(hole, GOLF_LANE_EDGE_COLOUR, GOLF_EDGE_PX);
  golf_lane_pass(hole, GOLF_LANE_COLOUR, 0);
}

static void golf_lane_pass(const struct golf_hole *hole, uint32_t colour, int grow) {
  for (int i = 0; i < golf_piece_count(hole); i++) golf_piece(&hole->pieces[i], colour, grow);
}

static void golf_piece(const struct golf_piece *piece, uint32_t colour, int grow) {
  const int width = field_px(2 * piece->half_width) + 2 * grow;
  if (piece->kind == GOLF_ARC) {
    golf_arc(piece, colour, width);
    return;
  }
  if (piece->x1 == piece->x2 || piece->y1 == piece->y2) {
    golf_strip_chip(piece, colour, grow);
    return;
  }
  const int round = piece->corner >= piece->half_width;
  const float length = hypotf(piece->x2 - piece->x1, piece->y2 - piece->y1);
  const float reach = round ? 0 : piece->half_width + (float)grow / field_px(1000) * 1000;
  const float along_x = (piece->x2 - piece->x1) / length * reach;
  const float along_y = (piece->y2 - piece->y1) / length * reach;
  const struct golf_wall centre = {piece->x1 - along_x, piece->y1 - along_y, piece->x2 + along_x,
    piece->y2 + along_y, piece->half_width, GOLF_BLOCK};
  lv_obj_t *line = golf_line_px(&centre, colour, LV_OPA_COVER, width);
  lv_obj_set_style_line_rounded(line, round, 0);
}

static void golf_strip_chip(const struct golf_piece *piece, uint32_t colour, int grow) {
  const float half = piece->half_width;
  const int left = field_px(fminf(piece->x1, piece->x2) - half) - grow;
  const int top = field_px(fminf(piece->y1, piece->y2) - half) - grow;
  const int right = field_px(fmaxf(piece->x1, piece->x2) + half) + grow;
  const int bottom = field_px(fmaxf(piece->y1, piece->y2) + half) + grow;
  lv_obj_t *strip = chip(golf_course, colour, field_px(piece->corner) + grow);
  place(strip, left, top, right - left, bottom - top);
}

static void golf_arc(const struct golf_piece *piece, uint32_t colour, int width) {
  lv_obj_t *arc = lv_arc_create(golf_course);
  lv_obj_remove_style_all(arc);
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_color(arc, lv_color_hex(colour), LV_PART_MAIN);
  lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, width, LV_PART_MAIN);
  const int round = piece->corner >= piece->half_width;
  lv_obj_set_style_arc_rounded(arc, round, LV_PART_MAIN);
  const float sweep = fabsf(piece->sweep_degrees);
  const float start = piece->sweep_degrees < 0 ? piece->start_degrees + piece->sweep_degrees
    : piece->start_degrees;
  const float first = fmodf(fmodf(start, 360.0f) + 360.0f, 360.0f);
  lv_arc_set_bg_angles(arc, first, fmodf(first + sweep, 360.0f));
  const int outer = field_px(piece->radius) + (width + 1) / 2;
  place(arc, field_px(piece->x1) - outer, field_px(piece->y1) - outer, 2 * outer, 2 * outer);
}

static void build_golf_zones(const struct golf_hole *hole) {
  for (int i = 0; i < golf_slope_count(hole); i++) build_golf_slope(&hole->slopes[i]);
  for (int i = 0; i < golf_water_count(hole); i++) {
    const struct golf_zone *water = &hole->water[i];
    lv_obj_t *zone = golf_chip(COLOUR_BRAND_BLUE, water->x, water->y, water->width, water->height);
    lv_obj_set_style_radius(zone, field_px(GOLF_SAND_RADIUS), 0);
    lv_obj_set_style_bg_opa(zone, GOLF_WATER_OPA, 0);
  }
  for (int i = 0; i < golf_sand_count(hole); i++) {
    const struct golf_zone *sand = &hole->sand[i];
    lv_obj_t *zone = golf_chip(GOLF_SAND_COLOUR, sand->x, sand->y, sand->width, sand->height);
    lv_obj_set_style_radius(zone, field_px(GOLF_SAND_RADIUS), 0);
    lv_obj_set_style_bg_opa(zone, GOLF_SAND_OPA, 0);
  }
}

static void build_golf_slope(const struct golf_slope *slope) {
  if (slope->kind == GOLF_RAMP) {
    const struct golf_zone *area = &slope->area;
    golf_sketch(area->x, area->y, area->width, area->height, draw_golf_ramp, LV_EVENT_DRAW_MAIN,
      slope);
    return;
  }
  const float radii[] = {slope->radius, slope->radius * 0.55f};
  for (int i = 0; i < 2; i++) {
    lv_obj_t *ring = golf_ring(COLOUR_TEXT_3, ui_px(2));
    lv_obj_set_style_border_opa(ring, GOLF_HILL_OPA, 0);
    place_golf_circle(ring, slope->centre.x, slope->centre.y, radii[i]);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_HIDDEN);
  }
}

static void build_golf_tunnels(const struct golf_hole *hole) {
  for (int i = 0; i < golf_tunnel_count(hole); i++) {
    const struct golf_tunnel *tunnel = &hole->tunnels[i];
    lv_obj_t *mouth = golf_ring(COLOUR_TEXT_2, field_px(GOLF_MOUTH_RING));
    lv_obj_set_style_bg_color(mouth, lv_color_hex(COLOUR_BG), 0);
    lv_obj_set_style_bg_opa(mouth, LV_OPA_COVER, 0);
    place_golf_circle(mouth, tunnel->mouth.x, tunnel->mouth.y, GOLF_MOUTH_RADIUS);
    lv_obj_remove_flag(mouth, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *exit = golf_ring(COLOUR_TEXT_2, field_px(GOLF_MOUTH_RING));
    place_golf_circle(exit, tunnel->exit.x, tunnel->exit.y, GOLF_MOUTH_RADIUS);
    lv_obj_remove_flag(exit, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(exit, draw_golf_exit, LV_EVENT_DRAW_POST, (void *)tunnel);
  }
}

static void build_golf_solids(const struct golf_hole *hole) {
  for (int i = 0; i < golf_wall_count(hole); i++) {
    const struct golf_wall *wall = &hole->walls[i];
    golf_line(wall, wall->kind == GOLF_RAIL ? COLOUR_BRAND_YELLOW : COLOUR_TEXT_3, LV_OPA_COVER);
  }
  for (int i = 0; i < golf_bumper_count(hole); i++) {
    lv_obj_t *bumper = golf_ring(COLOUR_BRAND_YELLOW, field_px(GOLF_BUMPER_RING));
    place_golf_circle(bumper, hole->bumpers[i].x, hole->bumpers[i].y, GOLF_BUMPER_RADIUS);
    lv_obj_remove_flag(bumper, LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < golf_post_count(hole); i++) {
    lv_obj_t *post = golf_ring(COLOUR_BRAND_YELLOW, field_px(GOLF_POST_RING));
    place_golf_circle(post, hole->posts[i].x, hole->posts[i].y, GOLF_POST_RADIUS);
    lv_obj_remove_flag(post, LV_OBJ_FLAG_HIDDEN);
  }
}

static void build_golf_movers(const struct golf_hole *hole) {
  for (int i = 0; i < golf_blocker_count(hole); i++) {
    const struct golf_wall sweep = golf_blocker_sweep(&hole->blockers[i]);
    golf_line(&sweep, COLOUR_BRAND_ORANGE, GOLF_PATH_OPA);
    const struct golf_wall now = golf_blocker_at(&hole->blockers[i], golf.clock_ms);
    golf_blockers[i] = golf_line(&now, COLOUR_BRAND_ORANGE, LV_OPA_COVER);
  }
  if (!golf_has_windmill(hole)) return;
  const struct golf_windmill *windmill = &hole->windmill;
  lv_obj_t *travel = golf_ring(COLOUR_BRAND_ORANGE, field_px(2 * GOLF_WINDMILL_RADIUS));
  lv_obj_set_style_border_opa(travel, GOLF_PATH_OPA, 0);
  place_golf_circle(travel, windmill->pivot.x, windmill->pivot.y,
    windmill->arm + GOLF_WINDMILL_RADIUS);
  lv_obj_remove_flag(travel, LV_OBJ_FLAG_HIDDEN);
  for (int bar = 0; bar < GOLF_WINDMILL_BARS; bar++) {
    const struct golf_wall now = golf_windmill_bar_at(windmill, bar, golf.clock_ms);
    golf_windmill[bar] = golf_line(&now, COLOUR_BRAND_ORANGE, LV_OPA_COVER);
  }
  lv_obj_t *hub = golf_chip(COLOUR_BRAND_ORANGE, 0, 0, 0, 0);
  lv_obj_set_style_radius(hub, LV_RADIUS_CIRCLE, 0);
  place_golf_circle(hub, windmill->pivot.x, windmill->pivot.y, GOLF_HUB_RADIUS);
}

static void build_golf_cup(const struct golf_hole *hole) {
  lv_obj_t *cup = golf_ring(COLOUR_TEXT_4, GOLF_CUP_RING);
  lv_obj_set_style_bg_color(cup, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(cup, LV_OPA_COVER, 0);
  place_golf_circle(cup, hole->cup.x, hole->cup.y, golf_cup_radius(golf.hole));
  lv_obj_remove_flag(cup, LV_OBJ_FLAG_HIDDEN);
  golf_pole = golf_chip(COLOUR_TEXT_3, hole->cup.x - 2, hole->cup.y - GOLF_POLE_HEIGHT, 4,
    GOLF_POLE_HEIGHT);
  lv_obj_set_style_radius(golf_pole, ui_px(1), 0);
  golf_flag = lv_obj_create(golf_course);
  lv_obj_remove_style_all(golf_flag);
  place(golf_flag, field_px(hole->cup.x + 2), field_px(hole->cup.y - GOLF_POLE_HEIGHT),
    field_px(GOLF_FLAG_WIDTH), field_px(GOLF_FLAG_HEIGHT));
  lv_obj_add_event_cb(golf_flag, draw_golf_flag, LV_EVENT_DRAW_MAIN, NULL);
}

static lv_obj_t *golf_sketch(float x, float y, float width, float height, lv_event_cb_t draw,
  lv_event_code_t code, const void *data) {
  lv_obj_t *sketch = lv_obj_create(golf_course);
  lv_obj_remove_style_all(sketch);
  lv_obj_remove_flag(sketch, LV_OBJ_FLAG_SCROLLABLE);
  place(sketch, field_px(x), field_px(y), field_px(width), field_px(height));
  lv_obj_add_event_cb(sketch, draw, code, (void *)data);
  return sketch;
}

static void draw_golf_tube(lv_event_t *event) {
  const struct golf_tunnel *tunnel = lv_event_get_user_data(event);
  lv_area_t course;
  lv_obj_get_coords(golf_course, &course);
  const float length = hypotf(tunnel->exit.x - tunnel->mouth.x, tunnel->exit.y - tunnel->mouth.y);
  const int dots = (int)(length / GOLF_TUBE_SPACING);
  lv_draw_rect_dsc_t dot;
  lv_draw_rect_dsc_init(&dot);
  dot.bg_color = lv_color_hex(COLOUR_TEXT_4);
  dot.radius = LV_RADIUS_CIRCLE;
  const int size = field_px(2 * GOLF_TUBE_DOT);
  for (int i = 1; i < dots; i++) {
    const float t = (float)i / (float)dots;
    const int x = course.x1 + field_px(tunnel->mouth.x + (tunnel->exit.x - tunnel->mouth.x) * t);
    const int y = course.y1 + field_px(tunnel->mouth.y + (tunnel->exit.y - tunnel->mouth.y) * t);
    const lv_area_t area = {x - size / 2, y - size / 2, x - size / 2 + size - 1,
      y - size / 2 + size - 1};
    lv_draw_rect(lv_event_get_layer(event), &dot, &area);
  }
}

static void draw_golf_ramp(lv_event_t *event) {
  const struct golf_slope *slope = lv_event_get_user_data(event);
  lv_area_t course;
  lv_obj_get_coords(golf_course, &course);
  const float angle = (float)slope->downhill_degrees * GOLF_DEGREE;
  const struct golf_zone *area = &slope->area;
  const int across = (int)(area->width / GOLF_CHEVRON_SPACING);
  const int down = (int)(area->height / GOLF_CHEVRON_SPACING);
  const float spare_x = (area->width - (float)across * GOLF_CHEVRON_SPACING) / 2;
  const float spare_y = (area->height - (float)down * GOLF_CHEVRON_SPACING) / 2;
  for (int column = 0; column < across; column++) {
    for (int row = 0; row < down; row++) {
      const float x = area->x + spare_x + GOLF_CHEVRON_SPACING * ((float)column + 0.5f);
      const float y = area->y + spare_y + GOLF_CHEVRON_SPACING * ((float)row + 0.5f);
      const lv_point_precise_t tip = {(float)(course.x1 + field_px(x + cosf(angle) * 5)),
        (float)(course.y1 + field_px(y + sinf(angle) * 5))};
      draw_golf_chevron(lv_event_get_layer(event), tip, angle, field_px(GOLF_CHEVRON_ARM),
        GOLF_SLOPE_OPA);
    }
  }
}

static void draw_golf_exit(lv_event_t *event) {
  const struct golf_tunnel *tunnel = lv_event_get_user_data(event);
  lv_area_t area;
  lv_obj_get_coords(lv_event_get_target_obj(event), &area);
  const float angle = (float)tunnel->exit_degrees * GOLF_DEGREE;
  const float reach = (float)field_px(6);
  const lv_point_precise_t tip = {(float)(area.x1 + area.x2) / 2 + cosf(angle) * reach,
    (float)(area.y1 + area.y2) / 2 + sinf(angle) * reach};
  draw_golf_chevron(lv_event_get_layer(event), tip, angle, field_px(GOLF_CHEVRON_ARM),
    LV_OPA_COVER);
}

static void draw_golf_chevron(lv_layer_t *layer, lv_point_precise_t tip, float angle, float arm,
  lv_opa_t opa) {
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = lv_color_hex(opa == LV_OPA_COVER ? COLOUR_TEXT_2 : COLOUR_TEXT_3);
  line.opa = opa;
  line.width = GOLF_CHEVRON_PX;
  line.round_start = 1;
  line.round_end = 1;
  for (int side = -1; side <= 1; side += 2) {
    const float back = angle + FULL_TURN / 2 + (float)side * FULL_TURN / 8;
    line.p1 = tip;
    line.p2 = (lv_point_precise_t){tip.x + cosf(back) * arm, tip.y + sinf(back) * arm};
    lv_draw_line(layer, &line);
  }
}

static void build_golf_marks(void) {
  golf_splash = golf_ring(COLOUR_BRAND_BLUE, ui_px(2));
  lv_obj_set_style_border_opa(golf_splash, GOLF_SPLASH_OPA, 0);
  for (int i = 0; i < GOLF_AIM_DOTS; i++) {
    golf_aim_dots[i] = golf_chip(GOLF_MARK_COLOUR, 0, 0, 0, 0);
    lv_obj_set_style_radius(golf_aim_dots[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(golf_aim_dots[i], (lv_opa_t)lroundf(LV_OPA_COVER * (1.0f - 0.11f * i)),
      0);
  }
  golf_tunnel_dot = golf_chip(COLOUR_TEXT_1, 0, 0, 0, 0);
  lv_obj_set_style_radius(golf_tunnel_dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(golf_tunnel_dot, GOLF_TUNNEL_DOT_OPA, 0);
  lv_obj_add_flag(golf_tunnel_dot, LV_OBJ_FLAG_HIDDEN);
}

static void forget_golf_objects(void) {
  golf_ball = NULL;
  forget_golf_course();
}

static void forget_golf_course(void) {
  golf_course = NULL;
  golf_pole = NULL;
  golf_flag = NULL;
  memset(golf_aim_dots, 0, sizeof golf_aim_dots);
  golf_splash = NULL;
  memset(golf_blockers, 0, sizeof golf_blockers);
  memset(golf_burst, 0, sizeof golf_burst);
  memset(golf_windmill, 0, sizeof golf_windmill);
  golf_halo = NULL;
  golf_coin = NULL;
  golf_tunnel_dot = NULL;
  golf_lines_used = 0;
  golf_burst_ms = 0;
}

static lv_obj_t *golf_chip(uint32_t colour, float x, float y, float width, float height) {
  lv_obj_t *object = chip(golf_course, colour, ui_px(6));
  place(object, field_px(x), field_px(y), field_px(width), field_px(height));
  return object;
}

static lv_obj_t *golf_ring(uint32_t colour, int border) {
  lv_obj_t *ring = chip(golf_course, colour, LV_RADIUS_CIRCLE);
  lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_color(ring, lv_color_hex(colour), 0);
  lv_obj_set_style_border_width(ring, border, 0);
  lv_obj_add_flag(ring, LV_OBJ_FLAG_HIDDEN);
  return ring;
}

static lv_obj_t *golf_line(const struct golf_wall *wall, uint32_t colour, lv_opa_t opa) {
  return golf_line_px(wall, colour, opa, field_px(2 * wall->radius));
}

static lv_obj_t *golf_line_px(const struct golf_wall *wall, uint32_t colour, lv_opa_t opa,
  int width) {
  lv_obj_t *line = lv_line_create(golf_course);
  lv_obj_remove_style_all(line);
  lv_obj_set_style_line_color(line, lv_color_hex(colour), 0);
  lv_obj_set_style_line_opa(line, opa, 0);
  lv_obj_set_style_line_width(line, width, 0);
  lv_obj_set_style_line_rounded(line, true, 0);
  golf_lines_overflowed = golf_lines_overflowed || golf_lines_used >= GOLF_LINES;
  lv_obj_set_user_data(line, golf_points[golf_lines_used < GOLF_LINES ? golf_lines_used++ : 0]);
  place_golf_line(line, wall);
  return line;
}

static void place_golf_line(lv_obj_t *line, const struct golf_wall *wall) {
  lv_point_precise_t *points = lv_obj_get_user_data(line);
  const int reach = lv_obj_get_style_line_width(line, LV_PART_MAIN) / 2 + 1;
  const int x1 = field_px(wall->x1);
  const int y1 = field_px(wall->y1);
  const int x2 = field_px(wall->x2);
  const int y2 = field_px(wall->y2);
  const int left = LV_MIN(x1, x2) - reach;
  const int top = LV_MIN(y1, y2) - reach;
  points[0] = (lv_point_precise_t){(float)(x1 - left), (float)(y1 - top)};
  points[1] = (lv_point_precise_t){(float)(x2 - left), (float)(y2 - top)};
  place(line, left, top, abs(x2 - x1) + 2 * reach + 1, abs(y2 - y1) + 2 * reach + 1);
  lv_line_set_points(line, points, 2);
}

static struct golf_wall golf_blocker_sweep(const struct golf_blocker *blocker) {
  const struct golf_wall start = blocker->wall;
  if (start.x1 == start.x2 && blocker->travel_y == 0) {
    const float middle = (start.y1 + start.y2) / 2;
    return (struct golf_wall){start.x1, middle, start.x1 + blocker->travel_x, middle, start.radius,
      start.kind};
  }
  const struct golf_spot ends[4] = {
    {start.x1, start.y1}, {start.x2, start.y2},
    {start.x1 + blocker->travel_x, start.y1 + blocker->travel_y},
    {start.x2 + blocker->travel_x, start.y2 + blocker->travel_y},
  };
  struct golf_wall sweep = start;
  float longest = -1.0f;
  for (int i = 0; i < 4; i++) {
    for (int j = i + 1; j < 4; j++) {
      const float length = hypotf(ends[j].x - ends[i].x, ends[j].y - ends[i].y);
      if (length <= longest) continue;
      longest = length;
      sweep.x1 = ends[i].x;
      sweep.y1 = ends[i].y;
      sweep.x2 = ends[j].x;
      sweep.y2 = ends[j].y;
    }
  }
  return sweep;
}

static void place_golf_circle(lv_obj_t *object, float x, float y, float radius) {
  place(object, field_px(x - radius), field_px(y - radius), field_px(2 * radius),
    field_px(2 * radius));
}

static void draw_golf_flag(lv_event_t *event) {
  lv_area_t area;
  lv_obj_get_coords(lv_event_get_target_obj(event), &area);
  draw_golf_cloth(lv_event_get_layer(event), area);
}

static void draw_golf_flag_over_ball(lv_event_t *event) {
  const float touch = (golf.tip_ms > 0 ? golf.tip_from.y : golf.ball_y) + GOLF_BALL_RADIUS;
  if (!golf_pole || touch >= golf.course->cup.y) return;
  lv_area_t pole;
  lv_area_t cloth;
  lv_obj_get_coords(golf_pole, &pole);
  lv_obj_get_coords(golf_flag, &cloth);
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = lv_color_hex(COLOUR_TEXT_3);
  rect.radius = ui_px(1);
  lv_draw_rect(lv_event_get_layer(event), &rect, &pole);
  draw_golf_cloth(lv_event_get_layer(event), cloth);
}

static void draw_golf_cloth(lv_layer_t *layer, lv_area_t area) {
  lv_draw_triangle_dsc_t triangle;
  lv_draw_triangle_dsc_init(&triangle);
  triangle.color = lv_color_hex(COLOUR_RECORD);
  triangle.p[0] = (lv_point_precise_t){(float)area.x1, (float)area.y1};
  triangle.p[1] = (lv_point_precise_t){(float)area.x2 + 1, (float)(area.y1 + area.y2 + 1) / 2};
  triangle.p[2] = (lv_point_precise_t){(float)area.x1, (float)area.y2 + 1};
  lv_draw_triangle(layer, &triangle);
}

static void place_golf_power(void) {
  const int board_right = (SCREEN_WIDTH + board_width()) / 2;
  const int x = board_right + GOLF_BAR_GAP - (GOLF_BAR_BOX - GOLF_BAR_WIDTH) / 2;
  lv_obj_set_pos(golf_power_box, x, BOARD_TOP + GOLF_BAR_DROP - GOLF_BAR_TOP);
  lv_obj_remove_flag(golf_power_box, LV_OBJ_FLAG_HIDDEN);
}

static void draw_golf_power_fill(lv_event_t *event) {
  lv_layer_t *layer = lv_event_get_layer(event);
  lv_area_t area;
  lv_obj_get_coords(lv_event_get_target_obj(event), &area);
  const lv_image_dsc_t *fill = ui_game_mark(UI_MARK_GAUGE_FILL);
  if (fill) {
    if (golf_fill_height <= 0) return;
    area.y1 = area.y2 + 1 - golf_fill_height;
    draw_golf_power_art(layer, &area, fill);
    return;
  }
  const int height = lv_area_get_height(&area);
  if (height <= 0) return;
  const int yellow_y = area.y2 + 1 - height * (255 - GOLF_YELLOW_FRAC) / 255;
  lv_area_t upper_shown = area;
  upper_shown.y2 = LV_MIN(area.y2, yellow_y - 1);
  static const uint32_t upper_colours[] = {COLOUR_BRAND_ORANGE, COLOUR_BRAND_YELLOW};
  static const uint8_t upper_fracs[] = {0, GOLF_YELLOW_FRAC};
  draw_golf_power_band(layer, &(struct golf_band){&area, &upper_shown, upper_colours, upper_fracs,
    0});
  lv_area_t lower_shown = area;
  lower_shown.y1 = LV_MAX(area.y1, yellow_y);
  lv_area_t lower = lower_shown;
  lower.y1 = lower_shown.y1 - GOLF_BAR_RADIUS;
  static const uint32_t lower_colours[] = {COLOUR_BRAND_YELLOW, COLOUR_PRIMARY};
  const uint8_t lower_fracs[] = {
    (uint8_t)LV_MIN(254, 255 * (yellow_y - lower.y1) / lv_area_get_height(&lower)),
    255,
  };
  draw_golf_power_band(layer, &(struct golf_band){&lower, &lower_shown, lower_colours, lower_fracs,
    GOLF_BAR_RADIUS});
}

static void draw_golf_power_art(lv_layer_t *layer, const lv_area_t *shown,
  const lv_image_dsc_t *fill) {
  const lv_area_t clip = {LV_MAX(shown->x1, layer->_clip_area.x1),
    LV_MAX(shown->y1, layer->_clip_area.y1), LV_MIN(shown->x2, layer->_clip_area.x2),
    LV_MIN(shown->y2, layer->_clip_area.y2)};
  if (clip.x1 > clip.x2 || clip.y1 > clip.y2) return;
  lv_draw_image_dsc_t image;
  lv_draw_image_dsc_init(&image);
  image.src = fill;
  lv_area_t frame;
  lv_obj_get_coords(golf_power_track, &frame);
  const lv_area_t whole = {shown->x1, frame.y1, shown->x1 + (int)fill->header.w - 1,
    frame.y1 + (int)fill->header.h - 1};
  const lv_area_t layer_clip = layer->_clip_area;
  layer->_clip_area = clip;
  lv_draw_image(layer, &image, &whole);
  layer->_clip_area = layer_clip;
}

static void draw_golf_power_band(lv_layer_t *layer, const struct golf_band *band) {
  const lv_area_t clip = {LV_MAX(band->shown->x1, layer->_clip_area.x1),
    LV_MAX(band->shown->y1, layer->_clip_area.y1), LV_MIN(band->shown->x2, layer->_clip_area.x2),
    LV_MIN(band->shown->y2, layer->_clip_area.y2)};
  if (clip.x1 > clip.x2 || clip.y1 > clip.y2) return;
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.radius = band->radius;
  rect.bg_grad.dir = LV_GRAD_DIR_VER;
  rect.bg_grad.stops_count = 2;
  for (int i = 0; i < 2; i++) {
    rect.bg_grad.stops[i].color = lv_color_hex(band->colours[i]);
    rect.bg_grad.stops[i].opa = LV_OPA_COVER;
    rect.bg_grad.stops[i].frac = band->fracs[i];
  }
  const lv_area_t layer_clip = layer->_clip_area;
  layer->_clip_area = clip;
  lv_draw_rect(layer, &rect, band->area);
  layer->_clip_area = layer_clip;
}

static void golf_key(enum ui_key key) {
  if (golf_step_of(key)) golf_turn_press(&golf_turn, &golf, golf_step_of(key));
  if (key == UI_KEY_OK && golf.phase == GOLF_PROGRESS) {
    golf_sound(golf_continue(&golf));
    return;
  }
  if (key != UI_KEY_OK || golf_hit(&golf) != GOLF_HIT) return;
  golf_turn_end(&golf_turn);
  play_sound("hit");
  clear_golf_marks();
  update_score();
}

static float golf_step_of(enum ui_key key) {
  if (key == UI_KEY_LEFT) return -GOLF_AIM_STEP;
  if (key == UI_KEY_RIGHT) return GOLF_AIM_STEP;
  if (key == UI_KEY_UP) return -GOLF_AIM_FINE_STEP;
  return key == UI_KEY_DOWN ? GOLF_AIM_FINE_STEP : 0;
}

static void golf_sound(enum golf_event event) {
  play_golf_sound(event);
  if (event == GOLF_SPLASH) show_golf_splash();
  if (event == GOLF_HOLED) burst_golf_cup();
  if (event == GOLF_COIN) take_golf_coin();
  if (event == GOLF_HOLED || event == GOLF_CAPPED) show_golf_card();
  if (event == GOLF_PROGRESS_SHOWN) show_golf_progress();
  if (event == GOLF_NEXT_HOLE) build_golf_hole();
  settle_golf_event(event);
}

static void play_golf_sound(enum golf_event event) {
  static const char *const sounds[] = {[GOLF_WALL] = "wall", [GOLF_BUMPER] = "brick",
    [GOLF_TUNNEL] = "serve", [GOLF_SAND] = "sand", [GOLF_SPLASH] = "splash", [GOLF_COIN] = "chip",
    [GOLF_HIT] = "hit",
    [GOLF_HOLED] = "drop", [GOLF_ROUND_OVER] = NULL};
  cue_golf_event(event);
  if ((unsigned)event >= sizeof sounds / sizeof sounds[0] || !sounds[event]) return;
  play_sound(sounds[event]);
}

static void settle_golf_event(enum golf_event event) {
  if (event == GOLF_ROUND_OVER) end_golf_round();
  if (event >= GOLF_CAPPED) update_score();
}

static void take_golf_coin(void) {
  if (golf_coin) lv_obj_add_flag(golf_coin, LV_OBJ_FLAG_HIDDEN);
}

static int golf_mark_shown(lv_obj_t *mark) {
  return mark && !lv_obj_has_flag(mark, LV_OBJ_FLAG_HIDDEN);
}

static void clear_golf_marks(void) {
  lv_obj_add_flag(golf_splash, LV_OBJ_FLAG_HIDDEN);
  golf_splash_ms = 0;
  golf_shown_aim = -1;
}

static void draw_golf(int elapsed_ms) {
  if (!golf_course || golf.phase == GOLF_PROGRESS) return;
  golf_hole_age_ms += elapsed_ms;
  draw_golf_movers();
  draw_golf_tunnel();
  turn_golf_ball(elapsed_ms);
  age_golf_splash(elapsed_ms);
  draw_golf_aim();
  draw_golf_power();
  draw_golf_burst(elapsed_ms);
  const float scale = golf_hole_age_ms < BALL_SPRING_MS
    ? ease_spring(progress(golf_hole_age_ms, BALL_SPRING_MS)) : 1.0f;
  const float diameter = 2 * GOLF_BALL_RADIUS;
  place_scaled(golf_ball, field_px(golf.ball_x - GOLF_BALL_RADIUS),
    field_px(golf.ball_y - GOLF_BALL_RADIUS), field_px(diameter), field_px(diameter), scale);
}

static void draw_golf_movers(void) {
  const struct golf_hole *hole = golf.course;
  for (int i = 0; i < golf_blocker_count(hole); i++) {
    const struct golf_wall now = golf_blocker_at(&hole->blockers[i], golf.clock_ms);
    place_golf_line(golf_blockers[i], &now);
  }
  if (!golf_windmill[0]) return;
  for (int bar = 0; bar < GOLF_WINDMILL_BARS; bar++) {
    const struct golf_wall now = golf_windmill_bar_at(&hole->windmill, bar, golf.clock_ms);
    place_golf_line(golf_windmill[bar], &now);
  }
}

static void draw_golf_tunnel(void) {
  const int inside = golf.phase == GOLF_ROLLING && golf.tunnel_ms > 0;
  if (inside) {
    const struct golf_spot spot = golf_tunnel_spot(&golf);
    place_golf_circle(golf_tunnel_dot, spot.x, spot.y, GOLF_BALL_RADIUS);
  }
  if (inside == lv_obj_has_flag(golf_ball, LV_OBJ_FLAG_HIDDEN)) return;
  lv_obj_update_flag(golf_ball, LV_OBJ_FLAG_HIDDEN, inside);
  lv_obj_update_flag(golf_tunnel_dot, LV_OBJ_FLAG_HIDDEN, !inside);
}

static void turn_golf_ball(int elapsed_ms) {
  if (golf.phase != GOLF_ROLLING || golf.tunnel_ms > 0) return;
  const float frames = (float)elapsed_ms / GOLF_FRAME_MS;
  golf_roll_turn(&golf_roll, golf.speed_x * frames, golf.speed_y * frames);
  lv_obj_invalidate(golf_ball);
}

static void draw_golf_dimples(lv_event_t *event) {
  lv_area_t ball;
  lv_obj_get_coords(golf_ball, &ball);
  const float radius = (float)lv_area_get_width(&ball) / 2 * GOLF_DIMPLE_INSET;
  const float middle_x = (float)(ball.x1 + ball.x2 + 1) / 2;
  const float middle_y = (float)(ball.y1 + ball.y2 + 1) / 2;
  const float pit = sinf(golf_roll_dimple_size()) * radius;
  float centres[GOLF_DIMPLES][3];
  const int count = golf_roll_visible_dimples(&golf_roll, centres, GOLF_DIMPLES);
  lv_draw_rect_dsc_t dot;
  lv_draw_rect_dsc_init(&dot);
  dot.bg_color = lv_color_hex(GOLF_DIMPLE_COLOUR);
  dot.radius = LV_RADIUS_CIRCLE;
  for (int i = 0; i < count; i++) {
    if (centres[i][2] < GOLF_DIMPLE_FACING) continue;
    const float facing = GOLF_DIMPLE_EDGE + (1 - GOLF_DIMPLE_EDGE) * centres[i][2];
    const float size = GOLF_DIMPLE_GROWTH * pit * facing;
    const float x = middle_x + centres[i][0] * radius;
    const float y = middle_y + centres[i][1] * radius;
    const lv_area_t area = {(int32_t)lroundf(x - size / 2), (int32_t)lroundf(y - size / 2),
      (int32_t)lroundf(x + size / 2) - 1, (int32_t)lroundf(y + size / 2) - 1};
    lv_draw_rect(lv_event_get_layer(event), &dot, &area);
  }
}

static void draw_golf_aim(void) {
  if (golf.phase != GOLF_AIMING) {
    if (!golf_aim_visible) return;
    for (int i = 0; i < GOLF_AIM_DOTS; i++) lv_obj_add_flag(golf_aim_dots[i], LV_OBJ_FLAG_HIDDEN);
    golf_aim_visible = 0;
    return;
  }
  const int moved = golf_aim_from.x != golf.ball_x || golf_aim_from.y != golf.ball_y;
  if (golf_aim_visible && golf.aim_degrees == golf_shown_aim && !moved) return;
  golf_aim_visible = 1;
  golf_shown_aim = golf.aim_degrees;
  golf_aim_from = (struct golf_spot){golf.ball_x, golf.ball_y};
  struct golf_spot dots[GOLF_AIM_DOTS];
  const int bounces = golf.hole < GOLF_PREVIEW_HOLES ? GOLF_PREVIEW_BOUNCES : 0;
  const int count = golf.hole < GOLF_FRONT_NINE ? GOLF_AIM_DOTS : GOLF_BACK_AIM_DOTS;
  const int shown = golf_aim_path(golf.course, golf_aim_from, golf.aim_degrees, bounces, dots,
    count, GOLF_AIM_FIRST, GOLF_AIM_SPACING);
  for (int i = 0; i < GOLF_AIM_DOTS; i++) {
    if (i < shown) place_golf_circle(golf_aim_dots[i], dots[i].x, dots[i].y, GOLF_AIM_DOT / 2);
    lv_obj_update_flag(golf_aim_dots[i], LV_OBJ_FLAG_HIDDEN, i >= shown);
  }
}

static void draw_golf_power(void) {
  const int power_ms = golf_power_ms_now();
  if (power_ms == golf_shown_power_ms) return;
  golf_shown_power_ms = power_ms;
  const int height = (int)lroundf((float)GOLF_BAR_HEIGHT * golf_power_level(power_ms));
  const int top = GOLF_BAR_TOP + GOLF_BAR_HEIGHT - height;
  const lv_image_dsc_t *fill = ui_game_mark(UI_MARK_GAUGE_FILL);
  if (fill) show_golf_art_fill(fill, height);
  else place(golf_power_fill, (GOLF_BAR_BOX - GOLF_BAR_WIDTH) / 2, top, GOLF_BAR_WIDTH, height);
  golf_fill_height = height;
  const lv_image_dsc_t *marker = ui_game_mark(UI_MARK_GAUGE_MARKER);
  const int mark_width = marker ? (int)marker->header.w : GOLF_MARK_WIDTH;
  const int mark_height = marker ? (int)marker->header.h : GOLF_MARK_HEIGHT;
  place(golf_power_mark, (GOLF_BAR_BOX - mark_width) / 2, top - mark_height / 2, mark_width,
    mark_height);
}

static int golf_power_ms_now(void) {
  if (!board_in_child || !board_timing) return golf.power_ms;
  struct ui_board_timing timing = {0};
  board_timing(&timing);
  if (!timing.keys_waiting) golf_hit_sent = 0;
  const int holds = golf_hit_sent && golf_shown_power_ms >= 0 && golf.phase == GOLF_AIMING;
  if (holds) return golf_shown_power_ms;
  const int ahead = timing.refreshes <= CATCH_UP_FRAMES ? timing.refreshes : 0;
  return golf_power_ms_after(&golf, ahead * FRAME_MS);
}

static void show_golf_art_fill(const lv_image_dsc_t *fill, int height) {
  const int width = (int)fill->header.w;
  place(golf_power_fill, (GOLF_BAR_BOX - width) / 2, GOLF_BAR_TOP, width, GOLF_BAR_HEIGHT);
  if (height == golf_fill_height) return;
  lv_obj_update_layout(golf_power_fill);
  lv_area_t strip;
  lv_obj_get_coords(golf_power_fill, &strip);
  const int bottom = strip.y2;
  strip.y1 = bottom + 1 - LV_MAX(height, golf_fill_height);
  strip.y2 = bottom - LV_MIN(height, golf_fill_height);
  lv_obj_invalidate_area(golf_power_fill, &strip);
}

static void draw_golf_burst(int elapsed_ms) {
  if (!golf_burst_ms) return;
  count_down(&golf_burst_ms, elapsed_ms);
  const int burst_age_ms = GOLF_BURST_MS + GOLF_BURST_FADE_MS - golf_burst_ms;
  const float flight = ease_out(progress(burst_age_ms, GOLF_BURST_MS));
  const float drift = progress(burst_age_ms - GOLF_BURST_MS, GOLF_BURST_FADE_MS);
  place_golf_confetti(flight, drift * drift);
  fade_golf_confetti(golf_burst_ms ? LV_OPA_COVER : LV_OPA_TRANSP);
}

static void place_golf_confetti(float flight, float fall) {
  const struct golf_spot cup = golf.course->cup;
  const float half = (GOLF_BURST_CHIP - GOLF_BURST_THICK) / 2;
  for (int i = 0; i < GOLF_BURST_CHIPS; i++) {
    const float angle = FULL_TURN * (float)i / GOLF_BURST_CHIPS - FULL_TURN / 4;
    const float distance = flight * (i % 2 ? GOLF_BURST_FAR : GOLF_BURST_NEAR);
    const float x = cup.x + cosf(angle) * distance;
    const float y = cup.y + sinf(angle) * distance + fall * GOLF_BURST_FALL;
    const struct golf_wall chip_line = {x - cosf(angle) * half, y - sinf(angle) * half,
      x + cosf(angle) * half, y + sinf(angle) * half, GOLF_BURST_THICK / 2, GOLF_BLOCK};
    place_golf_line(golf_burst[i], &chip_line);
  }
}

static void fade_golf_confetti(lv_opa_t opa) {
  const int gone = opa == LV_OPA_TRANSP;
  for (int i = 0; i < GOLF_BURST_CHIPS; i++) {
    lv_obj_set_style_line_opa(golf_burst[i], opa, 0);
    lv_obj_update_flag(golf_burst[i], LV_OBJ_FLAG_HIDDEN, gone);
  }
  lv_obj_set_style_border_opa(golf_halo, opa, 0);
  lv_obj_update_flag(golf_halo, LV_OBJ_FLAG_HIDDEN, gone);
}

static void show_golf_splash(void) {
  golf_splash_ms = GOLF_SPLASH_MS;
  place_golf_circle(golf_splash, golf.impact_x, golf.impact_y, GOLF_SPLASH_RADIUS);
  lv_obj_remove_flag(golf_splash, LV_OBJ_FLAG_HIDDEN);
}

static void age_golf_splash(int elapsed_ms) {
  if (!golf_splash_ms) return;
  lv_obj_update_flag(golf_splash, LV_OBJ_FLAG_HIDDEN, !count_down(&golf_splash_ms, elapsed_ms));
}

static void burst_golf_cup(void) {
  const struct golf_spot cup = golf.course->cup;
  golf_halo = golf_ring(COLOUR_PRIMARY, ui_px(3));
  place_golf_circle(golf_halo, cup.x, cup.y, GOLF_HALO_RADIUS);
  lv_obj_remove_flag(golf_halo, LV_OBJ_FLAG_HIDDEN);
  static const uint32_t colours[] = {COLOUR_BRAND_BLUE, COLOUR_BRAND_ORANGE, COLOUR_BRAND_YELLOW};
  const struct golf_wall at_cup = {cup.x, cup.y, cup.x, cup.y, GOLF_BURST_THICK / 2, GOLF_BLOCK};
  for (int i = 0; i < GOLF_BURST_CHIPS; i++) {
    golf_burst[i] = golf_line(&at_cup, colours[i % 3], LV_OPA_COVER);
  }
  lv_obj_move_foreground(golf_ball);
  golf_burst_ms = GOLF_BURST_MS + GOLF_BURST_FADE_MS;
  draw_golf_burst(0);
}

static void show_golf_card(void) {
  char title[TEXT_LIMIT];
  char detail[TEXT_LIMIT];
  name_golf_hole(title, detail);
  lv_obj_t *card = lv_obj_create(golf_course);
  lv_obj_remove_style_all(card);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(card, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_3), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(card, ui_px(12), 0);
  lv_obj_set_style_pad_hor(card, ui_px(28), 0);
  lv_obj_set_style_pad_ver(card, ui_px(12), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_game_modal_dress(card);
  if (!ui_game_modal_title(card, golf_hole_title(), GOLF_CARD_TITLE_PERCENT)) {
    ui_text(card, ui_fonts.section, COLOUR_TEXT_1, title);
  }
  ui_text(card, ui_fonts.meta, COLOUR_TEXT_2, detail);
  if (golf.dropped) add_golf_card_stars(card, golf_hole_stars(&golf, golf.hole));
  lv_obj_center(card);
}

static void add_golf_card_stars(lv_obj_t *card, int stars) {
  const int width = GOLF_STAR_MOST * GOLF_STAR_SIZE + (GOLF_STAR_MOST - 1) * GOLF_STAR_GAP;
  lv_obj_t *row = lv_obj_create(card);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, width, GOLF_STAR_SIZE);
  lv_obj_set_style_margin_top(row, ui_px(6), 0);
  lv_obj_add_event_cb(row, draw_golf_stars, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)stars);
}

static enum ui_end_title golf_hole_title(void) {
  static const enum ui_end_title names[] = {UI_END_EAGLE, UI_END_BIRDIE, UI_END_PAR, UI_END_BOGEY};
  const int strokes = golf.strokes[golf.hole];
  const int difference = strokes - golf_par_now();
  if (golf.dropped && strokes == 1) return UI_END_HOLE_IN_ONE;
  if (difference >= -2 && difference <= 1) return names[difference + 2];
  return UI_END_TITLE_COUNT;
}

static void name_golf_hole(char *title, char *detail) {
  static const char *const names[] = {"Eagle", "Birdie", "Par", "Bogey"};
  const int strokes = golf.strokes[golf.hole];
  const int difference = strokes - golf_par_now();
  if (golf.dropped && strokes == 1) snprintf(title, TEXT_LIMIT, "Hole in one");
  else if (difference >= -2 && difference <= 1) snprintf(title, TEXT_LIMIT, "%s", names[difference + 2]);
  else snprintf(title, TEXT_LIMIT, "%+d", difference);
  if (golf.dropped) describe_par(difference, detail);
  else snprintf(detail, TEXT_LIMIT, "Limit of %d strokes", GOLF_STROKE_CAP);
  if (!golf_coin_kept(&golf, golf.hole)) return;
  strncat(detail, " · coin", TEXT_LIMIT - strlen(detail) - 1);
}

static void describe_par(int difference, char *text) {
  if (!difference) snprintf(text, TEXT_LIMIT, "Level par");
  else snprintf(text, TEXT_LIMIT, "%d %s par", abs(difference), difference < 0 ? "under" : "over");
}

static void end_golf_round(void) {
  if (for_two()) {
    play_sound("win");
    end_after(LAST_BALL_END_MS, 0, 0);
    return;
  }
  const int total = golf_strokes_between(&golf, 0, GOLF_HOLES);
  const int was = best_kept ? best_before : level_bests[current_level()][GAME_GOLF];
  const int new_best = golf_new_best(total, was);
  play_sound(new_best ? "win" : "point");
  end_after(LAST_BALL_END_MS, new_best, total);
  save_golf_stars();
}

static void save_golf_stars(void) {
  if (for_two()) return;
  int changed = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    const int stars = golf_hole_stars(&golf, hole);
    if (stars <= golf_stars_bests[current_level()][hole]) continue;
    golf_stars_bests[current_level()][hole] = stars;
    changed = 1;
  }
  if (!changed || !handlers.save_best) return;
  const int *held = golf_stars_bests[current_level()];
  save_level_best(GOLF_STARS_FRONT_NAME, golf_pack_stars(held, 0, GOLF_FRONT_NINE));
  save_level_best(GOLF_STARS_BACK_NAME, golf_pack_stars(held, GOLF_FRONT_NINE, GOLF_FRONT_NINE));
}

static int golf_star_total(const int *stars) {
  int total = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) total += stars[hole];
  return total;
}

static void clear_golf_course(void) {
  if (golf_course) lv_obj_delete(golf_course);
  forget_golf_course();
  if (golf_ball) lv_obj_add_flag(golf_ball, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(golf_power_box, LV_OBJ_FLAG_HIDDEN);
}

static void hide_golf_hud(void) {
  lv_obj_add_flag(stage_title, LV_OBJ_FLAG_HIDDEN);
  ui_game_player_pills_hide();
  lv_obj_add_flag(level_pill, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(level_best, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(stage_score, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(golf_meta, LV_OBJ_FLAG_HIDDEN);
}

static void show_golf_progress(void) {
  char heading[TEXT_LIMIT];
  snprintf(heading, sizeof heading, "After hole %d · ", golf.hole + 1);
  lv_obj_add_flag(golf_ball, LV_OBJ_FLAG_HIDDEN);
  lv_obj_t *card = build_golf_score_card(golf_course, heading);
  const int round_total = golf_round_stars();
  lv_obj_t *stars = ui_text(card, ui_fonts.meta, COLOUR_TEXT_2, "");
  lv_label_set_text_fmt(stars, "%d star%s so far%s", round_total, round_total == 1 ? "" : "s",
    golf_coins_text());
  lv_obj_align(stars, LV_ALIGN_TOP_MID, 0, GOLF_STARS_LINE);
  lv_obj_t *hint = ui_key_hint(card, "OK", "Next hole");
  lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -ui_px(24));
  lv_obj_add_event_cb(hint, forget_ok_hint, LV_EVENT_DELETE, NULL);
  wait_with_ok_hint(hint);
}

static void frame_without_inset(lv_obj_t *card) {
  const int width = lv_obj_get_style_border_width(card, 0);
  lv_obj_set_style_outline_color(card, lv_obj_get_style_border_color(card, 0), 0);
  lv_obj_set_style_outline_width(card, width, 0);
  lv_obj_set_style_outline_pad(card, -width, 0);
  lv_obj_set_style_border_width(card, 0, 0);
}

static lv_obj_t *build_golf_score_card(lv_obj_t *parent, const char *heading) {
  lv_obj_t *card = lv_obj_create(parent);
  lv_obj_remove_style_all(card);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(card, GOLF_CARD_WIDTH, GOLF_CARD_HEIGHT);
  ui_game_modal_dress(card);
  frame_without_inset(card);
  lv_obj_center(card);
  const int played = golf.hole + 1;
  char par_text[TEXT_LIMIT];
  const int total = golf_strokes_between(&golf, 0, played);
  describe_par(total - golf_par_between(0, played), par_text);
  if (*heading) par_text[0] = (char)tolower((unsigned char)par_text[0]);
  lv_obj_t *title = ui_text(card, ui_fonts.section, COLOUR_TEXT_1, "");
  lv_label_set_text_fmt(title, "%s%s · %d strokes", heading, par_text, total);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, ui_px(22));
  add_golf_nine(card, 0, GOLF_FRONT_TOP);
  add_golf_nine(card, GOLF_FRONT_NINE, GOLF_BACK_TOP);
  return card;
}

static int golf_round_stars(void) {
  int round_stars[GOLF_HOLES];
  for (int hole = 0; hole < GOLF_HOLES; hole++) round_stars[hole] = golf_hole_stars(&golf, hole);
  return golf_star_total(round_stars);
}

static const char *golf_coins_text(void) {
  static char text[TEXT_LIMIT];
  const int coins = golf_coins_between(&golf, 0, GOLF_HOLES);
  if (!coins) return "";
  snprintf(text, sizeof text, " · %d coin%s", coins, coins == 1 ? "" : "s");
  return text;
}

static void add_golf_nine(lv_obj_t *card, int first, int top) {
  static const char *const row_names[] = {"Hole", "Par", "Strokes", "Stars"};
  for (int row = 0; row < 4; row++) {
    lv_obj_t *name = ui_text(card, ui_fonts.meta, COLOUR_TEXT_3, row_names[row]);
    lv_obj_align(name, LV_ALIGN_TOP_RIGHT, -(GOLF_CARD_WIDTH - GOLF_LABEL_RIGHT),
      golf_row_middle(top, row) - digit_ink_middle(ui_fonts.meta));
  }
  for (int row = 0; row < 3; row++) {
    lv_obj_t *rule = chip(card, COLOUR_SURFACE_2, 0);
    place(rule, GOLF_LABEL_RIGHT + ui_px(12), top + row * GOLF_ROW + GOLF_RULE_DROP,
      GOLF_TOTAL_COLUMN + ui_px(36) - GOLF_LABEL_RIGHT - ui_px(12), ui_px(1));
  }
  const int hole_row = golf_row_middle(top, 0);
  const int par_row = golf_row_middle(top, 1);
  const int strokes_row = golf_row_middle(top, 2);
  for (int i = 0; i < GOLF_FRONT_NINE; i++) {
    const int hole = first + i;
    const int x = GOLF_FIRST_COLUMN + i * GOLF_COLUMN;
    const int par = golf_par(hole);
    lv_label_set_text_fmt(golf_cell(card, ui_fonts.meta, COLOUR_TEXT_3, x, hole_row), "%d",
      hole + 1);
    lv_label_set_text_fmt(golf_cell(card, ui_fonts.meta, COLOUR_TEXT_2, x, par_row), "%d", par);
    if (hole <= golf.hole) add_golf_strokes(card, golf.strokes[hole], par, x, strokes_row);
  }
  add_golf_star_row(card, first, golf_row_middle(top, 3));
  const int back = first >= GOLF_FRONT_NINE;
  lv_label_set_text(golf_cell(card, ui_fonts.meta, COLOUR_TEXT_3, GOLF_SUM_COLUMN, hole_row),
    back ? "In" : "Out");
  lv_label_set_text_fmt(golf_cell(card, ui_fonts.meta, COLOUR_TEXT_2, GOLF_SUM_COLUMN, par_row),
    "%d", golf_par_between(first, GOLF_FRONT_NINE));
  if (first <= golf.hole) {
    lv_label_set_text_fmt(golf_cell(card, ui_fonts.section, COLOUR_TEXT_1, GOLF_SUM_COLUMN,
      strokes_row), "%d", golf_strokes_between(&golf, first, GOLF_FRONT_NINE));
  }
  if (!back) return;
  lv_label_set_text(golf_cell(card, ui_fonts.meta, COLOUR_TEXT_3, GOLF_TOTAL_COLUMN, hole_row),
    "Total");
  lv_label_set_text_fmt(golf_cell(card, ui_fonts.meta, COLOUR_TEXT_2, GOLF_TOTAL_COLUMN, par_row),
    "%d", golf_par_between(0, GOLF_HOLES));
  lv_label_set_text_fmt(golf_cell(card, ui_fonts.section, COLOUR_TEXT_1, GOLF_TOTAL_COLUMN,
    strokes_row), "%d", golf_strokes_between(&golf, 0, GOLF_HOLES));
}

static void add_golf_star_row(lv_obj_t *card, int first, int middle) {
  const int width = GOLF_STAR_MOST * GOLF_STAR_SIZE + (GOLF_STAR_MOST - 1) * GOLF_STAR_GAP;
  int earned = 0;
  for (int i = 0; i < GOLF_FRONT_NINE; i++) {
    const int stars = golf_hole_stars(&golf, first + i);
    earned += stars;
    lv_obj_t *row = lv_obj_create(card);
    lv_obj_remove_style_all(row);
    place(row, GOLF_FIRST_COLUMN + i * GOLF_COLUMN - width / 2, middle - GOLF_STAR_SIZE / 2, width,
      GOLF_STAR_SIZE);
    lv_obj_add_event_cb(row, draw_golf_stars, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)stars);
  }
  lv_label_set_text_fmt(golf_cell(card, ui_fonts.meta, COLOUR_BRAND_YELLOW, GOLF_SUM_COLUMN,
    middle), "%d", earned);
  if (first < GOLF_FRONT_NINE) return;
  int round_stars[GOLF_HOLES];
  for (int hole = 0; hole < GOLF_HOLES; hole++) round_stars[hole] = golf_hole_stars(&golf, hole);
  lv_label_set_text_fmt(golf_cell(card, ui_fonts.meta, COLOUR_BRAND_YELLOW, GOLF_TOTAL_COLUMN,
    middle), "%d", golf_star_total(round_stars));
}

static void draw_golf_stars(lv_event_t *event) {
  const int stars = (int)(intptr_t)lv_event_get_user_data(event);
  lv_area_t area;
  lv_obj_get_coords(lv_event_get_target_obj(event), &area);
  const float radius = (float)GOLF_STAR_SIZE / 2;
  const int painted = ui_game_mark(UI_MARK_STAR) != NULL;
  for (int i = 0; i < GOLF_STAR_MOST; i++) {
    const float x = (float)area.x1 + radius + (float)(i * (GOLF_STAR_SIZE + GOLF_STAR_GAP));
    const float y = (float)area.y1 + radius;
    if (painted) {
      draw_golf_star_art(lv_event_get_layer(event), x, y, i < stars);
      continue;
    }
    draw_golf_star(lv_event_get_layer(event), x, y, radius,
      i < stars ? COLOUR_BRAND_YELLOW : GOLF_STAR_UNEARNED_COLOUR);
  }
}

static void draw_golf_star_art(lv_layer_t *layer, float x, float y, int earned) {
  const lv_image_dsc_t *star = ui_game_mark(earned ? UI_MARK_STAR : UI_MARK_STAR_EMPTY);
  const int width = (int)star->header.w;
  const int height = (int)star->header.h;
  const int left = (int)lroundf(x) - width / 2;
  const int top = (int)lroundf(y) - height / 2;
  lv_draw_image_dsc_t image;
  lv_draw_image_dsc_init(&image);
  image.src = star;
  lv_draw_image(layer, &image, &(lv_area_t){left, top, left + width - 1, top + height - 1});
}

static void draw_golf_star(lv_layer_t *layer, float x, float y, float radius, uint32_t colour) {
  lv_draw_triangle_dsc_t triangle;
  lv_draw_triangle_dsc_init(&triangle);
  triangle.color = lv_color_hex(colour);
  lv_point_precise_t corners[2 * GOLF_STAR_POINTS];
  for (int i = 0; i < 2 * GOLF_STAR_POINTS; i++) {
    const float reach = i % 2 ? radius * GOLF_STAR_INNER : radius;
    const float angle = FULL_TURN * (float)i / (2 * GOLF_STAR_POINTS) - FULL_TURN / 4;
    corners[i] = (lv_point_precise_t){x + cosf(angle) * reach, y + sinf(angle) * reach};
  }
  for (int i = 0; i < 2 * GOLF_STAR_POINTS; i++) {
    triangle.p[0] = (lv_point_precise_t){x, y};
    triangle.p[1] = corners[i];
    triangle.p[2] = corners[(i + 1) % (2 * GOLF_STAR_POINTS)];
    lv_draw_triangle(layer, &triangle);
  }
}

static void add_golf_strokes(lv_obj_t *card, int strokes, int par, int x, int middle) {
  const int badged = strokes < par;
  if (badged) {
    lv_obj_t *mark = chip(card, COLOUR_PRIMARY, GOLF_BADGE_RADIUS);
    lv_obj_set_style_bg_opa(mark, GOLF_HIGHLIGHT_OPA, 0);
    place(mark, x - GOLF_BADGE_WIDTH / 2, middle - GOLF_BADGE_HEIGHT / 2, GOLF_BADGE_WIDTH,
      GOLF_BADGE_HEIGHT);
  }
  const uint32_t colour = badged ? COLOUR_PRIMARY : strokes > par ? COLOUR_BRAND_ORANGE
    : COLOUR_TEXT_1;
  const int shift = badged && strokes < 10 ? digit_ink_shift(ui_fonts.section, (char)('0' + strokes))
    : 0;
  lv_label_set_text_fmt(golf_cell(card, ui_fonts.section, colour, x + shift, middle), "%d",
    strokes);
}

static lv_obj_t *golf_cell(lv_obj_t *card, const lv_font_t *font, uint32_t colour, int x,
  int middle) {
  lv_obj_t *cell = ui_text(card, font, colour, "");
  lv_obj_align(cell, LV_ALIGN_TOP_MID, x - GOLF_CARD_WIDTH / 2, middle - digit_ink_middle(font));
  return cell;
}

static int golf_row_middle(int top, int row) {
  return top + row * GOLF_ROW + GOLF_ROW_MIDDLE;
}

static int digit_ink_middle(const lv_font_t *font) {
  lv_font_glyph_dsc_t glyph;
  if (!lv_font_get_glyph_dsc(font, &glyph, '0', 0)) return lv_font_get_line_height(font) / 2;
  const int baseline = lv_font_get_line_height(font) - font->base_line;
  return baseline - glyph.ofs_y - glyph.box_h / 2;
}

static int digit_ink_shift(const lv_font_t *font, char digit) {
  lv_font_glyph_dsc_t glyph;
  if (!lv_font_get_glyph_dsc(font, &glyph, (uint32_t)digit, 0)) return 0;
  return ((int)glyph.adv_w - 2 * glyph.ofs_x - glyph.box_w) / 2;
}

static int golf_par_now(void) {
  return for_two() ? golf_match_par(&golf_match, golf_match.turn, golf.hole) : golf_par(golf.hole);
}

static void show_golf_header(void) {
  const int total = golf_strokes_between(&golf, 0, GOLF_HOLES);
  if (golf.phase == GOLF_OVER && !for_two()) {
    lv_label_set_text_fmt(stage_score, "%d", total);
    lv_label_set_text_fmt(golf_meta, "%s · Best round: %d · %d of %d stars",
      difficulty_names[current_level()], level_bests[current_level()][GAME_GOLF],
      golf_star_total(golf_stars_bests[current_level()]), GOLF_HOLES * GOLF_STAR_MOST);
  } else {
    lv_label_set_text_fmt(stage_score, "Hole %d", golf.hole + 1);
    lv_label_set_text_fmt(golf_meta, "Par %d · Strokes %d", golf_par_now(),
      golf.strokes[golf.hole]);
  }
  lv_obj_align(stage_score, LV_ALIGN_TOP_RIGHT, -SCREEN_PAD, SCORE_Y);
  const int meta_y = ui_top_on_baseline(ui_fonts.meta, ui_fonts.title, SCORE_Y) + GOLF_META_DROP;
  lv_obj_align(golf_meta, LV_ALIGN_TOP_RIGHT, -SCREEN_PAD, meta_y);
  lv_obj_set_flag(golf_meta, LV_OBJ_FLAG_HIDDEN, for_two() && !ui_game_player_to_play());
}

static void show_game_over(void) {
  lv_obj_clean(stage_hint);
  lv_obj_add_flag(stage_hint, LV_OBJ_FLAG_HIDDEN);
  hint_until = 0;
  replay_at = ui_clock_ms() + GAME_OVER_GUARD_MS;
  char stats[UI_GAME_OVER_STATS][TEXT_LIMIT];
  char best[TEXT_LIMIT] = "";
  struct ui_game_over over = {.won = ending_won && playing == GAME_SNAKE, .new_best = best_beaten};
  describe_over(&over, stats, best);
  over.best = best_before ? best : "";
  over.level = difficulty_names[current_level()];
  over.free_play = game_difficulty_free_play();
  over.lowest_wins = lower_score_wins[playing];
  if (playing == GAME_RACER && !board_in_child) ui_racer_hide_hud();
  if (playing == GAME_GOLF) {
    clear_golf_course();
    hide_golf_hud();
  }
  game_over = ui_game_over_show(stage, &over);
  const int cheered = over.new_best || over.won || over.free_play;
  if (playing != GAME_GOLF) play_sound(cheered ? "win" : "lose");
}

static void describe_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best) {
  if (playing == GAME_SNAKE) describe_snake_over(over, stats, best);
  if (playing == GAME_TENNIS) describe_tennis_over(over, stats, best);
  if (playing == GAME_BRICKS) describe_bricks_over(over, stats, best);
  if (playing == GAME_RUNNER) describe_runner_over(over, stats, best);
  if (playing == GAME_GOLF) describe_golf_over(over, stats, best);
  if (playing == GAME_RACER) describe_racer_over(over, stats, best);
}

static void describe_snake_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best) {
  over->score = snake.foods_eaten + 1;
  over->format_score = format_level;
  format_level(best_before, best, TEXT_LIMIT);
  snprintf(stats[0], TEXT_LIMIT, "Length %d", snake.longest);
  over->stats[0] = stats[0];
  if (!snake.fence.finished) return;
  snprintf(stats[1], TEXT_LIMIT, "Fences %d", snake.fence.finished);
  over->stats[1] = stats[1];
}

static void describe_tennis_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best) {
  over->score = tennis.run_points;
  over->format_score = format_points;
  format_points(best_before, best, TEXT_LIMIT);
  if (game_difficulty_free_play()) {
    snprintf(stats[0], TEXT_LIMIT, "Score %d–%d", tennis.scores[TENNIS_PLAYER],
      tennis.scores[TENNIS_COMPUTER]);
    over->stats[0] = stats[0];
    return;
  }
  snprintf(stats[0], TEXT_LIMIT, "Match %d", tennis.match);
  snprintf(stats[1], TEXT_LIMIT, "Lost %d–%d", tennis.scores[TENNIS_PLAYER],
    tennis.scores[TENNIS_COMPUTER]);
  over->stats[0] = stats[0];
  over->stats[1] = stats[1];
}

static void describe_bricks_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best) {
  over->score = bricks.score;
  over->format_score = format_grouped;
  format_grouped(best_before, best, TEXT_LIMIT);
  snprintf(stats[0], TEXT_LIMIT, "Round %d", bricks.round);
  over->stats[0] = stats[0];
}

static void describe_runner_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best) {
  char number[SCORE_TEXT];
  over->score = runner.score;
  over->format_score = format_grouped;
  format_grouped(best_before, best, TEXT_LIMIT);
  snprintf(stats[0], TEXT_LIMIT, "Zone %d", runner.zone);
  group_digits(runner.metres, number, sizeof number);
  snprintf(stats[1], TEXT_LIMIT, "%s m", number);
  group_digits(runner.chips, number, sizeof number);
  snprintf(stats[2], TEXT_LIMIT, "%s chip%s", number, runner.chips == 1 ? "" : "s");
  for (int i = 0; i < 3; i++) over->stats[i] = stats[i];
}

static void describe_golf_match_over(struct ui_game_over *over) {
  static const char *const titles[] = {"DRAW", "PLAYER 1 WINS", "PLAYER 2 WINS"};
  static char result[UI_TEXT];
  char pars[GAME_PLAYERS_MOST][TEXT_LIMIT];
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    describe_par(golf_match_over_par(&golf_match, player, GOLF_MATCH_HOLES), pars[player]);
    pars[player][0] = (char)tolower((unsigned char)pars[player][0]);
  }
  snprintf(result, sizeof result, "Player 1: %.30s · Player 2: %.30s", pars[0], pars[1]);
  struct golf_match_row rows[GOLF_MATCH_ROWS];
  over->title_words = titles[golf_match_leader(&golf_match, GOLF_MATCH_HOLES)];
  over->result = result;
  over->build_extra = build_golf_match_grid;
  over->extra_width = GOLF_CARD_WIDTH;
  over->extra_height = golf_match_rows(&golf_match, rows) * GOLF_MATCH_ROW;
}

static void describe_golf_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best) {
  if (for_two()) {
    describe_golf_match_over(over);
    return;
  }
  const int total = golf_strokes_between(&golf, 0, GOLF_HOLES);
  over->end_title = UI_END_ROUND_OVER;
  over->score = total;
  over->format_score = format_strokes;
  snprintf(best, TEXT_LIMIT, "%d", best_before);
  describe_par(total - golf_par_between(0, GOLF_HOLES), stats[0]);
  const int round_stars = golf_round_stars();
  snprintf(stats[1], TEXT_LIMIT, "%d star%s", round_stars, round_stars == 1 ? "" : "s");
  const char *coins = golf_coins_text();
  snprintf(stats[2], TEXT_LIMIT, "%s", *coins ? coins + strlen(" · ") : "");
  for (int i = 0; i < 3; i++) over->stats[i] = *stats[i] ? stats[i] : NULL;
  over->build_extra = build_golf_grid;
  over->extra_width = GOLF_CARD_WIDTH;
  over->extra_height = GOLF_BACK_TOP - GOLF_FRONT_TOP + 4 * GOLF_ROW;
}

static void describe_racer_over(struct ui_game_over *over, char stats[][TEXT_LIMIT], char *best) {
  over->score = racer.distance;
  over->format_score = format_metres;
  format_metres(best_before, best, TEXT_LIMIT);
  snprintf(stats[0], TEXT_LIMIT, "Stage %d", racer.stage);
  char chips[SCORE_TEXT];
  group_digits(racer.chips, chips, sizeof chips);
  snprintf(stats[1], TEXT_LIMIT, "%s chip%s", chips, racer.chips == 1 ? "" : "s");
  snprintf(stats[2], TEXT_LIMIT, "Top speed %d km/h", racer.top_kmh);
  over->stats[0] = stats[0];
  over->stats[1] = stats[1];
  over->stats[2] = stats[2];
}

static void format_level(int value, char *text, size_t size) {
  snprintf(text, size, "Level %d", value);
}

static void format_points(int value, char *text, size_t size) {
  char points[SCORE_TEXT];
  group_digits(value, points, sizeof points);
  snprintf(text, size, "%s point%s", points, value == 1 ? "" : "s");
}

static void format_grouped(int value, char *text, size_t size) {
  group_digits(value, text, size);
}

static void format_strokes(int value, char *text, size_t size) {
  snprintf(text, size, "%d stroke%s", value, value == 1 ? "" : "s");
}

static void format_metres(int value, char *text, size_t size) {
  ui_racer_metres(value, text, size);
  strncat(text, " m", size - strlen(text) - 1);
}

static void build_golf_grid(lv_obj_t *block) {
  add_golf_nine(block, 0, 0);
  add_golf_nine(block, GOLF_FRONT_NINE, GOLF_BACK_TOP - GOLF_FRONT_TOP);
}

static void build_golf_match_grid(lv_obj_t *block) {
  struct golf_match_row rows[GOLF_MATCH_ROWS];
  const int count = golf_match_rows(&golf_match, rows);
  for (int row = 0; row < count; row++) {
    const int top = row * GOLF_MATCH_ROW;
    add_golf_match_row(block, rows[row], top + GOLF_MATCH_ROW_MIDDLE);
    if (row + 1 == count) continue;
    place(chip(block, COLOUR_SURFACE_2, 0), GOLF_LABEL_RIGHT + ui_px(12),
      top + GOLF_MATCH_RULE_DROP, GOLF_TOTAL_COLUMN + ui_px(36) - GOLF_LABEL_RIGHT - ui_px(12),
      ui_px(1));
  }
}

static void add_golf_match_row(lv_obj_t *card, struct golf_match_row row, int middle) {
  const uint32_t dim = row.kind == GOLF_ROW_HOLES ? COLOUR_TEXT_3 : COLOUR_TEXT_2;
  int total = 0;
  add_golf_match_label(card, row, middle);
  for (int hole = 0; hole < GOLF_MATCH_HOLES; hole++) {
    const int x = GOLF_FIRST_COLUMN + hole * GOLF_COLUMN;
    const int par = golf_match_par(&golf_match, row.player, hole);
    if (row.kind == GOLF_ROW_STROKES) {
      add_golf_strokes(card, golf_match.games[row.player].strokes[hole], par, x, middle);
      continue;
    }
    total += par;
    lv_label_set_text_fmt(golf_cell(card, ui_fonts.meta, dim, x, middle), "%d",
      row.kind == GOLF_ROW_HOLES ? hole + 1 : par);
  }
  if (row.kind == GOLF_ROW_HOLES) {
    lv_label_set_text(golf_cell(card, ui_fonts.meta, dim, GOLF_SUM_COLUMN, middle), "Total");
    lv_label_set_text(golf_cell(card, ui_fonts.meta, dim, GOLF_TOTAL_COLUMN, middle), "To par");
    return;
  }
  if (row.kind == GOLF_ROW_PARS) {
    lv_label_set_text_fmt(golf_cell(card, ui_fonts.meta, dim, GOLF_SUM_COLUMN, middle), "%d",
      total);
    return;
  }
  lv_label_set_text_fmt(golf_cell(card, ui_fonts.section, COLOUR_TEXT_1, GOLF_SUM_COLUMN, middle),
    "%d", golf_match_strokes(&golf_match, row.player, GOLF_MATCH_HOLES));
  char over_par[TEXT_LIMIT];
  golf_match_describe_over_par(golf_match_over_par(&golf_match, row.player, GOLF_MATCH_HOLES),
    over_par, sizeof over_par);
  const int leads = golf_match_leader(&golf_match, GOLF_MATCH_HOLES) == row.player + 1;
  lv_label_set_text(golf_cell(card, ui_fonts.section, leads ? COLOUR_PRIMARY : COLOUR_TEXT_1,
    GOLF_TOTAL_COLUMN, middle), over_par);
}

static void add_golf_match_label(lv_obj_t *card, struct golf_match_row row, int middle) {
  const int played = row.kind == GOLF_ROW_STROKES;
  lv_obj_t *name = ui_text(card, ui_fonts.meta, played ? COLOUR_TEXT_1 : COLOUR_TEXT_3,
    row.kind == GOLF_ROW_HOLES ? "Hole" : "Par");
  if (played) lv_label_set_text_fmt(name, "Player %d", row.player + 1);
  lv_obj_update_layout(name);
  const int left = GOLF_LABEL_RIGHT - lv_obj_get_width(name);
  lv_obj_set_pos(name, left, middle - digit_ink_middle(ui_fonts.meta));
  if (!played) return;
  place(chip(card, player_colour(row.player + 1), GOLF_MATCH_SQUARE_RADIUS),
    left - GOLF_MATCH_SQUARE_GAP - GOLF_MATCH_SQUARE, middle - GOLF_MATCH_SQUARE / 2,
    GOLF_MATCH_SQUARE, GOLF_MATCH_SQUARE);
}

static int start_board_child(void) {
  if (!board_handlers.start_board) return 0;
  board_frame_ready = 0;
  size_board();
  lv_obj_update_layout(board);
  lv_area_t area;
  lv_obj_get_coords(board, &area);
  const struct ui_board_place place = {area.x1, area.y1, lv_area_get_width(&area),
    lv_area_get_height(&area)};
  const int level = current_level();
  const int best = playing == GAME_RUNNER ? runner_bests[level] : level_bests[level][playing];
  const unsigned hints_seen = (ui_racer_shift_hint_seen() ? UI_BOARD_HINT_SHIFT : 0) |
    (playing_choices().voice != UI_GAME_VOICE_OFF ? UI_BOARD_ANNOUNCER : 0);
  if (board_handlers.start_board(game_tunes[playing], &place, best, hints_seen)) {
    stop_board_child();
    return 0;
  }
  board_in_child = 1;
  drop_board_still();
  if (playing == GAME_SNAKE) start_snake_in_child();
  if (playing == GAME_BRICKS) bricks_start(&bricks);
  if (playing == GAME_BRICKS) show_bezel();
  if (playing == GAME_RUNNER) start_runner_in_child();
  if (playing == GAME_RACER) start_racer_in_child();
  if (playing == GAME_TENNIS) start_tennis_in_child();
  if (playing == GAME_GOLF) start_golf_in_child();
  return 1;
}

static void start_snake_in_child(void) {
  snake_start(&snake, snake_seed ? snake_seed : 1);
  snake_lost_ms = 0;
  snake_bursting = 0;
  snake_shown = snake.length;
  play_sound("serve");
}

static void start_runner_in_child(void) {
  runner_child_sprites = 1;
  drop_child_sprites();
  if (handlers.drop_art) handlers.drop_art(UI_GAME_ART_FIELD);
  runner_start(&runner, 1);
  runner.best_metres = runner_bests[current_level()];
  runner_lives_lost = 0;
  runner_shown_score = 0;
  runner_count_ms = 0;
}

static void start_racer_in_child(void) {
  racer_start(&racer, racer_seed ? racer_seed : 1);
  ui_racer_note_shift_hint_seen();
  play_sound("serve");
  play_cue("v-lets-go");
}

static void start_tennis_in_child(void) {
  tennis_start(&tennis);
  play_sound("serve");
}

static void advance_board_child(int elapsed_ms) {
  if (playing == GAME_SNAKE) advance_snake_child(elapsed_ms);
  if (playing == GAME_BRICKS) advance_bricks_child();
  if (playing == GAME_RUNNER) advance_runner_child(elapsed_ms);
  if (playing == GAME_RACER) advance_racer_child();
  if (playing == GAME_TENNIS) advance_tennis_child();
  if (playing == GAME_GOLF) advance_golf_child();
}

static void advance_tennis_child(void) {
  static struct tennis_board_state state;
  if (board_handlers.board_state(&state, sizeof state) && tennis_state_fits(&state.game)) {
    tennis = state.game;
    tennis_painted = state.painted;
    want_tennis_backdrop();
  }
  uint32_t events = 0;
  for (int taken = 0; taken < UI_BOARD_EVENTS && board_handlers.board_event(&events); taken++) {
    if (events & TENNIS_BOARD_DENIED) play_sound("denied");
    const enum tennis_event loudest = loudest_tennis_event(events);
    if (loudest != TENNIS_NOTHING) tennis_sound(loudest);
    const int walled = (events & TENNIS_BOARD_EVENT(TENNIS_WALL)) && loudest != TENNIS_WALL;
    if (walled || (events & TENNIS_BOARD_BOUNCE)) play_sound("wall");
  }
}

static int tennis_state_fits(const struct tennis_game *state) {
  return state->ball_count >= 0 && state->ball_count <= TENNIS_BALLS_MAX && state->match >= 1 &&
    state->scores[TENNIS_PLAYER] >= 0 && state->scores[TENNIS_COMPUTER] >= 0 &&
    state->smashes_used >= 0 && state->run_points >= 0 && (unsigned)state->last_hit < 2;
}

static enum tennis_event loudest_tennis_event(uint32_t events) {
  for (int event = TENNIS_WON; event > TENNIS_NOTHING; event--) {
    if (events & TENNIS_BOARD_EVENT(event)) return (enum tennis_event)event;
  }
  return TENNIS_NOTHING;
}

static void want_tennis_backdrop(void) {
  const int court = tennis_painted ? TENNIS_COURT_OF(tennis.match) : 0;
  if (court == tennis_backdrop_court) return;
  if (!court) {
    forget_tennis_stand();
    tennis_backdrop_court = 0;
    return;
  }
  request_tennis_stand(court);
}

static void request_tennis_stand(int court) {
  const struct ui_game_art_request request = {GAME_TENNIS, SCREEN_WIDTH, SCREEN_HEIGHT, 0, court};
  tennis_backdrop_court = court;
  if (board_handlers.load_backdrop) board_handlers.load_backdrop(&request);
}

static int tennis_stand_wanted(void) {
  return mode == MODE_BUILT_IN && playing == GAME_TENNIS && tennis_backdrop_court;
}

static void fall_back_to_tennis_tile(void) {
  forget_tennis_stand();
  tennis_backdrop_court = 0;
  show_tile();
}

static void forget_tennis_stand(void) {
  if (tennis_stand.data) {
    lv_obj_set_style_bg_image_src(stage, tile_image.data ? &tile_image : NULL, 0);
    lv_image_cache_drop(&tennis_stand);
    memset(&tennis_stand, 0, sizeof tennis_stand);
  }
  if (tennis_backdrop_court && handlers.drop_art) handlers.drop_art(UI_GAME_ART_FIELD);
}

static void release_board_paddle(void) {
  if (!tennis_in_child()) return;
  board_handlers.key_board(UI_KEY_UP, UI_BOARD_KEY_RELEASED, press_sends_release);
  board_handlers.key_board(UI_KEY_DOWN, UI_BOARD_KEY_RELEASED, press_sends_release);
}

static void start_golf_in_child(void) {
  const struct game_players players = game_players();
  golf_match_start(&golf_match, &players);
  golf = *golf_match_game(&golf_match);
  forget_golf_field();
  golf_shown_power_ms = -1;
  golf_hit_sent = 0;
  place_golf_power();
  draw_golf_power();
}

static void advance_golf_child(void) {
  static struct golf_match state;
  const int fits = board_handlers.board_state(&state, sizeof state) && golf_match_fits(&state) &&
    state.players == game_players().count;
  if (fits) take_golf_match(&state);
  uint32_t events = 0;
  for (int taken = 0; taken < UI_BOARD_EVENTS && board_handlers.board_event(&events); taken++) {
    for (int event = GOLF_WALL; event <= GOLF_TURN_CHANGED; event++) {
      if (!(events & 1u << event)) continue;
      play_golf_sound((enum golf_event)event);
      if (event == GOLF_HOLED && !golf_voice_called) release_golf_card();
      if (event == GOLF_HIT) update_score();
      settle_golf_event((enum golf_event)event);
    }
  }
  draw_golf_power();
}

static void take_golf_match(const struct golf_match *state) {
  golf_match = *state;
  for (int player = 0; player < golf_match.players; player++) {
    struct golf_game *game = &golf_match.games[player];
    game->course = golf_hole_at(game->hole);
  }
  golf = *golf_match_game(&golf_match);
}

static void release_golf_card(void) {
  if (board_handlers.voice_skipped_board) board_handlers.voice_skipped_board();
}

static void advance_snake_child(int elapsed_ms) {
  static struct snake_game state;
  count_snake_respawn(elapsed_ms);
  if (board_handlers.board_state(&state, sizeof state) && snake_state_fits(&state)) snake = state;
  uint32_t events = 0;
  for (int taken = 0; taken < UI_BOARD_EVENTS && board_handlers.board_event(&events); taken++) {
    snake_child_events(events);
  }
}

static int snake_state_fits(const struct snake_game *state) {
  return state->lives >= 0 && state->lives <= SNAKE_MOST_LIVES && state->length >= 1 &&
    state->length <= SNAKE_CELLS && state->foods_eaten >= 0 && state->bonus_count >= 0 &&
    state->bonus_count <= SNAKE_BONUS_MOST && state->bumpers >= 0 &&
    state->bumpers <= SNAKE_MOST_BUMPERS && state->bumper_steps >= 0 &&
    state->bumper_steps <= SNAKE_BUMPER_STEPS && state->fence.sides <= SNAKE_SIDES_ALL &&
    state->fence.warning_steps >= 0 && state->fence.warning_steps <= state->fence.warning_length &&
    state->fence.gems_left >= 0 && state->fence.gems_left <= state->fence.gems &&
    state->fence.finished >= 0;
}

static void snake_child_events(unsigned events) {
  if (events & SNAKE_BOARD_TURNED) play_sound("turn");
  const unsigned extras = events >> SNAKE_BOARD_EXTRAS_SHIFT;
  rival_sound(extras);
  snake_bumper_events(extras);
  snake_fence_events(extras);
  if (events & SNAKE_BOARD_EVENT(SNAKE_LIFE_LOST)) lose_snake_life();
  const int filled = (events & SNAKE_BOARD_EVENT(SNAKE_FILLED)) != 0;
  if (filled || (events & SNAKE_BOARD_EVENT(SNAKE_CRASHED))) {
    snake_shown = snake.length;
    end_snake(filled);
    return;
  }
  const int ate = (events & SNAKE_BOARD_EVENT(SNAKE_ATE)) != 0;
  const int life_gained = (extras & SNAKE_LIFE_GAINED) != 0;
  if (ate) play_sound(life_gained ? "snake-life" : "eat");
  if (ate) cue_snake_ate(extras);
  if (!ate && !(extras & SNAKE_RIVAL_ATE)) return;
  update_score();
  if (life_gained) pop_life();
}

static void advance_bricks_child(void) {
  static struct bricks_game state;
  if (board_handlers.board_state(&state, sizeof state) && bricks_state_fits(&state)) bricks = state;
  uint32_t events = 0;
  for (int taken = 0; taken < UI_BOARD_EVENTS && board_handlers.board_event(&events); taken++) {
    bricks_sound(loudest_bricks_event(events));
  }
}

static int bricks_state_fits(const struct bricks_game *state) {
  return state->lives >= 0 && state->lives <= BRICKS_MOST_LIVES && state->round >= 1 &&
    state->ball_count >= 1 && state->ball_count <= BRICKS_BALLS_MAX && state->score >= 0;
}

static enum bricks_event loudest_bricks_event(unsigned events) {
  enum bricks_event loudest = BRICKS_NOTHING;
  for (int event = BRICKS_NOTHING; event <= BRICKS_GAME_OVER; event++) {
    if (events & BRICKS_BOARD_EVENT(event)) loudest = (enum bricks_event)event;
  }
  return loudest;
}

static void next_stage_in_child(void) {
  drop_board_still();
  if (board_handlers.next_stage_board) board_handlers.next_stage_board();
}

static void advance_racer_child(void) {
  static struct racer_game state;
  if (board_handlers.board_state(&state, sizeof state) && racer_state_fits(&state)) racer = state;
  uint32_t events = 0;
  for (int taken = 0; taken < UI_BOARD_EVENTS && board_handlers.board_event(&events); taken++) {
    play_racer_sounds(events);
    settle_racer_events(events);
  }
  sound_racer_engine();
  if (racer.distance != score_rolls[0].value) update_score();
}

static int racer_state_fits(const struct racer_game *state) {
  return state->lives >= 0 && state->lives <= RACER_MOST_LIVES && state->stage >= 1 &&
    state->gear >= 1 && state->gear <= RACER_GEARS && state->shields >= 0 &&
    state->shields <= RACER_MOST_SHIELDS &&
    state->land >= 0 && state->land < RACER_LANDS && state->light >= 0 &&
    state->light < RACER_LIGHTS && state->distance >= 0 && state->chips >= 0;
}

static void advance_runner_child(int elapsed_ms) {
  take_runner_child_state();
  uint32_t events = 0;
  for (int taken = 0; taken < UI_BOARD_EVENTS && board_handlers.board_event(&events); taken++) {
    runner_child_events(events);
  }
  count_runner_score(elapsed_ms);
  advance_shield_leave(elapsed_ms);
  drop_child_sprites();
}

static void take_runner_child_state(void) {
  static struct runner_game state;
  if (board_handlers.board_state(&state, sizeof state) && runner_state_fits(&state)) runner = state;
}

static int runner_state_fits(const struct runner_game *state) {
  return state->shields >= 0 && state->shields <= RUNNER_MOST_SHIELDS && state->lives >= 0 &&
    state->lives <= RUNNER_MOST_LIVES && state->hazard_count >= 0 &&
    state->hazard_count <= RUNNER_HAZARDS && state->platform_count >= 0 &&
    state->platform_count <= RUNNER_PLATFORMS && state->cue_count >= 0 &&
    state->cue_count <= RUNNER_CUES && state->theme >= 0 && state->theme < RUNNER_THEMES &&
    state->course_theme >= 0 && state->course_theme < RUNNER_THEMES && state->zone >= 0 &&
    state->score >= 0 && state->metres >= 0;
}

static void runner_child_events(unsigned events) {
  if (events & RUNNER_LIFE_LOST) runner_lives_lost++;
  if (events & RUNNER_LIFE_LOST) note_idle_crash();
  play_runner_child_sounds(events);
  if (events & RUNNER_SHIELD_BROKEN && runner.shields < RUNNER_MOST_SHIELDS) break_shield_mark();
  if (events & RUNNER_GAME_OVER) runner_shown_score = runner.score;
  if (events & RUNNER_SCORE_FULL) fill_runner_score();
  update_score();
  if (events & RUNNER_LIFE_GAINED) pop_life();
  if (events & RUNNER_GAME_OVER) keep_runner_distance();
  if (events & RUNNER_GAME_OVER) end_after(RUNNER_END_MS, 0, runner.score);
}

static void play_runner_child_sounds(unsigned events) {
  cue_runner_events(events);
  if (events & RUNNER_LIFE_LOST) play_sound("lose");
  if (!(events & RUNNER_LIFE_LOST)) {
    if (events & RUNNER_JUMP) play_sound("jump");
    if (events & RUNNER_AIR_JUMP) play_sound("hop");
    if (events & RUNNER_CHIP_TAKEN) play_sound("chip");
    if (events & RUNNER_LIFE_GAINED) play_sound("life");
    else if (events & RUNNER_MILESTONE) play_sound("point");
  }
  if (events & RUNNER_SPRUNG) play_sound("jump");
  if (events & (RUNNER_CATCH | RUNNER_SHIELD_TAKEN | RUNNER_BOUNCE)) play_sound("hop");
  if (events & RUNNER_SHIELD_BROKEN) play_sound("wall");
  if (events & (RUNNER_PORTAL | RUNNER_BEAM_START)) play_sound("serve");
  if (events & RUNNER_BEAM_LANDED) play_sound("hop");
  if (events & (RUNNER_ZONE | RUNNER_DECK_BONUS | RUNNER_BEST_PASSED)) play_sound("point");
}

static void hold_board_still(void) {
  const uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (!board_handlers.board_snapshot(&pixels, &width, &height)) return;
  drop_board_still();
  ui_describe_xrgb(&board_still, pixels, width, height);
  lv_obj_set_style_bg_image_src(board, &board_still, 0);
}

static void drop_board_still(void) {
  if (!board_still.data) return;
  lv_obj_set_style_bg_image_src(board, NULL, 0);
  lv_image_cache_drop(&board_still);
  memset(&board_still, 0, sizeof board_still);
}

static void stop_board_child(void) {
  if (!board_in_child) return;
  board_in_child = 0;
  drop_board_still();
  board_handlers.quit_board();
}

static int mt_ui_test(void){
  static struct mt_entry sample[101];
  for(int i=0;i<101;i++){sample[i].system=i==100?5:0;snprintf(sample[i].name,sizeof sample[i].name,"Demo %d.nes",i);}
  mt_list=sample;mt_count=101;mt_group();
  if(row_count(TAB_NETWORK)!=4)return 1;
  mt_open(2);
  if(row_count(TAB_NETWORK)!=101)return 2;
  char name[TEXT_LIMIT],detail[TEXT_LIMIT];
  mt_describe(100,name,detail);
  if(strcmp(name,"Demo 99.nes"))return 3;
  mt_open(0);mt_open(3);
  if(row_count(TAB_NETWORK)!=2)return 4;
  mt_count=0;mt_list=NULL;mt_group();
  mt_setup=1;
  if(mt_rows()!=3 || mt_option_at(1)!=MT_SAVE || mt_option_at(2)!=MT_FORGET)return 5;
  mt_setup_key(UI_KEY_OK);
  if(mt_rows()!=8)return 6;
  selected[TAB_NETWORK]=MT_PASSWORD;
  strcpy(mt_form.password,"example");
  mt_group();
  if(selected[TAB_NETWORK]!=MT_PASSWORD)return 7;
  mt_describe(MT_PASSWORD,name,detail);
  if(strstr(detail,mt_form.password) || strstr(name,mt_form.password))return 8;
  mt_setup_key(UI_KEY_BACK);
  if(mt_setup || mt_form.password[0] || mt_rows()!=2)return 9;
  puts("Network console navigation and 101 titles OK");return 0;
}
