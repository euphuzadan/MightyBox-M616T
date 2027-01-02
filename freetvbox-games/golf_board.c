#include "golf_board.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "board_text.h"
#include "golf_effects.h"
#include "jpeg_decode.h"
#include "sprite_sheet.h"
#include "ui_golf_look.h"

#define UI_BOARD_WIDTH 900.0f
#define ART_BOARD_WIDTH 1350.0f
#define BG 0x0b1117U
#define SURFACE_1 0x141c24U
#define SURFACE_2 0x1c2630U
#define SURFACE_3 0x26323eU
#define TEXT_1 0xf2f5f7U
#define TEXT_2 0xa9b4beU
#define TEXT_3 0x8d9aa7U
#define TEXT_4 0x6a7682U
#define PRIMARY 0x5ce1c6U
#define RECORD 0xff5a5fU
#define BRAND_BLUE 0x3ba4ffU
#define BRAND_ORANGE 0xf28c28U
#define BRAND_YELLOW 0xf5c542U
#define CHROME_BLUE 0x4cb8f0U
#define SECTION_FONT_PX 24
#define META_FONT_PX 18
#define TITLE_LETTER_SPACE_PX 2
#define CARD_BORDER_PX 2
#define GOLF_CARD_VOICE_WAIT_MS 2600
#define HOLE_CARD_PAD_X_PX 28
#define HOLE_CARD_PAD_Y_PX 12
#define STAR_ROW_GAP_PX 6
#define SCORE_CARD_RADIUS_PX 12
#define SCORE_TITLE_Y_PX 22
#define RULE_INSET_PX 12
#define RULE_REACH_PX 36
#define RULE_PX 1
#define HINT_PART_GAP_PX 8
#define HINT_CHIP_HEIGHT_PX 24
#define HINT_CHIP_RADIUS_PX 6
#define HINT_CHIP_PAD_PX 8
#define HINT_BOTTOM_PX 24
#define CHIP_RADIUS_PX 6
#define TEE_RADIUS_PX 8
#define POLE_RADIUS_PX 1
#define HALO_BORDER_PX 3
#define HILL_BORDER_PX 2
#define OK_HINT_DELAY_MS 1000
#define OK_HINT_FADE_MS 250
#define BALL_SPRING_MS 400
#define SPRING_DAMPING 3.5f
#define SPRING_TURNS 1.25f
#define FULL_TURN 6.2831853f
#define POLE_WIDTH 4.0f
#define POLE_SHIFT 2.0f
#define HILL_INNER 0.55f
#define CHEVRON_REACH 5.0f
#define EXIT_REACH 6.0f
#define AIM_FADE_STEP 0.11f
#define HAZARD_RADIUS_PX 8.0f
#define HAZARD_SHADE_PX 5.0f
#define HAZARD_RIM_PX 1.5f
#define HAZARD_SHADE 0.4f
#define HAZARD_RIM_SHADE 0.62f
#define FELT_NEAR 14
#define LANE_INSIDE 128
#define WATER_LEAST 2
#define CUP_HOLE_SHARE 0.64f
#define CUP_LIP 0.1f
#define FLAG_LIFT_MS 320
#define FLAG_LIFT_UP 26.0f
#define FLAG_LIFT_ACROSS 10.0f
#define FLAG_LIFT_GROW 0.15f
#define BALL_DROP_MS 240
#define BALL_SETTLE_MS 140
#define BALL_SETTLE_BOB 0.03f
#define BALL_IN_CUP 0.6f
#define DROP_STEPS 3
#define SLOPE_FELT_COVER 160
#define SLOPE_FELT 0.7f
#define RAIL_AMBER 0xb37812U
#define RAIL_SHINE 0xffe59aU
#define RAIL_SHINE_SHARE 0.3f
#define RAIL_RIVET_SHARE 0.3f
#define FLAG_POLE_X 0.227f
#define FLAG_BASE_Y 0.968f
#define FLAG_FOOT_Y 0.857f
#define STANDING_LIMIT (GOLF_POSTS + 1 + GAME_PLAYERS_MOST)
#define EXIT_STEP_DEGREES 45
#define RAMP_CELL_DEGREES 180
#define TEXT_LIMIT 64
#define CELL_NAME_LIMIT 24

enum card_kind { CARD_NONE, CARD_SHOWN };
enum standing_kind {
  STANDING_FLAG, STANDING_POST, STANDING_WAITING_BALL, STANDING_BALL, STANDING_HOLED_BALL
};

struct standing {
  enum standing_kind kind;
  int post;
  float foot;
};

struct standings {
  struct standing things[STANDING_LIMIT];
  int count;
};

struct circle {
  float x;
  float y;
  float radius;
};

struct golf_art {
  int ready;
  struct sprite_image carpet;
  struct sprite_image tiles[GOLF_TILES];
  struct sprite_sheet sheet;
  struct sprite_sheet marks;
  struct sprite_sheet titles;
  struct sprite_image cup_front;
};

struct course {
  int hole;
  struct sprite_image image;
  uint8_t *lane;
  uint8_t *zones;
  uint32_t composite_us;
};

struct marks {
  int hole_age_ms;
  int clock_ms;
  int aim_visible;
  float shown_aim;
  struct golf_spot aim_from;
  struct golf_spot aim_dots[GOLF_AIM_DOTS];
  int aim_count;
  int burst_ms;
  int drop_ms;
};

struct hole_card {
  int shown;
  int wait_ms;
  int x;
  int y;
  struct sprite_image image;
};

struct progress {
  int shown;
  int age_ms;
  struct sprite_image still;
  struct sprite_image hint_key;
  struct sprite_image hint_text;
};

static const char *const title_cells[] = {"hole-in-one", "eagle", "birdie", "par", "bogey"};
static const char *const title_words[] = {"HOLE IN ONE", "EAGLE", "BIRDIE", "PAR", "BOGEY"};
static const char *const needed_cells[] = {"tee", "ball", "cup", "flag", "coin", "bumper", "post",
  "mouth", "windmill-hub", "windmill-sail", "ramp", "confetti"};
static const uint32_t burst_colours[] = {BRAND_BLUE, BRAND_ORANGE, BRAND_YELLOW};

static struct golf_match match = {.players = 1};
static struct golf_game *game = &match.games[0];
static struct golf_turn turn;
static struct golf_art art;
static struct course course = {-1, {0}, NULL, NULL, 0};
static struct marks marks;
static struct hole_card card;
static int announcer_on;
static struct progress progress;
static int board_px;
static int board_tall;

static int load_art(const struct golf_art_files *files);
static int load_field(struct sprite_image *image, const uint8_t *bytes, size_t size, float scale);
static int load_sheet(struct sprite_sheet *sheet, const uint8_t *bytes, size_t size,
  const char *cells, float scale);
static int art_complete(void);
static void free_art(void);
static void free_files(struct golf_art_files *files);
static void forget_hole_marks(void);
static unsigned note_event(enum golf_event event);
static void follow_turn(void);
static void show_next_player(void);
static void build_course(void);
static void draw_tubes(const struct sprite_frame *frame, const struct golf_hole *hole);
static void draw_tube(const struct sprite_frame *frame, const struct golf_tunnel *tunnel);
static void draw_lane(const struct sprite_frame *frame, const struct golf_hole *hole);
static void lane_pass(const struct sprite_frame *frame, const struct golf_hole *hole,
  uint32_t colour, int grow);
static void draw_piece(const struct sprite_frame *frame, const struct golf_piece *piece,
  uint32_t colour, int grow);
static void draw_strip(const struct sprite_frame *frame, const struct golf_piece *piece,
  uint32_t colour, int grow);
static void draw_lane_arc(const struct sprite_frame *frame, const struct golf_piece *piece,
  uint32_t colour, int width);
static int mark_lane(const struct golf_hole *hole);
static void mark_zones(const struct golf_hole *hole);
static void mark_zone(const struct golf_zone *zone, int sand);
static float zone_cover(const struct golf_zone *zone, int x, int y, float *inside);
static void start_effects(const struct golf_hole *hole);
static const struct sprite_image *rail_cell(const struct golf_wall *wall);
static void draw_plain_rail(const struct sprite_frame *frame, const struct golf_wall *wall);
static void paint_rails(const struct sprite_frame *frame, const struct golf_hole *hole);
static void draw_zones(const struct sprite_frame *frame, const struct golf_hole *hole);
static void draw_slope(const struct sprite_frame *frame, const struct golf_slope *slope);
static void draw_ramp(const struct sprite_frame *frame, const struct golf_slope *slope);
static void draw_chevron(const struct sprite_frame *frame, float tip_x, float tip_y, float angle,
  int opacity);
static void draw_tee(const struct sprite_frame *frame, const struct golf_hole *hole);
static void draw_tunnels(const struct sprite_frame *frame, const struct golf_hole *hole);
static void draw_solids(const struct sprite_frame *frame, const struct golf_hole *hole);
static void draw_paths(const struct sprite_frame *frame, const struct golf_hole *hole);
static struct golf_wall blocker_sweep(const struct golf_blocker *blocker);
static void draw_cup(const struct sprite_frame *frame, const struct golf_hole *hole);
static void drop_ball(void);
static int make_cup_front(void);
static uint32_t straight_pixel(uint32_t premultiplied);
static void draw_cup_front(const struct sprite_frame *frame);
static void draw_flag_now(const struct sprite_frame *frame);
static void add_fixed_standings(struct standings *standings);
static void add_balls(struct standings *standings);
static void add_standing(struct standings *standings, struct standing thing);
static void draw_standings(const struct sprite_frame *frame, const struct standings *standings);
static float flag_foot(void);
static float ball_foot(const struct golf_game *ball);
static void draw_holed_ball(const struct sprite_frame *frame);
static void draw_painted_post(const struct sprite_frame *frame, struct golf_spot post);
static void draw_painted_flag(const struct sprite_frame *frame, float x, float y, float scale,
  int opacity);
static void draw_plain_flag(const struct sprite_frame *frame, float x, float y, float scale,
  int opacity);
static void draw_dropped_ball(const struct sprite_frame *frame);
static void draw_plain_cup(const struct sprite_frame *frame, const struct golf_hole *hole);
static void paint_course(const struct sprite_frame *frame, const struct golf_hole *hole);
static void paint_felt(const struct sprite_frame *frame);
static int near_lane(uint32_t pixel);
static void paint_hazards(const struct sprite_frame *frame, const struct golf_hole *hole);
static void paint_zone(const struct sprite_frame *frame, const struct golf_zone *zone,
  const struct sprite_image *tile);
static uint32_t shade_pixel(uint32_t pixel, float share);
static void paint_objects(const struct sprite_frame *frame, const struct golf_hole *hole);
static void paint_slopes(const struct sprite_frame *frame, const struct golf_hole *hole);
static void paint_exit(const struct sprite_frame *frame, const struct golf_tunnel *tunnel);
static const struct sprite_image *slope_cell(const struct golf_slope *slope);
static void felt_over(const struct sprite_frame *frame, const struct sprite_image *image, int left,
  int top);
static uint32_t add_grain(uint32_t pixel, uint32_t felt, uint32_t mean);
static uint32_t mean_colour(const struct sprite_image *image);
static void advance_marks(int elapsed_ms);
static void advance_aim(void);
static void draw_marks(const struct sprite_frame *frame);
static void draw_movers(const struct sprite_frame *frame);
static void draw_blocker(const struct sprite_frame *frame, const struct golf_blocker *blocker);
static void draw_windmill(const struct sprite_frame *frame);
static void draw_sails(const struct sprite_frame *frame, const struct golf_windmill *windmill,
  float degrees);
static void draw_coin(const struct sprite_frame *frame);
static void draw_aim(const struct sprite_frame *frame);
static int ball_inside_tunnel(void);
static void draw_tunnel_dot(const struct sprite_frame *frame);
static void draw_burst(const struct sprite_frame *frame);
static void draw_painted_confetti(const struct sprite_frame *frame, float flight, float fall,
  int opacity);
static void draw_ball(const struct sprite_frame *frame);
static void draw_waiting_ball(const struct sprite_frame *frame);
static void build_hole_card(void);
static int par_now(void);
static void hold_card_for_voice(void);
static int card_visible(void);
static void name_hole(char *title, char *detail);
static void describe_par(int difference, char *text);
static int hole_title(void);
static int make_title(struct sprite_image *image, int title, const char *text);
static int make_painted_title(struct sprite_image *image, int title);
static void draw_card_stars(const struct sprite_frame *frame, int left, int top, int stars);
static void draw_star(const struct sprite_frame *frame, float x, float y, float radius,
  uint32_t colour);
static void draw_progress(const struct sprite_frame *frame, int elapsed_ms);
static void freeze_progress(const struct sprite_frame *frame);
static void draw_match_card(const struct sprite_frame *frame);
static int match_table_top(int rows);
static void draw_match_row(const struct sprite_frame *frame, int left, int middle,
  struct golf_match_row row);
static void draw_match_label(const struct sprite_frame *frame, int left, int middle,
  struct golf_match_row row);
static int score_card_height(void);
static void draw_score_card(const struct sprite_frame *frame);
static void draw_nine(const struct sprite_frame *frame, int left, int top_of_card, int first,
  int top);
static void draw_score_stars(const struct sprite_frame *frame, int left, int top, int first,
  int middle);
static void draw_strokes(const struct sprite_frame *frame, int left, int top, int strokes, int par,
  int x, int middle);
static void draw_cell(const struct sprite_frame *frame, int left, int top, const char *text,
  enum board_font face, uint32_t colour, int x, int middle);
static int draw_text_at(const struct sprite_frame *frame, const char *text, enum board_font face,
  uint32_t colour, int x, int y);
static int text_width(const char *text, enum board_font face);
static int font_px(enum board_font face);
static int ink_middle(enum board_font face);
static int ink_shift(enum board_font face, char digit);
static int line_height(enum board_font face);
static int row_middle(int top, int row);
static int round_stars(void);
static void draw_ok_hint(const struct sprite_frame *frame);
static int hint_opacity(void);
static void draw_wall(const struct sprite_frame *frame, const struct golf_wall *wall,
  uint32_t colour, int opacity, int width, int round);
static void draw_disc(const struct sprite_frame *frame, struct circle circle, uint32_t colour,
  int opacity);
static void draw_ring(const struct sprite_frame *frame, struct circle circle, float border,
  uint32_t colour, int opacity);
static void draw_chip(const struct sprite_frame *frame, float x, float y, float width,
  float height, float radius, uint32_t colour, int opacity);
static void draw_cell_at(const struct sprite_frame *frame, const char *name, float x, float y,
  float scale, int opacity);
static const struct sprite_image *cell(const char *name);
static struct circle circle_at(float x, float y, float radius);
static struct sprite_frame frame_of(struct sprite_image *image);
static int field_px(float units);
static float field_at(float units);
static int ui_px(float design_px);
static float art_scale(void);
static float progress_of(int elapsed_ms, int duration_ms);
static float ease_out(float t);
static float ease_spring(float t);
static int count_down(int *timer, int elapsed_ms);
static int opacity_of(float share);
static uint64_t now_us(void);

int golf_board_start(int width, int height, struct golf_art_files *files) {
  golf_board_stop();
  if (width <= 0 || height <= 0) return 1;
  board_px = width;
  board_tall = height;
  if (sprite_image_make(&course.image, width, height)) return 1;
  course.lane = malloc((size_t)width * (size_t)height);
  course.zones = malloc((size_t)width * (size_t)height);
  if (!course.lane || !course.zones) return 1;
  art.ready = files && !load_art(files);
  if (!art.ready) free_art();
  if (files) free_files(files);
  return 0;
}

void golf_board_restart(void) {
  golf_board_end_turn();
  const struct game_players players = game_players();
  golf_match_start(&match, &players);
  follow_turn();
  course.hole = -1;
  forget_hole_marks();
}

void golf_board_start_hole(int hole) {
  golf_match_start_hole(&match, hole);
  follow_turn();
  course.hole = -1;
  forget_hole_marks();
}

void golf_board_press_turn(float step) {
  if (golf_match_takes_aim(&match)) golf_turn_press(&turn, game, step);
}

void golf_board_hold_turn(float step) {
  if (golf_match_takes_aim(&match)) golf_turn_hold(&turn, step);
}

void golf_board_release_turn(float step) {
  golf_turn_release(&turn, step);
}

void golf_board_end_turn(void) {
  golf_turn_end(&turn);
}

unsigned golf_board_press(void) {
  if (game->phase == GOLF_PROGRESS) return note_event(golf_match_continue(&match));
  if (golf_match_hit(&match) != GOLF_HIT) return 0;
  golf_board_end_turn();
  marks.shown_aim = -1;
  golf_effects_hit(game);
  return 1u << GOLF_HIT;
}

unsigned golf_board_advance(int elapsed_ms) {
  unsigned events = 0;
  if (card.wait_ms > 0) card.wait_ms -= elapsed_ms;
  golf_turn_advance(&turn, game, elapsed_ms);
  for (int left = elapsed_ms; left > 0; left -= GOLF_FRAME_MS) {
    const int step_ms = left < GOLF_FRAME_MS ? left : GOLF_FRAME_MS;
    events |= note_event(golf_match_advance(&match, step_ms));
  }
  return events;
}

void golf_board_announcer(int on) {
  announcer_on = on != 0;
}

static int par_now(void) {
  return golf_match_par(&match, match.turn, game->hole);
}

static void hold_card_for_voice(void) {
  const int strokes = game->strokes[game->hole];
  const int called = announcer_on && (strokes == 1 || par_now() >= strokes);
  card.wait_ms = called ? GOLF_CARD_VOICE_WAIT_MS : 0;
  game->done_ms += card.wait_ms;
}

void golf_board_voice_skipped(void) {
  if (card.wait_ms <= 0) return;
  game->done_ms -= card.wait_ms;
  card.wait_ms = 0;
}

static int card_visible(void) {
  return card.shown && card.wait_ms <= 0;
}

void golf_board_draw(const struct sprite_frame *frame, int elapsed_ms) {
  if (course.hole != game->hole) build_course();
  if (progress.shown) {
    draw_progress(frame, elapsed_ms);
    return;
  }
  advance_marks(elapsed_ms);
  draw_marks(frame);
}

const struct golf_game *golf_board_game(void) {
  return game;
}

const struct golf_match *golf_board_match(void) {
  return &match;
}

struct golf_game *golf_board_stage(void) {
  return game;
}

uint32_t golf_board_composite_us(void) {
  return course.composite_us;
}

int golf_board_has_art(void) {
  return art.ready;
}

void golf_board_stop(void) {
  golf_effects_stop();
  free_art();
  sprite_image_free(&course.image);
  free(course.lane);
  free(course.zones);
  course = (struct course){-1, {0}, NULL, NULL, 0};
  forget_hole_marks();
}

static int load_art(const struct golf_art_files *files) {
  const float scale = art_scale();
  int failed = load_field(&art.carpet, files->carpet, files->carpet_size, scale);
  for (int tile = 0; tile < GOLF_TILES && !failed; tile++) {
    failed = load_field(&art.tiles[tile], files->tiles[tile], files->tile_sizes[tile], scale);
  }
  failed = failed || load_sheet(&art.sheet, files->sprites, files->sprites_size, files->cells,
    scale);
  failed = failed || load_sheet(&art.marks, files->marks, files->marks_size, files->mark_cells,
    scale);
  failed = failed || load_sheet(&art.titles, files->titles, files->titles_size,
    files->title_cells, scale * GOLF_CARD_TITLE_PERCENT / 100.0f);
  return failed || !art_complete();
}

static int load_field(struct sprite_image *image, const uint8_t *bytes, size_t size, float scale) {
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (!bytes || !size || jpeg_decode(bytes, size, &pixels, &width, &height)) return 1;
  const int failed = sprite_field_fit(image, pixels, width, height, scale);
  free(pixels);
  return failed;
}

static int load_sheet(struct sprite_sheet *sheet, const uint8_t *bytes, size_t size,
  const char *cells, float scale) {
  static struct sprite_layout layout;
  if (!bytes || !size || !cells || sprite_layout_parse(cells, &layout)) return 1;
  uint32_t *atlas = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(bytes, size, &atlas, &width, &height)) return 1;
  const int failed = sprite_sheet_cut(sheet, atlas, width, height, &layout, scale);
  free(atlas);
  return failed;
}

static int art_complete(void) {
  for (size_t i = 0; i < sizeof needed_cells / sizeof needed_cells[0]; i++) {
    if (!sprite_sheet_find(&art.sheet, needed_cells[i])) return 0;
  }
  for (size_t i = 0; i < sizeof title_cells / sizeof title_cells[0]; i++) {
    if (!sprite_sheet_find(&art.titles, title_cells[i])) return 0;
  }
  return sprite_sheet_find(&art.marks, "golf-star") && sprite_sheet_find(&art.marks,
    "golf-star-used");
}

static void free_art(void) {
  sprite_image_free(&art.cup_front);
  sprite_image_free(&art.carpet);
  for (int tile = 0; tile < GOLF_TILES; tile++) sprite_image_free(&art.tiles[tile]);
  sprite_sheet_free(&art.sheet);
  sprite_sheet_free(&art.marks);
  sprite_sheet_free(&art.titles);
  memset(&art, 0, sizeof art);
}

static void free_files(struct golf_art_files *files) {
  free((void *)files->carpet);
  for (int tile = 0; tile < GOLF_TILES; tile++) free((void *)files->tiles[tile]);
  free((void *)files->sprites);
  free((void *)files->marks);
  free((void *)files->titles);
  *files = (struct golf_art_files){0};
}

static void forget_hole_marks(void) {
  sprite_image_free(&card.image);
  card = (struct hole_card){0};
  sprite_image_free(&progress.still);
  sprite_image_free(&progress.hint_key);
  sprite_image_free(&progress.hint_text);
  progress = (struct progress){0};
  marks.hole_age_ms = 0;
  marks.burst_ms = 0;
  marks.drop_ms = -1;
  marks.aim_visible = 1;
  marks.clock_ms = game->clock_ms;
  marks.shown_aim = -1;
}

static unsigned note_event(enum golf_event event) {
  if (event == GOLF_NOTHING) return 0;
  if (event == GOLF_SPLASH) golf_effects_splash(game);
  if (event == GOLF_HOLED) drop_ball();
  if (event == GOLF_HOLED || event == GOLF_CAPPED) build_hole_card();
  if (event == GOLF_HOLED) hold_card_for_voice();
  if (event == GOLF_PROGRESS_SHOWN) progress.shown = 1;
  if (event == GOLF_NEXT_HOLE) {
    follow_turn();
    forget_hole_marks();
  }
  if (event == GOLF_TURN_CHANGED) show_next_player();
  return 1u << event;
}

static void follow_turn(void) {
  game = golf_match_game(&match);
  golf_effects_use_ball(match.turn);
}

static void show_next_player(void) {
  golf_board_end_turn();
  follow_turn();
  sprite_image_free(&card.image);
  card = (struct hole_card){0};
  marks.burst_ms = 0;
  marks.drop_ms = -1;
  if (!game->strokes[game->hole]) marks.hole_age_ms = 0;
}

static void build_course(void) {
  const uint64_t started = now_us();
  course.hole = game->hole;
  const struct sprite_frame frame = frame_of(&course.image);
  const struct golf_hole *hole = game->course;
  sprite_fill(&frame, (struct sprite_rect){0, 0, board_px, board_tall}, SURFACE_1);
  if (art.ready) sprite_copy(&frame, &art.carpet, 0, 0);
  draw_tubes(&frame, hole);
  draw_lane(&frame, hole);
  draw_zones(&frame, hole);
  draw_tee(&frame, hole);
  draw_tunnels(&frame, hole);
  draw_solids(&frame, hole);
  const int laned = !mark_lane(hole);
  if (laned) mark_zones(hole);
  if (!art.ready || !laned) draw_paths(&frame, hole);
  if (art.ready && laned) paint_course(&frame, hole);
  draw_cup(&frame, hole);
  course.image.opaque = 1;
  start_effects(hole);
  course.composite_us = (uint32_t)(now_us() - started);
}

static void start_effects(const struct golf_hole *hole) {
  const struct golf_effects_view view = {board_px, board_tall, art.ready ? &art.sheet : NULL,
    course.zones, match.players};
  golf_effects_start(&view, hole);
  golf_effects_use_ball(match.turn);
}

static void draw_tubes(const struct sprite_frame *frame, const struct golf_hole *hole) {
  for (int i = 0; i < golf_tunnel_count(hole); i++) draw_tube(frame, &hole->tunnels[i]);
}

static void draw_tube(const struct sprite_frame *frame, const struct golf_tunnel *tunnel) {
  const float length = hypotf(tunnel->exit.x - tunnel->mouth.x, tunnel->exit.y - tunnel->mouth.y);
  const int dots = (int)(length / GOLF_TUBE_SPACING);
  const int size = field_px(2 * GOLF_TUBE_DOT);
  for (int i = 1; i < dots; i++) {
    const float t = (float)i / (float)dots;
    const int x = field_px(tunnel->mouth.x + (tunnel->exit.x - tunnel->mouth.x) * t);
    const int y = field_px(tunnel->mouth.y + (tunnel->exit.y - tunnel->mouth.y) * t);
    const struct circle dot = {(float)(x - size / 2) + (float)size / 2,
      (float)(y - size / 2) + (float)size / 2, (float)size / 2};
    draw_disc(frame, dot, TEXT_4, SPRITE_FULL_OPACITY);
  }
}

static void draw_lane(const struct sprite_frame *frame, const struct golf_hole *hole) {
  lane_pass(frame, hole, GOLF_OUTLINE_COLOUR, GOLF_EDGE_PX + GOLF_OUTLINE_PX);
  lane_pass(frame, hole, GOLF_LANE_EDGE_COLOUR, GOLF_EDGE_PX);
  lane_pass(frame, hole, GOLF_LANE_COLOUR, 0);
}

static void lane_pass(const struct sprite_frame *frame, const struct golf_hole *hole,
  uint32_t colour, int grow) {
  for (int i = 0; i < golf_piece_count(hole); i++) {
    draw_piece(frame, &hole->pieces[i], colour, grow);
  }
}

static void draw_piece(const struct sprite_frame *frame, const struct golf_piece *piece,
  uint32_t colour, int grow) {
  const int width = field_px(2 * piece->half_width) + 2 * grow;
  if (piece->kind == GOLF_ARC) {
    draw_lane_arc(frame, piece, colour, width);
    return;
  }
  if (piece->x1 == piece->x2 || piece->y1 == piece->y2) {
    draw_strip(frame, piece, colour, grow);
    return;
  }
  const int round = piece->corner >= piece->half_width;
  const float length = hypotf(piece->x2 - piece->x1, piece->y2 - piece->y1);
  const float reach = round ? 0 : piece->half_width + (float)grow / (float)field_px(1000) * 1000;
  const float along_x = (piece->x2 - piece->x1) / length * reach;
  const float along_y = (piece->y2 - piece->y1) / length * reach;
  const struct golf_wall centre = {piece->x1 - along_x, piece->y1 - along_y, piece->x2 + along_x,
    piece->y2 + along_y, piece->half_width, GOLF_BLOCK};
  draw_wall(frame, &centre, colour, SPRITE_FULL_OPACITY, width, round);
}

static void draw_strip(const struct sprite_frame *frame, const struct golf_piece *piece,
  uint32_t colour, int grow) {
  const float half = piece->half_width;
  const int left = field_px(fminf(piece->x1, piece->x2) - half) - grow;
  const int top = field_px(fminf(piece->y1, piece->y2) - half) - grow;
  const int right = field_px(fmaxf(piece->x1, piece->x2) + half) + grow;
  const int bottom = field_px(fmaxf(piece->y1, piece->y2) + half) + grow;
  const float box[4] = {(float)left, (float)top, (float)(right - left), (float)(bottom - top)};
  sprite_box(frame, box, (float)(field_px(piece->corner) + grow), colour, SPRITE_FULL_OPACITY);
}

static void draw_lane_arc(const struct sprite_frame *frame, const struct golf_piece *piece,
  uint32_t colour, int width) {
  const float sweep = fabsf(piece->sweep_degrees);
  const float start = piece->sweep_degrees < 0 ? piece->start_degrees + piece->sweep_degrees
    : piece->start_degrees;
  const float first = fmodf(fmodf(start, 360.0f) + 360.0f, 360.0f);
  const int outer = field_px(piece->radius) + (width + 1) / 2;
  const struct sprite_arc arc = {(float)field_px(piece->x1), (float)field_px(piece->y1),
    (float)outer, (float)width, first, sweep, piece->corner >= piece->half_width};
  sprite_arc_band(frame, &arc, colour, SPRITE_FULL_OPACITY);
}

static int mark_lane(const struct golf_hole *hole) {
  struct sprite_image mask;
  if (sprite_image_make(&mask, board_px, board_tall)) return 1;
  const struct sprite_frame frame = frame_of(&mask);
  const size_t count = (size_t)board_px * (size_t)board_tall;
  memset(mask.pixels, 0, count * sizeof mask.pixels[0]);
  lane_pass(&frame, hole, 0xffffffU, 0);
  for (size_t i = 0; i < count; i++) course.lane[i] = (uint8_t)(mask.pixels[i] & 0xffU);
  sprite_image_free(&mask);
  return 0;
}

static void mark_zones(const struct golf_hole *hole) {
  memset(course.zones, 0, (size_t)board_px * (size_t)board_tall);
  for (int i = 0; i < golf_water_count(hole); i++) mark_zone(&hole->water[i], 0);
  for (int i = 0; i < golf_sand_count(hole); i++) mark_zone(&hole->sand[i], 1);
}

static void mark_zone(const struct golf_zone *zone, int sand) {
  const int left = (int)floorf(field_at(zone->x));
  const int top = (int)floorf(field_at(zone->y));
  const int right = (int)ceilf(field_at(zone->x + zone->width));
  const int bottom = (int)ceilf(field_at(zone->y + zone->height));
  for (int y = top < 0 ? 0 : top; y < bottom && y < board_tall; y++) {
    for (int x = left < 0 ? 0 : left; x < right && x < board_px; x++) {
      const size_t at = (size_t)y * (size_t)board_px + (size_t)x;
      float inside = 0;
      const float cover = zone_cover(zone, x, y, &inside) * (float)course.lane[at] / 255;
      const int water = (int)lroundf(cover * 255);
      if (sand && cover >= 0.5f) course.zones[at] = GOLF_ZONE_SAND;
      if (!sand && water >= WATER_LEAST) course.zones[at] = (uint8_t)water;
    }
  }
}

static float zone_cover(const struct golf_zone *zone, int x, int y, float *inside) {
  const float scale = (float)board_px / UI_BOARD_WIDTH;
  const float left = field_at(zone->x);
  const float top = field_at(zone->y);
  const float width = field_at(zone->width);
  const float height = field_at(zone->height);
  const float radius = fminf(HAZARD_RADIUS_PX * scale, fminf(width / 2, height / 2));
  const float across = fabsf((float)x + 0.5f - (left + width / 2)) - (width / 2 - radius);
  const float down = fabsf((float)y + 0.5f - (top + height / 2)) - (height / 2 - radius);
  const float outside = hypotf(fmaxf(across, 0.0f), fmaxf(down, 0.0f));
  *inside = radius - (outside + fminf(fmaxf(across, down), 0.0f));
  return fminf(1.0f, fmaxf(0.0f, *inside + 0.5f));
}

static void draw_zones(const struct sprite_frame *frame, const struct golf_hole *hole) {
  for (int i = 0; i < golf_slope_count(hole); i++) {
    if (!slope_cell(&hole->slopes[i])) draw_slope(frame, &hole->slopes[i]);
  }
  if (art.ready) return;
  for (int i = 0; i < golf_water_count(hole); i++) {
    const struct golf_zone *water = &hole->water[i];
    draw_chip(frame, water->x, water->y, water->width, water->height,
      (float)field_px(GOLF_SAND_RADIUS), BRAND_BLUE, GOLF_WATER_OPA);
  }
  for (int i = 0; i < golf_sand_count(hole); i++) {
    const struct golf_zone *sand = &hole->sand[i];
    draw_chip(frame, sand->x, sand->y, sand->width, sand->height,
      (float)field_px(GOLF_SAND_RADIUS), GOLF_SAND_COLOUR, GOLF_SAND_OPA);
  }
}

static void draw_slope(const struct sprite_frame *frame, const struct golf_slope *slope) {
  if (slope->kind == GOLF_RAMP) {
    draw_ramp(frame, slope);
    return;
  }
  const float radii[] = {slope->radius, slope->radius * HILL_INNER};
  for (int i = 0; i < 2; i++) {
    draw_ring(frame, circle_at(slope->centre.x, slope->centre.y, radii[i]),
      (float)ui_px(HILL_BORDER_PX), TEXT_3, GOLF_HILL_OPA);
  }
}

static void draw_ramp(const struct sprite_frame *frame, const struct golf_slope *slope) {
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
      draw_chevron(frame, (float)field_px(x + cosf(angle) * CHEVRON_REACH),
        (float)field_px(y + sinf(angle) * CHEVRON_REACH), angle, GOLF_SLOPE_OPA);
    }
  }
}

static void draw_chevron(const struct sprite_frame *frame, float tip_x, float tip_y, float angle,
  int opacity) {
  const uint32_t colour = opacity >= SPRITE_FULL_OPACITY ? TEXT_2 : TEXT_3;
  const float arm = (float)field_px(GOLF_CHEVRON_ARM);
  for (int side = -1; side <= 1; side += 2) {
    const float back = angle + FULL_TURN / 2 + (float)side * FULL_TURN / 8;
    const float ends[4] = {tip_x, tip_y, tip_x + cosf(back) * arm, tip_y + sinf(back) * arm};
    sprite_segment(frame, ends, (float)GOLF_CHEVRON_PX, 1, colour, opacity);
  }
}

static void draw_tee(const struct sprite_frame *frame, const struct golf_hole *hole) {
  if (art.ready) return;
  draw_chip(frame, hole->tee.x - GOLF_TEE_SIZE / 2, hole->tee.y - GOLF_TEE_SIZE / 2,
    GOLF_TEE_SIZE, GOLF_TEE_SIZE, (float)ui_px(TEE_RADIUS_PX), SURFACE_3, SPRITE_FULL_OPACITY);
}

static void draw_tunnels(const struct sprite_frame *frame, const struct golf_hole *hole) {
  if (art.ready) return;
  const float border = (float)field_px(GOLF_MOUTH_RING);
  for (int i = 0; i < golf_tunnel_count(hole); i++) {
    const struct golf_tunnel *tunnel = &hole->tunnels[i];
    const struct circle mouth = circle_at(tunnel->mouth.x, tunnel->mouth.y, GOLF_MOUTH_RADIUS);
    draw_disc(frame, mouth, BG, SPRITE_FULL_OPACITY);
    draw_ring(frame, mouth, border, TEXT_2, SPRITE_FULL_OPACITY);
    const struct circle exit = circle_at(tunnel->exit.x, tunnel->exit.y, GOLF_MOUTH_RADIUS);
    draw_ring(frame, exit, border, TEXT_2, SPRITE_FULL_OPACITY);
    const float angle = (float)tunnel->exit_degrees * GOLF_DEGREE;
    const float reach = (float)field_px(EXIT_REACH);
    draw_chevron(frame, exit.x - 0.5f + cosf(angle) * reach, exit.y - 0.5f + sinf(angle) * reach,
      angle, SPRITE_FULL_OPACITY);
  }
}

static void draw_solids(const struct sprite_frame *frame, const struct golf_hole *hole) {
  for (int i = 0; i < golf_wall_count(hole); i++) {
    const struct golf_wall *wall = &hole->walls[i];
    if (wall->kind != GOLF_RAIL) {
      draw_wall(frame, wall, TEXT_3, SPRITE_FULL_OPACITY, field_px(2 * wall->radius), 1);
      continue;
    }
    if (!rail_cell(wall)) draw_plain_rail(frame, wall);
  }
  if (art.ready) return;
  for (int i = 0; i < golf_bumper_count(hole); i++) {
    draw_ring(frame, circle_at(hole->bumpers[i].x, hole->bumpers[i].y, GOLF_BUMPER_RADIUS),
      (float)field_px(GOLF_BUMPER_RING), BRAND_YELLOW, SPRITE_FULL_OPACITY);
  }
  for (int i = 0; i < golf_post_count(hole); i++) {
    draw_ring(frame, circle_at(hole->posts[i].x, hole->posts[i].y, GOLF_POST_RADIUS),
      (float)field_px(GOLF_POST_RING), BRAND_YELLOW, SPRITE_FULL_OPACITY);
  }
}

static const struct sprite_image *rail_cell(const struct golf_wall *wall) {
  if (!art.ready) return NULL;
  char name[CELL_NAME_LIMIT];
  snprintf(name, sizeof name, "rail-%d", (int)lroundf(hypotf(wall->x2 - wall->x1,
    wall->y2 - wall->y1)));
  return cell(name);
}

static void draw_plain_rail(const struct sprite_frame *frame, const struct golf_wall *wall) {
  const int width = field_px(2 * wall->radius);
  draw_wall(frame, wall, RAIL_AMBER, SPRITE_FULL_OPACITY, width, 1);
  draw_wall(frame, wall, BRAND_YELLOW, SPRITE_FULL_OPACITY, width - 2 * ui_px(1), 1);
  const float length = hypotf(wall->x2 - wall->x1, wall->y2 - wall->y1);
  const float lift = wall->radius * RAIL_SHINE_SHARE;
  const float normal_x = (wall->y2 - wall->y1) / length * lift;
  const float normal_y = -(wall->x2 - wall->x1) / length * lift;
  const float toward = normal_x + normal_y < 0 ? 1.0f : -1.0f;
  const struct golf_wall shine = {wall->x1 + normal_x * toward, wall->y1 + normal_y * toward,
    wall->x2 + normal_x * toward, wall->y2 + normal_y * toward, wall->radius, GOLF_RAIL};
  draw_wall(frame, &shine, RAIL_SHINE, SPRITE_FULL_OPACITY, ui_px(2), 1);
  const float rivet = wall->radius * RAIL_RIVET_SHARE;
  draw_disc(frame, circle_at(wall->x1, wall->y1, rivet), TEXT_3, SPRITE_FULL_OPACITY);
  draw_disc(frame, circle_at(wall->x2, wall->y2, rivet), TEXT_3, SPRITE_FULL_OPACITY);
}

static void paint_rails(const struct sprite_frame *frame, const struct golf_hole *hole) {
  for (int i = 0; i < golf_wall_count(hole); i++) {
    const struct golf_wall *wall = &hole->walls[i];
    const struct sprite_image *rail = wall->kind == GOLF_RAIL ? rail_cell(wall) : NULL;
    if (!rail) continue;
    const struct sprite_turn turn = {field_at((wall->x1 + wall->x2) / 2),
      field_at((wall->y1 + wall->y2) / 2), 1,
      atan2f(wall->y2 - wall->y1, wall->x2 - wall->x1) / GOLF_DEGREE};
    sprite_draw_turned(frame, rail, turn, SPRITE_FULL_OPACITY);
  }
}

static void draw_paths(const struct sprite_frame *frame, const struct golf_hole *hole) {
  for (int i = 0; i < golf_blocker_count(hole); i++) {
    const struct golf_wall sweep = blocker_sweep(&hole->blockers[i]);
    draw_wall(frame, &sweep, BRAND_ORANGE, GOLF_PATH_OPA, field_px(2 * sweep.radius), 1);
  }
  if (!golf_has_windmill(hole)) return;
  const struct golf_windmill *windmill = &hole->windmill;
  draw_ring(frame, circle_at(windmill->pivot.x, windmill->pivot.y,
    windmill->arm + GOLF_WINDMILL_RADIUS), (float)field_px(2 * GOLF_WINDMILL_RADIUS),
    BRAND_ORANGE, GOLF_PATH_OPA);
}

static struct golf_wall blocker_sweep(const struct golf_blocker *blocker) {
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
      sweep = (struct golf_wall){ends[i].x, ends[i].y, ends[j].x, ends[j].y, start.radius,
        start.kind};
    }
  }
  return sweep;
}

static void draw_cup(const struct sprite_frame *frame, const struct golf_hole *hole) {
  if (!art.ready) {
    draw_plain_cup(frame, hole);
    return;
  }
  const float scale = golf_cup_radius(game->hole) / GOLF_CUP_RADIUS;
  draw_cell_at(frame, "cup", field_at(hole->cup.x), field_at(hole->cup.y), scale,
    SPRITE_FULL_OPACITY);
  if (!art.cup_front.pixels) make_cup_front();
}

static int make_cup_front(void) {
  const struct sprite_image *cup = cell("cup");
  if (sprite_image_make(&art.cup_front, cup->width, cup->height)) return 1;
  const float half = (float)cup->width / 2;
  for (int y = 0; y < cup->height; y++) {
    for (int x = 0; x < cup->width; x++) {
      const float across = (float)x + 0.5f - half;
      const float down = (float)y + 0.5f - (float)cup->height / 2;
      const int front = hypotf(across, down) >= half * CUP_HOLE_SHARE && down >= -half * CUP_LIP;
      const size_t at = (size_t)y * (size_t)cup->width + (size_t)x;
      art.cup_front.pixels[at] = front ? straight_pixel(cup->pixels[at]) : 0;
    }
  }
  return sprite_image_prepare(&art.cup_front);
}

static uint32_t straight_pixel(uint32_t premultiplied) {
  const uint32_t alpha = premultiplied >> 24;
  if (!alpha) return 0;
  uint32_t straight = alpha << 24;
  for (int shift = 0; shift <= 16; shift += 8) {
    const uint32_t channel = (premultiplied >> shift & 0xffU) * 255 / alpha;
    straight |= (channel > 255 ? 255 : channel) << shift;
  }
  return straight;
}

static void draw_cup_front(const struct sprite_frame *frame) {
  const struct golf_spot cup = game->course->cup;
  const float scale = golf_cup_radius(game->hole) / GOLF_CUP_RADIUS;
  if (art.ready && art.cup_front.pixels) {
    sprite_draw_turned(frame, &art.cup_front, (struct sprite_turn){field_at(cup.x),
      field_at(cup.y), scale, 0}, SPRITE_FULL_OPACITY);
    return;
  }
  const float radius = field_at(golf_cup_radius(game->hole));
  const float ring = (float)GOLF_CUP_RING;
  const struct sprite_arc lip = {field_at(cup.x), field_at(cup.y), radius, ring, 0, 180, 0};
  sprite_arc_band(frame, &lip, TEXT_4, SPRITE_FULL_OPACITY);
}

static void draw_flag_now(const struct sprite_frame *frame) {
  const int lifting = marks.drop_ms >= 0;
  if (lifting && marks.drop_ms >= FLAG_LIFT_MS) return;
  const float t = lifting ? ease_out(progress_of(marks.drop_ms, FLAG_LIFT_MS)) : 0;
  const int opacity = SPRITE_FULL_OPACITY;
  const struct golf_spot cup = game->course->cup;
  const float x = field_at(cup.x + FLAG_LIFT_ACROSS * t);
  const float y = field_at(cup.y - FLAG_LIFT_UP * t);
  const float scale = 1 + FLAG_LIFT_GROW * t;
  if (art.ready) {
    draw_painted_flag(frame, x, y, scale, opacity);
    return;
  }
  draw_plain_flag(frame, x, y, scale, opacity);
}

static void draw_painted_flag(const struct sprite_frame *frame, float x, float y, float scale,
  int opacity) {
  const struct sprite_image *flag = cell("flag");
  const float width = (float)flag->width * scale;
  const float height = (float)flag->height * scale;
  const struct sprite_turn turn = {x - width * FLAG_POLE_X + width / 2,
    y - height * FLAG_BASE_Y + height / 2, scale, 0};
  if (scale == 1.0f && opacity == SPRITE_FULL_OPACITY) {
    sprite_draw(frame, flag, (int)lroundf(x - (float)flag->width * FLAG_POLE_X),
      (int)lroundf(y - (float)flag->height * FLAG_BASE_Y), SPRITE_FULL_OPACITY);
    return;
  }
  sprite_draw_turned(frame, flag, turn, opacity);
}

static void draw_plain_flag(const struct sprite_frame *frame, float x, float y, float scale,
  int opacity) {
  const float pole = field_at(GOLF_POLE_HEIGHT) * scale;
  const float shift = field_at(POLE_SHIFT) * scale;
  const float box[4] = {x - shift, y - pole, field_at(POLE_WIDTH) * scale, pole};
  sprite_box(frame, box, (float)ui_px(POLE_RADIUS_PX), TEXT_3, opacity);
  const float left = x + shift;
  const float top = y - pole;
  const float width = field_at(GOLF_FLAG_WIDTH) * scale;
  const float height = field_at(GOLF_FLAG_HEIGHT) * scale;
  const float corners[3][2] = {{left, top}, {left + width, top + height / 2},
    {left, top + height}};
  sprite_polygon(frame, corners, 3, RECORD, opacity);
}

static void draw_dropped_ball(const struct sprite_frame *frame) {
  const struct golf_spot cup = game->course->cup;
  const float fall = progress_of(marks.drop_ms, BALL_DROP_MS);
  const float settle = progress_of(marks.drop_ms - BALL_DROP_MS, BALL_SETTLE_MS);
  const float bob = sinf(settle * FULL_TURN / 2) * BALL_SETTLE_BOB;
  const float scale = 1 - (1 - BALL_IN_CUP) * fall * fall + bob;
  const int step = (int)(fall * DROP_STEPS);
  golf_effects_draw_dropped(frame, field_at(cup.x), field_at(cup.y), scale, step);
  draw_cup_front(frame);
}

static void draw_plain_cup(const struct sprite_frame *frame, const struct golf_hole *hole) {
  const struct circle cup = circle_at(hole->cup.x, hole->cup.y, golf_cup_radius(game->hole));
  draw_disc(frame, cup, BG, SPRITE_FULL_OPACITY);
  draw_ring(frame, cup, (float)GOLF_CUP_RING, TEXT_4, SPRITE_FULL_OPACITY);
}

static void paint_course(const struct sprite_frame *frame, const struct golf_hole *hole) {
  paint_felt(frame);
  draw_paths(frame, hole);
  paint_hazards(frame, hole);
  paint_objects(frame, hole);
}

static void paint_felt(const struct sprite_frame *frame) {
  const struct sprite_image *felt = &art.tiles[GOLF_TILE_FELT];
  for (int y = 0; y < board_tall; y++) {
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    const uint8_t *lane = course.lane + (size_t)y * (size_t)board_px;
    const uint32_t *tile = felt->pixels + (size_t)(y % felt->height) * (size_t)felt->width;
    for (int x = 0; x < board_px; x++) {
      if (lane[x] < LANE_INSIDE || !near_lane(row[x])) continue;
      row[x] = tile[x % felt->width] | SPRITE_OPAQUE;
    }
  }
}

static int near_lane(uint32_t pixel) {
  int distance = 0;
  for (int shift = 0; shift <= 16; shift += 8) {
    distance += abs((int)(pixel >> shift & 0xffU) - (int)(GOLF_LANE_COLOUR >> shift & 0xffU));
  }
  return distance < FELT_NEAR;
}

static void paint_hazards(const struct sprite_frame *frame, const struct golf_hole *hole) {
  for (int i = 0; i < golf_sand_count(hole); i++) {
    paint_zone(frame, &hole->sand[i], &art.tiles[GOLF_TILE_SAND]);
  }
  for (int i = 0; i < golf_water_count(hole); i++) {
    paint_zone(frame, &hole->water[i], &art.tiles[GOLF_TILE_WATER]);
  }
}

static void paint_zone(const struct sprite_frame *frame, const struct golf_zone *zone,
  const struct sprite_image *tile) {
  const float scale = (float)board_px / UI_BOARD_WIDTH;
  const float left = field_at(zone->x);
  const float top = field_at(zone->y);
  const float width = field_at(zone->width);
  const float height = field_at(zone->height);
  const float shade_reach = HAZARD_SHADE_PX * scale;
  const float rim = HAZARD_RIM_PX * scale;
  for (int y = (int)floorf(top); y < (int)ceilf(top + height); y++) {
    if (y < 0 || y >= board_tall) continue;
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    const uint32_t *source = tile->pixels + (size_t)(y % tile->height) * (size_t)tile->width;
    for (int x = (int)floorf(left); x < (int)ceilf(left + width); x++) {
      if (x < 0 || x >= board_px || course.lane[(size_t)y * (size_t)board_px + (size_t)x] <
        LANE_INSIDE) {
        continue;
      }
      float inside = 0;
      const float cover = zone_cover(zone, x, y, &inside);
      if (cover <= 0) continue;
      const float edge = (1.0f - HAZARD_SHADE * fmaxf(0.0f, 1.0f - inside / shade_reach)) *
        (inside < rim ? HAZARD_RIM_SHADE : 1.0f);
      const uint32_t painted = shade_pixel(source[x % tile->width], edge);
      row[x] = sprite_mix(row[x], sprite_premultiply(painted | (uint32_t)opacity_of(cover) << 24));
    }
  }
}

static uint32_t shade_pixel(uint32_t pixel, float share) {
  uint32_t shaded = 0;
  for (int shift = 0; shift <= 16; shift += 8) {
    shaded |= (uint32_t)lroundf((float)(pixel >> shift & 0xffU) * share) << shift;
  }
  return shaded;
}

static void paint_objects(const struct sprite_frame *frame, const struct golf_hole *hole) {
  paint_slopes(frame, hole);
  paint_rails(frame, hole);
  draw_cell_at(frame, "tee", field_at(hole->tee.x), field_at(hole->tee.y), 1, SPRITE_FULL_OPACITY);
  for (int i = 0; i < golf_tunnel_count(hole); i++) {
    const struct golf_tunnel *tunnel = &hole->tunnels[i];
    draw_cell_at(frame, "mouth", field_at(tunnel->mouth.x), field_at(tunnel->mouth.y), 1,
      SPRITE_FULL_OPACITY);
    paint_exit(frame, tunnel);
  }
  for (int i = 0; i < golf_bumper_count(hole); i++) {
    draw_cell_at(frame, "bumper", field_at(hole->bumpers[i].x), field_at(hole->bumpers[i].y), 1,
      SPRITE_FULL_OPACITY);
  }
}

static void paint_slopes(const struct sprite_frame *frame, const struct golf_hole *hole) {
  for (int i = 0; i < golf_slope_count(hole); i++) {
    const struct golf_slope *slope = &hole->slopes[i];
    const struct sprite_image *image = slope_cell(slope);
    if (!image) continue;
    const int ramp = slope->kind == GOLF_RAMP;
    const float x = ramp ? slope->area.x + slope->area.width / 2 : slope->centre.x;
    const float y = ramp ? slope->area.y + slope->area.height / 2 : slope->centre.y;
    const int left = (int)lroundf(field_at(x) - (float)image->width / 2);
    const int top = (int)lroundf(field_at(y) - (float)image->height / 2);
    sprite_draw(frame, image, left, top, SPRITE_FULL_OPACITY);
    if (!ramp) felt_over(frame, image, left, top);
  }
}

static void felt_over(const struct sprite_frame *frame, const struct sprite_image *image, int left,
  int top) {
  const struct sprite_image *felt = &art.tiles[GOLF_TILE_FELT];
  const uint32_t mean = mean_colour(felt);
  for (int y = 0; y < image->height; y++) {
    const int row_y = top + y;
    if (row_y < 0 || row_y >= board_tall) continue;
    uint32_t *row = frame->pixels + (size_t)row_y * (size_t)frame->stride;
    const uint32_t *tile = felt->pixels + (size_t)(row_y % felt->height) * (size_t)felt->width;
    for (int x = 0; x < image->width; x++) {
      const int row_x = left + x;
      const uint32_t cover = image->pixels[(size_t)y * (size_t)image->width + (size_t)x] >> 24;
      if (row_x < 0 || row_x >= board_px || cover < SLOPE_FELT_COVER) continue;
      row[row_x] = add_grain(row[row_x], tile[row_x % felt->width], mean);
    }
  }
}

static uint32_t add_grain(uint32_t pixel, uint32_t felt, uint32_t mean) {
  uint32_t out = SPRITE_OPAQUE;
  for (int shift = 0; shift <= 16; shift += 8) {
    const int grain = (int)(felt >> shift & 0xffU) - (int)(mean >> shift & 0xffU);
    const int channel = (int)(pixel >> shift & 0xffU) + (int)lroundf((float)grain * SLOPE_FELT);
    out |= (uint32_t)(channel < 0 ? 0 : channel > 255 ? 255 : channel) << shift;
  }
  return out;
}

static uint32_t mean_colour(const struct sprite_image *image) {
  const size_t count = (size_t)image->width * (size_t)image->height;
  uint64_t sums[3] = {0};
  for (size_t i = 0; i < count; i++) {
    for (int c = 0; c < 3; c++) sums[c] += image->pixels[i] >> (16 - 8 * c) & 0xffU;
  }
  uint32_t mean = 0;
  for (int c = 0; c < 3; c++) mean |= (uint32_t)(sums[c] / (count ? count : 1)) << (16 - 8 * c);
  return mean;
}

static const struct sprite_image *slope_cell(const struct golf_slope *slope) {
  if (!art.ready) return NULL;
  if (slope->kind == GOLF_RAMP) {
    const int downhill_left = ((slope->downhill_degrees % 360) + 360) % 360 == RAMP_CELL_DEGREES;
    return downhill_left ? cell("ramp") : NULL;
  }
  char name[CELL_NAME_LIMIT];
  snprintf(name, sizeof name, "%s-%d", slope->kind == GOLF_MOUND ? "mound" : "bowl",
    (int)lroundf(slope->radius));
  return cell(name);
}

static void paint_exit(const struct sprite_frame *frame, const struct golf_tunnel *tunnel) {
  char name[CELL_NAME_LIMIT];
  const int steps = (int)lroundf((float)tunnel->exit_degrees / EXIT_STEP_DEGREES);
  const int degrees = ((steps * EXIT_STEP_DEGREES) % 360 + 360) % 360;
  snprintf(name, sizeof name, "exit-%d", degrees);
  if (!cell(name)) return;
  draw_cell_at(frame, name, field_at(tunnel->exit.x), field_at(tunnel->exit.y), 1,
    SPRITE_FULL_OPACITY);
}

static void advance_marks(int elapsed_ms) {
  marks.hole_age_ms += elapsed_ms;
  marks.clock_ms = game->clock_ms;
  golf_effects_advance(game, elapsed_ms, game->phase == GOLF_ROLLING && !ball_inside_tunnel());
  advance_aim();
  if (marks.burst_ms) count_down(&marks.burst_ms, elapsed_ms);
  if (marks.drop_ms >= 0) marks.drop_ms += elapsed_ms;
}

static void drop_ball(void) {
  marks.burst_ms = GOLF_BURST_MS + GOLF_BURST_FADE_MS;
  marks.drop_ms = 0;
  golf_effects_drop();
}

static void advance_aim(void) {
  if (game->phase != GOLF_AIMING) {
    marks.aim_visible = 0;
    return;
  }
  const int moved = marks.aim_from.x != game->ball_x || marks.aim_from.y != game->ball_y;
  if (marks.aim_visible && game->aim_degrees == marks.shown_aim && !moved) return;
  marks.aim_visible = 1;
  marks.shown_aim = game->aim_degrees;
  marks.aim_from = (struct golf_spot){game->ball_x, game->ball_y};
  const int bounces = game->hole < GOLF_PREVIEW_HOLES ? GOLF_PREVIEW_BOUNCES : 0;
  const int count = game->hole < GOLF_FRONT_NINE ? GOLF_AIM_DOTS : GOLF_BACK_AIM_DOTS;
  marks.aim_count = golf_aim_path(game->course, marks.aim_from, game->aim_degrees, bounces,
    marks.aim_dots, count, GOLF_AIM_FIRST, GOLF_AIM_SPACING);
}

static void draw_marks(const struct sprite_frame *frame) {
  sprite_copy(frame, &course.image, 0, 0);
  golf_effects_draw_ground(frame);
  draw_movers(frame);
  draw_coin(frame);
  golf_effects_draw_air(frame);
  draw_tunnel_dot(frame);
  struct standings standings = {.count = 0};
  add_fixed_standings(&standings);
  add_balls(&standings);
  draw_standings(frame, &standings);
  draw_aim(frame);
  if (card_visible()) sprite_draw(frame, &card.image, card.x, card.y, SPRITE_FULL_OPACITY);
}

static void add_fixed_standings(struct standings *standings) {
  const struct golf_hole *hole = game->course;
  add_standing(standings, (struct standing){STANDING_FLAG, 0, flag_foot()});
  for (int i = 0; i < golf_post_count(hole) && art.ready; i++) {
    add_standing(standings, (struct standing){STANDING_POST, i, hole->posts[i].y});
  }
}

static void add_balls(struct standings *standings) {
  const struct golf_game *waiting = golf_match_waiting_ball(&match);
  const int holed = marks.drop_ms >= 0;
  if (holed) add_standing(standings, (struct standing){STANDING_HOLED_BALL, 0, flag_foot()});
  if (waiting) {
    add_standing(standings, (struct standing){STANDING_WAITING_BALL, 0, ball_foot(waiting)});
  }
  if (!holed) add_standing(standings, (struct standing){STANDING_BALL, 0, ball_foot(game)});
}

static void add_standing(struct standings *standings, struct standing thing) {
  int at = standings->count++;
  for (; at > 0 && standings->things[at - 1].foot > thing.foot; at--) {
    standings->things[at] = standings->things[at - 1];
  }
  standings->things[at] = thing;
}

static void draw_standings(const struct sprite_frame *frame, const struct standings *standings) {
  for (int i = 0; i < standings->count; i++) {
    const struct standing thing = standings->things[i];
    if (thing.kind == STANDING_FLAG) draw_flag_now(frame);
    if (thing.kind == STANDING_POST) draw_painted_post(frame, game->course->posts[thing.post]);
    if (thing.kind == STANDING_WAITING_BALL) draw_waiting_ball(frame);
    if (thing.kind == STANDING_BALL) draw_ball(frame);
    if (thing.kind == STANDING_HOLED_BALL) draw_holed_ball(frame);
  }
}

static float flag_foot(void) {
  const float cup = game->course->cup.y;
  if (!art.ready) return cup;
  const float height = (float)cell("flag")->height / field_at(1);
  return cup - height * (FLAG_BASE_Y - FLAG_FOOT_Y);
}

static float ball_foot(const struct golf_game *ball) {
  return (ball->tip_ms > 0 ? ball->tip_from.y : ball->ball_y) + GOLF_BALL_RADIUS;
}

static void draw_holed_ball(const struct sprite_frame *frame) {
  draw_burst(frame);
  draw_dropped_ball(frame);
}

static void draw_painted_post(const struct sprite_frame *frame, struct golf_spot post) {
  draw_cell_at(frame, "post", field_at(post.x), field_at(post.y), 1, SPRITE_FULL_OPACITY);
}

static void draw_movers(const struct sprite_frame *frame) {
  const struct golf_hole *hole = game->course;
  for (int i = 0; i < golf_blocker_count(hole); i++) draw_blocker(frame, &hole->blockers[i]);
  if (golf_has_windmill(hole)) draw_windmill(frame);
}

static void draw_blocker(const struct sprite_frame *frame, const struct golf_blocker *blocker) {
  const struct golf_wall now = golf_blocker_at(blocker, marks.clock_ms);
  char name[CELL_NAME_LIMIT];
  snprintf(name, sizeof name, "gate-%d", (int)lroundf(fabsf(now.y2 - now.y1)));
  const int standing = fabsf(now.x2 - now.x1) < 0.5f;
  if (art.ready && standing && cell(name)) {
    draw_cell_at(frame, name, field_at((now.x1 + now.x2) / 2), field_at((now.y1 + now.y2) / 2), 1,
      SPRITE_FULL_OPACITY);
    return;
  }
  draw_wall(frame, &now, BRAND_ORANGE, SPRITE_FULL_OPACITY, field_px(2 * now.radius), 1);
}

static void draw_windmill(const struct sprite_frame *frame) {
  const struct golf_windmill *windmill = &game->course->windmill;
  for (int bar = 0; bar < GOLF_WINDMILL_BARS; bar++) {
    const struct golf_wall now = golf_windmill_bar_at(windmill, bar, marks.clock_ms);
    draw_wall(frame, &now, BRAND_ORANGE, SPRITE_FULL_OPACITY, field_px(2 * now.radius), 1);
    if (!art.ready) continue;
    draw_sails(frame, windmill, atan2f(now.y2 - now.y1, now.x2 - now.x1) / GOLF_DEGREE);
  }
  if (art.ready) {
    const struct golf_wall first = golf_windmill_at(windmill, marks.clock_ms);
    const float degrees = atan2f(first.y2 - first.y1, first.x2 - first.x1) / GOLF_DEGREE;
    const struct sprite_turn hub = {field_at(windmill->pivot.x), field_at(windmill->pivot.y), 1,
      degrees};
    sprite_draw_turned(frame, cell("windmill-hub"), hub, SPRITE_FULL_OPACITY);
    return;
  }
  draw_disc(frame, circle_at(windmill->pivot.x, windmill->pivot.y, GOLF_HUB_RADIUS),
    BRAND_ORANGE, SPRITE_FULL_OPACITY);
}

static void draw_sails(const struct sprite_frame *frame, const struct golf_windmill *windmill,
  float degrees) {
  const struct sprite_image *sail = cell("windmill-sail");
  const float reach = field_at(windmill->arm + GOLF_WINDMILL_RADIUS) - (float)sail->width / 2;
  for (int side = 0; side < 2; side++) {
    const float turned = degrees + (float)side * 180.0f;
    const float angle = turned * GOLF_DEGREE;
    const struct sprite_turn turn = {field_at(windmill->pivot.x) + cosf(angle) * reach,
      field_at(windmill->pivot.y) + sinf(angle) * reach, 1, turned + 180.0f};
    sprite_draw_turned(frame, sail, turn, SPRITE_FULL_OPACITY);
  }
}

static void draw_coin(const struct sprite_frame *frame) {
  const struct golf_hole *hole = game->course;
  if (!golf_has_coin(hole) || game->coins[game->hole]) return;
  if (art.ready) {
    draw_cell_at(frame, "coin", field_at(hole->coin.x), field_at(hole->coin.y), 1,
      SPRITE_FULL_OPACITY);
    return;
  }
  const struct circle coin = circle_at(hole->coin.x, hole->coin.y, GOLF_COIN_RADIUS);
  draw_disc(frame, coin, BRAND_YELLOW, SPRITE_FULL_OPACITY);
  draw_ring(frame, coin, (float)GOLF_COIN_RIM, GOLF_COIN_RIM_COLOUR, SPRITE_FULL_OPACITY);
}

static void draw_aim(const struct sprite_frame *frame) {
  if (!marks.aim_visible || golf_effects_ball_sinking()) return;
  for (int i = 0; i < marks.aim_count; i++) {
    const struct golf_spot dot = marks.aim_dots[i];
    const float away = hypotf(dot.x - game->ball_x, dot.y - game->ball_y);
    if (away < GOLF_BALL_RADIUS + GOLF_AIM_DOT / 2) continue;
    draw_disc(frame, circle_at(dot.x, dot.y, GOLF_AIM_DOT / 2),
      match.turn ? GOLF_SECOND_AIM_COLOUR : GOLF_MARK_COLOUR,
      (int)lroundf(SPRITE_FULL_OPACITY * (1.0f - AIM_FADE_STEP * (float)i)));
  }
}

static int ball_inside_tunnel(void) {
  return game->phase == GOLF_ROLLING && game->tunnel_ms > 0;
}

static void draw_tunnel_dot(const struct sprite_frame *frame) {
  if (!ball_inside_tunnel()) return;
  const struct golf_spot spot = golf_tunnel_spot(game);
  golf_effects_draw_ball(frame, field_at(spot.x), field_at(spot.y), 1, GOLF_TUNNEL_DOT_OPA);
}

static void draw_burst(const struct sprite_frame *frame) {
  if (!marks.burst_ms) return;
  const int age = GOLF_BURST_MS + GOLF_BURST_FADE_MS - marks.burst_ms;
  const float flight = ease_out(progress_of(age, GOLF_BURST_MS));
  const float drift = progress_of(age - GOLF_BURST_MS, GOLF_BURST_FADE_MS);
  const float fall = drift * drift;
  const int opacity = SPRITE_FULL_OPACITY;
  const struct golf_spot cup = game->course->cup;
  draw_ring(frame, circle_at(cup.x, cup.y, GOLF_HALO_RADIUS), (float)ui_px(HALO_BORDER_PX),
    PRIMARY, opacity);
  if (art.ready) {
    draw_painted_confetti(frame, flight, fall, opacity);
    return;
  }
  const float half = (GOLF_BURST_CHIP - GOLF_BURST_THICK) / 2;
  for (int i = 0; i < GOLF_BURST_CHIPS; i++) {
    const float angle = FULL_TURN * (float)i / GOLF_BURST_CHIPS - FULL_TURN / 4;
    const float distance = flight * (i % 2 ? GOLF_BURST_FAR : GOLF_BURST_NEAR);
    const float x = cup.x + cosf(angle) * distance;
    const float y = cup.y + sinf(angle) * distance + fall * GOLF_BURST_FALL;
    const struct golf_wall chip = {x - cosf(angle) * half, y - sinf(angle) * half,
      x + cosf(angle) * half, y + sinf(angle) * half, GOLF_BURST_THICK / 2, GOLF_BLOCK};
    draw_wall(frame, &chip, burst_colours[i % 3], opacity, field_px(GOLF_BURST_THICK), 1);
  }
}

static void draw_painted_confetti(const struct sprite_frame *frame, float flight, float fall,
  int opacity) {
  if (flight <= 0) return;
  const struct golf_spot cup = game->course->cup;
  const struct sprite_turn turn = {field_at(cup.x), field_at(cup.y + fall * GOLF_BURST_FALL),
    flight, 0};
  sprite_draw_turned(frame, cell("confetti"), turn, opacity);
}

static void draw_ball(const struct sprite_frame *frame) {
  if (ball_inside_tunnel() || golf_effects_ball_sinking()) return;
  const int reset = golf_effects_reset_age_ms();
  const int age = reset >= 0 && reset < marks.hole_age_ms ? reset : marks.hole_age_ms;
  const float scale = age < BALL_SPRING_MS ? ease_spring(progress_of(age, BALL_SPRING_MS)) : 1.0f;
  const float x = field_at(game->ball_x);
  const float y = field_at(game->ball_y);
  golf_effects_draw_shadow(frame, x, y, scale);
  golf_effects_draw_ball(frame, x, y, scale, SPRITE_FULL_OPACITY);
}

static void draw_waiting_ball(const struct sprite_frame *frame) {
  const struct golf_game *waiting = golf_match_waiting_ball(&match);
  if (!waiting) return;
  golf_effects_draw_resting(frame, !match.turn, field_at(waiting->ball_x),
    field_at(waiting->ball_y));
}

static void build_hole_card(void) {
  char title[TEXT_LIMIT];
  char detail[TEXT_LIMIT];
  name_hole(title, detail);
  struct sprite_image title_image = {0};
  struct sprite_image detail_image = {0};
  const int failed = make_title(&title_image, hole_title(), title) ||
    board_text_make_in(&detail_image, detail, BOARD_FONT_MEDIUM, font_px(BOARD_FONT_MEDIUM),
      TEXT_2);
  const int star_width = GOLF_STAR_MOST * GOLF_STAR_SIZE + (GOLF_STAR_MOST - 1) * GOLF_STAR_GAP;
  const int starred = game->dropped;
  const int content_width = title_image.width > detail_image.width ? title_image.width
    : detail_image.width;
  const int widest = starred && star_width > content_width ? star_width : content_width;
  const int border = ui_px(CARD_BORDER_PX);
  const int pad_x = ui_px(HOLE_CARD_PAD_X_PX) + border;
  const int pad_y = ui_px(HOLE_CARD_PAD_Y_PX) + border;
  const int star_drop = starred ? ui_px(STAR_ROW_GAP_PX) + GOLF_STAR_SIZE : 0;
  const int width = widest + 2 * pad_x;
  const int height = title_image.height + detail_image.height + star_drop + 2 * pad_y;
  sprite_image_free(&card.image);
  if (failed || sprite_image_make(&card.image, width, height)) {
    sprite_image_free(&title_image);
    sprite_image_free(&detail_image);
    return;
  }
  const struct sprite_frame frame = frame_of(&card.image);
  sprite_fill(&frame, (struct sprite_rect){0, 0, width, height}, CHROME_BLUE);
  sprite_fill(&frame, (struct sprite_rect){border, border, width - 2 * border,
    height - 2 * border}, BG);
  sprite_draw(&frame, &title_image, (width - title_image.width) / 2, pad_y, SPRITE_FULL_OPACITY);
  const int detail_top = pad_y + title_image.height;
  sprite_draw(&frame, &detail_image, (width - detail_image.width) / 2, detail_top,
    SPRITE_FULL_OPACITY);
  if (starred) {
    draw_card_stars(&frame, (width - star_width) / 2,
      detail_top + detail_image.height + ui_px(STAR_ROW_GAP_PX),
      golf_match_stars(&match, match.turn, game->hole));
  }
  card.image.opaque = 1;
  card.x = (board_px - width) / 2;
  card.y = (board_tall - height) / 2;
  card.shown = 1;
  sprite_image_free(&title_image);
  sprite_image_free(&detail_image);
}

static void name_hole(char *title, char *detail) {
  static const char *const names[] = {"Eagle", "Birdie", "Par", "Bogey"};
  const int strokes = game->strokes[game->hole];
  const int difference = strokes - par_now();
  if (game->dropped && strokes == 1) snprintf(title, TEXT_LIMIT, "Hole in one");
  else if (difference >= -2 && difference <= 1) {
    snprintf(title, TEXT_LIMIT, "%s", names[difference + 2]);
  } else {
    snprintf(title, TEXT_LIMIT, "%+d", difference);
  }
  char result[TEXT_LIMIT];
  if (game->dropped) describe_par(difference, result);
  else snprintf(result, sizeof result, "Limit of %d strokes", GOLF_STROKE_CAP);
  if (match.players > 1) {
    result[0] = (char)tolower((unsigned char)result[0]);
    snprintf(detail, TEXT_LIMIT, "Player %d \xc2\xb7 %.40s", match.turn + 1, result);
  } else {
    snprintf(detail, TEXT_LIMIT, "%s", result);
  }
  if (!golf_match_has_coin(&match, match.turn, game->hole)) return;
  strncat(detail, " \xc2\xb7 coin", TEXT_LIMIT - strlen(detail) - 1);
}

static void describe_par(int difference, char *text) {
  if (!difference) snprintf(text, TEXT_LIMIT, "Level par");
  else snprintf(text, TEXT_LIMIT, "%d %s par", abs(difference), difference < 0 ? "under" : "over");
}

static int hole_title(void) {
  const int strokes = game->strokes[game->hole];
  const int difference = strokes - par_now();
  if (game->dropped && strokes == 1) return 0;
  if (difference >= -2 && difference <= 1) return difference + 3;
  return -1;
}

static int make_title(struct sprite_image *image, int title, const char *text) {
  if (title < 0) {
    return board_text_make(image, text, font_px(BOARD_FONT_SEMIBOLD), TEXT_1);
  }
  if (art.ready) return make_painted_title(image, title);
  return board_text_make_spaced(image, title_words[title], BOARD_FONT_SEMIBOLD,
    font_px(BOARD_FONT_SEMIBOLD), BRAND_YELLOW, ui_px(TITLE_LETTER_SPACE_PX));
}

static int make_painted_title(struct sprite_image *image, int title) {
  const struct sprite_image *painted = sprite_sheet_find(&art.titles, title_cells[title]);
  if (sprite_image_make(image, painted->width, painted->height)) return 1;
  const size_t count = (size_t)painted->width * (size_t)painted->height;
  memcpy(image->pixels, painted->pixels, count * sizeof image->pixels[0]);
  image->opaque = painted->opaque;
  image->runs = malloc(((size_t)painted->row_runs[painted->height] + 1) * sizeof image->runs[0]);
  image->row_runs = malloc(((size_t)painted->height + 1) * sizeof image->row_runs[0]);
  if (!image->runs || !image->row_runs) return 1;
  memcpy(image->runs, painted->runs, (size_t)painted->row_runs[painted->height] *
    sizeof image->runs[0]);
  memcpy(image->row_runs, painted->row_runs, ((size_t)painted->height + 1) *
    sizeof image->row_runs[0]);
  return 0;
}

static void draw_card_stars(const struct sprite_frame *frame, int left, int top, int stars) {
  const float radius = (float)GOLF_STAR_SIZE / 2;
  for (int i = 0; i < GOLF_STAR_MOST; i++) {
    const float x = (float)left + radius + (float)(i * (GOLF_STAR_SIZE + GOLF_STAR_GAP));
    const float y = (float)top + radius;
    if (art.ready) {
      const struct sprite_image *star = sprite_sheet_find(&art.marks,
        i < stars ? "golf-star" : "golf-star-used");
      sprite_draw(frame, star, (int)lroundf(x) - star->width / 2,
        (int)lroundf(y) - star->height / 2, SPRITE_FULL_OPACITY);
      continue;
    }
    draw_star(frame, x, y, radius, i < stars ? BRAND_YELLOW : GOLF_STAR_UNEARNED_COLOUR);
  }
}

static void draw_star(const struct sprite_frame *frame, float x, float y, float radius,
  uint32_t colour) {
  float corners[2 * GOLF_STAR_POINTS][2];
  for (int i = 0; i < 2 * GOLF_STAR_POINTS; i++) {
    const float reach = i % 2 ? radius * GOLF_STAR_INNER : radius;
    const float angle = FULL_TURN * (float)i / (2 * GOLF_STAR_POINTS) - FULL_TURN / 4;
    corners[i][0] = x + cosf(angle) * reach;
    corners[i][1] = y + sinf(angle) * reach;
  }
  sprite_polygon(frame, (const float (*)[2])corners, 2 * GOLF_STAR_POINTS, colour,
    SPRITE_FULL_OPACITY);
}

static void draw_progress(const struct sprite_frame *frame, int elapsed_ms) {
  progress.age_ms += elapsed_ms;
  if (!progress.still.pixels) freeze_progress(frame);
  if (!progress.still.pixels) {
    draw_marks(frame);
    return;
  }
  sprite_copy(frame, &progress.still, 0, 0);
  draw_ok_hint(frame);
}

static void freeze_progress(const struct sprite_frame *frame) {
  if (sprite_image_make(&progress.still, board_px, board_tall)) return;
  const struct sprite_frame still = frame_of(&progress.still);
  sprite_copy(&still, &course.image, 0, 0);
  draw_movers(&still);
  golf_effects_draw_ground(&still);
  draw_coin(&still);
  struct standings standings = {.count = 0};
  add_fixed_standings(&standings);
  draw_standings(&still, &standings);
  draw_tunnel_dot(&still);
  draw_burst(&still);
  if (card_visible()) sprite_draw(&still, &card.image, card.x, card.y, SPRITE_FULL_OPACITY);
  draw_score_card(&still);
  progress.still.opaque = 1;
  board_text_make_in(&progress.hint_key, "OK", BOARD_FONT_MEDIUM, font_px(BOARD_FONT_MEDIUM),
    TEXT_1);
  board_text_make_in(&progress.hint_text, "Next hole", BOARD_FONT_MEDIUM,
    font_px(BOARD_FONT_MEDIUM), TEXT_2);
  (void)frame;
}

static void draw_match_card(const struct sprite_frame *frame) {
  const int left = (board_px - GOLF_CARD_WIDTH) / 2;
  const int top = (board_tall - score_card_height()) / 2;
  const float box[4] = {(float)left, (float)top, (float)GOLF_CARD_WIDTH,
    (float)score_card_height()};
  sprite_box(frame, box, (float)ui_px(SCORE_CARD_RADIUS_PX), SURFACE_3, SPRITE_FULL_OPACITY);
  const int played = game->hole + 1;
  char leader[TEXT_LIMIT];
  golf_match_describe_leader(&match, played, leader, sizeof leader);
  char title[TEXT_LIMIT * 2];
  snprintf(title, sizeof title, "After hole %d of %d \xc2\xb7 %s", played, GOLF_MATCH_HOLES, leader);
  draw_text_at(frame, title, BOARD_FONT_SEMIBOLD, TEXT_1,
    left + (GOLF_CARD_WIDTH - text_width(title, BOARD_FONT_SEMIBOLD)) / 2,
    top + ui_px(SCORE_TITLE_Y_PX));
  struct golf_match_row rows[GOLF_MATCH_ROWS];
  const int count = golf_match_rows(&match, rows);
  for (int row = 0; row < count; row++) {
    const int row_top = top + match_table_top(count) + row * GOLF_MATCH_ROW;
    draw_match_row(frame, left, row_top + GOLF_MATCH_ROW_MIDDLE, rows[row]);
    if (row + 1 == count) continue;
    sprite_fill(frame, (struct sprite_rect){left + GOLF_LABEL_RIGHT + ui_px(RULE_INSET_PX),
      row_top + GOLF_MATCH_RULE_DROP,
      GOLF_TOTAL_COLUMN + ui_px(RULE_REACH_PX) - GOLF_LABEL_RIGHT - ui_px(RULE_INSET_PX),
      ui_px(RULE_PX)}, SURFACE_2);
  }
}

static int match_table_top(int rows) {
  return GOLF_MATCH_TOP + (GOLF_MATCH_ROWS - rows) * GOLF_MATCH_ROW / 2;
}

static void draw_match_row(const struct sprite_frame *frame, int left, int middle,
  struct golf_match_row row) {
  char text[TEXT_LIMIT];
  const int holes = row.kind == GOLF_ROW_STROKES ? game->hole + 1 : GOLF_MATCH_HOLES;
  int total = 0;
  draw_match_label(frame, left, middle, row);
  for (int hole = 0; hole < holes; hole++) {
    const int x = GOLF_FIRST_COLUMN + hole * GOLF_COLUMN;
    const int par = golf_match_par(&match, row.player, hole);
    if (row.kind == GOLF_ROW_STROKES) {
      draw_strokes(frame, left, 0, match.games[row.player].strokes[hole], par, x, middle);
      continue;
    }
    total += par;
    snprintf(text, sizeof text, "%d", row.kind == GOLF_ROW_HOLES ? hole + 1 : par);
    draw_cell(frame, left, 0, text, BOARD_FONT_MEDIUM, row.kind == GOLF_ROW_HOLES ? TEXT_3 : TEXT_2,
      x, middle);
  }
  if (row.kind == GOLF_ROW_HOLES) {
    draw_cell(frame, left, 0, "Total", BOARD_FONT_MEDIUM, TEXT_3, GOLF_SUM_COLUMN, middle);
    draw_cell(frame, left, 0, "To par", BOARD_FONT_MEDIUM, TEXT_3, GOLF_TOTAL_COLUMN, middle);
    return;
  }
  if (row.kind == GOLF_ROW_PARS) {
    snprintf(text, sizeof text, "%d", total);
    draw_cell(frame, left, 0, text, BOARD_FONT_MEDIUM, TEXT_2, GOLF_SUM_COLUMN, middle);
    return;
  }
  snprintf(text, sizeof text, "%d", golf_match_strokes(&match, row.player, holes));
  draw_cell(frame, left, 0, text, BOARD_FONT_SEMIBOLD, TEXT_1, GOLF_SUM_COLUMN, middle);
  golf_match_describe_over_par(golf_match_over_par(&match, row.player, holes), text, sizeof text);
  const int leads = golf_match_leader(&match, holes) == row.player + 1;
  draw_cell(frame, left, 0, text, BOARD_FONT_SEMIBOLD, leads ? PRIMARY : TEXT_1, GOLF_TOTAL_COLUMN,
    middle);
}

static void draw_match_label(const struct sprite_frame *frame, int left, int middle,
  struct golf_match_row row) {
  char text[TEXT_LIMIT];
  if (row.kind == GOLF_ROW_STROKES) snprintf(text, sizeof text, "Player %d", row.player + 1);
  else snprintf(text, sizeof text, "%s", row.kind == GOLF_ROW_HOLES ? "Hole" : "Par");
  const int x = left + GOLF_LABEL_RIGHT - text_width(text, BOARD_FONT_MEDIUM);
  draw_text_at(frame, text, BOARD_FONT_MEDIUM, row.kind == GOLF_ROW_STROKES ? TEXT_1 : TEXT_3, x,
    middle - ink_middle(BOARD_FONT_MEDIUM));
  if (row.kind != GOLF_ROW_STROKES) return;
  const float square[4] = {(float)(x - GOLF_MATCH_SQUARE_GAP - GOLF_MATCH_SQUARE),
    (float)(middle - GOLF_MATCH_SQUARE / 2), (float)GOLF_MATCH_SQUARE, (float)GOLF_MATCH_SQUARE};
  sprite_box(frame, square, (float)GOLF_MATCH_SQUARE_RADIUS,
    row.player ? GOLF_SECOND_PLAYER_COLOUR : GOLF_FIRST_PLAYER_COLOUR, SPRITE_FULL_OPACITY);
}

static int score_card_height(void) {
  return match.players > 1 ? GOLF_MATCH_CARD_HEIGHT : GOLF_CARD_HEIGHT;
}

static void draw_score_card(const struct sprite_frame *frame) {
  if (match.players > 1) {
    draw_match_card(frame);
    return;
  }
  const int left = (board_px - GOLF_CARD_WIDTH) / 2;
  const int top = (board_tall - GOLF_CARD_HEIGHT) / 2;
  const float box[4] = {(float)left, (float)top, (float)GOLF_CARD_WIDTH, (float)GOLF_CARD_HEIGHT};
  sprite_box(frame, box, (float)ui_px(SCORE_CARD_RADIUS_PX), SURFACE_3, SPRITE_FULL_OPACITY);
  const int played = game->hole + 1;
  char par_text[TEXT_LIMIT];
  const int total = golf_strokes_between(game, 0, played);
  describe_par(total - golf_par_between(0, played), par_text);
  par_text[0] = (char)tolower((unsigned char)par_text[0]);
  char title[TEXT_LIMIT];
  snprintf(title, sizeof title, "After hole %d \xc2\xb7 %s \xc2\xb7 %d strokes", played, par_text,
    total);
  draw_text_at(frame, title, BOARD_FONT_SEMIBOLD, TEXT_1,
    left + (GOLF_CARD_WIDTH - text_width(title, BOARD_FONT_SEMIBOLD)) / 2,
    top + ui_px(SCORE_TITLE_Y_PX));
  draw_nine(frame, left, top, 0, GOLF_FRONT_TOP);
  draw_nine(frame, left, top, GOLF_FRONT_NINE, GOLF_BACK_TOP);
  const int stars = round_stars();
  const int coins = golf_coins_between(game, 0, GOLF_HOLES);
  char coin_text[TEXT_LIMIT] = "";
  if (coins) {
    snprintf(coin_text, sizeof coin_text, " \xc2\xb7 %d coin%s", coins, coins == 1 ? "" : "s");
  }
  char line[TEXT_LIMIT];
  snprintf(line, sizeof line, "%d star%s so far%s", stars, stars == 1 ? "" : "s", coin_text);
  draw_text_at(frame, line, BOARD_FONT_MEDIUM, TEXT_2,
    left + (GOLF_CARD_WIDTH - text_width(line, BOARD_FONT_MEDIUM)) / 2, top + GOLF_STARS_LINE);
}

static void draw_nine(const struct sprite_frame *frame, int left, int top_of_card, int first,
  int top) {
  static const char *const row_names[] = {"Hole", "Par", "Strokes", "Stars"};
  for (int row = 0; row < 4; row++) {
    draw_text_at(frame, row_names[row], BOARD_FONT_MEDIUM, TEXT_3,
      left + GOLF_LABEL_RIGHT - text_width(row_names[row], BOARD_FONT_MEDIUM),
      top_of_card + row_middle(top, row) - ink_middle(BOARD_FONT_MEDIUM));
  }
  for (int row = 0; row < 3; row++) {
    sprite_fill(frame, (struct sprite_rect){left + GOLF_LABEL_RIGHT + ui_px(RULE_INSET_PX),
      top_of_card + top + row * GOLF_ROW + GOLF_RULE_DROP,
      GOLF_TOTAL_COLUMN + ui_px(RULE_REACH_PX) - GOLF_LABEL_RIGHT - ui_px(RULE_INSET_PX),
      ui_px(RULE_PX)}, SURFACE_2);
  }
  char text[TEXT_LIMIT];
  const int hole_row = row_middle(top, 0);
  const int par_row = row_middle(top, 1);
  const int strokes_row = row_middle(top, 2);
  for (int i = 0; i < GOLF_FRONT_NINE; i++) {
    const int hole = first + i;
    const int x = GOLF_FIRST_COLUMN + i * GOLF_COLUMN;
    const int par = golf_par(hole);
    snprintf(text, sizeof text, "%d", hole + 1);
    draw_cell(frame, left, top_of_card, text, BOARD_FONT_MEDIUM, TEXT_3, x, hole_row);
    snprintf(text, sizeof text, "%d", par);
    draw_cell(frame, left, top_of_card, text, BOARD_FONT_MEDIUM, TEXT_2, x, par_row);
    if (hole <= game->hole) {
      draw_strokes(frame, left, top_of_card, game->strokes[hole], par, x, strokes_row);
    }
  }
  draw_score_stars(frame, left, top_of_card, first, row_middle(top, 3));
  const int back = first >= GOLF_FRONT_NINE;
  draw_cell(frame, left, top_of_card, back ? "In" : "Out", BOARD_FONT_MEDIUM, TEXT_3,
    GOLF_SUM_COLUMN, hole_row);
  snprintf(text, sizeof text, "%d", golf_par_between(first, GOLF_FRONT_NINE));
  draw_cell(frame, left, top_of_card, text, BOARD_FONT_MEDIUM, TEXT_2, GOLF_SUM_COLUMN, par_row);
  if (first <= game->hole) {
    snprintf(text, sizeof text, "%d", golf_strokes_between(game, first, GOLF_FRONT_NINE));
    draw_cell(frame, left, top_of_card, text, BOARD_FONT_SEMIBOLD, TEXT_1, GOLF_SUM_COLUMN,
      strokes_row);
  }
  if (!back) return;
  draw_cell(frame, left, top_of_card, "Total", BOARD_FONT_MEDIUM, TEXT_3, GOLF_TOTAL_COLUMN,
    hole_row);
  snprintf(text, sizeof text, "%d", golf_par_between(0, GOLF_HOLES));
  draw_cell(frame, left, top_of_card, text, BOARD_FONT_MEDIUM, TEXT_2, GOLF_TOTAL_COLUMN, par_row);
  snprintf(text, sizeof text, "%d", golf_strokes_between(game, 0, GOLF_HOLES));
  draw_cell(frame, left, top_of_card, text, BOARD_FONT_SEMIBOLD, TEXT_1, GOLF_TOTAL_COLUMN,
    strokes_row);
}

static void draw_score_stars(const struct sprite_frame *frame, int left, int top, int first,
  int middle) {
  const int width = GOLF_STAR_MOST * GOLF_STAR_SIZE + (GOLF_STAR_MOST - 1) * GOLF_STAR_GAP;
  int earned = 0;
  for (int i = 0; i < GOLF_FRONT_NINE; i++) {
    const int stars = golf_hole_stars(game, first + i);
    earned += stars;
    draw_card_stars(frame, left + GOLF_FIRST_COLUMN + i * GOLF_COLUMN - width / 2,
      top + middle - GOLF_STAR_SIZE / 2, stars);
  }
  char text[TEXT_LIMIT];
  snprintf(text, sizeof text, "%d", earned);
  draw_cell(frame, left, top, text, BOARD_FONT_MEDIUM, BRAND_YELLOW, GOLF_SUM_COLUMN, middle);
  if (first < GOLF_FRONT_NINE) return;
  snprintf(text, sizeof text, "%d", round_stars());
  draw_cell(frame, left, top, text, BOARD_FONT_MEDIUM, BRAND_YELLOW, GOLF_TOTAL_COLUMN, middle);
}

static void draw_strokes(const struct sprite_frame *frame, int left, int top, int strokes, int par,
  int x, int middle) {
  const int badged = strokes < par;
  if (badged) {
    const float badge[4] = {(float)(left + x - GOLF_BADGE_WIDTH / 2),
      (float)(top + middle - GOLF_BADGE_HEIGHT / 2), (float)GOLF_BADGE_WIDTH,
      (float)GOLF_BADGE_HEIGHT};
    sprite_box(frame, badge, (float)GOLF_BADGE_RADIUS, PRIMARY, GOLF_HIGHLIGHT_OPA);
  }
  const uint32_t colour = badged ? PRIMARY : strokes > par ? BRAND_ORANGE : TEXT_1;
  const int shift = badged && strokes < 10 ? ink_shift(BOARD_FONT_SEMIBOLD, (char)('0' + strokes))
    : 0;
  char text[TEXT_LIMIT];
  snprintf(text, sizeof text, "%d", strokes);
  draw_cell(frame, left, top, text, BOARD_FONT_SEMIBOLD, colour, x + shift, middle);
}

static void draw_cell(const struct sprite_frame *frame, int left, int top, const char *text,
  enum board_font face, uint32_t colour, int x, int middle) {
  const int width = text_width(text, face);
  draw_text_at(frame, text, face, colour, left + (GOLF_CARD_WIDTH - width) / 2 + x -
    GOLF_CARD_WIDTH / 2, top + middle - ink_middle(face));
}

static int draw_text_at(const struct sprite_frame *frame, const char *text, enum board_font face,
  uint32_t colour, int x, int y) {
  struct sprite_image image = {0};
  if (board_text_make_in(&image, text, face, font_px(face), colour)) return 0;
  sprite_draw(frame, &image, x, y, SPRITE_FULL_OPACITY);
  const int width = image.width;
  sprite_image_free(&image);
  return width;
}

static int text_width(const char *text, enum board_font face) {
  struct sprite_image image = {0};
  if (board_text_make_in(&image, text, face, font_px(face), TEXT_1)) return 0;
  const int width = image.width;
  sprite_image_free(&image);
  return width;
}

static int font_px(enum board_font face) {
  return ui_px(face == BOARD_FONT_SEMIBOLD ? SECTION_FONT_PX : META_FONT_PX);
}

static int ink_middle(enum board_font face) {
  struct board_ink ink = {line_height(face) / 2, 0};
  board_text_ink(face, font_px(face), '0', &ink);
  return ink.middle;
}

static int ink_shift(enum board_font face, char digit) {
  struct board_ink ink = {0, 0};
  board_text_ink(face, font_px(face), digit, &ink);
  return ink.shift;
}

static int line_height(enum board_font face) {
  struct sprite_image image = {0};
  if (board_text_make_in(&image, "0", face, font_px(face), TEXT_1)) return 0;
  const int height = image.height;
  sprite_image_free(&image);
  return height;
}

static int row_middle(int top, int row) {
  return top + row * GOLF_ROW + GOLF_ROW_MIDDLE;
}

static int round_stars(void) {
  int total = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) total += golf_hole_stars(game, hole);
  return total;
}

static void draw_ok_hint(const struct sprite_frame *frame) {
  const int opacity = hint_opacity();
  if (opacity <= 0 || !progress.hint_key.pixels || !progress.hint_text.pixels) return;
  const int chip_height = ui_px(HINT_CHIP_HEIGHT_PX);
  const int key_width = progress.hint_key.width + 2 * ui_px(HINT_CHIP_PAD_PX);
  const int chip_width = key_width > chip_height ? key_width : chip_height;
  const int row_height = chip_height > progress.hint_text.height ? chip_height
    : progress.hint_text.height;
  const int width = chip_width + ui_px(HINT_PART_GAP_PX) + progress.hint_text.width;
  const int card_left = (board_px - GOLF_CARD_WIDTH) / 2;
  const int card_top = (board_tall - score_card_height()) / 2;
  const int left = card_left + (GOLF_CARD_WIDTH - width) / 2;
  const int top = card_top + score_card_height() - row_height - ui_px(HINT_BOTTOM_PX);
  const int middle = top + row_height / 2;
  const float chip[4] = {(float)left, (float)(middle - chip_height / 2), (float)chip_width,
    (float)chip_height};
  sprite_box(frame, chip, (float)ui_px(HINT_CHIP_RADIUS_PX), SURFACE_3, opacity);
  sprite_draw(frame, &progress.hint_key, left + (chip_width - progress.hint_key.width) / 2,
    middle - progress.hint_key.height / 2, opacity);
  sprite_draw(frame, &progress.hint_text, left + chip_width + ui_px(HINT_PART_GAP_PX),
    middle - progress.hint_text.height / 2, opacity);
}

static int hint_opacity(void) {
  const int age = progress.age_ms - OK_HINT_DELAY_MS;
  const int shown = age < 0 ? 0 : age > OK_HINT_FADE_MS ? OK_HINT_FADE_MS : age;
  return SPRITE_FULL_OPACITY * shown / OK_HINT_FADE_MS;
}

static void draw_wall(const struct sprite_frame *frame, const struct golf_wall *wall,
  uint32_t colour, int opacity, int width, int round) {
  const float ends[4] = {(float)field_px(wall->x1), (float)field_px(wall->y1),
    (float)field_px(wall->x2), (float)field_px(wall->y2)};
  sprite_segment(frame, ends, (float)width, round, colour, opacity);
}

static void draw_disc(const struct sprite_frame *frame, struct circle circle, uint32_t colour,
  int opacity) {
  sprite_disc(frame, circle.x, circle.y, circle.radius, colour, opacity);
}

static void draw_ring(const struct sprite_frame *frame, struct circle circle, float border,
  uint32_t colour, int opacity) {
  sprite_ring(frame, circle.x, circle.y, circle.radius, border, colour, opacity);
}

static void draw_chip(const struct sprite_frame *frame, float x, float y, float width,
  float height, float radius, uint32_t colour, int opacity) {
  const float box[4] = {(float)field_px(x), (float)field_px(y), (float)field_px(width),
    (float)field_px(height)};
  sprite_box(frame, box, radius, colour, opacity);
}

static void draw_cell_at(const struct sprite_frame *frame, const char *name, float x, float y,
  float scale, int opacity) {
  const struct sprite_image *image = cell(name);
  if (!image) return;
  if (scale != 1.0f) {
    sprite_draw_turned(frame, image, (struct sprite_turn){x, y, scale, 0}, opacity);
    return;
  }
  sprite_draw(frame, image, (int)lroundf(x - (float)image->width / 2),
    (int)lroundf(y - (float)image->height / 2), opacity);
}

static const struct sprite_image *cell(const char *name) {
  return sprite_sheet_find(&art.sheet, name);
}

static struct circle circle_at(float x, float y, float radius) {
  const int left = field_px(x - radius);
  const int top = field_px(y - radius);
  const int size = field_px(2 * radius);
  return (struct circle){(float)left + (float)size / 2, (float)top + (float)size / 2,
    (float)size / 2};
}

static struct sprite_frame frame_of(struct sprite_image *image) {
  return (struct sprite_frame){image->pixels, image->width, image->height, image->width};
}

static int field_px(float units) {
  return (int)lroundf(field_at(units));
}

static float field_at(float units) {
  return units * (float)board_px / GOLF_WIDTH;
}

static int ui_px(float design_px) {
  return (int)lroundf(design_px * (float)board_px / UI_BOARD_WIDTH);
}

static float art_scale(void) {
  return (float)board_px / ART_BOARD_WIDTH;
}

static float progress_of(int elapsed_ms, int duration_ms) {
  if (elapsed_ms <= 0) return 0.0f;
  return elapsed_ms >= duration_ms ? 1.0f : (float)elapsed_ms / (float)duration_ms;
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

static int opacity_of(float share) {
  const float kept = fminf(1.0f, fmaxf(0.0f, share));
  return (int)lroundf(SPRITE_FULL_OPACITY * kept);
}

static uint64_t now_us(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * 1000000u + (uint64_t)now.tv_nsec / 1000u;
}
