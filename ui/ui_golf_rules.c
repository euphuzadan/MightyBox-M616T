#include <math.h>
#include <pthread.h>
#include <string.h>
#include "ui_golf_rules.h"
#include "ui_game_difficulty.h"

#define FRICTION 0.98f
#define SAND_FRICTION 0.92f
#define STOP_SPEED 0.25f
#define BUMPER_BOOST 1.1f
#define WALL_KEEP 0.85f
#define BLOCK 8.0f
#define THIN 4.0f
#define RAIL 5.0f
#define GATE 6.0f
#define FLAT_TOP 30.0f
#define STILL_MS 500
#define LONG_ROLL_MS 10000
#define STILL_DISTANCE 2.0f
#define SOUND_GAP_MS 120
#define SOUND_SPEED 2.0f
#define LINE_STEP 10.0f
#define AIM_STEP 0.5f
#define AIM_STEPS 8000
#define AIM_PARTS 4.0f
#define TIP_SPEED 2.5f
#define TIP_PULL 0.12f
#define TIP_RIM_SHARE 0.7f
#define TIP_SWAYS 2.0f
#define TIP_SWAY 5.0f
#define BLOCKED_AIM_DOTS 2
#define WAY_ROUND_DEGREES 10
#define WAY_ROUND_STEP 40.0f
#define STAR_BITS 2
#define ON_LANE_SLACK 0.01f
#define DEGREES_TO_RADIANS 0.017453292f
#define RADIANS_TO_DEGREES 57.29578f
#define FULL_TURN 6.2831853f
#define SOLID_LIMIT (GOLF_HOLE_WALLS + GOLF_BLOCKERS + GOLF_WINDMILL_BARS + GOLF_BUMPERS + \
  GOLF_POSTS)

#define CORNER 28.0f
#define STRIP(ax, ay, bx, by, width) \
  {GOLF_STRIP, ax, ay, bx, by, 0, 0, 0, (width) / 2.0f, CORNER}
#define CUT_STRIP(ax, ay, bx, by, width, corner) \
  {GOLF_STRIP, ax, ay, bx, by, 0, 0, 0, (width) / 2.0f, corner}
#define ROUND_STRIP(ax, ay, bx, by, width) \
  {GOLF_STRIP, ax, ay, bx, by, 0, 0, 0, (width) / 2.0f, (width) / 2.0f}
#define DISC(x, y, radius) ROUND_STRIP(x, y, x, y, 2 * (radius))
#define ARC(x, y, radius, start, sweep, width) \
  {GOLF_ARC, x, y, x, y, radius, start, sweep, (width) / 2.0f, (width) / 2.0f}
#define SQUARE_ARC(x, y, radius, start, sweep, width) \
  {GOLF_ARC, x, y, x, y, radius, start, sweep, (width) / 2.0f, CORNER}
#define BLOCK_WALL(ax, ay, bx, by) {ax, ay, bx, by, BLOCK, GOLF_BLOCK}
#define THIN_WALL(ax, ay, bx, by) {ax, ay, bx, by, THIN, GOLF_BLOCK}
#define RAIL_WALL(ax, ay, bx, by) {ax, ay, bx, by, RAIL, GOLF_RAIL}
#define BLOCKER(ax, ay, bx, by, across, down, period) \
  {{ax, ay, bx, by, GATE, GOLF_GATE}, across, down, period}
#define RAMP(x, y, width, height, degrees, strength) \
  {GOLF_RAMP, {x, y, width, height}, {0, 0}, 0, strength, degrees}
#define MOUND(x, y, radius, strength) {GOLF_MOUND, {0, 0, 0, 0}, {x, y}, radius, strength, 0}
#define BOWL(x, y, radius, strength) {GOLF_BOWL, {0, 0, 0, 0}, {x, y}, radius, strength, 0}
#define TUNNEL(mx, my, ex, ey, degrees, slowest, fastest, ms) \
  {{mx, my}, {ex, ey}, degrees, slowest, fastest, ms}

static const float cup_radii[] = {15.0f, 13.0f, 11.0f};
static const float capture_speeds[][3] = {[GAME_DIFFICULTY_EASY] = {8.0f, 8.0f, 8.0f},
  [GAME_DIFFICULTY_NORMAL] = {7.0f, 5.5f, 5.0f}, [GAME_DIFFICULTY_HARD] = {5.0f, 4.5f, 4.0f}};
static const float tip_shares[] = {0.3f, 0.375f, 0.5f};

#define ARC_SAMPLE_DEGREES 1.0f
#define POLE_HALF_WIDTH 2.0f

struct solids {
  struct golf_wall walls[SOLID_LIMIT];
  int count;
};

struct bounds {
  float left;
  float top;
  float right;
  float bottom;
};

static struct golf_hole shifted_holes[GAME_DIFFICULTY_HARD + 1][GOLF_HOLES];
static pthread_once_t holes_centred = PTHREAD_ONCE_INIT;

static const struct golf_hole designed_holes[GOLF_HOLES] = {
  {.par = 2, .tee = {180, 300}, .cup = {720, 300},
    .pieces = {STRIP(170, 300, 830, 300, 170)},
    .walls = {BLOCK_WALL(570, 282, 570, 378)},
    .aims = {{570, 245}}},
  {.par = 2, .tee = {200, 160}, .cup = {803, 478},
    .pieces = {STRIP(150, 160, 780, 160, 170), STRIP(780, 160, 780, 470, 170)},
    .walls = {BLOCK_WALL(737, 92, 853, 208)},
    .aims = {{700, 160}}},
  {.par = 2, .tee = {160, 140}, .cup = {802, 431},
    .pieces = {STRIP(130, 140, 280, 140, 170), STRIP(330, 140, 440, 140, 80),
      STRIP(650, 400, 785, 400, 250)},
    .posts = {{657, 371}, {751, 471}},
    .tunnels = {TUNNEL(450, 140, 575, 400, 0, 3.0f, 22.0f, 500)},
    .aims = {{450, 140}}},
  {.par = 2, .tee = {150, 450}, .cup = {700, 85},
    .pieces = {STRIP(130, 450, 428, 450, 160), ARC(480, 270, 180, 90, -90, 160),
      STRIP(660, 218, 660, 105, 160)},
    .posts = {{579, 369}},
    .aims = {{560, 450}, {650, 260}}},
  {.par = 3, .tee = {150, 300}, .cup = {780, 300},
    .pieces = {STRIP(120, 300, 880, 300, 170)},
    .walls = {BLOCK_WALL(380, 210, 380, 300), BLOCK_WALL(620, 300, 620, 390)},
    .sand = {{830, 245, 100, 110}},
    .aims = {{380, 340}, {620, 260}}},
  {.par = 2, .tee = {180, 470}, .cup = {720, 290},
    .pieces = {STRIP(150, 480, 600, 330, 100), DISC(720, 290, 130)},
    .slopes = {BOWL(720, 290, 130, 0.08f)}},
  {.par = 3, .tee = {170, 300}, .cup = {650, 300},
    .pieces = {STRIP(130, 300, 500, 300, 170), DISC(650, 300, 170)},
    .bumpers = {{745, 300}, {602, 382}, {602, 218}}},
  {.par = 3, .tee = {150, 300}, .cup = {800, 300},
    .pieces = {STRIP(110, 300, 215, 300, 170), STRIP(250, 300, 655, 300, 70),
      SQUARE_ARC(500, 300, 200, 180, -180, 140), STRIP(760, 300, 760, 300, 260)},
    .sand = {{460, 265, 80, 70}},
    .aims = {{500, 500}},
    .coin = {600, 300}},
  {.par = 3, .tee = {160, 360}, .cup = {860, 360},
    .pieces = {STRIP(120, 360, 880, 360, 160), DISC(500, 300, 130), STRIP(250, 360, 250, 80, 100),
      STRIP(250, 80, 750, 80, 100), STRIP(750, 80, 750, 360, 100)},
    .windmill = {{500, 300}, 80, 2400},
    .coin = {500, 370}},
  {.par = 3, .tee = {170, 110}, .cup = {520, 490},
    .pieces = {STRIP(130, 110, 640, 110, 150), ROUND_STRIP(640, 110, 300, 490, 150),
      STRIP(300, 490, 870, 490, 150)},
    .walls = {RAIL_WALL(653, 60, 697, 160), RAIL_WALL(243, 440, 287, 540)},
    .aims = {{640, 110}, {300, 490}}},
  {.par = 4, .tee = {180, 440}, .cup = {840, 410},
    .pieces = {SQUARE_ARC(500, 440, 320, 180, 180, 140), STRIP(180, 440, 820, 440, 180)},
    .water = {{330, 350, 340, 58}, {330, 472, 340, 58}},
    .aims = {{500, 120}, {820, 440}},
    .coin = {500, 440}},
  {.par = 3, .tee = {250, 403}, .cup = {600, 458},
    .pieces = {STRIP(250, 480, 250, 320, 160), STRIP(140, 190, 360, 190, 180),
      STRIP(560, 480, 880, 480, 160), STRIP(880, 480, 880, 140, 160)},
    .walls = {THIN_WALL(211, 100, 211, 160), THIN_WALL(289, 100, 289, 160)},
    .posts = {{675, 506}},
    .tunnels = {TUNNEL(80, 190, 880, 170, 90, 3.0f, 8.0f, 600),
      TUNNEL(250, 128, 765, 480, 180, 3.0f, 14.0f, 500),
      TUNNEL(420, 190, 880, 320, 90, 4.0f, 9.0f, 500)},
    .aims = {{250, 128}},
    .coin = {250, 175}},
  {.par = 4, .tee = {290, 500}, .cup = {590, 310},
    .pieces = {STRIP(270, 500, 270, 332, 100), ARC(500, 310, 230, 180, 180, 100),
      ARC(570, 310, 160, 0, 180, 100), ARC(500, 310, 90, 180, 180, 100),
      STRIP(120, 400, 260, 400, 64)},
    .posts = {{180, 416}},
    .tunnels = {TUNNEL(105, 400, 500, 220, 0, 4.0f, 9.0f, 600)},
    .aims = {{337, 147}, {730, 310}, {410, 310}, {500, 220}},
    .coin = {220, 400}},
  {.par = 3, .tee = {170, 130}, .cup = {800, 480},
    .pieces = {STRIP(130, 130, 800, 130, 110), STRIP(800, 130, 800, 480, 110),
      STRIP(140, 130, 140, 480, 150), STRIP(140, 480, 800, 480, 150)},
    .walls = {THIN_WALL(757, 87, 843, 173), THIN_WALL(75, 415, 200, 540)},
    .blockers = {BLOCKER(470, 75, 470, 125, 0, 60, 2000)},
    .aims = {{800, 130}, {800, 300}},
    .coin = {560, 130}},
  {.par = 4, .tee = {600, 300}, .cup = {520, 510},
    .pieces = {STRIP(270, 300, 663, 300, 130), ARC(700, 195, 105, 90, -180, 130),
      STRIP(663, 90, 360, 90, 130), STRIP(300, 510, 800, 510, 130)},
    .blockers = {BLOCKER(640, 445, 640, 485, 0, 70, 2000)},
    .tunnels = {TUNNEL(380, 60, 780, 510, 180, 6.0f, 11.0f, 600)},
    .aims = {{663, 300}, {805, 195}, {663, 90}, {380, 60}}},
  {.par = 3, .tee = {160, 300}, .cup = {770, 300},
    .pieces = {STRIP(120, 300, 700, 300, 170), DISC(780, 300, 130)},
    .slopes = {RAMP(330, 215, 240, 170, 180, 0.15f)},
    .sand = {{840, 255, 50, 90}}},
  {.par = 4, .tee = {160, 520}, .cup = {640, 280},
    .pieces = {CUT_STRIP(160, 520, 160, 520, 160, 0), ARC(300, 440, 140, 180, 90, 160),
      CUT_STRIP(380, 300, 420, 300, 160, 0), CUT_STRIP(640, 280, 640, 280, 320, 40)},
    .slopes = {MOUND(640, 280, 120, 0.15f)},
    .water = {{770, 240, 24, 80}},
    .aims = {{160, 440}, {300, 300}}},
  {.par = 4, .tee = {160, 140}, .cup = {780, 460},
    .pieces = {CUT_STRIP(160, 140, 560, 140, 120, 20), DISC(320, 140, 120),
      CUT_STRIP(320, 200, 320, 280, 120, 0), ARC(440, 340, 120, 180, -90, 120),
      CUT_STRIP(500, 460, 720, 460, 120, 0), DISC(780, 460, 120)},
    .posts = {{480, 140}},
    .blockers = {BLOCKER(600, 400, 600, 455, 0, 65, 2000)},
    .windmill = {{320, 140}, 80, 2400},
    .slopes = {BOWL(780, 460, 120, 0.12f)},
    .tunnels = {TUNNEL(580, 140, 720, 400, 45, 4.0f, 8.0f, 500)},
    .aims = {{580, 140}}},
};

static const struct golf_hole normal_changes[GOLF_HOLES] = {
  [0] = {.cup = {729, 278}, .posts = {{462, 235}}, .aims = {{410, 270}, {570, 245}}},
  [1] = {.cup = {811, 495}, .posts = {{482, 185}, {812, 304}}, .aims = {{385, 155}, {700, 140}}},
  [3] = {.cup = {696, 79}, .posts = {{579, 369}, {710, 304}, {454, 440}},
    .aims = {{385, 477}, {560, 450}, {650, 260}}},
  [4] = {.cup = {789, 333}, .posts = {{507, 307}}},
  [5] = {.cup = {744, 345}, .posts = {{565, 318}, {645, 339}},
    .slopes = {BOWL(720, 290, 130, 0.05f)}, .aims = {{590, 362}, {650, 385}}},
  [6] = {.cup = {627, 313}, .bumpers = {{676, 394}, {558, 278}, {717, 235}},
    .aims = {{502, 330}}},
  [7] = {.cup = {785, 275}, .posts = {{696, 296}}},
  [8] = {.cup = {846, 362}, .posts = {{545, 418}}},
  [9] = {.cup = {489, 476}},
  [10] = {.cup = {859, 394}, .posts = {{755, 410}}},
  [12] = {.cup = {590, 310}, .posts = {{180, 416}, {553, 240}}},
  [13] = {.cup = {800, 480}, .posts = {{659, 133}},
    .blockers = {BLOCKER(470, 75, 470, 125, 0, 60, 2400)},
    .aims = {{200, 415}, {800, 130}, {800, 300}}},
  [14] = {.cup = {525, 527}, .posts = {{499, 73}},
    .blockers = {BLOCKER(649, 445, 649, 485, 0, 70, 2400)}},
  [15] = {.cup = {770, 300}, .posts = {{651, 277}}, .aims = {{462, 310}}},
  [16] = {.par = 5, .cup = {640, 280}, .slopes = {MOUND(640, 280, 120, 0.05f)}},
  [17] = {.cup = {747, 487}, .posts = {{480, 140}},
    .blockers = {BLOCKER(600, 400, 600, 455, 0, 65, 2400)}, .aims = {{470, 110}, {580, 140}}},
};

static const struct golf_hole hard_changes[GOLF_HOLES] = {
  [0] = {.par = 4, .cup = {689, 272}, .posts = {{499, 248}},
    .blockers = {BLOCKER(653, 223, 653, 273, 0, 80, 2400)}, .aims = {{470, 290}, {570, 245}}},
  [1] = {.cup = {811, 495}, .posts = {{482, 185}, {812, 304}},
    .blockers = {BLOCKER(733, 350, 733, 400, 70, 0, 2400)}},
  [2] = {.par = 3, .cup = {822, 426}, .posts = {{677, 388}, {256, 152}},
    .blockers = {BLOCKER(750, 354, 750, 404, 0, 100, 2400)}, .aims = {{277, 120}, {450, 140}}},
  [3] = {.par = 3, .cup = {699, 89}, .posts = {{579, 369}, {664, 283}},
    .blockers = {BLOCKER(308, 391, 308, 441, 0, 75, 2400)}},
  [4] = {.par = 4, .cup = {725, 297}, .posts = {{550, 357}},
    .blockers = {BLOCKER(688, 225, 688, 275, 0, 80, 2400)}},
  [5] = {.par = 3, .cup = {733, 363}, .posts = {{620, 326}},
    .blockers = {BLOCKER(517, 328, 517, 368, 0, 50, 2400)},
    .slopes = {BOWL(720, 290, 130, 0.05f)}},
  [6] = {.cup = {639, 265}, .bumpers = {{718, 206}, {707, 390}, {550, 302}},
    .blockers = {BLOCKER(441, 226, 441, 276, 0, 90, 2400)}, .aims = {{462, 250}}},
  [7] = {.par = 4, .cup = {767, 269}, .posts = {{540, 536}},
    .blockers = {BLOCKER(668, 231, 668, 281, 0, 50, 2400)}},
  [8] = {.par = 4, .cup = {821, 397}, .posts = {{536, 404}},
    .blockers = {BLOCKER(695, 284, 695, 334, 0, 85, 2400)}, .aims = {{510, 375}}},
  [9] = {.par = 4, .cup = {592, 506}, .posts = {{310, 126}},
    .aims = {{310, 100}, {640, 110}, {300, 490}}},
  [10] = {.cup = {792, 392}, .posts = {{747, 477}, {247, 431}},
    .aims = {{310, 250}, {500, 120}, {820, 440}}},
  [11] = {.par = 4, .cup = {609, 452}, .posts = {{629, 512}},
    .blockers = {BLOCKER(218, 246, 218, 286, 70, 0, 2400),
      BLOCKER(694, 430, 694, 470, 0, 50, 2400)}},
  [12] = {.cup = {590, 310}, .posts = {{180, 416}, {553, 237}, {269, 392}}},
  [13] = {.cup = {800, 480}, .posts = {{611, 479}, {165, 357}},
    .blockers = {BLOCKER(470, 75, 470, 125, 0, 60, 2400),
      BLOCKER(770, 327, 770, 377, 70, 0, 2400)}},
  [14] = {.cup = {487, 501}, .posts = {{553, 69}},
    .blockers = {BLOCKER(623, 445, 623, 485, 0, 70, 2400)}},
  [15] = {.cup = {807, 247}, .posts = {{682, 353}},
    .blockers = {BLOCKER(632, 226, 632, 276, 0, 80, 2400)}},
  [16] = {.cup = {760, 160}, .posts = {{430, 345}, {585, 145}},
    .slopes = {MOUND(640, 280, 120, 0.1f)}},
  [17] = {.cup = {815, 412}, .posts = {{480, 140}, {742, 481}},
    .blockers = {BLOCKER(600, 400, 600, 455, 0, 65, 2400),
      BLOCKER(541, 81, 541, 131, 0, 60, 2400)}, .aims = {{470, 110}, {580, 140}}},
};

static enum golf_event step_frame(struct golf_game *game);
static enum golf_event roll(struct golf_game *game);
static enum golf_event leave_tunnel(struct golf_game *game);
static enum golf_event roll_substep(struct golf_game *game, const struct solids *solids);
static int drop_in_cup(struct golf_game *game);
static int hole_out(struct golf_game *game);
static void pull_to_cup(struct golf_game *game);
static int start_tip(struct golf_game *game);
static enum golf_event tip_in(struct golf_game *game);
static int take_coin(struct golf_game *game);
static int enter_tunnel(struct golf_game *game);
static int in_water(const struct golf_game *game);
static enum golf_event splash(struct golf_game *game);
static enum golf_event stop_ball(struct golf_game *game);
static enum golf_event finish_hole(struct golf_game *game);
static enum golf_event leave_progress(struct golf_game *game);
static int level_now(void);
static int stage_of(int hole);
static void start_hole(struct golf_game *game, int hole);
static float turned_degrees(struct golf_turn *turn, int before_ms);
static float turn_speed(int turning_ms);
static void aim_along_route(struct golf_game *game);
static void settle_resting_ball(struct golf_game *game);
static enum golf_event collide(struct golf_game *game, const struct solids *solids);
static enum golf_event heard(struct golf_game *game, enum golf_event event, float into);
static void gather_solids(const struct golf_game *game, struct solids *solids);
static struct golf_wall round_solid(struct golf_spot spot, float radius);
static int push_out(struct golf_game *game, const struct golf_wall *wall, float *normal_x,
  float *normal_y);
static float bounce(struct golf_game *game, float normal_x, float normal_y, float keep,
  float boost);
static float bounce_off_windmill(struct golf_game *game, float normal_x, float normal_y);
static float keep_on_lane(struct golf_game *game);
static float piece_gap(const struct golf_piece *piece, float x, float y, struct golf_spot *near);
static float arc_gap(const struct golf_piece *piece, float x, float y, struct golf_spot *near);
static float lane_limit(const struct golf_piece *piece);
static float ball_corner(const struct golf_piece *piece);
static void pull_on_slopes(struct golf_game *game);
static int slope_pull(const struct golf_hole *hole, float x, float y, float *pull_x,
  float *pull_y);
static void track_stillness(struct golf_game *game);
static int near_fixed_solid(const struct golf_hole *hole, float x, float y);
static int degrees_to(struct golf_spot from, struct golf_spot to);
static int way_round(const struct golf_hole *hole, struct golf_spot from);
static int turn_towards(const struct golf_hole *hole, struct golf_spot from, struct golf_spot to);
static int nearest_aim(const struct golf_hole *hole, struct golf_spot from);
static int blocked_aim_path(struct golf_spot from, float angle, struct golf_spot *dots, int count,
  float first, float spacing);
static int touch_fixed_solids(struct golf_game *probe);
static int in_zone(const struct golf_zone *zone, float x, float y);
static int in_sand(const struct golf_game *game);
static float clampf(float value, float low, float high);
static const struct golf_hole *centred_holes(void);
static void centre_holes(void);
static void change_hole(struct golf_hole *hole, const struct golf_hole *change);
static void centre_hole(struct golf_hole *hole);
static struct bounds course_bounds(const struct golf_hole *hole);
static void take_in_lane(struct bounds *bounds, const struct golf_piece *piece);
static void take_in_strip(struct bounds *bounds, const struct golf_piece *piece, float reach);
static void take_in_arc(struct bounds *bounds, const struct golf_piece *piece, float reach);
static void take_in_wall(struct bounds *bounds, const struct golf_wall *wall);
static void take_in_zone(struct bounds *bounds, const struct golf_zone *zone);
static void take_in(struct bounds *bounds, float x, float y, float reach);
static void shift_hole(struct golf_hole *hole, float across, float down);
static void shift_spot(struct golf_spot *spot, float across, float down);
static void shift_wall(struct golf_wall *wall, float across, float down);
static void shift_zone(struct golf_zone *zone, float across, float down);

void golf_start(struct golf_game *game) {
  memset(game, 0, sizeof *game);
  start_hole(game, 0);
}

void golf_start_hole(struct golf_game *game, const struct golf_hole *hole) {
  game->course = hole;
  game->ball_x = hole->tee.x;
  game->ball_y = hole->tee.y;
  game->speed_x = 0;
  game->speed_y = 0;
  game->hit_x = hole->tee.x;
  game->hit_y = hole->tee.y;
  game->still_ms = 0;
  game->sound_ms = 0;
  game->tunnel = 0;
  game->tunnel_ms = 0;
  game->entry_speed = 0;
  game->entry_side = 0;
  game->power_ms = 0;
  game->clock_ms = 0;
  game->rolled_ms = 0;
  game->done_ms = 0;
  game->tip_ms = 0;
  game->dropped = 0;
  game->coins[game->hole] = 0;
  game->phase = GOLF_AIMING;
  aim_along_route(game);
}

void golf_aim(struct golf_game *game, float degrees) {
  if (game->phase != GOLF_AIMING) return;
  game->aim_degrees = fmodf(fmodf(game->aim_degrees + degrees, 360.0f) + 360.0f, 360.0f);
}

void golf_turn_press(struct golf_turn *turn, struct golf_game *game, float step) {
  *turn = (struct golf_turn){.step = step};
  golf_aim(game, step);
}

void golf_turn_hold(struct golf_turn *turn, float step) {
  if (step != turn->step) *turn = (struct golf_turn){.step = step, .down_ms = GOLF_TURN_AFTER_MS};
  turn->held = 1;
}

void golf_turn_release(struct golf_turn *turn, float step) {
  if (step == turn->step) golf_turn_end(turn);
}

void golf_turn_end(struct golf_turn *turn) {
  *turn = (struct golf_turn){0};
}

void golf_turn_advance(struct golf_turn *turn, struct golf_game *game, int elapsed_ms) {
  if (!turn->step) return;
  if (game->phase != GOLF_AIMING) {
    golf_turn_end(turn);
    return;
  }
  const int before_ms = turn->down_ms;
  turn->down_ms += elapsed_ms;
  if (turn->held) golf_aim(game, turned_degrees(turn, before_ms));
}

enum golf_event golf_hit(struct golf_game *game) {
  if (game->phase != GOLF_AIMING) return GOLF_NOTHING;
  const float speed = golf_power(game) * GOLF_MAX_SPEED;
  const float angle = game->aim_degrees * DEGREES_TO_RADIANS;
  game->speed_x = cosf(angle) * speed;
  game->speed_y = sinf(angle) * speed;
  game->hit_x = game->ball_x;
  game->hit_y = game->ball_y;
  game->still_x = game->ball_x;
  game->still_y = game->ball_y;
  game->still_ms = 0;
  game->strokes[game->hole]++;
  game->rolled_ms = 0;
  game->phase = GOLF_ROLLING;
  return GOLF_HIT;
}

enum golf_event golf_advance(struct golf_game *game, int elapsed_ms) {
  enum golf_event loudest = GOLF_NOTHING;
  game->carry_ms += elapsed_ms;
  while (game->carry_ms >= GOLF_FRAME_MS && game->phase != GOLF_OVER) {
    game->carry_ms -= GOLF_FRAME_MS;
    const enum golf_event event = step_frame(game);
    if (event > loudest) loudest = event;
  }
  return loudest;
}

enum golf_event golf_continue(struct golf_game *game) {
  if (game->phase != GOLF_PROGRESS) return GOLF_NOTHING;
  return leave_progress(game);
}

float golf_cup_radius(int hole) {
  return cup_radii[stage_of(hole)];
}

float golf_capture_speed(int hole) {
  return capture_speeds[level_now()][stage_of(hole)];
}

float golf_tip_reach(int hole) {
  const float share = tip_shares[game_difficulty_easy() ? 0 : game_difficulty_hard() ? 2 : 1];
  return golf_cup_radius(hole) + GOLF_BALL_RADIUS * (1.0f - 2.0f * share);
}

int golf_keeps_aim(void) {
  return game_difficulty_hard();
}

int golf_par(int hole) {
  return golf_hole_at(hole)->par + (game_difficulty_easy() ? 1 : 0);
}

int golf_has_coin(const struct golf_hole *hole) {
  return hole->coin.x > 0;
}

int golf_coin_kept(const struct golf_game *game, int hole) {
  return game->coins[hole] && game->holed[hole] && game->strokes[hole] <= golf_par(hole);
}

int golf_coins_between(const struct golf_game *game, int first, int count) {
  int total = 0;
  for (int i = first; i < first + count && i < GOLF_HOLES; i++) total += golf_coin_kept(game, i);
  return total;
}

const struct golf_hole *golf_hole_at(int hole) {
  return &centred_holes()[hole < 0 ? 0 : hole >= GOLF_HOLES ? GOLF_HOLES - 1 : hole];
}

int golf_piece_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_PIECES && hole->pieces[count].kind != GOLF_NO_PIECE) count++;
  return count;
}

int golf_wall_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_HOLE_WALLS && hole->walls[count].radius > 0) count++;
  return count;
}

int golf_bumper_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_BUMPERS && hole->bumpers[count].x > 0) count++;
  return count;
}

int golf_post_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_POSTS && hole->posts[count].x > 0) count++;
  return count;
}

int golf_blocker_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_BLOCKERS && hole->blockers[count].wall.radius > 0) count++;
  return count;
}

int golf_sand_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_SAND_ZONES && hole->sand[count].width > 0) count++;
  return count;
}

int golf_water_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_WATER_ZONES && hole->water[count].width > 0) count++;
  return count;
}

int golf_slope_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_SLOPES && hole->slopes[count].kind != GOLF_NO_SLOPE) count++;
  return count;
}

int golf_tunnel_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_TUNNELS && hole->tunnels[count].travel_ms > 0) count++;
  return count;
}

int golf_aim_count(const struct golf_hole *hole) {
  int count = 0;
  while (count < GOLF_AIM_SPOTS && hole->aims[count].x > 0) count++;
  return count;
}

int golf_has_windmill(const struct golf_hole *hole) {
  return hole->windmill.period_ms > 0;
}

int golf_on_lane(const struct golf_hole *hole, float x, float y) {
  struct golf_spot near;
  for (int i = 0; i < golf_piece_count(hole); i++) {
    const struct golf_piece *piece = &hole->pieces[i];
    if (piece_gap(piece, x, y, &near) <= lane_limit(piece) + ON_LANE_SLACK) return 1;
  }
  return 0;
}

int golf_clear_line(const struct golf_hole *hole, struct golf_spot from, struct golf_spot to) {
  const float length = hypotf(to.x - from.x, to.y - from.y);
  const int steps = (int)ceilf(length / LINE_STEP);
  for (int i = 1; i <= steps; i++) {
    const float t = (float)i / (float)steps;
    const float x = from.x + (to.x - from.x) * t;
    const float y = from.y + (to.y - from.y) * t;
    if (!golf_on_lane(hole, x, y) || near_fixed_solid(hole, x, y)) return 0;
  }
  return 1;
}

int golf_route_aim(const struct golf_hole *hole, struct golf_spot from) {
  if (golf_clear_line(hole, from, hole->cup)) return degrees_to(from, hole->cup);
  const int nearest = nearest_aim(hole, from);
  for (int i = golf_aim_count(hole) - 1; i >= 0; i--) {
    if (i < nearest && golf_clear_line(hole, from, hole->aims[nearest])) break;
    if (golf_clear_line(hole, from, hole->aims[i])) return degrees_to(from, hole->aims[i]);
  }
  return way_round(hole, from);
}

struct golf_wall golf_blocker_at(const struct golf_blocker *blocker, int clock_ms) {
  struct golf_wall wall = blocker->wall;
  if (blocker->period_ms <= 0) return wall;
  const float turn = (float)(clock_ms % blocker->period_ms) / (float)blocker->period_ms;
  const float along = (1.0f - cosf(FULL_TURN * turn)) / 2.0f;
  wall.x1 += blocker->travel_x * along;
  wall.x2 += blocker->travel_x * along;
  wall.y1 += blocker->travel_y * along;
  wall.y2 += blocker->travel_y * along;
  return wall;
}

struct golf_wall golf_windmill_at(const struct golf_windmill *windmill, int clock_ms) {
  const float turn = windmill->period_ms > 0
    ? (float)(clock_ms % windmill->period_ms) / (float)windmill->period_ms : 0.0f;
  const float across = cosf(FULL_TURN * turn) * windmill->arm;
  const float down = sinf(FULL_TURN * turn) * windmill->arm;
  const struct golf_spot pivot = windmill->pivot;
  return (struct golf_wall){pivot.x - across, pivot.y - down, pivot.x + across, pivot.y + down,
    GOLF_WINDMILL_RADIUS, GOLF_SPINNER};
}

struct golf_wall golf_windmill_bar_at(const struct golf_windmill *windmill, int bar,
  int clock_ms) {
  return golf_windmill_at(windmill, clock_ms + bar * windmill->period_ms / GOLF_WINDMILL_ARMS);
}

struct golf_spot golf_tunnel_spot(const struct golf_game *game) {
  const struct golf_tunnel *tunnel = &game->course->tunnels[game->tunnel];
  const float t = game->tunnel_ms > 0
    ? 1.0f - (float)game->tunnel_ms / (float)tunnel->travel_ms : 1.0f;
  return (struct golf_spot){tunnel->mouth.x + (tunnel->exit.x - tunnel->mouth.x) * t,
    tunnel->mouth.y + (tunnel->exit.y - tunnel->mouth.y) * t};
}

int golf_power_notch(const struct golf_game *game) {
  const int half = GOLF_POWER_MS / 2;
  const int from_full = game->power_ms <= half ? game->power_ms : GOLF_POWER_MS - game->power_ms;
  return from_full * GOLF_POWER_NOTCHES / half;
}

float golf_power(const struct golf_game *game) {
  return (float)golf_power_notch(game) / (float)GOLF_POWER_NOTCHES;
}

int golf_power_ms_after(const struct golf_game *game, int elapsed_ms) {
  if (game->phase != GOLF_AIMING) return game->power_ms;
  return (game->power_ms + elapsed_ms) % GOLF_POWER_MS;
}

float golf_power_level(int power_ms) {
  const int half = GOLF_POWER_MS / 2;
  const int from_empty = power_ms <= half ? power_ms : GOLF_POWER_MS - power_ms;
  return (float)from_empty / (float)half;
}

float golf_speed(const struct golf_game *game) {
  return sqrtf(game->speed_x * game->speed_x + game->speed_y * game->speed_y);
}

int golf_strokes_between(const struct golf_game *game, int first, int count) {
  int total = 0;
  for (int i = first; i < first + count && i < GOLF_HOLES; i++) total += game->strokes[i];
  return total;
}

int golf_par_between(int first, int count) {
  int total = 0;
  for (int i = first; i < first + count && i < GOLF_HOLES; i++) total += golf_par(i);
  return total;
}

int golf_new_best(int total, int best) {
  return total > 0 && (best <= 0 || total < best);
}

int golf_stars(int strokes, int par, int dropped) {
  if (!dropped || strokes <= 0) return 0;
  if (strokes == 1) return GOLF_STAR_MOST;
  return strokes <= par ? 2 : 1;
}

int golf_round_done(const struct golf_game *game) {
  if (game->hole + 1 < GOLF_HOLES) return 0;
  return game->holed[game->hole] || game->phase == GOLF_HOLE_DONE || game->phase == GOLF_OVER;
}

int golf_hole_stars(const struct golf_game *game, int hole) {
  return golf_stars(game->strokes[hole], golf_par(hole), game->holed[hole]);
}

int golf_pack_stars(const int *stars, int first, int count) {
  int packed = 0;
  for (int i = count - 1; i >= 0; i--) packed = (packed << STAR_BITS) | (stars[first + i] & 3);
  return packed;
}

void golf_unpack_stars(int packed, int *stars, int first, int count) {
  for (int i = 0; i < count; i++) {
    stars[first + i] = (packed >> (STAR_BITS * i)) & 3;
  }
}

int golf_aim_path(const struct golf_hole *hole, struct golf_spot from, float degrees, int bounces,
  struct golf_spot *dots, int count, float first, float spacing) {
  const float angle = degrees * DEGREES_TO_RADIANS;
  struct golf_game probe = {.course = hole, .ball_x = from.x, .ball_y = from.y,
    .speed_x = cosf(angle), .speed_y = sinf(angle)};
  float travelled = 0;
  int placed = 0;
  for (int step = 0; placed < count && step < AIM_STEPS; step++) {
    probe.ball_x += probe.speed_x * AIM_STEP;
    probe.ball_y += probe.speed_y * AIM_STEP;
    travelled += AIM_STEP;
    if (touch_fixed_solids(&probe) + (keep_on_lane(&probe) > 0)) {
      if (bounces-- <= 0) break;
      const float speed = golf_speed(&probe);
      probe.speed_x /= speed;
      probe.speed_y /= speed;
    }
    while (placed < count && travelled >= first + spacing * (float)placed) {
      dots[placed++] = (struct golf_spot){probe.ball_x, probe.ball_y};
    }
  }
  if (placed) return placed;
  return blocked_aim_path(from, angle, dots, count, first, spacing);
}

static int blocked_aim_path(struct golf_spot from, float angle, struct golf_spot *dots, int count,
  float first, float spacing) {
  const int shown = count < BLOCKED_AIM_DOTS ? count : BLOCKED_AIM_DOTS;
  for (int i = 0; i < shown; i++) {
    const float reach = first + spacing * (float)i;
    dots[i] = (struct golf_spot){from.x + cosf(angle) * reach, from.y + sinf(angle) * reach};
  }
  return shown;
}

static enum golf_event step_frame(struct golf_game *game) {
  game->clock_ms += GOLF_FRAME_MS;
  if (game->sound_ms > 0) game->sound_ms -= GOLF_FRAME_MS;
  if (game->phase == GOLF_AIMING) {
    game->power_ms = (game->power_ms + GOLF_FRAME_MS) % GOLF_POWER_MS;
    settle_resting_ball(game);
    if (game->strokes[game->hole] && start_tip(game)) game->phase = GOLF_ROLLING;
    return GOLF_NOTHING;
  }
  if (game->phase == GOLF_HOLE_DONE) {
    game->done_ms -= GOLF_FRAME_MS;
    return game->done_ms > 0 ? GOLF_NOTHING : finish_hole(game);
  }
  if (game->phase == GOLF_PROGRESS) {
    game->done_ms -= GOLF_FRAME_MS;
    return game->done_ms > 0 ? GOLF_NOTHING : leave_progress(game);
  }
  return roll(game);
}

static enum golf_event roll(struct golf_game *game) {
  enum golf_event loudest = GOLF_NOTHING;
  game->rolled_ms += GOLF_FRAME_MS;
  if (game->tunnel_ms > 0) return leave_tunnel(game);
  if (game->tip_ms > 0) return tip_in(game);
  pull_on_slopes(game);
  pull_to_cup(game);
  struct solids solids;
  gather_solids(game, &solids);
  const int was_in_sand = in_sand(game);
  for (int i = 0; i < GOLF_SUBSTEPS; i++) {
    const enum golf_event event = roll_substep(game, &solids);
    if (event == GOLF_HOLED || event == GOLF_TUNNEL) return event;
    if (event == GOLF_SPLASH) return splash(game);
    if (event > loudest) loudest = event;
    if (game->tip_ms > 0) return loudest;
  }
  if (!was_in_sand && in_sand(game) && GOLF_SAND > loudest) loudest = GOLF_SAND;
  const int slowed = in_sand(game) || game->rolled_ms > LONG_ROLL_MS;
  const float friction = slowed ? SAND_FRICTION : FRICTION;
  game->speed_x *= friction;
  game->speed_y *= friction;
  track_stillness(game);
  if (golf_speed(game) >= STOP_SPEED) return loudest;
  float pull_x = 0;
  float pull_y = 0;
  const int sloped = slope_pull(game->course, game->ball_x, game->ball_y, &pull_x, &pull_y);
  if (sloped && game->still_ms < STILL_MS) return loudest;
  const enum golf_event stopped = stop_ball(game);
  return stopped > loudest ? stopped : loudest;
}

static enum golf_event leave_tunnel(struct golf_game *game) {
  game->tunnel_ms -= GOLF_FRAME_MS;
  if (game->tunnel_ms > 0) return GOLF_NOTHING;
  const struct golf_tunnel *tunnel = &game->course->tunnels[game->tunnel];
  const float angle = ((float)tunnel->exit_degrees + game->entry_side * GOLF_TUNNEL_SPREAD) *
    DEGREES_TO_RADIANS;
  const float speed = tunnel->exit_slowest + (tunnel->exit_fastest - tunnel->exit_slowest) *
    game->entry_speed / GOLF_MAX_SPEED;
  game->tunnel_ms = 0;
  game->ball_x = tunnel->exit.x;
  game->ball_y = tunnel->exit.y;
  game->speed_x = cosf(angle) * speed;
  game->speed_y = sinf(angle) * speed;
  game->still_x = game->ball_x;
  game->still_y = game->ball_y;
  game->still_ms = 0;
  return GOLF_NOTHING;
}

static enum golf_event roll_substep(struct golf_game *game, const struct solids *solids) {
  game->ball_x += game->speed_x / GOLF_SUBSTEPS;
  game->ball_y += game->speed_y / GOLF_SUBSTEPS;
  const enum golf_event event = collide(game, solids);
  if (start_tip(game)) return event;
  if (drop_in_cup(game)) return GOLF_HOLED;
  if (enter_tunnel(game)) return GOLF_TUNNEL;
  if (in_water(game)) return GOLF_SPLASH;
  return take_coin(game) ? GOLF_COIN : event;
}

static int drop_in_cup(struct golf_game *game) {
  const struct golf_spot cup = game->course->cup;
  const float cup_x = game->ball_x - cup.x;
  const float cup_y = game->ball_y - cup.y;
  const float radius = golf_cup_radius(game->hole);
  const int over_cup = cup_x * cup_x + cup_y * cup_y < radius * radius;
  if (!over_cup || golf_speed(game) >= golf_capture_speed(game->hole)) return 0;
  return hole_out(game);
}

static int hole_out(struct golf_game *game) {
  const struct golf_spot cup = game->course->cup;
  game->ball_x = cup.x;
  game->ball_y = cup.y;
  game->speed_x = 0;
  game->speed_y = 0;
  game->dropped = 1;
  game->holed[game->hole] = 1;
  game->done_ms = GOLF_HOLE_DONE_MS;
  game->phase = GOLF_HOLE_DONE;
  return 1;
}

static void pull_to_cup(struct golf_game *game) {
  if (game_difficulty_hard()) return;
  const float away_x = game->course->cup.x - game->ball_x;
  const float away_y = game->course->cup.y - game->ball_y;
  const float away = hypotf(away_x, away_y);
  if (away <= 0 || away >= golf_tip_reach(game->hole)) return;
  game->speed_x += away_x / away * TIP_PULL * GOLF_SUBSTEPS;
  game->speed_y += away_y / away * TIP_PULL * GOLF_SUBSTEPS;
}

static int start_tip(struct golf_game *game) {
  if (game_difficulty_hard() || golf_speed(game) >= TIP_SPEED) return 0;
  const float out_x = game->ball_x - game->course->cup.x;
  const float out_y = game->ball_y - game->course->cup.y;
  if (hypotf(out_x, out_y) >= golf_tip_reach(game->hole)) return 0;
  game->tip_ms = GOLF_TIP_MS;
  game->tip_side = out_x * game->speed_y < out_y * game->speed_x ? -1.0f : 1.0f;
  game->tip_from = (struct golf_spot){game->ball_x, game->ball_y};
  return 1;
}

static enum golf_event tip_in(struct golf_game *game) {
  game->tip_ms -= GOLF_FRAME_MS;
  if (game->tip_ms <= 0) {
    game->tip_ms = 0;
    hole_out(game);
    return GOLF_HOLED;
  }
  const struct golf_spot cup = game->course->cup;
  const float out_x = game->tip_from.x - cup.x;
  const float out_y = game->tip_from.y - cup.y;
  const float t = 1.0f - (float)game->tip_ms / GOLF_TIP_MS;
  const float on_rim = fminf(1.0f, t / TIP_RIM_SHARE);
  const float inside = fmaxf(0.0f, (t - TIP_RIM_SHARE) / (1.0f - TIP_RIM_SHARE));
  const float reach = hypotf(out_x, out_y);
  const float sway = reach > 0 ? game->tip_side * TIP_SWAY *
    sinf(FULL_TURN * TIP_SWAYS * on_rim) * (1.0f - on_rim) / reach : 0;
  const float left = 1.0f - inside * inside;
  const float x = cup.x + (out_x * cosf(sway) - out_y * sinf(sway)) * left;
  const float y = cup.y + (out_x * sinf(sway) + out_y * cosf(sway)) * left;
  game->speed_x = x - game->ball_x;
  game->speed_y = y - game->ball_y;
  game->ball_x = x;
  game->ball_y = y;
  return GOLF_NOTHING;
}

static int take_coin(struct golf_game *game) {
  const struct golf_hole *hole = game->course;
  if (!golf_has_coin(hole) || game->coins[game->hole]) return 0;
  const float away = hypotf(game->ball_x - hole->coin.x, game->ball_y - hole->coin.y);
  if (away >= GOLF_COIN_RADIUS + GOLF_BALL_RADIUS) return 0;
  game->coins[game->hole] = 1;
  return 1;
}

static int enter_tunnel(struct golf_game *game) {
  const struct golf_hole *hole = game->course;
  for (int i = 0; i < golf_tunnel_count(hole); i++) {
    const struct golf_tunnel *tunnel = &hole->tunnels[i];
    const float away_x = game->ball_x - tunnel->mouth.x;
    const float away_y = game->ball_y - tunnel->mouth.y;
    if (hypotf(away_x, away_y) >= GOLF_TUNNEL_REACH) continue;
    const float speed = golf_speed(game);
    game->entry_speed = fminf(speed, GOLF_MAX_SPEED);
    game->entry_side = speed > 0
      ? (game->speed_x * away_y - game->speed_y * away_x) / (speed * GOLF_TUNNEL_REACH) : 0;
    game->tunnel = i;
    game->tunnel_ms = tunnel->travel_ms;
    game->ball_x = tunnel->mouth.x;
    game->ball_y = tunnel->mouth.y;
    game->speed_x = 0;
    game->speed_y = 0;
    return 1;
  }
  return 0;
}

static int in_water(const struct golf_game *game) {
  const struct golf_hole *hole = game->course;
  for (int i = 0; i < golf_water_count(hole); i++) {
    if (in_zone(&hole->water[i], game->ball_x, game->ball_y)) return 1;
  }
  return 0;
}

static enum golf_event splash(struct golf_game *game) {
  game->impact_x = game->ball_x;
  game->impact_y = game->ball_y;
  game->ball_x = game->hit_x;
  game->ball_y = game->hit_y;
  const enum golf_event stopped = stop_ball(game);
  return stopped == GOLF_CAPPED ? stopped : GOLF_SPLASH;
}

static enum golf_event stop_ball(struct golf_game *game) {
  game->speed_x = 0;
  game->speed_y = 0;
  if (game->strokes[game->hole] < GOLF_STROKE_CAP) {
    game->phase = GOLF_AIMING;
    if (!golf_keeps_aim()) aim_along_route(game);
    return GOLF_NOTHING;
  }
  game->dropped = 0;
  game->done_ms = GOLF_HOLE_DONE_MS;
  game->phase = GOLF_HOLE_DONE;
  return GOLF_CAPPED;
}

static enum golf_event finish_hole(struct golf_game *game) {
  if (game->hole + 1 >= GOLF_HOLES) {
    game->phase = GOLF_OVER;
    return GOLF_ROUND_OVER;
  }
  game->done_ms = GOLF_PROGRESS_MS;
  game->phase = GOLF_PROGRESS;
  return GOLF_PROGRESS_SHOWN;
}

static enum golf_event leave_progress(struct golf_game *game) {
  start_hole(game, game->hole + 1);
  return GOLF_NEXT_HOLE;
}

static int level_now(void) {
  if (game_difficulty_easy()) return GAME_DIFFICULTY_EASY;
  return game_difficulty_hard() ? GAME_DIFFICULTY_HARD : GAME_DIFFICULTY_NORMAL;
}

static int stage_of(int hole) {
  if (game_difficulty_easy()) return 0;
  const int stage = hole < GOLF_CUP_AIM_HOLES ? 0 : hole < GOLF_FRONT_NINE ? 1 : 2;
  const int last = (int)(sizeof cup_radii / sizeof *cup_radii) - 1;
  return game_difficulty_hard() && stage < last ? stage + 1 : stage;
}

static void start_hole(struct golf_game *game, int hole) {
  game->hole = hole;
  golf_start_hole(game, &centred_holes()[hole]);
}

static float turned_degrees(struct golf_turn *turn, int before_ms) {
  const int from_ms = before_ms > GOLF_TURN_AFTER_MS ? before_ms : GOLF_TURN_AFTER_MS;
  if (turn->down_ms <= from_ms) return 0;
  const float share = fabsf(turn->step) < GOLF_AIM_STEP ? GOLF_TURN_FINE_SHARE : 1.0f;
  const float turned = turn->carry + copysignf(share, turn->step) *
    turn_speed(turn->down_ms - GOLF_TURN_AFTER_MS) * (float)(turn->down_ms - from_ms) / 1000.0f;
  const float shown = truncf(turned * AIM_PARTS) / AIM_PARTS;
  turn->carry = turned - shown;
  return shown;
}

static float turn_speed(int turning_ms) {
  const float risen = fminf(1.0f, (float)turning_ms / GOLF_TURN_RISE_MS);
  return GOLF_TURN_FIRST_SPEED + (GOLF_TURN_TOP_SPEED - GOLF_TURN_FIRST_SPEED) * risen * risen;
}

static void aim_along_route(struct golf_game *game) {
  const struct golf_spot ball = {game->ball_x, game->ball_y};
  game->aim_degrees = (float)golf_route_aim(game->course, ball);
}

static void settle_resting_ball(struct golf_game *game) {
  struct solids solids;
  gather_solids(game, &solids);
  float normal_x = 0;
  float normal_y = 0;
  for (int i = 0; i < solids.count; i++) push_out(game, &solids.walls[i], &normal_x, &normal_y);
  keep_on_lane(game);
  game->speed_x = 0;
  game->speed_y = 0;
}

static enum golf_event collide(struct golf_game *game, const struct solids *solids) {
  enum golf_event event = GOLF_NOTHING;
  float normal_x = 0;
  float normal_y = 0;
  for (int i = 0; i < solids->count; i++) {
    const struct golf_wall *wall = &solids->walls[i];
    if (!push_out(game, wall, &normal_x, &normal_y)) continue;
    const enum golf_wall_kind kind = wall->kind;
    const float into = kind == GOLF_SPINNER ? bounce_off_windmill(game, normal_x, normal_y)
      : kind == GOLF_RAIL ? bounce(game, normal_x, normal_y, 1.0f, BUMPER_BOOST)
      : kind == GOLF_GATE ? bounce(game, normal_x, normal_y, 1.0f, 1.0f)
      : bounce(game, normal_x, normal_y, WALL_KEEP, 1.0f);
    const enum golf_event hit = heard(game, kind == GOLF_RAIL ? GOLF_BUMPER : GOLF_WALL, into);
    if (hit > event) event = hit;
  }
  const enum golf_event edge = heard(game, GOLF_WALL, keep_on_lane(game));
  return edge > event ? edge : event;
}

static enum golf_event heard(struct golf_game *game, enum golf_event event, float into) {
  if (into <= SOUND_SPEED || game->sound_ms > 0) return GOLF_NOTHING;
  game->sound_ms = SOUND_GAP_MS;
  return event;
}

static void gather_solids(const struct golf_game *game, struct solids *solids) {
  const struct golf_hole *hole = game->course;
  solids->count = 0;
  for (int i = 0; i < golf_blocker_count(hole); i++) {
    solids->walls[solids->count++] = golf_blocker_at(&hole->blockers[i], game->clock_ms);
  }
  if (golf_has_windmill(hole)) {
    for (int bar = 0; bar < GOLF_WINDMILL_BARS; bar++) {
      solids->walls[solids->count++] = golf_windmill_bar_at(&hole->windmill, bar, game->clock_ms);
    }
  }
  for (int i = 0; i < golf_wall_count(hole); i++) solids->walls[solids->count++] = hole->walls[i];
  for (int i = 0; i < golf_bumper_count(hole); i++) {
    solids->walls[solids->count++] = round_solid(hole->bumpers[i], GOLF_BUMPER_RADIUS);
  }
  for (int i = 0; i < golf_post_count(hole); i++) {
    solids->walls[solids->count++] = round_solid(hole->posts[i], GOLF_POST_RADIUS);
  }
}

static struct golf_wall round_solid(struct golf_spot spot, float radius) {
  return (struct golf_wall){spot.x, spot.y, spot.x, spot.y, radius, GOLF_RAIL};
}

static int push_out(struct golf_game *game, const struct golf_wall *wall, float *normal_x,
  float *normal_y) {
  const float along_x = wall->x2 - wall->x1;
  const float along_y = wall->y2 - wall->y1;
  const float length_squared = along_x * along_x + along_y * along_y;
  const float t = length_squared > 0
    ? clampf(((game->ball_x - wall->x1) * along_x + (game->ball_y - wall->y1) * along_y) /
      length_squared, 0.0f, 1.0f)
    : 0.0f;
  const float near_x = wall->x1 + along_x * t;
  const float near_y = wall->y1 + along_y * t;
  const float away_x = game->ball_x - near_x;
  const float away_y = game->ball_y - near_y;
  const float reach = wall->radius + GOLF_BALL_RADIUS;
  const float distance_squared = away_x * away_x + away_y * away_y;
  if (distance_squared >= reach * reach) return 0;
  const float distance = sqrtf(distance_squared);
  const float length = sqrtf(length_squared);
  if (distance > 0.0001f) {
    *normal_x = away_x / distance;
    *normal_y = away_y / distance;
  } else if (length > 0) {
    *normal_x = -along_y / length;
    *normal_y = along_x / length;
  } else {
    *normal_x = 1.0f;
    *normal_y = 0.0f;
  }
  game->ball_x = near_x + *normal_x * reach;
  game->ball_y = near_y + *normal_y * reach;
  game->impact_x = game->ball_x;
  game->impact_y = game->ball_y;
  return 1;
}

static float bounce(struct golf_game *game, float normal_x, float normal_y, float keep,
  float boost) {
  const float into = game->speed_x * normal_x + game->speed_y * normal_y;
  if (into >= 0) return 0;
  game->speed_x -= (1.0f + keep) * into * normal_x;
  game->speed_y -= (1.0f + keep) * into * normal_y;
  const float speed = golf_speed(game);
  const float boosted = fminf(speed * boost, GOLF_MAX_SPEED);
  if (speed > 0 && boosted != speed) {
    game->speed_x *= boosted / speed;
    game->speed_y *= boosted / speed;
  }
  return -into;
}

static float bounce_off_windmill(struct golf_game *game, float normal_x, float normal_y) {
  const struct golf_windmill *windmill = &game->course->windmill;
  const float spin = FULL_TURN * GOLF_FRAME_MS / (float)windmill->period_ms;
  const float bar_x = -spin * (game->ball_y - windmill->pivot.y);
  const float bar_y = spin * (game->ball_x - windmill->pivot.x);
  const float into = (game->speed_x - bar_x) * normal_x + (game->speed_y - bar_y) * normal_y;
  if (into >= 0) return 0;
  game->speed_x -= (1.0f + WALL_KEEP) * into * normal_x;
  game->speed_y -= (1.0f + WALL_KEEP) * into * normal_y;
  const float speed = golf_speed(game);
  if (speed > GOLF_MAX_SPEED) {
    game->speed_x *= GOLF_MAX_SPEED / speed;
    game->speed_y *= GOLF_MAX_SPEED / speed;
  }
  return -into;
}

static float keep_on_lane(struct golf_game *game) {
  const struct golf_hole *hole = game->course;
  float least_over = INFINITY;
  struct golf_spot near = {0, 0};
  float gap = 0;
  float limit = 0;
  for (int i = 0; i < golf_piece_count(hole); i++) {
    const struct golf_piece *piece = &hole->pieces[i];
    struct golf_spot piece_near;
    const float piece_distance = piece_gap(piece, game->ball_x, game->ball_y, &piece_near);
    const float piece_limit = lane_limit(piece);
    if (piece_distance <= piece_limit) return 0;
    if (piece_distance - piece_limit >= least_over) continue;
    least_over = piece_distance - piece_limit;
    near = piece_near;
    gap = piece_distance;
    limit = piece_limit;
  }
  if (gap <= 0) return 0;
  const float normal_x = (game->ball_x - near.x) / gap;
  const float normal_y = (game->ball_y - near.y) / gap;
  game->ball_x = near.x + normal_x * limit;
  game->ball_y = near.y + normal_y * limit;
  game->impact_x = game->ball_x;
  game->impact_y = game->ball_y;
  return bounce(game, -normal_x, -normal_y, WALL_KEEP, 1.0f);
}

static float piece_gap(const struct golf_piece *piece, float x, float y, struct golf_spot *near) {
  if (piece->kind == GOLF_ARC) return arc_gap(piece, x, y, near);
  const float length = hypotf(piece->x2 - piece->x1, piece->y2 - piece->y1);
  const float along_x = length > 0 ? (piece->x2 - piece->x1) / length : 1.0f;
  const float along_y = length > 0 ? (piece->y2 - piece->y1) / length : 0.0f;
  const float middle_x = (piece->x1 + piece->x2) / 2;
  const float middle_y = (piece->y1 + piece->y2) / 2;
  const float half_long = length / 2 + piece->half_width - ball_corner(piece);
  const float half_short = piece->half_width - ball_corner(piece);
  const float along = (x - middle_x) * along_x + (y - middle_y) * along_y;
  const float across = (y - middle_y) * along_x - (x - middle_x) * along_y;
  const float core_along = clampf(along, -half_long, half_long);
  const float core_across = clampf(across, -half_short, half_short);
  *near = (struct golf_spot){middle_x + along_x * core_along - along_y * core_across,
    middle_y + along_y * core_along + along_x * core_across};
  return hypotf(along - core_along, across - core_across);
}

static float arc_gap(const struct golf_piece *piece, float x, float y, struct golf_spot *near) {
  const float sweep = fabsf(piece->sweep_degrees);
  const float start = piece->sweep_degrees < 0 ? piece->start_degrees + piece->sweep_degrees
    : piece->start_degrees;
  const float core = piece->half_width - ball_corner(piece);
  const float out_x = x - piece->x1;
  const float out_y = y - piece->y1;
  const float out = hypotf(out_x, out_y);
  const float angle = atan2f(out_y, out_x) * RADIANS_TO_DEGREES;
  const float past_start = fmodf(fmodf(angle - start, 360.0f) + 360.0f, 360.0f);
  if (out > 0.0001f && past_start <= sweep) {
    const float reach = clampf(out, piece->radius - core, piece->radius + core);
    *near = (struct golf_spot){piece->x1 + out_x / out * reach, piece->y1 + out_y / out * reach};
    return fmaxf(0.0f, fabsf(out - piece->radius) - core);
  }
  float least = INFINITY;
  const float ends[2] = {start * DEGREES_TO_RADIANS, (start + sweep) * DEGREES_TO_RADIANS};
  for (int i = 0; i < 2; i++) {
    const float along_x = cosf(ends[i]);
    const float along_y = sinf(ends[i]);
    const float reach = clampf(out_x * along_x + out_y * along_y, piece->radius - core,
      piece->radius + core);
    const struct golf_spot end = {piece->x1 + along_x * reach, piece->y1 + along_y * reach};
    const float gap = hypotf(x - end.x, y - end.y);
    if (gap >= least) continue;
    least = gap;
    *near = end;
  }
  return least;
}

static float lane_limit(const struct golf_piece *piece) {
  return ball_corner(piece) - GOLF_BALL_RADIUS;
}

static float ball_corner(const struct golf_piece *piece) {
  return fmaxf(piece->corner, GOLF_BALL_RADIUS);
}

static void pull_on_slopes(struct golf_game *game) {
  float pull_x = 0;
  float pull_y = 0;
  if (!slope_pull(game->course, game->ball_x, game->ball_y, &pull_x, &pull_y)) return;
  game->speed_x += pull_x;
  game->speed_y += pull_y;
}

static int slope_pull(const struct golf_hole *hole, float x, float y, float *pull_x,
  float *pull_y) {
  for (int i = 0; i < golf_slope_count(hole); i++) {
    const struct golf_slope *slope = &hole->slopes[i];
    if (slope->kind == GOLF_RAMP) {
      if (!in_zone(&slope->area, x, y)) continue;
      const float angle = (float)slope->downhill_degrees * DEGREES_TO_RADIANS;
      *pull_x = cosf(angle) * slope->strength;
      *pull_y = sinf(angle) * slope->strength;
      return 1;
    }
    const float out_x = x - slope->centre.x;
    const float out_y = y - slope->centre.y;
    const float out = hypotf(out_x, out_y);
    if (out >= slope->radius) continue;
    const float flat = slope->kind == GOLF_MOUND ? FLAT_TOP : 1.0f;
    if (out <= flat) return 0;
    const float direction = slope->kind == GOLF_MOUND ? 1.0f : -1.0f;
    *pull_x = direction * out_x / out * slope->strength;
    *pull_y = direction * out_y / out * slope->strength;
    return 1;
  }
  return 0;
}

static void track_stillness(struct golf_game *game) {
  const float moved = hypotf(game->ball_x - game->still_x, game->ball_y - game->still_y);
  if (moved < STILL_DISTANCE) {
    game->still_ms += GOLF_FRAME_MS;
    return;
  }
  game->still_x = game->ball_x;
  game->still_y = game->ball_y;
  game->still_ms = 0;
}

static int degrees_to(struct golf_spot from, struct golf_spot to) {
  const float angle = atan2f(to.y - from.y, to.x - from.x);
  return ((int)lroundf(angle * RADIANS_TO_DEGREES) % 360 + 360) % 360;
}

static int way_round(const struct golf_hole *hole, struct golf_spot from) {
  int found = turn_towards(hole, from, hole->cup);
  for (int i = golf_aim_count(hole) - 1; found < 0 && i >= 0; i--) {
    found = turn_towards(hole, from, hole->aims[i]);
  }
  return found < 0 ? degrees_to(from, hole->cup) : found;
}

static int turn_towards(const struct golf_hole *hole, struct golf_spot from, struct golf_spot to) {
  int best = -1;
  float shortest = INFINITY;
  for (int degrees = 0; degrees < 360; degrees += WAY_ROUND_DEGREES) {
    const float across = cosf((float)degrees * DEGREES_TO_RADIANS);
    const float down = sinf((float)degrees * DEGREES_TO_RADIANS);
    struct golf_spot last = from;
    for (float reach = WAY_ROUND_STEP; reach < shortest; reach += WAY_ROUND_STEP) {
      const struct golf_spot corner = {from.x + across * reach, from.y + down * reach};
      if (!golf_clear_line(hole, last, corner)) break;
      last = corner;
      const float whole = reach + hypotf(to.x - corner.x, to.y - corner.y);
      if (whole >= shortest || !golf_clear_line(hole, corner, to)) continue;
      shortest = whole;
      best = degrees;
    }
  }
  return best;
}

static int nearest_aim(const struct golf_hole *hole, struct golf_spot from) {
  int nearest = 0;
  float least = INFINITY;
  for (int i = 0; i < golf_aim_count(hole); i++) {
    const float away = hypotf(hole->aims[i].x - from.x, hole->aims[i].y - from.y);
    if (away >= least) continue;
    least = away;
    nearest = i;
  }
  return nearest;
}

static int touch_fixed_solids(struct golf_game *probe) {
  const struct golf_hole *hole = probe->course;
  struct solids solids = {.count = 0};
  for (int i = 0; i < golf_wall_count(hole); i++) solids.walls[solids.count++] = hole->walls[i];
  for (int i = 0; i < golf_bumper_count(hole); i++) {
    solids.walls[solids.count++] = round_solid(hole->bumpers[i], GOLF_BUMPER_RADIUS);
  }
  for (int i = 0; i < golf_post_count(hole); i++) {
    solids.walls[solids.count++] = round_solid(hole->posts[i], GOLF_POST_RADIUS);
  }
  int touched = 0;
  float normal_x = 0;
  float normal_y = 0;
  for (int i = 0; i < solids.count; i++) {
    if (!push_out(probe, &solids.walls[i], &normal_x, &normal_y)) continue;
    touched += bounce(probe, normal_x, normal_y, 1.0f, 1.0f) > 0;
  }
  return touched;
}

static int near_fixed_solid(const struct golf_hole *hole, float x, float y) {
  struct golf_game probe = {.ball_x = x, .ball_y = y};
  float normal_x = 0;
  float normal_y = 0;
  for (int i = 0; i < golf_wall_count(hole); i++) {
    if (push_out(&probe, &hole->walls[i], &normal_x, &normal_y)) return 1;
  }
  for (int i = 0; i < golf_bumper_count(hole); i++) {
    const struct golf_wall bumper = round_solid(hole->bumpers[i], GOLF_BUMPER_RADIUS);
    if (push_out(&probe, &bumper, &normal_x, &normal_y)) return 1;
  }
  for (int i = 0; i < golf_post_count(hole); i++) {
    const struct golf_wall post = round_solid(hole->posts[i], GOLF_POST_RADIUS);
    if (push_out(&probe, &post, &normal_x, &normal_y)) return 1;
  }
  return 0;
}

static int in_zone(const struct golf_zone *zone, float x, float y) {
  return x >= zone->x && x <= zone->x + zone->width && y >= zone->y && y <= zone->y + zone->height;
}

static int in_sand(const struct golf_game *game) {
  const struct golf_hole *hole = game->course;
  for (int i = 0; i < golf_sand_count(hole); i++) {
    if (in_zone(&hole->sand[i], game->ball_x, game->ball_y)) return 1;
  }
  return 0;
}

static float clampf(float value, float low, float high) {
  return value < low ? low : value > high ? high : value;
}

static const struct golf_hole *centred_holes(void) {
  pthread_once(&holes_centred, centre_holes);
  return shifted_holes[level_now()];
}

static void centre_holes(void) {
  static const struct golf_hole *const changes[] = {[GAME_DIFFICULTY_NORMAL] = normal_changes,
    [GAME_DIFFICULTY_HARD] = hard_changes};
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    memcpy(shifted_holes[level], designed_holes, sizeof designed_holes);
    for (int i = 0; i < GOLF_HOLES; i++) {
      if (changes[level]) change_hole(&shifted_holes[level][i], &changes[level][i]);
      centre_hole(&shifted_holes[level][i]);
    }
  }
}

#define CHANGE_LIST(list, given) \
  if ((given) > 0) memcpy(hole->list, change->list, sizeof hole->list)

static void change_hole(struct golf_hole *hole, const struct golf_hole *change) {
  if (change->par) hole->par = change->par;
  if (change->tee.x > 0) hole->tee = change->tee;
  if (change->cup.x > 0) hole->cup = change->cup;
  if (golf_has_windmill(change)) hole->windmill = change->windmill;
  CHANGE_LIST(walls, golf_wall_count(change));
  CHANGE_LIST(bumpers, golf_bumper_count(change));
  CHANGE_LIST(posts, golf_post_count(change));
  CHANGE_LIST(blockers, golf_blocker_count(change));
  CHANGE_LIST(sand, golf_sand_count(change));
  CHANGE_LIST(water, golf_water_count(change));
  CHANGE_LIST(slopes, golf_slope_count(change));
  CHANGE_LIST(aims, golf_aim_count(change));
}

static void centre_hole(struct golf_hole *hole) {
  const struct bounds bounds = course_bounds(hole);
  const float across = (GOLF_WIDTH - bounds.left - bounds.right) / 2;
  const float down = (GOLF_HEIGHT - bounds.top - bounds.bottom) / 2;
  shift_hole(hole, across, down);
}

static struct bounds course_bounds(const struct golf_hole *hole) {
  struct bounds bounds = {INFINITY, INFINITY, -INFINITY, -INFINITY};
  for (int i = 0; i < golf_piece_count(hole); i++) take_in_lane(&bounds, &hole->pieces[i]);
  for (int i = 0; i < golf_wall_count(hole); i++) take_in_wall(&bounds, &hole->walls[i]);
  for (int i = 0; i < golf_blocker_count(hole); i++) {
    const struct golf_blocker *blocker = &hole->blockers[i];
    take_in_wall(&bounds, &blocker->wall);
    struct golf_wall moved = blocker->wall;
    shift_wall(&moved, blocker->travel_x, blocker->travel_y);
    take_in_wall(&bounds, &moved);
  }
  for (int i = 0; i < golf_bumper_count(hole); i++) {
    take_in(&bounds, hole->bumpers[i].x, hole->bumpers[i].y, GOLF_BUMPER_RADIUS);
  }
  for (int i = 0; i < golf_post_count(hole); i++) {
    take_in(&bounds, hole->posts[i].x, hole->posts[i].y, GOLF_POST_RADIUS);
  }
  if (golf_has_windmill(hole)) {
    take_in(&bounds, hole->windmill.pivot.x, hole->windmill.pivot.y,
      hole->windmill.arm + GOLF_WINDMILL_RADIUS);
  }
  for (int i = 0; i < golf_sand_count(hole); i++) take_in_zone(&bounds, &hole->sand[i]);
  for (int i = 0; i < golf_water_count(hole); i++) take_in_zone(&bounds, &hole->water[i]);
  for (int i = 0; i < golf_slope_count(hole); i++) {
    const struct golf_slope *slope = &hole->slopes[i];
    if (slope->kind == GOLF_RAMP) take_in_zone(&bounds, &slope->area);
    else take_in(&bounds, slope->centre.x, slope->centre.y, slope->radius);
  }
  for (int i = 0; i < golf_tunnel_count(hole); i++) {
    take_in(&bounds, hole->tunnels[i].mouth.x, hole->tunnels[i].mouth.y, GOLF_MOUTH_RADIUS);
    take_in(&bounds, hole->tunnels[i].exit.x, hole->tunnels[i].exit.y, GOLF_MOUTH_RADIUS);
  }
  if (golf_has_coin(hole)) take_in(&bounds, hole->coin.x, hole->coin.y, GOLF_COIN_RADIUS);
  take_in(&bounds, hole->tee.x, hole->tee.y, GOLF_TEE_SIZE / 2);
  take_in(&bounds, hole->cup.x, hole->cup.y, GOLF_CUP_RADIUS);
  take_in(&bounds, hole->cup.x - POLE_HALF_WIDTH, hole->cup.y - GOLF_POLE_HEIGHT, 0);
  take_in(&bounds, hole->cup.x + POLE_HALF_WIDTH + GOLF_FLAG_WIDTH, hole->cup.y, 0);
  return bounds;
}

static void take_in_lane(struct bounds *bounds, const struct golf_piece *piece) {
  const float reach = piece->half_width + GOLF_LANE_REACH;
  if (piece->kind == GOLF_ARC) take_in_arc(bounds, piece, reach);
  else take_in_strip(bounds, piece, reach);
}

static void take_in_strip(struct bounds *bounds, const struct golf_piece *piece, float reach) {
  const int square = piece->corner < piece->half_width;
  const float length = hypotf(piece->x2 - piece->x1, piece->y2 - piece->y1);
  const int slanted = piece->x1 != piece->x2 && piece->y1 != piece->y2;
  if (!square || !slanted || length <= 0) {
    take_in(bounds, piece->x1, piece->y1, reach);
    take_in(bounds, piece->x2, piece->y2, reach);
    return;
  }
  const float along_x = (piece->x2 - piece->x1) / length * reach;
  const float along_y = (piece->y2 - piece->y1) / length * reach;
  const float ends[2][2] = {{piece->x1 - along_x, piece->y1 - along_y},
    {piece->x2 + along_x, piece->y2 + along_y}};
  for (int i = 0; i < 2; i++) {
    take_in(bounds, ends[i][0] - along_y, ends[i][1] + along_x, 0);
    take_in(bounds, ends[i][0] + along_y, ends[i][1] - along_x, 0);
  }
}

static void take_in_arc(struct bounds *bounds, const struct golf_piece *piece, float reach) {
  const float sweep = fabsf(piece->sweep_degrees);
  const float start = piece->sweep_degrees < 0 ? piece->start_degrees + piece->sweep_degrees
    : piece->start_degrees;
  const int round = piece->corner >= piece->half_width;
  for (float degrees = 0; degrees <= sweep; degrees += ARC_SAMPLE_DEGREES) {
    const float angle = (start + degrees) * DEGREES_TO_RADIANS;
    const float across = cosf(angle);
    const float down = sinf(angle);
    take_in(bounds, piece->x1 + across * (piece->radius + reach),
      piece->y1 + down * (piece->radius + reach), 0);
    take_in(bounds, piece->x1 + across * (piece->radius - reach),
      piece->y1 + down * (piece->radius - reach), 0);
    if (!round || (degrees > 0 && degrees + ARC_SAMPLE_DEGREES <= sweep)) continue;
    take_in(bounds, piece->x1 + across * piece->radius, piece->y1 + down * piece->radius, reach);
  }
}

static void take_in_wall(struct bounds *bounds, const struct golf_wall *wall) {
  take_in(bounds, wall->x1, wall->y1, wall->radius);
  take_in(bounds, wall->x2, wall->y2, wall->radius);
}

static void take_in_zone(struct bounds *bounds, const struct golf_zone *zone) {
  take_in(bounds, zone->x, zone->y, 0);
  take_in(bounds, zone->x + zone->width, zone->y + zone->height, 0);
}

static void take_in(struct bounds *bounds, float x, float y, float reach) {
  bounds->left = fminf(bounds->left, x - reach);
  bounds->top = fminf(bounds->top, y - reach);
  bounds->right = fmaxf(bounds->right, x + reach);
  bounds->bottom = fmaxf(bounds->bottom, y + reach);
}

static void shift_hole(struct golf_hole *hole, float across, float down) {
  shift_spot(&hole->tee, across, down);
  shift_spot(&hole->cup, across, down);
  for (int i = 0; i < golf_piece_count(hole); i++) {
    struct golf_piece *piece = &hole->pieces[i];
    piece->x1 += across;
    piece->y1 += down;
    piece->x2 += across;
    piece->y2 += down;
  }
  for (int i = 0; i < golf_wall_count(hole); i++) shift_wall(&hole->walls[i], across, down);
  for (int i = 0; i < golf_blocker_count(hole); i++) {
    shift_wall(&hole->blockers[i].wall, across, down);
  }
  for (int i = golf_bumper_count(hole) - 1; i >= 0; i--) {
    shift_spot(&hole->bumpers[i], across, down);
  }
  for (int i = golf_post_count(hole) - 1; i >= 0; i--) shift_spot(&hole->posts[i], across, down);
  if (golf_has_windmill(hole)) shift_spot(&hole->windmill.pivot, across, down);
  for (int i = 0; i < golf_sand_count(hole); i++) shift_zone(&hole->sand[i], across, down);
  for (int i = 0; i < golf_water_count(hole); i++) shift_zone(&hole->water[i], across, down);
  for (int i = 0; i < golf_slope_count(hole); i++) {
    shift_zone(&hole->slopes[i].area, across, down);
    shift_spot(&hole->slopes[i].centre, across, down);
  }
  for (int i = 0; i < golf_tunnel_count(hole); i++) {
    shift_spot(&hole->tunnels[i].mouth, across, down);
    shift_spot(&hole->tunnels[i].exit, across, down);
  }
  for (int i = golf_aim_count(hole) - 1; i >= 0; i--) shift_spot(&hole->aims[i], across, down);
  if (golf_has_coin(hole)) shift_spot(&hole->coin, across, down);
}

static void shift_spot(struct golf_spot *spot, float across, float down) {
  spot->x += across;
  spot->y += down;
}

static void shift_wall(struct golf_wall *wall, float across, float down) {
  wall->x1 += across;
  wall->y1 += down;
  wall->x2 += across;
  wall->y2 += down;
}

static void shift_zone(struct golf_zone *zone, float across, float down) {
  zone->x += across;
  zone->y += down;
}
