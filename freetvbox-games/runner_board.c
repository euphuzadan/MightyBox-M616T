#include "runner_board.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_text.h"
#include "jpeg_decode.h"
#include "sprite_sheet.h"
#include "ui_digit_groups.h"
#include "ui_runner_look.h"

#define DESIGN_WIDTH 1000.0f
#define ART_SOURCE_WIDTH 1350.0f
#define UI_BOARD_WIDTH 900.0f
#define CHIP_INSET 3
#define SURFACE_1 0x141c24U
#define SURFACE_2 0x1c2630U
#define SURFACE_3 0x26323eU
#define TEXT_1 0xe8edf1U
#define TEXT_2 0xa9b4beU
#define PRIMARY 0x5ce1c6U
#define BRAND_BLUE 0x3ba4ffU
#define BRAND_ORANGE 0xf28c28U
#define BRAND_YELLOW 0xf5c542U
#define STAR_COLOUR 0x5a6673U
#define SQUASH_MS 160
#define FULL_TURN 6.2831853f
#define SHIELD_RING 3.0f
#define SHIELD_ROOM 4.0f
#define HILL_SLOTS 8
#define HILL_SPACING 190.0f
#define HILL_GROW 1.6f
#define POP_FONT_PX 24
#define POP_ABOVE_PX 20
#define POP_TEXT 24
#define SURFACE_ROWS_LIMIT 64
#define BLINK_POSES (RUNNER_RUN_FRAMES + 3)

enum burst_kind { BURST_DEATH, BURST_SHATTER, BURST_IMPACT };

struct runner_art {
  int ready;
  int field_ready;
  struct sprite_image field;
  struct sprite_image sky;
  struct sprite_image skyline;
  uint32_t pit_colour;
  struct sprite_sheet sheet;
  struct sprite_image ring;
  struct sprite_image blinks[BLINK_POSES];
  const struct sprite_image *run[RUNNER_RUN_FRAMES];
  const struct sprite_image *jump;
  const struct sprite_image *land;
  const struct sprite_image *hang;
  const struct sprite_image *coins[RUNNER_COIN_FRAMES];
  const struct sprite_image *flyers[RUNNER_FLYER_FRAMES];
  const struct sprite_image *shields[RUNNER_SHIELD_FRAMES];
  const struct sprite_image *crates[RUNNER_CRATE_LOOKS];
  const struct sprite_image *springs[3];
  const struct sprite_image *flags[RUNNER_FLAG_FRAMES];
  const struct sprite_image *portals[RUNNER_PORTAL_FRAMES];
  const struct sprite_image *bubbles[RUNNER_BUBBLE_FRAMES];
  const struct sprite_image *girder;
  const struct sprite_image *ground_rim;
  const struct sprite_image *ground_body;
  const struct sprite_image *bar;
  const struct sprite_image *bar_caps[2];
  const struct sprite_image *post;
  const struct sprite_image *flag_pole;
  const struct sprite_image *rope_anchor;
  const struct sprite_image *rope_grip;
  const struct sprite_image *rope_collar;
  const struct sprite_image *portal_orb;
  const struct sprite_image *sparkles[RUNNER_EFFECT_FRAMES];
  const struct sprite_image *impacts[RUNNER_EFFECT_FRAMES];
  const struct sprite_image *shatters[RUNNER_EFFECT_FRAMES];
  const struct sprite_image *deaths[RUNNER_DEATH_FRAMES];
  const struct sprite_image *dusts[RUNNER_DUST_FRAMES];
  const struct sprite_image *beams[RUNNER_BEAM_FRAMES];
  const struct sprite_image *beam_bases[RUNNER_BEAM_BASE_FRAMES];
  const struct sprite_image *shimmers[RUNNER_EFFECT_FRAMES];
  const struct sprite_image *shocks[RUNNER_EFFECT_FRAMES];
  const struct sprite_image *whites[RUNNER_WHITE_FRAMES];
  const struct sprite_image *debris[RUNNER_DEBRIS_KINDS][RUNNER_TURNS];
  const struct sprite_image *sparks[RUNNER_TURNS];
  int floor_seat;
  int ledge_seat;
};

struct rope_spot {
  float x;
  float y;
};

struct board_clock {
  int art_ms;
  int beam_art_ms;
  int squash_ms;
  int blink_ms;
  int spring_ms;
  int beam_shock_ms;
  int kick_ms;
  int dust_ms;
  int sparkle_ms;
  int flag_pop_ms;
  int ring_ms;
  int pass_ms;
  int glow_ms;
  int burst_ms;
};

struct runner_particle {
  float x;
  float height;
  float across;
  float up;
  float spin;
  int life_ms;
  int turn;
  const struct sprite_image *const *frames;
};

struct runner_burst {
  enum burst_kind kind;
  float height;
  int lives_lost;
  struct runner_particle particles[RUNNER_PARTICLES];
};

#define RUNNER_SPILL_COINS 16
#define RUNNER_SPILL_GRAVITY 2400.0f
#define RUNNER_SPILL_FAN 900.0f
#define RUNNER_SPILL_UP 880.0f
#define RUNNER_SPILL_UP_SPREAD 260.0f
#define RUNNER_TOSS_ACROSS (-260.0f)
#define RUNNER_TOSS_UP 620.0f
#define RUNNER_SPILL_FLOOR (-RUNNER_GROUND_DEPTH - RUNNER_PICKUP_SIZE)

struct runner_spill_coin {
  float x;
  float height;
  float across;
  float up;
  int flying;
  int turn;
};

struct runner_pop {
  struct sprite_image text;
  int ms;
  int side;
  float height;
};

static struct runner_game game;
static struct runner_art art;
static struct board_clock clock;
static struct runner_burst burst;
static struct runner_pop pops[RUNNER_POPS];
static struct runner_spill_coin spill[RUNNER_SPILL_COINS];
static int coins_spilled;
static const struct sprite_frame *target;
static float units_to_px;
static float ui_scale;

static int load_field(const struct runner_art_files *files, float scale);
static int load_sprites(const struct runner_art_files *files, float scale);
static void find_sprites(void);
static void find_frames(const struct sprite_image **frames, int count, const char *stem);
static const struct sprite_image *find(const char *name);
static int make_ring(struct sprite_image *ring, int diameter, int thickness, uint32_t colour);
static uint32_t darkest_rows_colour(const struct sprite_image *image, int rows);
static unsigned note_events(unsigned events);
static void note_moments(unsigned events);
static void start_burst(enum burst_kind kind);
static void scatter_debris(void);
static float scatter(int index, int salt);
static void start_pop(int slot, const char *text, uint32_t colour);
static int coins_rise_ahead(void);
static void start_points_pop(int points, uint32_t colour);
static void tick(int elapsed_ms);
static void count_down(int *timer, int elapsed_ms);
static void draw_backdrop(void);
static void draw_plain_backdrop(void);
static void draw_post(void);
static void draw_flag(void);
static void draw_ground(void);
static void draw_platforms(void);
static void draw_springs(void);
static void draw_ropes(void);
static void draw_rope(const struct runner_rope *rope);
static void draw_rope_art(const struct runner_rope *rope);
static void draw_cable(const struct runner_rope *rope, struct rope_spot end);
static void draw_cable_row(int y, float middle, float half, uint32_t colour);
static void mix_cable_edge(uint32_t *row, int x, float share, uint32_t colour);
static struct rope_spot rope_spot(const struct runner_rope *rope, float along);
static void draw_hanging_hero(const struct runner_rope *rope, int blinked);
static void draw_pickups(void);
static void draw_hazards(void);
static void draw_bar(const struct runner_hazard *hazard);
static void draw_stack(const struct runner_hazard *hazard, int level);
static void draw_flyers(void);
static void draw_portal(int elapsed_ms);
static void draw_portal_art(float passed, int up);
static float orb_middle(float bottom, int up);
static void draw_beam(void);
static void draw_beam_art(struct runner_beam beam);
static void draw_plain_beam(struct runner_beam beam);
static void draw_beam_column(float width, uint32_t colour, int opacity);
static void draw_hero(int elapsed_ms);
static void draw_plain_hero(int blinked, float lift, int falling);
static void draw_bubble(const struct sprite_image *pose, int elapsed_ms);
static void draw_shimmer(void);
static void draw_burst(void);
static void draw_burst_art(void);
static void draw_crash(int spent_ms);
static void draw_particle(const struct runner_particle *particle, int spent_ms);
static void draw_plain_burst(void);
static void draw_burst_piece(int index, int pieces, float seconds, float shrink, int opacity);
static void draw_dust(void);
static void draw_sparkle(void);
static void draw_beam_shock(void);
static void draw_pops(void);
static void spill_purse(void);
static void toss_coin(float across, float up);
static void move_spill(int elapsed_ms);
static void draw_spill(void);
static int spin_frame(int index);
static float pop_x(const struct runner_pop *pop);
static const struct sprite_image *falling_pose(float lift);
static const struct sprite_image *hero_pose(void);
static int hero_blinked(void);
static const struct sprite_image *blink_source(int index);
static const struct sprite_image *blink_pose(const struct sprite_image *pose);
static int make_blinks(void);
static int hero_shown(void);
static float ground_kick(void);
static float glow(void);
static int surface_row(const struct sprite_image *image);
static int seat_at(float height);
static int hero_seat(void);
static int on_field(float x, float width);
static int px(float units);
static int ui_px(int design_px);
static float ground_top(float height);
static float progress(int elapsed_ms, int duration_ms);
static float ease_out(float t);
static int fade(float share);
static struct sprite_rect field_rect(float x, float y, float width, float height);
static void chip(float x, float y, float width, float height, uint32_t colour, float radius);
static void centred(const struct sprite_image *image, int x, int y, int opacity);
static void standing(const struct sprite_image *image, float centre_x, float height, int opacity);
static void centred_at(const struct sprite_image *image, float centre_x, float middle, int seat,
  int opacity);
static const struct sprite_image *frame_of(const struct sprite_image *const *frames, int count,
  int frame);
static uint32_t tile_hash(int tile);
static uint32_t frame_at(int ms, int frame_ms, int count, int offset);

int runner_board_start(int width, int height, const struct runner_art_files *files) {
  runner_board_stop();
  if (width <= 0 || height <= 0) return 1;
  units_to_px = (float)width / DESIGN_WIDTH;
  ui_scale = (float)width / UI_BOARD_WIDTH;
  const float scale = (float)width / ART_SOURCE_WIDTH;
  art.field_ready = height > 0 && !load_field(files, scale);
  art.ready = !load_sprites(files, scale);
  return 0;
}

void runner_board_restart(uint32_t seed, int best_metres) {
  runner_start(&game, seed | 1);
  runner_beam_in(&game);
  game.best_metres = best_metres;
  clock = (struct board_clock){0};
  memset(&burst, 0, sizeof burst);
  for (int i = 0; i < RUNNER_POPS; i++) pops[i].ms = 0;
  memset(spill, 0, sizeof spill);
  coins_spilled = 0;
}

void runner_board_jump_to(int metres) {
  game.running = 1;
  game.metres = metres;
  game.zone = runner_zone_at(metres);
  game.course_zone = game.zone;
  game.lessons = -1;
  game.next_bonus = metres * 2;
  game.next_milestone = metres + RUNNER_MILESTONE_METRES;
}

unsigned runner_board_press(void) {
  return note_events(runner_press(&game));
}

unsigned runner_board_advance(int elapsed_ms) {
  return note_events(runner_advance(&game, elapsed_ms));
}

void runner_board_draw(const struct sprite_frame *frame, int elapsed_ms) {
  target = frame;
  tick(elapsed_ms);
  if (art.field_ready) draw_backdrop();
  else draw_plain_backdrop();
  draw_post();
  draw_flag();
  draw_ground();
  draw_platforms();
  draw_ropes();
  draw_springs();
  draw_pickups();
  draw_hazards();
  draw_flyers();
  draw_portal(elapsed_ms);
  draw_beam();
  draw_hero(elapsed_ms);
  draw_burst();
  draw_dust();
  draw_sparkle();
  draw_beam_shock();
  draw_spill();
  draw_pops();
}

const struct runner_game *runner_board_game(void) {
  return &game;
}

struct runner_game *runner_board_stage(void) {
  return &game;
}

int runner_board_has_art(void) {
  return art.ready && art.field_ready;
}

void runner_board_stop(void) {
  sprite_image_free(&art.field);
  sprite_image_free(&art.ring);
  for (int i = 0; i < BLINK_POSES; i++) sprite_image_free(&art.blinks[i]);
  sprite_sheet_free(&art.sheet);
  memset(&art, 0, sizeof art);
  for (int i = 0; i < RUNNER_POPS; i++) sprite_image_free(&pops[i].text);
  memset(pops, 0, sizeof pops);
}

static int load_field(const struct runner_art_files *files, float scale) {
  if (!files || !files->field_size) return 1;
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(files->field, files->field_size, &pixels, &width, &height)) return 1;
  const int failed = sprite_field_fit(&art.field, pixels, width, height, scale);
  free(pixels);
  if (failed) return 1;
  const int top = px(RUNNER_SKYLINE_TOP);
  if (top >= art.field.height) return 1;
  art.sky = (struct sprite_image){art.field.pixels, art.field.width, top, 1, NULL, NULL};
  art.skyline = (struct sprite_image){art.field.pixels + (size_t)top * (size_t)art.field.width,
    art.field.width, art.field.height - top, 1, NULL, NULL};
  art.pit_colour = darkest_rows_colour(&art.field, RUNNER_PIT_ROWS);
  return 0;
}

static int load_sprites(const struct runner_art_files *files, float scale) {
  if (!files || !files->sprites_size || !files->cells) return 1;
  static struct sprite_layout layout;
  if (sprite_layout_parse(files->cells, &layout)) return 1;
  uint32_t *atlas = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(files->sprites, files->sprites_size, &atlas, &width, &height)) return 1;
  const int failed = sprite_sheet_cut(&art.sheet, atlas, width, height, &layout, scale);
  free(atlas);
  if (failed) return 1;
  sprite_sheet_make_opaque(&art.sheet, "ground-rim");
  sprite_sheet_make_opaque(&art.sheet, "ground-body");
  find_sprites();
  const int ring_across = px(RUNNER_HERO_TALL + 2 * SHIELD_ROOM);
  if (make_ring(&art.ring, ring_across, px(SHIELD_RING), RUNNER_BUBBLE_COLOUR)) return 1;
  if (!art.run[0] || !art.jump || !art.land || !art.ground_rim || !art.ground_body) return 1;
  return make_blinks();
}

static void find_sprites(void) {
  static const char *const debris[RUNNER_DEBRIS_KINDS] = {"debris-chest", "debris-limb",
    "debris-helmet", "debris-visor", "debris-bolt", "debris-nut", "debris-chip"};
  find_frames(art.run, RUNNER_RUN_FRAMES, "hero-run");
  find_frames(art.coins, RUNNER_COIN_FRAMES, "coin");
  find_frames(art.flyers, RUNNER_FLYER_FRAMES, "flyer");
  find_frames(art.shields, RUNNER_SHIELD_FRAMES, "shield");
  find_frames(art.crates, RUNNER_CRATE_LOOKS, "crate");
  find_frames(art.flags, RUNNER_FLAG_FRAMES, "flag");
  find_frames(art.portals, RUNNER_PORTAL_FRAMES, "portal");
  find_frames(art.bubbles, RUNNER_BUBBLE_FRAMES, "bubble");
  art.springs[0] = find("spring-rest");
  art.springs[1] = find("spring-squashed");
  art.springs[2] = find("spring-fired");
  art.jump = find("hero-jump");
  art.land = find("hero-land");
  art.hang = find("hero-hang");
  art.girder = find("girder");
  art.ground_rim = find("ground-rim");
  art.ground_body = find("ground-body");
  art.bar = find("bar");
  art.bar_caps[0] = find("bar-left");
  art.bar_caps[1] = find("bar-right");
  art.post = find("post");
  art.flag_pole = find("flag-pole");
  art.rope_anchor = find("rope-anchor");
  art.rope_grip = find("rope-grip");
  art.rope_collar = find("rope-collar");
  art.portal_orb = find("portal-orb");
  find_frames(art.sparkles, RUNNER_EFFECT_FRAMES, "sparkle");
  find_frames(art.impacts, RUNNER_EFFECT_FRAMES, "impact");
  find_frames(art.shatters, RUNNER_EFFECT_FRAMES, "shatter");
  find_frames(art.deaths, RUNNER_DEATH_FRAMES, "death");
  find_frames(art.dusts, RUNNER_DUST_FRAMES, "dust");
  find_frames(art.beams, RUNNER_BEAM_FRAMES, "beam");
  find_frames(art.beam_bases, RUNNER_BEAM_BASE_FRAMES, "beam-base");
  find_frames(art.shimmers, RUNNER_EFFECT_FRAMES, "shimmer");
  find_frames(art.shocks, RUNNER_EFFECT_FRAMES, "shock");
  find_frames(art.whites, RUNNER_WHITE_FRAMES, "hero-white");
  for (int kind = 0; kind < RUNNER_DEBRIS_KINDS; kind++) {
    find_frames(art.debris[kind], RUNNER_TURNS, debris[kind]);
  }
  find_frames(art.sparks, RUNNER_TURNS, "debris-spark");
  const int inset = ui_px(CHIP_INSET);
  if (!art.ground_rim || !art.girder) return;
  const int halo = art.ground_rim->height / RUNNER_HALO_SHARE;
  art.floor_seat = inset + surface_row(art.ground_rim) + halo;
  art.ledge_seat = inset + surface_row(art.girder) + halo;
}

static void find_frames(const struct sprite_image **frames, int count, const char *stem) {
  char name[SPRITE_NAME_LIMIT];
  for (int i = 0; i < count; i++) {
    snprintf(name, sizeof name, "%s-%d", stem, i + 1);
    frames[i] = find(name);
    if (!frames[i]) frames[0] = NULL;
  }
}

static const struct sprite_image *find(const char *name) {
  return sprite_sheet_find(&art.sheet, name);
}

static int make_blinks(void) {
  for (int i = 0; i < BLINK_POSES; i++) {
    const int failed = sprite_image_shade(&art.blinks[i], blink_source(i), RUNNER_BLINK_TINT,
      RUNNER_BLINK_SHARE);
    if (failed) return 1;
  }
  return 0;
}

static const struct sprite_image *blink_source(int index) {
  if (index < RUNNER_RUN_FRAMES) return art.run[index];
  const int pose = index - RUNNER_RUN_FRAMES;
  return pose == 0 ? art.jump : pose == 1 ? art.land : art.hang ? art.hang : art.jump;
}

static int make_ring(struct sprite_image *ring, int diameter, int thickness, uint32_t colour) {
  if (sprite_image_make(ring, diameter, diameter)) return 1;
  const float middle = (float)diameter / 2.0f;
  const float outer = middle;
  const float inner = middle - (float)thickness;
  for (int y = 0; y < diameter; y++) {
    for (int x = 0; x < diameter; x++) {
      const float reach = hypotf((float)x + 0.5f - middle, (float)y + 0.5f - middle);
      const float cover = fminf(fmaxf(outer - reach, 0), 1) * fminf(fmaxf(reach - inner, 0), 1);
      const uint32_t alpha = (uint32_t)lroundf(cover * 255.0f);
      ring->pixels[(size_t)y * (size_t)diameter + (size_t)x] = alpha << 24 | colour;
    }
  }
  return sprite_image_prepare(ring);
}

static uint32_t darkest_rows_colour(const struct sprite_image *image, int rows) {
  static uint32_t counts[RUNNER_PIT_SHADES];
  static uint32_t totals[RUNNER_PIT_SHADES][3];
  memset(counts, 0, sizeof counts);
  memset(totals, 0, sizeof totals);
  const int first = image->height > rows ? image->height - rows : 0;
  for (int y = first; y < image->height; y++) {
    const uint32_t *row = image->pixels + (size_t)y * (size_t)image->width;
    for (int x = 0; x < image->width; x++) {
      const uint32_t channels[3] = {row[x] >> 16 & 0xff, row[x] >> 8 & 0xff, row[x] & 0xff};
      const uint32_t shade = channels[0] + channels[1] + channels[2];
      counts[shade]++;
      for (int c = 0; c < 3; c++) totals[shade][c] += channels[c];
    }
  }
  const uint32_t wanted = (uint32_t)((image->height - first) * image->width) /
    RUNNER_PIT_SHARE + 1;
  uint32_t taken = 0;
  uint32_t sums[3] = {0, 0, 0};
  for (int shade = 0; shade < RUNNER_PIT_SHADES && taken < wanted; shade++) {
    taken += counts[shade];
    for (int c = 0; c < 3; c++) sums[c] += totals[shade][c];
  }
  if (!taken) return SURFACE_1;
  return sums[0] / taken << 16 | sums[1] / taken << 8 | sums[2] / taken;
}

static unsigned note_events(unsigned events) {
  if (!events) return events;
  if (events & RUNNER_LAND) clock.squash_ms = SQUASH_MS;
  if (events & RUNNER_LIFE_LOST) {
    burst.lives_lost++;
    start_burst(BURST_DEATH);
  }
  note_moments(events);
  return events;
}

static void note_moments(unsigned events) {
  if (events & RUNNER_SPRUNG) clock.spring_ms = RUNNER_SPRING_SQUASH_MS + RUNNER_SPRING_STAND_MS;
  if (events & (RUNNER_CHIP_TAKEN | RUNNER_SHIELD_TAKEN) && art.ready) {
    clock.sparkle_ms = RUNNER_SPARKLE_MS;
  }
  if (events & (RUNNER_CRASH | RUNNER_FALL)) clock.kick_ms = RUNNER_KICK_MS;
  if (events & RUNNER_SHIELD_BROKEN) start_burst(BURST_SHATTER);
  if (events & RUNNER_LAND && game.fell >= RUNNER_DUST_FALL) clock.dust_ms = RUNNER_DUST_MS;
  if (events & RUNNER_BOUNCE) {
    start_burst(BURST_IMPACT);
    start_points_pop(game.last_points, BRAND_YELLOW);
  }
  if (events & RUNNER_PORTAL) clock.pass_ms = RUNNER_PASS_MS;
  if (events & RUNNER_BEAM_LANDED) {
    clock.squash_ms = SQUASH_MS;
    clock.dust_ms = RUNNER_DUST_MS;
    clock.beam_shock_ms = RUNNER_SHOCK_MS;
  }
  if (events & RUNNER_CHIP_TAKEN) {
    const int top = game.last_points >= RUNNER_CHIP_POINTS * RUNNER_STREAK_TOP;
    start_points_pop(game.last_points, top ? BRAND_YELLOW : TEXT_1);
    if (!game.last_points) toss_coin(RUNNER_TOSS_ACROSS, RUNNER_TOSS_UP);
  }
  if (events & RUNNER_DECK_BONUS) start_points_pop(game.last_bonus, BRAND_YELLOW);
  if (events & RUNNER_SCORE_FULL) spill_purse();
  if (events & RUNNER_BEST_PASSED) {
    char text[POP_TEXT];
    ui_group_digits(game.best_metres, text, sizeof text);
    start_pop(RUNNER_BEST_POP, text, BRAND_YELLOW);
    clock.flag_pop_ms = RUNNER_FLAG_POP_MS;
  }
}

static void spill_purse(void) {
  for (int i = 0; i < RUNNER_SPILL_COINS; i++) {
    const float fan = (float)i / (RUNNER_SPILL_COINS - 1) - 0.5f;
    toss_coin(fan * RUNNER_SPILL_FAN,
      RUNNER_SPILL_UP + RUNNER_SPILL_UP_SPREAD * scatter(i, 7));
  }
}

static void toss_coin(float across, float up) {
  struct runner_spill_coin *coin = &spill[coins_spilled++ % RUNNER_SPILL_COINS];
  *coin = (struct runner_spill_coin){RUNNER_X + RUNNER_SIZE / 2, game.height + RUNNER_SIZE / 2,
    across, up, 1, coins_spilled};
}

static void move_spill(int elapsed_ms) {
  const float seconds = (float)elapsed_ms / 1000.0f;
  for (int i = 0; i < RUNNER_SPILL_COINS; i++) {
    struct runner_spill_coin *coin = &spill[i];
    if (!coin->flying) continue;
    coin->x += coin->across * seconds;
    coin->height += coin->up * seconds;
    coin->up -= RUNNER_SPILL_GRAVITY * seconds;
    if (coin->height < RUNNER_SPILL_FLOOR) coin->flying = 0;
  }
}

static void draw_spill(void) {
  for (int i = 0; i < RUNNER_SPILL_COINS; i++) {
    const struct runner_spill_coin *coin = &spill[i];
    if (!coin->flying) continue;
    const float size = RUNNER_PICKUP_SIZE;
    if (art.ready && art.coins[0]) {
      centred(art.coins[spin_frame(coin->turn)], px(coin->x), px(ground_top(coin->height)),
        SPRITE_FULL_OPACITY);
      continue;
    }
    chip(coin->x - size / 2, ground_top(coin->height + size / 2), size, size, BRAND_YELLOW, 4);
  }
}

static void start_burst(enum burst_kind kind) {
  clock.burst_ms = RUNNER_BURST_MS;
  burst.kind = kind;
  burst.height = game.height;
  if (art.ready && kind == BURST_DEATH) scatter_debris();
}

static void scatter_debris(void) {
  for (int i = 0; i < RUNNER_PARTICLES; i++) {
    struct runner_particle *particle = &burst.particles[i];
    const int spark = i >= RUNNER_PARTICLES - RUNNER_SPARKS;
    const float angle = FULL_TURN * (0.03f + 0.44f * scatter(i, 1));
    const float speed = spark ? 520.0f + 420.0f * scatter(i, 2) : 260.0f + 380.0f * scatter(i, 2);
    particle->across = cosf(angle) * speed;
    particle->up = sinf(angle) * speed;
    particle->x = RUNNER_X + RUNNER_SIZE / 2 + (scatter(i, 3) - 0.5f) * RUNNER_SIZE * 0.6f;
    particle->height = burst.height + RUNNER_SIZE * (0.2f + 0.6f * scatter(i, 4));
    particle->life_ms = spark ? 300 + (int)(250.0f * scatter(i, 5))
      : 650 + (int)(300.0f * scatter(i, 5));
    particle->spin = spark ? 0.0f : (scatter(i, 6) - 0.5f) * 2.0f * RUNNER_DEBRIS_SPIN;
    const float heading = atan2f(-particle->up, particle->across) * 360.0f / FULL_TURN;
    const int turn = (int)lroundf((heading - RUNNER_SPARK_HEADING) / (360.0f / RUNNER_TURNS));
    particle->turn = spark ? ((turn % RUNNER_TURNS) + RUNNER_TURNS) % RUNNER_TURNS
      : i % RUNNER_TURNS;
    particle->frames = spark ? art.sparks : art.debris[i % RUNNER_DEBRIS_KINDS];
  }
}

static float scatter(int index, int salt) {
  uint32_t value = (uint32_t)index * 7919u + (uint32_t)salt * 104729u +
    (uint32_t)burst.lives_lost * 15485863u;
  value ^= value >> 16;
  value *= 0x7feb352du;
  value ^= value >> 15;
  value *= 0x846ca68bu;
  value ^= value >> 16;
  return (float)(value & 0xffff) / 65535.0f;
}

static void start_pop(int slot, const char *text, uint32_t colour) {
  struct runner_pop *pop = &pops[slot];
  if (board_text_make(&pop->text, text, ui_px(POP_FONT_PX), colour)) return;
  pop->ms = RUNNER_POP_MS;
  const struct runner_rope *rope = runner_rope_near(&game);
  pop->side = !rope ? 0 : rope->angle > 0 ? 1 : -1;
  const float above = slot == RUNNER_BEST_POP ? RUNNER_FLAG_HEIGHT + RUNNER_FLAG_REACH / 2 : 0;
  const float tall = art.ready ? RUNNER_HERO_TALL : RUNNER_SIZE;
  pop->height = fmaxf(game.height + tall, above);
  if (slot != RUNNER_CHIP_POP || !coins_rise_ahead()) return;
  pop->side = 1;
  pop->height = game.height - RUNNER_POP_UNDER;
}

static int coins_rise_ahead(void) {
  const struct runner_rope *first = &game.ropes[0];
  const struct runner_rope *second = &game.ropes[1];
  if (!first->leap || second->held || second->spent || game.grounded) return 0;
  return first->spent || (first->held && first->angle > 0);
}

static void start_points_pop(int points, uint32_t colour) {
  char number[POP_TEXT];
  char text[POP_TEXT];
  ui_group_digits(points, number, sizeof number);
  snprintf(text, sizeof text, "+%s", number);
  start_pop(RUNNER_CHIP_POP, text, colour);
}

static void tick(int elapsed_ms) {
  clock.beam_art_ms = clock.art_ms;
  clock.art_ms += elapsed_ms;
  count_down(&clock.squash_ms, elapsed_ms);
  count_down(&clock.spring_ms, elapsed_ms);
  count_down(&clock.beam_shock_ms, elapsed_ms);
  count_down(&clock.kick_ms, elapsed_ms);
  count_down(&clock.dust_ms, elapsed_ms);
  count_down(&clock.sparkle_ms, elapsed_ms);
  count_down(&clock.flag_pop_ms, elapsed_ms);
  count_down(&clock.burst_ms, elapsed_ms);
  move_spill(elapsed_ms);
  for (int i = 0; i < RUNNER_POPS; i++) count_down(&pops[i].ms, elapsed_ms);
}

static void count_down(int *timer, int elapsed_ms) {
  *timer = *timer > elapsed_ms ? *timer - elapsed_ms : 0;
}

static void draw_backdrop(void) {
  sprite_copy(target, &art.sky, 0, 0);
  const int travelled = px(game.scenery * 2 / RUNNER_SKYLINE_SLOWER);
  sprite_strip(target, &art.skyline, art.sky.height, travelled % art.skyline.width);
  const int below = art.sky.height + art.skyline.height;
  sprite_fill(target, (struct sprite_rect){0, below, target->width, target->height - below},
    art.pit_colour);
}

static void draw_plain_backdrop(void) {
  sprite_fill(target, (struct sprite_rect){0, 0, target->width, target->height}, SURFACE_1);
  const float stars = game.scenery / RUNNER_STAR_SLOWER;
  const int star_base = (int)(stars / RUNNER_STAR_SPACING);
  for (int i = 0; i < RUNNER_STAR_SLOTS; i++) {
    const uint32_t hash = tile_hash(star_base + i + 104729);
    const float x = RUNNER_STAR_SPACING * ((float)i + (float)(hash % 100) / 100.0f) -
      fmodf(stars, RUNNER_STAR_SPACING);
    const float y = RUNNER_STAR_TOP + RUNNER_STAR_BAND * (float)(hash / 100 % 1000) / 1000.0f;
    const int side = px(3.0f + (float)(hash / 100000 % 3));
    sprite_fill(target, (struct sprite_rect){px(x), px(y), side, side}, STAR_COLOUR);
  }
  const float drift = game.scenery;
  for (int i = 0; i < HILL_SLOTS; i++) {
    const uint32_t hash = tile_hash((int)(drift / HILL_SPACING) + i + 7919);
    const float width = (50.0f + 34.0f * (float)(hash / 7 % 100) / 100.0f) * HILL_GROW;
    const float tall = (20.0f + 16.0f * (float)(hash / 700 % 100) / 100.0f) * HILL_GROW;
    const float left = HILL_SPACING * (float)i - fmodf(drift, HILL_SPACING) +
      (float)(hash / 70000 % 40);
    chip(left, ground_top(tall), width, tall * 1.35f, SURFACE_2, 8.0f);
  }
}

static void draw_post(void) {
  const float x = game.zone_post;
  if (game.course_zone <= 1 || x >= RUNNER_WIDTH || x + RUNNER_POST_CAP <= 0) return;
  if (art.ready && art.post) {
    standing(art.post, x, 0, SPRITE_FULL_OPACITY);
    return;
  }
  chip(x - RUNNER_POST_WIDTH / 2 - 3, ground_top(RUNNER_POST_HEIGHT), RUNNER_POST_WIDTH + 6,
    RUNNER_POST_HEIGHT + 6, PRIMARY, 2);
  chip(x - RUNNER_POST_CAP / 2, ground_top(RUNNER_POST_HEIGHT + RUNNER_POST_CAP), RUNNER_POST_CAP,
    RUNNER_POST_CAP, BRAND_YELLOW, 4);
}

static void draw_flag(void) {
  const float x = runner_best_flag_x(&game) - RUNNER_FLAG_WIDTH / 2;
  if (game.best_metres < RUNNER_BEST_FLAG_METRES || !on_field(x, RUNNER_FLAG_REACH)) return;
  const int popping = game.best_passed && clock.flag_pop_ms > 0;
  const float t = progress(RUNNER_FLAG_POP_MS - clock.flag_pop_ms, RUNNER_FLAG_POP_MS);
  const float cloth = !game.best_passed ? 1.0f : popping ? 1.0f - t : 0.0f;
  if (art.ready && art.flag_pole && art.flags[0]) {
    const float pole = x + RUNNER_FLAG_WIDTH / 2;
    standing(art.flag_pole, pole, 0, SPRITE_FULL_OPACITY);
    if (cloth <= 0) return;
    const struct sprite_image *pennant = art.flags[frame_at(clock.art_ms, RUNNER_FLAG_WAVE_MS,
      RUNNER_FLAG_FRAMES, 0)];
    sprite_draw(target, pennant, px(pole), px(ground_top(RUNNER_FLAG_HEIGHT)) + art.floor_seat,
      fade(cloth));
    return;
  }
  chip(x, ground_top(RUNNER_FLAG_HEIGHT), RUNNER_FLAG_WIDTH + 6, RUNNER_FLAG_HEIGHT + 6,
    RUNNER_FLAG_POLE_COLOUR, 2);
  if (cloth > 0) {
    chip(x + RUNNER_FLAG_WIDTH + 3, ground_top(RUNNER_FLAG_HEIGHT), 48, 36, BRAND_YELLOW, 2);
  }
}

static void draw_ground(void) {
  float left = 0;
  const float kick = ground_kick();
  const int travelled = px(game.scenery * 2);
  for (int i = 0; i <= game.hazard_count; i++) {
    const int last = i == game.hazard_count;
    const struct runner_hazard *hazard = last ? NULL : &game.hazards[i];
    if (hazard && hazard->kind != RUNNER_GAP && hazard->kind != RUNNER_CHASM) continue;
    const float right = last ? RUNNER_WIDTH : fminf(hazard->x, RUNNER_WIDTH);
    if (right > left) {
      const struct sprite_rect rect = field_rect(left, RUNNER_GROUND_Y + kick, right - left,
        RUNNER_GROUND_DEPTH);
      if (art.ready) {
        sprite_tile(target, art.ground_body, rect, rect.x, rect.y);
        const struct sprite_rect rim = {rect.x, rect.y, rect.width, art.ground_rim->height};
        sprite_tile(target, art.ground_rim, rim, -travelled, rect.y);
      } else {
        chip(left, RUNNER_GROUND_Y + kick, right - left, RUNNER_GROUND_DEPTH, SURFACE_3, 8);
      }
    }
    if (hazard) left = fmaxf(left, hazard->x + hazard->width);
  }
}

static void draw_platforms(void) {
  for (int i = 0; i < game.platform_count && i < RUNNER_PLATFORMS; i++) {
    const struct runner_platform *platform = &game.platforms[i];
    if (!on_field(platform->x, platform->width)) continue;
    const float top = ground_top(platform->height);
    if (art.ready && art.girder) {
      const struct sprite_rect rect = field_rect(platform->x, top, platform->width,
        RUNNER_PLATFORM_DEPTH);
      sprite_tile(target, art.girder, rect, rect.x, rect.y);
      continue;
    }
    chip(platform->x, top, platform->width, RUNNER_PLATFORM_DEPTH, SURFACE_3, 8);
  }
}

static void draw_springs(void) {
  int shown = 0;
  for (int i = 0; i < game.hazard_count && shown < RUNNER_SPRING_SLOTS; i++) {
    const struct runner_hazard *hazard = &game.hazards[i];
    if (hazard->kind != RUNNER_SPRING || !on_field(hazard->x, hazard->width)) continue;
    shown++;
    const int fired = clock.spring_ms > 0 && hazard->x < RUNNER_X + RUNNER_SIZE &&
      hazard->x + hazard->width > RUNNER_X;
    const int squashed = fired && clock.spring_ms > RUNNER_SPRING_STAND_MS;
    if (art.ready && art.springs[0] && art.springs[1] && art.springs[2]) {
      const int pose = squashed ? 1 : fired ? 2 : 0;
      standing(art.springs[pose], hazard->x + hazard->width / 2, 0, SPRITE_FULL_OPACITY);
      continue;
    }
    const float height = squashed ? RUNNER_SPRING_HEIGHT / 4
      : fired ? RUNNER_SPRING_HEIGHT * 2 : RUNNER_SPRING_HEIGHT;
    chip(hazard->x - RUNNER_SPRING_BASE / 2, ground_top(RUNNER_SPRING_BASE),
      hazard->width + RUNNER_SPRING_BASE, RUNNER_SPRING_BASE + 6, SURFACE_3, 3);
    chip(hazard->x, ground_top(RUNNER_SPRING_BASE + height), hazard->width, height + 6, PRIMARY,
      4);
  }
}

static void draw_ropes(void) {
  for (int i = 0; i < RUNNER_ROPES; i++) {
    const struct runner_rope *rope = &game.ropes[i];
    const float reach = runner_rope_length(rope);
    if (rope->shown && on_field(rope->x - reach, 2 * reach)) draw_rope(rope);
  }
}

static void draw_rope(const struct runner_rope *rope) {
  if (art.ready && art.rope_anchor && art.rope_grip && art.rope_collar) {
    draw_rope_art(rope);
    return;
  }
  const struct rope_spot end = rope_spot(rope, runner_rope_length(rope));
  sprite_line(target, (float)px(rope->x), (float)px(RUNNER_ROPE_TOP), end.x, end.y,
    px(RUNNER_ROPE_WIDTH), TEXT_2);
  sprite_fill_rounded(target, (struct sprite_rect){px(rope->x - RUNNER_ROPE_KNOT / 2),
    px(RUNNER_ROPE_TOP - RUNNER_ROPE_KNOT / 2), px(RUNNER_ROPE_KNOT), px(RUNNER_ROPE_KNOT)},
    px(RUNNER_ROPE_KNOT / 2), SURFACE_3);
}

static void draw_rope_art(const struct runner_rope *rope) {
  const float grip_at = runner_rope_length(rope) - RUNNER_HANG_REACH - RUNNER_GRIP_ABOVE_FIST;
  const struct rope_spot grip = rope_spot(rope, grip_at);
  const struct rope_spot tied = rope_spot(rope, grip_at - RUNNER_GRIP_RADIUS);
  draw_cable(rope, tied);
  sprite_draw_swung(target, art.rope_grip, (struct sprite_turn){grip.x, grip.y, 1,
    -rope->angle * RUNNER_DEGREES});
  for (int i = 0; i < RUNNER_ROPE_COLLARS; i++) {
    const struct rope_spot collar = rope_spot(rope,
      grip_at * (float)(i + 1) / (RUNNER_ROPE_COLLARS + 1));
    centred(art.rope_collar, (int)lroundf(collar.x), (int)lroundf(collar.y), SPRITE_FULL_OPACITY);
  }
  sprite_draw(target, art.rope_anchor, px(rope->x) - art.rope_anchor->width / 2,
    px(RUNNER_ROPE_TOP + RUNNER_ANCHOR_HOOK) - art.rope_anchor->height, SPRITE_FULL_OPACITY);
}

static void draw_cable(const struct runner_rope *rope, struct rope_spot end) {
  const struct rope_spot top = rope_spot(rope, 0);
  const float slope = (end.x - top.x) / (end.y - top.y);
  const float scale = units_to_px / 2 / cosf(rope->angle);
  const float shade = RUNNER_ROPE_SHADE_WIDTH * scale;
  const float steel = RUNNER_ROPE_WIDTH * scale;
  const int last = end.y < (float)target->height ? (int)end.y : target->height;
  for (int y = (int)top.y; y < last; y++) {
    const float middle = top.x + slope * ((float)y + 0.5f - top.y);
    draw_cable_row(y, middle, shade, RUNNER_ROPE_SHADE);
    draw_cable_row(y, middle, steel, RUNNER_ROPE_STEEL);
  }
}

static void draw_cable_row(int y, float middle, float half, uint32_t colour) {
  uint32_t *row = target->pixels + (size_t)y * (size_t)target->stride;
  const float left = middle - half;
  const float right = middle + half;
  const int from = (int)floorf(left) + 1;
  const int to = (int)floorf(right);
  mix_cable_edge(row, from - 1, (float)from - left, colour);
  for (int x = from > 0 ? from : 0; x < to && x < target->width; x++) {
    row[x] = colour | SPRITE_OPAQUE;
  }
  mix_cable_edge(row, to, right - (float)to, colour);
}

static void mix_cable_edge(uint32_t *row, int x, float share, uint32_t colour) {
  if (x < 0 || x >= target->width) return;
  row[x] = sprite_mix_colour(row[x], colour, (int)(share * SPRITE_FULL_OPACITY)) | SPRITE_OPAQUE;
}

static struct rope_spot rope_spot(const struct runner_rope *rope, float along) {
  const float scaled = along * units_to_px;
  return (struct rope_spot){rope->x * units_to_px + sinf(rope->angle) * scaled,
    RUNNER_ROPE_TOP * units_to_px + cosf(rope->angle) * scaled};
}

static void draw_pickups(void) {
  for (int i = 0; i < RUNNER_PICKUPS; i++) {
    const struct runner_pickup *pickup = &game.pickups[i];
    if (!pickup->shown || pickup->x >= RUNNER_WIDTH) continue;
    const int shield = pickup->kind == RUNNER_SHIELD_CHIP;
    const float size = shield ? RUNNER_SHIELD_SIZE : RUNNER_PICKUP_SIZE;
    const struct sprite_image *frame = !art.ready ? NULL
      : shield ? art.shields[0] ? art.shields[spin_frame(i)] : NULL
      : art.coins[0] ? art.coins[spin_frame(i)] : NULL;
    if (frame) {
      centred(frame, px(pickup->x + size / 2), px(ground_top(pickup->y + size / 2)),
        SPRITE_FULL_OPACITY);
      continue;
    }
    chip(pickup->x, ground_top(pickup->y + size), size, size, shield ? TEXT_1 : BRAND_YELLOW, 4);
  }
}

static int spin_frame(int index) {
  static const int spin[] = {0, 1, 2, 3, 2, 1};
  return spin[(clock.art_ms / RUNNER_COIN_FRAME_MS + index) % 6];
}

static void draw_hazards(void) {
  int bars = 0;
  for (int i = 0; i < game.hazard_count && bars < RUNNER_BAR_SLOTS; i++) {
    const struct runner_hazard *hazard = &game.hazards[i];
    if (hazard->kind != RUNNER_BAR || !on_field(hazard->x, hazard->width)) continue;
    draw_bar(hazard);
    bars++;
  }
  int crates = 0;
  for (int i = 0; i < game.hazard_count; i++) {
    const struct runner_hazard *hazard = &game.hazards[i];
    if (hazard->kind != RUNNER_STACK || !on_field(hazard->x, hazard->width)) continue;
    for (int level = 1; level <= hazard->height && crates < RUNNER_STACK_SLOTS; level++) {
      draw_stack(hazard, level);
      crates++;
    }
  }
}

static void draw_bar(const struct runner_hazard *hazard) {
  const float top = ground_top(RUNNER_BAR_LOW + RUNNER_BAR_HEIGHT);
  if (!art.ready || !art.bar) {
    chip(hazard->x, top, hazard->width, RUNNER_BAR_HEIGHT, BRAND_ORANGE, 6);
    return;
  }
  const int left = px(hazard->x);
  const int upper = px(top);
  const struct sprite_rect rect = {left, upper, px(hazard->x + hazard->width) - left,
    px(top + RUNNER_BAR_HEIGHT) - upper};
  sprite_tile(target, art.bar, rect, rect.x, rect.y);
  if (!art.bar_caps[0] || !art.bar_caps[1]) return;
  for (int side = 0; side < 2; side++) {
    const struct sprite_image *cap = art.bar_caps[side];
    const int x = side ? rect.x + rect.width - cap->width : rect.x;
    sprite_draw(target, cap, x, rect.y + (rect.height - cap->height) / 2, SPRITE_FULL_OPACITY);
  }
}

static void draw_stack(const struct runner_hazard *hazard, int level) {
  const float top = ground_top((float)level * RUNNER_CHIP);
  if (art.ready && art.crates[0]) {
    sprite_draw(target, art.crates[level % 2 == 0], px(hazard->x), px(top) + art.floor_seat,
      SPRITE_FULL_OPACITY);
    return;
  }
  chip(hazard->x, top, RUNNER_CHIP, RUNNER_CHIP, BRAND_BLUE, 6);
}

static void draw_flyers(void) {
  for (int i = 0; i < RUNNER_FLYERS; i++) {
    const struct runner_flyer *flyer = &game.flyers[i];
    if (!flyer->shown || !on_field(flyer->x, RUNNER_FLYER_SIZE)) continue;
    const float low = runner_flyer_height(&game, flyer);
    const float half = RUNNER_FLYER_SIZE / 2;
    if (art.ready && art.flyers[0]) {
      const struct sprite_image *frame = art.flyers[frame_at(clock.art_ms, RUNNER_FLYER_FRAME_MS,
        RUNNER_FLYER_FRAMES, i)];
      const int ball = frame->height;
      sprite_draw(target, frame, px(flyer->x + half) - ball / 2,
        px(ground_top(low + half)) - ball / 2, SPRITE_FULL_OPACITY);
      continue;
    }
    chip(flyer->x - 3, ground_top(low + RUNNER_FLYER_SIZE) - 3, RUNNER_FLYER_SIZE + 6,
      RUNNER_FLYER_SIZE + 6, BRAND_BLUE, RUNNER_FLYER_SIZE);
    chip(flyer->x + (RUNNER_FLYER_SIZE - RUNNER_FLYER_CAP) / 2 - 3,
      ground_top(low + RUNNER_FLYER_SIZE + RUNNER_FLYER_CAP / 2) - 3, RUNNER_FLYER_CAP + 6,
      RUNNER_FLYER_CAP / 2 + 6, SURFACE_3, 3);
  }
}

static void draw_portal(int elapsed_ms) {
  const struct runner_portal *portal = &game.portal;
  if (!portal->shown || !on_field(portal->x, RUNNER_RING_WIDTH)) return;
  clock.ring_ms += elapsed_ms;
  count_down(&clock.pass_ms, elapsed_ms);
  const float passed = portal->used ? 1.0f - progress(clock.pass_ms, RUNNER_PASS_MS) : 0.0f;
  const int up = portal->exit > portal->entry;
  if (art.ready && art.portals[0] && art.portal_orb) {
    draw_portal_art(passed, up);
    return;
  }
  const float levels[2] = {portal->entry, portal->exit};
  for (int i = 0; i < 2; i++) {
    if (i == 0 && passed >= 1.0f) continue;
    chip(portal->x, ground_top(levels[i] + RUNNER_RING_HEIGHT), RUNNER_RING_WIDTH,
      RUNNER_RING_HEIGHT, RUNNER_PORTAL_COLOUR, RUNNER_RING_WIDTH / 2);
  }
}

static void draw_portal_art(float passed, int up) {
  const struct runner_portal *portal = &game.portal;
  const float centre = portal->x + RUNNER_RING_WIDTH / 2;
  const int frame = clock.ring_ms / RUNNER_PORTAL_FRAME_MS;
  const float bottoms[2] = {portal->entry, portal->exit};
  const float left[2] = {1.0f - passed, 1.0f};
  for (int i = 0; i < 2; i++) {
    if (left[i] <= 0) continue;
    centred_at(art.portals[(frame + 2 * i) % RUNNER_PORTAL_FRAMES], centre,
      bottoms[i] + RUNNER_RING_HEIGHT / 2, 0, fade(left[i]));
  }
  for (int i = 0; i < 2; i++) {
    if (left[i] <= 0) continue;
    centred_at(art.portal_orb, centre, orb_middle(bottoms[i], up), 0, fade(left[i]));
  }
  const float from = fminf(portal->entry, portal->exit) + RUNNER_RING_HEIGHT;
  const float to = fmaxf(portal->entry, portal->exit);
  for (int i = 0; i < RUNNER_RING_JOINS; i++) {
    const float middle = from + (to - from) * ((float)i + 1) / (RUNNER_RING_JOINS + 1);
    centred_at(art.portal_orb, centre, middle, 0, RUNNER_RING_JOIN_OPA);
  }
}

static float orb_middle(float bottom, int up) {
  const int step = clock.ring_ms / RUNNER_RING_STEP_MS % RUNNER_RING_STEPS;
  const float share = (float)(up ? step : RUNNER_RING_STEPS - 1 - step) / (RUNNER_RING_STEPS - 1);
  const float room = RUNNER_RING_HEIGHT - 2 * RUNNER_RING_BORDER - RUNNER_RING_CHIP;
  return bottom + RUNNER_RING_BORDER + room * share + RUNNER_RING_CHIP / 2;
}

static void draw_beam(void) {
  const struct runner_beam beam = runner_beam(&game);
  if (!beam.shown) return;
  if (art.ready && art.beams[0] && art.beam_bases[0]) draw_beam_art(beam);
  else draw_plain_beam(beam);
}

static void draw_beam_art(struct runner_beam beam) {
  const int level = (int)lroundf(beam.light * RUNNER_BEAM_LEVELS);
  if (!level) return;
  const int opacity = SPRITE_FULL_OPACITY * level / RUNNER_BEAM_LEVELS;
  const int frame = beam.landed ? RUNNER_BEAM_FRAMES - 1
    : beam.light < 1.0f ? 0 : 1 + clock.beam_art_ms / RUNNER_BEAM_FRAME_MS % 2;
  const struct sprite_image *column = art.beams[frame];
  const float middle = RUNNER_X + RUNNER_SIZE / 2;
  const struct sprite_rect rect = {px(middle) - column->width / 2, 0, column->width,
    px(ground_top(0)) + art.floor_seat};
  sprite_tile_blend(target, column, rect, rect.x, 0, opacity);
  if (!beam.landed && beam.light < 1.0f) return;
  centred_at(art.beam_bases[beam.landed ? 1 : 0], middle, 0, art.floor_seat, opacity);
}

static void draw_plain_beam(struct runner_beam beam) {
  if (beam.light <= 0) return;
  const float spread = RUNNER_BEAM_NARROW + (1.0f - RUNNER_BEAM_NARROW) * beam.light;
  draw_beam_column(RUNNER_BEAM_WIDTH * spread, PRIMARY,
    (int)lroundf((float)RUNNER_BEAM_GLOW_OPA * beam.light));
  draw_beam_column(RUNNER_BEAM_CORE * spread, TEXT_1,
    (int)lroundf((float)RUNNER_BEAM_CORE_OPA * beam.light));
}

static void draw_beam_column(float width, uint32_t colour, int opacity) {
  const float middle = RUNNER_X + RUNNER_SIZE / 2;
  const int left = px(middle - width / 2);
  const int right = px(middle + width / 2);
  const int bottom = px(RUNNER_GROUND_Y);
  for (int y = 0; y < bottom; y++) {
    const struct sprite_rect row = {left, y, right - left, 1};
    sprite_fill_blend(target, row, colour, opacity * y / bottom);
  }
}

static void draw_hero(int elapsed_ms) {
  if (!hero_shown()) {
    clock.glow_ms = 0;
    return;
  }
  const struct runner_beam beam = runner_beam(&game);
  clock.blink_ms = game.blinking_ms ? clock.blink_ms + elapsed_ms : 0;
  const int blinked = hero_blinked();
  const float lift = beam.shown ? beam.drop : game.height;
  const int falling = beam.shown && !beam.landed;
  if (!art.ready) {
    draw_plain_hero(blinked, lift, falling);
    return;
  }
  const struct runner_rope *rope = runner_rope_held(&game);
  if (rope && art.hang) {
    draw_hanging_hero(rope, blinked);
    draw_bubble(art.jump, elapsed_ms);
    return;
  }
  const struct sprite_image *pose = falling ? falling_pose(lift) : hero_pose();
  const int left = px(RUNNER_X + RUNNER_SIZE / 2) - pose->width / 2;
  const int top = px(ground_top(lift)) - pose->height + hero_seat();
  sprite_blend(target, blinked ? blink_pose(pose) : pose, left, top, SPRITE_FULL_OPACITY);
  draw_bubble(pose, elapsed_ms);
  draw_shimmer();
}

static void draw_hanging_hero(const struct runner_rope *rope, int blinked) {
  const struct rope_spot middle = rope_spot(rope,
    runner_rope_length(rope) - RUNNER_HANG_REACH + RUNNER_HANG_MIDDLE);
  sprite_draw_swung(target, blinked ? blink_pose(art.hang) : art.hang,
    (struct sprite_turn){middle.x, middle.y, 1, -rope->angle * RUNNER_DEGREES});
}

static void draw_plain_hero(int blinked, float lift, int falling) {
  const float push = (float)clock.squash_ms / SQUASH_MS;
  const float rising = fminf(fabsf(game.rise) / RUNNER_JUMP_SPEED, 1.0f);
  const float stretch = falling ? 1.0f : game.grounded ? 0.0f : rising;
  const float across = 1.0f - RUNNER_STRETCH_ACROSS * stretch + RUNNER_SQUASH * push * push;
  const float down = 1.0f + RUNNER_STRETCH_DOWN * stretch - RUNNER_SQUASH * push * push;
  const float width = RUNNER_SIZE * across;
  const float height = RUNNER_SIZE * down;
  const uint32_t colour = falling ? TEXT_1 : blinked ? SURFACE_3 : PRIMARY;
  chip(RUNNER_X + (RUNNER_SIZE - width) / 2, ground_top(lift + height), width, height,
    game.shields ? TEXT_1 : colour, 7);
}

static void draw_bubble(const struct sprite_image *pose, int elapsed_ms) {
  clock.glow_ms = game.shields ? clock.glow_ms + elapsed_ms : 0;
  if (!game.shields) return;
  const int middle_x = px(RUNNER_X + RUNNER_SIZE / 2);
  const int middle_y = px(ground_top(game.height)) - pose->height / 2 + hero_seat();
  if (!art.bubbles[0]) {
    centred(&art.ring, middle_x, middle_y, SPRITE_FULL_OPACITY);
    return;
  }
  const int level = (int)lroundf(glow() * RUNNER_GLOW_LEVELS);
  const int frame = clock.glow_ms / RUNNER_BUBBLE_FRAME_MS % RUNNER_BUBBLE_FRAMES;
  centred(art.bubbles[frame], middle_x, middle_y, RUNNER_BUBBLE_DIMMEST +
    (SPRITE_FULL_OPACITY - RUNNER_BUBBLE_DIMMEST) * level / RUNNER_GLOW_LEVELS);
}

static void draw_shimmer(void) {
  const struct runner_beam beam = runner_beam(&game);
  if (!beam.shown || !beam.hero_shown || beam.landed || !art.shimmers[0]) return;
  const float fallen = 1.0f - beam.drop / RUNNER_BEAM_DROP;
  centred_at(frame_of(art.shimmers, RUNNER_EFFECT_FRAMES, (int)(fallen * RUNNER_EFFECT_FRAMES)),
    RUNNER_X + RUNNER_SIZE / 2, beam.drop + RUNNER_HERO_TALL / 2, art.floor_seat,
    SPRITE_FULL_OPACITY);
}

static void draw_burst(void) {
  if (!clock.burst_ms) return;
  if (art.ready) draw_burst_art();
  else draw_plain_burst();
}

static void draw_burst_art(void) {
  const int death = burst.kind == BURST_DEATH;
  const struct sprite_image *const *frames = death ? art.deaths
    : burst.kind == BURST_SHATTER ? art.shatters : art.impacts;
  const int spent_ms = RUNNER_BURST_MS - clock.burst_ms;
  const int span_ms = death ? RUNNER_DEATH_MS : RUNNER_EFFECT_MS;
  const int count = death ? RUNNER_DEATH_FRAMES : RUNNER_EFFECT_FRAMES;
  const float x = RUNNER_X + RUNNER_SIZE / 2;
  if (frames[0] && spent_ms < span_ms) {
    const struct sprite_image *image = frame_of(frames, count, spent_ms * count / span_ms);
    const float lift = burst.kind == BURST_SHATTER ? RUNNER_HERO_TALL / 2 : 0;
    if (death) standing(image, x, burst.height, SPRITE_FULL_OPACITY);
    else centred_at(image, x, burst.height + lift, seat_at(burst.height), SPRITE_FULL_OPACITY);
  }
  if (death) draw_crash(spent_ms);
}

static void draw_crash(int spent_ms) {
  const float x = RUNNER_X + RUNNER_SIZE / 2;
  const int seat = seat_at(burst.height);
  if (spent_ms < RUNNER_FLASH_MS && art.impacts[0]) {
    centred_at(art.impacts[1], x, burst.height + RUNNER_HERO_TALL / 2, seat,
      SPRITE_FULL_OPACITY);
  }
  if (spent_ms < RUNNER_SHOCK_MS && art.shocks[0]) {
    centred_at(art.shocks[spent_ms * RUNNER_EFFECT_FRAMES / RUNNER_SHOCK_MS], x, burst.height,
      seat, SPRITE_FULL_OPACITY);
  }
  for (int i = 0; i < RUNNER_PARTICLES; i++) draw_particle(&burst.particles[i], spent_ms);
}

static void draw_particle(const struct runner_particle *particle, int spent_ms) {
  if (spent_ms >= particle->life_ms || !particle->frames || !particle->frames[0]) return;
  const float seconds = (float)spent_ms / 1000.0f;
  const float x = particle->x + particle->across * seconds;
  const float flight = particle->height + particle->up * seconds -
    RUNNER_DEBRIS_GRAVITY * seconds * seconds / 2;
  const float height = burst.height < 0 ? flight : fmaxf(flight, RUNNER_DEBRIS_REST);
  const int spun = particle->turn + (int)floorf(particle->spin * seconds);
  const int turn = ((spun % RUNNER_TURNS) + RUNNER_TURNS) % RUNNER_TURNS;
  centred_at(particle->frames[turn], x, height, 0, SPRITE_FULL_OPACITY);
}

static void draw_plain_burst(void) {
  const int pieces = burst.kind == BURST_DEATH ? RUNNER_BURST_PIECES : RUNNER_BREAK_PIECES;
  const int spent_ms = RUNNER_BURST_MS - clock.burst_ms - RUNNER_HIT_PAUSE_MS;
  const float t = progress(spent_ms, RUNNER_BURST_MS - RUNNER_HIT_PAUSE_MS);
  const float seconds = (float)(spent_ms > 0 ? spent_ms : 0) / 1000.0f;
  for (int piece = 0; piece < pieces; piece++) {
    draw_burst_piece(piece, pieces, seconds, 1.0f - RUNNER_BURST_SHRINK * t, SPRITE_FULL_OPACITY);
  }
}

static void draw_burst_piece(int index, int pieces, float seconds, float shrink, int opacity) {
  static const float kicks[RUNNER_BURST_PIECES] = {0.9f, 1.2f, 0.8f, 1.1f, 0.7f, 1.3f, 1.0f,
    0.85f, 1.15f};
  static const int corners[RUNNER_BREAK_PIECES] = {0, 2, 6, 8};
  const int slot = pieces == RUNNER_BURST_PIECES ? index : corners[index];
  const uint32_t colour = burst.kind == BURST_DEATH ? PRIMARY
    : burst.kind == BURST_SHATTER ? TEXT_1 : BRAND_BLUE;
  const float piece = RUNNER_SIZE / RUNNER_BURST_SIDE;
  const int column = slot % RUNNER_BURST_SIDE;
  const int row = slot / RUNNER_BURST_SIDE;
  const float outward = (float)(column - 1) + 0.35f * (kicks[slot] - 1.0f);
  const float upward = (float)(1 - row);
  const float across = RUNNER_X + (float)column * piece +
    outward * RUNNER_BURST_SPREAD * kicks[slot] * seconds;
  const float rise = (RUNNER_BURST_LIFT + upward * RUNNER_BURST_SPREAD) * kicks[slot];
  const float up = burst.height + (float)(RUNNER_BURST_SIDE - 1 - row) * piece +
    rise * seconds - RUNNER_BURST_GRAVITY * seconds * seconds / 2;
  const float size = (piece - RUNNER_BURST_GAP) * shrink;
  const float inset = (piece - size) / 2;
  const struct sprite_rect rect = {px(across + inset), px(ground_top(up + inset + size)),
    px(size), px(size)};
  sprite_fill_blend(target, rect, colour, opacity);
}

static void draw_dust(void) {
  if (!clock.dust_ms) return;
  const int spent_ms = RUNNER_DUST_MS - clock.dust_ms;
  const float t = progress(spent_ms, RUNNER_DUST_MS);
  const float out = RUNNER_DUST_SPREAD * (float)spent_ms / 1000.0f;
  const float feet = runner_beam(&game).shown ? 0.0f : game.height;
  for (int i = 0; i < 2; i++) {
    const float side = i ? 1.0f : -1.0f;
    const float centre = RUNNER_X + RUNNER_SIZE / 2 + side * (RUNNER_SIZE / 2 + out);
    if (art.ready && art.dusts[0]) {
      standing(frame_of(art.dusts, RUNNER_DUST_FRAMES, (int)(t * RUNNER_DUST_FRAMES)), centre,
        game.height, SPRITE_FULL_OPACITY);
      continue;
    }
    const struct sprite_rect rect = field_rect(centre - RUNNER_DUST_SIZE / 2 - 3,
      ground_top(feet + RUNNER_DUST_SIZE + 6), RUNNER_DUST_SIZE + 6, RUNNER_DUST_SIZE + 6);
    sprite_fill_blend(target, rect, SURFACE_3, fade(1.0f - t));
  }
}

static void draw_sparkle(void) {
  if (!clock.sparkle_ms || !hero_shown() || !art.ready || !art.sparkles[0]) return;
  const int spent_ms = RUNNER_SPARKLE_MS - clock.sparkle_ms;
  const int frame = spent_ms * RUNNER_EFFECT_FRAMES / RUNNER_SPARKLE_MS;
  centred_at(frame_of(art.sparkles, RUNNER_EFFECT_FRAMES, frame),
    RUNNER_X + RUNNER_SIZE / 2 + RUNNER_SPARKLE_AHEAD, game.height + RUNNER_HERO_TALL / 2,
    hero_seat(), SPRITE_FULL_OPACITY);
}

static void draw_beam_shock(void) {
  if (!clock.beam_shock_ms || !art.ready || !art.shocks[0]) return;
  const int spent_ms = RUNNER_SHOCK_MS - clock.beam_shock_ms;
  const int frame = spent_ms * RUNNER_EFFECT_FRAMES / RUNNER_SHOCK_MS;
  centred_at(frame_of(art.shocks, RUNNER_EFFECT_FRAMES, frame), RUNNER_X + RUNNER_SIZE / 2, 0,
    art.floor_seat, SPRITE_FULL_OPACITY);
}

static void draw_pops(void) {
  for (int i = 0; i < RUNNER_POPS; i++) {
    const struct runner_pop *pop = &pops[i];
    if (!pop->ms || !pop->text.pixels) continue;
    const float t = progress(RUNNER_POP_MS - pop->ms, RUNNER_POP_MS);
    const float up = pop->height + RUNNER_POP_RISE * ease_out(t);
    sprite_draw(target, &pop->text, (int)pop_x(pop), px(ground_top(up)) - ui_px(POP_ABOVE_PX),
      fade(1.0f - t * t));
  }
}

static float pop_x(const struct runner_pop *pop) {
  const float centre = (float)px(RUNNER_X + RUNNER_SIZE / 2);
  const float half = (float)pop->text.width / 2;
  if (!pop->side) return centre - half;
  const float side = (float)px(RUNNER_SIZE / 2 + RUNNER_POP_SIDE);
  return pop->side > 0 ? centre + side : centre - side - 2 * half;
}

static const struct sprite_image *falling_pose(float lift) {
  if (!art.whites[0]) return art.land;
  const int frame = (int)((1.0f - lift / RUNNER_BEAM_DROP) * RUNNER_WHITE_FRAMES);
  return frame_of(art.whites, RUNNER_WHITE_FRAMES, frame);
}

static const struct sprite_image *hero_pose(void) {
  if (runner_rope_held(&game)) return art.jump;
  if (!game.grounded) return game.rise > 0 ? art.jump : art.land;
  if (clock.squash_ms > 0) return art.land;
  const int step = (int)(game.scenery * 2 / RUNNER_RUN_STRIDE);
  return art.run[step % RUNNER_RUN_FRAMES];
}

static int hero_blinked(void) {
  return game.blinking_ms && clock.blink_ms / RUNNER_BLINK_MS % 2;
}

static const struct sprite_image *blink_pose(const struct sprite_image *pose) {
  for (int i = 0; i < BLINK_POSES; i++) {
    if (blink_source(i) == pose) return &art.blinks[i];
  }
  return pose;
}

static int hero_shown(void) {
  const struct runner_beam beam = runner_beam(&game);
  return beam.shown ? beam.hero_shown : !game.respawn_ms && !game.over;
}

static float ground_kick(void) {
  if (!clock.kick_ms) return 0;
  const float t = progress(RUNNER_KICK_MS - clock.kick_ms, RUNNER_KICK_MS);
  return RUNNER_KICK_DROP * sinf(FULL_TURN / 2 * t);
}

static float glow(void) {
  const float turn = FULL_TURN * (float)(clock.glow_ms % RUNNER_PULSE_MS) / RUNNER_PULSE_MS;
  return 0.5f - 0.5f * cosf(turn);
}

static int surface_row(const struct sprite_image *image) {
  const int rows = image->height / 2 < SURFACE_ROWS_LIMIT ? image->height / 2
    : SURFACE_ROWS_LIMIT;
  int light[SURFACE_ROWS_LIMIT];
  int most = 0;
  for (int row = 0; row < rows; row++) {
    const uint32_t *pixel = image->pixels + (size_t)row * (size_t)image->width;
    int sum = 0;
    for (int x = 0; x < image->width; x++) {
      sum += (int)(pixel[x] >> 16 & 0xff) + (int)(pixel[x] >> 8 & 0xff) + (int)(pixel[x] & 0xff);
    }
    light[row] = sum / image->width;
    if (light[row] > most) most = light[row];
  }
  for (int row = 0; row < rows; row++) {
    if ((float)light[row] >= (float)most * RUNNER_SURFACE_SHARE) return row;
  }
  return 0;
}

static int seat_at(float height) {
  return height > 0 ? art.ledge_seat : art.floor_seat;
}

static int hero_seat(void) {
  return game.grounded && game.height > 0 ? art.ledge_seat : art.floor_seat;
}

static int on_field(float x, float width) {
  return x < RUNNER_WIDTH && x + width > 0;
}

static int px(float units) {
  return (int)lroundf(units * units_to_px);
}

static int ui_px(int design_px) {
  return (int)lroundf((float)design_px * ui_scale);
}

static float ground_top(float height) {
  return RUNNER_GROUND_Y - height;
}

static float progress(int elapsed_ms, int duration_ms) {
  if (elapsed_ms <= 0) return 0.0f;
  return elapsed_ms >= duration_ms ? 1.0f : (float)elapsed_ms / (float)duration_ms;
}

static float ease_out(float t) {
  const float left = 1.0f - t;
  return 1.0f - left * left * left;
}

static int fade(float share) {
  return (int)lroundf((float)SPRITE_FULL_OPACITY * share);
}

static struct sprite_rect field_rect(float x, float y, float width, float height) {
  const int left = px(x);
  const int top = px(y);
  const int inset = ui_px(CHIP_INSET);
  return (struct sprite_rect){left + inset, top + inset, px(x + width) - left - 2 * inset,
    px(y + height) - top - 2 * inset};
}

static void chip(float x, float y, float width, float height, uint32_t colour, float radius) {
  sprite_fill_rounded(target, field_rect(x, y, width, height), px(radius), colour);
}

static void centred(const struct sprite_image *image, int x, int y, int opacity) {
  sprite_draw(target, image, x - image->width / 2, y - image->height / 2, opacity);
}

static void standing(const struct sprite_image *image, float centre_x, float height, int opacity) {
  sprite_draw(target, image, px(centre_x) - image->width / 2,
    px(ground_top(height)) - image->height + seat_at(height), opacity);
}

static void centred_at(const struct sprite_image *image, float centre_x, float middle, int seat,
  int opacity) {
  centred(image, px(centre_x), px(ground_top(middle)) + seat, opacity);
}

static const struct sprite_image *frame_of(const struct sprite_image *const *frames, int count,
  int frame) {
  return frames[frame < 0 ? 0 : frame < count ? frame : count - 1];
}

static uint32_t tile_hash(int tile) {
  uint32_t hash = (uint32_t)tile * 2654435761u;
  hash ^= hash >> 15;
  hash *= 2246822519u;
  hash ^= hash >> 13;
  return hash;
}

static uint32_t frame_at(int ms, int frame_ms, int count, int offset) {
  return (uint32_t)((ms / frame_ms + offset) % count);
}
